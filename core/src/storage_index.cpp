#include "netpulse/storage_index.hpp"

#include <sqlite3.h>

#include <mutex>
#include <sstream>

namespace netpulse {

namespace {

std::string json_escape_path(const char* s) {
  std::string o;
  o.push_back('"');
  if (s) {
    for (; *s; ++s) {
      if (*s == '"' || *s == '\\') {
        o.push_back('\\');
      }
      o.push_back(*s);
    }
  }
  o.push_back('"');
  return o;
}

}  // namespace

struct StorageIndex::SqliteDb {
  sqlite3* raw{nullptr};
  std::mutex mu;
};

StorageIndex::StorageIndex() : db_(std::make_unique<SqliteDb>()) {}
StorageIndex::~StorageIndex() {
  if (db_ && db_->raw) {
    sqlite3_close(db_->raw);
    db_->raw = nullptr;
  }
}

bool StorageIndex::open(const std::string& db_path) {
  std::lock_guard<std::mutex> lock(db_->mu);
  if (db_->raw) {
    sqlite3_close(db_->raw);
    db_->raw = nullptr;
  }
  if (sqlite3_open(db_path.c_str(), &db_->raw) != SQLITE_OK) {
    return false;
  }
  const char* schema = R"SQL(
CREATE TABLE IF NOT EXISTS captures (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  path TEXT NOT NULL UNIQUE,
  started_ns INTEGER NOT NULL,
  ended_ns INTEGER NOT NULL,
  bytes_on_disk INTEGER NOT NULL
);
)SQL";
  char* err = nullptr;
  if (sqlite3_exec(db_->raw, schema, nullptr, nullptr, &err) != SQLITE_OK) {
    sqlite3_free(err);
    sqlite3_close(db_->raw);
    db_->raw = nullptr;
    return false;
  }
  return true;
}

std::optional<std::int64_t> StorageIndex::insert_capture(const std::string& path, std::int64_t started_ns,
                                                         std::int64_t ended_ns, std::uint64_t bytes_on_disk) {
  std::lock_guard<std::mutex> lock(db_->mu);
  if (!db_->raw) {
    return std::nullopt;
  }
  sqlite3_stmt* st = nullptr;
  const char* sql = "INSERT INTO captures(path,started_ns,ended_ns,bytes_on_disk) VALUES(?,?,?,?)";
  if (sqlite3_prepare_v2(db_->raw, sql, -1, &st, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }
  sqlite3_bind_text(st, 1, path.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(st, 2, started_ns);
  sqlite3_bind_int64(st, 3, ended_ns);
  sqlite3_bind_int64(st, 4, static_cast<sqlite3_int64>(bytes_on_disk));
  std::optional<std::int64_t> out;
  if (sqlite3_step(st) == SQLITE_DONE) {
    out = sqlite3_last_insert_rowid(db_->raw);
  }
  sqlite3_finalize(st);
  return out;
}

bool StorageIndex::list_captures(std::string& out_json) const {
  std::lock_guard<std::mutex> lock(db_->mu);
  out_json.clear();
  if (!db_->raw) {
    out_json = "[]";
    return false;
  }
  sqlite3_stmt* st = nullptr;
  if (sqlite3_prepare_v2(db_->raw, "SELECT id,path,started_ns,ended_ns,bytes_on_disk FROM captures ORDER BY id DESC",
                         -1, &st, nullptr) != SQLITE_OK) {
    out_json = "[]";
    return false;
  }
  std::ostringstream o;
  o << '[';
  bool first = true;
  while (sqlite3_step(st) == SQLITE_ROW) {
    if (!first) {
      o << ',';
    }
    first = false;
    const char* p = reinterpret_cast<const char*>(sqlite3_column_text(st, 1));
    o << "{\"id\":" << sqlite3_column_int64(st, 0) << ",\"path\":" << json_escape_path(p)
      << ",\"started_ns\":" << sqlite3_column_int64(st, 2) << ",\"ended_ns\":" << sqlite3_column_int64(st, 3)
      << ",\"bytes_on_disk\":" << sqlite3_column_int64(st, 4) << '}';
  }
  sqlite3_finalize(st);
  o << ']';
  out_json = o.str();
  return true;
}

}  // namespace netpulse
