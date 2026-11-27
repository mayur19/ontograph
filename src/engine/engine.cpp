#include "engine/engine.h"

namespace og {

Result<std::unique_ptr<Engine>> Engine::open(const StoreOptions&) {
  return not_implemented("OG-110", "opening an Ontograph store");
}

Status Engine::bulk_load(const StoreOptions&, const Generator&) {
  return not_implemented("OG-120", "the bulk loader");
}

}  // namespace og
