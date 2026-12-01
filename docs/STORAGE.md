# Storage design

How a store is laid out on disk. Sections marked *built* exist in
`src/storage/`; the rest is the design the tasks in TASKS.md implement. The
design can change, but changes should be written here first.

## 1. Store directory

```
store/
  LOCK            held while a process has the store open
  catalog         catalog pages (types, properties, indexes, statistics roots)
  data.000        page file(s), at most 64 GB each (OG-114)
  wal/000001.log  write-ahead log segments, 256 MB each
```

## 2. Pages (built)

Every file is a sequence of 8 KiB pages. Each page starts with a 32-byte
header:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | magic `OGPG` |
| 4 | 4 | CRC32C of the whole page, computed with this field set to zero |
| 8 | 8 | page id (also its position in the file) |
| 16 | 8 | LSN of the last log record applied to the page |
| 24 | 2 | page type |
| 26 | 6 | reserved |

Page 0 is the meta page: format version, page count and the head of the
free list. Freed pages form a singly linked list through their payload. A
read verifies the magic, the checksum and the page id, and reports
`CORRUPTION` on any mismatch.

`PageFile` on its own is not crash safe: the meta page and the free list
are rewritten in place. Safety comes from the log (OG-140 onwards).

## 3. Records (built)

Objects live in slotted pages: a slot directory grows from the front of the
payload, record bytes grow from the back. Deleting a record leaves a hole
in its slot, which the next insert reuses; `compact()` defragments without
changing slot numbers, so `(page, slot)` addresses stay valid.

An object record:

```
u8 version = 1
varint id
varint type
varint count                 number of non-NULL properties
repeat count times:
  varint property index      strictly increasing
  u8 tag                     1 false, 2 true, 3 int, 4 double, 5 string
  payload                    int: zigzag varint, double: 8 bytes LE,
                             string: varint length + bytes
```

NULL properties are omitted. Decoding rejects unknown versions and tags,
out-of-order properties, truncation and trailing bytes.

## 4. Primary index

A B+tree from object id to `(page, slot)` of the newest version (OG-130..137).
Keys are 8-byte big-endian ids, so leaves compress well with prefix
truncation. Built bottom-up by the loader (OG-122).

## 5. Secondary indexes

One B+tree per indexed `(type, property)`, keyed by the order-preserving
encoding of the value (OG-135) followed by the object id (OG-136). All key
properties and the properties used by the budget queries are indexed:
Customer.name/segment/created, Product.sku/category, Order.status/placed/
priority, Region.code, Supplier.name, Employee.name/title, Tag.label,
Shipment.delivered, Invoice.paid.

## 6. Adjacency lists

For every object, link type and direction there is a sorted list of
neighbour ids, stored as a count followed by delta-encoded varints
(OG-150). Lists for one object are packed together in adjacency pages, and
the primary index entry points to them. Lists longer than one page move to
an overflow chain with a skip index of the first id per page (OG-151), so
that membership tests on a 1.7-million-entry list take a few page reads.

Every link is stored twice, once in each direction, and the two copies are
updated in one logged unit (OG-152). `ontograph verify` checks the symmetry.

Rough size at full scale: 2 billion list entries at about 3 bytes each after
delta encoding is 6 GB, plus page overhead.

## 7. Versions

Snapshot isolation needs old versions:

* **Objects**: an update writes a new record and links it to the previous
  version; each version carries `begin_ts` and `end_ts` (OG-502).
* **Links**: adjacency lists hold the state as of the last merge; newer
  inserts and deletes live in per-list delta entries tagged with their
  timestamps until a background merge folds them in (OG-503, OG-153).
* **Indexes**: entries carry the version's `begin_ts`/`end_ts` (OG-506).

Garbage collection drops versions older than the oldest live snapshot
(OG-507).

## 8. Write-ahead log

ARIES-style physiological logging (OG-140..149):

* Records: `lsn, prev_lsn (same transaction), txn id, type, page id, length,
  payload, crc32c`.
* Redo records describe a change to one page; undo is logical (inverse
  operation) and writes compensation records, so undo can be interrupted
  and resumed.
* The first change to a page after a checkpoint logs a full page image, so
  a torn data page can be rebuilt.
* Commit: append the commit record, group-flush, then publish the commit
  timestamp. A commit is visible only after it is durable.
* Fuzzy checkpoints record the dirty page table and active transactions.
* Recovery: analysis from the last checkpoint, redo, undo of losers.
  Recovery must itself survive crashes (WP32, WP33).

## 9. Size budget

| Part | Estimate |
|---|---:|
| Object records (100M, ~60 bytes) | 6 GB |
| Primary index | 2 GB |
| Secondary indexes | 8 GB |
| Adjacency (both directions) | 8 GB |
| Statistics, catalog, slack | 2 GB |
| **Total** | **about 26 GB** |

The S06 budget (160 GB) leaves room for versions, log and fragmentation; a
store far above the estimate means something is wrong.
