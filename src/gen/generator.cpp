#include "gen/generator.h"

#include <algorithm>
#include <cmath>

namespace og {

Generator::Generator(GenConfig cfg, const Schema& schema) : cfg_(cfg), schema_(schema) {
  uint64_t next = 1;  // id 0 is reserved as "no object"
  for (const auto& t : schema_.types()) {
    auto n = static_cast<uint64_t>(std::llround(static_cast<double>(t.full_count) * cfg_.scale));
    if (n == 0) n = 1;
    counts_.push_back(n);
    first_ids_.push_back(next);
    next += n;
  }
  total_ = next - 1;
}

std::pair<uint16_t, uint64_t> Generator::locate(uint64_t id) const {
  for (size_t t = counts_.size(); t-- > 0;) {
    if (id >= first_ids_[t]) return {static_cast<uint16_t>(t), id - first_ids_[t]};
  }
  return {0, 0};
}

ObjectRecord Generator::object(uint16_t type, uint64_t index) const {
  const TypeSpec& t = schema_.type(type);
  ObjectRecord rec;
  rec.id = first_ids_[type] + index;
  rec.type = type;
  Rng rng(mix(cfg_.seed, rec.id));
  for (size_t p = 0; p < t.props.size(); ++p) {
    const PropSpec& ps = t.props[p];
    // Always draw the null decision and the value so that one property's
    // null rate does not shift the values of the next property.
    bool is_null = rng.chance(ps.null_rate);
    Value v = ps.gen(rng, index);
    rec.props.emplace_back(static_cast<uint16_t>(p), is_null ? Value::null() : std::move(v));
  }
  return rec;
}

void Generator::links_from(size_t spec_no, uint64_t src_index, std::vector<uint64_t>& dst) const {
  dst.clear();
  const LinkSpec& spec = schema_.link_specs().at(spec_no);
  uint64_t n_src = counts_[spec.from], n_dst = counts_[spec.to];
  bool self = spec.from == spec.to;
  uint64_t src_id = first_ids_[spec.from] + src_index;
  Rng rng(mix(mix(cfg_.seed, 0xA11CE + spec_no), src_id));

  uint64_t k = 0;
  switch (spec.count) {
    case CountRule::Fixed: k = static_cast<uint64_t>(spec.lo); break;
    case CountRule::Uniform: k = static_cast<uint64_t>(rng.range(spec.lo, spec.hi)); break;
    case CountRule::Hierarchy: k = src_index < roots(n_src) ? 0 : 1; break;
  }
  uint64_t pool = n_dst - (self ? 1 : 0);
  k = std::min(k, pool);
  uint64_t start = rng.below(n_dst);

  std::vector<uint64_t> chosen;
  chosen.reserve(k);
  for (uint64_t j = 0; j < k; ++j) {
    uint64_t c = 0;
    switch (spec.target) {
      case TargetRule::Uniform: c = rng.below(n_dst); break;
      case TargetRule::PowerLaw: c = rng.power_law(n_dst); break;
      case TargetRule::Contiguous: c = (start + j) % n_dst; break;
      case TargetRule::Proportional: c = src_index * n_dst / n_src; break;
      case TargetRule::Lower: c = rng.below(src_index); break;
    }
    while ((self && c == src_index) || std::find(chosen.begin(), chosen.end(), c) != chosen.end()) {
      c = (c + 1) % n_dst;
    }
    chosen.push_back(c);
  }
  for (uint64_t c : chosen) dst.push_back(first_ids_[spec.to] + c);
}

void Generator::for_each_object(const std::function<void(const ObjectRecord&)>& fn) const {
  for (size_t t = 0; t < counts_.size(); ++t)
    for (uint64_t i = 0; i < counts_[t]; ++i) fn(object(static_cast<uint16_t>(t), i));
}

void Generator::for_each_link(const std::function<void(const GenLink&)>& fn) const {
  std::vector<uint64_t> dst;
  const auto& specs = schema_.link_specs();
  for (size_t s = 0; s < specs.size(); ++s) {
    uint64_t n = counts_[specs[s].from];
    uint64_t base = first_ids_[specs[s].from];
    for (uint64_t i = 0; i < n; ++i) {
      links_from(s, i, dst);
      for (uint64_t d : dst) fn(GenLink{base + i, specs[s].link_type, d});
    }
  }
}

double Generator::expected_links(size_t spec_no) const {
  const LinkSpec& spec = schema_.link_specs().at(spec_no);
  double n_src = static_cast<double>(counts_[spec.from]);
  uint64_t pool = counts_[spec.to] - (spec.from == spec.to ? 1 : 0);
  switch (spec.count) {
    case CountRule::Fixed: return n_src * static_cast<double>(std::min<uint64_t>(static_cast<uint64_t>(spec.lo), pool));
    case CountRule::Hierarchy: return n_src - static_cast<double>(roots(counts_[spec.from]));
    case CountRule::Uniform: {
      double sum = 0;
      for (int v = spec.lo; v <= spec.hi; ++v) sum += static_cast<double>(std::min<uint64_t>(static_cast<uint64_t>(v), pool));
      return n_src * sum / (spec.hi - spec.lo + 1);
    }
  }
  return 0;
}

double Generator::expected_total_links() const {
  double total = 0;
  for (size_t s = 0; s < schema_.link_specs().size(); ++s) total += expected_links(s);
  return total;
}

double Generator::out_degree(size_t spec) const {
  return expected_links(spec) / static_cast<double>(counts_[schema_.link_specs().at(spec).from]);
}

double Generator::in_degree(size_t spec) const {
  return expected_links(spec) / static_cast<double>(counts_[schema_.link_specs().at(spec).to]);
}

}  // namespace og
