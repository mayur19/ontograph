#include "model/schema.h"

#include <array>
#include <cstdio>

namespace og {
namespace {

Value code(const char* prefix, uint64_t index) {
  char buf[48];
  std::snprintf(buf, sizeof buf, "%s-%08llu", prefix, static_cast<unsigned long long>(index));
  return Value::string(buf);
}

template <size_t N>
Value pick(Rng& rng, const std::array<const char*, N>& items) {
  return Value::string(items[rng.below(N)]);
}

Value category(Rng& rng, const char* prefix, int n) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%s-%02d", prefix, static_cast<int>(rng.below(static_cast<uint64_t>(n))));
  return Value::string(buf);
}

Value integer(Rng& rng, int64_t lo, int64_t hi) { return Value::integer(rng.range(lo, hi)); }

Value real(Rng& rng, double lo, double hi) {
  // Two decimal places keep generated doubles readable in result files.
  double v = lo + (hi - lo) * rng.unit();
  return Value::real(static_cast<double>(static_cast<int64_t>(v * 100.0)) / 100.0);
}

const std::array<const char*, 4> kSegments = {"retail", "wholesale", "public", "partner"};
const std::array<const char*, 5> kTitles = {"clerk", "analyst", "lead", "manager", "director"};
const std::array<const char*, 5> kCarriers = {"northline", "bluepost", "fastfreight", "harbor", "overland"};
const std::array<const char*, 4> kTagKinds = {"season", "channel", "promo", "risk"};
const std::array<const char*, 10> kStatus = {"open", "open", "paid", "paid", "paid", "shipped", "shipped", "shipped", "cancelled", "returned"};

}  // namespace

std::optional<size_t> TypeSpec::prop_index(const std::string& n) const {
  for (size_t i = 0; i < props.size(); ++i)
    if (props[i].name == n) return i;
  return std::nullopt;
}

const Schema& Schema::business() {
  static const Schema s;
  return s;
}

Schema::Schema() {
  using K = ValueKind;
  auto S = [](const char* n, double nr, std::function<Value(Rng&, uint64_t)> g) { return PropSpec{n, K::String, nr, std::move(g)}; };
  auto I = [](const char* n, double nr, std::function<Value(Rng&, uint64_t)> g) { return PropSpec{n, K::Int, nr, std::move(g)}; };
  auto D = [](const char* n, double nr, std::function<Value(Rng&, uint64_t)> g) { return PropSpec{n, K::Double, nr, std::move(g)}; };
  auto B = [](const char* n, double nr, double p) {
    return PropSpec{n, K::Bool, nr, [p](Rng& r, uint64_t) { return Value::boolean(r.chance(p)); }};
  };

  types_ = {
      {0, "Region", 1'000, {S("code", 0, [](Rng&, uint64_t i) { return code("R", i); }),
                            S("name", 0, [](Rng&, uint64_t i) { return code("region", i); }),
                            I("utc_offset", 0, [](Rng& r, uint64_t) { return integer(r, -11, 12); })}},
      {1, "Tag", 2'000, {S("label", 0, [](Rng&, uint64_t i) { return code("tag", i); }),
                         S("kind", 0, [](Rng& r, uint64_t) { return pick(r, kTagKinds); })}},
      {2, "Warehouse", 10'000, {S("code", 0, [](Rng&, uint64_t i) { return code("W", i); }),
                                I("capacity", 0.05, [](Rng& r, uint64_t) { return integer(r, 1'000, 500'000); }),
                                I("opened", 0, [](Rng& r, uint64_t) { return integer(r, 0, 3650); })}},
      {3, "Supplier", 50'000, {S("name", 0, [](Rng&, uint64_t i) { return code("supplier", i); }),
                               D("rating", 0.10, [](Rng& r, uint64_t) { return real(r, 1.0, 5.0); }),
                               S("country", 0, [](Rng& r, uint64_t) { return category(r, "C", 30); })}},
      {4, "Employee", 200'000, {S("name", 0, [](Rng&, uint64_t i) { return code("emp", i); }),
                                S("title", 0, [](Rng& r, uint64_t) { return pick(r, kTitles); }),
                                I("salary", 0.05, [](Rng& r, uint64_t) { return integer(r, 30'000, 250'000); }),
                                I("hired", 0, [](Rng& r, uint64_t) { return integer(r, 0, 3650); })}},
      {5, "Customer", 5'000'000, {S("name", 0, [](Rng&, uint64_t i) { return code("cust", i); }),
                                  S("segment", 0, [](Rng& r, uint64_t) { return pick(r, kSegments); }),
                                  I("credit_limit", 0.20, [](Rng& r, uint64_t) { return integer(r, 0, 1'000'000); }),
                                  I("created", 0, [](Rng& r, uint64_t) { return integer(r, 0, 3650); })}},
      {6, "Product", 1'000'000, {S("sku", 0, [](Rng&, uint64_t i) { return code("P", i); }),
                                 S("category", 0, [](Rng& r, uint64_t) { return category(r, "cat", 40); }),
                                 I("price_cents", 0, [](Rng& r, uint64_t) { return integer(r, 50, 500'000); }),
                                 B("discontinued", 0, 0.08)}},
      {7, "Order", 20'000'000, {S("status", 0, [](Rng& r, uint64_t) { return pick(r, kStatus); }),
                                I("amount_cents", 0.02, [](Rng& r, uint64_t) { return integer(r, 100, 5'000'000); }),
                                I("placed", 0, [](Rng& r, uint64_t) { return integer(r, 0, 3650); }),
                                I("priority", 0, [](Rng& r, uint64_t) { return integer(r, 1, 5); })}},
      {8, "OrderLine", 60'000'000, {I("qty", 0, [](Rng& r, uint64_t) { return integer(r, 1, 50); }),
                                    I("unit_price_cents", 0, [](Rng& r, uint64_t) { return integer(r, 50, 500'000); }),
                                    I("discount_pct", 0.60, [](Rng& r, uint64_t) { return integer(r, 1, 40); })}},
      {9, "Shipment", 10'000'000, {S("carrier", 0, [](Rng& r, uint64_t) { return pick(r, kCarriers); }),
                                   D("weight_kg", 0, [](Rng& r, uint64_t) { return real(r, 0.1, 2'000.0); }),
                                   I("delivered", 0.30, [](Rng& r, uint64_t) { return integer(r, 0, 3650); })}},
      {10, "Invoice", 3'737'000, {S("number", 0, [](Rng&, uint64_t i) { return code("INV", i); }),
                                  I("total_cents", 0, [](Rng& r, uint64_t) { return integer(r, 100, 20'000'000); }),
                                  I("due", 0, [](Rng& r, uint64_t) { return integer(r, 0, 3700); }),
                                  B("paid", 0, 0.7)}},
  };

  link_types_ = {{0, "located_in"}, {1, "reports_to"}, {2, "works_at"},   {3, "supplied_by"}, {4, "related_to"},
                 {5, "placed_by"},  {6, "handled_by"}, {7, "part_of"},    {8, "of_product"},  {9, "ships"},
                 {10, "ships_from"}, {11, "bills"},    {12, "viewed"},    {13, "tagged"}};

  using C = CountRule;
  using T = TargetRule;
  link_specs_ = {
      {0, 5, 0, C::Fixed, 1, 1, T::Uniform},          // Customer  -located_in-> Region
      {0, 2, 0, C::Fixed, 1, 1, T::Uniform},          // Warehouse -located_in-> Region
      {0, 3, 0, C::Fixed, 1, 1, T::Uniform},          // Supplier  -located_in-> Region
      {1, 4, 4, C::Hierarchy, 1, 1, T::Lower},        // Employee  -reports_to-> Employee
      {2, 4, 2, C::Fixed, 1, 1, T::Uniform},          // Employee  -works_at-> Warehouse
      {3, 6, 3, C::Uniform, 1, 3, T::Uniform},        // Product   -supplied_by-> Supplier
      {4, 6, 6, C::Uniform, 0, 60, T::PowerLaw},      // Product   -related_to-> Product
      {5, 7, 5, C::Fixed, 1, 1, T::PowerLaw},         // Order     -placed_by-> Customer
      {6, 7, 4, C::Fixed, 1, 1, T::Uniform},          // Order     -handled_by-> Employee
      {7, 8, 7, C::Fixed, 1, 1, T::Proportional},     // OrderLine -part_of-> Order
      {8, 8, 6, C::Fixed, 1, 1, T::PowerLaw},         // OrderLine -of_product-> Product
      {9, 9, 8, C::Uniform, 1, 11, T::Contiguous},    // Shipment  -ships-> OrderLine
      {10, 9, 2, C::Fixed, 1, 1, T::Uniform},         // Shipment  -ships_from-> Warehouse
      {11, 10, 7, C::Uniform, 1, 9, T::Uniform},      // Invoice   -bills-> Order
      {12, 5, 6, C::Uniform, 0, 172, T::PowerLaw},    // Customer  -viewed-> Product
      {13, 8, 1, C::Uniform, 0, 8, T::PowerLaw},      // OrderLine -tagged-> Tag
      {13, 7, 1, C::Uniform, 0, 4, T::PowerLaw},      // Order     -tagged-> Tag
      {13, 6, 1, C::Uniform, 1, 5, T::Uniform},       // Product   -tagged-> Tag
  };
}

const TypeSpec* Schema::find_type(const std::string& name) const {
  for (const auto& t : types_)
    if (t.name == name) return &t;
  return nullptr;
}

const LinkType* Schema::find_link(const std::string& name) const {
  for (const auto& l : link_types_)
    if (l.name == name) return &l;
  return nullptr;
}

std::optional<ValueKind> Schema::prop_kind(const std::optional<uint16_t>& type, const std::string& prop) const {
  if (type) {
    const TypeSpec& t = types_.at(*type);
    auto i = t.prop_index(prop);
    if (!i) return std::nullopt;
    return t.props[*i].kind;
  }
  std::optional<ValueKind> found;
  for (const auto& t : types_) {
    auto i = t.prop_index(prop);
    if (!i) continue;
    if (found && *found != t.props[*i].kind) return std::nullopt;
    found = t.props[*i].kind;
  }
  return found;
}

}  // namespace og
