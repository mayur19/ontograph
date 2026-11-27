#include "query/analyze.h"

namespace og::q {
namespace {

using Kind = std::optional<ValueKind>;

class Checker {
 public:
  Checker(const Schema& s, const Analysis& a) : schema_(s), a_(a) {}

  Result<Kind> infer(const Expr& e, bool in_where, bool in_agg) {
    switch (e.kind) {
      case ExprKind::Literal:
        if (e.literal.is_null()) return Kind();
        return Kind(e.literal.kind());
      case ExprKind::Prop: {
        auto it = a_.var_index.find(e.var);
        if (it == a_.var_index.end()) return Status(Code::Schema, "unknown variable " + e.var);
        auto k = schema_.prop_kind(a_.node_types[it->second], e.prop);
        if (!k) return Status(Code::Schema, "unknown property " + e.var + "." + e.prop);
        return Kind(*k);
      }
      case ExprKind::Id:
        if (!a_.var_index.count(e.var)) return Status(Code::Schema, "unknown variable " + e.var);
        return Kind(ValueKind::Int);
      case ExprKind::Compare: {
        auto l = infer(*e.args[0], in_where, in_agg);
        if (!l.is_ok()) return l;
        auto r = infer(*e.args[1], in_where, in_agg);
        if (!r.is_ok()) return r;
        if (!comparable(l.value(), r.value()))
          return Status(Code::Type, "cannot compare " + kind_text(l.value()) + " with " + kind_text(r.value()));
        return Kind(ValueKind::Bool);
      }
      case ExprKind::And:
      case ExprKind::Or:
      case ExprKind::Not:
        for (const auto& c : e.args) {
          auto k = infer(*c, in_where, in_agg);
          if (!k.is_ok()) return k;
          if (k.value() && *k.value() != ValueKind::Bool) return Status(Code::Type, "logical operator needs boolean operands");
        }
        return Kind(ValueKind::Bool);
      case ExprKind::IsNull: {
        auto k = infer(*e.args[0], in_where, in_agg);
        if (!k.is_ok()) return k;
        return Kind(ValueKind::Bool);
      }
      case ExprKind::In: {
        auto k = infer(*e.args[0], in_where, in_agg);
        if (!k.is_ok()) return k;
        for (const auto& v : e.list) {
          Kind lk = v.is_null() ? Kind() : Kind(v.kind());
          if (!comparable(k.value(), lk)) return Status(Code::Type, "IN list value does not match the tested expression");
        }
        return Kind(ValueKind::Bool);
      }
      case ExprKind::Agg: {
        if (in_where) return Status(Code::Type, "aggregates are not allowed in WHERE");
        if (in_agg) return Status(Code::Type, "aggregates cannot be nested");
        if (e.agg == AggFn::CountStar) return Kind(ValueKind::Int);
        auto k = infer(*e.args[0], in_where, true);
        if (!k.is_ok()) return k;
        switch (e.agg) {
          case AggFn::Count: return Kind(ValueKind::Int);
          case AggFn::Sum:
            if (!numeric(k.value())) return Status(Code::Type, "sum() needs a numeric argument");
            return k;
          case AggFn::Avg:
            if (!numeric(k.value())) return Status(Code::Type, "avg() needs a numeric argument");
            return Kind(ValueKind::Double);
          default: return k;
        }
      }
    }
    return Status(Code::Type, "unknown expression");
  }

 private:
  static bool numeric(const Kind& k) { return k && (*k == ValueKind::Int || *k == ValueKind::Double); }
  static bool comparable(const Kind& a, const Kind& b) {
    if (!a || !b) return true;
    if (numeric(a) && numeric(b)) return true;
    return *a == *b;
  }
  static std::string kind_text(const Kind& k) { return k ? kind_name(*k) : "null"; }

  const Schema& schema_;
  const Analysis& a_;
};

}  // namespace

Result<Analysis> analyze(const Query& q, const Schema& schema) {
  Analysis a;
  for (size_t i = 0; i < q.pattern.nodes.size(); ++i) {
    const NodePat& n = q.pattern.nodes[i];
    if (a.var_index.count(n.var)) return not_implemented("OG-230", "cyclic patterns (a variable bound twice)");
    a.var_index[n.var] = i;
    if (n.type.empty()) {
      a.node_types.emplace_back();
    } else {
      const TypeSpec* t = schema.find_type(n.type);
      if (!t) return Status(Code::Schema, "unknown object type " + n.type);
      a.node_types.emplace_back(t->id);
    }
  }
  for (const EdgePat& e : q.pattern.edges) {
    const LinkType* l = schema.find_link(e.link);
    if (!l) return Status(Code::Schema, "unknown link type " + e.link);
    a.edge_links.push_back(l->id);
  }

  Checker check(schema, a);
  if (q.where) {
    auto k = check.infer(*q.where, true, false);
    if (!k.is_ok()) return k.status();
    if (k.value() && *k.value() != ValueKind::Bool) return Status(Code::Type, "WHERE needs a boolean condition");
  }
  if (q.items.empty()) return Status(Code::Syntax, "RETURN needs at least one item");
  for (const ReturnItem& item : q.items) {
    auto k = check.infer(*item.expr, false, false);
    if (!k.is_ok()) return k.status();
    bool is_agg = item.expr->kind == ExprKind::Agg;
    if (!is_agg && has_aggregate(*item.expr)) return not_implemented("OG-244", "aggregates inside larger expressions");
    a.item_is_agg.push_back(is_agg);
    a.aggregate = a.aggregate || is_agg;
    a.columns.push_back(item.alias.empty() ? to_string(*item.expr) : item.alias);
  }
  for (const OrderItem& o : q.order) {
    size_t col = q.items.size();
    if (o.position > 0) {
      if (static_cast<size_t>(o.position) > q.items.size()) return Status(Code::Syntax, "ORDER BY position out of range");
      col = static_cast<size_t>(o.position - 1);
    } else if (!o.alias.empty()) {
      for (size_t i = 0; i < q.items.size(); ++i)
        if (q.items[i].alias == o.alias) col = i;
    } else {
      std::string text = to_string(*o.expr);
      for (size_t i = 0; i < q.items.size() && col == q.items.size(); ++i)
        if (to_string(*q.items[i].expr) == text) col = i;
    }
    if (col == q.items.size()) return Status(Code::Schema, "ORDER BY must name a returned column");
    a.order_cols.push_back(col);
    a.order_desc.push_back(o.desc);
  }
  if (q.limit && q.order.empty()) return Status(Code::Syntax, "LIMIT requires ORDER BY");
  return a;
}

}  // namespace og::q
