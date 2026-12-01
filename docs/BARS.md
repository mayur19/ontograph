# Bars

The checks that decide whether Ontograph works. Each one is a command that
prints `passed/total`. None of them may be weakened to make a run pass: if a
bar turns out to be wrong, fix it in a separate change that says why.

| Bar | Command | Today |
|---|---|---|
| Reference fixtures | `ontograph fixtures` | 28/28 |
| Query conformance (dev scale) | `ontograph conform` | 0/2,000 |
| Crash scenarios | `ontograph crash` | 0/198, 0/33 write points reached |
| Concurrency scenarios | `ontograph concurrency` | 0/16 |
| Latency and system budgets | `ontograph bench` | 0/21 |

`make bars` runs all of them.

## 1. Generated data

All data is generated; nothing is loaded from outside. `ontograph gen`
produces 100,000,000 objects and 999,144,980 ± 0.1% links at scale 1 from a
seed (docs/SPEC.md §3). Smaller scales are the same distributions scaled
down: 0.0001 (10,000 objects) for development, 0.001 (100,000 objects,
about 1 million links) for the deeper conformance run, 0.01 for loader and
planner work, 1.0 for the budgets.

## 2. Query conformance

The engine must return the same answer as the reference evaluator on random
queries (comparison rule: docs/SPEC.md §9).

* Queries come from the seeded generator in `src/qgen`. Query *i* of query
  seed *s* is always the same text. Literals are taken from real generated
  objects so filters select something. Patterns are capped by estimated
  binding count so the reference can answer them. Ordered queries sort on
  every returned column.
* The text is printed and re-parsed before it is run, so the engine sees
  exactly what a user would type.
* Levels:
  * **dev**: scale 0.0001, 2,000 queries, query seed 7 (`ontograph conform`)
  * **deep**: scale 0.001, 20,000 queries, query seeds 7 and 8 (OG-229)
  * **full**: scale 1, 500 anchored queries against the lazy reference (OG-223)
* The bar is **all queries pass at every level**. A single wrong rank, tie
  order, NULL or rounding difference is a failure.
* The reference itself is pinned by 28 hand-worked cases in
  `tests/reference/cases.json`. Cases for the extended grammar wait in
  `pending_cases.json` and move over as their tasks land.

## 3. Latency budgets

`bench/budgets.json` lists 14 queries with p50 and p95 budgets and 7 system
budgets (load time, commit latency, throughput, recovery time, memory, store
size, mixed workload with 1,000 clients).

* Full scale, seed 1, on the target profile: 4 cores, 16 GB RAM, local SSD.
  The store is bigger than memory and the buffer pool is 8 GB.
* Each query runs once untimed, then 5 timed runs; the worst timed run must
  be within `p95_ms`.
* The queries are chosen so that a wrong plan misses by a wide margin:
  starting Q03 from the 2 million returned orders instead of the region, or
  expanding Q12 through the popular products instead of from the filtered
  customers, costs 10-100x.
* The bar is **all 21 budgets met**.

## 4. Crash injection

Every point where the engine changes durable state calls
`crash::point(name)`. The 33 write points are listed in
`src/harness/crash.cpp`: log appends and flushes, page writes (including a
torn half-page write), meta and free-list updates, B+tree splits and merges,
adjacency updates in each direction, version installation, commit
publication, garbage collection, checkpoints, statistics, index
maintenance, and redo and undo during recovery itself.

A scenario is one write point combined with one of the six standard
actions, 198 in total. For each:

1. bulk load a fresh store at scale 0.0001;
2. fork a child that arms the write point and runs the action; the child
   dies with `_exit(137)` the moment the point is reached;
3. reopen the store (running recovery);
4. compute the state digest and compare it with the reference's digest of
   the state before the action and after it.

A scenario passes only if the recovered state equals **exactly one of the
two**: never something in between. In addition every write point must be
reached by at least one scenario, so an engine cannot pass by never calling
its crash points. Double crashes (crash again during recovery) are added by
OG-532.

## 5. Concurrency

Sixteen scenarios (`concurrency_scenarios()` in `src/harness/suites.cpp`),
from 8 to 1,000 clients: lost updates, first-committer-wins, link races,
snapshot stability under 10,000 commits, atomic visibility of multi-object
actions, readers that never abort, phantoms, deletes during traversal,
unique keys, garbage collection safety, checkpoints and crashes under load,
guarded actions and compaction. Each scenario records a full history that
the snapshot isolation checker (OG-541) must accept, plus the scenario's own
invariant (for example: 64 clients × 1,000 increments ends at exactly
64,000).
