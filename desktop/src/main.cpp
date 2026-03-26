#include "capture_service.hpp"
#include "http_server.hpp"

#include "netpulse/engine.hpp"
#include "netpulse/storage_index.hpp"

#include <pcapplusplus/PcapLiveDeviceList.h>

#include <cstdlib>
#include <vector>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
static void usage() {
  std::cerr << "netpulse-desktop [--iface <name>] [--http <port>] [--https <port>] [--host <bind>] [--gui <dir>] "
               "[--data <dir>] [--no-pcap] [--cert <crt>] [--key <key>]\n";
}

static std::string getenv_str(const char* k, const std::string& def = {}) {
  const char* v = std::getenv(k);
  return v ? std::string(v) : def;
}

int main(int argc, char** argv) {
  std::string iface_cli;
  int http_port = 8081;
  int https_port = 0;
  std::string bind_host = getenv_str("NETPULSE_BIND", "127.0.0.1");
  std::string gui = getenv_str("NETPULSE_GUI", "web/dist");
  std::string data_dir = getenv_str("NETPULSE_DATA", "data");
  bool write_pcap = true;
  std::string cert;
  std::string key;

  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto need = [&](const char* name) -> const char* {
      if (i + 1 >= argc) {
        std::cerr << "missing value for " << name << "\n";
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "--iface") {
      iface_cli = need("--iface");
    } else if (a == "--http") {
      http_port = std::atoi(need("--http"));
    } else if (a == "--https") {
      https_port = std::atoi(need("--https"));
    } else if (a == "--host") {
      bind_host = need("--host");
    } else if (a == "--gui") {
      gui = need("--gui");
    } else if (a == "--data") {
      data_dir = need("--data");
    } else if (a == "--no-pcap") {
      write_pcap = false;
    } else if (a == "--cert") {
      cert = need("--cert");
    } else if (a == "--key") {
      key = need("--key");
    } else if (a == "-h" || a == "--help") {
      usage();
      return 0;
    } else {
      usage();
      return 2;
    }
  }

  std::vector<std::string> ifaces;
  if (!iface_cli.empty()) {
    ifaces.push_back(iface_cli);
  } else {
    const std::string env_iface = getenv_str("NETPULSE_IFACE", "");
    if (!env_iface.empty()) {
      ifaces.push_back(env_iface);
    }
  }

  if (ifaces.empty()) {
    const auto& devs = pcpp::PcapLiveDeviceList::getInstance().getPcapLiveDevicesList();
#ifdef _WIN32
    for (pcpp::PcapLiveDevice* cand : devs) {
      if (!cand || cand->getLoopback()) {
        continue;
      }
      if (cand->getDeviceType() == pcpp::PcapLiveDevice::RemoteDevice) {
        continue;
      }
      ifaces.push_back(cand->getName());
    }
#else
    pcpp::PcapLiveDevice* d = nullptr;
    for (pcpp::PcapLiveDevice* cand : devs) {
      if (cand && !cand->getLoopback()) {
        d = cand;
        break;
      }
    }
    if (!d && !devs.empty()) {
      d = devs.front();
    }
    if (d) {
      ifaces.push_back(d->getName());
    }
#endif
    if (ifaces.empty()) {
      std::cerr << "No capture device: set --iface or NETPULSE_IFACE, install Npcap (Windows) / libpcap, "
                   "or run with privileges.\n";
      return 1;
    }
  }

  std::cerr << "Capturing on " << ifaces.size() << " interface(s):";
  for (const auto& n : ifaces) {
    std::cerr << " " << n;
  }
  std::cerr << "\n";

  std::filesystem::create_directories(data_dir);
  netpulse::StorageIndex storage;
  const std::string dbpath = (std::filesystem::path(data_dir) / "index.db").string();
  if (!storage.open(dbpath)) {
    std::cerr << "Failed to open SQLite index: " << dbpath << "\n";
    return 1;
  }

  netpulse::Engine engine;
  netpulse::desktop::CaptureConfig cc;
  cc.ifaces = std::move(ifaces);
  cc.data_dir = data_dir;
  cc.write_pcap = write_pcap;
  netpulse::desktop::CaptureService capture(engine, storage, std::move(cc));

  if (!capture.start()) {
    std::cerr << "Capture failed to start (permissions / Npcap / interface).\n";
    return 1;
  }

  netpulse::desktop::run_server(engine, storage, gui, bind_host, http_port, https_port, cert, key);
  capture.stop();
  return 0;
}
