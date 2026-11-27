// Abstract syntax for OGQL (docs/SPEC.md §4-§8). The parser builds it, the
// printer turns it back into canonical text, and both the reference
// evaluator and the engine consume it.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "model/value.h"

namespace og::q {

enum class ExprKind { Literal, Prop, Id, Compare, And, Or, Not, IsNull, In, Agg };
enum class CmpOp { Eq, Ne, Lt, Le, Gt, Ge };
enum class AggFn { CountStar, Count, Sum, Min, Max, Avg };

struct Expr;
using ExprPtr = std::shared_ptr<const Expr>;

struct Expr {
  ExprKind kind = ExprKind::Literal;
  Value literal;              // Literal
  std::string var;            // Prop, Id
  std::string prop;           // Prop
  CmpOp op = CmpOp::Eq;       // Compare
  AggFn agg = AggFn::CountStar;
  bool negated = false;       // IsNull: true means IS NOT NULL
  std::vector<ExprPtr> args;  // Compare/And/Or: 2, Not/IsNull/In/Agg: 1 (CountStar: 0)
  std::vector<Value> list;    // In
};

struct NodePat {
  std::string var;
  std::string type;  // empty means any type
};

enum class Dir { Out, In };

struct EdgePat {
  std::string link;
  Dir dir = Dir::Out;
  int min_hops = 1;
  int max_hops = 1;
  bool variable() const { return min_hops != 1 || max_hops != 1; }
};

struct Pattern {
  std::vector<NodePat> nodes;  // nodes.size() == edges.size() + 1
  std::vector<EdgePat> edges;
};

struct ReturnItem {
  ExprPtr expr;
  std::string alias;  // empty when not given
};

struct OrderItem {
  ExprPtr expr;       // set when ordered by expression or alias
  std::string alias;  // set when the expression is a bare name
  int position = 0;   // 1-based column number when ordered by position
  bool desc = false;
};

struct Query {
  Pattern pattern;
  ExprPtr where;
  bool distinct = false;
  std::vector<ReturnItem> items;
  std::vector<OrderItem> order;
  std::optional<int64_t> limit;
};

// Builders used by the parser, tests and the random query generator.
ExprPtr lit(Value v);
ExprPtr prop(std::string var, std::string name);
ExprPtr id_of(std::string var);
ExprPtr cmp(CmpOp op, ExprPtr a, ExprPtr b);
ExprPtr logical(ExprKind kind, ExprPtr a, ExprPtr b);
ExprPtr not_(ExprPtr a);
ExprPtr is_null(ExprPtr a, bool negated);
ExprPtr in_list(ExprPtr a, std::vector<Value> values);
ExprPtr agg(AggFn fn, ExprPtr arg);

bool has_aggregate(const Expr& e);
std::string to_string(const Expr& e);
std::string to_string(const Query& q);
const char* op_text(CmpOp op);
const char* agg_name(AggFn fn);

}  // namespace og::q
