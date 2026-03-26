#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace netpulse {

/// SQLite index for capture files (pcapng). Thread-safe internally.
class StorageIndex {
 public:
  StorageIndex();
  ~StorageIndex();

  StorageIndex(const StorageIndex&) = delete;
  StorageIndex& operator=(const StorageIndex&) = delete;

  bool open(const std::string& db_path);

  /// Register a new rotated capture file.
  std::optional<std::int64_t> insert_capture(const std::string& path, std::int64_t started_ns, std::int64_t ended_ns,
                                             std::uint64_t bytes_on_disk);

  bool list_captures(std::string& out_json) const;

 private:
  struct SqliteDb;
  std::unique_ptr<SqliteDb> db_;
};

}  // namespace netpulse
