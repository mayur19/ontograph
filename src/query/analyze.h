// Semantic analysis: binds variables to types, checks properties and link
// types against the schema, infers expression kinds and resolves ORDER BY
// items to output columns (docs/SPEC.md §5).
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "common/status.h"
#include "model/schema.h"
#include "query/ast.h"

namespace og::q {

struct Analysis {
  std::vector<std::optional<uint16_t>> node_types;  // per pattern node
  std::vector<uint16_t> edge_links;                 // per pattern edge
  std::map<std::string, size_t> var_index;          // variable -> node index
  bool aggregate = false;                           // any aggregate in RETURN
  std::vector<bool> item_is_agg;
  std::vector<std::string> columns;
  std::vector<size_t> order_cols;
  std::vector<bool> order_desc;
};

Result<Analysis> analyze(const Query& q, const Schema& schema);

}  // namespace og::q
