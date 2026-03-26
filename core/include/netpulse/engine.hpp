#pragma once

#include "types.hpp"

#include <memory>
#include <mutex>
#include <string>

namespace netpulse {

struct EngineConfig {
  std::size_t max_flows{100000};
};

class EngineImpl;

class Engine {
 public:
  explicit Engine(EngineConfig cfg = {});
  ~Engine();

  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  /// Link-layer Ethernet (including VLAN-stacked common cases).
  void feed_ethernet(const std::uint8_t* data, std::size_t len, std::uint64_t ts_ns);

  /// Layer-3 IPv4/IPv6 only (Android TUN).
  void feed_ip(const std::uint8_t* data, std::size_t len, std::uint64_t ts_ns);

  /// JSON snapshot for REST / WS.
  std::string stats_json() const;

  void reset_stats();

 private:
  std::unique_ptr<EngineImpl> impl_;
};

}  // namespace netpulse
