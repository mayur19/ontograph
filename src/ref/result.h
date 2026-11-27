#pragma once

#include <string>
#include <vector>

#include "model/value.h"

namespace og {

// ResultSet is what both the engine and the reference return. When
// order_cols is non-empty the row order is significant on those columns.
struct ResultSet {
  std::vector<std::string> columns;
  std::vector<std::vector<Value>> rows;
  std::vector<size_t> order_cols;
  std::vector<bool> order_desc;
};

// same_results compares two result sets under the rules of docs/SPEC.md §9:
// equal as bags of rows, and, when ordered, equal on the ORDER BY columns at
// every position. `why` explains the first difference.
bool same_results(const ResultSet& want, const ResultSet& got, std::string& why);

std::string to_json(const ResultSet& r);

}  // namespace og
