#include "query/ast.h"

namespace og::q {

ExprPtr lit(Value v) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::Literal;
  e->literal = std::move(v);
  return e;
}

ExprPtr prop(std::string var, std::string name) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::Prop;
  e->var = std::move(var);
  e->prop = std::move(name);
  return e;
}

ExprPtr id_of(std::string var) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::Id;
  e->var = std::move(var);
  return e;
}

ExprPtr cmp(CmpOp op, ExprPtr a, ExprPtr b) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::Compare;
  e->op = op;
  e->args = {std::move(a), std::move(b)};
  return e;
}

ExprPtr logical(ExprKind kind, ExprPtr a, ExprPtr b) {
  auto e = std::make_shared<Expr>();
  e->kind = kind;
  e->args = {std::move(a), std::move(b)};
  return e;
}

ExprPtr not_(ExprPtr a) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::Not;
  e->args = {std::move(a)};
  return e;
}

ExprPtr is_null(ExprPtr a, bool negated) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::IsNull;
  e->negated = negated;
  e->args = {std::move(a)};
  return e;
}

ExprPtr in_list(ExprPtr a, std::vector<Value> values) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::In;
  e->args = {std::move(a)};
  e->list = std::move(values);
  return e;
}

ExprPtr agg(AggFn fn, ExprPtr arg) {
  auto e = std::make_shared<Expr>();
  e->kind = ExprKind::Agg;
  e->agg = fn;
  if (arg) e->args = {std::move(arg)};
  return e;
}

bool has_aggregate(const Expr& e) {
  if (e.kind == ExprKind::Agg) return true;
  for (const auto& a : e.args)
    if (has_aggregate(*a)) return true;
  return false;
}

const char* op_text(CmpOp op) {
  switch (op) {
    case CmpOp::Eq: return "=";
    case CmpOp::Ne: return "<>";
    case CmpOp::Lt: return "<";
    case CmpOp::Le: return "<=";
    case CmpOp::Gt: return ">";
    case CmpOp::Ge: return ">=";
  }
  return "?";
}

const char* agg_name(AggFn fn) {
  switch (fn) {
    case AggFn::CountStar:
    case AggFn::Count: return "count";
    case AggFn::Sum: return "sum";
    case AggFn::Min: return "min";
    case AggFn::Max: return "max";
    case AggFn::Avg: return "avg";
  }
  return "?";
}

namespace {

std::string child(const Expr& e) {
  bool wrap = e.kind == ExprKind::And || e.kind == ExprKind::Or || e.kind == ExprKind::Not;
  return wrap ? "(" + to_string(e) + ")" : to_string(e);
}

}  // namespace

std::string to_string(const Expr& e) {
  switch (e.kind) {
    case ExprKind::Literal: return e.literal.to_literal();
    case ExprKind::Prop: return e.var + "." + e.prop;
    case ExprKind::Id: return "id(" + e.var + ")";
    case ExprKind::Compare: return to_string(*e.args[0]) + " " + op_text(e.op) + " " + to_string(*e.args[1]);
    case ExprKind::And: return child(*e.args[0]) + " AND " + child(*e.args[1]);
    case ExprKind::Or: return child(*e.args[0]) + " OR " + child(*e.args[1]);
    case ExprKind::Not: return "NOT " + child(*e.args[0]);
    case ExprKind::IsNull: return to_string(*e.args[0]) + (e.negated ? " IS NOT NULL" : " IS NULL");
    case ExprKind::In: {
      std::string s = to_string(*e.args[0]) + " IN [";
      for (size_t i = 0; i < e.list.size(); ++i) s += (i ? ", " : "") + e.list[i].to_literal();
      return s + "]";
    }
    case ExprKind::Agg:
      if (e.agg == AggFn::CountStar) return "count(*)";
      return std::string(agg_name(e.agg)) + "(" + to_string(*e.args[0]) + ")";
  }
  return "?";
}

std::string to_string(const Query& q) {
  std::string s = "MATCH ";
  for (size_t i = 0; i < q.pattern.nodes.size(); ++i) {
    const NodePat& n = q.pattern.nodes[i];
    s += "(" + n.var + (n.type.empty() ? "" : ":" + n.type) + ")";
    if (i < q.pattern.edges.size()) {
      const EdgePat& e = q.pattern.edges[i];
      std::string body = "[:" + e.link;
      if (e.variable()) body += "*" + std::to_string(e.min_hops) + ".." + std::to_string(e.max_hops);
      body += "]";
      s += e.dir == Dir::Out ? "-" + body + "->" : "<-" + body + "-";
    }
  }
  if (q.where) s += " WHERE " + to_string(*q.where);
  s += " RETURN ";
  if (q.distinct) s += "DISTINCT ";
  for (size_t i = 0; i < q.items.size(); ++i) {
    s += (i ? ", " : "") + to_string(*q.items[i].expr);
    if (!q.items[i].alias.empty()) s += " AS " + q.items[i].alias;
  }
  if (!q.order.empty()) {
    s += " ORDER BY ";
    for (size_t i = 0; i < q.order.size(); ++i) {
      const OrderItem& o = q.order[i];
      s += i ? ", " : "";
      if (o.position > 0) s += std::to_string(o.position);
      else if (!o.alias.empty()) s += o.alias;
      else s += to_string(*o.expr);
      if (o.desc) s += " DESC";
    }
  }
  if (q.limit) s += " LIMIT " + std::to_string(*q.limit);
  return s;
}

}  // namespace og::q
