# Boot Trims, Runtime Side, Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** cut the work every runtime creation does.

**Architecture:** three independent edits: the iterator-helper internal
JS takes its intrinsics by direct reference captured at boot instead of
through the es-shims `GetIntrinsic` resolver; the GC's pointer-encryption
keys come from one OS random fill; the computed-property cache allocates
its table on the first insert and reads a shared, constant-initialised,
all-zero table until then.

**Tech Stack:** internal JS (lib/InternalJavaScript), C++17 (lib/VM,
lib/Support), GTest, lit.

**Spec:** doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, section
"### Task 17: Boot trims, runtime side"; measurements in dz
01a26bb9-495c ("Candidate changes" 1, 2, 5 and 6).

Read the spec section, dz 01a26bb9-495c and `DESIGN-PRINCIPLES.md`
before your task. Paths are relative to
`/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`, `git reset
--hard` or `git clean`; stage files by exact path; never push; never
bump `BYTECODE_VERSION`. Invoke `gc-safe-coding` before editing VM C++.

## Decisions taken here

- **The spec's fourth item (hold `gcMutex_` once for the whole of
  runtime initialisation) is not done.** `gcMutex_` is recursive
  (include/hermes/VM/GCConcurrency.h:179-187). Before starting an
  old-generation collection the mutator waits for a lingering background
  task on `ogPauseCondVar_` (lib/VM/gcs/HadesGC.cpp:1719-1733);
  `condition_variable_any::wait` releases one level of the recursive
  mutex, so with an init lock also held the background thread could not
  take it and finish: a second old-generation collection during
  initialisation, while a queued task lingers, would deadlock. Debug
  builds also reject recursive entry into collections
  (HadesGC.cpp:2907). The estimated gain was about 5% of init
  instructions.
- **Two intended behaviour changes in the iterator helpers**, both
  towards the specification, which uses the original intrinsics and
  does not touch the legacy RegExp statics:
  1. Today `GetIntrinsic` resolves a dotted name on its first use, which
     can be after user code replaced the built-in; after this change the
     helpers use the value captured while the internal JS runs, before
     any user code (lib/VM/Runtime.cpp:479-485).
  2. Today every `GetIntrinsic` call runs regexes (`stringToPath`,
     05-IteratorHelperDependencies.js:488-538), which updates the legacy
     `RegExp` statics (`RegExp.lastMatch`, `RegExp.$1`;
     lib/VM/JSRegExp.cpp:403); after this change a helper call leaves
     them alone.
  Everything else a program can observe stays the same.
- **Lookups of the computed-property cache stay branch-free.** Before
  the first insert, `table_` points at one shared table that is
  constant-initialised (no static constructor, placed in .bss, never
  written); every lookup misses against it because its `clazz` fields
  are null and a real lookup's class never is.
- **No test262 run** (CLAUDE.md: only when the user asks).

## Global Constraints

- Apart from the two changes above, nothing observable changes:
  iterator helpers, `Iterator.from`, `Iterator.concat` and
  `Math.sumPrecise` keep their results, errors, function names and
  lengths, and the property order, attributes and symbol properties of
  `Iterator`, `Iterator.prototype`, the helper prototype and the wrapper
  prototype of `Iterator.from`.
- Every hermes, hermesc and shermes command passes `-Xes6-block-scoping`.
- Code style per CLAUDE.md: 80 columns, doc comments on every C++
  declaration, copyright headers on new files.
- Lit: `/tmp/claude-1000/ibexgaps/lit.sh <build> <tests>`; run RUN lines
  one at a time for mutations.

## Review Focus

1. A built-in replaced before the first helper use: the helper uses the
   original. Task 1 tests, one fresh run per case.
2. `RegExp.lastMatch` after a helper call: unchanged. Task 1 test.
3. Metadata of the iterator machinery: unchanged. Task 1 test.
4. The shared empty table is never written, by any runtime on any
   thread. Task 3 tests.
5. A platform without `getrandom`: the fallback fills every byte.
   Task 2 tests.

---

### Task 1: Iterator-helper intrinsics captured at boot

**Files:**
- Modify: `lib/InternalJavaScript/05-IteratorHelperDependencies.js`
  (remove `callBound` :297-308 and `GetIntrinsic` :311-612 with
  `INTRINSICS`, `LEGACY_ALIASES`, `stringToPath`/`rePropName` and
  `ThrowTypeError`; replace each use), `06-IteratorObject.js` (:26, :48,
  :50), any other file using `GetIntrinsic` or `callBound` (grep;
  19-IteratorFrom.js:32 mentions it only in a comment).
- Create: `test/hermes/iterator-helpers-boot.js` (metadata and results),
  `test/hermes/iterator-helpers-intrinsics.js` (the behaviour changes).

- [ ] **Step 1: `iterator-helpers-boot.js`** (`%hermes -O
  -Xes6-block-scoping` and `%shermes -O -Xes6-block-scoping -exec`,
  FileCheck, `--match-full-lines`), its CHECK lines recorded from
  today's build: for `Iterator`, `Iterator.prototype`, the helper
  prototype (`Object.getPrototypeOf(Iterator.prototype.map.call([].values(),
  x => x))`) and the wrapper prototype (`Object.getPrototypeOf(Iterator.from({next()
  {}}))`): own string and symbol keys in order, each property's
  attributes, and for function values their `name` and `length`; then
  the results and thrown error types and messages of every helper
  (`map`, `filter`, `take`, `drop`, `flatMap`, `reduce`, `toArray`,
  `forEach`, `some`, `every`, `find`, `Iterator.from`, `Iterator.concat`,
  `Math.sumPrecise`) on ordinary inputs and on each documented error
  (non-callable argument, negative `take`, non-object `next` result).
- [ ] **Step 2: `iterator-helpers-intrinsics.js`**, one RUN line per case
  so each case runs in a fresh runtime, each case replacing one built-in
  with a throwing function before any helper is used and then using the
  helper that reaches it, only on a path the helper actually invokes
  (trace each). Two kinds of case, labelled in the test: capture-timing
  cases, for names `GetIntrinsic` resolves on first use inside a
  function (e.g. `Reflect.apply` through `Call`, 05:1959; find any
  others), which fail on today's build (change 1) and pass after; and
  preservation cases, for names already captured at boot today (the
  `WeakMap` methods, 05:1355-1365; `Object.prototype.isPrototypeOf`,
  06:50), which pass before and after. Not `Object.create` (resolved but
  never invoked: `hasProto()` is true, 05:1182, :1966), not `Map` (the
  side channel does not select it for object keys) and not
  `Function.prototype.call` (the unchanged abstract operations use it).
  Expected after the change: every helper works and no throwing
  function runs. Plus
  one case: `/sentinel/.test("sentinel"); [].values().toArray();
  print(RegExp.lastMatch)` prints `sentinel` (today it prints a
  `GetIntrinsic` path fragment: change 2).
- [ ] **Step 3: Replace the machinery.** For each name, take exactly the
  value `GetIntrinsic` resolves today, at top level of the file that
  uses it: for a data property its value; for an accessor its getter
  (as `GetIntrinsic` does at 05:595, e.g. `Map.prototype.size`); for a
  derived intrinsic the same derivation `INTRINSICS` uses (e.g.
  `%ArrayIteratorPrototype%` from `getProto([][Symbol.iterator]())`,
  05:341). A `callBound('X.prototype.y')` becomes
  `callBindBasic([<that value>])` at top level; a non-prototype
  `callBound` gives the value itself, as `callBound` does (05:301-307).
  A name that may be absent in some build configuration keeps a guard
  that yields `undefined` as `allowMissing` does. Uses inside functions
  read the top-level vars. The rest of file 05 stays unchanged.
- [ ] **Step 4: Both tests pass on cmake-build-asan;
  `lit.sh cmake-build-asan test/hermes` passes.**
- [ ] **Step 5: Measure** boot instructions before and after:
  `perf stat -r 50 -e instructions:u <build>/bin/hvm boot.hbc`, where
  `boot.hbc` is boot-empty.js
  (benchmarks/bench-runner/resource/test-suites/micros/gaps/boot-empty.js)
  compiled by the same build's `hermesc -O -Xes6-block-scoping
  -emit-binary`; report both.
- [ ] **Step 6: Mutations, each must fail a named test:** read one moved
  intrinsic lazily again inside its function (its Step 2 case); capture
  `Map.prototype.size` with a plain property read (startup or Step 1
  fails); swap the definitions of two helpers inside one file so their
  install order changes (Step 1's key order).
- [ ] **Step 7: Commit.**

### Task 2: One random fill for the pointer-encryption keys

**Files:**
- Modify: `include/hermes/Support/OSCompat.h`,
  `lib/Support/OSCompatPosix.cpp`, `lib/Support/OSCompatWindows.cpp`,
  `lib/Support/OSCompatEmscripten.cpp`, `lib/VM/GCBase.cpp:66-73`,
  `unittests/Support/OSCompatTest.cpp`, a unittests/VMRuntime test for
  the keys (an existing GC test file or a new one added to the
  CMakeLists).

**Interfaces:**
- Produces: `void oscompat::fill_random(void *buf, size_t size);` and,
  for tests, `void oscompat::fill_random_fallback(void *buf, size_t
  size);` and `void oscompat::set_test_random_source(ssize_t (*read)(void
  *, size_t))` (null restores the OS source). `fill_random` fills all
  `size` bytes: on Linux and Android
  via the raw `getrandom` system call (`syscall(SYS_getrandom, ...)`,
  compiled only `#ifdef SYS_getrandom`, so it needs neither glibc 2.25
  nor Android API 28; retry on `EINTR`, advance on short reads); on
  Apple platforms `arc4random_buf`; on Windows and Emscripten, and for
  whatever bytes remain after a `getrandom` error (`ENOSYS` on old
  kernels or any other) or a read that returns 0, `fill_random_fallback`,
  which uses one `std::random_device` for the remaining bytes. The test
  source, when set, replaces the `getrandom` call on every platform and
  follows its contract (bytes read, or -1 with `errno`), so the dispatch,
  retry and remaining-offset logic is exercised everywhere.
  `std::random_device` failing is fatal, as today; there is no further
  fallback.

- [ ] **Step 1: Tests**, with a deterministic test source that returns
  a known byte sequence: (a) a full read fills an odd-sized, unaligned
  region exactly with the sequence, sentinels before and after intact;
  (b) short reads (the source returns 3 bytes per call) give the same
  result; (c) `EINTR` once, then data: the same result; (d) `ENOSYS` (or
  a 0-byte return) after 5 bytes: the first 5 bytes are the sequence,
  the rest is written by the fallback (it differs from the initial
  pattern over at least 16 bytes, so a false failure has probability
  2^-128), sentinels intact; (e) a 0-byte fill changes nothing. With the
  OS source: two 32-byte fills differ. Keys: with the test source set,
  a new runtime's every `pointerEncryptionKey_` equals the bytes of the
  sequence in order (a test-only accessor if none exists).
- [ ] **Step 2: Run; expected: fail to compile.**
- [ ] **Step 3: Implement**; `GCBase::GCBase` fills all
  `pointerEncryptionKey_` entries with one `fill_random` call.
- [ ] **Step 4: Tests pass; `lit.sh cmake-build-asan test/hermes`
  passes.**
- [ ] **Step 5: Measure** boot instructions and cycles as in Task 1
  Step 5; report.
- [ ] **Step 6: Mutations:** `fill_random` returns without writing
  (test (a)); it fills `size - 1` bytes (test (a), last byte); the
  short-read loop restarts at offset 0 (test (b)); the fallback starts at
  offset 0 instead of after the bytes read (test (d)); `GCBase` fills
  only the first key (the keys test).
- [ ] **Step 7: Commit.**

### Task 3: Computed-property cache allocated on first insert

**Files:**
- Modify: `include/hermes/VM/ComputedPropertyCache.h` (`Entry` :52-84,
  constructor :92, `lookup` :104-116, `table_` :192),
  `lib/VM/ComputedPropertyCache.cpp` (constructor :36-37, every writer:
  `prepareWay0` :39-57, `insertSlot`, `insertAdd`, `recordSlot`;
  `markWeakRoots` :113-133, `clear` :135-138), `include/hermes/VM/WeakRoot.h`
  and `include/hermes/VM/SymbolID.h` only to make the needed
  constructors `constexpr`, `unittests/VMRuntime/ComputedPropertyCacheTest.cpp`.

**Interfaces:**
- `Entry` gains a `constexpr` constructor that yields all-zero bits
  (null `clazz` and `resultClazz`, raw-0 `name`, zero fields), used only
  for the shared table; the normal constructor and `reset()` are
  unchanged.
- A namespace-scope `Entry kEmptyTable[kNumSets * kNumWays]` built with
  that constructor, constant-initialised: marked
  `[[clang::require_constant_initialization]]` where the compiler has it,
  not `const` (so it lands in .bss, not .rodata), never written.
- `table_` becomes `Entry *`, initialised to `kEmptyTable`; the first
  writer calls a private `ensureTable()` that allocates the real table
  (the existing `new Entry[...]()`); the destructor frees it unless it
  is the shared table. Copy and move construction and assignment are
  deleted. `markWeakRoots` and `clear` return early on the shared table.
  `lookup` is unchanged.
- Test-only: `bool hasTable() const` and a static
  `bool emptyTableIsPristine()` that checks every byte of the shared
  table is zero.

- [ ] **Step 1: Tests:** a fresh cache's lookups miss, `hasTable()` is
  false and the shared table is pristine; after one insert the entry is
  found, `hasTable()` is true and the shared table is still pristine;
  `markWeakRoots` and `clear` on a fresh cache keep it tableless and the
  shared table pristine; two runtimes on two threads each insert and
  look up concurrently, then both caches find their own entries and the
  shared table is pristine.
- [ ] **Step 2: Run; expected: fail (no hasTable).**
- [ ] **Step 3: Implement.** Confirm constant initialisation: no new
  global constructor for the table (`nm` shows no initializer function
  for it, or the attribute compiles), and `size` of the binary's .data
  and .rodata does not grow by the table's size.
- [ ] **Step 4: Tests pass; test/hermes/computed-property-cache*.js on
  cmake-build-asan, cmake-build-release-hv32 and cmake-build-boxed;
  `lit.sh cmake-build-asan test/hermes`.**
- [ ] **Step 5: Measure** boot page faults and instructions (`perf stat
  -r 100 -e page-faults,instructions:u`) as in Task 1 Step 5; report.
- [ ] **Step 6: Mutations:** a writer that skips `ensureTable()` (the
  insert test finds the shared table written); `clear()` without the
  early return (`reset()` writes `SymbolID{}`, nonzero: the pristine
  check fails). `markWeakRoots`'s early return only saves the walk of
  2048 null entries, which writes nothing; it has no mutation test.
- [ ] **Step 7: Commit.**

### Task 4: Gate and issues (controller)

- [ ] **Step 1: `check-hermes`** on cmake-build-asan,
  cmake-build-release, cmake-build-release-hv32, cmake-build-boxed.
- [ ] **Step 2: Boot** (base tree at the commit before Task 1): `perf
  stat -r 200 -e instructions:u,cycles,page-faults,task-clock` on `hvm
  boot.hbc`, each build with its own hermesc; report all four.
- [ ] **Step 3: Octane and React** (`gate.py -r 9`) within spread.
- [ ] **Step 4: Record** on dz 01a26bb9-495c; mark roadmap Task 17 done,
  noting the dropped init-lock item and why; commit.
