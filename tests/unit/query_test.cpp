#include <algorithm>
#include <cmath>
#include <set>

#include "gen/generator.h"
#include "harness/crash.h"
#include "harness/json.h"
#include "harness/suites.h"
#include "qgen/qgen.h"
#include "query/analyze.h"
#include "query/parser.h"
#include "ref/evaluator.h"
#include "test.h"

using namespace og;

TEST(value_ordering_and_nulls) {
  CHECK(total_order(Value::null(), Value::integer(-5)) < 0);
  CHECK(total_order(Value::integer(2), Value::real(2.0)) == 0);
  CHECK(total_order(Value::real(1.5), Value::string("a")) < 0);
  CHECK(!sql_compare(Value::null(), Value::null()));
  CHECK(!sql_compare(Value::string("1"), Value::integer(1)));
  CHECK(!same_result(Value::integer(3), Value::real(3.0)));
  CHECK(same_result(Value::real(1.0), Value::real(1.0 + 1e-12)));
}

TEST(generator_is_deterministic) {
  Generator a(GenConfig{42, 0.0001}), b(GenConfig{42, 0.0001}), c(GenConfig{43, 0.0001});
  CHECK(encode_record(a.object(7, 17)) == encode_record(b.object(7, 17)));
  CHECK(encode_record(a.object(7, 17)) != encode_record(c.object(7, 17)));
  std::vector<uint64_t> x, y;
  a.links_from(14, 3, x);
  b.links_from(14, 3, y);
  CHECK(x == y);
}

TEST(generator_counts_match_expectation) {
  Generator g(GenConfig{1, 0.0001});
  // tiny types round up to one object each
  CHECK(g.total_objects() >= 10'000 && g.total_objects() <= 10'002);
  uint64_t links = 0;
  std::set<std::tuple<uint64_t, uint16_t, uint64_t>> seen;
  bool dup = false;
  g.for_each_link([&](const GenLink& l) {
    ++links;
    dup = dup || !seen.insert({l.src, l.link, l.dst}).second;
    auto [st, si] = g.locate(l.src);
    auto [dt, di] = g.locate(l.dst);
    (void)si;
    (void)di;
    CHECK(st < g.schema().types().size() && dt < g.schema().types().size());
  });
  CHECK(!dup);
  // Fixed and hierarchy specs are exact; uniform counts are random and must
  // sit within four standard deviations of their expectation.
  std::vector<uint64_t> dst;
  for (size_t s = 0; s < g.schema().link_specs().size(); ++s) {
    const LinkSpec& spec = g.schema().link_specs()[s];
    uint64_t n = 0;
    for (uint64_t i = 0; i < g.count(spec.from); ++i) {
      g.links_from(s, i, dst);
      n += dst.size();
    }
    double want = g.expected_links(s);
    if (spec.count == CountRule::Uniform) {
      uint64_t pool = g.count(spec.to) - (spec.from == spec.to ? 1 : 0);
      double m = 0, m2 = 0;
      for (int v = spec.lo; v <= spec.hi; ++v) {
        double x = static_cast<double>(std::min<uint64_t>(static_cast<uint64_t>(v), pool));
        m += x;
        m2 += x * x;
      }
      int span = spec.hi - spec.lo + 1;
      double var = m2 / span - (m / span) * (m / span);
      double sigma = std::sqrt(var * static_cast<double>(g.count(spec.from)));
      CHECK(std::abs(static_cast<double>(n) - want) <= 4 * sigma + 1);
    }
    else CHECK_EQ(static_cast<double>(n), want);
    links -= n;
  }
  CHECK_EQ(links, uint64_t{0});
}

TEST(full_scale_shape) {
  Generator g(GenConfig{1, 1.0});
  CHECK_EQ(g.total_objects(), uint64_t{100'000'000});
  double links = g.expected_total_links();
  CHECK(links > 0.98e9 && links < 1.02e9);
}

TEST(parser_round_trip) {
  const char* queries[] = {
      "MATCH (o:Order)-[:placed_by]->(c:Customer) WHERE o.amount_cents > 100 AND c.segment = 'retail' RETURN c.name, count(*) ORDER BY 2 DESC LIMIT 5",
      "MATCH (r:Region)<-[:located_in]-(x) WHERE NOT (x.name IS NULL OR id(x) < 10) RETURN DISTINCT r.code AS code ORDER BY code",
      "MATCH (e:Employee)-[:reports_to*1..4]->(m:Employee) RETURN m.name, count(*)",
      "MATCH (p:Product) WHERE p.category IN ['cat-01', 'cat-02', NULL] RETURN avg(p.price_cents), min(p.sku)",
      "MATCH (s:Supplier) WHERE s.rating >= 4.5 AND s.name <> 'it''s' RETURN s.name",
  };
  for (const char* text : queries) {
    auto q = q::parse(text);
    CHECK_OK(q);
    std::string canon = q::to_string(q.value());
    auto again = q::parse(canon);
    CHECK_OK(again);
    CHECK(q::to_string(again.value()) == canon);
  }
}

TEST(parser_reports_codes) {
  CHECK(q::parse("MATCH (o:Order RETURN o.status").status().code() == Code::Syntax);
  CHECK(q::parse("OPTIONAL MATCH (o) RETURN count(*)").status().code() == Code::NotImplemented);
  CHECK(q::parse("MATCH (o) WHERE o.qty + 1 > 2 RETURN count(*)").status().code() == Code::NotImplemented);
  CHECK(q::parse("MATCH (o)-[:x]-(p) RETURN count(*)").status().code() == Code::Syntax);
}

TEST(analyzer_rejects_bad_queries) {
  const Schema& s = Schema::business();
  auto code = [&](const char* text) {
    auto q = q::parse(text);
    if (!q.is_ok()) return q.status().code();
    return q::analyze(q.value(), s).status().code();
  };
  CHECK(code("MATCH (o:Ordr) RETURN count(*)") == Code::Schema);
  CHECK(code("MATCH (o:Order) RETURN o.nope") == Code::Schema);
  CHECK(code("MATCH (o:Order) WHERE o.status > 3 RETURN count(*)") == Code::Type);
  CHECK(code("MATCH (o:Order) WHERE count(*) > 3 RETURN count(*)") == Code::Type);
  CHECK(code("MATCH (o:Order) RETURN sum(o.status)") == Code::Type);
  CHECK(code("MATCH (o:Order) RETURN o.status LIMIT 3") == Code::Syntax);
  CHECK(code("MATCH (o:Order) RETURN o.status ORDER BY o.priority") == Code::Schema);
  CHECK(code("MATCH (o:Order) RETURN o.status ORDER BY o.status") == Code::Ok);
}

TEST(reference_fixtures_pass) {
  SuiteReport r = run_reference_fixtures(std::string(OG_SOURCE_DIR) + "/tests/reference");
  for (const auto& n : r.notes) std::printf("  %s\n", n.c_str());
  CHECK(r.total >= 25);
  CHECK_EQ(r.passed, r.total);
}

TEST(generated_queries_are_valid) {
  Generator g(GenConfig{1, 0.0001});
  auto graph = ref::build_graph(g);
  CHECK_OK(graph);
  QueryGenerator qg(g, QGenConfig{});
  for (uint64_t i = 0; i < 150; ++i) {
    std::string text = q::to_string(qg.make(i));
    auto q = q::parse(text);
    if (!q.is_ok()) ::og::test::fail(__FILE__, __LINE__, text + " -> " + q.status().to_string());
    CHECK(q::to_string(q.value()) == text);
    auto r = ref::evaluate(graph.value(), q.value());
    if (!r.is_ok()) ::og::test::fail(__FILE__, __LINE__, text + " -> " + r.status().to_string());
  }
  CHECK(q::to_string(qg.make(5)) == q::to_string(QueryGenerator(g, QGenConfig{}).make(5)));
}

TEST(crash_points_count_hits) {
  crash::reset_hits();
  crash::point("wal.append.begin");
  crash::point("wal.append.begin");
  CHECK_EQ(crash::hits("wal.append.begin"), uint64_t{2});
  CHECK_EQ(write_points().size(), size_t{33});
  std::set<std::string> names;
  for (const auto& wp : write_points()) names.insert(wp.name);
  CHECK_EQ(names.size(), write_points().size());
}

TEST(json_reader) {
  auto n = json::parse(R"({"a": [1, 2.0, "xA", null, true], "b": {"c": -3}})");
  CHECK_OK(n);
  const json::Node* a = n.value().get("a");
  CHECK(a && a->items.size() == 5);
  CHECK(a->items[0].kind == json::Node::Kind::Int);
  CHECK(a->items[1].kind == json::Node::Kind::Double);
  CHECK(a->items[2].s == "xA");
  CHECK(n.value().get("b")->get("c")->i == -3);
  CHECK(!json::parse("{\"a\": }").is_ok());
}

TEST(budget_queries_parse_and_analyze) {
  auto doc = json::parse_file(std::string(OG_SOURCE_DIR) + "/bench/budgets.json");
  CHECK_OK(doc);
  const json::Node* queries = doc.value().get("queries");
  CHECK(queries && queries->items.size() >= 12);
  for (const auto& qn : queries->items) {
    auto q = q::parse(qn.get("ogql")->s);
    if (!q.is_ok()) ::og::test::fail(__FILE__, __LINE__, qn.get("id")->s + ": " + q.status().to_string());
    auto a = q::analyze(q.value(), Schema::business());
    if (!a.is_ok()) ::og::test::fail(__FILE__, __LINE__, qn.get("id")->s + ": " + a.status().to_string());
  }
}
