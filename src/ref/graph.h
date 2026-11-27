// In-memory graph used by the reference evaluator. It is deliberately
// simple: hash maps of adjacency lists, no indexes, no statistics. It only
// has to be obviously correct, never fast.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/status.h"
#include "gen/generator.h"
#include "model/schema.h"
#include "query/ast.h"

namespace og::ref {

struct Object {
  uint64_t id;
  uint16_t type;
  std::vector<Value> props;  // indexed by the type's property order
};

class Graph {
 public:
  explicit Graph(const Schema& schema = Schema::business()) : schema_(&schema) {}

  const Schema& schema() const { return *schema_; }
  Status add_object(uint64_t id, uint16_t type, std::vector<Value> props);
  Status add_link(uint64_t src, uint16_t link, uint64_t dst);

  const Object* find(uint64_t id) const;
  const std::vector<Object>& objects() const { return objects_; }
  const std::vector<uint64_t>& neighbors(uint64_t id, uint16_t link, q::Dir dir) const;
  size_t link_count() const { return links_; }

 private:
  static uint64_t key(uint64_t id, uint16_t link) { return (id << 6) | link; }

  const Schema* schema_;
  std::vector<Object> objects_;
  std::unordered_map<uint64_t, size_t> by_id_;
  std::unordered_map<uint64_t, std::vector<uint64_t>> out_;
  std::unordered_map<uint64_t, std::vector<uint64_t>> in_;
  size_t links_ = 0;
};

// build_graph materialises a generated data set. Only sensible at small
// scales: 0.001 is 100,000 objects and roughly a million links.
Result<Graph> build_graph(const Generator& gen);

}  // namespace og::ref
