#include "capture_service.hpp"

#include "netpulse/engine.hpp"
#include "netpulse/storage_index.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include <pcapplusplus/PcapFileDevice.h>
#include <pcapplusplus/PcapLiveDevice.h>
#include <pcapplusplus/PcapLiveDeviceList.h>
#include <pcapplusplus/RawPacket.h>

namespace netpulse::desktop {

static std::int64_t now_ns() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

CaptureService::CaptureService(netpulse::Engine& engine, netpulse::StorageIndex& storage, CaptureConfig cfg)
    : engine_(engine), storage_(storage), cfg_(std::move(cfg)) {}

CaptureService::~CaptureService() {
  stop();
}

bool CaptureService::open_next_writer() {
  if (!cfg_.write_pcap) {
    return true;
  }
  std::filesystem::create_directories(cfg_.data_dir);
  part_index_++;
  const std::string path = (std::filesystem::path(cfg_.data_dir) / ("capture_" + std::to_string(part_index_) + ".pcapng")).string();
  writer_ = std::make_unique<pcpp::PcapNgFileWriterDevice>(path);
  if (!writer_->open()) {
    writer_.reset();
    fprintf(stderr, "netpulse: failed to open pcapng: %s\n", path.c_str());
    return false;
  }
  active_path_ = path;
  part_bytes_ = 0;
  part_started_ns_ = now_ns();
  return true;
}

void CaptureService::close_writer(std::int64_t ended_ns) {
  if (!writer_) {
    return;
  }
  const std::string path = active_path_;
  writer_->close();
  writer_.reset();
  active_path_.clear();
  std::error_code ec;
  const auto sz = static_cast<std::uint64_t>(std::filesystem::file_size(path, ec));
  if (!ec) {
    storage_.insert_capture(path, part_started_ns_, ended_ns, sz);
  }
}

void CaptureService::packet_cb(pcpp::RawPacket* packet, pcpp::PcapLiveDevice* device, void* user) {
  (void)device;
  auto* self = static_cast<CaptureService*>(user);
  if (!packet || !self->running_.load(std::memory_order_relaxed)) {
    return;
  }
  const timespec ts = packet->getPacketTimeStamp();
  const std::uint64_t ts_ns =
      static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ULL + static_cast<std::uint64_t>(ts.tv_nsec);

  self->engine_.feed_ethernet(packet->getRawData(), static_cast<std::size_t>(packet->getRawDataLen()), ts_ns);

  if (!self->cfg_.write_pcap) {
    return;
  }
  std::lock_guard<std::mutex> lock(self->writer_mu_);
  if (self->writer_ && self->part_bytes_ >= self->cfg_.rotate_bytes) {
    self->close_writer(static_cast<std::int64_t>(ts_ns));
    self->open_next_writer();
  }
  if (self->writer_) {
    if (!self->writer_->writePacket(*packet)) {
      fprintf(stderr, "netpulse: writePacket failed\n");
    } else {
      self->part_bytes_ += static_cast<std::uint64_t>(packet->getRawDataLen()) + 256;
    }
  }
}

bool CaptureService::start() {
  if (running_.exchange(true)) {
    return true;
  }
  if (cfg_.ifaces.empty()) {
    fprintf(stderr, "netpulse: no interfaces configured\n");
    running_.store(false);
    return false;
  }

  auto& list = pcpp::PcapLiveDeviceList::getInstance();
  std::vector<pcpp::PcapLiveDevice*> opened;

  auto rollback_opens = [&]() {
    for (auto* d : opened) {
      d->close();
    }
    opened.clear();
  };

  for (const std::string& name : cfg_.ifaces) {
    pcpp::PcapLiveDevice* dev = list.getDeviceByName(name);
    if (dev == nullptr) {
      fprintf(stderr, "netpulse: interface not found: %s\n", name.c_str());
      rollback_opens();
      running_.store(false);
      return false;
    }
    if (!dev->open()) {
      fprintf(stderr, "netpulse: failed to open device %s (root / Npcap required?)\n", name.c_str());
      rollback_opens();
      running_.store(false);
      return false;
    }
    opened.push_back(dev);
  }

  if (cfg_.write_pcap && !open_next_writer()) {
    rollback_opens();
    running_.store(false);
    return false;
  }

  const pcpp::OnPacketArrivesCallback on_packet{&CaptureService::packet_cb};
  for (std::size_t i = 0; i < opened.size(); ++i) {
    if (!opened[i]->startCapture(on_packet, this)) {
      fprintf(stderr, "netpulse: startCapture failed on %s\n", cfg_.ifaces[i].c_str());
      for (std::size_t j = 0; j < i; ++j) {
        opened[j]->stopCapture();
      }
      close_writer(now_ns());
      rollback_opens();
      running_.store(false);
      return false;
    }
  }

  devs_ = std::move(opened);
  return true;
}

void CaptureService::stop() {
  if (!running_.exchange(false)) {
    return;
  }
  for (pcpp::PcapLiveDevice* d : devs_) {
    if (d) {
      d->stopCapture();
      d->close();
    }
  }
  devs_.clear();
  std::lock_guard<std::mutex> lock(writer_mu_);
  close_writer(now_ns());
}

}  // namespace netpulse::desktop
