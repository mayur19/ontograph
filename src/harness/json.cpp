#include "harness/json.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace og::json {
namespace {

class Reader {
 public:
  explicit Reader(std::string_view s) : s_(s) {}

  Result<Node> document() {
    auto n = value(0);
    if (!n.is_ok()) return n;
    ws();
    if (i_ != s_.size()) return err("trailing characters");
    return n;
  }

 private:
  Status err(const std::string& m) const { return Status(Code::Syntax, "json: " + m + " at offset " + std::to_string(i_)); }
  void ws() {
    while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_;
  }
  bool lit(std::string_view w) {
    if (s_.substr(i_, w.size()) != w) return false;
    i_ += w.size();
    return true;
  }

  Result<Node> value(int depth) {
    if (depth > 64) return err("nesting too deep");
    ws();
    if (i_ >= s_.size()) return err("unexpected end");
    Node n;
    char c = s_[i_];
    if (c == '{') {
      n.kind = Node::Kind::Object;
      ++i_;
      ws();
      if (i_ < s_.size() && s_[i_] == '}') { ++i_; return n; }
      while (true) {
        ws();
        auto k = string();
        if (!k.is_ok()) return k.status();
        ws();
        if (i_ >= s_.size() || s_[i_] != ':') return err("expected ':'");
        ++i_;
        auto v = value(depth + 1);
        if (!v.is_ok()) return v;
        n.fields.emplace_back(k.value(), std::move(v.value()));
        ws();
        if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
        if (i_ < s_.size() && s_[i_] == '}') { ++i_; return n; }
        return err("expected ',' or '}'");
      }
    }
    if (c == '[') {
      n.kind = Node::Kind::Array;
      ++i_;
      ws();
      if (i_ < s_.size() && s_[i_] == ']') { ++i_; return n; }
      while (true) {
        auto v = value(depth + 1);
        if (!v.is_ok()) return v;
        n.items.push_back(std::move(v.value()));
        ws();
        if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return n; }
        return err("expected ',' or ']'");
      }
    }
    if (c == '"') {
      auto str = string();
      if (!str.is_ok()) return str.status();
      n.kind = Node::Kind::String;
      n.s = str.value();
      return n;
    }
    if (lit("true")) { n.kind = Node::Kind::Bool; n.b = true; return n; }
    if (lit("false")) { n.kind = Node::Kind::Bool; return n; }
    if (lit("null")) return n;
    return number();
  }

  Result<Node> number() {
    size_t start = i_;
    if (i_ < s_.size() && s_[i_] == '-') ++i_;
    bool frac = false;
    while (i_ < s_.size()) {
      char c = s_[i_];
      if (std::isdigit(static_cast<unsigned char>(c))) { ++i_; continue; }
      if (c == '.' || c == 'e' || c == 'E' || ((c == '+' || c == '-') && frac)) { frac = true; ++i_; continue; }
      break;
    }
    if (i_ == start) return err("unexpected character");
    std::string text(s_.substr(start, i_ - start));
    Node n;
    if (frac) {
      n.kind = Node::Kind::Double;
      n.d = std::strtod(text.c_str(), nullptr);
    } else {
      errno = 0;
      n.kind = Node::Kind::Int;
      n.i = std::strtoll(text.c_str(), nullptr, 10);
      if (errno == ERANGE) return err("integer out of range");
    }
    return n;
  }

  Result<std::string> string() {
    if (i_ >= s_.size() || s_[i_] != '"') return err("expected string");
    ++i_;
    std::string out;
    while (i_ < s_.size()) {
      char c = s_[i_++];
      if (c == '"') return out;
      if (c != '\\') { out += c; continue; }
      if (i_ >= s_.size()) break;
      char e = s_[i_++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u': {
          if (i_ + 4 > s_.size()) return err("short \\u escape");
          unsigned cp = static_cast<unsigned>(std::strtoul(std::string(s_.substr(i_, 4)).c_str(), nullptr, 16));
          i_ += 4;
          if (cp < 0x80) out += static_cast<char>(cp);
          else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
          else { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
          break;
        }
        default: return err("bad escape");
      }
    }
    return err("unterminated string");
  }

  std::string_view s_;
  size_t i_ = 0;
};

}  // namespace

const Node* Node::get(const std::string& key) const {
  for (const auto& [k, v] : fields)
    if (k == key) return &v;
  return nullptr;
}

Value Node::to_value() const {
  switch (kind) {
    case Kind::Bool: return Value::boolean(b);
    case Kind::Int: return Value::integer(i);
    case Kind::Double: return Value::real(d);
    case Kind::String: return Value::string(s);
    default: return Value::null();
  }
}

Result<Node> parse(std::string_view text) { return Reader(text).document(); }

Result<Node> parse_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return Status(Code::IoError, "cannot read " + path);
  std::stringstream ss;
  ss << in.rdbuf();
  return parse(ss.str());
}

}  // namespace og::json
