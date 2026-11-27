// The disk-based engine. This is the part of Ontograph that does not exist
// yet: everything below returns NOT_IMPLEMENTED with the task that will
// build it. The interfaces are the contract the harnesses are written
// against, so they should change only with good reason.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/status.h"
#include "gen/generator.h"
#include "query/ast.h"
#include "ref/result.h"

namespace og {

struct StoreOptions {
  std::string dir;
  uint64_t cache_bytes = 8ULL << 30;  // buffer pool size; 8 GiB on the 16 GiB target
  int worker_threads = 4;
  bool sync_commits = true;
};

// Snapshot is a read timestamp. Every query runs against exactly one.
struct Snapshot {
  uint64_t ts = 0;
};

// ActionCall invokes a write-back action declared in the schema
// (docs/SPEC.md §10), for example reassign_order(order, employee).
struct ActionCall {
  std::string name;
  std::vector<Value> args;
};

struct ActionOutcome {
  uint64_t commit_ts = 0;
  bool conflicted = false;
};

struct PlanInfo {
  std::string text;          // EXPLAIN output
  double estimated_rows = 0; // planner's cardinality estimate
  double estimated_cost = 0;
};

class Transaction {
 public:
  virtual ~Transaction() = default;
  virtual Snapshot snapshot() const = 0;
  virtual Result<ResultSet> query(const q::Query& q) = 0;
  virtual Status run_action(const ActionCall& call) = 0;
  virtual Result<ActionOutcome> commit() = 0;
  virtual void abort() = 0;
};

class Engine {
 public:
  // open attaches to an existing store directory (OG-110, OG-140 recovery).
  static Result<std::unique_ptr<Engine>> open(const StoreOptions& opts);
  // bulk_load builds a fresh store from the generator (OG-120..OG-129).
  static Status bulk_load(const StoreOptions& opts, const Generator& gen);

  virtual ~Engine() = default;
  virtual Result<ResultSet> query(const q::Query& q) = 0;
  virtual Result<PlanInfo> explain(const q::Query& q) = 0;
  virtual Result<ActionOutcome> execute(const ActionCall& call) = 0;
  virtual Result<std::unique_ptr<Transaction>> begin() = 0;
  virtual Status checkpoint() = 0;
};

}  // namespace og
