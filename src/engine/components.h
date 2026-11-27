// Internal building blocks of the engine. Each one is a stub; see the task
// ids for what has to be built.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "common/status.h"
#include "storage/page_file.h"

namespace og {

// BufferPool caches pages with a clock replacement policy (OG-101).
class BufferPool {
 public:
  explicit BufferPool(PageFile& file, uint64_t bytes) : file_(file), bytes_(bytes) {}
  Status pin(uint64_t, Page*&) { return not_implemented("OG-101", "buffer pool"); }
  void unpin(uint64_t, bool) {}

 private:
  PageFile& file_;
  uint64_t bytes_;
};

// BTree maps byte-string keys to 64-bit values (OG-130..OG-137). Used for the
// primary object index, secondary property indexes and the type catalog.
class BTree {
 public:
  Status insert(std::string_view, uint64_t) { return not_implemented("OG-131", "B+tree insert"); }
  Status erase(std::string_view) { return not_implemented("OG-133", "B+tree delete"); }
  Result<uint64_t> get(std::string_view) const { return not_implemented("OG-130", "B+tree lookup"); }
  Status scan(std::string_view, std::string_view, std::vector<uint64_t>&) const {
    return not_implemented("OG-132", "B+tree range scan");
  }
};

// AdjacencyStore keeps per-object, per-link-type neighbour lists in both
// directions, with overflow chains for high-degree objects (OG-150..OG-156).
class AdjacencyStore {
 public:
  Status neighbors(uint64_t, uint16_t, bool, std::vector<uint64_t>&) const {
    return not_implemented("OG-150", "adjacency lists");
  }
};

// Wal is the write-ahead log (OG-140..OG-148).
class Wal {
 public:
  Result<uint64_t> append(std::string_view) { return not_implemented("OG-140", "write-ahead log"); }
  Status flush(uint64_t) { return not_implemented("OG-141", "group commit"); }
};

// Recovery replays the log after a crash (OG-145).
inline Status recover(const std::string&) { return not_implemented("OG-145", "crash recovery"); }

// Statistics feed the cost model (OG-310..OG-314).
struct Statistics {
  Status refresh() { return not_implemented("OG-310", "planner statistics"); }
};

}  // namespace og
