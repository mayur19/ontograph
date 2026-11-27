// The checkable bars from docs/BARS.md, each as a runnable suite. Suites
// never throw and never abort: they report pass/total so progress can be
// tracked from run to run.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "common/status.h"
#include "gen/generator.h"
#include "qgen/qgen.h"
#include "ref/graph.h"

namespace og {

struct SuiteReport {
  std::string name;
  uint64_t total = 0;
  uint64_t passed = 0;
  std::vector<std::string> notes;  // first failures and other details
  std::string summary() const;
};

// Hand-worked reference fixtures: tests/reference/{graph,cases}.json.
Result<ref::Graph> load_fixture_graph(const std::string& path);
SuiteReport run_reference_fixtures(const std::string& dir);

struct ConformOptions {
  GenConfig data;
  QGenConfig qgen;
  uint64_t queries = 2'000;
  std::string store_dir = "build/store-conform";
  bool print_queries = false;
};
SuiteReport run_conformance(const ConformOptions& opts);

// Write-back actions exercised by the crash and concurrency suites.
struct ActionSpec {
  const char* name;
  const char* signature;
  const char* effect;
};
const std::vector<ActionSpec>& standard_actions();

struct CrashOptions {
  std::string store_dir = "build/store-crash";
  std::string filter;  // run scenarios whose id contains this text
};
SuiteReport run_crash_suite(const CrashOptions& opts);

struct ConcurrencyScenario {
  const char* id;
  int clients;
  const char* checks;
};
const std::vector<ConcurrencyScenario>& concurrency_scenarios();
SuiteReport run_concurrency_suite(const std::string& store_dir);

struct BenchOptions {
  std::string budgets = "bench/budgets.json";
  std::string store_dir = "build/store-full";
  int repetitions = 5;
};
SuiteReport run_bench(const BenchOptions& opts);

}  // namespace og
