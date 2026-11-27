// Seeded random query generator for conformance runs (docs/BARS.md §2).
//
// Query i of seed s is always the same text. Literals are drawn from real
// generated objects so filters select something, and each pattern's
// estimated binding count is kept under a cap so the reference evaluator
// can answer it. Ordered queries sort on every returned column, so the
// expected order is unique.
#pragma once

#include <cstdint>

#include "gen/generator.h"
#include "query/ast.h"

namespace og {

struct QGenConfig {
  uint64_t seed = 7;
  double max_bindings = 400'000;         // aggregate queries
  double max_rows_unlimited = 100'000;   // projections without LIMIT
};

class QueryGenerator {
 public:
  QueryGenerator(const Generator& data, QGenConfig cfg) : data_(data), cfg_(cfg) {}
  q::Query make(uint64_t index) const;

 private:
  const Generator& data_;
  QGenConfig cfg_;
};

}  // namespace og
