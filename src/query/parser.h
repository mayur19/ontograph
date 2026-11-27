#pragma once

#include <string_view>

#include "common/status.h"
#include "query/ast.h"

namespace og::q {

// parse turns OGQL text into a Query. It covers the core grammar of
// docs/SPEC.md §4. Clauses from the extended grammar (OPTIONAL MATCH,
// EXISTS, WITH, HAVING, arithmetic, multiple MATCH clauses) are recognised
// and rejected with NOT_IMPLEMENTED naming their task.
Result<Query> parse(std::string_view text);

}  // namespace og::q
