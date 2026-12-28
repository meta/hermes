# JSON.parse Key Prediction Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `JSON.parse` predicts each object key from the previous key at
the same (depth, position) in the same parse and confirms it with a raw
compare, skipping the scan, hash and interning on a hit.

**Architecture:** A header-only class `JSONKeyPredictor<CharT>` (new
public header, so unit tests can reach it) holds the slots and their
rows of slots. The JSON lexer owns one for its parse and gains
`advanceKey(depth, pos)`; the parser calls it at its two key sites and
enables prediction, handing over its rooted symbol storage, when an
object closes through the hidden-class cache's fast path (Fix wave 2;
earlier versions enabled at the first object close and kept the roots
in the predictor). A test-only parse entry reports the counters.

**Tech Stack:** C++17 (lib/VM/JSLib, include/hermes/VM/JSLib), GTest
(unittests/VMRuntime), lit, the gaps micro-benchmarks.

**Spec:** doc/superpowers/specs/2026-12-17-json-parse-key-prediction-design.md
(read it in full: it fixes the slot formulas, the bounds, when the table
exists, the hit rule, rooting and the tests). Roadmap Task 14 in
doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md. Issues: dz
01a26bb9-4935; follow-up dz 01a286bf-a352 (not in this work).

Read the spec and `DESIGN-PRINCIPLES.md` before your task. Invoke the
`gc-safe-coding` skill before editing VM C++. Paths are relative to the
worktree root `/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`,
`git reset --hard` or `git clean`; stage files by exact path; never
push.

## Global Constraints

- No observable behaviour change on any input, in every heap mode.
- Slots: depth 1 to 16, position 0 to 31. Depth is `contexts.size() + 1`
  at the first key of an object and `contexts.size()` at a later key;
  position is 0 at the first key and `lv.values->size() -
  objCtx->valuesIdx` at a later key (RuntimeJSONParse.cpp:293-309,
  :368-379, :416).
- Prediction runs only on inputs of at least 256 code units
  (`kMinInputLength`), and is eligible only after an object closes
  through the hidden-class cache's fast path (Fix wave 2). Slot storage
  is created by depth row (32 slots) by `ensureRow` (Fix wave).
- A hit: the slot holds a key of length n, at least n + 2 code units
  remain, `cur[0]` is `"`, `cur[1..n]` equal the recorded code units and
  `cur[n + 1]` is `"`. Nothing at or past the input end is read.
- Only keys scanned without an escape are recorded.
- SymbolIDs live in GC-rooted storage, a `PinnedValue<ArrayStorage>` in
  `parseValue`'s `Locals` (Fix wave 2); pointers and lengths in a C++
  array.
- ASCII and UTF-16 lexers only; the UTF-8 stream lexer
  (`JSONLexer<EncodingKind::UTF8>`) behaves exactly as today.
- Every hermes, hermesc and shermes command passes
  `-Xes6-block-scoping`.
- Code style per CLAUDE.md: 80 columns, doc comments on every
  declaration, copyright header on new files.
- Lit: `/tmp/claude-1000/ibexgaps/lit.sh <build dir> <tests>...`; run
  RUN lines one at a time to name the line a mutation fails. Unit tests:
  `cmake --build cmake-build-asan --target HermesVMRuntimeTests`, then
  `cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests
  --gtest_filter=...`.

## Review Focus

1. A predicted key that is a prefix of the input key, or extends it
   (`"ab"` recorded, input `"abc"`; `"abc"` recorded, input `"ab"`):
   must miss. Task 1 unit test.
2. Input that ends inside a key equal to the recorded one: miss, no
   read past the end, and the parse reports today's error. Task 1
   (exact-length buffer under ASan) and Task 2 (lit error line).
3. Equal-length keys in a different order between records: each must
   get its own symbol, not the slot's. Task 2 lit test; mutation
   "compare only the length".
4. Keys inside arrays nested in records (`{"tags":[{"k":1}]}`): the
   array adds to the depth; results stay right. Task 2 lit test.
5. Symbol liveness across a full collection with nothing else
   referencing the symbol. Task 1 liveness test.

---

### Task 1: `JSONKeyPredictor`

**Files:**
- Create: `include/hermes/VM/JSLib/JSONKeyPredictor.h`,
  `unittests/VMRuntime/JSONKeyPredictorTest.cpp` (add it to
  unittests/VMRuntime/CMakeLists.txt next to JSONParseTest.cpp, :52).

**Interfaces:**
- Produces, in namespace `hermes::vm`:
  - `struct JSONKeyPredictionStats { uint32_t hits = 0; uint32_t
    misses = 0; bool tableCreated = false; };`
  - `template <typename CharT> class JSONKeyPredictor` with
    `static constexpr uint32_t kMaxDepth = 16, kNumPositions = 32;`
    - `explicit JSONKeyPredictor(Runtime &runtime);` registers its own
      `Locals` (a `PinnedValue<ArrayStorage>` for the SymbolIDs), like
      `JSONToken` (lib/VM/JSLib/JSONLexer.h:55-63); allocates nothing.
    - `static bool inBounds(uint32_t depth, uint32_t pos);` depth 1-16,
      pos 0-31.
    - `bool isEnabled() const; void enable();` eligibility flag.
    - `uint32_t lookup(uint32_t depth, uint32_t pos, const CharT *cur,
      const CharT *end, SymbolID *sym);` requires enabled and in
      bounds; returns the code units consumed (n + 2) and sets `*sym` on
      a hit, 0 on a miss (an absent table or empty slot is a miss);
      counts the hit or miss.
    - `ExecutionStatus ensureTable(Runtime &runtime);` creates the
      table if absent (sets `tableCreated`); the lexer calls it at every
      eligible in-bounds key before `lookup`, so the first such key
      creates it whether or not it is later recorded (spec: an escaped
      first key still creates the table). Can allocate.
    - `void record(Runtime &runtime, uint32_t depth, uint32_t pos, const
      CharT *start, uint32_t len, SymbolID sym);` requires the table;
      stores the slot (rooted write). Allocates nothing.
    - `const JSONKeyPredictionStats &stats() const;`

- [ ] **Step 1: Write `JSONKeyPredictorTest.cpp`** (fixture
  `RuntimeTestFixture`; symbols from `getSymbolHandleForTest` held in
  `Locals`, as JSONParseTest.cpp:20-32 does; inputs as `char` and
  `char16_t` buffers):
  - `HitAndMiss` (both `char` and `char16_t`): record `ab` at (1, 0);
    `"ab"` hits with 4 consumed and the symbol; `"ac"`, `"abc"`,
    `"a"`, `ab` without the leading quote, and a different slot (1, 1)
    miss; the counters equal the calls made.
  - `ExactLengthEnd`: record `abc`; lookup on a heap buffer allocated
    to exactly its length (`std::unique_ptr<char[]>`) holding `"abc`
    (no closing quote) and `"ab`: both miss, ASan reports nothing.
  - `Bounds`: `inBounds` true for (1, 0), (16, 31); false for (0, 0),
    (17, 0), (1, 32).
  - `LazyTable`: a fresh predictor has `tableCreated` false after
    `enable()` and a missed lookup; true after `ensureTable`.
  - `SymbolStaysLive`: record a key whose symbol is made from a string
    built for the test and held by nothing else once the test's own
    root is cleared; `runtime.collect("test")`; under
    `HERMES_SLOW_DEBUG`, `runtime.isSymbolLive(sym)` is true, and in
    every build the symbol's string (`getStringPrimFromSymbolID`)
    equals the key and a lookup of the key still hits with that
    symbol.
- [ ] **Step 2: Build; expected: the test fails to compile (no
  header).**
- [ ] **Step 3: Implement the header** per the Interfaces block. The
  rooted storage is an `ArrayStorage` of `kMaxDepth * kNumPositions`
  SymbolID values created in `ensureTable`; the slot index is `(depth - 1) *
  kNumPositions + pos`. Pointers and lengths live in a
  `std::unique_ptr` array of the same size, allocated with the
  ArrayStorage.
- [ ] **Step 4: The tests pass on `cmake-build-asan`.**
- [ ] **Step 5: Mutations, each must fail the named test (restore by
  editing):** drop the `end - cur >= n + 2` check (`ExactLengthEnd`,
  ASan); drop the closing-quote check (`HitAndMiss`, the `"abc"` row);
  keep the SymbolIDs only in the C++ array, not the ArrayStorage
  (`SymbolStaysLive`); bound depth at 15 (`Bounds`).
- [ ] **Step 6: Commit.**

### Task 2: Lexer and parser

**Files:**
- Modify: `lib/VM/JSLib/JSONLexer.h`, `lib/VM/JSLib/JSONLexer.cpp`
  (`advanceKey`, `scanString` reporting the raw span and whether it saw
  an escape, the predictor member), `lib/VM/JSLib/RuntimeJSONParse.cpp`
  (the two key sites :293-294 and :378-379; `enableKeyPrediction()` at
  both places an object is completed: the empty object, :297-303, and
  the non-empty close, :413-486; the test entry),
  `include/hermes/VM/JSLib/RuntimeJSONParse.h` (the test entry).
- Modify: `unittests/VMRuntime/JSONKeyPredictorTest.cpp` (parser-level
  tests).
- Create: `test/hermes/json-parse-keys.js`,
  `benchmarks/bench-runner/resource/test-suites/micros/gaps/json-parse-small.js`,
  `benchmarks/bench-runner/resource/test-suites/micros/gaps/json-parse-unique.js`;
  modify the gaps README.md (two rows after `json-parse-reviver`).

**Interfaces:**
- Consumes: Task 1's `JSONKeyPredictor<CharT>`, `JSONKeyPredictionStats`.
- Produces:
  - `JSONLexer<Kind>::advanceKey(uint32_t depth, uint32_t pos)`
    (`LLVM_NODISCARD ExecutionStatus`): as `advanceStrAsSymbol()`, plus
    prediction for `UsesRawPtr` kinds; for UTF-8 identical to
    `advanceStrAsSymbol()`. `void enableKeyPrediction();` and
    `const JSONKeyPredictionStats *keyPredictionStats() const;` (null
    for UTF-8).
  - In RuntimeJSONParse.h: `CallResult<HermesValue>
    runtimeJSONParseForTest(Runtime &runtime, Handle<StringPrimitive>
    jsonString, JSONKeyPredictionStats *stats);` (no reviver; doc
    comment says it is for tests).

- [ ] **Step 1: Parser-level unit tests** in JSONKeyPredictorTest.cpp,
  through `runtimeJSONParseForTest` on ASCII input (and one UTF-16
  input with a non-ASCII key), expected counts derived in a comment per
  test (spec, Tests):
  - `FlatRecords`: `[{"a":1,"b":2,"c":3}` x4`]` gives misses 3, hits 6,
    table created.
  - `ReorderedAndVarying`: a sequence with reordered keys, fewer and
    more keys, and prefix/extension keys; the derived counts.
  - `EscapedKeys`: the two sequences from the spec (raw, escaped, raw:
    miss, hit after the table exists; escaped, raw, raw: miss, miss,
    hit), placed at one slot after the table exists.
  - `SlotBounds`: records whose first key sits at depth 16 hit on
    repeat; records whose first key sits at depth 17 count neither; a
    record with 33 keys: positions 0-31 hit on repeat, position 32
    neither. Expected counts derived in a comment from the depth
    formulas (an enclosing array adds one).
  - `SingleObject`: `{"a":1,"b":{"c":2}}` and `[1,[2]]`: table not
    created, 0 hits, 0 misses. (In the first, the first close is
    `{"c":2}`'s, after every key; the outer close follows it with no
    key in between. The second has no object.)
  - `NestedEnablesEarly`: `[{"m":{"x":1},"a":1}, ...]`: the derived
    counts showing prediction active after `{"x":1}` closes.
  - `EmptyObjectEnables`: `[{},{"a":1},{"a":2}]`: 1 miss, 1 hit (the
    empty object's completion enables prediction).
  - `EscapedFirstKeyCreatesTable`: `[{"seed":0},{"\u0061":1}]` (a
    backslash in the JSON text): 1 miss, 0 hits, table created.
- [ ] **Step 2: `test/hermes/json-parse-keys.js`:** RUN lines `%hermes
  -O -Xes6-block-scoping %s` and `%shermes -O -Xes6-block-scoping -exec
  %s`, each `| %FileCheck --match-full-lines %s`. Each case parses JSON
  text made at run time and compares the result with an object the test
  builds (key order via `Object.keys`, then values), counting
  mismatches; ends with `bad <n> done <count>`, the count derived in a
  comment. Cases: the spec's lit list (records with the same keys,
  reordered equal-length keys, fewer/more keys, prefix/extension keys,
  duplicate keys in one object (last wins), escaped and raw `a` both
  ways, `__proto__` as a key (own data property:
  `Object.getOwnPropertyNames` and the prototype unchanged), whitespace
  around keys, keys inside arrays nested in records, UTF-16 input with
  non-ASCII keys, deeper than 16 and more than 32 keys, a reviver),
  plus input ending inside a predicted key: `try`/`catch` printing the
  error message, checked by its own CHECK line (the same message as
  today: record it from the base build before the change).
- [ ] **Step 3: Run both; expected: unit tests fail to compile (no
  `runtimeJSONParseForTest`); the lit test passes on the unmodified
  build.**
- [ ] **Step 4: Implement** `advanceKey`, the predictor in the lexer,
  `scanString` returning the raw span and escape flag to `advanceKey`
  (no re-scan), the parser's slot computation per the Global
  Constraints, `enableKeyPrediction()` at each object close, and
  `runtimeJSONParseForTest`.
- [ ] **Step 5: Tests pass on `cmake-build-asan`; the lit test on
  `cmake-build-release-hv32` and `cmake-build-boxed`;
  `/tmp/claude-1000/ibexgaps/lit.sh cmake-build-asan test/hermes`
  passes.**
- [ ] **Step 6: Micros.** `json-parse-small.js`: a copy of
  json-parse.js whose unit is `JSON.parse` of one 4-key object (no
  nested objects); `json-parse-unique.js`: an array of 64 records whose
  keys differ at every slot from the previous record's (for example
  `k<record>_<i>`), every key a miss. Each: header line, `EXPECT-LOOP-OPS`
  like json-parse.js, a checksum, `PERIOD_SUM` derived; runs under
  `node`, compiles with `cmake-build-release/bin/shermes -O
  -Xes6-block-scoping`, passes `python3 <gaps>/run.py --build
  cmake-build-release --mode interp --check-ops-only <micro>`. Add the
  README rows (unit, mechanism "JSON.parse key prediction: no table" /
  "every key misses", issue 01a26bb9-4935, task 14).
- [ ] **Step 7: Mutations, each must fail the named test:** record keys
  with escapes (`EscapedKeys`); depth `contexts.size()` at the first key
  (`SlotBounds`: the depth-17 first keys map to 16 and start counting);
  never call `enableKeyPrediction` (`FlatRecords`); enable only at the
  non-empty close (`EmptyObjectEnables`); enable from the start
  (`SingleObject`); create the table in `record` instead of
  `ensureTable` (`EscapedFirstKeyCreatesTable`); compare only lengths,
  not code units (the lit test, both RUN lines).
- [ ] **Step 8: Commit.**

### Fix wave (after the final review)

The final review measured the first version's eager 512-slot table
(about 4 KB GC heap plus 8 KB C++ heap per eligible parse) making small
parses up to 2x slower: `[{"a":1,"b":2},{"a":3,"b":4}]` 212 -> 428 ms
and `{"type":"evt","payload":{"id":1},"seq":3}` 250 -> 458 ms per 1M
parses. The spec was amended (When prediction runs; Slot storage,
created on demand). Changes, one commit on top of Task 2:

**Files:** `include/hermes/VM/JSLib/JSONKeyPredictor.h`,
`lib/VM/JSLib/JSONLexer.h`, `lib/VM/JSLib/JSONLexer.cpp`,
`lib/VM/JSLib/RuntimeJSONParse.cpp`,
`unittests/VMRuntime/JSONKeyPredictorTest.cpp`,
`test/hermes/json-parse-keys.js`, two new gaps micros and README rows.

- **Size threshold:** `static constexpr uint32_t kMinInputLength = 256;`
  in `JSONKeyPredictor`. The pointer lexer's constructor records
  whether `str.size()` (code units, the whole input) is at least that;
  if not, prediction is never enabled (the parser's enable call is a
  no-op).
- **Rows on demand:** replace `ensureTable` and the 512-entry storage
  with `ExecutionStatus ensureRow(Runtime &runtime, uint32_t depth)`: a
  per-depth row map (`uint8_t` row number per depth 1-16, 0 = none);
  the rooted `ArrayStorage` grows by 32 entries (create, or
  `ArrayStorage::resize`, which replaces the storage and copies the
  earlier rows); the C++ side is a growable array of {pointer, length}
  grown in step; the row map and row count change only after the growth
  succeeded; an exception propagates out of `advanceKey`. The lexer
  calls `ensureRow` at an eligible in-bounds key starting with `"` whose
  depth has no row, before `lookup` (which then misses) and before the
  scan, so no symbol is in flight. `record` keeps returning void and
  requires the row. An empty slot is an empty value in the
  ArrayStorage. `lookup` on a depth with no row is a miss.
  `JSONKeyPredictionStats::tableCreated` becomes `uint32_t rows`.
- **Inline disabled check:** `advanceKey` is split: an inline part in
  JSONLexer.h that returns `advanceStrAsSymbol()` when prediction is not
  eligible, the predicting part out of line.
- **Tests:** update the Task 1 and Task 2 unit tests to the new API
  (`ensureTable` gone; `rows` instead of `tableCreated`; pad inputs to
  at least 256 code units with trailing whitespace where prediction is
  wanted; `LazyTable` becomes a row-creation test: no rows before the
  first `ensureRow`, 1 after `ensureRow` at one depth, 2 after it at two
  depths, none added by a repeated `ensureRow` at an existing depth). `EscapedFirstKeyCreatesTable` becomes
  `EscapedFirstKeyCreatesRow`: an escaped first eligible key creates
  its row (1 miss, 1 row) and is not recorded (the next raw key at that
  slot misses). New `SmallInputs`: `[{"a":1,"b":2},{"a":3,"b":4}]`,
  `{"a":{"b":1},"c":2}` and the 4-record FlatRecords input unpadded
  (below 256): 0 hits, 0 misses, 0 rows; padded: they predict (derived
  counts). New `ThresholdBoundary`: inputs of exactly 255 and 256 code
  units, ASCII and UTF-16 (a raw non-ASCII character in a string value
  forces UTF-16; the length is in code units): 255 does not predict,
  256 does. New `MissingRow`: populate depth 2, then look up the same
  key text at depth 3 (no row): miss, row count unchanged, depth 2
  still hits. New `RowGrowthKeepsSymbols`: record at depth 1, drop the
  test's roots, `ensureRow` for depth 2 (storage replaced), record
  there, `runtime.collect("test")`; both symbols live (under
  `HERMES_SLOW_DEBUG`), same strings, both hit.
  Lit test: pad every input meant to predict to at least 256 code units
  with leading whitespace (leading, so truncated-key cases still end
  inside the key); add a repeated key with a raw surrogate pair and one
  with a lone surrogate (spelled with backslash-u escapes in the JS
  string literal so the JSON text holds the raw code units).
- **Micros:** `json-parse-2rec.js` (`[{"a":1,"b":2},{"a":3,"b":4}]`),
  `json-parse-nested-small.js`
  (`{"type":"evt","payload":{"id":1},"seq":3}`), `json-parse-2rec-long.js`
  (two records with long string values, about 300 code units, so
  prediction runs but cannot hit) and `json-parse-sparse.js` (one
  object of about 400 code units with nested objects at three depths,
  no repeated key), in the form of json-parse-small.js; README rows.
- **Mutations, each must fail the named test:** drop the size threshold
  (`SmallInputs`); compare `>` instead of `>=` against the threshold
  (`ThresholdBoundary`); count UTF-16 input in bytes
  (`ThresholdBoundary`, UTF-16 rows); allocate all rows at once (the
  row-count test); look up a missing row's depth in another row
  (`MissingRow`); grow the storage without copying the earlier rows
  (`RowGrowthKeepsSymbols`); compare only lengths, not code units (the
  lit test, both RUN lines, with the padded inputs). The Task 2 mutation
  "create the table in `record` instead of `ensureTable`" is superseded.

### Fix wave 2 (after the gate)

The gate measured the first fix wave (base 6cc8b3bc1 -> 2750fc515,
interpreter instructions per iteration): json-parse -32.5%,
json-parse-reviver -12.0%, but json-parse-unique +9.8%,
json-parse-2rec-long +13.4%, json-parse-sparse +18.6% (row creation
about 870 instructions each: vector fill/grow, ArrayStorage
reallocation, malloc/free), and the three small shapes +0.9% to +1.0%
(about 55 instructions per parse, mostly constructing the predictor and
its Locals). The spec was amended again (When prediction runs;
Contents). Changes, one commit on top of the first fix wave:

**Files:** `include/hermes/VM/JSLib/JSONKeyPredictor.h`,
`lib/VM/JSLib/JSONLexer.h`, `lib/VM/JSLib/JSONLexer.cpp`,
`lib/VM/JSLib/RuntimeJSONParse.cpp`,
`unittests/VMRuntime/JSONKeyPredictorTest.cpp`,
`test/hermes/json-parse-keys.js` (only if a case's padding no longer
makes it predict).

- **Eligibility on a repeated shape:** the parser enables prediction
  only when an object closes through the hidden-class cache's fast path
  (`matchesHiddenClass` true); the empty-object completion and the slow
  path no longer enable it. The input-length threshold stays.
- **Rooted storage in the parser:** add `PinnedValue<ArrayStorage>
  keySymbols` to `parseValue`'s `Locals`; `enableKeyPrediction` takes a
  `MutableHandle<ArrayStorage>` to it, and `ensureRow` grows it through
  that handle. `JSONKeyPredictor` owns no `Locals` and allocates nothing
  when constructed; its constructor only initializes plain fields.
  Unit tests own the `PinnedValue` and pass the handle.
- **C++ slots stay value-initialized** as now: with eligibility on a
  repeated shape, rows are created only on inputs whose keys repeat,
  where hits pay for them.
- **Tests:** every prediction-specific fixture, unit and lit, starts
  with an eligibility warm-up (two records of one shape, so the second
  closes through the cache), then a record that records the keys under
  test, before the records or keys its assertion is about; state each
  derivation. In particular: the reordered, duplicate-key, prefix and
  extension, surrogate, UTF-16 and truncated-key lit cases (the
  truncated key must follow a recorded key at its slot), and the
  SlotBounds, ThresholdBoundary, UTF16Records, EscapedKeys and
  NestedEnablesEarly unit fixtures. FlatRecords (4 records): 3 misses,
  3 hits, 1 row. EmptyObjectEnables becomes `EmptyObjectDoesNotEnable`
  (`[{},{"a":1},{"a":2}]` padded: no hits, no misses, no rows). New
  `CachedClassPredicate`: `[{"a":1},{},{"a":2},{"a":3},{"a":4}]` padded:
  the third object closes through the cache (the empty object did not
  replace the cached class) and enables prediction; the fourth records
  `a`, the fifth hits: 1 miss, 1 hit, 1 row; records with a
  duplicate key (`{"a":1,"a":2}` repeated) and dictionary-mode records
  never enable (0 rows). New `NoRepeatNoRows`: padded unique-key
  records and a padded nested message: 0 hits, 0 misses, 0 rows. The
  predictor-level tests pass the handle.
- **Mutations, each must fail the named test:** enable at every object
  close again (`NoRepeatNoRows`); enable on the slow path instead of the
  fast path (`FlatRecords`); keep the SymbolIDs only in the C++ array
  (`SymbolStaysLive`); the length-only compare (the lit test, both RUN
  lines, after the warm-up rework).
- **Evidence:** the micros of Task 3 Step 3 on cmake-build-release
  against /tmp/claude-1000/ibexgaps/before/cmake-build-release (base
  6cc8b3bc1, already built): `python3 <gaps>/run.py --build
  /tmp/claude-1000/ibexgaps/before/cmake-build-release --build
  cmake-build-release --mode interp --rounds 3` on the eight json-parse
  micros, reported in the report (the controller reruns the gate).

### Task 3: Gate and issues (controller)

- [ ] **Step 1: `check-hermes`** on cmake-build-asan,
  cmake-build-release, cmake-build-release-hv32, cmake-build-boxed
  (`/tmp/claude-1000/ibexgaps/check-all.sh`).
- [ ] **Step 2: Base tree:** `git -C /tmp/claude-1000/ibexgaps/before
  checkout -q --detach <the commit before Task 1>`, build `hermes
  hermesc shermes-dep` in its cmake-build-release.
- [ ] **Step 3: Micros**, interpreter, `run.py --rounds 5`:
  `json-parse` and `json-parse-reviver` improve beyond spread;
  `json-parse-small`, `json-parse-2rec` and `json-parse-nested-small`
  within spread; `json-parse-unique`, `json-parse-2rec-long` and
  `json-parse-sparse` at most 3% more instructions.
- [ ] **Step 4: Ballpark j3:** the parse-only j3 variant
  (/tmp/claude-1000/ibex-cmp/audit/json-schema-regex/m/j3_parseonly.n0.js
  and .n20.js, 2 and 22 calls of `benchMain`), compiled by each build's
  hermesc with `-O -Xes6-block-scoping`, run with `-Xjit=off`;
  per-call instructions and cycles = (n20 - n0) / 20, minimum of 7
  runs, before and after. Interpreter only: the parse runs in the
  runtime's parser, which every engine shares.
- [ ] **Step 5: Octane and React** (`gate.py -r 9`) within spread.
- [ ] **Step 6: Record** on dz 01a26bb9-4935; mark roadmap Task 14 done;
  commit.
