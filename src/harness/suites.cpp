#include "harness/suites.h"

#include <chrono>
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>

#include "engine/engine.h"
#include "harness/crash.h"
#include "harness/json.h"
#include "query/parser.h"
#include "ref/evaluator.h"

namespace og {

namespace {

void note(SuiteReport& r, const std::string& text, size_t max_notes = 12) {
  if (r.notes.size() < max_notes) r.notes.push_back(text);
}

ResultSet expected_rows(const json::Node& rows, const ResultSet& shape) {
  ResultSet want;
  want.columns = shape.columns;
  want.order_cols = shape.order_cols;
  want.order_desc = shape.order_desc;
  for (const auto& r : rows.items) {
    std::vector<Value> row;
    for (const auto& c : r.items) row.push_back(c.to_value());
    want.rows.push_back(std::move(row));
  }
  return want;
}

}  // namespace

std::string SuiteReport::summary() const {
  char buf[160];
  std::snprintf(buf, sizeof buf, "%s: %llu/%llu passed", name.c_str(), static_cast<unsigned long long>(passed),
                static_cast<unsigned long long>(total));
  return buf;
}

// ---------------------------------------------------------------- fixtures

Result<ref::Graph> load_fixture_graph(const std::string& path) {
  auto doc = json::parse_file(path);
  if (!doc.is_ok()) return doc.status();
  const Schema& schema = Schema::business();
  ref::Graph g(schema);
  const json::Node* objects = doc.value().get("objects");
  const json::Node* links = doc.value().get("links");
  if (!objects || !links) return Status(Code::InvalidArgument, path + ": needs objects and links");
  for (const auto& o : objects->items) {
    const json::Node* id = o.get("id");
    const json::Node* type = o.get("type");
    if (!id || !type) return Status(Code::InvalidArgument, "object needs id and type");
    const TypeSpec* t = schema.find_type(type->s);
    if (!t) return Status(Code::Schema, "unknown type " + type->s);
    std::vector<Value> props(t->props.size());
    if (const json::Node* p = o.get("props")) {
      for (const auto& [k, v] : p->fields) {
        auto idx = t->prop_index(k);
        if (!idx) return Status(Code::Schema, t->name + " has no property " + k);
        props[*idx] = v.to_value();
      }
    }
    if (Status s = g.add_object(static_cast<uint64_t>(id->i), t->id, std::move(props)); !s.is_ok()) return s;
  }
  for (const auto& l : links->items) {
    if (l.items.size() != 3) return Status(Code::InvalidArgument, "link must be [src, type, dst]");
    const LinkType* lt = schema.find_link(l.items[1].s);
    if (!lt) return Status(Code::Schema, "unknown link type " + l.items[1].s);
    Status s = g.add_link(static_cast<uint64_t>(l.items[0].i), lt->id, static_cast<uint64_t>(l.items[2].i));
    if (!s.is_ok()) return s;
  }
  return g;
}

SuiteReport run_reference_fixtures(const std::string& dir) {
  SuiteReport r{"reference fixtures", 0, 0, {}};
  auto g = load_fixture_graph(dir + "/graph.json");
  if (!g.is_ok()) {
    note(r, g.status().to_string());
    return r;
  }
  auto cases = json::parse_file(dir + "/cases.json");
  if (!cases.is_ok()) {
    note(r, cases.status().to_string());
    return r;
  }
  for (const auto& c : cases.value().items) {
    ++r.total;
    std::string name = c.get("name") ? c.get("name")->s : "?";
    std::string text = c.get("query") ? c.get("query")->s : "";
    auto parsed = q::parse(text);
    Result<ResultSet> got = parsed.is_ok() ? ref::evaluate(g.value(), parsed.value()) : Result<ResultSet>(parsed.status());
    if (const json::Node* err = c.get("error")) {
      if (!got.is_ok() && err->s == code_name(got.status().code())) ++r.passed;
      else note(r, name + ": expected error " + err->s + ", got " + (got.is_ok() ? "rows" : got.status().to_string()));
      continue;
    }
    if (!got.is_ok()) {
      note(r, name + ": " + got.status().to_string());
      continue;
    }
    const json::Node* rows = c.get("rows");
    if (!rows) {
      note(r, name + ": case has neither rows nor error");
      continue;
    }
    std::string why;
    if (same_results(expected_rows(*rows, got.value()), got.value(), why)) ++r.passed;
    else note(r, name + ": " + why);
  }
  return r;
}

// ------------------------------------------------------------- conformance

SuiteReport run_conformance(const ConformOptions& opts) {
  SuiteReport r{"conformance", 0, 0, {}};
  Generator gen(opts.data);
  auto graph = ref::build_graph(gen);
  if (!graph.is_ok()) {
    note(r, "reference graph: " + graph.status().to_string());
    return r;
  }
  StoreOptions so;
  so.dir = opts.store_dir;
  auto engine = Engine::open(so);
  if (!engine.is_ok()) {
    Status load = Engine::bulk_load(so, gen);
    if (load.is_ok()) engine = Engine::open(so);
    else engine = load;
  }
  if (!engine.is_ok()) note(r, "engine unavailable: " + engine.status().to_string());

  QueryGenerator qg(gen, opts.qgen);
  uint64_t ref_ok = 0, ref_err = 0;
  double ref_ms = 0;
  for (uint64_t i = 0; i < opts.queries; ++i) {
    ++r.total;
    q::Query query = qg.make(i);
    std::string text = q::to_string(query);
    if (opts.print_queries) std::printf("%llu\t%s\n", static_cast<unsigned long long>(i), text.c_str());
    // Round-trip through the parser so the engine sees exactly the text.
    auto parsed = q::parse(text);
    if (!parsed.is_ok()) {
      note(r, "query " + std::to_string(i) + " does not parse: " + parsed.status().to_string() + " | " + text);
      continue;
    }
    auto t0 = std::chrono::steady_clock::now();
    auto want = ref::evaluate(graph.value(), parsed.value());
    ref_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (want.is_ok()) ++ref_ok;
    else ++ref_err;
    if (!engine.is_ok()) continue;
    auto got = engine.value()->query(parsed.value());
    if (!want.is_ok() || !got.is_ok()) {
      if (!want.is_ok() && !got.is_ok() && want.status().code() == got.status().code()) ++r.passed;
      else note(r, "query " + std::to_string(i) + ": " + (want.is_ok() ? "engine " + got.status().to_string() : "reference " + want.status().to_string()));
      continue;
    }
    std::string why;
    if (same_results(want.value(), got.value(), why)) ++r.passed;
    else note(r, "query " + std::to_string(i) + ": " + why + " | " + text);
  }
  char buf[200];
  std::snprintf(buf, sizeof buf, "data: %llu objects, %zu links; reference answered %llu, errored %llu, %.0f ms total",
                static_cast<unsigned long long>(gen.total_objects()), graph.value().link_count(),
                static_cast<unsigned long long>(ref_ok), static_cast<unsigned long long>(ref_err), ref_ms);
  r.notes.insert(r.notes.begin(), buf);
  return r;
}

// ------------------------------------------------------------------- crash

const std::vector<ActionSpec>& standard_actions() {
  static const std::vector<ActionSpec> kActions = {
      {"create_order", "(customer: Customer, employee: Employee, amount_cents: int)",
       "creates an Order with placed_by and handled_by links"},
      {"reassign_order", "(order: Order, employee: Employee)",
       "replaces the handled_by link and sets status to 'open'"},
      {"cancel_order", "(order: Order)", "sets status to 'cancelled' and removes every tagged link of the order"},
      {"merge_customers", "(keep: Customer, drop: Customer)",
       "moves every placed_by and viewed link from drop to keep, then deletes drop"},
      {"bulk_reprice", "(category: string, pct: int)",
       "changes price_cents of every Product in a category; touches thousands of objects and index entries"},
      {"restructure_team", "(manager: Employee, new_manager: Employee)",
       "moves every reports_to link pointing at manager to new_manager"},
  };
  return kActions;
}

namespace {

// run_crash_scenario performs one crash test. The steps after bulk_load are
// written against the engine API and start doing real work once the store
// exists (OG-120, OG-145, OG-520).
Status run_crash_scenario(const CrashOptions& opts, const WritePoint& wp, const ActionSpec& action) {
  StoreOptions so;
  so.dir = opts.store_dir + "/" + wp.id + "-" + action.name;
  Generator gen(GenConfig{1, 0.0001});
  if (Status s = Engine::bulk_load(so, gen); !s.is_ok()) return s;

  pid_t child = fork();
  if (child < 0) return Status(Code::IoError, "fork failed");
  if (child == 0) {
    crash::arm(wp.name, 1);
    auto e = Engine::open(so);
    if (!e.is_ok()) _exit(3);
    auto out = e.value()->execute(ActionCall{action.name, {}});
    _exit(out.is_ok() ? 0 : 4);
  }
  int status = 0;
  waitpid(child, &status, 0);
  if (!WIFEXITED(status) || (WEXITSTATUS(status) != 137 && WEXITSTATUS(status) != 0))
    return Status(Code::InvalidArgument, "child exited with an unexpected status");

  auto reopened = Engine::open(so);
  if (!reopened.is_ok()) return reopened.status();
  // The recovered state must equal the state before the action or the state
  // after it, never anything in between. Computing both digests needs the
  // reference action semantics (OG-520) and the state digest query (OG-524).
  return not_implemented("OG-524", "state digest comparison after recovery");
}

}  // namespace

SuiteReport run_crash_suite(const CrashOptions& opts) {
  SuiteReport r{"crash scenarios", 0, 0, {}};
  for (const WritePoint& wp : write_points()) {
    for (const ActionSpec& a : standard_actions()) {
      std::string id = std::string(wp.id) + "/" + a.name;
      if (!opts.filter.empty() && id.find(opts.filter) == std::string::npos) continue;
      ++r.total;
      Status s = run_crash_scenario(opts, wp, a);
      if (s.is_ok()) ++r.passed;
      else note(r, id + ": " + s.to_string(), 3);
    }
  }
  size_t reached = 0;
  for (const WritePoint& wp : write_points()) reached += crash::hits(wp.name) > 0 ? 1 : 0;
  r.notes.push_back("write points reached during this run: " + std::to_string(reached) + "/" +
                    std::to_string(write_points().size()));
  return r;
}

// ------------------------------------------------------------- concurrency

const std::vector<ConcurrencyScenario>& concurrency_scenarios() {
  static const std::vector<ConcurrencyScenario> kScenarios = {
      {"C01-lost-update", 64, "64 clients increment one property 1,000 times each; final value is exact"},
      {"C02-first-committer-wins", 32, "conflicting writes to one object: exactly one commits, the rest get CONFLICT"},
      {"C03-link-race", 32, "concurrent link and unlink of the same pair: final state matches the commit order"},
      {"C04-snapshot-stability", 8, "a long traversal returns identical results while 10,000 actions commit"},
      {"C05-atomic-visibility", 16, "readers never see some but not all effects of merge_customers"},
      {"C06-readers-never-abort", 128, "read-only transactions never fail with CONFLICT"},
      {"C07-no-phantoms", 16, "re-running a pattern inside one snapshot returns the same bindings"},
      {"C08-delete-under-traversal", 16, "objects deleted during a traversal stay visible to older snapshots"},
      {"C09-unique-key", 64, "concurrent create_order calls never produce two orders with one key"},
      {"C10-gc-safety", 8, "version pruning never removes a version visible to the oldest live snapshot"},
      {"C11-checkpoint-under-load", 32, "checkpoints run while writers commit; no commit is lost"},
      {"C12-crash-under-load", 32, "crash during 32 concurrent committers; recovered state is a prefix of commits"},
      {"C13-bulk-vs-point", 16, "bulk_reprice and point updates on the same products serialise correctly"},
      {"C14-guarded-action", 32, "actions with GUARD predicates prevent write skew on declared constraints"},
      {"C15-scan-vs-compaction", 8, "full scans stay correct while adjacency pages are compacted"},
      {"C16-thousand-clients", 1000, "1,000 sessions mix actions and queries; the history checker finds no anomaly"},
  };
  return kScenarios;
}

SuiteReport run_concurrency_suite(const std::string& store_dir) {
  SuiteReport r{"concurrency scenarios", 0, 0, {}};
  StoreOptions so;
  so.dir = store_dir;
  auto e = Engine::open(so);
  for (const auto& sc : concurrency_scenarios()) {
    ++r.total;
    if (!e.is_ok()) {
      note(r, std::string(sc.id) + ": " + e.status().to_string(), 3);
      continue;
    }
    // Each scenario drives the engine from sc.clients threads and feeds the
    // recorded history to the snapshot-isolation checker (OG-540..OG-546).
    note(r, std::string(sc.id) + ": " + not_implemented("OG-540", "concurrency scenario driver").to_string(), 3);
  }
  return r;
}

// ------------------------------------------------------------------- bench

SuiteReport run_bench(const BenchOptions& opts) {
  SuiteReport r{"latency budgets", 0, 0, {}};
  auto doc = json::parse_file(opts.budgets);
  if (!doc.is_ok()) {
    note(r, doc.status().to_string());
    return r;
  }
  StoreOptions so;
  so.dir = opts.store_dir;
  auto engine = Engine::open(so);
  if (!engine.is_ok()) note(r, "engine unavailable: " + engine.status().to_string());

  if (const json::Node* queries = doc.value().get("queries")) {
    for (const auto& qn : queries->items) {
      ++r.total;
      std::string id = qn.get("id") ? qn.get("id")->s : "?";
      auto parsed = q::parse(qn.get("ogql") ? qn.get("ogql")->s : "");
      if (!parsed.is_ok()) {
        note(r, id + ": budget query does not parse: " + parsed.status().to_string(), 40);
        continue;
      }
      if (!engine.is_ok()) {
        note(r, id + ": not measured", 40);
        continue;
      }
      std::vector<double> ms;
      bool failed = false;
      for (int i = 0; i < opts.repetitions + 1 && !failed; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        failed = !engine.value()->query(parsed.value()).is_ok();
        if (i > 0) ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      }
      double worst = 0;
      for (double m : ms) worst = m > worst ? m : worst;
      double budget = qn.get("p95_ms") ? qn.get("p95_ms")->number() : 0;
      if (!failed && worst <= budget) ++r.passed;
      else note(r, id + ": worst " + std::to_string(worst) + " ms, budget " + std::to_string(budget) + " ms", 40);
    }
  }
  if (const json::Node* others = doc.value().get("system")) {
    for (const auto& b : others->items) {
      ++r.total;
      std::string id = b.get("id") ? b.get("id")->s : "?";
      // load time, commit latency, throughput, recovery time and memory are
      // measured by the system benchmark driver (OG-610..OG-616).
      note(r, id + ": " + not_implemented("OG-610", "system benchmark driver").to_string(), 40);
    }
  }
  return r;
}

}  // namespace og
