# Ontograph specification

This document defines what Ontograph stores, the query language it answers,
and the write-back actions it runs. When the engine and this document
disagree, the engine is wrong. When this document is ambiguous, the
reference evaluator (`src/ref/evaluator.cpp`) decides, and the document
gets fixed.

## 1. Overview

Ontograph keeps business objects (customers, orders, products, shipments...)
and the typed links between them in a store on local disk. Users explore it
with OGQL, a pattern query language combining graph paths, filters and
aggregations, and change it through *actions*: named, parameterised
transactions declared next to the schema.

The design target is 100 million objects and 1 billion links on one machine
with 4 cores and 16 GB of RAM. The store is several times larger than
memory, so every query plan has to be good about I/O as well as CPU.

## 2. Data model

* An **object** has a 64-bit id (never 0), exactly one type, and a value
  for each property of its type. Any property value may be NULL.
* A **property** has a name and a kind: `bool`, `int` (64-bit signed),
  `double` (IEEE 754) or `string` (UTF-8). Monetary amounts are integer
  cents so that sums are exact.
* A **link** is a directed, typed connection `(src) -[:type]-> (dst)`. Links
  have no properties. Between two objects there is at most one link of a
  given type: links form a set, not a bag. A link type may connect several
  source types (`located_in` starts at Customer, Warehouse or Supplier).

The business ontology used by the generator and the tests:

| Type | Objects at scale 1 | Properties |
|---|---:|---|
| Region | 1,000 | code, name, utc_offset |
| Tag | 2,000 | label, kind |
| Warehouse | 10,000 | code, capacity (5% null), opened |
| Supplier | 50,000 | name, rating: double (10% null), country |
| Employee | 200,000 | name, title, salary (5% null), hired |
| Customer | 5,000,000 | name, segment, credit_limit (20% null), created |
| Product | 1,000,000 | sku, category, price_cents, discontinued: bool |
| Order | 20,000,000 | status, amount_cents (2% null), placed, priority |
| OrderLine | 60,000,000 | qty, unit_price_cents, discount_pct (60% null) |
| Shipment | 10,000,000 | carrier, weight_kg: double, delivered (30% null) |
| Invoice | 3,737,000 | number, total_cents, due, paid: bool |

Day numbers (`placed`, `created`, `due`...) are integers from 0 to about
3,650. Keys (`code`, `name` of Region/Supplier/Employee/Customer, `sku`,
`number`, `label`) are unique and look like `cust-00123456`.

| Link | From → To | Per source | Target choice | Links at scale 1 |
|---|---|---|---|---:|
| located_in | Customer, Warehouse, Supplier → Region | 1 | uniform | 5,060,000 |
| reports_to | Employee → Employee | 1 (20 roots) | an earlier employee | 199,980 |
| works_at | Employee → Warehouse | 1 | uniform | 200,000 |
| supplied_by | Product → Supplier | 1-3 | uniform | 2,000,000 |
| related_to | Product → Product | 0-60 | power-law | 30,000,000 |
| placed_by | Order → Customer | 1 | power-law | 20,000,000 |
| handled_by | Order → Employee | 1 | uniform | 20,000,000 |
| part_of | OrderLine → Order | 1 | proportional (about 3 lines per order) | 60,000,000 |
| of_product | OrderLine → Product | 1 | power-law | 60,000,000 |
| ships | Shipment → OrderLine | 1-11 | contiguous run | 60,000,000 |
| ships_from | Shipment → Warehouse | 1 | uniform | 10,000,000 |
| bills | Invoice → Order | 1-9 | uniform | 18,685,000 |
| viewed | Customer → Product | 0-172 | power-law | 430,000,000 |
| tagged | OrderLine, Order, Product → Tag | 0-8, 0-4, 1-5 | power-law / uniform | 283,000,000 |
| **total** | | | | **999,144,980** |

"Power-law" targets concentrate links on a few objects: the most popular
product receives about 240,000 `of_product` links and 1.7 million `viewed`
links, while the median product receives a few dozen. This skew is deliberate. Average fan-out
is useless for planning such data (§ OG-306).

## 3. Generator

`ontograph gen --scale S --seed N` produces the data set above multiplied by
`S` (minimum one object per type). Every object's properties and every
object's outgoing link list are pure functions of `(seed, type, index)`.
That gives three guarantees the tests rely on:

1. Two runs with the same seed and scale produce identical output.
2. Any slice can be produced without producing the rest (parallel load).
3. A checker can recompute any object or its outgoing links on demand.

`ontograph expect` prints the analytic object and link counts for a scale
without generating anything. At scale 1 the generator emits 100,000,000
objects and 999,144,980 ± 0.1% links.

## 4. OGQL grammar

Core grammar (implemented in the parser, the reference evaluator and the
query generator):

```
query      := MATCH pattern [WHERE expr]
              RETURN [DISTINCT] item ("," item)*
              [ORDER BY order ("," order)*] [LIMIT int]
pattern    := node (edge node)*
node       := "(" [var] [":" Type] ")"
edge       := "-[:" link [hops] "]->"  |  "<-[:" link [hops] "]-"
hops       := "*" int ".." int                     -- 0 <= min <= max <= 16
item       := expr [AS alias]
order      := (int | alias | expr) [ASC | DESC]
expr       := or
or         := and (OR and)*
and        := not (AND not)*
not        := NOT not | cmp
cmp        := primary [ ("=" | "<>" | "<" | "<=" | ">" | ">=") primary
                       | IS [NOT] NULL
                       | IN "[" [literal ("," literal)*] "]" ]
primary    := literal | var "." prop | id "(" var ")"
            | count "(" "*" ")" | agg "(" expr ")" | "(" expr ")"
agg        := count | sum | min | max | avg
literal    := int | float | 'string' | TRUE | FALSE | NULL | "-" number
```

Keywords are case-insensitive. Type, link and property names are
case-sensitive and may coincide with keywords (`(o:Order)`). Strings use
single quotes; a quote inside a string is doubled.

Extended grammar, recognised but answered with `NOT_IMPLEMENTED` until its
task lands: variable-length links in the reference (OG-221), cycles
(OG-230), several patterns (OG-231), `OPTIONAL MATCH` (OG-232), property
maps in nodes (OG-233), `HAVING` (OG-234), `SKIP` (OG-235), `WITH` (OG-236),
`UNION` (OG-237), link variables (OG-238), arithmetic (OG-239), `EXISTS`
(OG-240), returning whole objects (OG-241), path functions (OG-242),
`DISTINCT` inside aggregates (OG-243), aggregates inside expressions
(OG-244). Their meaning is pinned down by hand-worked cases in
`tests/reference/pending_cases.json`.

## 5. Static checks

Queries are checked before anything runs. Errors and their codes:

| Code | Raised when |
|---|---|
| `SYNTAX` | the text does not match the grammar; `LIMIT` without `ORDER BY`; an `ORDER BY` position out of range |
| `SCHEMA` | unknown type, link type, variable, property or function; `ORDER BY` names something that is not a returned column |
| `TYPE` | comparing incompatible kinds (int with string...); a non-boolean `WHERE`; aggregates in `WHERE`; nested aggregates; `sum`/`avg` over non-numbers |
| `OVERFLOW` | an integer literal or an integer `sum()` result outside 64 bits |
| `NOT_IMPLEMENTED` | an extended-grammar feature that has not landed |

A property on an untyped variable is valid when at least one type declares
it and every type that declares it gives it the same kind. On objects whose
type lacks it, it evaluates to NULL.

## 6. Values and comparison

* Comparisons use three-valued logic. Comparing with NULL, or comparing
  kinds that cannot be compared at run time, yields NULL (unknown).
* `int` and `double` compare numerically with each other.
* `AND`, `OR` and `NOT` follow SQL truth tables. `x IN [...]` is true if x
  equals an element, NULL if x is NULL or no element matched but the list
  contains NULL, otherwise false.
* `WHERE` keeps a binding only when the condition is true.
* For sorting, grouping and `DISTINCT` there is one total order:
  NULL < booleans (false < true) < numbers < strings (byte order).
  Two NULLs are equal for grouping and `DISTINCT`.

## 7. Pattern matching

A pattern is matched against the graph by **homomorphism**: every way of
assigning objects to the pattern's variables such that each node's type
label (if any) matches and each edge exists in the stated direction yields
one binding. Different variables may bind the same object. The result of
the `MATCH` is the bag of all bindings: the same assignment is never
produced twice, but two different assignments that happen to project to the
same values both count.

Variable-length edges `*min..max` match paths of `min` to `max` links of the
given type and direction. A path may not use the same link twice (trail
semantics). Each distinct path is one binding, so two paths between the
same endpoints count twice. `*0..k` includes the zero-length path, which
binds both ends to the same object.

## 8. Aggregation, DISTINCT, ORDER BY, LIMIT

* If any `RETURN` item is an aggregate, the non-aggregate items are the
  grouping key. Each group produces one row.
* With no grouping key and no bindings, an aggregate query returns exactly
  one row: `count` gives 0, the others NULL. With a grouping key and no
  bindings it returns no rows.
* `count(*)` counts bindings; `count(e)` counts bindings where e is not
  NULL. `sum`, `avg`, `min` and `max` ignore NULLs and return NULL for an
  all-NULL or empty group.
* `sum` over `int` is exact: it is computed with at least 128 bits and fails
  with `OVERFLOW` only if the final result does not fit in 64 bits. `sum`
  over `double` returns `double`. `avg` always returns `double`.
* `min`/`max` use the total order of §6.
* `DISTINCT` removes duplicate rows after aggregation.
* `ORDER BY` items must name returned columns, by position, alias or the
  same expression text. Ascending puts NULLs first; descending puts them
  last. `LIMIT` requires `ORDER BY`.

## 9. Results and the conformance rule

A result is a list of named columns and a list of rows. An engine answer
**matches** the reference when:

1. the number of columns and rows are equal;
2. the rows are equal as a bag (cells compare by kind and value; `int` 3 and
   `double` 3.0 are different; doubles are equal within a relative
   tolerance of 1e-9, the only allowance for summation order);
3. if the query has `ORDER BY`, then at every position the engine's row has
   the same values as the reference's row in every `ORDER BY` column. Rows
   that tie on all `ORDER BY` columns may appear in either order.

If the reference fails with an error, the engine must fail with the same
code. Messages may differ.

## 10. Actions and transactions

Changes happen only through actions declared with the schema:

```
ACTION reassign_order(order: Order, employee: Employee) {
  UNLINK (order)-[:handled_by]->(*);
  LINK   (order)-[:handled_by]->(employee);
  SET    order.status = 'open';
}

ACTION merge_customers(keep: Customer, drop: Customer) {
  FOR (o:Order)-[:placed_by]->(drop) {
    UNLINK (o)-[:placed_by]->(drop);
    LINK   (o)-[:placed_by]->(keep);
  }
  FOR (drop)-[:viewed]->(p:Product) {
    LINK (keep)-[:viewed]->(p);
  }
  DELETE drop;            -- removes drop and all its remaining links
}

ACTION create_order(customer: Customer, employee: Employee, amount_cents: int) {
  GUARD count((customer)<-[:placed_by]-(:Order {status: 'open'})) < 50;
  CREATE (o:Order {status: 'open', amount_cents: amount_cents, priority: 3});
  LINK (o)-[:placed_by]->(customer);
  LINK (o)-[:handled_by]->(employee);
}
```

The six standard actions used by the tests are listed in
`src/harness/suites.cpp` (`standard_actions`).

Transaction rules:

* **Snapshot isolation.** Every query and every action reads one consistent
  snapshot taken when it starts. It never sees a later commit, nor part of
  one.
* **Atomicity.** An action's effects become visible all at once, at its
  commit timestamp, or not at all. No crash, at any point, may leave part of
  an action applied.
* **First committer wins.** If two concurrent actions write the same object
  property, link or key, the second to commit fails with `CONFLICT` and has
  no effect.
* **Guards.** A `GUARD` is re-checked at commit time against the latest
  committed state. If it no longer holds, the action fails with `CONFLICT`.
  Guards are how a schema prevents write skew, which plain snapshot
  isolation allows.
* **Durability.** Once a commit is acknowledged it survives any crash.
* Read-only transactions never fail with `CONFLICT`.

## 11. HTTP API

`ontograph serve --dir <store> [--port 8650]` serves the console and:

| Method and path | Body | Answer |
|---|---|---|
| `GET /api/schema` | | types with live counts, properties, link specs |
| `POST /api/query` | `{"ogql": "...", "params": {}}` | `{"columns", "rows", "elapsedMs", "snapshot"}` |
| `POST /api/explain` | `{"ogql": "...", "analyze": false}` | `{"plan": "..."}` |
| `GET /api/objects/{id}` | | properties, degree per link type and direction, sample neighbours |
| `POST /api/actions/{name}` | `{"args": [...]}` | `{"commitTs"}` or an error |

Errors are `{"error": {"code": "...", "message": "..."}}` with the codes of
§5 plus `CONFLICT` and `UNAVAILABLE`.
