// Value is the dynamically typed scalar stored in object properties and
// produced by queries. Comparison rules are defined in docs/SPEC.md §6.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace og {

enum class ValueKind { Null, Bool, Int, Double, String };

const char* kind_name(ValueKind k);

class Value {
 public:
  Value() = default;
  static Value null() { return Value(); }
  static Value boolean(bool b) { Value v; v.v_ = b; return v; }
  static Value integer(int64_t i) { Value v; v.v_ = i; return v; }
  static Value real(double d) { Value v; v.v_ = d; return v; }
  static Value string(std::string s) { Value v; v.v_ = std::move(s); return v; }

  ValueKind kind() const { return static_cast<ValueKind>(v_.index()); }
  bool is_null() const { return kind() == ValueKind::Null; }
  bool is_numeric() const { return kind() == ValueKind::Int || kind() == ValueKind::Double; }

  bool as_bool() const { return std::get<bool>(v_); }
  int64_t as_int() const { return std::get<int64_t>(v_); }
  double as_double() const { return std::get<double>(v_); }
  double as_number() const { return kind() == ValueKind::Int ? static_cast<double>(as_int()) : as_double(); }
  const std::string& as_string() const { return std::get<std::string>(v_); }

  // to_json renders the value for result files. Doubles always carry a
  // decimal point so a reader can tell 3 from 3.0.
  std::string to_json() const;
  // to_literal renders the value as an OGQL literal.
  std::string to_literal() const;

 private:
  std::variant<std::monostate, bool, int64_t, double, std::string> v_;
};

// total_order sorts any two values: NULL < bool < number < string. It is used
// for ORDER BY, GROUP BY keys and result comparison.
int total_order(const Value& a, const Value& b);

// sql_compare compares two values under three-valued logic. It returns
// nullopt when either side is NULL or the kinds are not comparable.
std::optional<int> sql_compare(const Value& a, const Value& b);

// same_result reports whether two result cells are equal for conformance:
// kinds must match, doubles are equal within a relative tolerance of 1e-9.
bool same_result(const Value& a, const Value& b);

}  // namespace og
