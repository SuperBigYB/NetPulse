#pragma once

#include "types.hpp"

#include <optional>

namespace netpulse {

/// If `data` is Ethernet II, set `out_ip` to start of IPv4/IPv6 and `out_len` to IP total length field bounded by caplen.
bool extract_ip_from_ethernet(const std::uint8_t* data, std::size_t caplen, const std::uint8_t*& out_ip,
                              std::size_t& out_len);

/// `data` points at IPv4 or IPv6 header.
std::optional<FlowKey> flow_key_from_ip_packet(const std::uint8_t* data, std::size_t len);

}  // namespace netpulse
