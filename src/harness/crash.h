// Crash injection (docs/BARS.md §4).
//
// Every place where the engine changes durable state calls crash::point()
// with one of the names below. A test process arms one point with
// OG_CRASH_AT=<name>[:<nth>]; when that point is reached for the nth time
// the process dies immediately with _exit(137), leaving files exactly as
// they are, including half-written pages and log records.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace og {

struct WritePoint {
  const char* id;
  const char* name;
  const char* what;
};

const std::vector<WritePoint>& write_points();

namespace crash {

// arm_from_env reads OG_CRASH_AT. Called once at process start.
void arm_from_env();
void arm(const std::string& name, uint64_t nth);
// point marks a write point. Torn variants (".torn") are expected to write
// only part of their buffer before calling point().
void point(const char* name);
uint64_t hits(const std::string& name);
void reset_hits();

}  // namespace crash
}  // namespace og
