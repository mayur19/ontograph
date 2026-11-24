#include "model/value.h"

#include <cmath>
#include <cstdio>

namespace og {

const char* kind_name(ValueKind k) {
  switch (k) {
    case ValueKind::Null: return "null";
    case ValueKind::Bool: return "bool";
    case ValueKind::Int: return "int";
    case ValueKind::Double: return "double";
    case ValueKind::String: return "string";
  }
  return "?";
}

namespace {

std::string quote(const std::string& s, char q) {
  std::string out(1, q);
  for (char c : s) {
    if (c == q) {
      out += (q == '\'') ? "''" : "\\\"";
    } else if (q == '"' && c == '\\') {
      out += "\\\\";
    } else if (q == '"' && static_cast<unsigned char>(c) < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\u%04x", c);
      out += buf;
    } else {
      out += c;
    }
  }
  out += q;
  return out;
}

std::string format_double(double d) {
  if (std::isnan(d)) return "null";
  if (std::isinf(d)) return d > 0 ? "1e308" : "-1e308";
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.17g", d);
  std::string s(buf);
  if (s.find_first_of(".eE") == std::string::npos) s += ".0";
  return s;
}

int rank(ValueKind k) {
  switch (k) {
    case ValueKind::Null: return 0;
    case ValueKind::Bool: return 1;
    case ValueKind::Int:
    case ValueKind::Double: return 2;
    case ValueKind::String: return 3;
  }
  return 4;
}

int cmp_numbers(const Value& a, const Value& b) {
  if (a.kind() == ValueKind::Int && b.kind() == ValueKind::Int) {
    return a.as_int() < b.as_int() ? -1 : (a.as_int() > b.as_int() ? 1 : 0);
  }
  double x = a.as_number(), y = b.as_number();
  return x < y ? -1 : (x > y ? 1 : 0);
}

}  // namespace

std::string Value::to_json() const {
  switch (kind()) {
    case ValueKind::Null: return "null";
    case ValueKind::Bool: return as_bool() ? "true" : "false";
    case ValueKind::Int: return std::to_string(as_int());
    case ValueKind::Double: return format_double(as_double());
    case ValueKind::String: return quote(as_string(), '"');
  }
  return "null";
}

std::string Value::to_literal() const {
  switch (kind()) {
    case ValueKind::Null: return "NULL";
    case ValueKind::Bool: return as_bool() ? "TRUE" : "FALSE";
    case ValueKind::Int: return std::to_string(as_int());
    case ValueKind::Double: return format_double(as_double());
    case ValueKind::String: return quote(as_string(), '\'');
  }
  return "NULL";
}

int total_order(const Value& a, const Value& b) {
  int ra = rank(a.kind()), rb = rank(b.kind());
  if (ra != rb) return ra < rb ? -1 : 1;
  switch (a.kind()) {
    case ValueKind::Null: return 0;
    case ValueKind::Bool: return static_cast<int>(a.as_bool()) - static_cast<int>(b.as_bool());
    case ValueKind::Int:
    case ValueKind::Double: return cmp_numbers(a, b);
    case ValueKind::String: {
      int c = a.as_string().compare(b.as_string());
      return c < 0 ? -1 : (c > 0 ? 1 : 0);
    }
  }
  return 0;
}

std::optional<int> sql_compare(const Value& a, const Value& b) {
  if (a.is_null() || b.is_null()) return std::nullopt;
  if (a.is_numeric() && b.is_numeric()) return cmp_numbers(a, b);
  if (a.kind() != b.kind()) return std::nullopt;
  return total_order(a, b);
}

bool same_result(const Value& a, const Value& b) {
  if (a.kind() != b.kind()) return false;
  if (a.kind() != ValueKind::Double) return total_order(a, b) == 0;
  double x = a.as_double(), y = b.as_double();
  if (x == y) return true;
  double scale = std::fmax(std::fabs(x), std::fabs(y));
  return std::fabs(x - y) <= 1e-9 * scale;
}

}  // namespace og
