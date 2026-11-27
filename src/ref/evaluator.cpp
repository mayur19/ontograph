#include "ref/evaluator.h"

#include <algorithm>
#include <map>
#include <set>

#include "query/analyze.h"

namespace og::ref {
namespace {

using q::Expr;
using q::ExprKind;

struct RowLess {
  bool operator()(const std::vector<Value>& a, const std::vector<Value>& b) const {
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
      int c = total_order(a[i], b[i]);
      if (c != 0) return c < 0;
    }
    return a.size() < b.size();
  }
};

__extension__ typedef __int128 i128;

struct AggState {
  int64_t count = 0;
  bool any = false;
  bool is_double = false;
  i128 isum = 0;
  double dsum = 0;
  Value best;
};

class Evaluator {
 public:
  Evaluator(const Graph& g, const q::Query& q, const q::Analysis& a, EvalLimits lim)
      : g_(g), q_(q), a_(a), lim_(lim), binding_(q.pattern.nodes.size()) {}

  Result<ResultSet> run() {
    for (const auto& e : q_.pattern.edges)
      if (e.variable()) return not_implemented("OG-221", "variable-length links in the reference evaluator");
    for (const Object& o : g_.objects()) {
      if (!type_ok(0, o)) continue;
      binding_[0] = &o;
      if (Status s = extend(1); !s.is_ok()) return s;
    }
    return finish();
  }

 private:
  bool type_ok(size_t node, const Object& o) const {
    const auto& t = a_.node_types[node];
    return !t || *t == o.type;
  }

  Status extend(size_t node) {
    if (node == binding_.size()) return accept();
    const q::EdgePat& e = q_.pattern.edges[node - 1];
    for (uint64_t id : g_.neighbors(binding_[node - 1]->id, a_.edge_links[node - 1], e.dir)) {
      const Object* o = g_.find(id);
      if (!o || !type_ok(node, *o)) continue;
      binding_[node] = o;
      if (Status s = extend(node + 1); !s.is_ok()) return s;
    }
    return Status::ok();
  }

  Value eval(const Expr& e) const {
    switch (e.kind) {
      case ExprKind::Literal: return e.literal;
      case ExprKind::Prop: {
        const Object* o = binding_[a_.var_index.at(e.var)];
        auto i = g_.schema().type(o->type).prop_index(e.prop);
        return i ? o->props[*i] : Value::null();
      }
      case ExprKind::Id: return Value::integer(static_cast<int64_t>(binding_[a_.var_index.at(e.var)]->id));
      case ExprKind::Compare: {
        auto c = sql_compare(eval(*e.args[0]), eval(*e.args[1]));
        if (!c) return Value::null();
        switch (e.op) {
          case q::CmpOp::Eq: return Value::boolean(*c == 0);
          case q::CmpOp::Ne: return Value::boolean(*c != 0);
          case q::CmpOp::Lt: return Value::boolean(*c < 0);
          case q::CmpOp::Le: return Value::boolean(*c <= 0);
          case q::CmpOp::Gt: return Value::boolean(*c > 0);
          case q::CmpOp::Ge: return Value::boolean(*c >= 0);
        }
        return Value::null();
      }
      case ExprKind::And: {
        Value l = eval(*e.args[0]), r = eval(*e.args[1]);
        if ((!l.is_null() && !l.as_bool()) || (!r.is_null() && !r.as_bool())) return Value::boolean(false);
        if (l.is_null() || r.is_null()) return Value::null();
        return Value::boolean(true);
      }
      case ExprKind::Or: {
        Value l = eval(*e.args[0]), r = eval(*e.args[1]);
        if ((!l.is_null() && l.as_bool()) || (!r.is_null() && r.as_bool())) return Value::boolean(true);
        if (l.is_null() || r.is_null()) return Value::null();
        return Value::boolean(false);
      }
      case ExprKind::Not: {
        Value v = eval(*e.args[0]);
        return v.is_null() ? v : Value::boolean(!v.as_bool());
      }
      case ExprKind::IsNull: return Value::boolean(eval(*e.args[0]).is_null() != e.negated);
      case ExprKind::In: {
        Value v = eval(*e.args[0]);
        if (v.is_null()) return v;
        bool saw_null = false;
        for (const Value& item : e.list) {
          auto c = sql_compare(v, item);
          if (!c) saw_null = true;
          else if (*c == 0) return Value::boolean(true);
        }
        return saw_null ? Value::null() : Value::boolean(false);
      }
      case ExprKind::Agg: return Value::null();  // handled by the grouping code
    }
    return Value::null();
  }

  Status accept() {
    if (++bindings_ > lim_.max_bindings) return Status(Code::InvalidArgument, "pattern produced too many bindings for the reference evaluator");
    if (q_.where) {
      Value w = eval(*q_.where);
      if (w.is_null() || !w.as_bool()) return Status::ok();
    }
    std::vector<Value> key;
    for (size_t i = 0; i < q_.items.size(); ++i)
      if (!a_.item_is_agg[i]) key.push_back(eval(*q_.items[i].expr));
    if (!a_.aggregate) {
      rows_.push_back(std::move(key));
      return Status::ok();
    }
    auto& states = groups_[key];
    states.resize(q_.items.size());
    for (size_t i = 0; i < q_.items.size(); ++i) {
      if (!a_.item_is_agg[i]) continue;
      const Expr& e = *q_.items[i].expr;
      AggState& s = states[i];
      if (e.agg == q::AggFn::CountStar) {
        ++s.count;
        continue;
      }
      Value v = eval(*e.args[0]);
      if (v.is_null()) continue;
      ++s.count;
      switch (e.agg) {
        case q::AggFn::Sum:
        case q::AggFn::Avg:
          if (v.kind() == ValueKind::Int) s.isum += v.as_int();
          else s.is_double = true;
          s.dsum += v.as_number();
          break;
        case q::AggFn::Min:
          if (!s.any || total_order(v, s.best) < 0) s.best = v;
          break;
        case q::AggFn::Max:
          if (!s.any || total_order(v, s.best) > 0) s.best = v;
          break;
        default: break;
      }
      s.any = true;
    }
    return Status::ok();
  }

  Result<Value> finalize(const Expr& e, const AggState& s) const {
    switch (e.agg) {
      case q::AggFn::CountStar:
      case q::AggFn::Count: return Value::integer(s.count);
      case q::AggFn::Sum:
        if (!s.any) return Value::null();
        if (s.is_double) return Value::real(s.dsum);
        if (s.isum > INT64_MAX || s.isum < INT64_MIN) return Status(Code::Overflow, "sum() exceeds the 64-bit integer range");
        return Value::integer(static_cast<int64_t>(s.isum));
      case q::AggFn::Avg:
        if (!s.any) return Value::null();
        if (s.is_double) return Value::real(s.dsum / static_cast<double>(s.count));
        return Value::real(static_cast<double>(s.isum) / static_cast<double>(s.count));
      case q::AggFn::Min:
      case q::AggFn::Max: return s.any ? s.best : Value::null();
    }
    return Value::null();
  }

  Result<ResultSet> finish() {
    ResultSet out;
    out.columns = a_.columns;
    out.order_cols = a_.order_cols;
    out.order_desc = a_.order_desc;
    if (a_.aggregate) {
      bool has_keys = std::find(a_.item_is_agg.begin(), a_.item_is_agg.end(), false) != a_.item_is_agg.end();
      if (groups_.empty() && !has_keys) groups_[{}].resize(q_.items.size());
      for (auto& [key, states] : groups_) {
        std::vector<Value> row;
        size_t k = 0;
        for (size_t i = 0; i < q_.items.size(); ++i) {
          if (!a_.item_is_agg[i]) {
            row.push_back(key[k++]);
            continue;
          }
          auto v = finalize(*q_.items[i].expr, states[i]);
          if (!v.is_ok()) return v.status();
          row.push_back(v.value());
        }
        out.rows.push_back(std::move(row));
      }
    } else {
      out.rows = std::move(rows_);
    }
    if (q_.distinct) {
      std::set<std::vector<Value>, RowLess> seen;
      std::vector<std::vector<Value>> unique;
      for (auto& r : out.rows)
        if (seen.insert(r).second) unique.push_back(std::move(r));
      out.rows = std::move(unique);
    }
    if (!a_.order_cols.empty()) {
      std::stable_sort(out.rows.begin(), out.rows.end(), [&](const auto& x, const auto& y) {
        for (size_t i = 0; i < a_.order_cols.size(); ++i) {
          int c = total_order(x[a_.order_cols[i]], y[a_.order_cols[i]]);
          if (c != 0) return a_.order_desc[i] ? c > 0 : c < 0;
        }
        return false;
      });
    }
    if (q_.limit && out.rows.size() > static_cast<size_t>(*q_.limit)) out.rows.resize(static_cast<size_t>(*q_.limit));
    return out;
  }

  const Graph& g_;
  const q::Query& q_;
  const q::Analysis& a_;
  EvalLimits lim_;
  std::vector<const Object*> binding_;
  uint64_t bindings_ = 0;
  std::vector<std::vector<Value>> rows_;
  std::map<std::vector<Value>, std::vector<AggState>, RowLess> groups_;
};

}  // namespace

Result<ResultSet> evaluate(const Graph& g, const q::Query& query, EvalLimits limits) {
  auto a = q::analyze(query, g.schema());
  if (!a.is_ok()) return a.status();
  Evaluator ev(g, query, a.value(), limits);
  return ev.run();
}

}  // namespace og::ref
