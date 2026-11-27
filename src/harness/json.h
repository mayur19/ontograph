// A small JSON reader for fixture and budget files. Numbers keep whether
// they were written with a fraction or exponent, so 3 and 3.0 stay distinct.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "common/status.h"
#include "model/value.h"

namespace og::json {

struct Node {
  enum class Kind { Null, Bool, Int, Double, String, Array, Object } kind = Kind::Null;
  bool b = false;
  int64_t i = 0;
  double d = 0;
  std::string s;
  std::vector<Node> items;
  std::vector<std::pair<std::string, Node>> fields;

  const Node* get(const std::string& key) const;
  double number() const { return kind == Kind::Int ? static_cast<double>(i) : d; }
  Value to_value() const;  // scalars only
};

Result<Node> parse(std::string_view text);
Result<Node> parse_file(const std::string& path);

}  // namespace og::json
