#include "qgen/qgen.h"

#include <string>
#include <vector>

namespace og {
namespace {

using namespace og::q;

struct Hop {
  size_t spec;
  Dir dir;
  uint16_t next_type;
  double fanout;
};

struct VarInfo {
  std::string var;
  uint16_t type;      // concrete type the variable is known to bind
  bool labelled;      // whether the pattern names the type
};

class Builder {
 public:
  Builder(const Generator& d, const QGenConfig& c, uint64_t index) : d_(d), cfg_(c), r_(mix(c.seed, index + 1)) {}

  Query build() {
    Query q;
    double est = pattern(q);
    where(q);
    returns(q, est);
    return q;
  }

 private:
  const Schema& schema() const { return d_.schema(); }

  double pattern(Query& q) {
    const auto& types = schema().types();
    uint16_t t = static_cast<uint16_t>(r_.below(types.size()));
    double est = static_cast<double>(d_.count(t));
    static const char* const names[] = {"a", "b", "c", "d"};
    vars_.push_back({names[0], t, true});
    q.pattern.nodes.push_back({names[0], types[t].name});
    double roll = r_.unit();
    int hops = roll < 0.15 ? 0 : roll < 0.50 ? 1 : roll < 0.80 ? 2 : 3;
    for (int h = 0; h < hops; ++h) {
      std::vector<Hop> options;
      const auto& specs = schema().link_specs();
      for (size_t s = 0; s < specs.size(); ++s) {
        if (specs[s].from == t) options.push_back({s, Dir::Out, specs[s].to, d_.out_degree(s)});
        if (specs[s].to == t) options.push_back({s, Dir::In, specs[s].from, d_.in_degree(s)});
      }
      std::vector<Hop> fits;
      for (const Hop& o : options)
        if (est * o.fanout <= cfg_.max_bindings) fits.push_back(o);
      if (fits.empty()) break;
      const Hop& hop = fits[r_.below(fits.size())];
      est *= hop.fanout;
      t = hop.next_type;
      bool label = r_.unit() > 0.15;
      q.pattern.edges.push_back({schema().link(schema().link_specs()[hop.spec].link_type).name, hop.dir, 1, 1});
      q.pattern.nodes.push_back({names[h + 1], label ? schema().type(t).name : ""});
      vars_.push_back({names[h + 1], t, label});
    }
    return est;
  }

  // usable_props lists properties that can be referenced on a variable.
  std::vector<size_t> usable_props(const VarInfo& v) const {
    std::vector<size_t> out;
    const TypeSpec& ts = schema().type(v.type);
    for (size_t i = 0; i < ts.props.size(); ++i) {
      if (v.labelled || schema().prop_kind(std::nullopt, ts.props[i].name)) out.push_back(i);
    }
    return out;
  }

  Value sample(const VarInfo& v, size_t prop) {
    for (int attempt = 0; attempt < 6; ++attempt) {
      ObjectRecord rec = d_.object(v.type, r_.below(d_.count(v.type)));
      if (!rec.props[prop].second.is_null()) return rec.props[prop].second;
    }
    return d_.object(v.type, 0).props[prop].second;
  }

  ExprPtr predicate() {
    const VarInfo& v = vars_[r_.below(vars_.size())];
    auto props = usable_props(v);
    double roll = r_.unit();
    if (props.empty() || roll < 0.08) {
      ObjectRecord rec = d_.object(v.type, r_.below(d_.count(v.type)));
      return cmp(static_cast<CmpOp>(r_.below(6)), id_of(v.var), lit(Value::integer(static_cast<int64_t>(rec.id))));
    }
    size_t p = props[r_.below(props.size())];
    const PropSpec& ps = schema().type(v.type).props[p];
    ExprPtr ref = prop(v.var, ps.name);
    if (roll < 0.20) return is_null(ref, r_.chance(0.5));
    if (roll < 0.35) {
      std::vector<Value> list;
      int n = static_cast<int>(r_.range(1, 4));
      for (int i = 0; i < n; ++i) list.push_back(sample(v, p));
      if (r_.chance(0.15)) list.push_back(Value::null());
      return in_list(ref, std::move(list));
    }
    CmpOp op = ps.kind == ValueKind::Bool || ps.kind == ValueKind::String
                   ? (r_.chance(0.7) ? CmpOp::Eq : static_cast<CmpOp>(r_.below(6)))
                   : static_cast<CmpOp>(r_.below(6));
    return cmp(op, ref, lit(sample(v, p)));
  }

  void where(Query& q) {
    if (r_.chance(0.25)) return;
    int n = static_cast<int>(r_.range(1, 3));
    ExprPtr acc = predicate();
    for (int i = 1; i < n; ++i) acc = logical(r_.chance(0.7) ? ExprKind::And : ExprKind::Or, acc, predicate());
    if (r_.chance(0.1)) acc = not_(acc);
    q.where = acc;
  }

  ExprPtr column() {
    const VarInfo& v = vars_[r_.below(vars_.size())];
    auto props = usable_props(v);
    if (props.empty() || r_.chance(0.1)) return id_of(v.var);
    return prop(v.var, schema().type(v.type).props[props[r_.below(props.size())]].name);
  }

  ExprPtr aggregate() {
    double roll = r_.unit();
    if (roll < 0.25) return agg(AggFn::CountStar, nullptr);
    // pick a numeric property for sum/avg, any property for count/min/max
    for (int attempt = 0; attempt < 8; ++attempt) {
      const VarInfo& v = vars_[r_.below(vars_.size())];
      auto props = usable_props(v);
      if (props.empty()) continue;
      const PropSpec& ps = schema().type(v.type).props[props[r_.below(props.size())]];
      bool numeric = ps.kind == ValueKind::Int || ps.kind == ValueKind::Double;
      ExprPtr ref = prop(v.var, ps.name);
      if (roll < 0.45) return agg(AggFn::Count, ref);
      if (roll < 0.65 && numeric) return agg(AggFn::Sum, ref);
      if (roll < 0.80 && numeric) return agg(AggFn::Avg, ref);
      if (roll >= 0.80) return agg(r_.chance(0.5) ? AggFn::Min : AggFn::Max, ref);
    }
    return agg(AggFn::CountStar, nullptr);
  }

  void returns(Query& q, double est) {
    double roll = r_.unit();
    bool must_limit = est > cfg_.max_rows_unlimited;
    if (roll < 0.15) {
      q.items.push_back({agg(AggFn::CountStar, nullptr), ""});
    } else if (roll < 0.60 || must_limit) {
      int keys = static_cast<int>(r_.range(0, 2));
      for (int i = 0; i < keys; ++i) q.items.push_back({column(), ""});
      int aggs = static_cast<int>(r_.range(1, 3));
      for (int i = 0; i < aggs; ++i) q.items.push_back({aggregate(), ""});
    } else {
      int cols = static_cast<int>(r_.range(1, 3));
      for (int i = 0; i < cols; ++i) q.items.push_back({column(), ""});
      q.distinct = r_.chance(0.3);
    }
    if (r_.chance(0.3)) {
      for (size_t i = 0; i < q.items.size(); ++i) q.items[i].alias = "col" + std::to_string(i + 1);
    }
    bool ordered = r_.chance(0.5) || must_limit;
    if (!ordered) return;
    std::vector<size_t> perm(q.items.size());
    for (size_t i = 0; i < perm.size(); ++i) perm[i] = i;
    for (size_t i = perm.size(); i > 1; --i) std::swap(perm[i - 1], perm[r_.below(i)]);
    for (size_t c : perm) {
      OrderItem o;
      o.desc = r_.chance(0.4);
      double style = r_.unit();
      if (style < 0.4) o.position = static_cast<int>(c + 1);
      else if (style < 0.6 && !q.items[c].alias.empty()) o.alias = q.items[c].alias;
      else o.expr = q.items[c].expr;
      q.order.push_back(std::move(o));
    }
    if (r_.chance(0.6)) q.limit = r_.range(1, 50);
  }

  const Generator& d_;
  const QGenConfig& cfg_;
  Rng r_;
  std::vector<VarInfo> vars_;
};

}  // namespace

q::Query QueryGenerator::make(uint64_t index) const {
  Builder b(data_, cfg_, index);
  return b.build();
}

}  // namespace og
