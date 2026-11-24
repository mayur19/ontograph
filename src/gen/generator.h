// Seeded generator for the business object graph (docs/SPEC.md §3).
//
// At scale 1.0 it describes 100,000,000 objects and about 1,000,000,000
// links. Every object and every link list is a pure function of
// (seed, type, index), so a loader can produce any slice independently.
// Links of one type between the same pair of objects are never repeated.
#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "model/schema.h"
#include "storage/record.h"

namespace og {

struct GenConfig {
  uint64_t seed = 1;
  double scale = 0.0001;  // 10,000 objects; 1.0 is the full benchmark size
};

struct GenLink {
  uint64_t src;
  uint16_t link;
  uint64_t dst;
};

class Generator {
 public:
  explicit Generator(GenConfig cfg, const Schema& schema = Schema::business());

  const Schema& schema() const { return schema_; }
  const GenConfig& config() const { return cfg_; }

  uint64_t count(uint16_t type) const { return counts_.at(type); }
  uint64_t first_id(uint16_t type) const { return first_ids_.at(type); }
  uint64_t total_objects() const { return total_; }
  // locate maps a global object id back to (type, index within type).
  std::pair<uint16_t, uint64_t> locate(uint64_t id) const;

  ObjectRecord object(uint16_t type, uint64_t index) const;
  // links_from fills `dst` with the global ids that object `src_index` of
  // spec.from points to under link spec number `spec`.
  void links_from(size_t spec, uint64_t src_index, std::vector<uint64_t>& dst) const;

  void for_each_object(const std::function<void(const ObjectRecord&)>& fn) const;
  void for_each_link(const std::function<void(const GenLink&)>& fn) const;

  // Expected link counts, computed analytically without generating.
  double expected_links(size_t spec) const;
  double expected_total_links() const;
  // average fan-out of a spec seen from the source and from the target side
  double out_degree(size_t spec) const;
  double in_degree(size_t spec) const;

 private:
  uint64_t roots(uint64_t n) const { return n / 10'000 > 0 ? n / 10'000 : 1; }

  GenConfig cfg_;
  const Schema& schema_;
  std::vector<uint64_t> counts_;
  std::vector<uint64_t> first_ids_;
  uint64_t total_ = 0;
};

}  // namespace og
