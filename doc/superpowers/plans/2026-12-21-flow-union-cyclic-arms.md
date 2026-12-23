# Union Arms Classified by Cycles Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Union canonicalization sorts only the arms that reach no cycle,
decided by a cached structural predicate on `TypeInfo`, so that `compare`
only sees acyclic types (dz `01a2832c-cafc`, dz `01a28b21-3cee`), and the
path-based looping walks and `Type::isLooping` go away.

**Architecture:** `TypeInfo::reachesCycle()` is one memoized iterative walk
over a type's parts with a two-bit cache; it answers conservatively and
caches nothing where Sema may still change a part. `UnionType::canonicalizeTypes`
classifies each arm with it, at completion and again at the fixup;
`compare` asserts its precondition. `FindLoopingTypes`, its calls, the
marking in `beginForwardType` and `Type::isLooping` are deleted.

**Tech Stack:** C++17 (Hermes conventions), llvh ADT, gtest, lit.

**Spec:** `doc/superpowers/specs/2026-12-21-flow-union-cyclic-arms-design.md`
(Codex-reviewed to closure). Executors read it; this plan does not repeat
its arguments.

All paths are relative to `xplat/static_h`. Line numbers are at
`bfffc05d92f3` (the spec commit; code identical to `48e89935307e`).

## Global Constraints

- The predicate is exactly the spec's section 1: parts, the two clauses,
  unsettled parts (null `Type *` or `info`, `GenericType`, a union with
  `getNumNonLoopingTypes() < 0`), placeholders and placeholder arrays, the
  five frame facts, and the cache rule ("yes" iff `stableCycle`; "no" iff
  neither `unsettled` nor `mutable`; the answer is "yes" iff `cycle`,
  `marker` or `unsettled`).
- No recursion on the C++ stack in the new walk: a chain or cycle of
  100,000 types is decided in heap memory (dz `01a2835a-3648`).
- `TypeInfo::equals` and `StructuralTypeHasher` do not change;
  `TypeInfo::compare` gains only its Debug precondition; a union's
  `TypeInfo::hash` keeps reading the kind and the non-looping count, its
  cache is dropped when the union is rewritten, and a count-changing
  rewrite moves the specialization records that hold it directly to their
  new buckets; equal keys coexist and lookups find the earliest (spec
  section 7).
- Output changes only where a union's partition changes, where the parent
  read a stale union hash, rewrote a canonical union in place, or held two
  equal keys in a specialization map, or where the fix looked up a bucket
  holding two equal records (spec section 7), and only as the spec's
  "Expected output changes" allows.
- Builds outside EdenFS: `B=$(mktemp -d /tmp/hermes-build-<purpose>-XXXXXX)`;
  clang (`-DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par`); default config ASan
  Debug: `-G Ninja -DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_ADDRESS_SANITIZER=ON
  -DCMAKE_CXX_FLAGS=-O1 -DCMAKE_C_FLAGS=-O1 -DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`. `ninja -j24`, lit with `LIT_OPTS=-j16`; one
  heavy job at a time; never under `ulimit -s unlimited`. Rerun a `Resource
  temporarily unavailable` failure alone before suspecting the code.
- Code style: `CLAUDE.md` (80 columns, doc comment on every declaration,
  members `name_`). Comments describe the code, not the change.
- Add files to commits by explicit path only. Never add, edit or delete the
  untracked `dz/issues/01a15744-…md` and `dz/issues/01a170fe-…md`.
- Never paste sanitizer or crash output into a Codex prompt.

## Facts the plan builds on

- `TypeInfo` (`include/hermes/Sema/FlowContext.h:107-181`): cache fields
  `hashed_`/`hashValue_` at `:110-114`; `compare` declared at `:139-152`;
  `TypeInfoLessThan` at `:176-180` (no users: Task 3's search finds only
  the definition). `Type::isLooping` at
  `:195-197`.
- `UnionType` (`FlowContext.h:284-401`): `getNumNonLoopingTypes()` is `-1`
  until `setCanonicalTypes`; `getTypes()` is the non-looping arms followed
  by the looping ones once canonical; `canonicalizeTypes` declared at
  `:378-387`.
- `UnionType::canonicalizeTypes` (`lib/Sema/FlowContext.cpp:1294-1326`):
  flattens a nested canonical union (`:1306-1316`), reads `isLooping`
  (`:1317`), then `sortAndUniqueNonLoopingTypes` (`:1328-1370`) and
  `uniqueLoopingTypesSlow` (`:1372-1386`). Callers: `maybeCreateUnion`
  (`:1596-1626`), `createPopulatedNullable` (`:1628-1640`), and
  `DeclareScopeTypes::canonicalizeUnionType`
  (`lib/Sema/FlowChecker-scopetypes.cpp:1270-1303`), which runs at
  completion (from `UnionArmsDone`, `:1068-1080`) and again at the fixup
  (`fixupNonLoopingArmsRecursive`, `:1590-1613`).
- `OrderQuery` asserts "uninitialized union" and "recursive unions are not
  comparable" at `FlowContext.cpp:1069-1074`; `compare` at `:1235-1239`.
- Parts, in `equals` order: `nestedPartAt` (`FlowContext.cpp:403-490`).
  The predicate's parts differ only for unions (all arms, looping included,
  and a raw union's arms are not walked).
- Inference rewrites `Type::info` of placeholders and placeholder arrays in
  `matchConstraintToType` (`lib/Sema/FlowChecker-expr.cpp:54-91`).
- The looping walks: `FindLoopingTypes` (`FlowChecker-scopetypes.cpp:149-226`,
  `hermes_fatal` at `:208`), `findLoopingTypes` (`:1788-1790`), their
  declarations (`lib/Sema/FlowChecker.h:552`, `:571-579`), the calls in
  `parseUnionTypeAnnotation`/`parseNullableTypeAnnotation`
  (`lib/Sema/FlowChecker.cpp:2959-2978`), the marking in `beginForwardType`
  (`FlowChecker-scopetypes.cpp:1120-1125`). `numNestedTypes`/`nestedType`
  (`:84-147`) stay: `CompleteStep::Nested` uses them (`:1082`).
- `FlowLoweringTest.BuilderUnionOfDropsEqualLoopingArms`
  (`unittests/IR/FlowLoweringTest.cpp:466-491`) defines `v` as `number`, so
  its looping arm `{+n: v}` reaches no cycle; `DeepUnionChain` (`:735-750`)
  builds 100,000 levels through `unionOf`.
- `-fno-std-globals` drops the TypedLib prelude, and array annotations then
  report "Array type requires TypedLib" (`FlowChecker-scopetypes.cpp:753`):
  programs with `T[]` or `Array<T>` run with TypedLib, without that flag.
- `shermes` exits 1 on a compilation error (`tools/shermes/shermes.cpp:1124`);
  `hermesc` exits with the driver's status, 2 for source errors
  (`tools/hermesc/hermesc.cpp:49`): expected-error tests use `%hermesc`.
- The type dumper interns Flow-equal types and prints one representative
  (`lib/Sema/FlowTypesDumper.cpp:43`, `:95`), so one dump cannot show two
  equal unions with different arm orders.
- Unit-test helpers: `unittests/IR/FlowTypeBuilder.h` (`forward()`,
  `define()` `:322-327`, `unionOf()` `:343-377`, `pendingUnions_`,
  `reachesUndefined()`, `array()`, `cls()`, `fn()`, `object()`,
  `objectWithIndexer()`, `tuple()`). `FlowContext::createInferencePlaceholderArray`,
  `maybeCreateUnion` and `createNonCanonicalizedUnion` return infos (wrap in
  `createType`); `getGeneric()` and `getInferencePlaceholderInfo()` exist.
  `FlowTypeEqualityTest.cpp`'s
  `canonicalUnion` (`:34-48`) builds a partition directly. Unit tests are
  listed in `unittests/IR/CMakeLists.txt` (`FlowTypeHashTest.cpp` at `:15`)
  and run as `$B/unittests/IR/HermesIRTests`. Death tests use
  `EXPECT_DEATH_IF_SUPPORTED` (`unittests/IR/FlowLoweringTest.cpp:893`).
- The generator of the cafc search: `mt19937(12345)`, 3,000 rounds, k = 2-7
  forward exact objects with fields `a`, `b`, `c` pointing to random members
  of the group, at
  `/data/users/tmikov/scratch/irtype-work/flowfix/B/experiment/CompareCacheExperiment.cpp`.
- Repro programs (all from the spec and its review; the parent's behavior
  measured on the ASan build of `48e89935307e`):
  - Box 1 (cafc triple via conditionals) and Box 2 (`{v: L} | {v: number}`):
    exit 2, "cannot implicitly cast from class Box<..>" / "cannot assign
    class Box<..>".
  - 3cee valid repros `type L = null | {next: L}; type A2 = ?L; type A10 =
    [A2] | [?{}];` and `type L = null | {next: L}; function f(c: boolean,
    l: ?L, o: ?{}): void { const u = c ? {v: l} : {v: o}; }`, and the
    issue's program (`dz/issues/01a28b21-3cee-…md`, the indented program):
    all three abort on "recursive unions are not comparable".
  - Forward union `type W = number | string; type R = [U] | boolean; type U
    = C<V> | number; type V = [U] | [W]; class C<T> {}`: passes today.
  - Inference `type L = {next: L}; function f<T>(t: T, cb: (x: [T] | number)
    => void): void {} function g(l: L, b: boolean): void { f(l, x => {
    const u = b ? x : "s"; }); }` and its variant with constraint `[T] |
    {a: T} | number` and conditionals `b ? x : [l]`, `b ? [l] : x`: pass
    today; a prototype without reclassification of inherited arms aborts.
- Lit tests whose union partitions change (scratch probe): `test/shermes/recursive-type-exec.js`,
  `test/IRGen/flow/recursive-type.js`, `test/IRGen/flow/tuple-object-type.js`,
  and in `test/Sema/flow/`: `generic-class-recursive.js`,
  `generic-class-self-argument.js`, `generic-type-alias-cycle-error.js`,
  `generic-type-alias-recursive.js`, `generic-type-alias-union-cycle-error.js`,
  `recursive-compare-coprime-cycles.js`, `regress-class-union-dedup.js`,
  `regress-class-union-looping.js`, `regress-generic-union-cycle-7.js`,
  `regress-generic-union-cycle-error-2.js`, `regress-generic-union-cycle-error.js`,
  `union-alias-collapsed.js`, `union-chain-cycle-error.js`,
  `union-cycle-error.js`, `union-generic-alias-arms.js`,
  `union-recursive-nested.js`, `union-recanonicalized-numbering.js`. Seven
  of them use `%FileCheck`, the rest `%FileCheckOrRegen`.

---

### Task 1: `TypeInfo::reachesCycle()`

**Files:**
- Modify: `include/hermes/Sema/FlowContext.h`, `lib/Sema/FlowContext.cpp`
- Create: `unittests/IR/FlowReachesCycleTest.cpp`
- Modify: `unittests/IR/CMakeLists.txt`

**Interfaces:**
- Produces: `bool TypeInfo::reachesCycle() const` (public, documented with
  the definition, the unsettled parts, placeholders and the cache rule);
  private `mutable` cache `cycleState_` of a new `enum class CycleState :
  uint8_t { Unknown, No, Yes }` next to `hashed_`.

- [ ] **Step 1: Write the failing tests** in `FlowReachesCycleTest.cpp`
  (fixture with a `FlowContext` and a `FlowTypeBuilder`, as in
  `FlowTypeHashTest.cpp`). `R(t)` below is `t->info->reachesCycle()`;
  "settle" means writing the public `Type::info` of a forward `Type` placed
  in the structure beforehand.
  - `OnCycle`: `L = {next: L}` → `R(L)`.
  - `ReachesCycleWithoutBeingOnOne`: `P = {p: L}` → `R(P)`.
  - `Dag`: `E = {n: number}`, `B = {z: E}`, `C = {z: E}`, `A = {x: B, y: C}`
    → none reaches a cycle, queried `A` first on a fresh context so that `E`
    is reached twice within one query.
  - `EachKindOfPart`: one cycle through only that part, for each of: union
    arm (a union built directly whose non-looping prefix holds `number` and
    `[U]` back to the union and whose looping suffix is empty, so the
    marker cannot answer), tuple element, field, indexer key, indexer value, `this`,
    parameter, return, placeholder array element → `R` true for each.
  - `ClassIsLeaf`: class `C` (via `clsWithFields`) with a field of type `X`,
    `X = {c: C}` → `!R(X)`.
  - `UnionWithAcyclicLoopingArm`: a canonical union `U` built directly
    (non-looping `number`, looping `{a: number}`) and `P = {u: U}` → `R(U)`
    and `R(P)`; then set `U`'s `Type::info` to the arm's info (the fixup's
    collapse) → `!R(P)` (the "yes" was not cached).
  - `MarkerReachedTwiceInOneQuery`: with `U` as above, `S = {u: U}`,
    `B1 = {s: S}`, `B2 = {s: S}`, `D = {x: B1, y: B2}`: `R(D)` (the walk
    finishes `S` under `B1` and meets it again under `B2`), then `R(B2)`
    directly; collapse `U` → `!R(D)` and `!R(B2)`.
  - `UnsettledPartsAreNotCached`: for each of a `GenericType` part
    (`fc.getGeneric()->info`), a forward `Type` with null info, a null
    `Type *` (a tuple created with a `nullptr` element), and a raw union
    (`createNonCanonicalizedUnion` of `number`, `string`): `X = {g: part}`
    (or the tuple) → `R(X)`; settle the part acyclic (`number`; for the raw
    union, `setCanonicalTypes` in place with both arms; for the null `Type
    *`, a new tuple) → `!R(X)`; on a fresh copy settle it to `L`'s info →
    `R(X)`.
  - `UnsettledRoots`: `R` on a raw union itself → true; canonicalize that
    same `UnionType` in place (`number`, `string`) → false. `R` on
    `fc.getGeneric()` → true. `R` on a placeholder → false, twice, and a
    tuple over that placeholder `Type` answers true after its `info`
    becomes `L`'s.
  - `PlaceholderIsLeafAndNotCached`: `T = [P]`, `P->info =
    fc.getInferencePlaceholderInfo()` → `!R(T)`; set `P->info = L->info` →
    `R(T)`.
  - `PlaceholderArrayEdgeIsMutable`: query `R(L)` first (cached "yes");
    `A` = placeholder array of `L`, `X = {a: A}` → `R(X)`; set `A->info` to
    `b.array(number)`'s info → `!R(X)`.
  - `CycleThroughPlaceholderArrayIsNotStable`: `A` = placeholder array whose
    element is `X = {a: A}` → `R(X)`; set `A->info` to `b.array(number)`'s
    info → `!R(X)`.
  - `SettledAnswerIsCached`: `X = {a: F}`, `F` forward settled to
    `{n: number}` → `!R(X)`; then settle `F` to `L`'s info (a change Sema
    never makes to a settled type) → still `!R(X)`. And `K = {next: G}`,
    `G` forward settled to `K`'s info → `R(K)`; then settle `G` to `number`
    → still `R(K)`.
  - `DeepChain` and `DeepCycle`: 100,000 objects `{n: next}` ending in
    `number` → `!R(head)`; the same closed into a ring → `R(head)`.

- [ ] **Step 2: Run** `ninja -j24 -C $B HermesIRTests &&
  $B/unittests/IR/HermesIRTests --gtest_filter='FlowReachesCycle*'`.
  Expected: build error (no `reachesCycle`).

- [ ] **Step 3: Implement** `TypeInfo::reachesCycle()` in
  `lib/Sema/FlowContext.cpp`, as a file-local class `ReachesCycleQuery`
  with an explicit frame stack (frames addressed by index, never by
  reference across a push) and a `llvh::DenseMap<const TypeInfo *, Entry>`
  of this query's colours (on the stack with its frame index, or finished
  with its five facts). Per frame: the `TypeInfo`, the next part index, the
  five facts, and the number of mutable edges on the stack from the root to
  this frame. Parts come from two file-local helpers `size_t
  numCycleParts(const TypeInfo *)` and `const Type *cyclePart(const
  TypeInfo *, size_t)` (a raw union has none; a canonical union has
  `getTypes()`).
  One entry rule classifies a `TypeInfo` reached as the root or as a part:
  a `GenericType` or a raw union is unsettled (no frame); an
  `InferencePlaceholderType` is mutable (no frame); a cached Yes or No is
  that answer; otherwise it gets a frame, which sets `marker` for a
  canonical union with looping arms and `mutable` for a placeholder array.
  At an edge from frame `f`, a null `Type *` or null `info` is unsettled;
  otherwise the reached `TypeInfo` goes through the entry rule, and: an
  unsettled or mutable one sets that fact on `f`; cached Yes sets `cycle`,
  and `stableCycle` unless `f` is a placeholder array; on the stack at frame
  `k`: `cycle`, and `stableCycle` iff the mutable-edge counts at `k` and `f`
  are equal and `f` is not a placeholder array; finished in this query:
  merge its facts, `stableCycle` only if `f` is not a placeholder array.
  On pop, merge into the parent the same way, then cache Yes iff
  `stableCycle`, No iff `!cycle && !marker && !unsettled && !mutable`. The
  answer is the root's `cycle || marker || unsettled` (for a root without a
  frame: unsettled → true, mutable → false). `cycleState_` starts Unknown.

- [ ] **Step 4: Run** the filter of Step 2. Expected: all pass. Prove the
  tests fail on each mutation, one at a time, restoring each: drop the
  second clause (`UnionWithAcyclicLoopingArm`); cache a "yes" that rests on
  the marker (`UnionWithAcyclicLoopingArm`, `MarkerReachedTwiceInOneQuery`);
  treat a finished node of this query as answering no
  (`MarkerReachedTwiceInOneQuery`); treat a raw union as settled
  (`UnsettledPartsAreNotCached`, `UnsettledRoots`); cache a "yes" that met
  an unsettled part (`UnsettledPartsAreNotCached`); cache a "no" that met a
  placeholder (`PlaceholderIsLeafAndNotCached`); let a
  cached Yes give `stableCycle` over a placeholder array's edge
  (`PlaceholderArrayEdgeIsMutable`); let a back edge through a placeholder
  array count as stable (`CycleThroughPlaceholderArrayIsNotStable`); skip
  union arms (`EachKindOfPart`); count a class's fields as parts
  (`ClassIsLeaf`); never cache a "no", and separately never cache a "yes"
  (`SettledAnswerIsCached`); recurse on the C++ stack (`DeepChain` under
  ASan).

- [ ] **Step 5: Commit**

```bash
sl commit include/hermes/Sema/FlowContext.h lib/Sema/FlowContext.cpp \
  unittests/IR/FlowReachesCycleTest.cpp unittests/IR/CMakeLists.txt \
  -m "[SH]: Add TypeInfo::reachesCycle"
```

### Task 2: Classify union arms by `reachesCycle`

**Files:**
- Modify: `include/hermes/Sema/FlowContext.h`, `lib/Sema/FlowContext.cpp`
- Modify: `unittests/IR/FlowTypeBuilder.h`, `unittests/IR/FlowTypeEqualityTest.cpp`,
  `unittests/IR/FlowTypeHashTest.cpp`, `unittests/IR/FlowLoweringTest.cpp`,
  `unittests/IR/FlowRelationTest.cpp`,
  `test/Sema/flow/recursive-compare-coprime-cycles.js`
- Create (in `test/Sema/flow/`): `union-cyclic-arms-box.js`,
  `union-cyclic-arms-order.js`, `union-cyclic-arms-print-order.js`,
  `union-cyclic-arms-nullable.js`,
  `regress-union-looping-compare.js`, `union-raw-arm-forward.js`,
  `union-inference-cyclic-arm.js`, `union-cyclic-arms-literals.js`,
  `union-fixup-reclassifies.js`, `union-fixup-order.js`,
  `union-acyclic-chain.js`
- Modify: the 20 lit tests of the facts, where their output changes

**Interfaces:**
- Consumes: `TypeInfo::reachesCycle()` (Task 1).
- Produces: `UnionType::canonicalizeTypes` keeps its signature; its
  classification changes. `DeclareScopeTypes::canonicalizeUnionType` does
  not change: at completion and at the fixup it passes all of `getTypes()`,
  so the fixup classifies every arm again (spec section 2).

- [ ] **Step 1: Write the failing tests.** Unit tests:
  - `FlowTypeEqualityTest.InheritedArmIsReclassified`: a union from
    `maybeCreateUnion({[T], number})` with `T->info` the placeholder, then
    `T->info = L->info`, then `maybeCreateUnion({thatUnion, {b: number}})`
    → `[L]` is in the looping list.
  - `FlowTypeEqualityTest.CompareAssertsOnCyclicOperand`
    (`EXPECT_DEATH_IF_SUPPORTED`, Debug only): `L->info->compare(num)` and
    `num->compare(L->info)` each die with "reaches a cycle".
  - `FlowTypeEqualityTest.IssueTripleUnionsAreEqual`: the cafc types `{v:
    T0}`, `{v: T1}`, `{v: T2}` (fields `a`/`b`/`c` as in the issue) through
    `maybeCreateUnion` in orders 0-1-2, 1-0-2 and 2-1-0 → three unions,
    pairwise `equals`, each with three looping arms in its input order and
    no non-looping arm.
  - `FlowTypeEqualityTest.RandomGroupsUnionsAreCanonical`: from the cafc
    generator (Facts), with object shapes varied per member (zero to four
    fields drawn from `a`-`e` with random variance, or, for some members,
    only an indexer, since an exact object has either named fields or an
    indexer), and 0-3 random acyclic objects over
    `number`, `string` and each other per round, plus, when the round has
    one, a structural copy of an acyclic object; skip rounds
    whose `maybeCreateUnion` result is not a union, and require over the
    whole run at least 1,000 unions with two or more looping arms and 1,000
    with two or more non-looping arms. (a) Over every triple of the round's
    acyclic types: trichotomy, transitivity, `compare == 0` iff `equals`.
    (b) Five random shuffles of the round's types give unions that are
    pairwise `equals`, whose non-looping arms are pairwise `equals` by
    position, and whose `StructuralTypeHasher` hashes are equal.
  - `FlowTypeHashTest.AcyclicLoopingArmHashesAlike` (a compatibility test,
    passes on the parent): two canonical unions built directly, each
    non-looping `number` and looping `{a: number}` (distinct `Type`s and
    infos): `equals` holds, and the four hashes (each union, with a fresh
    hasher per query order) are equal.
  - `FlowLoweringTest.BuilderUnionOfDropsEqualLoopingArms`: define `v` as a
    recursive type (`{+m: v}`) instead of `number`, keeping the test's
    expectations.

  Lit tests, `RUN: %shermes --typed --dump-sema -fno-std-globals %s |
  %FileCheckOrRegen %s --match-full-lines` unless noted; drop
  `-fno-std-globals` where the program uses arrays (Facts):
  - `union-cyclic-arms-box.js`: Box 1 and Box 2 compile.
  - `union-cyclic-arms-order.js`: the cafc types; three conditionals build
    `{v: T0}`, `{v: T1}`, `{v: T2}` in orders 0-1-2, 1-0-2, 2-1-0, each
    passed through `mk` and assigned to one `let b`: compiles.
  - `union-cyclic-arms-print-order.js`: a template with one conditional
    over `{v: T0}`, `{v: T1}`, `{v: T2}` whose order three RUN lines set
    with `sed` (`RUN: sed -e 's/@ORDER@/.../' %s > %t1.js`, and so on), each
    piped through `%shermes --typed --dump-sema -fno-std-globals` to
    `%FileCheck %s --check-prefix=<order>`: each dump prints the union's
    three arms in that order.
  - `union-cyclic-arms-nullable.js`: both valid 3cee repros compile.
  - `regress-union-looping-compare.js`: the 3cee issue program, with
    TypedLib: `RUN: %hermesc -typed -dump-sema %s > %t.out 2>&1; echo
    "status=$?" >> %t.out` then `RUN: %FileCheck %s --input-file=%t.out`,
    checking its diagnostics and `status=2`.
  - `union-raw-arm-forward.js`: the forward-union program compiles.
  - `union-inference-cyclic-arm.js`: both inference programs compile.
  - `union-cyclic-arms-literals.js`: `type L = {n: L | true | false | null}`
    and `type M = {s: M | "a" | string}`, each used in a function
    signature: the dump shows `boolean` and `string` arms and no `true`,
    `false` or `"a"` arm.
  - `union-fixup-reclassifies.js`: `type B<T> = number; type C<T> =
    [B<D>]; type D = [B<D>] | C<number>;` and a function `f(e: [number]):
    number { var d: D = e; return d[0]; }`: compiles, and the dump shows
    `d`'s type as the tuple, not a union (the fixup's second classification
    merges the two arms).
  - `union-fixup-order.js`: `type R = [A] | {r: number}; type E = {value:
    [U] | {e: number}}; type U = [A] | {u: number}; type A = G<U>; type
    G<T> = number;`, each used in a function signature: compiles under ASan
    Debug; exact objects sort after tuples, so the dump's arm order shows
    the partition: `U` prints its tuple first (sorted, no looping arm) and
    `E.value`'s union prints `{e: number}` first and `[U]` last (looping;
    the sweep fixes that union before `U`). If the run shows otherwise,
    report the partitions instead of adjusting the fixture.
  - `union-acyclic-chain.js` (self-generating, `RUN: %hermes %s > %t.js`
    then `%shermes --typed --dump-sema -fno-std-globals %t.js | %FileCheck
    %s`): 3,000 aliases `type U<i> = {a: U<i-1>} | null` and a function
    whose parameter is the last one; checks that parameter's type.

- [ ] **Step 2: Run** `ninja -j24 -C $B HermesIRTests &&
  $B/unittests/IR/HermesIRTests
  --gtest_filter='FlowReachesCycle*:FlowTypeEquality*:FlowTypeHash*:FlowLowering*'`
  and `LIT_FILTER='union-cyclic-arms|regress-union-looping-compare|union-raw-arm-forward|union-inference-cyclic-arm|union-fixup|union-acyclic-chain'
  LIT_OPTS=-j16 ninja -j24 -C $B check-hermes`. Expected failures:
  `InheritedArmIsReclassified`, `CompareAssertsOnCyclicOperand`,
  `IssueTripleUnionsAreEqual`, `RandomGroupsUnionsAreCanonical` (b), and
  the box, order, print-order, nullable, issue and `union-fixup-order.js`
  lit tests (the parent prints `U` as `union(%object | %tuple)`: its tuple
  keeps the old looping mark). The others pass, `union-fixup-reclassifies.js`
  included (the parent collapses `D` too).

- [ ] **Step 3: Implement.**
  - `canonicalizeTypes`: classify a non-union arm by
    `elemType->info->reachesCycle()`; for a nested canonical union, its
    looping arms go to looping and each non-looping arm is classified the
    same way. Update its doc comment and the comment at `:1300-1305`.
  - `TypeInfo::compare`: `assert(!reachesCycle() && !other->reachesCycle()
    && "compare on a type that reaches a cycle")`; doc comment states the
    precondition.
  - `FlowTypeBuilder::unionOf`: before sorting, assert for each flattened
    non-looping arm `arm->info && !arm->info->reachesCycle()` (an undefined
    forward type below it answers yes, and the cache keeps `DeepUnionChain`
    linear). Looping arms: if none `reachesUndefined`, assert each
    `reachesCycle()` at once; otherwise queue the union and assert in
    `define()` once none does (every such union, any number of looping
    arms; `BuilderUnionOfFlattensArms` passes an undefined looping arm). Fix tests
    that build a partition the predicate rejects: use `canonicalUnion` and
    say why in a comment.
  - `FlowTypeEqualityTest.DeepCoprimeCycles` (`:214-235`): drop the
    `compare` calls on cyclic types and update its comment and that of
    `test/Sema/flow/recursive-compare-coprime-cycles.js`; keep
    `DeepChains`' `compare`.

- [ ] **Step 4: Run** the unit filter, the new lit tests, then the full
  ASan `check-hermes`. For each of the 20 facts' lit tests that fails:
  regenerate (`%FileCheckOrRegen` ones: `ninja -C $B update-lit` limited by
  `LIT_FILTER`) or edit the `%FileCheck` expectations, and read every diff:
  only the kinds of change the spec's "Expected output changes" allows. The
  circular-reference tests keep their diagnostics. Expected after: 0
  unexpected failures. Prove the tests fail on the spec's mutations:
  classify by `elemType->isLooping` (box, order, nullable,
  `RandomGroupsUnionsAreCanonical` (b)); copy nested non-looping arms
  without classifying (`InheritedArmIsReclassified`,
  `union-inference-cyclic-arm.js`); at the fixup, keep the first pass's
  looping arms as looping and classify only the non-looping ones
  (`regress-generic-union-cycle-7.js`, `union-fixup-reclassifies.js`; run
  `LIT_FILTER='regress-generic-union-cycle-7|union-fixup'` with the
  mutation in place); omit
  the marker (the unit tests `UnionWithAcyclicLoopingArm` and
  `MarkerReachedTwiceInOneQuery`, and `union-fixup-order.js`, whose
  `E.value` then sorts `[U]`; the 3cee lit tests' arms also reach real
  cycles, so they need not fail); treat a raw union
  as settled (`union-raw-arm-forward.js` under ASan Debug); restore each.

- [ ] **Step 5: Commit** the changed files by explicit path:
  `-m "[SH]: Classify union arms by reachesCycle"`.

### Task 3: Delete the looping walks; dz issues

**Files:**
- Modify: `include/hermes/Sema/FlowContext.h`, `lib/Sema/FlowChecker.h`,
  `lib/Sema/FlowChecker.cpp`, `lib/Sema/FlowChecker-scopetypes.cpp`,
  any other file that names `isLooping` (the search of Step 1)
- Modify via `dz`: `dz/issues/01a2832c-cafc-72c3-b1b5-8de17145ab2d.md`,
  `dz/issues/01a28b21-3cee-70de-adda-03c074f3d165.md`; create two issues

- [ ] **Step 1: Delete** the code listed in the facts ("The looping walks")
  and in the spec's section 4, `Type::isLooping` and its initializers, and
  `TypeInfoLessThan`; keep `completeVisited` insertion, the cycle check and
  both circular-reference diagnostics in `beginForwardType`, and
  `numNestedTypes`/`nestedType`, whose comments now describe their use by
  completion. Fix comments that mention looping marks or `FindLoopingTypes`
  (from the checkout root: `meta codesearch.file search
  --pattern='(?i)findLoopingTypes|isLooping|looping mark|TypeInfoLessThan'
  --target-directories=/ --filename-pattern='^xplat/static_h/'`).
- [ ] **Step 2: Run** the ASan build (no warnings in the changed files) and
  `check-hermes`. Expected: 0 unexpected failures, the same results as
  Task 2's head.
- [ ] **Step 3: dz** (`DZ_AUTHOR="Tzvetan Mikov <tmikov@gmail.com>"`,
  component `compiler`): add "Flow keeps a provisional union partition
  after its arms settle" with the first out-of-scope program of the spec,
  its error at `48e89935307e`, and the fix direction (wait for the parts
  below the arms); add "Flow dedupes union arms that differ only in
  unexpanded generic aliases" with the second program and its error. Close
  `01a2832c-cafc` and `01a28b21-3cee` with `dz close --as fixed -m -`: the
  rule, the tests that pin it, the two new issues.
- [ ] **Step 4: Commit** the changed files and the four issue files by
  explicit path: `-m "[SH]: Delete the looping walks"`.

### Task 3b: Final-review fixes (one fix wave)

**Files:** `lib/Sema/FlowContext.cpp` (`UnionType::_hashImpl`),
`lib/Sema/FlowTypeHash.cpp` (comment), the tests and dz issues the final
review names, `doc/plans/ir-type/flow-type-system.md`.

- [ ] **Step 1:** `UnionType::_hashImpl` returns the hash of
  `TypeKind::Union` alone (keep its canonical-union assert); a comment in
  `FlowTypeHash.cpp` where the union label is computed says the label reads
  the current count itself. Lit tests (`union-hash-fixup-key.js`): spec
  section 7's program, and the variant `type BW = Box<U | number>; function
  f(b: BW): void { const c: Box<U2 | number> = b; }` (same `R`, `A`, `U`,
  `U2`, `G`), whose forward union `U | number` is canonicalized and keyed by
  `Box` while `U` still holds `[A]` looping (2 sorted + 1 looping), rewritten
  in place to 3 sorted by the fixup, and then missed by `Box<U2 | number>`:
  both compile, and both fail with "cannot assign class Box<...> to class
  Box<...>" when the count is hashed again. Nullable recursive cases join
  `union-cyclic-arms-box.js` (spec "Tests"). `union-recanonicalized-numbering.js`'s
  comment stops calling the cached hash stale (its output does not change).
- [ ] **Step 2: dz.** Close `01a2922c-27e9` (the fix, the tests). File the
  inference-constraint issue with spec "Out of scope"'s third program. In
  `01a29c2b-5473`, replace the repro with the sweep-order program (spec "Out
  of scope", first) and add the limitation that keys the fixup makes equal
  stay two entries. Replace "Seen on ce68fa4dfbb9" with "Fails at
  48e89935307e" in 5473 and 57fa, and cite the squashed title "[SH]:
  Partition Flow union arms by whether they reach a cycle" instead of
  intermediate commits in the cafc/3cee closures and the 27e9/2fde comments.
- [ ] **Step 3: Wording and suites.** `CompareAssertsOnCyclicOperand` moves
  to a `FlowTypeEqualityDeathTest` suite; `doc/plans/ir-type/flow-type-system.md`
  describes `reachesCycle` instead of `FindLoopingTypes`/`isLooping`;
  stale comments in `FlowContext.cpp` (the walk's caching sentence),
  `FlowTypeBuilder.h` (the assertion's wording), `FlowChecker-scopetypes.cpp`
  ("checked for loops"), `union-inference-cyclic-arm.js` ("[L] is never
  sorted"), `union-fixup-order.js` (also pins the second clause),
  `deep-alias-cycle-kinds.js` and `deep-alias-cycle-union.js` (a removed
  walk). Full ASan `check-hermes` and the `Flow*:DeepSubtype*` unit filter;
  one commit on top.

### Task 3c: Repair specialization maps instead of the kind-only hash

Task 3b made the union hash read only the kind; Task 4 Step 6a measured
+19% to +49% on 200 to 800 distinct union arguments of one generic, so spec
section 7 now keeps the count and repairs the maps.

**Files:** `include/hermes/Sema/FlowContext.h`, `lib/Sema/FlowContext.cpp`,
`lib/Sema/FlowChecker.h`, `lib/Sema/FlowChecker.cpp`,
`lib/Sema/FlowChecker-scopetypes.cpp`, `test/Sema/flow/union-hash-fixup-key.js`
(and new lit files as needed), dz `01a2922c-27e9` (closing note).

**Interfaces:**
- `UnionType::_hashImpl` hashes `TypeKind::Union` and the non-looping
  count again; `UnionType::setCanonicalTypes` drops the cached hash (a
  protected `TypeInfo` member that clears `hashed_`).
- `GenericInfo<Spec>` replaces its `DenseMap` with a table: records (key,
  specialization, filed hash, position in bucket) in insertion order and a
  `llvh::DenseMap<unsigned, llvh::SmallVector<unsigned, 1>>` from hash to
  record indices (unordered). `getSpecialization(TypeArgsRef)` scans the
  whole bucket and returns the equal record with the smallest index;
  `addSpecialization(FlowChecker &, TypeArgsVector &&, Spec *)` appends and
  registers each distinct canonical union among the key's direct arguments
  in the checker's reverse index; `forEachSpecialization` lists every
  record. A first implementation (rebuilding whole maps on an epoch) was
  correct but cubic and is replaced.
- `FlowChecker` keeps the reverse index: canonical `UnionType *` → the
  (table, record) pairs holding it directly.
- `DeclareScopeTypes::canonicalizeUnionType`, when it rewrites an already
  canonical union so that its non-looping count changes, recomputes the
  full hash of each record the index lists for that union and, if changed,
  moves it (swap-remove using the stored position, updating the swapped
  record's position; append to the new bucket).

- [ ] **Step 1: Tests first.** In `union-hash-fixup-key.js` (or siblings),
  each compiling, each named in a comment with the mutation it pins: spec
  section 7's two programs (kept); the `K`/`K2` program (`type K = Box<U>;
  type K2 = Box<U2>; function f(k: K): void { const c: K2 = k; }`, both
  specialized before the fixup, so the fixup moves `K`'s earlier record
  into `K2`'s bucket after it), plus a later lookup of an equal key
  (`function g(b: Box<[number] | string>): K2 { return b; }` or similar)
  whose dump pins which class it gets; confirm once, with a temporary debug
  print (removed), that at that lookup the later record precedes the
  earlier one in the bucket; the same with tuple keys `type K = Box<[U]>;
  type K2 = Box<[U2]>`, where the records do not move and equality is
  detected at lookup; an alias-table program whose generic type alias is
  keyed by `U` before the fixup and looked up with an equal union after it
  (a miss, and a second expansion, if `U` is left out of the reverse
  index); and the sweep-order program of spec "Out of scope" with an
  anonymous `Box<[U] | {e: number}>` argument declared before `U`, used
  next to an equal `Box` argument built later (its union changes in the
  fixup's re-lookup loop). Run them on Task 3b's head and on a count-hash
  build without repair (record which fail).
- [ ] **Step 2: Implement** the interfaces above; update the doc comments
  of `GenericInfo`, `canonicalizeUnionType`, `setCanonicalTypes` and
  `_hashImpl` (the comment Task 3b added).
- [ ] **Step 3: Mutations**, one at a time, restoring each: keep the cached
  hash across `setCanonicalTypes`; skip the bucket move; return the first
  equal record of a bucket instead of the smallest index (the `K`/`K2`
  test, whose dump pins the winning class); omit a union from the reverse
  index (a test keyed through the alias table).
- [ ] **Step 4:** full ASan `check-hermes`, the `Flow*:DeepSubtype*` unit
  filter, `arc lint`; describe the repair in dz `01a2922c-27e9` (comment)
  and correct dz `01a29c2b-5473`'s limitation: count changes move the
  records holding a union, equal keys coexist and later lookups find the
  earliest, the re-lookup loop re-points each forward class instantiation
  it tracks to the winner of its own lookup (one it already handled keeps
  its class if a later iteration makes its key equal to an earlier one),
  and other earlier uses keep their class; one commit on top.

### Task 4: Equivalence and compile time (controller, scratch)

**Files:** none in the checkout; scratch under `/tmp/fth-work/cafc`.

- [ ] **Step 1: Builds.** Two scratch trees from `sl archive`, built
  Release: `48e89935307e` and Task 3c's head. Both log, per process, one
  line per canonicalization: a sequence number, the caller
  (`maybeCreateUnion`, `createPopulatedNullable`, scope completion, scope
  fixup), and for each input arm its position, its kind, whether it came
  from a nested union, and the list it went to; then the counts after
  dedup and exclusion, and, logged by the caller, whether the union
  collapsed to one arm. The parent's tree also computes for each arm the
  list the new rule would choose (Task 1's predicate copied in; nested
  non-looping arms classified again; at the fixup, all arms classified
  again against the types at that sweep step) and
  logs it, with a disagreement kind when the two differ (old looping now
  sorted: class, object, tuple, function, `any`; old sorted now looping:
  checker-built union, union annotation, nested inherited arm, reaching a
  union with a looping arm). The parent's tree also logs each read of a
  union's cached `TypeInfo::hash` that no longer matches the union, and each
  in-place rewrite of an already canonical union that changes its arms or
  collapses it, and each insertion into a map that already holds two equal
  keys. The head's tree logs each moved record and each lookup whose bucket
  holds two equal records.
- [ ] **Step 2: Corpus**, each tool invocation run alike in both builds
  (same input, arguments and cwd), recording stdout, stderr and the raw
  exit status or signal: the typed lit tests, replayed through lit with
  recording wrappers (as in the issue-1 plan's Task 3 Step 4a; an
  invocation that runs in one build only is reported and replayed alone);
  the typed benchmarks (`benchmarks/nbody/fully-typed/nbody.js`,
  `benchmarks/octane/richards-typed/richards-typed.js`,
  `benchmarks/raytracer/typed/raytracer.js`,
  `benchmarks/widgets/simple-classes/widgets.js`); `gen.py` (issue 1's
  generator, seeds 1-5 × 2,000), `gen2.py` (conditional unions over
  groups of mutually recursive objects fed to a generic function, seeds
  1-5 × 2,000) and `gen3.py` (spec section 7's shape, varied; seeds 1-5 ×
  1,000), all on the final head (after Task 3c). Modes: `-typed -dump-sema`, `-typed -O0 -dump-ir`, `-typed
  -O -dump-ir`. The generators are kept with the report, with their
  command lines.
- [ ] **Step 3: Check.** Programs whose parent log has no disagreement, no
  stale read, no such rewrite and no insertion into a map holding equal
  keys, and whose head log has no lookup of a bucket holding two equal
  records: byte-identical stdout, stderr and status, and the shared
  canonicalization lines of the two logs equal line for line (each build's
  own event lines aside). Programs with any of these: no error message
  absent from the parent's output, no nonzero status where the parent's
  was 0, no signal; errors the parent reported and the head does not are
  listed separately, and a sample of each is traced to a partition change,
  a stale-hash repair, a moved record or equal keys; programs whose only
  events are stale reads, rewrites or equal keys are sampled for
  specialization reuse; the totals of
  moved records over each corpus are reported; a sample of the other diffs per disagreement kind is read.
  Report counts per group and per kind. Any violation stops the work and
  goes to the owner with the input.
- [ ] **Step 4: Debug run.** A plain Debug build of Task 3c's head over the
  same corpus: no assertion.
- [ ] **Step 5: Scaling.** Median `instructions:u` of `hermesc -typed
  -dump-sema` on `union-acyclic-chain.js`'s generator at 1,000, 2,000 and
  4,000 aliases: near linear.
- [ ] **Step 6a: Union hash and repair cost**, with uninstrumented Release
  builds of the parent and the head (the counts of moved records come from
  separate runs of the instrumented builds of Step 1). A generated program with
  N = 200, 400 and 800 distinct unions of exact-object arms whose settled
  arm counts differ (2 to 9 arms), each the argument of one generic class
  (`Box<U_i>`), checked to give N distinct specializations: median
  `instructions:u` of `hermesc -typed -dump-sema`, parent against the head:
  the head costs no more than the parent (within noise, confirmed with
  callgrind above 0.5%). And the three rewrite-heavy generated programs of
  spec "Cost" (N functions with a local recursive union keyed by `Box`; N
  anonymous `Box<[U] | {e_i: number}>` arguments declared before `U`; N
  forward unions `W_i = [U] | {e_i: number}` keyed by `Box`), N = 100 to
  800: head against the parent, no more instructions, with the log's count
  of moved records.
- [ ] **Step 6: Compile time.** Median `instructions:u` of 11 interleaved
  rounds of `hermesc -typed -O -emit-binary FILE > /dev/null` over the
  typed benchmarks, parent vs head; `hermesc -O -emit-binary` over
  `benchmarks/octane/*.js`. Confirm any difference over 0.5% with
  callgrind (`totals:`).
- [ ] **Step 7: Debugger/JIT config** once on the final stack
  (`-DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON
  -DHERMESVM_ALLOW_JIT=2`): only `jit/x86-64/strings.js` may fail.
  `buck2 test fbsource//xplat/static_h:lit` passes; `arc lint` on the
  changed files: no new issues.

## Review Focus

- Nullable recursive types (`?L`, `L | void`) mixed with object arms in
  checker-built unions, the most common user pattern: no assertion, equal
  unions (`union-cyclic-arms-nullable.js`, `RandomGroupsUnionsAreCanonical`).
- A generic class over a recursive alias (`type J = Array<J> | number`):
  class arms now sorted; diagnostics unchanged
  (`generic-type-alias-recursive.js` and its neighbours in Task 2 Step 4).
- Inference whose constraint union gains a cyclic arm after it was built
  (`union-inference-cyclic-arm.js`, `InheritedArmIsReclassified`).
- Literal and boolean arms next to cyclic arms: absorption and `true |
  false` folding still happen in the sorted list
  (`union-cyclic-arms-literals.js`).
- Many acyclic unions canonicalized in a chain: the cache keeps the walk
  linear (`union-acyclic-chain.js` runs; Task 4 Step 5 measures the
  scaling).
