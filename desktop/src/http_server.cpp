#include "http_server.hpp"

#include "netpulse/engine.hpp"
#include "netpulse/storage_index.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <vector>

#include "hv/EventLoop.h"
#include "hv/HttpServer.h"
#include "hv/WebSocketServer.h"
#include "hv/hasync.h"
#include "hv/hssl.h"
#include "hv/htime.h"
#include "hv/hthread.h"

using namespace hv;

namespace netpulse::desktop {

namespace {

std::mutex g_ws_mu;
std::vector<WebSocketChannelPtr> g_ws_clients;
TimerID g_broadcast_timer = INVALID_TIMER_ID;
netpulse::Engine* g_engine = nullptr;

void broadcast_stats() {
  if (!g_engine) {
    return;
  }
  const std::string j = g_engine->stats_json();
  std::lock_guard<std::mutex> lock(g_ws_mu);
  for (auto it = g_ws_clients.begin(); it != g_ws_clients.end();) {
    const auto& ch = *it;
    if (!ch || !ch->isConnected()) {
      it = g_ws_clients.erase(it);
      continue;
    }
    ch->send(j);
    ++it;
  }
}

}  // namespace

void run_server(Engine& engine, StorageIndex& storage, const std::string& static_root, const std::string& bind_host,
                int http_port, int https_port, const std::string& cert_file, const std::string& key_file) {
  g_engine = &engine;

  HttpService router;
  router.AllowCORS();

  router.GET("/api/health", [](HttpRequest* req, HttpResponse* resp) {
    (void)req;
    resp->String(R"({"ok":true,"service":"netpulse-desktop"})");
    return 200;
  });

  router.GET("/api/stats", [&engine](HttpRequest* req, HttpResponse* resp) {
    (void)req;
    resp->headers["Content-Type"] = "application/json; charset=utf-8";
    resp->body = engine.stats_json();
    return 200;
  });

  router.GET("/api/captures", [&storage](HttpRequest* req, HttpResponse* resp) {
    (void)req;
    std::string j;
    storage.list_captures(j);
    resp->headers["Content-Type"] = "application/json; charset=utf-8";
    resp->body = std::move(j);
    return 200;
  });

  if (!static_root.empty() && std::filesystem::exists(static_root)) {
    router.Static("/", static_root.c_str());
  }

  WebSocketService ws;
  ws.onopen = [](const WebSocketChannelPtr& channel, const HttpRequestPtr& req) {
    (void)req;
    std::lock_guard<std::mutex> lock(g_ws_mu);
    g_ws_clients.push_back(channel);
    if (g_broadcast_timer == INVALID_TIMER_ID) {
      g_broadcast_timer = setInterval(1000, [](TimerID) { broadcast_stats(); });
    }
  };
  ws.onclose = [](const WebSocketChannelPtr& channel) {
    std::lock_guard<std::mutex> lock(g_ws_mu);
    for (auto it = g_ws_clients.begin(); it != g_ws_clients.end(); ++it) {
      if (*it == channel) {
        g_ws_clients.erase(it);
        break;
      }
    }
    if (g_ws_clients.empty() && g_broadcast_timer != INVALID_TIMER_ID) {
      killTimer(g_broadcast_timer);
      g_broadcast_timer = INVALID_TIMER_ID;
    }
  };

  WebSocketServer server;
  server.registerHttpService(&router);
  server.registerWebSocketService(&ws);
  server.setHost(bind_host.c_str());
  server.setPort(http_port, https_port > 0 ? https_port : 0);

  if (https_port > 0 && !cert_file.empty() && !key_file.empty()) {
    hssl_ctx_opt_t param{};
    std::memset(&param, 0, sizeof(param));
    param.crt_file = cert_file.c_str();
    param.key_file = key_file.c_str();
    param.endpoint = HSSL_SERVER;
    if (server.newSslCtx(&param) != 0) {
      fprintf(stderr, "netpulse: TLS init failed, continuing HTTP only\n");
      server.setPort(http_port, 0);
    }
  }

  server.setThreadNum(2);
  std::string addr = bind_host + ":" + std::to_string(http_port);
  server.run(addr.c_str(), true);
  hv::async::cleanup();

  if (g_broadcast_timer != INVALID_TIMER_ID) {
    killTimer(g_broadcast_timer);
    g_broadcast_timer = INVALID_TIMER_ID;
  }
  g_ws_clients.clear();
  g_engine = nullptr;
}

}  // namespace netpulse::desktop
