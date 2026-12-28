# Short String Concat Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `StringPrimitive::concat` builds a short result (below 256
characters) by one allocation and a direct copy, without StringBuilder
or Locals, for ASCII + ASCII, UTF-16 + UTF-16 and UTF-16 + ASCII.

**Architecture:** One change in `StringPrimitive::concat`
(lib/VM/StringPrimitive.cpp:305-352). Every engine reaches it: the
interpreter's `Add` through `addOp_RJS` (lib/VM/Interpreter.cpp:2510-2522,
lib/VM/Operations.cpp:1347-1356) and `AddS` (Interpreter.cpp:2526-2531),
the JIT and native code through `_sh_ljs_add_rjs` (Operations.cpp:3153)
and `_sh_ljs_string_add` (lib/VM/JIT/JitHandlers.cpp:300). No inline
string + string test is added to any engine.

**Tech Stack:** C++17 (lib/VM), lit, the gaps micro-benchmarks
(benchmarks/bench-runner/resource/test-suites/micros/gaps).

**Spec:** doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, Task 7.
Issues: dz 01a26bb9-48ff (the cost breakdown: 371 instructions per
short concat Add, of which StringBuilder::appendStringPrim 130,
StringPrimitive::concat 95, createStringBuilder 48, memcpy 42,
addOp_RJS 30, interpreter 26), dz 01a26bb9-4935 (string `+` in
j4-schema's profile).

Read the roadmap's Task 7 section and `DESIGN-PRINCIPLES.md` before
your task. Invoke the `gc-safe-coding` skill before editing VM C++.
Paths are relative to the worktree root
`/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`, `git reset
--hard` or `git clean`; stage files by exact path; never push.

## Facts the change builds on

- Today, below `CONCAT_STRING_MIN_SIZE` (StringPrimitive.h:170,
  `max(256, EXTERNAL_STRING_MIN_SIZE)` = 256), `concat` roots a result
  in `Locals`, makes a StringBuilder of the final length with width
  `x->isASCII() && y->isASCII()`, and appends both operands
  (StringPrimitive.cpp:339-351). Because the width is fixed before the
  allocation, StringBuilder's re-allocation for ASCII-then-UTF-16
  (StringBuilder.h:144-161) never runs from `concat`; the ASCII operand
  of a mixed pair is widened by `std::copy` (StringBuilder.h:108-116).
- At 256 or more, or when the left operand is buffered, `concat` builds
  or extends a `BufferedStringPrimitive` (StringPrimitive.cpp:329-337,
  :757-788). A buffered string is at least 256 long, so below 256
  neither operand is buffered; the existing `isBufferedStringPrimitive`
  test stays as it is.
- `StringPrimitive::create(runtime, length, asciiNotUTF16)`
  (StringPrimitive.h:970-990) returns a `DynamicStringPrimitive` for
  every length below `EXTERNAL_STRING_THRESHOLD` (StringPrimitive.h:154,
  min(segment unit / 64, 64K)), so a result below 256 is always a
  dynamic string in the young generation. Its characters are written
  through `castToASCIIPointerForWrite()` / `castToUTF16PointerForWrite()`
  (StringPrimitive.h:390-393). An operand may be dynamic or external:
  `createEfficient` from a `std::string` or `std::u16string` of at least
  `EXTERNAL_STRING_MIN_SIZE` (128, CopyableBasicString.h:41) takes
  ownership and makes an external string (StringPrimitive.cpp:79-83;
  unittests/VMRuntime/StringPrimitiveTest.cpp:112-130), so a short
  concat can see an external operand of 128 to 255 characters;
  `castToASCIIPointer()` / `castToUTF16Pointer()` read both kinds.
- The allocation is a safepoint: a young-generation collection moves
  both operands. `xHandle` and `yHandle` are rooted handles, so the
  operand pointers must be re-read from them after the allocation.
  Nothing allocates after it, so the result needs no rooting.
- Empty operands return the other operand before any of this
  (StringPrimitive.cpp:316-323); unchanged.
- The roadmap's "concat that triggers a GC (run with a small young
  generation)" becomes a unit test, because only a unit test can tell
  that a collection happened inside a given concat (Review Focus 1).

## Global Constraints

- No observable behaviour change, in every heap mode.
- The fast path covers exactly: total length below
  `CONCAT_STRING_MIN_SIZE`, left operand not buffered, and the operand
  widths ASCII + ASCII, UTF-16 + UTF-16 or UTF-16 + ASCII. ASCII +
  UTF-16 keeps the StringBuilder path, unchanged.
- The result is ASCII exactly when both operands are ASCII (as today).
- No inline string + string test in the interpreter's `Add`, in
  `_sh_ljs_add_rjs_inline` (include/hermes/VM/static_h.h:1155) or
  in the JIT.
- Every hermes, hermesc and shermes command passes
  `-Xes6-block-scoping`.
- Code style per CLAUDE.md: 80 columns, doc comments on new
  declarations, copyright headers.
- Run single lit tests with `/tmp/claude-1000/ibexgaps/lit.sh <build
  dir> <test path>...`; run RUN lines one at a time to name the line a
  mutation fails.

## Review Focus

1. A collection triggered by the result's allocation: the copy must
   read the operands' new locations. Two things are needed to see a
   missing re-read. (a) The dead young generation must not read as the
   old operands: in Debug builds `resetLevel` clears it (ASan-poisoned
   under ASan, filled with `kInvalidHeapValue` otherwise;
   lib/VM/gcs/AlignedHeapSegment.cpp:25-34, :133-137, reached from
   HadesGC.cpp:2995), and in any build `GCConfig`
   `OverwriteDeadYGObjects` (public/hermes/Public/GCConfig.h:180,
   HadesGC.cpp:2990-2991) fills it. (b) The collection must happen
   inside the concat while both operands are young; when a collection
   happens is decided by the bytes left in the young generation, so it
   must be observed, not assumed. Task 1's `ShortConcatGCTest` observes
   it per call; its mutation (no re-read) must fail it.
2. UTF-16 + ASCII: the ASCII operand widened, not copied as bytes, and
   the result UTF-16. Task 1's lit width table and unit test.
3. Results of 255, 256 and 257 characters: 255 takes the fast path,
   256 and 257 stay buffered (and a buffered result extended further
   still reads right). Contents cannot tell a flat 256-character
   result from a buffered one, so the unit test checks
   `isBufferedStringPrimitive` on the result.
4. ASCII + UTF-16 keeps the StringBuilder path and its result.
   Task 1's width table.
5. Heap modes: handles and pointers under HV32 and boxed doubles.
   Task 1 runs its tests on `cmake-build-release-hv32` and
   `cmake-build-boxed`.

---

### Task 1: Direct copy in `concat`

**Files:**
- Modify: `lib/VM/StringPrimitive.cpp` (`StringPrimitive::concat`,
  :305-352), `unittests/VMRuntime/StringPrimitiveTest.cpp` (new tests
  after `FastConcatTest`, :296).
- Create: `test/hermes/string-concat-short.js`,
  `benchmarks/bench-runner/resource/test-suites/micros/gaps/concat-utf16-ascii.js`.
- Modify: `benchmarks/bench-runner/resource/test-suites/micros/gaps/README.md`
  (one table row after `concat-short`).

**Interfaces:**
- Produces: no new declarations outside StringPrimitive.cpp. A
  file-local helper for the copy is the implementer's choice.

- [ ] **Step 1: Write `test/hermes/string-concat-short.js`.** RUN lines,
  each with `| %FileCheck --match-full-lines %s`:
  `%hermes -O0 -Xes6-block-scoping %s`, `%hermes -O -Xes6-block-scoping
  %s`, `%shermes -O0 -Xes6-block-scoping -exec %s`, `%shermes -O
  -Xes6-block-scoping -exec %s`. Structure (form of
  test/hermes/strict-equality-edges.js): operands are built at run
  time into arrays and combined inside a `"noinline"` function
  `cat(a, b) { return a + b; }`, so the compiler folds nothing; each
  result is checked against an oracle that does not use `+`: same
  length, and `charCodeAt(i)` equal to the operands' code units in
  order. The test counts mismatches, prints each one, and ends with
  `bad <mismatches> done <count>`; CHECK is that line with the count
  derived in a comment. Rows:
  - width table: ASCII + ASCII (`"abc" + "de"`), UTF-16 + UTF-16
    (`"\u03b1\u03b2" + "\u03b3"`), UTF-16 + ASCII
    (`"\u03b1\u03b2" + "xyz"`, and a left operand whose only non-ASCII
    character is its last), ASCII + UTF-16 (`"xyz" + "\u03b1"`);
  - empty operands: `"" + "\u03b1"`, `"ab" + ""`, `"" + ""`;
  - boundary: for each of the four width pairs, a left operand of 128
    characters and right operands of 127, 128 and 129 characters
    (results 255, 256, 257), then each 257-character result extended
    by `+ "q"` and by `+ "\u03b1"`.
- [ ] **Step 2: Write the unit tests in StringPrimitiveTest.cpp:**
  - `ShortConcatShapeTest` (fixture `StringPrimTest`; operands and
    results held in `Locals` `PinnedValue`s, as the file's other tests
    do): for each of the four width pairs and total lengths 2, 255, 256
    and 257, the result's contents equal the expected code units,
    `isASCII()` is true exactly for ASCII + ASCII, and
    `isBufferedStringPrimitive(result)` is true exactly for 256 and
    257. External operands: for each of the three fast-path pairs, one
    row with an external left operand of 128 characters and a dynamic
    right one of 100, and one with a dynamic left of 100 and an external
    right of 128 (externals made by `createEfficient` from a moved
    `std::string` / `std::u16string`, as StringPrimitiveTest.cpp:122-125
    does; assert `isExternal()` on each before the concat), contents
    checked.
  - `ShortConcatGCTest`: a fixture on `RuntimeTestFixtureBase` whose
    `RuntimeConfig` uses `GCConfig::Builder(kTestGCConfigBuilder)
    .withOverwriteDeadYGObjects(true)`, so the check also holds in
    Release builds. Operands and results live in reusable `Locals`
    `PinnedValue` slots, reassigned each iteration. Read the
    young-generation collection count with `GCBase::HeapInfo info;
    runtime.getHeap().getHeapInfo(info);
    info.youngGenStats.numCollections` (HermesInternal.cpp:145, :186;
    HadesGC.cpp:1494). Each iteration, for one fast-path width pair in
    turn (UTF-16 + ASCII, ASCII + ASCII, UTF-16 + UTF-16): read the
    count (c0), create a fresh left and a fresh right operand
    (`StringPrimitive::create` from refs, 40-100 characters, contents
    varying with the iteration), read the count (c1), call `concat`,
    read the count (c2), and check the result's contents. An iteration
    with c0 == c1 and c2 != c1 is a hit: no collection ran while the
    operands were made, so both are young, and one ran inside `concat`,
    at the result's allocation.
    Loop until every width pair has at least 3 hits, with an iteration
    cap; assert the hits (the test fails if the cap is reached first).
    Report the iterations and collections a run took.
- [ ] **Step 3: Run both; expected: the lit test and
  `ShortConcatGCTest` pass on today's code (they guard the change);
  `ShortConcatShapeTest` passes too (today's StringBuilder path makes
  the same shapes).** Unit tests: `cmake --build cmake-build-asan
  --target HermesVMRuntimeTests`, then
  `cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests
  --gtest_filter='StringPrim*:ShortConcat*'`.
- [ ] **Step 4: Implement the fast path in `concat`.** After the length
  checks and the buffered branch, unless the pair is ASCII + UTF-16:
  allocate with `StringPrimitive::create(runtime, xyLen.get(), xASCII
  && yASCII)`, return on exception, take the result's
  `StringPrimitive *`, re-read `xHandle.get()` and `yHandle.get()`,
  copy x then y (`std::copy` from `castToASCIIPointer()` /
  `castToUTF16Pointer()` into the write pointer of the result's width;
  the ASCII-into-UTF-16 copy widens), and return the result. ASCII +
  UTF-16 falls through to the existing StringBuilder code, unchanged.
- [ ] **Step 5: Both tests pass on `cmake-build-asan`; the lit test on
  `cmake-build-release-hv32` and `cmake-build-boxed`; and
  `/tmp/claude-1000/ibexgaps/lit.sh cmake-build-asan test/hermes
  test/shermes` passes.**
- [ ] **Step 6: Write the micro `concat-utf16-ascii.js`:** a copy of
  `concat-short.js` whose `pa` pool is UTF-16: `build("\u03c0")`
  instead of `build("p")` (same lengths, so `PERIOD_SUM` stays 630),
  the header comment and the error and print names changed to
  `concat-utf16-ascii`, the same `EXPECT-LOOP-OPS`. All its concats
  are then UTF-16 + ASCII (`pa[j] + j`, `pa[j] + "-"`, and that result
  `+ pb[j]`). Check: `node` runs it,
  `cmake-build-release/bin/shermes -O -Xes6-block-scoping` compiles it,
  and `python3 <gaps>/run.py --build cmake-build-release --mode interp
  --check-ops-only <gaps>/concat-utf16-ascii.js` passes. Add its README
  row: unit "two concatenations `pa[j] + j` and `pa[j] + "-" + pb[j]`,
  `pa` UTF-16, lengths summed", mechanism "short string Add, UTF-16 +
  ASCII", issues 01a26bb9-48ff, 01a26bb9-4935, task 7.
- [ ] **Step 7: Mutations, each must fail the named test on
  `cmake-build-asan` (lit RUN lines one at a time):**
  - no re-read (copy from the pointers taken before the allocation):
    `ShortConcatGCTest`;
  - UTF-16 + ASCII copied as bytes (`memcpy` of the ASCII operand's
    length into the UTF-16 buffer): the lit test, every RUN line, and
    `ShortConcatShapeTest`;
  - fast path at 256: the existing buffered guard
    (StringPrimitive.cpp:329) changed from `>=` to `>`:
    `ShortConcatShapeTest`;
  - fast path also for ASCII + UTF-16 with an ASCII result width:
    `ShortConcatShapeTest` and the lit test.
- [ ] **Step 8: Commit** the code, both tests, the micro and the README
  row together.

### Task 2: Gate and issues (controller)

- [ ] **Step 1: `check-hermes` on `cmake-build-asan`,
  `cmake-build-release`, `cmake-build-release-hv32`,
  `cmake-build-boxed`** (`/tmp/claude-1000/ibexgaps/check-all.sh`).
- [ ] **Step 2: Base tree.** `git worktree add --detach
  /tmp/claude-1000/ibexgaps/before <the commit before Task 1>`,
  configure Release like `cmake-build-release`, build `hermes hermesc
  shermes-dep` (`--mode native` links the compiled micros against
  `hermesvm` and `shermes_console`, tools/shermes/CMakeLists.txt:89-90).
- [ ] **Step 3: Micros.** `python3 <gaps>/run.py --build
  /tmp/claude-1000/ibexgaps/before/cmake-build-release --build
  cmake-build-release --mode interp --mode jit --mode native --rounds 5
  <gaps>/concat-short.js <gaps>/concat-utf16-ascii.js`. Gate: both
  improve beyond spread in all three modes.
- [ ] **Step 4: Programs.** `python3 /tmp/claude-1000/ibexgaps/gate.py
  --build /tmp/claude-1000/ibexgaps/before/cmake-build-release --build
  cmake-build-release -r 9 <out>.json`. Gate: Octane and React within
  spread or better in the interpreter and the JIT; a benchmark worse
  beyond spread is investigated before acceptance.
- [ ] **Step 5: Record.** `dz comment` the numbers on 01a26bb9-48ff and
  01a26bb9-4935; mark Task 7 done in the roadmap table and heading;
  commit.
