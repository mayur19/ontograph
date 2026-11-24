// Schema describes the business ontology: object types with typed
// properties, link types, and the rules the generator uses to wire objects
// together. The same schema drives the generator, the query validator, the
// reference evaluator and the random query generator (docs/SPEC.md §2).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "common/rng.h"
#include "model/value.h"

namespace og {

struct PropSpec {
  std::string name;
  ValueKind kind;
  double null_rate;
  // gen produces the value for the object at `index` within its type. Key
  // properties depend only on the index; the rest draw from `rng`.
  std::function<Value(Rng& rng, uint64_t index)> gen;
};

struct TypeSpec {
  uint16_t id;
  std::string name;
  uint64_t full_count;  // objects at scale 1.0
  std::vector<PropSpec> props;

  std::optional<size_t> prop_index(const std::string& name) const;
};

struct LinkType {
  uint16_t id;
  std::string name;
};

enum class CountRule { Fixed, Uniform, Hierarchy };
enum class TargetRule { Uniform, PowerLaw, Contiguous, Proportional, Lower };

// LinkSpec wires every object of type `from` to objects of type `to`.
struct LinkSpec {
  uint16_t link_type;
  uint16_t from;
  uint16_t to;
  CountRule count;
  int lo;
  int hi;
  TargetRule target;
};

class Schema {
 public:
  static const Schema& business();

  const std::vector<TypeSpec>& types() const { return types_; }
  const std::vector<LinkType>& link_types() const { return link_types_; }
  const std::vector<LinkSpec>& link_specs() const { return link_specs_; }

  const TypeSpec* find_type(const std::string& name) const;
  const LinkType* find_link(const std::string& name) const;
  const TypeSpec& type(uint16_t id) const { return types_.at(id); }
  const LinkType& link(uint16_t id) const { return link_types_.at(id); }

  // prop_kind returns the kind of `prop` on `type`, or, when type is empty,
  // the kind shared by every type that declares it.
  std::optional<ValueKind> prop_kind(const std::optional<uint16_t>& type, const std::string& prop) const;

 private:
  Schema();
  std::vector<TypeSpec> types_;
  std::vector<LinkType> link_types_;
  std::vector<LinkSpec> link_specs_;
};

}  // namespace og
