# JSON.parse Key Prediction — Design

Roadmap: doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, Task 14.
Issue: dz 01a26bb9-4935 (j3-json-1m: key handling is about 33% of parse
samples, about 67 cycles per key). Follow-up (not in this work): dz
01a286bf-a352, prediction across `JSON.parse` calls.

## Intent

`JSON.parse` of an array of records sees the same keys, in the same
order, at the same nesting depth, record after record. Today every key
is scanned, hashed character by character and interned again. Predict
each key from the previous key seen at the same depth and position in
the same parse, and confirm the prediction with a compare of the raw
code units, so a repeated key costs a compare instead of a scan, a hash
and a symbol table lookup.

Goals: fewer instructions per key on record-shaped input; identical
results on every input. Non-goals: prediction across parses (dz
01a286bf-a352); the hidden-class side (the parser's per-depth class
cache already exists); the UTF-8 stream entry point
(`runtimeJSONParseRef`, RuntimeJSONParse.cpp:723, used by JSI,
API/hermes/hermes.cpp:2693), whose lexer reads through an iterator, not
a pointer (JSONLexer.h:147-151). Anti-goals: any input on which the
result differs from today's; a parse of a single object paying for a
table it cannot use; a slowdown beyond the budget under Measurement on
input whose keys never repeat.

## How it works today

(Line numbers cited from existing code in this spec refer to the code
before this work, at 6cc8b3bc1.)

- The parser asks for a key with `advanceStrAsSymbol()` after `{`
  (RuntimeJSONParse.cpp:293-294) and after `,` in an object (:378-379).
  `scanString<StrAsSymbol>` (JSONLexer.cpp:262-367) runs the SIMD escape
  scan, updates a Jenkins hash per character (:292-295 for SIMD runs,
  :330-332 for single characters), and at the closing quote interns the
  key with `IdentifierTable::getSymbolID(runtime, strRef, hash)` (:314).
  Keys with escapes continue in the slow part of `scanString` (:339 on).
- The profile in dz 01a26bb9-4935 splits the key cost into
  `IdentifierHashTable::lookupString` 14.0%, `scanString<ForKey=true>`
  10.4% and `getOrCreateIdentifier` 6.5% of parse samples.
- The input does not move during a parse. `runtimeJSONParse`
  (RuntimeJSONParse.cpp:690-721) copies a non-external string into C++
  storage that lives for the call, or uses an external string's
  character buffer, which is outside the JS heap
  (StringPrimitive.h:658-661): the GC may move the external string's
  cell, but not its buffer (CopyableBasicString.h:35-59), and the
  caller roots the string for the whole call (JSON.cpp:70-79). The
  reviver runs only after the whole parse (`parse()`, :124-127), so no
  JS runs while the lexer holds pointers into the input.
- The parser's nesting depth: `contexts` holds the enclosing objects and
  arrays and the root; the current element is `curContext`
  (RuntimeJSONParse.cpp:211-244). When an object closes, its depth is
  `contexts.size()` (:416), so a top-level object has depth 1. At the
  first key the object's context is not yet pushed (:293-309); at later
  keys it is current, and the previous value has already been appended
  to `lv.values` (:368-379).

## Approaches

1. **Per-parse prediction (chosen by the user).** A table, local to one
   parse, of the previous key seen at each (depth, position). Covers
   arrays of records. Nothing outlives the call.
2. **Per-parse plus cross-call prediction (Ibex).** Also helps many small
   parses of one shape, but needs a runtime-owned table, bounds,
   liveness of its symbols across calls, and a way to find the entry at
   the start of a parse. Deferred to dz 01a286bf-a352 until a workload
   shows the need.
3. **A key cache from raw bytes or hash to symbol.** Rejected: it keeps
   the scan and the hash for every key and saves at most the table
   lookup, a part of the profile's 31%; prediction skips all three on a
   hit.

## Design

**The predictor.** A class `JSONKeyPredictor<CharT>` in
include/hermes/VM/JSLib/JSONKeyPredictor.h (a public header, so unit
tests can reach it), owned by the lexer for one parse, with:
- `lookup(depth, pos, cur, end)`: if the slot holds a key of length n,
  `end - cur >= n + 2`, `cur[0]` is `"`, `cur[1..n]` equal the recorded
  code units and `cur[n + 1]` is `"`, return the slot's SymbolID and
  n + 2 (code units consumed); otherwise report a miss. It reads nothing
  at or past `end`.
- `ensureRow(runtime, depth)`: create the depth's row if absent;
  returns an `ExecutionStatus` the lexer propagates; the row is
  published (row map, row count) only after the storage grew. Can
  allocate.
- `record(depth, pos, start, n, SymbolID)`: store the key in the slot
  of an existing row, replacing what was there. Allocates nothing.
- hit and miss counters for the parse and the number of rows created,
  readable by a unit test (below).

**Slots.** A slot is (depth, position). Depth is the object's depth as
the hidden-class cache defines it: at the first key,
`contexts.size() + 1`; at a later key, `contexts.size()`. Position is 0
at the first key, and `lv.values->size() - objCtx->valuesIdx` at a later
key (the number of the object's values already parsed). Slots exist for
depth 1 to 16 and position 0 to 31; a key outside them takes today's
path, records nothing and counts as neither hit nor miss.

**When prediction runs.** Prediction runs only when the whole input is
at least `kMinInputLength` = 256 code units: a smaller input holds too
few repeated keys to pay for any slot storage, and small messages are
the common shape of short parses. On a long enough input, prediction
becomes eligible only once the parse has shown a repeated shape: when
an object closes through the hidden-class cache's fast path
(`matchesHiddenClass` true, RuntimeJSONParse.cpp:413-440 at 6cc8b3bc1).
That predicate: the object's raw key list equals, in order and count,
the property list of the class cached at its depth, which is the class
of the last object completed at that depth through the slow path that
was neither empty nor in dictionary mode (empty and dictionary-mode
objects do not replace the cached class, :297-303, :457-474); an object
with a duplicate key never matches (its raw key count exceeds its
property count, :154-165). So `[{"a":1},{},{"a":2}]` becomes eligible at
the third object, and records that are dictionary-mode or contain
duplicate keys never make prediction eligible. Only keys after that use
prediction. In an
array of flat records, records 1 and 2 run as today (record 2's close
is the first cache hit), record 3 records its keys, and the records
after it hit. Nested records that repeat inside the first records make
prediction eligible earlier. Input whose objects never repeat a shape
(unique keys, a single nested message) never becomes eligible,
allocates nothing and costs one test per key. (The second version
became eligible at the first object close of any kind; inputs without
repeated keys then paid for rows and records they could not use: +10%
to +19% on the no-hit micros.)

**Slot storage, created on demand.** Slots are allocated by depth row:
the first eligible, in-bounds key at a depth that starts with `"`
creates that depth's row of 32 slots, before the key is looked up or
scanned (`ensureRow(depth)`; the lookup then misses). The rooted
symbol storage grows by one row (32 entries) and the C++ side grows
with it; a small per-depth map (16 entries) gives each depth its row. A
parse whose eligible, in-bounds keys are all at one depth, as in an
array of flat records, allocates one row. An empty slot is an empty
value in the rooted storage. (The first version allocated all 512 slots at the
first eligible key: about 4 KB on the GC heap and 8 KB on the C++ heap
per parse, which made small parses up to 2x slower.)

**Contents.** Each slot holds a pointer into the input to the key's
first code unit, its length, and its SymbolID. SymbolIDs are collected
(a full collection frees symbols nothing marks and reuses their IDs,
IdentifierTable.cpp:515 on; Hades does it when old-generation marking
completes, HadesGC.cpp:2118-2140), so they are kept in GC-rooted
storage: an `ArrayStorage` in a `PinnedValue` of `parseValue`'s
`Locals`, next to the hidden-class cache (RuntimeJSONParse.cpp:186 at
6cc8b3bc1). The parser hands the lexer a handle to it when prediction
becomes eligible; the predictor itself owns no `Locals`, so setting it
up needs no separate `Locals` registration (its remaining cost, a few
plain fields per parse, is left to measurement). Pointers and lengths
live in a C++ array grown with the rows (value-initialized): they
point into storage that does not move.

**Lexer.** A new lexer entry, `advanceKey(depth, pos)`, used at the two
key sites instead of `advanceStrAsSymbol()`. It skips whitespace as
today; when prediction is eligible, the slot is in range and the next
code unit is `"`, it calls `lookup` (a slot in a row not yet created is
a miss). The check for "not eligible" is inline, so keys of a parse
that never predicts pay one test. On a hit the token is a String with the
slot's SymbolID and the lexer moves past the closing quote. On a miss
it runs today's scan; if the key had no escape, it calls `record` with
the key's pointer, length and the SymbolID `getSymbolID` returned. A key
with an escape is not recorded, and the slot keeps its contents.

**Why a hit is correct.** A recorded key has no escape, so its raw code
units are its value. A hit compares the same number of raw code units
and finds `"` right after them; since `"` cannot occur unescaped inside
a key, the new key ends there, has no escape (its code units equal the
recorded ones, which contain no backslash) and has the recorded value.
Interning maps equal values to one SymbolID, so the slot's SymbolID is
what `getSymbolID` would return. Control characters and, in UTF-16
input, any code unit the scan accepts are compared as plain code units:
the recorded key passed the scan's checks (control characters are
rejected, JSONLexer.cpp:326-327), and an identical sequence would pass
them again. Duplicate keys and `__proto__` produce the same SymbolID as
today, and the parser's handling of them does not change.

**Encodings.** ASCII input compares bytes and UTF-16 input compares
`char16_t` code units. The UTF-8 stream lexer is unchanged.

## Safepoints

A hit allocates nothing. `ensureRow` allocates before the key is
scanned, when no symbol is in flight; growing the rooted storage
replaces its `ArrayStorage`, and the earlier rows' symbols are copied
into the new one. A miss runs today's `getSymbolID`, which can
allocate; `record` runs after it returns and allocates nothing. Nothing
raw is held across an allocation except pointers into the input, which
does not move.

## Tests

- **Unit tests** (unittests/VMRuntime), deterministic through the
  predictor's counters, reached through a test-only entry that parses a
  string and returns the hit and miss counts and the rows created (test
  inputs below 256 code units are padded with trailing whitespace):
  - an array of 4 identical 3-key records: 0 hits and 0 misses in
    records 1 and 2 (not eligible until record 2 closes through the
    hidden-class cache), 3 misses in record 3, 3 hits in record 4, 1
    row; unique-key records and a nested message: no hits, no misses,
    no rows;
  - reordered keys, fewer and more keys, and a key that is a prefix of
    the recorded key or extends it: the expected misses, derived in the
    test;
  - escaped keys (JSON text with a backslash-u escape spelling `a`),
    once prediction is eligible, at one slot: raw `a` recorded, then escaped
    `a`, then raw `a` gives miss, hit (escaped misses and is not
    recorded; the slot still holds raw `a`); with the slot empty,
    escaped `a`, raw `a`, raw `a` gives miss, miss (records), hit;
  - the slot bounds: keys at depth 16 and at position 31 hit on repeat;
    keys at depth 17 and at position 32 count as neither hit nor miss;
  - inputs below 256 code units: no hits, no misses, no rows,
    including `[{"a":1,"b":2},{"a":3,"b":4}]` and `{"a":{"b":1},"c":2}`;
    the threshold at 255 and 256 code units, in ASCII and in UTF-16
    input (raw non-ASCII content, length counted in code units): 255
    does not predict, 256 does;
  - keys at two depths create two rows; a lookup at a depth without a
    row, with the same key text as a populated row at another depth,
    misses and leaves the row count and the other row unchanged;
  - symbols in an earlier row survive the storage growth for a later
    row and a following collection: still live, same strings, still
    hit;
  - `lookup` with an input buffer allocated to its exact length that
    ends inside a key equal to the recorded one: a miss, with no read
    past the end (ASan build);
  - liveness: record a key whose symbol nothing else references (a
    string made for the test), run `runtime.collect("test")`, then check
    (under `HERMES_SLOW_DEBUG`, Runtime.h:1242) that the symbol is still
    live and still maps to the same string. A mutation keeping SymbolIDs
    only in the C++ array must fail it.
- **Lit test** `test/hermes/json-parse-keys.js`, run by `%hermes` and
  `%shermes -exec` (`-Xes6-block-scoping`), inputs padded to at least
  256 code units (leading whitespace) where prediction is meant to run:
  results checked against
  objects the test builds itself (keys in order and values) for the
  cases above, plus duplicate keys in one object (last wins),
  `__proto__` as a key (own data property), whitespace around keys,
  UTF-16 input with non-ASCII keys, keys with a surrogate pair and with a
  lone surrogate repeated over records, input ending inside a predicted key
  (the same error as today), and a reviver. The JSON text puts a
  backslash before `u0061` in the escaped-key case (written `\\u0061`
  in the JS string literal).
- The existing JSON tests (test/hermes/json*.js).

## Measurement

Gaps micros, interpreter, before and after (gaps/run.py, 5 rounds):
- `json-parse` and `json-parse-reviver`: improve beyond spread;
- new micros, each within spread: `json-parse-small`, a single 4-key
  object; `json-parse-2rec`, `[{"a":1,"b":2},{"a":3,"b":4}]`;
  `json-parse-nested-small`, `{"type":"evt","payload":{"id":1},"seq":3}`
  (the last two made small parses 2x slower in the first version);
- above the threshold without repetition, at most 3% more
  instructions: `json-parse-2rec-long`, two records with long string
  values (about 300 code units, no hit possible), `json-parse-sparse`,
  one object of about 400 code units with nested objects at three
  depths and no repeated key, and `json-parse-unique`, records whose
  keys never repeat (under the current rule they create no rows and make
  no lookups: json-parse-2rec-long becomes eligible at its second
  record's close, but no key follows; under the second version they
  created rows and every key missed).
Ballpark: the j3-json-1m parse before and after. Octane and React
within spread.

## Outcome (2026-12-18)

Measured against the base (Release HV64, interpreter, gaps/run.py 5
rounds, instructions per iteration): json-parse 543252 -> 369907
(-31.9%), json-parse-reviver -11.8%; the j3-json-1m parse 28.9M ->
20.0M instructions per call (5.95M -> 4.53M cycles); Octane and React
within spread (interpreter geomean 1.0006, JIT 0.999).

Accepted against the gate: the small micros (json-parse-small,
json-parse-2rec, json-parse-nested-small) are +0.5% to +0.7%, outside
spread: about 35-50 instructions per parse, most of them the
"prediction off" test at the four key sites, measured exactly with gdb.
Removing them would mean restructuring the parser's key sites. The
no-repeat micros are +0.55% to +0.86%, inside their 3% budget.

Rejected on the way, both measured: allocating all 512 slots at the
first eligible key (small parses up to 2x slower), and eligibility at
the first object close of any kind (+10% to +19% on inputs without
repeated keys).
