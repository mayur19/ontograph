# Reference fixtures

`graph.json` is a 19-object graph small enough to reason about on paper:
two regions, three customers, five orders, three employees in a chain, two
products and four order lines. `cases.json` holds queries against it with
results worked out by hand, one rule from docs/SPEC.md per case where
possible (NULL handling in filters and aggregates, empty groups, sort order
of NULLs, homomorphic matching, error codes).

The reference evaluator must pass every case (`ontograph fixtures`). If a
case and the evaluator disagree, check the case by hand first: the cases
are the ground truth for the evaluator, and the evaluator is the ground
truth for the engine.

`pending_cases.json` holds hand-worked cases for grammar that is not built
yet. Each names its task. When the task lands, the case moves into
`cases.json`.

Picture of the graph:

```
Region 1 (N, north) <-located_in- Customer 10 (retail, 500), Customer 11 (partner, null)
Region 2 (S, south) <-located_in- Customer 12 (retail, 1000)

Order 20 open      1000  p1  placed_by 10  handled_by 31   lines 50 (P40 x2), 51 (P41 x1)
Order 21 paid      2500  p2  placed_by 10  handled_by 31   line  52 (P40 x5)
Order 22 paid      null  p3  placed_by 11  handled_by 32
Order 23 cancelled  700  p1  placed_by 12  handled_by 32   line  53 (P41 x3)
Order 24 open       300  p2  placed_by 12  handled_by 30

Employee 32 (clerk, null) -reports_to-> 31 (clerk, 5000) -reports_to-> 30 (lead, 9000)
viewed: 10 -> 40, 10 -> 41, 11 -> 40, 12 -> 40
```
