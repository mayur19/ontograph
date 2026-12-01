# Ontograph

Ontograph is a graph store for business objects. Think of every customer,
order, product, shipment and invoice in a company as an object, and every
"placed by", "ships from" and "reports to" as a typed link between them.
Ontograph keeps all of that on local disk and lets you ask questions that
mix paths, filters and aggregations in one query:

```
MATCH (r:Region)<-[:located_in]-(c:Customer)<-[:placed_by]-(o:Order)
WHERE r.code = 'R-00000017' AND o.status = 'returned'
RETURN c.segment, count(*), sum(o.amount_cents)
ORDER BY 1
```

Changes go through *actions*, small named transactions declared next to the
schema (`reassign_order`, `merge_customers`, ...), which run under snapshot
isolation and either happen completely or not at all.

The target is 100 million objects and a billion links on a single machine
with 4 cores and 16 GB of RAM. The store is a lot bigger than memory, so the
interesting work is in the planner (which end of a path to start from when
some objects have a million links and most have five), the on-disk
structures, and keeping writes atomic through crashes.

**Status: early.** The data generator, the query language front end, a
reference evaluator and all of the test harnesses work. The engine itself,
the part that stores data on disk and answers queries fast, is not written
yet. See [the tasks](docs/TASKS.md).

## Where things stand

| Area | Done | Pending |
|---|---|---|
| Data generator | Seeded generator for the business ontology, 100M objects / 999M links at scale 1, deterministic per object, analytic count check | Partitioned and binary output, full-scale throughput, ontology from a file (OG-001..008) |
| Page storage | 8 KiB pages with CRC32C, page file with free list, slotted pages, object record codec | Buffer pool, heap, extents, overflow values, verify tool (OG-101..114) |
| Bulk loading | Interface only | Object load, external-sort adjacency build for 1B links, bottom-up indexes, restartable phases (OG-120..129) |
| Indexes | Interface only | B+tree with prefix compression, splits, merges, optimistic concurrency, order-preserving keys (OG-130..137) |
| Adjacency | Interface only | Compressed neighbour lists in both directions, overflow chains for power-law heads (OG-150..156) |
| Log and recovery | 33 named crash points and the arming mechanism | Log, group commit, full-page images, checkpoints, redo/undo, restartable recovery (OG-140..149) |
| Query language | Lexer, parser, printer, static checks for the core grammar | Variable-length links in the reference, OPTIONAL MATCH, EXISTS, HAVING, WITH, arithmetic and more (OG-221..249) |
| Reference evaluator | Brute-force evaluator for the core grammar, passes 28 hand-worked cases | Extended grammar, lazy full-scale reference, shrinker (OG-221..229) |
| Planner | Nothing | Plan IR, join order enumeration, skew-aware cardinality, meet-in-the-middle, early aggregation (OG-301..323) |
| Execution | Nothing | Parallel pipelines, skew-aware expansion, spilling aggregation and sort, exact sums (OG-401..415) |
| Transactions and actions | Interfaces, action catalogue | MVCC for objects, links and indexes, first-committer-wins, guards, action language, GC (OG-501..529) |
| Crash and concurrency suites | Runners, 198 crash scenarios and 16 concurrency scenarios defined | Crash driver, state digest, history checker for snapshot isolation (OG-530..549) |
| Benchmarks | Harness and 21 written budgets | Meeting them (OG-601..616) |
| Server and console | Static console (query editor, results, object inspector) in TypeScript | HTTP server, endpoints, graph view, browser tests (OG-701..712) |

Current bars (`make bars`):

| Bar | Result |
|---|---|
| Reference fixtures | 28/28 |
| Query conformance, 2,000 random queries | 0/2,000 (no engine yet) |
| Crash scenarios | 0/198, write points reached 0/33 |
| Concurrency scenarios | 0/16 |
| Latency and system budgets | 0/21 |

## Stack

* **Engine and tools:** C++20, CMake 3.20+, gcc or clang. No third-party
  libraries: the page store, B+trees, log, JSON reader and test runner are
  all part of the code base.
* **Console:** TypeScript compiled with `tsc` to plain ES modules. No
  framework and no bundler; the only dev dependency is TypeScript.
* **Browser tests (planned):** Playwright against a local store.
* Runs offline on Linux. Everything is generated locally; nothing is
  downloaded at build or test time.

## Building

```
make build          # cmake + build into ./build
make test           # unit tests
make bars           # every bar, with pass/total
make web            # compile the console into web/dist
```

Useful commands:

```
build/ontograph expect --scale 1                 # object and link counts at full size
build/ontograph gen --scale 0.0001 | head        # the generated data as TSV
build/ontograph qgen --n 10                      # sample conformance queries
build/ontograph ref "MATCH (o:Order) RETURN o.status, count(*) ORDER BY 1"
build/ontograph ref --fixture "MATCH (e:Employee)-[:reports_to]->(m) RETURN e.name, m.name ORDER BY 1"
```

## Documents

* [docs/SPEC.md](docs/SPEC.md): data model, OGQL, semantics, actions, API
* [docs/STORAGE.md](docs/STORAGE.md): on-disk design
* [docs/BARS.md](docs/BARS.md): what "working" means, and how it is checked
* [docs/TASKS.md](docs/TASKS.md): the work that is left

## Layout

```
src/common     status codes, deterministic RNG, CRC32C
src/model      values and the business ontology
src/storage    pages, page file, slotted pages, records
src/gen        seeded data generator
src/query      OGQL parser, printer, static checks
src/ref        reference graph and evaluator, result comparison
src/qgen       random query generator
src/engine     the disk engine (interfaces and stubs)
src/harness    fixtures, conformance, crash, concurrency, bench suites
src/cli        the ontograph command
tests          unit tests and hand-worked reference cases
bench          latency and system budgets
web            the console
```

## License

MIT, see [LICENSE](LICENSE).
