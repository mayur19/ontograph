// ontograph: command line entry point for the generator, reference
// evaluator and the test suites. Run `ontograph help` for the list.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "engine/engine.h"
#include "gen/generator.h"
#include "harness/crash.h"
#include "harness/suites.h"
#include "qgen/qgen.h"
#include "query/parser.h"
#include "ref/evaluator.h"

using namespace og;

namespace {

struct Args {
  std::string command;
  std::map<std::string, std::string> flags;
  std::vector<std::string> positional;

  std::string get(const std::string& k, const std::string& def) const {
    auto it = flags.find(k);
    return it == flags.end() ? def : it->second;
  }
  double num(const std::string& k, double def) const {
    auto it = flags.find(k);
    return it == flags.end() ? def : std::strtod(it->second.c_str(), nullptr);
  }
  bool has(const std::string& k) const { return flags.count(k) > 0; }
};

Args parse_args(int argc, char** argv) {
  Args a;
  if (argc > 1) a.command = argv[1];
  for (int i = 2; i < argc; ++i) {
    std::string s = argv[i];
    if (s.rfind("--", 0) == 0) {
      std::string key = s.substr(2);
      auto eq = key.find('=');
      if (eq != std::string::npos) a.flags[key.substr(0, eq)] = key.substr(eq + 1);
      else if (i + 1 < argc && std::strncmp(argv[i + 1], "--", 2) != 0) a.flags[key] = argv[++i];
      else a.flags[key] = "1";
    } else {
      a.positional.push_back(s);
    }
  }
  return a;
}

GenConfig gen_config(const Args& a) {
  GenConfig c;
  c.seed = static_cast<uint64_t>(a.num("seed", 1));
  c.scale = a.num("scale", 0.0001);
  return c;
}

std::string source_path(const std::string& rel) { return std::string(OG_SOURCE_DIR) + "/" + rel; }

int print_report(const SuiteReport& r) {
  std::printf("%s\n", r.summary().c_str());
  for (const auto& n : r.notes) std::printf("  %s\n", n.c_str());
  return 0;
}

int cmd_gen(const Args& a) {
  Generator g(gen_config(a));
  const Schema& s = g.schema();
  bool count_only = a.has("count-only");
  uint64_t objects = 0, links = 0;
  g.for_each_object([&](const ObjectRecord& r) {
    ++objects;
    if (count_only) return;
    std::string line = "O\t" + std::to_string(r.id) + "\t" + s.type(r.type).name;
    for (const auto& [idx, v] : r.props) line += "\t" + s.type(r.type).props[idx].name + "=" + v.to_json();
    std::printf("%s\n", line.c_str());
  });
  g.for_each_link([&](const GenLink& l) {
    ++links;
    if (!count_only)
      std::printf("L\t%llu\t%s\t%llu\n", static_cast<unsigned long long>(l.src), s.link(l.link).name.c_str(),
                  static_cast<unsigned long long>(l.dst));
  });
  if (count_only) std::printf("objects %llu\nlinks %llu\n", static_cast<unsigned long long>(objects), static_cast<unsigned long long>(links));
  return 0;
}

int cmd_expect(const Args& a) {
  Generator g(gen_config(a));
  const Schema& s = g.schema();
  std::printf("%-12s %14s\n", "type", "objects");
  for (const auto& t : s.types()) std::printf("%-12s %14llu\n", t.name.c_str(), static_cast<unsigned long long>(g.count(t.id)));
  std::printf("%-12s %14llu\n\n", "total", static_cast<unsigned long long>(g.total_objects()));
  std::printf("%-34s %16s %9s %9s\n", "link spec", "links", "out avg", "in avg");
  for (size_t i = 0; i < s.link_specs().size(); ++i) {
    const LinkSpec& l = s.link_specs()[i];
    std::string name = s.type(l.from).name + " -" + s.link(l.link_type).name + "-> " + s.type(l.to).name;
    std::printf("%-34s %16.0f %9.2f %9.2f\n", name.c_str(), g.expected_links(i), g.out_degree(i), g.in_degree(i));
  }
  std::printf("%-34s %16.0f\n", "total", g.expected_total_links());
  return 0;
}

int cmd_parse(const Args& a) {
  if (a.positional.empty()) return std::fprintf(stderr, "usage: ontograph parse '<query>'\n"), 2;
  auto q = q::parse(a.positional[0]);
  if (!q.is_ok()) return std::fprintf(stderr, "%s\n", q.status().to_string().c_str()), 1;
  std::printf("%s\n", q::to_string(q.value()).c_str());
  return 0;
}

int cmd_ref(const Args& a) {
  if (a.positional.empty()) return std::fprintf(stderr, "usage: ontograph ref [--scale s] '<query>'\n"), 2;
  auto q = q::parse(a.positional[0]);
  if (!q.is_ok()) return std::fprintf(stderr, "%s\n", q.status().to_string().c_str()), 1;
  Result<ref::Graph> g = a.has("fixture") ? load_fixture_graph(source_path("tests/reference/graph.json"))
                                          : ref::build_graph(Generator(gen_config(a)));
  if (!g.is_ok()) return std::fprintf(stderr, "%s\n", g.status().to_string().c_str()), 1;
  auto r = ref::evaluate(g.value(), q.value());
  if (!r.is_ok()) return std::fprintf(stderr, "%s\n", r.status().to_string().c_str()), 1;
  std::printf("%s\n", to_json(r.value()).c_str());
  return 0;
}

int cmd_qgen(const Args& a) {
  Generator g(gen_config(a));
  QGenConfig qc;
  qc.seed = static_cast<uint64_t>(a.num("qseed", 7));
  QueryGenerator qg(g, qc);
  auto n = static_cast<uint64_t>(a.num("n", 20));
  for (uint64_t i = 0; i < n; ++i) std::printf("%s\n", q::to_string(qg.make(i)).c_str());
  return 0;
}

int cmd_conform(const Args& a) {
  ConformOptions o;
  o.data = gen_config(a);
  o.qgen.seed = static_cast<uint64_t>(a.num("qseed", 7));
  o.queries = static_cast<uint64_t>(a.num("queries", 2000));
  o.store_dir = a.get("dir", o.store_dir);
  o.print_queries = a.has("print");
  return print_report(run_conformance(o));
}

int cmd_crash(const Args& a) {
  CrashOptions o;
  o.store_dir = a.get("dir", o.store_dir);
  o.filter = a.get("filter", "");
  return print_report(run_crash_suite(o));
}

int cmd_bench(const Args& a) {
  BenchOptions o;
  o.budgets = a.get("budgets", source_path("bench/budgets.json"));
  o.store_dir = a.get("dir", o.store_dir);
  return print_report(run_bench(o));
}

int cmd_load(const Args& a) {
  StoreOptions so;
  so.dir = a.get("dir", "build/store");
  Status s = Engine::bulk_load(so, Generator(gen_config(a)));
  std::printf("%s\n", s.to_string().c_str());
  return s.is_ok() ? 0 : 1;
}

void usage() {
  std::printf(
      "usage: ontograph <command> [flags]\n\n"
      "  expect      [--scale s]                 expected object and link counts\n"
      "  gen         [--scale s] [--seed n] [--count-only]   stream objects and links as TSV\n"
      "  parse       '<query>'                   print the canonical form of a query\n"
      "  ref         [--scale s | --fixture] '<query>'  answer a query with the reference evaluator\n"
      "  qgen        [--n N] [--qseed n]         print generated conformance queries\n"
      "  fixtures                                check the reference against hand-worked cases\n"
      "  conform     [--queries N] [--scale s] [--print]  engine vs reference on random queries\n"
      "  crash       [--filter text]             crash injection scenarios\n"
      "  concurrency                             snapshot isolation scenarios\n"
      "  bench       [--budgets file]            latency budgets at full scale\n"
      "  load        --dir d [--scale s]         bulk load a store\n"
      "  serve       --dir d [--port p]          HTTP API for the web console\n");
}

}  // namespace

int main(int argc, char** argv) {
  crash::arm_from_env();
  Args a = parse_args(argc, argv);
  if (a.command == "expect") return cmd_expect(a);
  if (a.command == "gen") return cmd_gen(a);
  if (a.command == "parse") return cmd_parse(a);
  if (a.command == "ref") return cmd_ref(a);
  if (a.command == "qgen") return cmd_qgen(a);
  if (a.command == "fixtures") return print_report(run_reference_fixtures(source_path("tests/reference")));
  if (a.command == "conform") return cmd_conform(a);
  if (a.command == "crash") return cmd_crash(a);
  if (a.command == "concurrency") return print_report(run_concurrency_suite(a.get("dir", "build/store-conc")));
  if (a.command == "bench") return cmd_bench(a);
  if (a.command == "load") return cmd_load(a);
  if (a.command == "serve") {
    std::printf("%s\n", not_implemented("OG-701", "the HTTP API").to_string().c_str());
    return 1;
  }
  usage();
  return a.command.empty() || a.command == "help" ? 0 : 2;
}
