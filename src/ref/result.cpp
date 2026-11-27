#include "ref/result.h"

#include <algorithm>

namespace og {
namespace {

bool row_less(const std::vector<Value>& a, const std::vector<Value>& b) {
  for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
    int c = total_order(a[i], b[i]);
    if (c != 0) return c < 0;
  }
  return a.size() < b.size();
}

bool row_same(const std::vector<Value>& a, const std::vector<Value>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (!same_result(a[i], b[i])) return false;
  return true;
}

std::string row_json(const std::vector<Value>& r) {
  std::string s = "[";
  for (size_t i = 0; i < r.size(); ++i) s += (i ? "," : "") + r[i].to_json();
  return s + "]";
}

}  // namespace

bool same_results(const ResultSet& want, const ResultSet& got, std::string& why) {
  if (want.columns.size() != got.columns.size()) {
    why = "column count " + std::to_string(got.columns.size()) + ", want " + std::to_string(want.columns.size());
    return false;
  }
  if (want.rows.size() != got.rows.size()) {
    why = "row count " + std::to_string(got.rows.size()) + ", want " + std::to_string(want.rows.size());
    return false;
  }
  for (size_t i = 0; i < want.rows.size(); ++i) {
    for (size_t c : want.order_cols) {
      if (c >= got.rows[i].size() || !same_result(want.rows[i][c], got.rows[i][c])) {
        why = "row " + std::to_string(i) + " out of order: got " + row_json(got.rows[i]) + ", want " + row_json(want.rows[i]);
        return false;
      }
    }
  }
  auto a = want.rows, b = got.rows;
  std::sort(a.begin(), a.end(), row_less);
  std::sort(b.begin(), b.end(), row_less);
  for (size_t i = 0; i < a.size(); ++i) {
    if (!row_same(a[i], b[i])) {
      why = "row mismatch: got " + row_json(b[i]) + ", want " + row_json(a[i]);
      return false;
    }
  }
  return true;
}

std::string to_json(const ResultSet& r) {
  std::string s = "{\"columns\":[";
  for (size_t i = 0; i < r.columns.size(); ++i) s += (i ? "," : "") + Value::string(r.columns[i]).to_json();
  s += "],\"rows\":[";
  for (size_t i = 0; i < r.rows.size(); ++i) s += (i ? "," : "") + row_json(r.rows[i]);
  return s + "]}";
}

}  // namespace og
