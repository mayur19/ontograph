# Tasks
Work still to do, grouped by milestone. Ids are referenced from the code: every stub returns `NOT_IMPLEMENTED` naming the task that will replace it.
Sizes are relative: S is a small, contained change; M touches a component; L is a component of its own; XL is a hard problem that will need several attempts.
**196 tasks** - S 13 · M 94 · L 79 · XL 10
A task is finished when its "done when" line is true and every bar that was passing still passes (`make bars`).

## M00 · Generator and tooling

The generator is done for development scales. These tasks make it usable at full scale and close the gaps the bars depend on.

### OG-001 · Partitioned generation (M)

Add `gen --part i/k` so four processes can generate disjoint slices. Object slices split each type by index range; link slices follow their source objects.

*Done when:* The concatenation of all parts equals the single-process stream byte for byte for k = 1..8, and 4 parts run at least 3.3x faster than 1.

### OG-002 · Binary bulk format (M)

Define a chunked binary format for generator output (objects and links in separate column chunks, each with a CRC32C) so the loader does not parse text.

*Done when:* Round-trip test: TSV -> binary -> TSV is identical at scale 0.001; corrupted chunks are reported with their offset.

### OG-003 · Full-scale generator throughput (L)

Profile and speed up object and link generation so the full 100M/1B data set can be produced in under 25 minutes on 4 cores without holding it in memory.

*Done when:* `ontograph gen --scale 1 --count-only` with 4 parts finishes in under 25 minutes and reports counts within 0.1% of `expect`.

### OG-004 · In-neighbour enumeration for invertible specs (M)

For link specs whose targets are computable (Proportional, Contiguous, Lower with known ranges), enumerate in-neighbours of an object without scanning sources.

*Done when:* Property test: for 10,000 random targets the enumerated in-neighbours equal a brute-force scan at scale 0.001.

### OG-005 · Generator statistics report (S)

Add `ontograph genstats` printing degree histograms, null rates and value cardinalities per spec, next to the analytic expectations.

*Done when:* Report exists; every null rate is within 0.5 percentage points of the schema at scale 0.01.

### OG-006 · Ontology from a schema file (L)

Move the business ontology out of compiled code into a JSON schema file (types, properties, kinds, null rates, value domains, link specs) loaded at start-up. Keep the compiled schema as the default file.

*Done when:* All suites pass with the schema loaded from `schema/business.json`; a second schema with different types generates and answers queries.

### OG-007 · Single bars report (S)

Add `make bars` that runs fixtures, conformance, crash, concurrency and bench and writes `results/bars.json` with pass/total per suite and the git revision.

*Done when:* `results/bars.json` is produced and its numbers match the individual commands.

### OG-008 · Deterministic run manifests (S)

Every suite writes a manifest (seed, scale, query seed, budgets file hash, binary build id) so a failing run can be replayed exactly.

*Done when:* Replaying a manifest reproduces the same failures.

## M01 · Storage

Pages, records, the buffer pool, indexes, adjacency lists and the log. The page file, slotted pages and the object record codec exist; nothing above them does.

### OG-101 · Buffer pool (L)

Fixed-size pool of page frames with pin counts, dirty flags and clock replacement. Pages are read through the pool only; the pool never evicts a pinned page and writes dirty pages back before reuse.

*Done when:* Unit tests for pin/unpin/evict; a stress test with 4 threads and a pool 1/50th of the data size completes without lost writes.

### OG-102 · Background writer (M)

A writer thread that flushes dirty pages ahead of eviction and throttles foreground writers when the dirty fraction exceeds a threshold.

*Done when:* Under the S03 workload foreground threads never wait on a synchronous write more than 1% of the time.

### OG-103 · Read-ahead for sequential scans (M)

Detect sequential access within an extent and issue read-ahead of 32-128 pages.

*Done when:* A full scan of Order at full scale runs within 1.5x of raw `dd` throughput of the store file.

### OG-104 · Memory accounting (M)

Track memory of the pool, plans, hash tables and sessions under one budget so the process stays under 12 GB RSS (budget S05).

*Done when:* A memory report is available over the API; the S05 run never exceeds 12 GB.

### OG-105 · Store verification tool (L)

`ontograph verify` walks the whole store: page checksums, record decoding, primary index vs heap, secondary indexes vs property values, adjacency symmetry (every out-link has its in-link).

*Done when:* Verify passes on a fresh full-scale store and reports each of 10 injected corruption types precisely.

### OG-106 · Free space map (M)

Track approximate free space per slotted page so inserts find a page in O(1) without scanning.

*Done when:* Insert throughput does not degrade by more than 10% as the heap reaches 90% fill.

### OG-107 · Overflow pages for large values (M)

Strings longer than 2 KB are stored in overflow page chains; records hold a pointer.

*Done when:* Round-trip tests with values up to 1 MB; verify follows overflow chains.

### OG-108 · Object heap (L)

Insert, update and delete object records in slotted pages, with forwarding stubs when a record grows beyond its page so object addresses stay stable.

*Done when:* Randomised test of 1M operations against an in-memory map at scale 0.001 matches exactly.

### OG-109 · Type-clustered extents (M)

Allocate heap pages in per-type extents so a scan of one type does not read pages of others.

*Done when:* Scanning Region at full scale reads fewer than 10 pages.

### OG-110 · Store directory, catalog and open (L)

Define the store directory (data files, log segments, catalog, lock file), create and open a store, refuse to open a store already opened by another process, and report format version mismatches.

*Done when:* `Engine::open` succeeds on a loaded store, fails cleanly on a missing or locked one, and the conformance runner gets past 'engine unavailable'.

### OG-111 · Catalog persistence (M)

Persist types, properties, link types, index definitions and statistics roots in catalog pages, updated through the log.

*Done when:* Catalog survives crash scenarios at every write point.

### OG-112 · Dictionary encoding (M)

Low-cardinality string properties (status, segment, category, carrier) are stored as dictionary codes with a per-property dictionary.

*Done when:* Store size at scale 0.01 drops by at least 15%; queries return identical strings.

### OG-113 · Extent allocation and preallocation (S)

Grow data files in extents and preallocate to avoid fragmentation.

*Done when:* Growing a store to 10 GB produces at most 200 file extensions.

### OG-114 · Multiple data files (M)

Split data across files of at most 64 GB with a file id in page addresses.

*Done when:* A full-scale store spans several files and passes verify.

### OG-120 · Bulk loader: objects (L)

Load objects from the generator (or binary bulk files) straight into heap pages, bypassing the log, writing the catalog and producing a fully consistent store at the end.

*Done when:* At scale 0.01 the loaded store answers 2,000 conformance queries for object-only patterns correctly.

### OG-121 · Bulk loader: adjacency via external sort (XL)

Build out- and in-adjacency lists for 1 billion links with 16 GB of RAM: emit (src, link, dst) and (dst, link, src) runs, external-sort them, and write compressed adjacency pages in one pass.

*Done when:* Full-scale adjacency build finishes within its share of S01 and verify confirms symmetry.

### OG-122 · Bulk loader: bottom-up B+tree build (L)

Build the primary index and catalog indexes bottom-up from sorted input at a chosen fill factor.

*Done when:* Index build at full scale is at least 5x faster than repeated inserts on a 10M sample; verify passes.

### OG-123 · Bulk loader: secondary indexes in parallel (L)

Build all secondary property indexes from a single heap scan using 4 threads and bounded memory.

*Done when:* All indexes defined in the schema exist after load and pass verify.

### OG-124 · Bulk loader: statistics (M)

Collect planner statistics (OG-310, OG-311) during the load so the store is ready to plan immediately.

*Done when:* Statistics after load equal those of a separate `analyze` run.

### OG-125 · Restartable load (L)

Checkpoint the loader between phases so a crash or kill resumes without starting over.

*Done when:* Killing the loader at 10 random points and restarting always produces a store identical to an uninterrupted load.

### OG-126 · Bulk load meets S01 (L)

Tune I/O sizes, sort run sizes and parallelism so the full data set loads in at most 120 minutes.

*Done when:* S01 measured and met on the target machine profile.

### OG-127 · External merge sort (L)

Bounded-memory k-way merge sort of fixed-size records with spill files, used by the loader and by ORDER BY.

*Done when:* Sorts 20 GB of 24-byte records with 2 GB of memory correctly; throughput reported.

### OG-128 · Load from TSV (M)

Accept the TSV output of `ontograph gen` as loader input as well as the in-process generator.

*Done when:* Loading from TSV and from the generator produce identical store digests.

### OG-129 · Post-load validation (M)

After loading, compare object and link counts per type and spec with the generator's own counts.

*Done when:* Load fails loudly if any count differs.

### OG-130 · B+tree lookup (L)

Pages with variable-length keys, prefix compression and binary search; root-to-leaf lookup.

*Done when:* Lookup tests over 10M keys; page fill and depth reported.

### OG-131 · B+tree insert and split (L)

Insert with leaf and inner splits, keeping sibling links. Every intermediate state of a split is covered by crash points WP15-WP17.

*Done when:* Randomised insert test against std::map; crash scenarios for splits pass once recovery exists.

### OG-132 · B+tree range scans (M)

Cursors that scan forwards and backwards over key ranges, resuming after page changes.

*Done when:* Range scans match std::map for 100,000 random ranges.

### OG-133 · B+tree delete and merge (L)

Delete with redistribution and merging of underfull nodes (WP18).

*Done when:* Randomised insert/delete test keeps the tree valid by OG-137 after every 1,000 operations.

### OG-134 · B+tree concurrency (XL)

Concurrent readers and writers using optimistic lock coupling with version counters, restarting on conflict.

*Done when:* 4-thread stress test of mixed operations runs for 10 minutes with the tree valid and no lost keys.

### OG-135 · Order-preserving key encoding (M)

Encode Values so that byte order equals total_order: nulls first, numbers across int and double, strings with escaping.

*Done when:* Property test: memcmp of encodings agrees with total_order for 1M random pairs.

### OG-136 · Composite index keys (M)

Secondary index keys (type, property value, object id) so equal values are ordered by id and duplicates are allowed.

*Done when:* Equality and range lookups on every indexed property return the same ids as a scan.

### OG-137 · B+tree checker (M)

Validate ordering, fill, depth and sibling consistency of any tree.

*Done when:* Used by all B+tree tests; finds each of 6 injected defects.

### OG-140 · Log record format and append (L)

Physiological log records with LSNs, per-record CRC, prev-LSN per transaction; append into an in-memory buffer and write to segment files. Crash points WP01-WP03.

*Done when:* Writing and reading back 10M records of random sizes is exact; a torn tail is detected and truncated.

### OG-141 · Group commit (L)

Batch commit flushes so many committers share one fsync, without delaying a lone committer by more than 1 ms.

*Done when:* S02 commit p95 within budget at 1 client; throughput scales to S03 with 64 clients.

### OG-142 · Log segments and rotation (M)

Fixed-size segments, rotation (WP06) and deletion after checkpoints (WP28).

*Done when:* Rotation under load loses no records across 1,000 rotations.

### OG-143 · Torn log detection (M)

Detect partially written records and segments by CRC and LSN chaining; recovery stops at the first bad record.

*Done when:* Fuzzed log tails never cause recovery to apply garbage.

### OG-144 · Full-page images (L)

Write a full image of a page to the log on its first change after a checkpoint so torn data pages (WP10) can be repaired.

*Done when:* Torn page scenarios pass for every page type.

### OG-145 · Recovery: analysis and redo (L)

Rebuild the dirty page and transaction tables from the last checkpoint, then redo from the oldest needed LSN.

*Done when:* After any crash scenario the store opens with every committed action applied.

### OG-146 · Recovery: undo (L)

Undo uncommitted work with compensation records so undo itself is restartable.

*Done when:* No crash scenario leaves part of an uncommitted action visible.

### OG-147 · Fuzzy checkpoints (M)

Checkpoints that do not stop writers (WP25-WP27).

*Done when:* Checkpoints under S03 load never block commits for more than 5 ms.

### OG-148 · Restartable recovery (M)

Crashing during redo (WP32) or undo (WP33) and recovering again gives the same result as one clean recovery.

*Done when:* All double-crash scenarios pass.

### OG-149 · Recovery time bound (L)

Bound redo work through checkpoint frequency and parallel redo so recovery with 2 GB of log takes at most 60 seconds (S04).

*Done when:* S04 measured and met.

### OG-150 · Adjacency lists (L)

Per object, link type and direction, a sorted list of neighbour ids stored delta-varint encoded in adjacency pages, located through the primary index.

*Done when:* Neighbours of every object at scale 0.01 equal the generator's lists in both directions.

### OG-151 · High-degree overflow chains (L)

Power-law targets collect hundreds of thousands of in-links. Store those lists in overflow chains with a skip index so partial scans and membership tests stay fast (WP20).

*Done when:* The most popular Product at full scale (about 1.7 million viewed in-links) can be scanned at disk speed and probed in under 100 microseconds.

### OG-152 · Atomic link updates (L)

Adding or removing a link updates the out-list and the in-list in one logged unit (WP19, WP21).

*Done when:* No crash scenario leaves an out-link without its in-link or the reverse.

### OG-153 · Adjacency compaction (M)

Merge small delta pages and reclaim deleted entries without blocking readers (C15).

*Done when:* After 10M random link updates adjacency space is within 20% of a fresh load.

### OG-154 · Degree lookup (S)

Store the degree with each list so count(*) over one hop needs no decoding.

*Done when:* Degree of any object is answered with one page read.

### OG-155 · Typed neighbour filtering (M)

Neighbour lists for links with several source types (located_in, tagged) can be filtered by type without fetching objects.

*Done when:* Q14 counts by type without touching the heap.

### OG-156 · Link membership test (M)

Check whether (src, link, dst) exists in O(log degree).

*Done when:* Membership tests on power-law heads take under 50 microseconds.

## M02 · Query language, reference evaluator and conformance

The core grammar parses, analyses and runs on the reference evaluator. These tasks grow the language on both sides and make the conformance bar sharper.

### OG-221 · Variable-length links in the reference (M)

Implement `*min..max` in the reference evaluator with trail semantics (a link is not used twice in one path), including zero-hop matches. Turn on the pending fixtures for OG-221.

*Done when:* `tests/reference/pending_cases.json` OG-221 cases pass and move into cases.json.

### OG-222 · Variable-length links in the query generator (M)

Generate variable-length hops on hierarchy and self-link specs (reports_to, related_to) with estimated fan-out.

*Done when:* At least 10% of generated queries use them and the reference answers all of them.

### OG-223 · Lazy reference graph for full-scale checks (XL)

A reference graph that materialises only the neighbourhood a query touches, using the generator's per-object functions and OG-004 for invertible inbound links, so engine answers at full scale can be checked for anchored queries.

*Done when:* 500 anchored queries at full scale run engine vs reference with the reference using under 2 GB of memory.

### OG-224 · Selectivity-aware query generation (M)

Use value distributions from the schema to aim generated filters at a spread of selectivities (1e-6 to 0.5), not just whatever a random literal gives.

*Done when:* Coverage report shows every selectivity decade represented.

### OG-225 · Conformance coverage report (M)

Report which grammar features, operators, link specs, directions and aggregate functions the generated queries exercised.

*Done when:* Report shows every link spec in both directions and every aggregate at least 20 times per 2,000 queries.

### OG-226 · Reference evaluator speed-up (M)

Precompile variable and property lookups so the reference stays fast enough for 20,000 queries at scale 0.001 within 30 minutes, without changing its structure.

*Done when:* Fixture suite unchanged; timing reported.

### OG-227 · Failing query shrinker (L)

When engine and reference disagree, shrink the query (drop hops, predicates, columns, literals) to a minimal one that still disagrees and print it.

*Done when:* Shrinker reduces seeded mismatches to at most 2 hops and 2 predicates in tests.

### OG-228 · Differential mode (M)

Run two engine builds against each other at full scale for queries the reference cannot answer.

*Done when:* Differential run of 1,000 queries completes and reports mismatches.

### OG-229 · Parallel conformance runner (M)

Run conformance in 4 processes, each on a slice of query indexes, and merge reports.

*Done when:* 20,000 queries at scale 0.001 finish in under 30 minutes.

### OG-230 · Cyclic patterns (M)

Allow a variable to appear twice in a pattern (triangles, back-links) in analyzer, reference and engine.

*Done when:* New fixtures with cycles pass; the generator emits cycles.

### OG-231 · Multiple patterns and joins (L)

Comma-separated patterns and repeated MATCH clauses sharing variables; Cartesian products when they share none.

*Done when:* Hand-worked fixtures and generated two-pattern queries pass.

### OG-232 · OPTIONAL MATCH (L)

Left-outer semantics with nulls for unmatched variables, including WHERE attached to the optional part.

*Done when:* Pending fixture for OG-232 passes; generator emits OPTIONAL MATCH.

### OG-233 · Inline property maps (S)

`(o:Order {status: 'paid'})` as sugar for equality predicates.

*Done when:* Parser round-trips; results equal the WHERE form.

### OG-234 · HAVING (M)

Filters on aggregated rows, referencing aliases or aggregate expressions.

*Done when:* Pending fixture passes; generator emits HAVING.

### OG-235 · SKIP (S)

Offset after ORDER BY.

*Done when:* Fixtures pass.

### OG-236 · WITH pipelines (L)

Multi-stage queries: aggregate, then match further from the grouped variables.

*Done when:* Hand-worked fixtures with two stages pass.

### OG-237 · UNION and UNION ALL (M)

Combine results of queries with matching columns.

*Done when:* Fixtures pass; column mismatch is a SCHEMA error.

### OG-238 · Link variables (M)

`-[l:placed_by]->` binds the link; `type(l)` and equality on links.

*Done when:* Fixtures pass.

### OG-239 · Arithmetic (M)

+, -, *, /, % on numbers with defined int/double promotion, overflow as OVERFLOW, division by zero as NULL. Same rules in reference and engine.

*Done when:* Pending fixture passes; generator emits arithmetic in RETURN and WHERE.

### OG-240 · EXISTS subpatterns (L)

Semi-join predicates with correlated variables.

*Done when:* Pending fixture passes; generator emits EXISTS.

### OG-241 · Returning whole objects (M)

`RETURN o` yields an object value rendered as JSON with id, type and properties.

*Done when:* Fixtures pass; the console renders them.

### OG-242 · Path functions (L)

`length(p)` for named paths and `shortest((a)-[:l*..k]->(b))` between two anchored objects.

*Done when:* Fixtures on the hand graph and the org hierarchy pass.

### OG-243 · DISTINCT inside aggregates (M)

count(DISTINCT x), sum(DISTINCT x).

*Done when:* Pending fixture passes.

### OG-244 · Aggregates inside expressions (M)

`sum(a) / count(*)`, `max(x) - min(x)` in RETURN.

*Done when:* Fixtures pass.

### OG-245 · String functions (M)

starts_with, ends_with, contains, lower, upper, length on strings.

*Done when:* Fixtures pass; index use for starts_with in the engine.

### OG-246 · Query parameters (M)

`$name` parameters bound at execution; plans cached across parameter values.

*Done when:* API accepts parameters; plan cache hit rate reported.

### OG-247 · Error contract (S)

Fix the set of error codes and include the byte offset for SYNTAX errors in every API response.

*Done when:* Spec table and tests match.

### OG-248 · Timeouts and cancellation (M)

Per-query deadline; cancellation from the API stops all worker threads within 50 ms.

*Done when:* Cancelling Q11 mid-flight frees its memory within 50 ms.

### OG-249 · Streaming results (M)

Results stream as they are produced when there is no ORDER BY, with a configurable row cap.

*Done when:* A 10M-row projection streams with flat memory use.

## M03 · Planner

Nothing of the planner exists. Every latency budget depends on it picking the right starting point and direction for each hop.

### OG-301 · Logical plan (L)

Plan nodes for type scans, index seeks, expansions (with direction and target type), filters, aggregates, distinct, sort, top-k and limit; a printer for tests.

*Done when:* Every core-grammar query from the generator translates into a logical plan.

### OG-302 · Physical operator interface (L)

Batch-at-a-time operators (1,024 bindings per batch) with columnar binding vectors.

*Done when:* A naive plan for every core query runs and matches the reference at scale 0.0001.

### OG-303 · Join order enumeration (XL)

Dynamic programming over the pattern chain choosing the anchor node, the direction of each hop and where to split into two sides that meet in the middle.

*Done when:* For Q01-Q14 the chosen plan's measured cost is within 2x of the best plan found by exhaustive search.

### OG-304 · Cost model (L)

Cost in page reads and per-binding CPU, calibrated by a micro-benchmark on the target machine.

*Done when:* Predicted vs measured time for 200 generated queries has rank correlation above 0.8.

### OG-305 · Filter selectivity (L)

Estimate selectivity from histograms, most-common values and null fractions, including IN lists and ranges.

*Done when:* Median q-error under 2 and 95th percentile under 10 on 2,000 generated single-type filters.

### OG-306 · Expansion cardinality under skew (XL)

Estimate fan-out per link spec and direction with heavy-hitter lists, so a hop into a power-law head (a popular product or customer) is not estimated at the average.

*Done when:* 95th percentile q-error under 10 for two-hop patterns anchored at both popular and unpopular objects.

### OG-307 · Meet-in-the-middle joins (L)

Expand from both ends and hash-join on the middle variable when that is cheaper than one long expansion.

*Done when:* Q03 and Q13 choose a two-sided plan when anchored at both ends and meet their budgets.

### OG-308 · Index selection (L)

Choose index seeks for equality, ranges and IN lists and intersect several indexes (Q09).

*Done when:* Q09 uses an intersection and meets its budget.

### OG-309 · Predicate pushdown (M)

Evaluate filters as early as possible, including during expansion using properties of the target.

*Done when:* Plan tests show filters at the lowest possible operator.

### OG-310 · Statistics collection (L)

Row counts, distinct counts, histograms and null fractions per type and property.

*Done when:* `ontograph analyze` writes statistics; estimates use them.

### OG-311 · Degree statistics (L)

Degree distributions per link spec and direction with exact counts for the top 1,000 objects.

*Done when:* Degree of any heavy hitter is known exactly to the planner.

### OG-312 · Incremental statistics (M)

Keep counts and heavy-hitter lists approximately current as actions commit.

*Done when:* After 1M actions estimates stay within 10% of a fresh analyze.

### OG-313 · Statistics persistence (M)

Persist statistics through the log (WP29).

*Done when:* Statistics survive crashes.

### OG-314 · Correlated predicates (L)

Detect and model correlated properties within a type instead of assuming independence.

*Done when:* q-error improves on a correlated benchmark set.

### OG-315 · Early aggregation (XL)

Push count and sum below expansions so counting paths does not enumerate them (count per middle node times degree).

*Done when:* Q05, Q11 and Q12 plans aggregate before the last expansion and meet budgets.

### OG-316 · Factorised counting (L)

count(*) over chains computed from degree sums without materialising bindings.

*Done when:* `MATCH (c:Customer)-[:viewed]->(p)<-[:viewed]-(d) RETURN count(*)` at full scale in under 2 s.

### OG-317 · Top-k operator (M)

Heap-based ORDER BY ... LIMIT.

*Done when:* Q06 and Q12 use top-k.

### OG-318 · Plan cache (M)

Cache plans by canonical text and parameter types, invalidated by statistics changes.

*Done when:* Repeated Q01 skips planning.

### OG-319 · Adaptive re-planning (L)

Detect estimates off by 100x at run time and re-plan the remainder.

*Done when:* Seeded misestimates recover within 3x of the good plan's time.

### OG-320 · EXPLAIN and EXPLAIN ANALYZE (M)

Plan text with estimates, and actual rows and time per operator.

*Done when:* API and console show both.

### OG-321 · Plan regression suite (M)

Snapshot plans for Q01-Q14 and 200 generated queries; flag cost regressions above 2x.

*Done when:* Suite runs in the bars report.

### OG-322 · Variable-length expansion (L)

Expansion operator for `*min..max` with trail tracking and bidirectional search when both ends are anchored.

*Done when:* Q04 and Q05 meet budgets; results match the reference.

### OG-323 · Untyped nodes in estimates (M)

Estimate untyped endpoints as a union over the types a link spec can reach.

*Done when:* Q14 estimate within 2x.

## M04 · Execution

Parallel operators and exact aggregation, matching the reference to the last digit.

### OG-401 · Pipeline driver (L)

Push-based pipelines executed by 4 worker threads with backpressure.

*Done when:* All generated queries run under the driver.

### OG-402 · Morsel-driven scans (L)

Split scans and index ranges into morsels distributed to workers.

*Done when:* Full scan of Order scales at least 3.2x from 1 to 4 threads.

### OG-403 · Skew-aware parallel expansion (XL)

Split expansions from heavy-hitter objects across workers instead of giving one worker a 100,000-entry list.

*Done when:* Q06 scales at least 3x from 1 to 4 threads.

### OG-404 · Hash aggregation with spill (L)

Partitioned hash aggregation that spills to disk under memory pressure.

*Done when:* Grouping 60M OrderLines by Product stays under the memory budget and matches the reference on samples.

### OG-405 · Exact integer sums (S)

128-bit accumulation with OVERFLOW only when the final value does not fit, exactly as the reference.

*Done when:* Fixtures with near-overflow sums pass.

### OG-406 · Stable double aggregation (M)

Pairwise or compensated summation so parallel sums stay within the 1e-9 relative tolerance of the reference regardless of thread count.

*Done when:* 10,000 avg/sum queries over doubles match at 1, 2 and 4 threads.

### OG-407 · External sort for ORDER BY (L)

Sort results larger than memory using OG-127.

*Done when:* Ordering 60M rows works within the memory budget.

### OG-408 · DISTINCT with spill (M)

Hash-based DISTINCT that spills.

*Done when:* DISTINCT over 20M rows matches the reference on samples.

### OG-409 · Compiled predicates (L)

Compile WHERE into a tight evaluator over binding vectors with three-valued logic.

*Done when:* Filter throughput above 50M rows/s per core on simple predicates; all null-semantics fixtures pass.

### OG-410 · Late materialisation (M)

Fetch only the properties a query uses, as late as possible.

*Done when:* Q12 reads Product records only for the final top-k.

### OG-411 · Query memory governor (L)

Per-query memory limits that fail with a clear error before the process approaches its limit.

*Done when:* A runaway query fails cleanly while others continue.

### OG-412 · Result encoding (M)

Fast JSON encoding of results identical to the reference's to_json for every value kind.

*Done when:* Byte-identical output on 2,000 generated queries.

### OG-413 · Page-ordered property fetch (M)

Sort object addresses before fetching properties in bulk.

*Done when:* Random fetch of 1M objects reads at most 1.2x the minimum pages.

### OG-414 · Snapshot-aware operators (L)

Every scan, seek and expansion honours the query's snapshot (with OG-504).

*Done when:* C04 and C07 pass.

### OG-415 · Bloom-filtered semi-joins (M)

Bloom filters on build sides of meet-in-the-middle joins and EXISTS.

*Done when:* Q13 probe side shrinks by at least 10x.

## M05 · Transactions, actions, crash and concurrency

Write-back actions under snapshot isolation, and the two suites that prove an action is never partly applied.

### OG-501 · Timestamp oracle (M)

Monotonic commit timestamps and snapshot acquisition.

*Done when:* Snapshots are consistent under 64 concurrent committers.

### OG-502 · Object version chains (L)

New object versions link to older ones with begin and end timestamps (WP22).

*Done when:* Readers at old snapshots see old values in randomised tests.

### OG-503 · Versioned adjacency (XL)

Link inserts and deletes as versioned deltas over the adjacency lists so old snapshots see old neighbour lists without copying lists.

*Done when:* Traversals at 10 different snapshots during 100,000 link updates match the reference at each snapshot.

### OG-504 · Visibility across structures (L)

One visibility rule applied consistently in heap, indexes and adjacency.

*Done when:* No query ever sees an index entry whose object version is invisible.

### OG-505 · First-committer-wins (L)

Detect write-write conflicts on objects and links; later committers get CONFLICT.

*Done when:* C02 passes.

### OG-506 · Versioned index entries (L)

Secondary index maintenance under MVCC (WP30, WP31).

*Done when:* Index scans at old snapshots return old values.

### OG-507 · Version garbage collection (L)

Prune versions older than the oldest live snapshot (WP24).

*Done when:* C10 passes; space stays bounded under S03.

### OG-508 · Long snapshots (M)

Bound the cost of very old snapshots (spill old versions, or cap snapshot age with a clear error).

*Done when:* A 10-minute snapshot under load does not grow the store by more than 20%.

### OG-509 · Read-only fast path (M)

Read-only transactions need no commit work and never abort.

*Done when:* C06 passes.

### OG-510 · Commit protocol (L)

Log commit record, wait for durability (WP07, WP08), publish the commit timestamp (WP23).

*Done when:* No reader sees a commit before it is durable.

### OG-511 · Atomic visibility (L)

All effects of an action become visible at one timestamp.

*Done when:* C05 passes.

### OG-512 · Latch ordering (M)

Document and enforce a global latch order; debug builds detect violations.

*Done when:* Lock-order checker runs in all concurrency tests.

### OG-513 · Large actions (L)

Actions touching hundreds of thousands of objects (bulk_reprice) without exhausting memory or blocking readers.

*Done when:* bulk_reprice over a 25,000-product category commits within 30 s.

### OG-520 · Action language (L)

Parse ACTION definitions (parameters, LINK, UNLINK, SET, CREATE, DELETE, FOR over a pattern, GUARD).

*Done when:* All six standard actions parse from `schema/actions.ogql`.

### OG-521 · Action executor (L)

Run actions as transactions on the engine.

*Done when:* Standard actions run and their effects are visible to queries.

### OG-522 · Reference action semantics (M)

Apply actions to ref::Graph so tests know the exact expected state after each action.

*Done when:* Reference and engine states agree after 10,000 random actions at scale 0.0001.

### OG-523 · GUARD predicates (L)

Guards are re-validated at commit and abort the action if a concurrent commit made them false, preventing write skew on declared rules.

*Done when:* C14 passes.

### OG-524 · State digest (M)

Order-independent digest of all visible objects and links, computed by the engine and by the reference.

*Done when:* Digests agree after loading and after random actions.

### OG-525 · Standard actions, part 1 (M)

create_order, reassign_order, cancel_order.

*Done when:* Each passes reference comparison and its crash scenarios.

### OG-526 · Standard actions, part 2 (M)

merge_customers, bulk_reprice, restructure_team.

*Done when:* Each passes reference comparison and its crash scenarios.

### OG-527 · Unique keys (L)

Unique constraints on key properties (Customer.name, Product.sku, Invoice.number) enforced under concurrency.

*Done when:* C09 passes.

### OG-528 · Deleting objects (L)

DELETE removes the object and all its links in both directions in one action.

*Done when:* No dangling links after 100,000 random deletes; verify passes.

### OG-529 · Action audit trail (M)

Every committed action is recorded and queryable.

*Done when:* Audit entries exist for every action in the S03 run.

### OG-530 · Crash driver (L)

Make the 198 crash scenarios real: fork, arm the point, run the action, reopen, compare the digest with the before and after states.

*Done when:* Crash suite reports real verdicts for all scenarios.

### OG-531 · Write point coverage (M)

Every one of the 33 write points is reached by at least one scenario; the suite fails if any is not.

*Done when:* Coverage 33/33.

### OG-532 · Double crashes (M)

Crash again during recovery at WP32 and WP33 for every first crash point.

*Done when:* All double-crash scenarios pass.

### OG-533 · Torn writes (M)

Torn variants actually write half a buffer before dying.

*Done when:* Torn scenarios exercise repair paths.

### OG-534 · Crash under load (L)

Crash during 32 concurrent committers; the recovered state equals a prefix of the commit order.

*Done when:* C12 passes.

### OG-540 · Concurrency driver (L)

Threads acting as clients, scripted per scenario, recording every operation with invocation and response times.

*Done when:* All 16 scenarios run and produce histories.

### OG-541 · Snapshot isolation checker (XL)

Check recorded histories for snapshot isolation anomalies (lost updates, dirty and fractured reads, non-monotonic snapshots) by building the dependency graph.

*Done when:* Checker finds every anomaly in 20 seeded faulty histories and none in correct ones.

### OG-542 · Scenarios C01-C03 (M)

Lost update, first-committer-wins, link race.

*Done when:* Pass.

### OG-543 · Scenarios C04-C08 (L)

Snapshot stability, atomic visibility, readers never abort, no phantoms, delete under traversal.

*Done when:* Pass.

### OG-544 · Scenarios C09-C12 (L)

Unique keys, GC safety, checkpoint under load, crash under load.

*Done when:* Pass.

### OG-545 · Scenarios C13-C15 (L)

Bulk vs point updates, guarded actions, scans during compaction.

*Done when:* Pass.

### OG-546 · Scenario C16 (L)

1,000 client sessions mixing actions and queries for 10 minutes, checked by OG-541.

*Done when:* Pass.

### OG-547 · Session layer for 1,000 clients (L)

Serve 1,000 sessions on 4 cores without a thread per client.

*Done when:* C16 and S07 run without exhausting threads or memory.

### OG-548 · I/O fault injection (M)

Simulate fsync failures and ENOSPC; the engine stops accepting writes rather than corrupting state.

*Done when:* Fault scenarios never lose committed data.

### OG-549 · Checkpoints under concurrency (M)

Checkpoints run alongside writers safely.

*Done when:* C11 passes.

## M06 · Benchmarks

Measure every budget in bench/budgets.json on the target profile and meet it.

### OG-601 · Bench harness (M)

Warm and cold modes, per-query worst-of-5, JSON output with plan and page-read counts.

*Done when:* `ontograph bench` writes results/bench.json.

### OG-602 · Budget history (S)

Keep bench results per revision and show trends.

*Done when:* History file updated by `make bars`.

### OG-603 · Q01 and Q02 (M)

Point lookup and one hop from a popular customer within budget.

*Done when:* Both met.

### OG-604 · Q03, Q07, Q10, Q13 (L)

Selective multi-hop queries within budget.

*Done when:* All four met.

### OG-605 · Q04 and Q05 (L)

Variable-length hierarchy queries within budget.

*Done when:* Both met.

### OG-606 · Q06, Q11, Q12 (XL)

Heavy aggregations over millions of bindings within budget on 4 cores.

*Done when:* All three met.

### OG-607 · Q08 (M)

Two hops through power-law related_to within budget.

*Done when:* Met.

### OG-608 · Q09 (M)

Selective conjunction via index intersection within budget.

*Done when:* Met.

### OG-609 · Q14 (S)

Untyped inbound count within budget.

*Done when:* Met.

### OG-610 · System benchmark driver (L)

Drive S01-S07: load time, commit latency, throughput, recovery time, memory, store size and the mixed workload.

*Done when:* All seven are measured and reported.

### OG-611 · Commit latency and throughput (L)

Meet S02 and S03.

*Done when:* Both met.

### OG-612 · Memory ceiling (M)

Meet S05 under the mixed workload.

*Done when:* Met.

### OG-613 · Store size (L)

Compress records and adjacency lists so the full store fits in 160 GB (S06).

*Done when:* Met.

### OG-614 · Mixed workload (M)

1,000 clients, 90% queries and 10% actions, with Q01 and Q02 within twice their budget (S07).

*Done when:* Met.

### OG-615 · Profiling counters (M)

Per-operator time, rows, page reads and cache hits, exposed in EXPLAIN ANALYZE and bench output.

*Done when:* Counters present for every operator.

### OG-616 · Cold-cache mode (M)

Evict the store from the page cache between runs (O_DIRECT reads or posix_fadvise) to measure cold latency.

*Done when:* Cold numbers reported next to warm ones.

## M07 · Server and console

The console UI exists as a static shell; the server does not.

### OG-701 · HTTP server (L)

HTTP/1.1 with keep-alive and JSON bodies using only the standard library and POSIX sockets, bound to localhost by default.

*Done when:* Console connects; 1,000 concurrent keep-alive connections handled.

### OG-702 · Query and explain endpoints (M)

/api/query and /api/explain with snapshot ids, timing and streaming.

*Done when:* Console runs queries and shows plans.

### OG-703 · Schema and object endpoints (M)

/api/schema with live counts; /api/objects/:id with properties, degrees and sample neighbours per link type.

*Done when:* Inspector panel works for any object.

### OG-704 · Action endpoint (M)

/api/actions runs a named action with arguments and returns the commit timestamp or CONFLICT.

*Done when:* Console action forms commit actions.

### OG-705 · Limits and cancellation (M)

Body size limits, query deadlines, cancellation when the client disconnects.

*Done when:* Disconnecting during Q11 cancels it.

### OG-706 · Large result tables (M)

Virtualised table rendering for 100,000 rows with paging.

*Done when:* Scrolling 100,000 rows stays smooth.

### OG-707 · Neighbourhood view (L)

Explore an object's neighbourhood as a small graph with degree badges, expanding on click and sampling heavy hitters.

*Done when:* Exploring a power-law head stays responsive.

### OG-708 · History and saved queries (M)

Query history and named saved queries kept on the server.

*Done when:* Saved queries survive restarts.

### OG-709 · Action forms (M)

Forms generated from action signatures with object pickers.

*Done when:* All six standard actions can be run from the console.

### OG-710 · Plan view (M)

Visual EXPLAIN ANALYZE tree with estimated vs actual rows.

*Done when:* Misestimates are highlighted.

### OG-711 · Browser tests (M)

Playwright tests for running queries, opening objects, running actions and error states.

*Done when:* Tests pass headless against a scale 0.001 store.

### OG-712 · Serve the console (S)

`ontograph serve` serves web/ and the compiled scripts.

*Done when:* Opening http://localhost:8650 shows the console.

## M08 · Operations

Tools an operator needs once the engine exists.

### OG-801 · Operator guide (S)

Sizing, disk layout, buffer pool tuning and recovery procedures.

*Done when:* docs/OPERATIONS.md exists and matches the flags.

### OG-802 · Online backup (L)

Consistent copy of a live store using a snapshot and the log.

*Done when:* Restored backups pass verify and match the digest at the backup timestamp.

### OG-803 · Metrics endpoint (M)

Counters for commits, aborts, cache hits, log bytes and query latency histograms.

*Done when:* Metrics visible over HTTP.

### OG-804 · Fuzzing (M)

Fuzz the parser, the record decoder, page reads and log replay with generated inputs.

*Done when:* 1 hour of fuzzing per target with no crashes.

### OG-805 · Format versioning (M)

Version every on-disk structure and test opening stores from previous format versions.

*Done when:* Upgrade tests pass.

### OG-806 · Schema changes on a live store (L)

Add properties, link types and indexes to an existing store under load.

*Done when:* Adding an index on a 20M-object type completes online and passes verify.
