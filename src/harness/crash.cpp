#include "harness/crash.h"

#include <cstdlib>
#include <map>
#include <mutex>
#include <unistd.h>

namespace og {

const std::vector<WritePoint>& write_points() {
  static const std::vector<WritePoint> kPoints = {
      {"WP01", "wal.append.begin", "before the first byte of a log record is written"},
      {"WP02", "wal.append.torn", "after half of a log record is written"},
      {"WP03", "wal.append.end", "after a log record is fully written, before fsync"},
      {"WP04", "wal.fsync.before", "just before the log is fsynced"},
      {"WP05", "wal.fsync.after", "just after the log is fsynced"},
      {"WP06", "wal.segment.rotate", "between closing one log segment and opening the next"},
      {"WP07", "wal.commit.write", "after the commit record is written, before fsync"},
      {"WP08", "wal.commit.durable", "after the commit record is durable, before readers can see the commit"},
      {"WP09", "page.write.before", "before a data page is written back"},
      {"WP10", "page.write.torn", "after half of a data page is written"},
      {"WP11", "page.write.after", "after a data page is written, before fsync"},
      {"WP12", "page.fsync", "after the data file is fsynced"},
      {"WP13", "meta.write", "while the meta page is rewritten"},
      {"WP14", "freelist.update", "between unlinking a page from the free list and using it"},
      {"WP15", "btree.split.left", "after the left half of a split node is written"},
      {"WP16", "btree.split.right", "after the right half is written, before the parent is updated"},
      {"WP17", "btree.split.parent", "after the parent of a split is updated"},
      {"WP18", "btree.merge", "in the middle of merging two underfull nodes"},
      {"WP19", "adjacency.append", "after appending to an outbound neighbour list"},
      {"WP20", "adjacency.overflow", "after allocating an overflow page for a high-degree object"},
      {"WP21", "adjacency.reverse", "after the outbound list is updated, before the inbound list"},
      {"WP22", "version.install", "after a new object version is linked into its chain"},
      {"WP23", "commit.publish", "after the commit timestamp is published to the version table"},
      {"WP24", "gc.prune", "while old versions are being pruned"},
      {"WP25", "checkpoint.begin", "after the checkpoint start record is written"},
      {"WP26", "checkpoint.flush", "half way through flushing dirty pages"},
      {"WP27", "checkpoint.end", "after the checkpoint end record is written"},
      {"WP28", "checkpoint.truncate", "while old log segments are deleted"},
      {"WP29", "stats.write", "while planner statistics are persisted"},
      {"WP30", "index.insert", "after a secondary index entry is added for a new value"},
      {"WP31", "index.delete", "after a secondary index entry for an old value is removed"},
      {"WP32", "recovery.redo", "half way through redo during recovery"},
      {"WP33", "recovery.undo", "half way through undo of uncommitted work during recovery"},
  };
  return kPoints;
}

namespace crash {
namespace {

std::mutex mu;
std::map<std::string, uint64_t> counts;
std::string armed;
uint64_t armed_nth = 0;

}  // namespace

void arm(const std::string& name, uint64_t nth) {
  std::lock_guard<std::mutex> lock(mu);
  armed = name;
  armed_nth = nth == 0 ? 1 : nth;
}

void arm_from_env() {
  const char* v = std::getenv("OG_CRASH_AT");
  if (!v || !*v) return;
  std::string s(v);
  uint64_t nth = 1;
  auto colon = s.find(':');
  if (colon != std::string::npos) {
    nth = std::strtoull(s.c_str() + colon + 1, nullptr, 10);
    s.resize(colon);
  }
  arm(s, nth);
}

void point(const char* name) {
  std::lock_guard<std::mutex> lock(mu);
  uint64_t n = ++counts[name];
  if (!armed.empty() && armed == name && n == armed_nth) _exit(137);
}

uint64_t hits(const std::string& name) {
  std::lock_guard<std::mutex> lock(mu);
  auto it = counts.find(name);
  return it == counts.end() ? 0 : it->second;
}

void reset_hits() {
  std::lock_guard<std::mutex> lock(mu);
  counts.clear();
}

}  // namespace crash
}  // namespace og
