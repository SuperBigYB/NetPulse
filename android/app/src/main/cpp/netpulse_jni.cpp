#include <jni.h>

#include <atomic>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::atomic<std::uint64_t> g_packets{0};
std::atomic<std::uint64_t> g_bytes{0};
std::mutex g_mu;
std::unordered_map<std::string, std::uint64_t> g_by_label;

void feed_ip_l3(const std::uint8_t* ip, std::size_t len) {
  g_packets.fetch_add(1, std::memory_order_relaxed);
  g_bytes.fetch_add(len, std::memory_order_relaxed);
  std::string lab = "L3";
  if (len > 20 && (ip[0] >> 4) == 4) {
    const std::uint8_t proto = ip[9];
    if (proto == 6) {
      lab = "TCP";
    } else if (proto == 17) {
      lab = "UDP";
    } else {
      lab = "IPv4_other";
    }
  } else if (len > 40 && (ip[0] >> 4) == 6) {
    lab = "IPv6";
  }
  std::lock_guard<std::mutex> lock(g_mu);
  g_by_label[lab]++;
}

}  // namespace

extern "C" JNIEXPORT void JNICALL Java_com_netpulse_app_NativeEngine_nativeReset(JNIEnv*, jclass) {
  g_packets.store(0);
  g_bytes.store(0);
  std::lock_guard<std::mutex> lock(g_mu);
  g_by_label.clear();
}

extern "C" JNIEXPORT void JNICALL Java_com_netpulse_app_NativeEngine_nativeFeedPacket(JNIEnv* env, jclass, jbyteArray arr,
                                                                                      jint len, jlong /*tsNs*/) {
  if (!arr || len <= 0) {
    return;
  }
  std::vector<std::uint8_t> buf(static_cast<std::size_t>(len));
  env->GetByteArrayRegion(arr, 0, len, reinterpret_cast<jbyte*>(buf.data()));
  if (env->ExceptionCheck()) {
    return;
  }
  feed_ip_l3(buf.data(), buf.size());
}

extern "C" JNIEXPORT jstring JNICALL Java_com_netpulse_app_NativeEngine_nativeStatsJson(JNIEnv* env, jclass) {
  std::ostringstream o;
  o << "{\"ok\":true,\"ndpi_enabled\":false,\"packets\":" << g_packets.load(std::memory_order_relaxed) << ",\"bytes\":"
    << g_bytes.load(std::memory_order_relaxed) << ",\"flows_active\":0,\"by_proto\":{";
  bool first = true;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    for (const auto& [k, v] : g_by_label) {
      if (!first) {
        o << ',';
      }
      first = false;
      o << '"';
      for (char c : k) {
        if (c == '"' || c == '\\') {
          o << '\\';
        }
        o << c;
      }
      o << "\":" << v;
    }
  }
  o << "},\"rate_bps_series\":[]}";
  const std::string s = o.str();
  return env->NewStringUTF(s.c_str());
}
