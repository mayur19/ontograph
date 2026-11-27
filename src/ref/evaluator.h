// Reference evaluator: the executable definition of OGQL semantics.
//
// It enumerates every binding of the pattern by brute force, filters with
// three-valued logic, groups with exact integer arithmetic, then sorts and
// limits. Every engine answer is checked against it. It covers the core
// grammar; variable-length links and the extended grammar are tracked in
// docs/TASKS.md (OG-221 onwards).
#pragma once

#include <cstdint>

#include "common/status.h"
#include "query/ast.h"
#include "ref/graph.h"
#include "ref/result.h"

namespace og::ref {

struct EvalLimits {
  uint64_t max_bindings = 50'000'000;  // guard against runaway patterns
};

Result<ResultSet> evaluate(const Graph& g, const q::Query& query, EvalLimits limits = {});

}  // namespace og::ref
