#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace netpulse {
class Engine;
class StorageIndex;
}  // namespace netpulse

namespace pcpp {
class RawPacket;
class PcapLiveDevice;
class PcapNgFileWriterDevice;
}  // namespace pcpp

namespace netpulse::desktop {

struct CaptureConfig {
  std::vector<std::string> ifaces;
  std::string data_dir;
  std::uint64_t rotate_bytes{50u * 1024u * 1024u};
  bool write_pcap{true};
};

class CaptureService {
 public:
  CaptureService(netpulse::Engine& engine, netpulse::StorageIndex& storage, CaptureConfig cfg);
  ~CaptureService();

  bool start();
  void stop();

 private:
  netpulse::Engine& engine_;
  netpulse::StorageIndex& storage_;
  CaptureConfig cfg_;
  std::vector<pcpp::PcapLiveDevice*> devs_;
  std::mutex writer_mu_;
  std::unique_ptr<pcpp::PcapNgFileWriterDevice> writer_;
  std::uint64_t part_bytes_{0};
  std::int64_t part_started_ns_{0};
  int part_index_{0};
  std::string active_path_;
  std::atomic<bool> running_{false};

  bool open_next_writer();
  void close_writer(std::int64_t ended_ns);
  static void packet_cb(pcpp::RawPacket* packet, pcpp::PcapLiveDevice* device, void* user);
};

}  // namespace netpulse::desktop
