#pragma once

#include <memory>
#include <string>

namespace netpulse {
class Engine;
class StorageIndex;
}  // namespace netpulse

namespace netpulse::desktop {

/// Blocks until the HTTP/WebSocket server stops (libhv run loop).
void run_server(netpulse::Engine& engine, netpulse::StorageIndex& storage, const std::string& static_root,
                const std::string& bind_host, int http_port, int https_port, const std::string& cert_file,
                const std::string& key_file);

}  // namespace netpulse::desktop
