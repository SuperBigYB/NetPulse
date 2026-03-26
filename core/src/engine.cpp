#include "netpulse/engine.hpp"
#include "netpulse/ip_parse.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <sstream>
#include <unordered_map>

#if NETPULSE_HAVE_NDPI
#include <ndpi_api.h>
#endif

namespace netpulse {

struct FlowEntry {
  std::uint64_t bytes{};
  std::uint64_t packets{};
  std::uint64_t last_ns{};
  std::string proto_label{"Unknown"};
#if NETPULSE_HAVE_NDPI
  ndpi_flow_struct* nf{};
#endif
};

static std::string guess_proto_heuristic(const FlowKey& k) {
  if (k.ip_proto == 6) {
    const auto p1 = k.port_a;
    const auto p2 = k.port_b;
    if (p1 == 80 || p2 == 80 || p1 == 8080 || p2 == 8080) {
      return "TCP_HTTP_guess";
    }
    if (p1 == 443 || p2 == 443) {
      return "TCP_TLS_guess";
    }
    return "TCP";
  }
  if (k.ip_proto == 17) {
    if (k.port_a == 53 || k.port_b == 53) {
      return "UDP_DNS_guess";
    }
    return "UDP";
  }
  std::ostringstream o;
  o << "IP_" << static_cast<int>(k.ip_proto);
  return o.str();
}

struct EngineImpl {
  explicit EngineImpl(EngineConfig c) : cfg(std::move(c)) {}
  ~EngineImpl() {
#if NETPULSE_HAVE_NDPI
    for (auto& [k, v] : flows) {
      (void)k;
      if (v.nf) {
        ndpi_free_flow(v.nf);
        std::free(v.nf);
        v.nf = nullptr;
      }
    }
    flows.clear();
    if (ndpi_mod) {
      ndpi_exit_detection_module(ndpi_mod);
      ndpi_mod = nullptr;
    }
#endif
  }

  EngineConfig cfg;
  mutable std::mutex mu;
  std::unordered_map<FlowKey, FlowEntry, FlowKeyHash> flows;
  std::uint64_t total_packets{};
  std::uint64_t total_bytes{};
  std::unordered_map<std::string, std::uint64_t> by_proto;

  struct RatePoint {
    std::uint64_t t_ns{};
    std::uint64_t bytes{};
  };
  std::deque<RatePoint> rate_ring;
  std::uint64_t rate_bucket_start_ns{};
  std::uint64_t rate_bucket_bytes{};

#if NETPULSE_HAVE_NDPI
  ndpi_detection_module_struct* ndpi_mod{};
#endif

  void ensure_ndpi() {
#if NETPULSE_HAVE_NDPI
    if (!ndpi_mod) {
      ndpi_mod = ndpi_init_detection_module(nullptr);
    }
#endif
  }

  void advance_rate_bucket(std::uint64_t ts_ns) {
    if (rate_bucket_start_ns == 0) {
      rate_bucket_start_ns = ts_ns;
      rate_bucket_bytes = 0;
      return;
    }
    constexpr std::uint64_t kWindow = 1'000'000'000ULL;
    while (ts_ns >= rate_bucket_start_ns + kWindow) {
      rate_ring.push_back(RatePoint{rate_bucket_start_ns, rate_bucket_bytes});
      while (rate_ring.size() > 120) {
        rate_ring.pop_front();
      }
      rate_bucket_start_ns += kWindow;
      rate_bucket_bytes = 0;
    }
  }

  void evict_if_needed() {
    if (flows.size() <= cfg.max_flows) {
      return;
    }
    const std::size_t target = cfg.max_flows * 9 / 10;
    std::vector<std::pair<std::uint64_t, FlowKey>> order;
    order.reserve(flows.size());
    for (const auto& [k, v] : flows) {
      order.push_back({v.last_ns, k});
    }
    std::sort(order.begin(), order.end(),
              [](const std::pair<std::uint64_t, FlowKey>& x, const std::pair<std::uint64_t, FlowKey>& y) {
                return x.first < y.first;
              });
    for (std::size_t i = 0; flows.size() > target && i < order.size(); ++i) {
      auto it = flows.find(order[i].second);
      if (it == flows.end()) {
        continue;
      }
      const auto lab = it->second.proto_label;
      const auto pc = it->second.packets;
      auto b = by_proto.find(lab);
      if (b != by_proto.end()) {
        if (b->second > pc) {
          b->second -= pc;
        } else {
          by_proto.erase(b);
        }
      }
#if NETPULSE_HAVE_NDPI
      if (it->second.nf) {
        ndpi_free_flow(it->second.nf);
        std::free(it->second.nf);
        it->second.nf = nullptr;
      }
#endif
      flows.erase(it);
    }
  }

  void feed_ip_inner(const std::uint8_t* ip, std::size_t ip_len, std::uint64_t ts_ns) {
    ensure_ndpi();
    const auto fk = flow_key_from_ip_packet(ip, ip_len);
    if (!fk) {
      return;
    }
    std::lock_guard<std::mutex> lock(mu);
    total_packets++;
    total_bytes += ip_len;
    advance_rate_bucket(ts_ns);
    rate_bucket_bytes += ip_len;

    auto& slot = flows[*fk];
    slot.packets++;
    slot.bytes += ip_len;
    slot.last_ns = ts_ns;

#if NETPULSE_HAVE_NDPI
    if (!slot.nf) {
      slot.nf = static_cast<ndpi_flow_struct*>(std::calloc(1, sizeof(ndpi_flow_struct)));
    }
    if (ndpi_mod && slot.nf) {
      const u_int64_t ms = ts_ns / 1000000ULL;
      ndpi_protocol p = ndpi_detection_process_packet(ndpi_mod, slot.nf, ip, static_cast<unsigned short>(ip_len), ms,
                                                      nullptr);
      char buf[256] = {0};
      ndpi_protocol2name(ndpi_mod, p.proto, buf, sizeof(buf) - 1);
      if (buf[0] != '\0') {
        slot.proto_label.assign(buf);
      } else {
        slot.proto_label = guess_proto_heuristic(*fk);
      }
    } else {
      slot.proto_label = guess_proto_heuristic(*fk);
    }
#else
    slot.proto_label = guess_proto_heuristic(*fk);
#endif

    by_proto[slot.proto_label]++;

    evict_if_needed();
  }
};

Engine::Engine(EngineConfig cfg) : impl_(std::make_unique<EngineImpl>(std::move(cfg))) {}
Engine::~Engine() = default;

void Engine::feed_ethernet(const std::uint8_t* data, std::size_t len, std::uint64_t ts_ns) {
  const std::uint8_t* ip = nullptr;
  std::size_t iplen = 0;
  if (!extract_ip_from_ethernet(data, len, ip, iplen) || !ip) {
    return;
  }
  impl_->feed_ip_inner(ip, iplen, ts_ns);
}

void Engine::feed_ip(const std::uint8_t* data, std::size_t len, std::uint64_t ts_ns) {
  impl_->feed_ip_inner(data, len, ts_ns);
}

void Engine::reset_stats() {
  std::lock_guard<std::mutex> lock(impl_->mu);
  for (auto& [k, v] : impl_->flows) {
    (void)k;
#if NETPULSE_HAVE_NDPI
    if (v.nf) {
      ndpi_free_flow(v.nf);
      std::free(v.nf);
      v.nf = nullptr;
    }
#endif
  }
  impl_->flows.clear();
  impl_->by_proto.clear();
  impl_->total_packets = 0;
  impl_->total_bytes = 0;
  impl_->rate_ring.clear();
  impl_->rate_bucket_start_ns = 0;
  impl_->rate_bucket_bytes = 0;
}

std::string Engine::stats_json() const {
  std::lock_guard<std::mutex> lock(impl_->mu);
  std::ostringstream o;
  o << "{\"ok\":true,\"ndpi_enabled\":";
#if NETPULSE_HAVE_NDPI
  o << "true";
#else
  o << "false";
#endif
  o << ",\"packets\":" << impl_->total_packets << ",\"bytes\":" << impl_->total_bytes << ",\"flows_active\":"
    << impl_->flows.size() << ",\"by_proto\":{";
  bool first = true;
  for (const auto& [name, cnt] : impl_->by_proto) {
    if (!first) {
      o << ',';
    }
    first = false;
    o << '"';
    for (char c : name) {
      if (c == '"' || c == '\\') {
        o << '\\';
      }
      o << c;
    }
    o << "\":" << cnt;
  }
  o << "},\"rate_bps_series\":[";
  first = true;
  for (const auto& pt : impl_->rate_ring) {
    if (!first) {
      o << ',';
    }
    first = false;
    const double bps = static_cast<double>(pt.bytes) * 8.0;
    o << '[' << (pt.t_ns / 1000000000.0) << ',' << bps << ']';
  }
  o << "]}";
  return o.str();
}

}  // namespace netpulse
