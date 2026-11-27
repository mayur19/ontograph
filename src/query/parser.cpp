#include "query/parser.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <string>
#include <vector>

namespace og::q {
namespace {

enum class Tok { Ident, Keyword, Int, Float, String, Punct, End };

struct Token {
  Tok kind;
  std::string text;  // keywords are upper-cased
  size_t pos;
  std::string raw;   // text as written
};

const char* const kKeywords[] = {"MATCH", "WHERE", "RETURN", "ORDER", "BY",       "ASC",    "DESC",  "LIMIT",
                                 "AND",   "OR",    "NOT",    "IS",    "NULL",     "IN",     "TRUE",  "FALSE",
                                 "DISTINCT", "AS", "OPTIONAL", "EXISTS", "WITH", "HAVING", "UNION", "SKIP"};

bool is_keyword(const std::string& up) {
  for (const char* k : kKeywords)
    if (up == k) return true;
  return false;
}

Status syntax(size_t pos, const std::string& msg) {
  return Status(Code::Syntax, msg + " at offset " + std::to_string(pos));
}

Result<std::vector<Token>> lex(std::string_view s) {
  std::vector<Token> out;
  size_t i = 0;
  while (i < s.size()) {
    char c = s[i];
    if (std::isspace(static_cast<unsigned char>(c))) {
      ++i;
      continue;
    }
    size_t start = i;
    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
      while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '_')) ++i;
      std::string word(s.substr(start, i - start));
      std::string up = word;
      for (char& ch : up) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
      if (is_keyword(up)) out.push_back({Tok::Keyword, up, start, word});
      else out.push_back({Tok::Ident, word, start, word});
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(c))) {
      while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
      bool is_float = false;
      if (i + 1 < s.size() && s[i] == '.' && std::isdigit(static_cast<unsigned char>(s[i + 1]))) {
        is_float = true;
        ++i;
        while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
      }
      if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        size_t j = i + 1;
        if (j < s.size() && (s[j] == '+' || s[j] == '-')) ++j;
        if (j < s.size() && std::isdigit(static_cast<unsigned char>(s[j]))) {
          is_float = true;
          i = j;
          while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
        }
      }
      out.push_back({is_float ? Tok::Float : Tok::Int, std::string(s.substr(start, i - start)), start, ""});
      continue;
    }
    if (c == '\'') {
      std::string text;
      ++i;
      while (true) {
        if (i >= s.size()) return syntax(start, "unterminated string");
        if (s[i] == '\'') {
          if (i + 1 < s.size() && s[i + 1] == '\'') {
            text += '\'';
            i += 2;
            continue;
          }
          ++i;
          break;
        }
        text += s[i++];
      }
      out.push_back({Tok::String, text, start, ""});
      continue;
    }
    static const char* const two[] = {"<=", ">=", "<>", ".."};
    bool matched = false;
    for (const char* t : two) {
      if (s.substr(i, 2) == t) {
        out.push_back({Tok::Punct, t, start, ""});
        i += 2;
        matched = true;
        break;
      }
    }
    if (matched) continue;
    if (std::string("()[]{}:,.-<>=*+/%").find(c) != std::string::npos) {
      out.push_back({Tok::Punct, std::string(1, c), start, ""});
      ++i;
      continue;
    }
    return syntax(start, std::string("unexpected character '") + c + "'");
  }
  out.push_back({Tok::End, "", s.size(), ""});
  return out;
}

class Parser {
 public:
  explicit Parser(std::vector<Token> toks) : t_(std::move(toks)) {}

  Result<Query> query() {
    Query q;
    if (peek_kw("OPTIONAL")) return not_implemented("OG-232", "OPTIONAL MATCH");
    if (Status s = expect_kw("MATCH"); !s.is_ok()) return s;
    if (Status s = pattern(q.pattern); !s.is_ok()) return s;
    if (peek_kw("MATCH") || peek_kw("OPTIONAL") || peek_punct(","))
      return not_implemented("OG-231", "multiple MATCH patterns");
    if (accept_kw("WHERE")) {
      auto e = expr();
      if (!e.is_ok()) return e.status();
      q.where = e.value();
    }
    if (peek_kw("WITH")) return not_implemented("OG-236", "WITH pipelines");
    if (Status s = expect_kw("RETURN"); !s.is_ok()) return s;
    q.distinct = accept_kw("DISTINCT");
    do {
      auto e = expr();
      if (!e.is_ok()) return e.status();
      ReturnItem item{e.value(), ""};
      if (accept_kw("AS")) {
        if (cur().kind != Tok::Ident) return syntax(cur().pos, "expected alias after AS");
        item.alias = next().text;
      }
      q.items.push_back(std::move(item));
    } while (accept_punct(","));
    if (peek_kw("HAVING")) return not_implemented("OG-234", "HAVING");
    if (accept_kw("ORDER")) {
      if (Status s = expect_kw("BY"); !s.is_ok()) return s;
      do {
        OrderItem o;
        if (cur().kind == Tok::Int) {
          o.position = std::atoi(next().text.c_str());
          if (o.position <= 0) return syntax(cur().pos, "ORDER BY position must be positive");
        } else if (cur().kind == Tok::Ident && !(peek_punct_at(1, ".") || peek_punct_at(1, "("))) {
          o.alias = next().text;
        } else {
          auto e = expr();
          if (!e.is_ok()) return e.status();
          o.expr = e.value();
        }
        if (accept_kw("DESC")) o.desc = true;
        else accept_kw("ASC");
        q.order.push_back(std::move(o));
      } while (accept_punct(","));
    }
    if (peek_kw("SKIP")) return not_implemented("OG-235", "SKIP");
    if (accept_kw("LIMIT")) {
      if (cur().kind != Tok::Int) return syntax(cur().pos, "LIMIT needs a non-negative integer");
      q.limit = std::strtoll(next().text.c_str(), nullptr, 10);
    }
    if (peek_kw("UNION")) return not_implemented("OG-237", "UNION");
    if (cur().kind != Tok::End) return syntax(cur().pos, "unexpected '" + cur().text + "'");
    return q;
  }

 private:
  const Token& cur() const { return t_[i_]; }
  const Token& next() { return t_[i_ < t_.size() - 1 ? i_++ : i_]; }
  bool peek_kw(const char* k) const { return cur().kind == Tok::Keyword && cur().text == k; }
  bool peek_punct(const char* p) const { return cur().kind == Tok::Punct && cur().text == p; }
  bool peek_punct_at(size_t ahead, const char* p) const {
    size_t j = i_ + ahead;
    return j < t_.size() && t_[j].kind == Tok::Punct && t_[j].text == p;
  }
  // name accepts an identifier or a keyword used as a name, so a type
  // called Order or a property called desc still works after ':' or '.'.
  bool is_name() const { return cur().kind == Tok::Ident || cur().kind == Tok::Keyword; }
  std::string take_name() {
    std::string raw = cur().raw.empty() ? cur().text : cur().raw;
    next();
    return raw;
  }
  bool accept_kw(const char* k) {
    if (!peek_kw(k)) return false;
    ++i_;
    return true;
  }
  bool accept_punct(const char* p) {
    if (!peek_punct(p)) return false;
    ++i_;
    return true;
  }
  Status expect_kw(const char* k) {
    if (accept_kw(k)) return Status::ok();
    return syntax(cur().pos, std::string("expected ") + k);
  }
  Status expect_punct(const char* p) {
    if (accept_punct(p)) return Status::ok();
    return syntax(cur().pos, std::string("expected '") + p + "'");
  }

  Status node(NodePat& n) {
    if (Status s = expect_punct("("); !s.is_ok()) return s;
    if (cur().kind == Tok::Ident) n.var = next().text;
    else n.var = "_n" + std::to_string(anon_++);
    if (accept_punct(":")) {
      if (!is_name()) return syntax(cur().pos, "expected type name");
      n.type = take_name();
    }
    if (peek_punct("{")) return not_implemented("OG-233", "inline property maps in patterns");
    return expect_punct(")");
  }

  Status edge(EdgePat& e) {
    bool in = accept_punct("<");
    if (Status s = expect_punct("-"); !s.is_ok()) return s;
    if (Status s = expect_punct("["); !s.is_ok()) return s;
    if (cur().kind == Tok::Ident) return not_implemented("OG-238", "named links");
    if (Status s = expect_punct(":"); !s.is_ok()) return s;
    if (!is_name()) return syntax(cur().pos, "expected link type");
    e.link = take_name();
    if (accept_punct("*")) {
      if (cur().kind != Tok::Int) return syntax(cur().pos, "expected minimum hop count");
      e.min_hops = std::atoi(next().text.c_str());
      if (Status s = expect_punct(".."); !s.is_ok()) return s;
      if (cur().kind != Tok::Int) return syntax(cur().pos, "expected maximum hop count");
      e.max_hops = std::atoi(next().text.c_str());
      if (e.min_hops < 0 || e.max_hops < e.min_hops || e.max_hops > 16)
        return syntax(cur().pos, "hop range must satisfy 0 <= min <= max <= 16");
    }
    if (Status s = expect_punct("]"); !s.is_ok()) return s;
    if (Status s = expect_punct("-"); !s.is_ok()) return s;
    bool out = accept_punct(">");
    if (in == out) return syntax(cur().pos, "a link needs exactly one direction");
    e.dir = out ? Dir::Out : Dir::In;
    return Status::ok();
  }

  Status pattern(Pattern& p) {
    NodePat first;
    if (Status s = node(first); !s.is_ok()) return s;
    p.nodes.push_back(first);
    while (peek_punct("-") || peek_punct("<")) {
      EdgePat e;
      if (Status s = edge(e); !s.is_ok()) return s;
      NodePat n;
      if (Status s = node(n); !s.is_ok()) return s;
      p.edges.push_back(e);
      p.nodes.push_back(n);
    }
    return Status::ok();
  }

  Result<ExprPtr> expr() { return or_expr(); }

  Result<ExprPtr> or_expr() {
    auto l = and_expr();
    if (!l.is_ok()) return l;
    ExprPtr acc = l.value();
    while (accept_kw("OR")) {
      auto r = and_expr();
      if (!r.is_ok()) return r;
      acc = logical(ExprKind::Or, acc, r.value());
    }
    return acc;
  }

  Result<ExprPtr> and_expr() {
    auto l = not_expr();
    if (!l.is_ok()) return l;
    ExprPtr acc = l.value();
    while (accept_kw("AND")) {
      auto r = not_expr();
      if (!r.is_ok()) return r;
      acc = logical(ExprKind::And, acc, r.value());
    }
    return acc;
  }

  Result<ExprPtr> not_expr() {
    if (accept_kw("NOT")) {
      auto e = not_expr();
      if (!e.is_ok()) return e;
      return not_(e.value());
    }
    return comparison();
  }

  Result<ExprPtr> comparison() {
    auto l = primary();
    if (!l.is_ok()) return l;
    static const std::pair<const char*, CmpOp> ops[] = {{"=", CmpOp::Eq}, {"<>", CmpOp::Ne}, {"<=", CmpOp::Le},
                                                        {">=", CmpOp::Ge}, {"<", CmpOp::Lt},  {">", CmpOp::Gt}};
    for (const auto& [text, op] : ops) {
      if (accept_punct(text)) {
        auto r = primary();
        if (!r.is_ok()) return r;
        return cmp(op, l.value(), r.value());
      }
    }
    if (accept_kw("IS")) {
      bool neg = accept_kw("NOT");
      if (Status s = expect_kw("NULL"); !s.is_ok()) return s;
      return is_null(l.value(), neg);
    }
    if (accept_kw("IN")) {
      if (Status s = expect_punct("["); !s.is_ok()) return s;
      std::vector<Value> values;
      if (!peek_punct("]")) {
        do {
          auto v = literal();
          if (!v.is_ok()) return v.status();
          values.push_back(v.value());
        } while (accept_punct(","));
      }
      if (Status s = expect_punct("]"); !s.is_ok()) return s;
      return in_list(l.value(), std::move(values));
    }
    if (peek_punct("+") || peek_punct("*") || peek_punct("/") || peek_punct("%") ||
        (peek_punct("-") && !peek_punct_at(1, "[")))
      return not_implemented("OG-239", "arithmetic expressions");
    return l;
  }

  Result<Value> literal() {
    bool neg = accept_punct("-");
    const Token& t = cur();
    switch (t.kind) {
      case Tok::Int: {
        errno = 0;
        long long v = std::strtoll(t.text.c_str(), nullptr, 10);
        if (errno == ERANGE) return Status(Code::Overflow, "integer literal out of range");
        next();
        return Value::integer(neg ? -v : v);
      }
      case Tok::Float: {
        double d = std::strtod(t.text.c_str(), nullptr);
        next();
        return Value::real(neg ? -d : d);
      }
      case Tok::String:
        if (neg) break;
        next();
        return Value::string(t.text);
      case Tok::Keyword:
        if (neg) break;
        if (t.text == "TRUE") { next(); return Value::boolean(true); }
        if (t.text == "FALSE") { next(); return Value::boolean(false); }
        if (t.text == "NULL") { next(); return Value::null(); }
        break;
      default: break;
    }
    return syntax(t.pos, "expected a literal");
  }

  Result<ExprPtr> primary() {
    const Token& t = cur();
    if (accept_punct("(")) {
      auto e = expr();
      if (!e.is_ok()) return e;
      if (Status s = expect_punct(")"); !s.is_ok()) return s;
      return e;
    }
    if (t.kind == Tok::Keyword && t.text == "EXISTS") return not_implemented("OG-240", "EXISTS subpatterns");
    if (t.kind == Tok::Ident) {
      std::string name = next().text;
      if (accept_punct(".")) {
        if (!is_name()) return syntax(cur().pos, "expected property name");
        return prop(name, take_name());
      }
      if (accept_punct("(")) return call(name);
      return not_implemented("OG-241", "returning whole objects");
    }
    auto v = literal();
    if (!v.is_ok()) return v.status();
    return lit(v.value());
  }

  Result<ExprPtr> call(const std::string& raw) {
    std::string fn = raw;
    for (char& c : fn) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (fn == "id") {
      if (cur().kind != Tok::Ident) return syntax(cur().pos, "id() takes a variable");
      std::string var = next().text;
      if (Status s = expect_punct(")"); !s.is_ok()) return s;
      return id_of(var);
    }
    AggFn a;
    if (fn == "count") a = AggFn::Count;
    else if (fn == "sum") a = AggFn::Sum;
    else if (fn == "min") a = AggFn::Min;
    else if (fn == "max") a = AggFn::Max;
    else if (fn == "avg") a = AggFn::Avg;
    else if (fn == "length" || fn == "shortest" || fn == "collect" || fn == "type")
      return not_implemented("OG-242", "path and list functions");
    else return Status(Code::Schema, "unknown function " + raw);
    if (accept_kw("DISTINCT")) return not_implemented("OG-243", "DISTINCT inside aggregates");
    if (a == AggFn::Count && accept_punct("*")) {
      if (Status s = expect_punct(")"); !s.is_ok()) return s;
      return agg(AggFn::CountStar, nullptr);
    }
    auto arg = expr();
    if (!arg.is_ok()) return arg;
    if (Status s = expect_punct(")"); !s.is_ok()) return s;
    return agg(a, arg.value());
  }

  std::vector<Token> t_;
  size_t i_ = 0;
  int anon_ = 0;
};

}  // namespace

Result<Query> parse(std::string_view text) {
  auto toks = lex(text);
  if (!toks.is_ok()) return toks.status();
  Parser p(std::move(toks.value()));
  return p.query();
}

}  // namespace og::q
