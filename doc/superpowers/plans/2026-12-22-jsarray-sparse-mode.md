# ArrayImpl Sparse Mode Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An `ArrayImpl` never owns an index-like named property: an
element that does not fit the dense storage switches the array, once, to a
storage that maps an index to attributes and a value, and dense arrays cost
exactly what they cost today.

**Architecture:** A new GC cell, `SparseArrayStorage`, holds parallel
trailing arrays of values, keys and attribute bytes, and a hash table. `ArrayImpl`'s
`indexedStorage_` points at either cell; a new class flag, `sparseIndexed`,
says which, for code outside `ArrayImpl`. Tasks 2 to 7 build every piece
that handles a sparse array (storage, conversion, the `ObjectVTable`
methods, define, `setLength`, enumeration, appends, the other readers and
writers) while nothing in JS can create one: their tests convert arrays
explicitly from C++. Task 8 then switches the three triggers from the
index-like named fallback to sparse mode, in one commit, so no
intermediate commit has a JS-reachable sparse array that some path cannot
handle, or an index-like named property that an assert forbids. Each dense
guard the design touches either stays the same instruction sequence or
absorbs the sparse test into a mask it already tests.

**Tech Stack:** C++17 (VM runtime), lit/FileCheck, GoogleTest, callgrind.

**Spec:** `doc/superpowers/specs/2026-12-19-jsarray-sparse-mode-design.md`.
Read it in full before any task; every task names the spec sections it
implements, and the spec, not this plan, is the authority on behavior. Line
numbers in both documents are at `5d302eccaadf`; once earlier tasks have
moved code, locate it by content.

## Global Constraints

- Base for every comparison: `5d302eccaadf`. The work sits on top of the spec
  commit in the worktree `/data/users/tmikov/jsarray-sparse` (bookmark
  `jsarray-sparse`). Never touch `/data/users/tmikov/fbsource`.
- No dense regression: Release callgrind totals on the benchmark set of
  Task 0, against the base builds, before a task is done. A slower
  benchmark is fixed, or reported with its numbers in the task's report.
  Only the additions listed in the spec's "Performance" table are allowed.
- GC safety: invoke the `gc-safe-coding` skill before writing VM code. No
  raw pointer or encoded `SmallHermesValue` is held across a call that can
  allocate; encodings happen before any `NoAllocScope`.
- Every new or changed declaration has a doc comment; 80 columns; 2-space
  indent; `arc lint` clean on touched files.
- Each test must be shown to fail by breaking the code it guards: the
  implementer mutates the code, runs the test, sees it fail, and restores.
  A mutation that would only make a test slow is run under `timeout 120`;
  a timeout counts as a failure.
- Build directories live outside the repository (below). Run lit with
  `-j16`. Never run `check-hermes` under `ulimit -s unlimited`.
- Commits name their files explicitly. Never commit the untracked files of
  other work in the worktree. Never land, push or submit.

Builds (`S=/data/users/tmikov/jsarray-sparse/xplat/static_h`; every
configure adds `-G Ninja -DCMAKE_C_COMPILER=/usr/local/bin/clang.par
-DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF
-DLIBREADLINE_FOUND=OFF`; dirs under `/data/users/tmikov/scratch/`):

| name | dir | source | config | use |
|---|---|---|---|---|
| `$B` | `jsarray-sparse-asan` | worktree | Debug, ASan | tests |
| `$B2` | `jsarray-sparse-asan-mi` | worktree | Debug, ASan, `HERMES_ENABLE_DEBUGGER`, `HERMES_MEMORY_INSTRUMENTATION`, `HERMESVM_ALLOW_JIT=2`, `JSI_UNSTABLE` | tests |
| `$BH` | `jsarray-sparse-hv32san` | worktree | Debug, ASan, `-O1`, `HERMESVM_HEAP_HV_MODE=HEAP_HV_PREFER32`, `HERMESVM_SANITIZE_HANDLES=ON` (Hades) | tests |
| `$R2` | `jsarray-sparse-rel2` | worktree | Release, `HERMES_ENABLE_DEBUGGER`, `HERMES_MEMORY_INSTRUMENTATION`, `HERMESVM_ALLOW_JIT=2`, `JSI_UNSTABLE` | tests (the spec's Release run), JIT benchmarks |
| `$RB2` | `jsarray-sparse-rel2-base` | base worktree | as `$R2` | JIT benchmark base |
| `$R` | `jsarray-sparse-rel` | worktree | Release | benchmarks, codegen |
| `$RB` | `jsarray-sparse-rel-base` | base worktree | Release | benchmark base |

The base worktree is `/data/users/tmikov/jsarray-perf-base`, at
`5d302eccaadf`.

Commands:
- Lit on some tests, without the Node-API suite (build
  `hermes hermesc shermes-dep FileCheck` and the unit test binaries first):
  `CMD=$(sed -n '/^build CMakeFiles\/check-hermes /{n;s/^  COMMAND = //p}' $B/build.ninja); bash -c "${CMD% $S/test $S/unittests} -j16 <test files>"`.
  Full suite: `LIT_OPTS=-j16 ninja -C $B check-hermes` (also runs the
  Node-API suite).
- VM unit tests: `ninja -C $B HermesVMRuntimeTests && $B/unittests/VMRuntime/HermesVMRuntimeTests --gtest_filter='<pattern>'`;
  API tests: `APITests` in `$B/unittests/API/`.
- Performance: `/data/users/tmikov/scratch/jsarray-perf/sparse-perf.sh`
  (Task 0).

## Review Focus

The inputs most likely to break that no single trigger test covers; each
line's test lives in the named task:

1. Keys at the top of the index range: on an array that already has a dense
   element, `a[4294967294] = 1` (T1 at the last index), then
   `Object.keys(a)`, `a.length` and `a.length = 0` (Task 4 from C++, Task 8
   from JS).
2. Array builtins on a sparse array through their generic paths: `push`,
   `pop`, `shift` (small length), `splice`, `reverse`, `sort`, `indexOf`,
   `lastIndexOf`, `includes`, `join`, `fill`, `copyWithin`, `flat`, with an
   accessor element counted where the builtin reads it (Task 9).
3. Iteration that reads elements through `at()` with a generic fallback:
   `for-of`, spread, `Array.from` and destructuring over a sparse array
   with holes and an accessor element (Task 9).
4. Freeze and seal of a sparse array, then `push` (TypeError), a length
   write (fails), `Object.isFrozen` and `Object.isSealed` (Task 8).
5. Delete and re-add of the same index in sparse mode (erase, then insert
   into the freed position), and a sparse array wrapped in a `Proxy` with
   `Reflect.ownKeys` and `Object.getOwnPropertyDescriptors` (Task 8).

---

### Task 0: Builds and benchmarks

**Files:** none in the repository. Creates the builds above,
`/data/users/tmikov/scratch/jsarray-perf/sparse-perf.sh`, benchmarks
`sp_*.js` next to the existing 133 benchmarks there, and
`sparse-baseline.md`.

- [ ] **Step 1:** `/data/users/tmikov/scratch/jsarray-perf/sparse-builds.sh`
  (already started) moves the base worktree to `5d302eccaadf` and builds
  `$RB`, `$R`, `$BH`, reconfigures `$B2` with `-DJSI_UNSTABLE=ON` and builds
  the debug trees. Add `$R2` and `$RB2` (`hermes hermesvm shermes-dep`, and
  for `$R2` also `hermesc FileCheck HermesVMRuntimeTests APITests`). Check
  `$B2`'s `APITests --gtest_list_tests` lists `HermesSerializationTest`.
- [ ] **Step 2: Benchmarks.** One `sp_*.js` per path, each ~50M
  instructions and printing a checksum: dense numeric get of a present
  element, a hole, past the end, and on an empty array; put of a present
  element; `in` of present and absent; `delete` of present and absent
  (and re-add); `Object.getOwnPropertyDescriptor` of present and absent;
  put on a frozen dense array; append by assignment (`a[a.length] = x`) in
  long runs (mostly within capacity) and in runs of six on fresh arrays
  (each run grows twice); the same two by `Object.defineProperty` with
  default attributes; `Array.from` and `map`; redefine an existing element
  with the same attributes; `a.length = 0` and refill; shrink a large
  array one by one; `Object.keys`, `Object.getOwnPropertyNames`, `for-in`
  and spread of a small array and of an empty array; `{...array}` (the
  indexed copy loop of `copyDataProperties`), `{...obj}` and
  `const {a, ...r} = obj`; `join`, `indexOf`, `concat`, `slice`;
  `JSON.stringify` of a small array with holes. (28 exist already:
  `ls /data/users/tmikov/scratch/jsarray-perf/sp_*.js`; add the missing
  ones.)
- [ ] **Step 3: The harness.** `sparse-perf.sh [names]` rebuilds `$R` and
  `$R2`, then for each benchmark runs, under
  `valgrind --tool=callgrind`, three modes against their bases: the
  interpreter (`$RB`/`$R` `hermes -O`), the JIT (`$RB2`/`$R2`
  `hermes -O -Xjit=force`), and Static Hermes (a binary compiled with
  `$RB`/`$R` `shermes -O -o`, run with that build's `lib/libhermesvm.so`;
  only for the `sp_get_*`, `sp_put_*` and `sp_append_*` benchmarks). It
  checks equal output and prints `benchmark mode base tip delta %` sorted
  by delta. Base results are cached under a key that hashes the base
  binary, the benchmark file and the command line, so a stale result
  cannot be reused; for Static Hermes the key also hashes the
  `libhermesvm.so` and console library the binary loads.
- [ ] **Step 4: Benchmark-to-path map.** In `sparse-baseline.md`, one line
  per row of the spec's "Performance" table naming its benchmarks and
  modes. For the JIT mode, confirm with `-Xdump-jitcode=3` that the
  benchmark's loop function compiled and emitted the inline load or store
  tier the row names (the `// Inline fast array store` and load comments); for the append benchmarks, confirm
  from callgrind's per-function call counts that the long runs reach the
  storage's within-capacity path (few `ArrayStorageBase::reallocateToLarger`
  calls) and the runs of six reach `reallocateToLarger` once per run. For
  the JSI push row, a small C++ driver in the scratch directory (built
  against each Release build's `lib/libhermesvm.so`, which includes the
  JSI implementation, and the API headers; the cache key hashes that
  library too) creates
  a runtime and an array and calls `jsi::Array::push` in a loop; the
  harness runs it under callgrind for both builds.
- [ ] **Step 5:** Run the harness at the base (the tip equals the base now):
  every delta is 0. Record the table in `sparse-baseline.md`.

### Task 1: Native named access with an index name (prerequisite)

Spec: "Prerequisites", second part. **This task is its own commit and
stays its own commit when the work is squashed** (an independent bug fix).

**Files:**
- Modify: `include/hermes/VM/JSObject.h`, `lib/VM/JSObject.cpp`
  (`hasNamedOrIndexed`, new `deleteNamedOrIndexed`),
  `API/hermes/hermes.cpp` (`deleteProperty(const jsi::Object &, const
  jsi::PropNameID &)`)
- Test: `unittests/API/APITest.cpp`
- Close: `dz/issues/01a29aba-ea4d-716c-b135-574c4656cf49.md`

**Interfaces:**
- Produces: `static CallResult<bool> JSObject::deleteNamedOrIndexed(Handle<JSObject> selfHandle, Runtime &runtime, SymbolID name, PropOpFlags opFlags = PropOpFlags());`
  (an index name on an object with indexed storage goes to
  `deleteComputed` with the index as a number; otherwise `deleteNamed`).

- [ ] **Step 1: Failing tests** in `APITest.cpp` on the native-only fixture
  `HermesRuntimeTestMethodsTest` (`APITest.cpp:553`; the parameterized
  `HermesRuntimeTest` includes `HermesSandboxRuntime`, whose delete and has
  do not reach this code): `HasPropertyPropNameIDSeesPrototypeElement`
  (`eval("Array.prototype[0] = 10; var a = [, 20];")`, expect
  `a.hasProperty(*rt, PropNameID::forAscii(*rt, "0"))`, then
  `eval("delete Array.prototype[0]")`);
  `DeletePropertyPropNameIDDeletesElement` (`var a = [10, 20, 30]`,
  `a.deleteProperty(*rt, PropNameID::forAscii(*rt, "1"))`, expect
  `eval("1 in a")` false and `a.length` 3); and the same two calls with
  the name `"foo"` on an array that has a named property `foo` (unchanged
  behavior).
- [ ] **Step 2:** Build `APITests` in `$B`, run
  `--gtest_filter='HermesRuntimeTestMethodsTest.*PropNameID*'`: the two new
  tests fail, the `"foo"` ones pass.
- [ ] **Step 3:** Implement: in `hasNamedOrIndexed`, an index name on an
  object with indexed storage returns `hasComputed` with the index as a
  number; add `deleteNamedOrIndexed`; JSI `deleteProperty(PropNameID)`
  calls it. Objects without indexed storage and non-index names keep
  today's path (`symbolToArrayIndex` stays behind the class's
  `indexedStorage` test).
- [ ] **Step 4:** Tests pass; full `check-hermes` in `$B`; `sparse-perf.sh`
  (no change expected).
- [ ] **Step 5:** `dz close 01a29aba --as fixed -m -` (name the fix), and
  commit `[SH]: Send index names in native has and delete to the computed
  path` with the three sources, the test and the dz file.

### Task 2: The `sparseIndexed` class flag and predicates

Spec: "The class flag", "Predicates for generic code", "Array builtins"
(template and `checkAndCacheProtoForFastPath` bail). The flag is never set
yet.

**Files:**
- Modify: `include/hermes/VM/HiddenClass.h` (`sparseIndexed` right after
  `frozen`, `unusedPadding` removed, `bool isSparseIndexed() const`),
  `include/hermes/VM/JSObject.h` (`hasFastIndexProperties`, new
  `bool indexedStorageIsAuthoritative(PointerBase &pb) const`),
  `lib/VM/JSObject.cpp` (the two call sites the spec lists),
  `lib/VM/JSLib/Array.cpp`, `lib/VM/JIT/RuntimeOffsets.h`, both
  `lib/VM/JIT/*/JitEmitter-property.cpp` (constants `0x10C4`/`0x1000` since Task 4's fix moved `noExtend` after `sparseIndexed`; first `0x1184`/`0x1000`),
  and every JIT lit test that spells out a `ClassFlags` mask or value
  (grep `0x884\b`, `0x800\b` under `test/jit`; at least
  `test/jit/x86-64/putbyval-inline-emitted.js` and
  `test/jit/putbyval-inline-emitted-arm64.js`, store and typed-array tiers)

**Interfaces:**
- Produces: `ClassFlags::sparseIndexed`, `HiddenClass::isSparseIndexed()`,
  `JSObject::indexedStorageIsAuthoritative(PointerBase&)`.

- [ ] **Step 1:** Implement. `hasFastIndexProperties` and
  `indexedStorageIsAuthoritative` read the flags word once and test it
  with one mask (written on `getFlags()._flags`).
- [ ] **Step 2:** `test/jit` and the full suite pass in `$B2` and `$R2`
  (JIT on); edit the arm64 emission tests by hand.
- [ ] **Step 3: Codegen.** From `$R` and `$RB`, `objdump -d
  --no-show-raw-insn` the guards in `JSObject::putComputedWithReceiver_RJS`
  (the numeric fast path), `JSObject::getOwnComputedPrimitiveDescriptor`
  (into which `getOwnComputedPrimitiveDescriptorFastIndex` is inlined),
  `JSObject::deleteComputed` and `arrayFastPathCheck`
  (`hermes::vm::arrayFastPathCheck`): the same instruction count; record
  the snippets in the report.
- [ ] **Step 4:** `sparse-perf.sh` on everything: no slower benchmark.
- [ ] **Step 5:** Commit `[SH] sparse: Add the sparseIndexed class flag`.

### Task 3: `SparseArrayStorage`

Spec: "Representation" ("SparseArrayStorage", "Operations").

**Files:**
- Create: `include/hermes/VM/SparseArrayStorage.h`, `lib/VM/SparseArrayStorage.cpp`
- Modify: `include/hermes/VM/CellKinds.def` (`CELL_KIND(SparseArrayStorage)`
  after `ArrayStorageSmall`), `include/hermes/VM/HermesValueTraits.h`,
  `lib/VM/CMakeLists.txt`, `unittests/VMRuntime/CMakeLists.txt`. (The plan was to
  renumber the kinds in 15 JIT lit tests. Instead, `JSCallSite` moved, so that
  `Arguments` to `FastArray` keep their numbers.)
- Test: `unittests/VMRuntime/SparseArrayStorageTest.cpp`

**Interfaces** (namespace `hermes::vm`):
- Produces:
  - `struct SparseEntryFlags` — one byte: `enumerable`, `writable`,
    `configurable`, `accessor`; `static SparseEntryFlags defaults()` (E|W|C
    data); `static SparseEntryFlags fromPropertyFlags(PropertyFlags)`;
    `PropertyFlags toPropertyFlags() const`.
  - `class SparseArrayStorage final : public VariableSizeRuntimeCell, private llvh::TrailingObjects<SparseArrayStorage, GCSmallHermesValueInLargeObj, uint32_t, SparseEntryFlags>`;
    `using size_type = uint32_t;`, `static const VTable vt;`,
    `static constexpr CellKind getCellKind()`, `static bool classof(const GCCell *)`.
  - `static constexpr size_type maxCapacity();` (largest capacity whose
    `heapAlignSize(allocationSize(capacity))` fits in `uint32_t`, computed
    in 64 bits).
  - `static CallResult<PseudoHandle<SparseArrayStorage>> create(Runtime &runtime, size_type capacity);`
    (its own `throwAllocationFailure`, since `ArrayStorageBase`'s is
    private; `CanBeLarge::Yes, MayFail::Yes`).
  - `size_type size() const; size_type numElements() const; size_type capacity() const;`
    `bool isDeleted(size_type pos) const; uint32_t key(size_type pos) const; SparseEntryFlags flags(size_type pos) const; SmallHermesValue value(size_type pos) const;`
  - `OptValue<size_type> find(uint32_t key) const;` and
    `std::vector<uint32_t> sortedKeys(bool onlyEnumerable) const;`
  - `void setValue(size_type pos, SmallHermesValue v, GC &gc);`
    `void setFlags(size_type pos, SparseEntryFlags f);`
  - `void insertWithinCapacity(uint32_t key, SparseEntryFlags f, SmallHermesValue v, GC &gc);`
    (pre: no element with the key, room for an entry or a deleted one with
    the key, `v` encoded); `void erase(size_type pos, GC &gc);`
  - `void initCopyOf(const SparseArrayStorage *src, GC &gc);` (the elements,
    into an empty cell with capacity at least `src->numElements()`; the
    no-alloc half of the spec's growth).
  - `void SparseArrayStorageBuildMeta(const GCCell *, Metadata::Builder &)`:
    one `addArray` over the values and `size_`.
  - Not here: the spec's `grow` and `reserve`, which publish into the
    owning array; Task 4 adds them with the spec's signatures.

- [ ] **Step 1: Tests** (`RuntimeTestFixture`, plus a Handle-SAN rate-1.0
  fixture modeled on `ComputedPropertyCacheTest.cpp:25-42`): create, size,
  capacity; inserts in and out of order with every `key`/`flags`/`value`
  checked; `find` on hits and misses in full storages of every small
  capacity; erase (every remaining element checked) and insert the same key
  again; random changes against a `std::map`; `initCopyOf` of a storage with
  deleted entries; young-object values that survive `runtime.collect` and, in the
  rate-1.0 fixture, an allocation after each mutation; `create` above
  `maxCapacity()` throws `RangeError`.
- [ ] **Step 2:** Run in `$B`: they fail (the cell does not exist).
- [ ] **Step 3:** Implement the cell, register it.
- [ ] **Step 4:** Tests pass in `$B` and `$BH`; the JIT tests pass in `$B2`;
  full `check-hermes` in `$B`. Mutations (deterministic ones; the snapshot
  barriers have no deterministic test): drop the test for a deleted entry in
  `find`, the search in `insertWithinCapacity`, the probing for a free slot,
  the clearing of the value in `erase`, the sort in `sortedKeys`.
- [ ] **Step 5:** `sparse-perf.sh` (no change: the cell is unused). Commit
  `[SH] sparse: Add SparseArrayStorage`.

### Task 4: Sparse representation in `ArrayImpl`

Spec: "The indexedStorage_ field", "The class flag" (the `updateClassFlags`
dictionary branch), "Invariants" (INV-1, INV-2, INV-4, INV-5), "Entering
sparse mode" (`convertToSparse`, not the triggers), "Operations" (`grow`,
`reserve`), "ObjectVTable methods in sparse mode", "Commit order" (the
store order below `length`), "Enumeration", "JSArray::setLength", "Other
users of ArrayImpl internals" (census, snapshot edges), "Tests" item 12
(first and third bullets). Nothing in JS can make an array sparse yet;
tests convert with `convertToSparse` from C++.

**Files:**
- Modify: `include/hermes/VM/JSArray.h`, `lib/VM/JSArray.cpp`,
  `lib/VM/SparseArrayStorage.cpp` (`grow`, `reserve`),
  `include/hermes/VM/HiddenClass.h`, `lib/VM/HiddenClass.cpp`,
  `include/hermes/VM/JSObject.h` (`updateClass` to protected; the
  `forEachOwnPropertyWhile` loops; `sparseArrayIndices`' declaration),
  `lib/VM/JSObject.cpp` (`getOwnPropertyKeys`' loops and capacity
  estimate), `lib/VM/JSLib/HermesInternal.cpp` and
  `include/hermes/VM/NativeFunctions.def` (`isSparseArray`),
  `lib/VM/Runtime.cpp` (census)
- Test: `unittests/VMRuntime/ArrayTest.cpp`,
  `unittests/VMRuntime/SparseArrayStorageTest.cpp`

**Interfaces:**
- Consumes: Tasks 2 and 3.
- Produces:
  - `GCPointer<GCCell> ArrayImpl::indexedStorage_`;
    `StorageType *getIndexedStorageNullable/Unsafe(PointerBase&) const` (assert dense);
    `SparseArrayStorage *getSparseStorageUnsafe(PointerBase&) const` (assert sparse);
    `void setIndexedStorage(PointerBase&, GCCell *, GC&)`;
    `bool isSparse(PointerBase&) const`.
  - `SmallHermesValue ArrayImpl::getOwnDataElement(PointerBase &pb, uint32_t index) const`.
  - `static ExecutionStatus SparseArrayStorage::grow(MutableHandle<SparseArrayStorage> &self, Runtime &runtime, Handle<ArrayImpl> owner);`
    and `reserve` with the same parameters and the key.
  - `static ExecutionStatus ArrayImpl::convertToSparse(Handle<ArrayImpl> self, Runtime &runtime, uint32_t extra);`
  - `static ExecutionStatus ArrayImpl::putOwnIndexedEntry(Handle<ArrayImpl> self, Runtime &runtime, uint32_t index, PropertyFlags flags, Handle<> value);`
  - `std::vector<uint32_t> sparseArrayIndices(JSObject *self, PointerBase &pb, bool onlyEnumerable);`
  - `HermesInternal.isSparseArray(x)`, under `enableHermesInternalTestMethods`.

- [ ] **Step 1: Tests** in `ArrayTest.cpp`, each on a dense array with
  holes, an element at 0 and one at 1000, converted with
  `convertToSparse`: `isSparse()`, `isSparseIndexed()`,
  `getBeginIndex() == getElemCount() == 0`, no `hasIndexLikeProperties`;
  through the `JSObject` API: get of present and absent indices, put to an
  existing and a new index, `deleteComputed` of a configurable entry,
  descriptor flags of an entry under a sealed and a frozen class;
  `JSObject::setOwnIndexed` called directly returns `false` for an entry
  whose effective `writable` is 0 and for an accessor entry (the JS puts
  are rejected earlier, by the descriptor);
  `putOwnIndexedEntry` with an accessor sets `mayHaveAccessor` and
  `getComputed_RJS` calls the getter; `checkAllOwnIndexed` both ways;
  `JSArray::setLength` shrinking past a non-configurable entry stops there;
  `getOwnPropertyKeys` returns the keys ascending and `length`; with entries
  at 0 and `1 << 24`, the result's storage capacity
  (`getIndexedStorageUnsafe(result)->capacity()`) is at most 8 (the old
  estimate, from the range width, would ask for 2^24); with entries at 0
  and 4294967294 (the array seeded with a dense element first) the keys
  are exactly those two (Review Focus line 1);
  `JSObject::forEachOwnPropertyWhile` called directly on the latter array
  with a counting callback visits exactly the two indices; conversion of arrays with a cacheable and a
  non-cacheable dictionary class keeps their named properties.
  `SparseArrayStorageTest.cpp`: the spec's test 12 first bullet (fill to
  capacity with young objects, insert `0.1` through `putOwnIndexedEntry`,
  `$BH` rate 1.0) and third bullet (grow a rooted sparse array across the
  normal maximum cell size with young referents, collect, check).
- [ ] **Step 2:** Run: they fail (no sparse mode).
- [ ] **Step 3: Implement**, per the spec: field and accessors (the only
  `getIndexedStorageNullable/Unsafe` callers that can see a sparse array
  are `JSArray::setLength` and concat's helpers; the rest assert);
  `updateClassFlags`' dictionary branch; `updateClass` protected;
  `convertToSparse`; INV-1's creation asserts; `grow`/`reserve`; the vtable
  methods with the sparse branch on the dense miss path (`getOwnIndexed`
  inlines the range test), effective flags, `getOwnIndexedRange` testing
  the mode only when `elemCount_` is 0; `_setOwnIndexedImpl` with today's
  `frozen` and range tests first, and after a miss the test for a sparse
  array, whose out-of-line branch updates or inserts with default flags in
  the store order of "Commit order"; `putOwnIndexedEntry`;
  `setLength`'s sparse shrink before the dense range code, its first test
  one mask test of `sealed | frozen | sparseIndexed`; the two enumeration
  loops and the capacity estimate; `isSparseArray`; census; snapshot edges.
- [ ] **Step 4:** Tests pass in `$B`, `$B2`, `$BH`; full `check-hermes` in
  `$B`, `$B2`, `$BH`, `$R2` (no JS-visible change). Mutations: the dense
  answer on each vtable method's sparse path; effective flags ignoring the
  class; the value encoded inside the `NoAllocScope` (`$BH` or ASan must
  fail); the capacity estimate from the range width (the `1 << 24`
  capacity check must fail); each sparse loop stepping by one (the
  4294967294 `getOwnPropertyKeys` test, and the `forEachOwnPropertyWhile`
  test, must time out).
- [ ] **Step 5: Performance.** Codegen of `_setOwnIndexedImpl`'s first guard
  and the `setLength` shrink guard (`$R` vs `$RB`, x86-64): one `test` each.
  `sparse-perf.sh`: unchanged except the absent-element, empty-range and
  per-call rows the spec allows. Commit
  `[SH] sparse: Add the sparse representation to ArrayImpl`.

### Task 5: Define on sparse arrays

Spec: "Define" (the existing-element branch, and the new-element branch
below `length` and on `Arguments`), the `InternalForce` asserts. Triggers
stay off: on a dense array, a change of attributes still takes today's
named path until Task 8, and this task's branches apply when the receiver
is already sparse.

**Files:**
- Modify: `lib/VM/JSObject.cpp` (`defineOwnComputedPrimitive`)
- Test: `unittests/VMRuntime/ArrayTest.cpp`

- [ ] **Step 1: Tests** on converted arrays, through
  `JSObject::defineOwnComputedPrimitive`: the spec's test 3 define items
  (`{get: sameGetter}` on an accessor with a setter keeps the setter; with
  unchanged attributes, `{value: 5}` on a configurable non-writable entry
  and `{get: newGetter}` on a configurable accessor succeed; accessor to
  data with `{writable: true}` gives `undefined`; `{enumerable: false}` on
  an accessor keeps both callables); a change of attributes on an entry;
  a new entry with other attributes below `length`; the same on an
  `Arguments` object converted with `convertToSparse`.
- [ ] **Step 2:** Run: they fail (the named conversion runs on a sparse
  array).
- [ ] **Step 3: Implement** the branches as "Define" specifies, for a
  receiver that is sparse (Task 8 extends them to dense receivers), and the
  `InternalForce` asserts.
- [ ] **Step 4:** Tests pass in `$B`, `$BH`; full `check-hermes` in `$B`.
  Mutations: store the supplied payload on `done`; drop the
  `putOwnIndexedEntry` fallback after a refused `setOwnIndexed`.
- [ ] **Step 5:** `sparse-perf.sh`: the redefinition benchmark unchanged.
  Commit `[SH] sparse: Define elements of sparse arrays`.

### Task 6: New elements at or above `length`

Spec: "Commit order" (`putNewElementAndLength`), "Tests" items 12 (second
bullet) and 14 (the at-or-above-`length` growth case on a dense array).

**Files:**
- Modify: `include/hermes/VM/JSArray.h`, `lib/VM/JSArray.cpp`,
  `lib/VM/JSObject.cpp` (`putComputed`'s new-index path and define's
  new-element path at or above `length` call it)
- Test: `unittests/VMRuntime/ArrayTest.cpp`,
  `unittests/VMRuntime/SparseArrayStorageTest.cpp`

**Interfaces:**
- Produces:
  - `static CallResult<bool> ArrayImpl::reserveIndex(Handle<ArrayImpl> self, Runtime &runtime, uint32_t index, PropertyFlags flags);`
    — makes every fallible allocation for storing `index` with `flags`,
    and nothing JS can observe; returns `false`, having changed nothing,
    when the store needs sparse mode on a dense array. Sparse array: set
    `mayHaveAccessor` if `flags.accessor` and the class lacks it (after
    any conversion and before growth, as "Commit order" step 2 orders it),
    then `SparseArrayStorage::reserve`; `true`. Dense array: `false` if
    `flags` are not `E|W|C` data (T3); otherwise the same ordered decision
    as `_setOwnIndexedImpl` (`lib/VM/JSArray.cpp:197-319`): the index in
    `[beginIndex_, endIndex)`, nothing; no storage yet, allocate it; the
    index past the end but within the storage's capacity, extend the range
    (even when far, as today); an empty allocated range, re-base it at
    `index` (any index, as today); more than `1 << 20` past the end (T1),
    `false`; otherwise grow the range to `index + 1` (holes only).
    `index < beginIndex_` cannot occur at or above `length` (a shrink below
    `beginIndex_` drops the storage) and is asserted. Until Task 8 a caller
    that gets `false` takes today's path; Task 8 makes it call
    `convertToSparse(self, runtime, 1)` and `reserveIndex` again.
  - `static CallResult<bool> JSArray::putNewElementAndLength(Handle<JSArray> self, Runtime &runtime, uint32_t index, PropertyFlags flags, Handle<> value);`
    — steps 1 to 5 of "Commit order": `reserveIndex`, then the length
    encoded and stored, then the value encoded and stored in one
    `NoAllocScope` (dense: in place; sparse: appended, with `flags`).
    Returns `false`, before writing anything, when `reserveIndex` returns
    `false`; the caller then takes today's path. Task 8 replaces that
    return: on `false` it calls `convertToSparse(self, runtime, 1)` and
    `reserveIndex` again (which then returns `true`), still before the
    length is written, and the function no longer returns `false`.

- [ ] **Step 1: Tests.** The spec's test 14 dense case: through
  `putComputed`, an element at or above the `length` of a large dense
  array whose storage must reallocate, where the reallocation does not
  fit, throws `RangeError` and leaves `length`, every element and the
  requested index unchanged. Pin the geometry: a fixed heap
  (`TestGCConfigFixedSize`, sanitize rate 0, skipped under Handle-SAN as
  `GCBasicsTest.cpp:716-718` is), a dense array of `N` elements, and
  assert from the `RangeError` message (`Requested elements = <n>`) that
  the failing allocation is the reallocation; choose `N` and the heap
  size by experiment and record them in a comment. The spec's test 12
  second bullet on a dense array and on a converted sparse array (`$BH`,
  rate 1.0). A define at or above `length` on a converted sparse array
  appends with its flags; the first accessor defined at or above `length`
  on a converted array whose class lacks `mayHaveAccessor` sets the flag
  (checked on the class) and the descriptor is the accessor (INV-5).
- [ ] **Step 2:** Run: the failure test fails (today `length` is written
  first).
- [ ] **Step 3: Implement** `reserveIndex`, `putNewElementAndLength` and the
  two callers (each keeps its current error message when `length` is not
  writable; on `false` each keeps today's path until Task 8).
- [ ] **Step 4:** Tests pass in `$B`, `$BH`; full `check-hermes` in `$B`,
  `$R2`. Mutations: store `length` before `reserveIndex`; encode the value
  before the length store (the `$BH` test must fail).
- [ ] **Step 5: Performance.** The append benchmarks, by assignment and by
  define, long runs and runs of six, in every mode: equal or faster.
  Commit `[SH] sparse: Reserve before writing length when appending`.

### Task 7: Other writers and readers

Spec: "Other writers of index-like names", "Other users of ArrayImpl
internals" (transfer list).

**Files:**
- Modify: `lib/VM/JSLib/HermesBuiltin.cpp` (`copyDataProperties`: the target
  guard as one class-flags mask test; the own-only exclusion lookup in the
  named callback; `TypeError` when a definition returns false, on both
  paths, with one "returned true" comparison per definition on the fast
  path), `API/napi/hermes_napi_object.cpp` (`napi_define_properties`: an
  index name on an `ArrayImpl` goes through `defineOwnComputedPrimitive`),
  `lib/VM/SerializedValue.cpp` (`getOwnDataElement`)
- Create: `test/napi/define_properties_addon/define_properties.c`,
  `test/napi/define-properties-napi.js`
- Modify: `unittests/napi/CMakeLists.txt`, `CMakeLists.txt` (the addon in
  the `HERMES_TEST_DEPS` list)
- Test: `test/hermes/copy-data-properties-targets.js` (new),
  `unittests/VMRuntime/ArrayTest.cpp` (transfer list)

- [ ] **Step 1: Tests.** `copy-data-properties-targets.js` (RUN lines as
  `test/hermes/copyDataProperties.js:8-9`): `copyDataProperties([], {"0":
  7})` gives element 0 and `length` 1; a non-extensible array target
  throws `TypeError`; an `excludedItems` object whose prototype is a proxy
  with a `has` trap that deletes source properties: the trap is not
  called. The Node-API addon (skeleton of `test/napi/test_addon/binding.c`;
  one export calls `napi_define_properties` on its argument with
  `utf8name = "0"`, `napi_default`, value 7; a second uses a `Symbol("0")`
  name) and `define-properties-napi.js` (`REQUIRES: napi`,
  `UNSUPPORTED: windows`, RUN through `sed` and `%hermes` as
  `text-encoder-napi.js:13` does): on an empty array the element and its
  descriptor exist and `length` is 1; on an `Arguments` object without an
  own `"0"`, `length` is unchanged; the symbol is a symbol property.
  `ArrayTest.cpp`: `serializeWithTransfer_RJS` with a transfer list
  `[buffer]` converted to sparse (plus a non-default entry at 1, then
  `length` 1) transfers the buffer (`JSI_UNSTABLE` is not needed at this
  level; if the function is compiled only with it, run the test in `$B2`).
- [ ] **Step 2:** Run: each fails (the Node-API test with the slow-debug
  assert in `$B`; the transfer list with "non-transferable value").
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** Tests pass (`ninja -C $B napi_define_properties_addon`
  first); full `check-hermes` in `$B` (this one includes the Node-API
  suite). Mutations: restore `hasNamedOrIndexed` in the exclusion check;
  read the transfer list with `at()`; drop the definition-result test.
- [ ] **Step 5:** `sparse-perf.sh`: the object spread and rest benchmarks
  pay at most the per-call guard. Commit
  `[SH] sparse: Route the other index writers to the indexed path`.

### Task 8: Activation

Spec: "Entering sparse mode" (T1, T2, T3), "Define" (dense receivers),
"Commit order" (conversion inside `putNewElementAndLength`), INV-3's
`addOwnPropertyImpl` assert,
"JSArray::setLength" (the index-like branch becomes an assert), "Input
classes", "Tests" items 1, 2, 3 (JS-level, except builtins), 4, 5 and 10
(the sparse checks), 6, 9 (sparse part), 11, 14 (the sparse cases), 15;
Review Focus lines 1 (from JS), 4 and 5.

**Files:**
- Modify: `lib/VM/JSArray.cpp` (T1 in `_setOwnIndexedImpl`;
  `putNewElementAndLength` converting on `false` from `reserveIndex`;
  `setLength`'s index-like branch becomes an assert;
  `clearElementIgnoringSeal` removed with its declaration),
  `lib/VM/JSObject.cpp` (T2 and T3 for dense receivers at every index, the
  `addOwnPropertyImpl` assert),
  `unittests/VMRuntime/HeapSnapshotTest.cpp` (three tests, spec test 15)
- Test: `test/hermes/array-sparse.js`, `test/hermes/array-sparse-define.js`,
  `test/hermes/array-sparse-keys.js` (new; RUN lines
  `%hermes -O -Xhermes-internal-test-methods %s` and
  `%shermes -exec %s -Wx,-Xhermes-internal-test-methods`, piped to
  `%FileCheck --match-full-lines %s`), `test/napi/define-properties-napi.js`
  and `test/hermes/copy-data-properties-targets.js` (the `isSparseArray`
  checks), `unittests/VMRuntime/ArrayTest.cpp`,
  `unittests/API/APITest.cpp` (spec test 9's sparse part on
  `HermesRuntimeTestMethodsTest`; spec test 10 in `HermesSerializationTest`,
  whose runtimes have test methods, `APITestFactory.cpp:18-32`)

- [ ] **Step 1: Tests.** `array-sparse.js`: spec test 2 (T1 right and left,
  T2, T3, each with `isSparseArray`, values, `length`, descriptor); test 3's
  operations other than define, enumeration and builtins (getter counted,
  setter, non-writable put sloppy and strict, frozen sparse data put,
  frozen sparse accessor put calling the setter, frozen dense
  numeric-fast-path put, non-configurable delete, `in`,
  `JSON.stringify`); test 6's line; Review Focus line 5. `array-sparse-define.js`:
  test 1 with its negative controls; test 3's define items and `length`
  truncation (sloppy and strict) and `preventExtensions` + `isSealed`; test
  4; Review Focus line 4. `array-sparse-keys.js`: `Object.keys`,
  `getOwnPropertyNames`, `Reflect.ownKeys` with a symbol and a named
  property, `for-in`, `Object.entries`, the `Proxy` of Review Focus line 5,
  and Review Focus line 1 from JS. `ArrayTest.cpp`: spec test 11 (T1, T2,
  T3 through the `JSObject` API) and spec test 14's sparse cases (T1
  conversion at or above `length`, growth of a full sparse array at or
  above `length`, a below-`length` define with other attributes (T3), a
  far write to a large `Arguments` object (T1)), each with the geometry
  pinned as in Task 6, the requested index absent, and `isSparse()` and the
  class's `isSparseIndexed()` false after a failed conversion. Controls
  that must stay dense (`isSparseArray` false): a far write within the
  retained capacity of a large array shrunk to length 1, and a far write
  to an allocated empty range (`a.push(1); a.pop()` first). API tests: spec tests 9 (sparse part)
  and 10. Heap snapshot: spec test 15 (`$B2`).
- [ ] **Step 2:** Run: they fail (the triggers still take the named path).
- [ ] **Step 3: Implement** the triggers, the dense-receiver define
  branches, the asserts, the `setLength` assert, and the removal.
- [ ] **Step 4:** Tests pass in `$B`, `$B2`, `$BH`, `$R2`; full
  `check-hermes` in all four. Mutations: T1 keeps the named fallback (the
  representation checks fail); `reserveIndex` skips its T3 rejection on a
  dense array and runs the normal dense reservation (the element is then
  stored dense with default attributes: the representation, descriptor
  and getter checks fail); a caller restores
  today's named fallback on `false` (the INV-3 assert fires in `$B`);
  `convertToSparse` installs the new class before it allocates the
  storage (the failed-conversion tests catch the changed class); T1
  decided before the capacity and empty-range checks (the two controls
  fail).
- [ ] **Step 5:** `sparse-perf.sh` on everything. Commit
  `[SH] sparse: Enter sparse mode instead of adding index-like properties`.

### Task 9: Builtins, prototypes, Arguments and the JIT

Spec: "Array builtins", "Tests" items 7, 8, 13; Review Focus lines 2 and 3.

**Files:**
- Test (new): `test/hermes/array-sparse-builtins.js`,
  `test/hermes/array-sparse-proto.js`,
  `test/hermes/array-sparse-proto-json.js` (its own runtime; spec test 7),
  `test/hermes/array-sparse-arguments.js`, `test/jit/array-sparse-convert.js`,
  `test/jit/x86-64/array-sparse-convert-emitted.js`,
  `test/jit/array-sparse-convert-emitted-arm64.js`
- Modify: only what the tests show to be wrong.

- [ ] **Step 1: Tests** per spec tests 7, 8 and 13 and Review Focus lines 2
  and 3. `array-sparse-convert.js` prints the values it reads and writes
  and `isSparseArray` (RUN lines with `-Xhermes-internal-test-methods`),
  checks them with `%FileCheck --match-full-lines` as
  `test/jit/getbyval-inline.js:8-15` does, and also diffs its interpreter
  and forced-JIT outputs. The emission companions check that the warmed
  function's variable-index load, constant-index load and store tiers were
  emitted, and the store tier's mask `0x10C4`/`0x1000`.
- [ ] **Step 2:** Run in `$B`, `$B2`, `$R2`. A test that already passes is
  still shown to guard its code: drop the `checkAndCacheProtoForFastPath`
  bail; give `convertToSparse` `updateClassIgnoringEpochUnsafe` instead of
  `updateClass` (the warmed-cache case must fail); leave `elemCount_` in
  `convertToSparse` (the JIT load tier then reads the sparse cell as dense:
  the forced-JIT run must fail or crash; record, from a debugger backtrace
  or `-Xdump-jitcode`, that the failure is in the emitted load and not a
  dense-accessor assert on a generic path).
- [ ] **Step 3:** Fix anything the tests reveal, with its own test, in the
  task whose code is at fault (fold the fix).
- [ ] **Step 4:** Full `check-hermes` in `$B`, `$B2`, `$BH`, `$R2`. Commit
  `[SH] sparse: Test builtins, prototypes, arguments and the JIT`.

### Task 10: Whole-table performance and codegen

Spec: "Performance".

- [ ] **Step 1:** `sparse-perf.sh` on everything at the tip. Write
  `/data/users/tmikov/scratch/jsarray-perf/sparse-final.md`: the full
  table and, per row of the spec's table, its benchmarks and deltas.
- [ ] **Step 2:** For each slower benchmark, find the cause with callgrind's
  per-function costs (no `callgrind_annotate` here: parse the output
  file), and fix it in the commit that caused it, or, if it is one of the
  additions the spec allows, list it for the owner with its numbers.
- [ ] **Step 3:** x86-64 disassembly, before and after, of every guard the
  spec's table calls "one mask test", in the report.

### Task 11: Bookkeeping

- [ ] **Step 1:** Add a dz comment to 01a2917d-97c9 (density rule) and
  01a2917d-9aeb (switching back) naming the functions they would change
  (`_setOwnIndexedImpl`'s T1, `reserveIndex`, `convertToSparse`).
- [ ] **Step 2:** If the implementation deviates from the spec in a name, a
  file or a detail, amend the spec to match (folded into the spec commit)
  and say so in the final report.

### Task 12: test262

- [ ] **Step 1:** test262 `built-ins/Array` and
  `built-ins/Object/defineProperty`
  (`xplat/third-party/javascript-test-suites`), with the runner from the
  base worktree, `-b $R/bin` and then `-b $RB/bin`: no test that passes at
  the base fails at the tip.

### Task 13: arm64

BUCK builds for arm64 Linux and runs the tests on arm64 machines: the lit
suite, which has the hand-edited arm64 JIT emission tests (Tasks 2, 3, 9),
and the unit tests. Check the compiled C++ guards, such as
`sealed | frozen | sparseIndexed` as one `tst`, in the disassembly of a
Release build.
