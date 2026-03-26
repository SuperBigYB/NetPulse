#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace netpulse {

enum class IpVersion : std::uint8_t { None = 0, V4 = 4, V6 = 6 };

/// Canonical flow key (direction-normalized endpoints + L4).
struct FlowKey {
  IpVersion ip_ver{IpVersion::None};
  std::uint8_t ip_proto{0};
  std::array<std::uint8_t, 16> a{};
  std::array<std::uint8_t, 16> b{};
  std::uint16_t port_a{0};
  std::uint16_t port_b{0};

  bool operator==(const FlowKey& o) const noexcept {
    return ip_ver == o.ip_ver && ip_proto == o.ip_proto && a == o.a && b == o.b &&
           port_a == o.port_a && port_b == o.port_b;
  }
};

struct FlowKeyHash {
  std::size_t operator()(const FlowKey& k) const noexcept;
};

/// Raw packet feed from Ethernet (DLT_EN10MB) or pure IP (VPN / DLT_RAW).
struct PacketView {
  const std::uint8_t* data{nullptr};
  std::size_t len{0};
  std::uint64_t ts_ns{0};
};

using PacketSink = std::function<void(const PacketView&)>;

}  // namespace netpulse
