#include "netpulse/ip_parse.hpp"

#include <cstring>
#include <optional>

namespace netpulse {

static bool read_u16_be(const std::uint8_t* p, std::uint16_t& out) {
  out = (static_cast<std::uint16_t>(p[0]) << 8) | p[1];
  return true;
}

static void ipv4_to_key_bytes(std::uint32_t addr, std::array<std::uint8_t, 16>& out) {
  out.fill(0);
  out[0] = 0;
  out[1] = 0;
  out[2] = 0;
  out[3] = 0;
  out[4] = 0;
  out[5] = 0;
  out[6] = 0;
  out[7] = 0;
  out[8] = 0;
  out[9] = 0;
  out[10] = 0xff;
  out[11] = 0xff;
  out[12] = static_cast<std::uint8_t>(addr & 0xff);
  out[13] = static_cast<std::uint8_t>((addr >> 8) & 0xff);
  out[14] = static_cast<std::uint8_t>((addr >> 16) & 0xff);
  out[15] = static_cast<std::uint8_t>((addr >> 24) & 0xff);
}

static int memcmp16(const std::array<std::uint8_t, 16>& x, const std::array<std::uint8_t, 16>& y) {
  return std::memcmp(x.data(), y.data(), 16);
}

static FlowKey canonical_flow(IpVersion ver, std::uint8_t proto, const std::array<std::uint8_t, 16>& saddr,
                              const std::array<std::uint8_t, 16>& daddr, std::uint16_t sport, std::uint16_t dport) {
  FlowKey k{};
  k.ip_ver = ver;
  k.ip_proto = proto;
  int c = memcmp16(saddr, daddr);
  if (c < 0 || (c == 0 && sport <= dport)) {
    k.a = saddr;
    k.b = daddr;
    k.port_a = sport;
    k.port_b = dport;
  } else {
    k.a = daddr;
    k.b = saddr;
    k.port_a = dport;
    k.port_b = sport;
  }
  return k;
}

std::size_t FlowKeyHash::operator()(const FlowKey& k) const noexcept {
  std::size_t h = static_cast<std::size_t>(k.ip_proto) ^ (static_cast<std::size_t>(k.ip_ver) << 8);
  for (std::size_t i = 0; i < k.a.size(); ++i) {
    h = h * 131u + k.a[i];
  }
  for (std::size_t i = 0; i < k.b.size(); ++i) {
    h = h * 131u + k.b[i];
  }
  h ^= (static_cast<std::size_t>(k.port_a) << 16) | k.port_b;
  return h;
}

bool extract_ip_from_ethernet(const std::uint8_t* data, std::size_t caplen, const std::uint8_t*& out_ip,
                              std::size_t& out_len) {
  out_ip = nullptr;
  out_len = 0;
  if (caplen < 14) {
    return false;
  }
  std::size_t off = 12;
  std::uint16_t etype = 0;
  if (!read_u16_be(data + off, etype)) {
    return false;
  }
  off += 2;
  /* VLAN */
  while (etype == 0x8100 || etype == 0x88a8 || etype == 0x9100) {
    if (off + 4 > caplen) {
      return false;
    }
    if (!read_u16_be(data + off + 2, etype)) {
      return false;
    }
    off += 4;
  }
  if (etype != 0x0800 && etype != 0x86dd) {
    return false;
  }
  if (off + (etype == 0x0800 ? 20 : 40) > caplen) {
    return false;
  }
  out_ip = data + off;
  if (etype == 0x0800) {
    std::uint16_t total_len = 0;
    read_u16_be(out_ip + 2, total_len);
    if (off + total_len > caplen) {
      total_len = static_cast<std::uint16_t>(caplen - off);
    }
    out_len = total_len;
  } else {
    std::uint16_t payload = 0;
    read_u16_be(out_ip + 4, payload);
    out_len = 40 + payload;
    if (off + out_len > caplen) {
      out_len = caplen - off;
    }
  }
  return true;
}

std::optional<FlowKey> flow_key_from_ip_packet(const std::uint8_t* data, std::size_t len) {
  if (len < 20) {
    return std::nullopt;
  }
  const std::uint8_t v = data[0] >> 4;
  if (v == 4) {
    const std::uint8_t ihl = (data[0] & 0x0f) * 4;
    if (ihl < 20 || len < ihl) {
      return std::nullopt;
    }
    const std::uint8_t proto = data[9];
    std::uint32_t s = 0, d = 0;
    std::memcpy(&s, data + 12, 4);
    std::memcpy(&d, data + 16, 4);
    std::array<std::uint8_t, 16> sa{}, da{};
    ipv4_to_key_bytes(s, sa);
    ipv4_to_key_bytes(d, da);
    if (proto == 6 || proto == 17) {
      if (len < ihl + 4) {
        return std::nullopt;
      }
      std::uint16_t sp = (static_cast<std::uint16_t>(data[ihl]) << 8) | data[ihl + 1];
      std::uint16_t dp = (static_cast<std::uint16_t>(data[ihl + 2]) << 8) | data[ihl + 3];
      return canonical_flow(IpVersion::V4, proto, sa, da, sp, dp);
    }
    return canonical_flow(IpVersion::V4, proto, sa, da, 0, 0);
  }
  if (v == 6) {
    if (len < 40) {
      return std::nullopt;
    }
    const std::uint8_t proto = data[6];
    std::array<std::uint8_t, 16> sa{}, da{};
    std::memcpy(sa.data(), data + 8, 16);
    std::memcpy(da.data(), data + 24, 16);
    std::size_t off = 40;
    std::uint8_t nx = proto;
    /* minimal: assume first fragment / no ext headers beyond one hop-by-hop — best-effort */
    while (nx == 0 || nx == 43 || nx == 60) {
      if (off + 8 > len) {
        return std::nullopt;
      }
      nx = data[off];
      const std::uint8_t ext_len = data[off + 1];
      off += 8 + static_cast<std::size_t>(ext_len) * 8;
      if (off > len) {
        return std::nullopt;
      }
    }
    if (nx == 6 || nx == 17) {
      if (off + 4 > len) {
        return std::nullopt;
      }
      std::uint16_t sp = (static_cast<std::uint16_t>(data[off]) << 8) | data[off + 1];
      std::uint16_t dp = (static_cast<std::uint16_t>(data[off + 2]) << 8) | data[off + 3];
      return canonical_flow(IpVersion::V6, nx, sa, da, sp, dp);
    }
    return canonical_flow(IpVersion::V6, nx, sa, da, 0, 0);
  }
  return std::nullopt;
}

}  // namespace netpulse
