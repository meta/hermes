# Structural Hash of Flow Types Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The Flow type dumper and the Flow-to-IR lowering, which key types
by `TypeInfo::equals`, hash a type by its whole structure, so that a chain of
distinct types costs them linear time instead of cubic, with identical output.

**Architecture:** A new `flow::StructuralTypeHasher` computes, lazily and
once per type, a hash that reads a type's entire structure and is equal for
types that `TypeInfo::equals` finds equal: exact for types that reach no
cycle, and up to a fixed depth of the unfolding for types that do. The two
maps key on a `StructuralTypeKey` that carries the hash. `TypeInfo::hash`,
which Sema uses while types still change, is not touched; the hasher reads
the field names and variances of exact objects itself.

**Tech Stack:** C++17 (Hermes conventions), llvh ADT, gtest, lit.

**Spec:** dz issue `01a28b21-3303`,
`xplat/static_h/dz/issues/01a28b21-3303-7de6-a228-055740c1e55b.md` (no
design doc). Model for keeping results identical: the differential checks of
`2026-12-17-flow-type-lowering-work-stack.md` (Task 3) and of D139712129.

All paths below are relative to `xplat/static_h`. Line numbers are at
`846590b470cb` (public `remote/master`).

## Global Constraints

- Results must not change: for every input, `-dump-sema` and the IR
  (`-dump-ir` at `-O0` and `-O`) are byte-identical to the parent's, with
  the same diagnostics and exit status. Only time changes.
- Every hash is consistent with `TypeInfo::equals`, recursive types
  included: `x->equals(y)` implies equal hashes, on the hasher's domain
  ("The hash": complete types whose unions are all canonical).
- No recursion on the C++ stack in the new code: a chain or cycle of
  100,000 types hashes in heap memory (dz `01a2835a-3648`).
- `TypeInfo::equals`, `TypeInfo::compare`, `TypeInfo::hash` and Sema do
  not change.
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
- Never paste sanitizer or crash output into a Codex prompt.

## Facts the plan builds on

- `TypeInfo::hash` (`lib/Sema/FlowContext.cpp:1256-1276`) caches its first
  result in the type (`hashed_`, `hashValue_`,
  `include/hermes/Sema/FlowContext.h:110-114`). Each `_hashImpl` reads only
  the type's own node: a union its non-looping arm count (`:1402-1406`), a
  tuple its length (`:1413-1415`), an exact object its field count and
  indexer flags but not the field names (`:1446-1452`), a typed function its
  flags and parameter flags (`:1455-1466`). A union's cached value can go
  stale: `setCanonicalTypes` (`:1283-1292`) can run again on a union
  (`fixupNonLoopingArmsRecursive`, `lib/Sema/FlowChecker-scopetypes.cpp:1590-1613`)
  and does not reset `hashed_`.
- Sema hashes types while they still change. `GenericInfo::specializations`
  (`lib/Sema/FlowChecker.h:189`) is keyed by type arguments through
  `TypeArrayDenseMapInfo` (`:31-55`), and its keys may hold a temporary
  class that a later step replaces in `Type::info`
  (`FlowChecker-scopetypes.cpp:270-281`, `finalizeTempClass` at `:1559`),
  so two stored keys can become equal, and which one a lookup finds then
  depends on the probe order. Changing `TypeInfo::hash` would change that
  order, so this plan leaves it alone.
- `equals` compares, in this order: identity; for a union not yet
  canonicalized, the `Arms`/`EachArmOf*` rules (`:561-575`, `:774-793`,
  `:921-943`); the kinds; kinds without nested types by
  `equalsWithoutNestedTypes` (`:256-293`); otherwise `shapesMatch`
  (`:365-389`) and the positions of `nestedPartAt` (`:403-496`):
  non-looping arms in order, tuple elements, fields (names and variances
  must match) then indexer key and value, `this`, parameters (flags must
  match; names are not compared), return type, the element of an inference
  placeholder array; then the looping arms of two unions, each arm of
  either matching some arm of the other (`armsToMatch`, `:945-960`;
  `resume`, `:856-889`). It dereferences a function's return type without a
  null check (`:481-484`).
- On unions that are not canonical, `equals` is not an equivalence, so it
  cannot identify the keys of a map (a hash that followed it would have to
  give distinct leaves one value): an uncanonicalized `U = U | U` equals both `number`
  and `string` (its own pair is assumed equal, `:905-911`); an empty one
  equals anything under `EachArmOfX`; and a raw `[number, R]` equals the
  canonical `[number; R]` and `[; number, R]` (non-looping ; looping),
  which differ by `shapesMatch`. On canonical unions only `Parts` applies,
  and `equals` is a bisimulation equivalence.
- Production keys reach only canonical unions: uncanonicalized unions are
  created only by `DeclareScopeTypes` (`FlowChecker-scopetypes.cpp:733`,
  `:743`), always into `forwardUnions`, which `completeForwardDeclarations`
  completes and `fixupNonLoopingArmsRecursive` asserts canonical (`:1594`);
  every other union is created canonical (`FlowContext::maybeCreateUnion`,
  `createPopulatedNullable`, `createCanonicalizedUnion`). The dumper and
  the lowering run only after a successful resolution
  (`lib/CompilerDriver/CompilerDriver.cpp:954-991`), and IRGen creates no
  Flow types (no `FlowContext::create*` call in `lib/IRGen`). Task 3 checks
  this on every input with the hasher's assertion.
- The leaf hashes agree with `equalsWithoutNestedTypes`: literals hash
  their value (a string literal by its interned pointer), NaN and the
  zeros normalized (`:1417-1437`); classes and class constructors their id
  (`:1479-1481`); native functions their signature (`:1468-1471`); untyped
  functions their flags; singletons their kind, asserting not `Generic`
  (`FlowContext.h:217-220`). These read immutable fields.
- The dumper's `typeNumber_` (`lib/Sema/FlowTypesDumper.h:23-44`) is keyed
  by `TypeInfo::hash` and `equals`, and only probed (`getNumber`,
  `FlowTypesDumper.cpp:43-51`): the output order is `types_`. The
  lowering's `loweringInProgress_`, `loweredStructuralTypes_` and
  `loweredUnionTypes_` (`include/hermes/IRGen/FlowTypeLowering.h:52-77`)
  are keyed by `FlowTypeStructuralInfo` (`lib/IRGen/FlowTypeLowering.cpp:39-77`):
  `TypeInfo::hash`, plus the `TypeInfo::hash` of a function's return,
  `this` and parameters, of tuple elements, of an object's field types with
  the field names (not its indexer), and of a union's non-looping arms.
  They are probed, inserted and erased (`:79-114`, `:380-394`,
  `:632-650`), never iterated. Each map gets at most one entry per class of
  `equals`: every insertion follows a failed lookup or is a `try_emplace`.
  So when `equals` is an equivalence on the keys and both hashes agree with
  it, old and new maps answer every operation alike: the output cannot
  change.
- The lowering already sees field names, yet a chain `C_i = {+next:
  C_(i+1)}` lands in one bucket: every level but the last hashes as the
  same function of `next` and of a one-field object. Release `hermesc` at
  `846590b470cb`, wall clock, generators in `/tmp/fth-work/mk.sh`:

      input (n = 125 / 250)  -dump-sema    -emit-binary
      chain                  0.20 / 1.79   0.30 / 2.14
      union chain            0.88 / 7.53   0.85 / 6.24
      fn chain               0.20 / 1.93   0.31 / 2.27
      tuple chain            0.19 / 1.82   0.30 / 2.30
      self-loop chain        0.25 / 2.28   0.37 / 3.06
      ring                   0.18 / 1.72   0.31 / 2.14

  (`union chain`: `U_i = null | {+next: U_(i+1)}`; `fn chain`: `F_i = (x:
  number) => F_(i+1)`; `tuple chain`: `T_i = [T_(i+1)]`; `self-loop chain`:
  `C_i = {+next: C_(i+1), +self: C_i}`; `ring`: `T_0 = {+b: T_1}`,
  `T_i = {+a: T_(i+1)}`, closed.) Each doubling costs about 7 to 10 times
  more, close to the 8 of cubic growth; Task 4 measures more sizes.
  `-dump-transformed-ast` takes 0.02 s on each.
- The generic chain `class G<X>`, `function g_i(y: G<C_i>)` over the chain
  is cubic in Sema itself (`-dump-transformed-ast`: 0.21 s at 125, 1.90 s at
  250), through `TypeArrayDenseMapInfo`; Task 4 files it.
- `llvh::hash_combine` uses a fixed seed (`external/llvh/include/llvh/ADT/Hashing.h:330-340`),
  but field names and string literals hash by pointer, so hash values vary
  between runs; tests bound collisions instead of asserting exact values.
- Unit tests create types between lowerings (`unittests/IR/FlowLoweringTest.cpp`,
  `LowersWithoutModuleOrAST`), so the hash is computed per type on first
  use and must be a fixed function of the type, not of the set of types
  hashed so far.

## The hash

Domain. A type is in the domain if every type it reaches through nested
types is complete: each nested `Type *` that `nestedPartAt` reads (fields,
indexer key and value, tuple elements, parameters, a present `this`, the
return type, union arms, the element of an inference placeholder array) is
non-null with a non-null `info`, no `GenericType` is reached, and every
union reached is canonical (`getNumNonLoopingTypes() >= 0`). The types
must not change for the hasher's lifetime, since results are cached. The
hasher asserts the domain where it walks. In a Release build an
out-of-domain type gets some hash and no crash, with no consistency
promised: the walk checks a part's `Type *` and its `info` before reading
them and gives a missing one a fixed value, and treats all arms of an
uncanonicalized union as looping. (`equals`, which the maps still call,
reads a function's return type unchecked.)

Terms. A *node* is a type of kind Union, Tuple, ExactObject,
TypedFunction or InferencePlaceholderArray; a *leaf* is any other type.
The *parts* of a node are its nested types in `nestedPartAt` order; a
union's parts are its non-looping arms, in order, then its looping arms.
A node *reaches a cycle* if a path of parts from it revisits a node.

Definitions. Every value is a `uint64_t` on all hosts; the 32-bit
`TypeInfo::hash` values widen into it. `H(x_1, ..., x_n)` starts from `x_1`
and folds in each later argument with
`llvh::hashing::detail::hash_16_bytes`; a list among the arguments
contributes its length, then its elements.
- `hash(leaf) = leaf->hash()`.
- `label(v)`: for an exact object, `H(v->hash(), each field's name pointer
  and variance in order)`; for a union, `H(Union,
  getNumNonLoopingTypes())`, computed fresh (the cached `hash()` of a union
  can be stale); otherwise `v->hash()`.
- `value_j(p)` of a part `p`: its hash if it is a leaf or a node that
  reaches no cycle; `L_j(p)` if it reaches a cycle, with `value_(-1)` of
  such a part a fixed constant.
- `combine_j(v) = H(label(v), value_j of each ordered part, and for a union
  the sorted, duplicate-free list of value_j of its looping arms)`.
- A node that reaches no cycle: `hash(v) = combine(v)` with exact part
  hashes. A node that reaches one: `L_k(v) = combine_(k-1)(v)` for `k = 0..D`,
  `D = StructuralTypeHasher::kCycleDepth = 16`, and `hash(v) = L_D(v)`.

Values are 64-bit because each one is fed to the nodes above it: with
32-bit values, a uniform chain such as `T_0 = mixed`, `T_(i+1) = [T_i]`
iterates one function of 32 bits, whose values repeat within about 2^16
levels (with a 32-bit `llvh::hash_combine` per level, `T_11117` and
`T_12956` hash alike, and so on every 1,839 levels).

Why it is consistent with `equals` on the domain: two equal types have
equal labels (`shapesMatch` and the name, variance and flag checks of
`nestedPartAt`; parameter names are not hashed) and pairwise equal ordered
parts; two equal unions have equal sets of looping-arm values (each arm of
either equals some arm of the other, so duplicates and order do not
matter). Reaching a cycle is preserved: every part step of one type is
matched by a part step of an equal type, so an infinite path maps to one.
By induction on `k`, equal types get equal `L_k`, and on the height of
acyclic types, equal hashes.

What it distinguishes: types that reach no cycle exactly (up to collisions
of `H`), so every acyclic chain of the facts hashes apart, and a map holding
them calls `equals` only on equal hashes (`StructuralTypeKeyInfo::isEqual`
compares the 64-bit hashes first). A part that reaches no cycle enters
every level with its whole hash, but `L_k` of a node reads only `L_(k-1)`
of its parts that reach a cycle. So a node that reaches a cycle is seen
through `D + 1 = 17` levels of nodes that reach a cycle: its hash reads the
labels of the nodes on the paths of parts from it, up to 17 nodes long,
and the whole hash of each part of those nodes that reaches no cycle. Two
unequal types that agree that far collide: the self-loop chain beyond the
last 17 levels, and the ring from `n = 19` on. Two objects that point to
themselves and to acyclic chains that differ only 30 levels deep still hash
apart. The issue's chains reach no cycle. A more discriminating fixed
invariant (e.g. the shortest distance to a leaf) or an exact quotient-based
hash is left to the follow-up issue of Task 4.

Algorithm. Per type, a `DenseMap<const TypeInfo *, Entry>` holds its state:
unseen (absent), active (on the walk's stack), finished acyclic (final
hash), finished cycle-reaching (levels pending in this batch, or stored).
`hash(t)` on a leaf returns `t->hash()`; on a finished node, its hash; on
an unseen node it runs a batch:
1. An iterative depth-first walk from `t` over unseen nodes; each frame
   holds the node and its next part. A part that is active, or finished
   cycle-reaching, marks the frame. On pop, an unmarked node gets its exact
   hash (its node parts are all finished acyclic); a marked one becomes
   cycle-reaching (pending) and marks its parent frame.
2. The pending nodes get `D + 1` stored levels each, appended to a
   `std::vector<uint64_t>` at `size_t` offsets, and for `k = 0..D` every
   pending node gets `L_k` from `value_(k-1)` of its parts: the stored
   levels of earlier batches, or of this batch's previous round. Its hash
   is `L_D`.
Each node is walked once per hasher and each part read once per pass. Over
the hasher's lifetime, amortized over the growth of the entry map and the
reallocations of the level vector, all its batches together cost
`O(N + P + D * P_c + D * S)`, and each call `O(1)` expected besides, where
`N` counts the nodes it has hashed (a node with no parts, such as `[]` or
`{}`, still costs an entry), `P` their parts, `P_c` the parts of those
that reach a cycle, and `S` the sorting of looping-arm values (`m log m`
per union of `m` looping arms). Storage is one entry per node and `D + 1`
values per cycle-reaching node; the scratch vectors (`frames_`,
`pending_`, `loopingValues_`) keep their high-water capacity.

---

### Task 1: The hasher

**Files:**
- Create: `include/hermes/Sema/FlowTypeHash.h`
- Create: `lib/Sema/FlowTypeHash.cpp`
- Modify: `lib/Sema/CMakeLists.txt` (add `FlowTypeHash.cpp`; BUCK globs
  `lib/Sema/**/*.cpp`, `BUCK:625`)
- Create: `unittests/IR/FlowTypeHashTest.cpp`
- Modify: `unittests/IR/CMakeLists.txt` (add the test; BUCK globs
  `unittests/**/*.cpp`)

**Interfaces:**
- Consumes: `TypeInfo::equals`, `TypeInfo::hash`, the type classes of
  `FlowContext.h`; `unittests/IR/FlowTypeBuilder.h`, and a local copy of
  `FlowTypeEqualityTest.cpp`'s `canonicalUnion` (`:34-48`), which keeps
  arms as given.
- Produces, in `namespace hermes::flow`:
  - `class StructuralTypeHasher` with `static constexpr unsigned
    kCycleDepth = 16;` and `uint64_t hash(const TypeInfo *t);`, the domain
    and lifetime contract in its comment.
  - `struct StructuralTypeKey { const TypeInfo *type; uint64_t hash; };`
  - `struct StructuralTypeKeyInfo` with `getEmptyKey()`,
    `getTombstoneKey()` (the `DenseMapInfo<const TypeInfo *>` special
    pointers, hash 0), `getHashValue(const StructuralTypeKey &)` (folds
    `hash` to `unsigned`: `(unsigned)(hash ^ (hash >> 32))`) and
    `isEqual(const StructuralTypeKey &, const StructuralTypeKey &)`: same
    pointer; otherwise false if either is a special key or the 64-bit
    hashes differ, else `a.type->equals(b.type)`.

- [ ] **Step 1: Write the tests** in `FlowTypeHashTest.cpp`; each states in
  a comment what it fails on:
  - `ChainInsertsWithoutEquals`: the chain `C_i = {+next: C_(i+1)}`,
    `C_1000 = number`, inserted into a `DenseMap<StructuralTypeKey, size_t,
    CountingKeyInfo>` (helper `insertAndLookUp`), where `CountingKeyInfo`
    derives from `StructuralTypeKeyInfo` and counts the `isEqual` calls
    that reach `equals` (distinct real keys, equal hashes); then each level
    looked up. At most 10 such calls (expected 0; the bound absorbs
    pointer-dependent collisions), and 1001 entries. (Fails when acyclic
    nodes are hashed by levels: about n^2 / 2 calls.)
  - `UniformTupleChainInsertsWithoutEquals`: the chain `T_0 = mixed`,
    `T_(i+1) = [T_i]`, 20,000 tuples high, inserted and looked up the same
    way: at most 10 calls. (Fails when each level's value is the 32-bit
    `llvh::hash_combine` of its label and the value below: `T_11117` and
    `T_12956` hash alike, and so on every 1,839 levels, about 34,000 calls.)
  - `UniformTupleChainHashesApart`: the same chain, 2^18 levels high: all
    hashes distinct, checked without a map. A function of 32 bits iterated
    that often repeats with a probability of about 1 - e^-8. (Fails when
    each level's value is fed to the level above in 32 bits.)
  - `LoopingArmsHashAsASet`: with distinct, unequal `A = {+a: U}` and
    `B = {+b: U}`, where `U` is the canonical union built directly as `[N;
    A, B]`, `[N; B, A]` and `[N; A, B, A2]` with `A2` a distinct copy of
    `A` and `N` = null: the three are equal and hash alike. (Fails when
    looping arms are hashed in order, or without removing duplicates.)
  - `CycleAndUnfoldingHashAlike`: `A = {+n: A}`, `B = {+n: B2}`, `B2 =
    {+n: B}`, `C = {+n: A}`: all equal; hashed in the orders A, B, C and C,
    B, A in two fresh hashers, all six values equal. (Fails when "reaches a
    cycle" is decided by being on one: C would be hashed exactly.)
  - `IndexerPartsAreHashed`: `{[string]: number}` hashes apart from
    `{[number]: number}` and from `{[string]: string}`. (Fails when the
    indexer's key type, or its value type, is left out of the parts.)
  - `FunctionPartsAreHashedInOrder`: `(this: number) => void` and
    `(this: string) => void`, `(number, string) => void` and `(string,
    number) => void`, and `() => number` and `() => string` hash apart, pair
    by pair. (Fails when `this` is left out of the parts, when the
    parameters are hashed as a sorted set, or when the return type is left
    out.)
  - `CycleDepthBoundary`: `X_0 = {+b: X_0}`, `X_k = {+a: X_(k-1)}`, and
    `Y_0 = {+c: Y_0}`, `Y_k = {+a: Y_(k-1)}`: `X_16` and `Y_16` hash apart,
    and `X_17` and `Y_17` (unequal) hash alike, since the hash sees `D + 1
    = 17` levels of nodes that reach a cycle; the second assertion pins the
    stated depth limit. (Fails with `kCycleDepth = 15` on `X_16`/`Y_16`, and
    with `kCycleDepth = 17` on `X_17`/`Y_17`.)
  - `HashDoesNotDependOnOrder`: for seeds 1-20, a random graph (below)
    hashed in three fresh hashers, in creation order, in reverse and in a
    seeded shuffle: equal values per type. (Fails when a later batch reads
    the final hash, not the stored levels, of an earlier cycle-reaching
    node.)
  - `EqualTypesHashAlike`: the same graphs; for every pair of their types,
    `x->info->equals(y->info)` implies equal hashes. Coverage, summed over
    seeds and asserted: at least 20 equal pairs of distinct types for each
    of exact objects with an indexer, tuples, functions with `this`,
    functions without `this` whose parameter names differ, and unions with
    looping arms in another order; and at least 90% of unequal pairs hash
    apart.
  - `DeepChainAndCycle`: a chain and a cycle of 100,000 objects `{+tag:
    lit(i), +next: x}` hash in a Release and an ASan Debug test run without
    overflowing the stack; separately, at most 20 repeated values among
    each set's hashes (uniform 64-bit hashes almost surely give none).
  - `FlowTypeHashDeathTest` (in `#ifndef NDEBUG`): hashing a type that
    reaches an uncanonicalized union, or a null `info`, asserts.
  The random graph: 12 forward types defined over exact objects (variances,
  an indexer), tuples, typed functions (`this` or none, optional and rest
  flags), canonical unions built directly with 1-2 non-looping and 1-3
  looping arms (arms are non-union nodes or leaves), and leaves (`number`,
  `string`, two number literals, one class); parts are drawn from the 12
  and the leaves, so cycles form. Then a second copy whose nodes have the
  same labels and parts pointing into the first copy (equal to the first,
  node by node) but whose function parameters are all renamed (`q0`,
  `q1`, ... against the first copy's `p0`, `p1`, ...), and a third whose
  unions list their looping arms reversed.

- [ ] **Step 2: Implement `StructuralTypeHasher`** in the new files, as
  "The hash" defines; doc comments state the domain, the definitions, the
  consistency argument and the bound of "What it distinguishes". Assert the
  domain where the walk reads a part.

- [ ] **Step 3: Run:** `HermesIRTests` passes, in ASan Debug and Release.

- [ ] **Step 4: Mutations,** each failing the named test, then reverted:
  hash looping arms in arm order (`LoopingArmsHashAsASet`,
  `EqualTypesHashAlike`); keep duplicate looping values
  (`LoopingArmsHashAsASet`); mark only nodes between a back edge's ends
  as cycle-reaching (`CycleAndUnfoldingHashAlike`); hash every node by
  levels (`ChainInsertsWithoutEquals`); read earlier batches' final hashes
  in place of their levels (`CycleAndUnfoldingHashAlike`, whose order A,
  B, C hashes A in an earlier batch than C, and
  `HashDoesNotDependOnOrder`); hash parameter names
  (`EqualTypesHashAlike`); feed each level's value to the level above in
  32 bits (`UniformTupleChainHashesApart`; the parent's 32-bit
  `hash_combine` per level fails `UniformTupleChainInsertsWithoutEquals`);
  leave the indexer key type, and separately its value type, out of the
  parts (`IndexerPartsAreHashed`); leave `this` out, hash the parameters
  as a sorted set, and leave the return type out, each separately
  (`FunctionPartsAreHashedInOrder`); set `kCycleDepth` to 15, and to 17
  (`CycleDepthBoundary`).

- [ ] **Step 5: Commit:** `[SH]: Hash Flow types by their structure`.

### Task 2: Key the dumper and the lowering by the structural hash

**Files:**
- Modify: `lib/Sema/FlowTypesDumper.h`, `lib/Sema/FlowTypesDumper.cpp`
- Modify: `include/hermes/IRGen/FlowTypeLowering.h`,
  `lib/IRGen/FlowTypeLowering.cpp`
- Modify: `unittests/IR/FlowTypeEqualityTest.cpp` (comment only)
- Create: `test/Sema/flow/chain-of-distinct-objects.js`

**Interfaces:**
- Consumes: Task 1's `StructuralTypeHasher`, `StructuralTypeKey`,
  `StructuralTypeKeyInfo`.
- Produces: no new public API. `FlowTypeStructuralInfo` and
  `FlowTypesDumper::TypesDenseMapInfo` are removed.

- [ ] **Step 1: Dumper.** Add a `StructuralTypeHasher hasher_` member;
  `typeNumber_` becomes `llvh::DenseMap<StructuralTypeKey, size_t,
  StructuralTypeKeyInfo>`; `getNumber` keys it with `{type,
  hasher_.hash(type)}`. The same dumper keeps numbering types after
  `printAllTypes`, from `SemContextDumper` and `ASTPrinter`
  (`lib/Sema/SemResolve.cpp:276-296`); the member serves them.

- [ ] **Step 2: Lowering.** Add `flow::StructuralTypeHasher hasher_` and a
  private `flow::StructuralTypeKey keyOf(const flow::TypeInfo *t)`; the
  three structural maps take `flow::StructuralTypeKey` keys with
  `flow::StructuralTypeKeyInfo`; `beginStructuralLowering` computes the key
  once for its find and its `try_emplace`; `finishStructuralLowering`,
  `recordStructuralLowering`, `reachUnion` and `finishUnion` use `keyOf`.
  `loweredUnionTypesByPointer_` stays pointer-keyed and is still probed
  first. Update the comments that say the hash reads immediate children.

- [ ] **Step 3: Comment.** `FlowTypeEqualityTest.WideObjectsWorkBound`'s
  comment says the dumper hashes the objects alike by field count; it now
  hashes them apart (their tags differ): say that `equals` still bounds
  the work when such objects meet in one bucket.

- [ ] **Step 4: Lit test** `chain-of-distinct-objects.js`, a generator run
  by `%hermes` (the form of `test/Sema/flow/deep-alias-cycle-union.js`):
  the issue's chain at n = 3000 plus `function g(y: C0): void {}`. `RUN:
  %hermes %s > %t.js && %hermesc -typed -dump-sema %t.js | %FileCheck
  --match-full-lines %s` checks the numbers the dumper gives the first two
  and the last two chain types (its map decides them), and a second RUN,
  `%hermesc -typed -O0 -emit-binary -out %t.hbc %t.js`, that the lowering
  of `C0` finishes. The comment calls it a compile smoke test of the
  issue's shape at a size the parent cannot finish in reasonable time
  (about 50 minutes in Release, cubic from the facts' 1.79 s at n = 250;
  Task 4 measures the parent at n = 1000); lit enforces no time limit. The
  IR of equal types is checked by `FlowLoweringTest`
  (`RecursiveDedupIsOrderIndependent`), the work bound by
  `ChainInsertsWithoutEquals`. Record its time in ASan Debug (expected
  under 5 s).

- [ ] **Step 5: Run:** `HermesIRTests` and
  `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j16 LIT_FILTER='flow|Flow' ninja
  -j24 -C $B check-hermes` pass. Time `FlowLoweringTest`'s `Deep*` tests
  in Release on the parent and the new build (`DeepCycle` now also runs 17
  hashing rounds over its 100,000 levels): each within 1.5 times the
  parent's time, or below 0.5 s; report the times.

- [ ] **Step 6: Commit:** `[SH]: Key Flow type maps by the structural hash`.

### Task 3: Equivalence (scratch, not committed)

**Files:** none in the checkout; scratch under `/tmp/fth-work`.

- [ ] **Step 1: Builds.** The parent's Release build
  (`/tmp/hermes-build-base-rel-EaQF1a`, from `sl archive` of
  `846590b470cb` in `/tmp/sh-base-846590-src`) and Task 2's head's
  Release build, each with `hermes`, `hermesc`, `shermes` and what
  `check-hermes` needs; and a scratch tree, `sl archive` of Task 2's head,
  built plain Debug (asserts on).
- [ ] **Step 2: Shadow maps (white box).** In the scratch tree, keep next
  to each re-keyed map (the dumper's and the lowering's three) a shadow
  map keyed the old way (`TypesDenseMapInfo`, `FlowTypeStructuralInfo`,
  copied from the parent), and apply every operation to both, including
  the direct write of a reserved IR type into an in-progress entry
  (`beginStructuralLowering`, `lib/IRGen/FlowTypeLowering.cpp:94-95`): each
  find must agree on hit or miss and on the value (raw IR id or number);
  each `try_emplace`/`insert` on whether it inserted and on the value it
  found; each erase on what it erased. Also, before each operation,
  recompute from `_hashImpl` every `TypeInfo::hash` that the old traits
  read for the key (the key's own and, for the lowering, those of its
  return, `this`, parameters, elements, field types and non-looping arms)
  and require each to equal the cached value: no stale old hash.
  `hermes_fatal` on any mismatch with the operation and raw ids, never a
  printed type. Count the operations, the hits on a distinct pointer
  (equal types found through `equals`), and the keys checked.
- [ ] **Step 3: Prove the checks bite.** (a) Mutate the scratch hasher to
  mix a node's own pointer into `L_0`, so equal distinct cycle-reaching
  types hash apart: the shadow check reports a mismatch on a named corpus
  program (a twin of a recursive alias group). (b) A scratch unit test
  hashes a canonical union through `TypeInfo::hash`, calls
  `setCanonicalTypes` again with another non-looping count (two or more
  arms remaining), and probes the lowering with a function whose parameter
  is that union: the staleness check fails. Restore both.
- [ ] **Step 4: Corpus.** (a) The lit suite's typed tests, replayed through
  lit itself (the `check-hermes` command of the new Release's
  `build.ninja`, on the checkout's `test/`, with `--param hermes=`,
  `--param hermesc=` and `--param shermes=` pointing to wrapper scripts
  that record each invocation's arguments, stdout, stderr and exit status,
  then run the real binary), so RUN flags, substitutions, split inputs and
  generated inputs are those of the tests: every test with `-typed` or
  `--typed` in a RUN line, run once with the wrappers on the parent's
  binaries and once on the new Release's, against the same fixture tree
  and lit output directory, so paths agree; the new `chain-of-distinct-objects.js` is left out (the
  parent would take about 50 minutes), its shape covered by (c). (b) The
  same tests under the scratch Debug build: no shadow mismatch, no
  assertion of the hasher's domain. (c) Outside lit, with both Release
  builds and the scratch build, `-typed -dump-sema`, `-typed -O0 -dump-ir`
  and `-typed -O -dump-ir` on: the typed benchmarks
  (`benchmarks/nbody/fully-typed/nbody.js`,
  `benchmarks/octane/richards-typed/richards-typed.js`,
  `benchmarks/raytracer/typed/raytracer.js`,
  `benchmarks/widgets/simple-classes/widgets.js`); the facts' six
  generators at n = 100 and 200; and `/tmp/fth-work/gen.py` seeds 1-5 ×
  2,000 programs (aliases recursive and not, twins of alias groups,
  unfolded copies of recursive aliases, objects with variance and
  indexers, tuples, unions, `?T`, functions with `this`, optional and rest
  params, `T[]`, a generic class over recursive aliases, all used in
  signatures and locals). Deep lit fixtures stay in their own RUN modes
  (a); full IR dumps use only the small inputs of (c). Expected: every
  recorded invocation and every (c) output byte-identical between the
  parent and the new Release, and no shadow mismatch or domain
  assertion. Report per group: programs, successful compilations,
  matching diagnostics, shadow operations, distinct-pointer hits.
- [ ] **Step 5: Unit tests under the shadow build:** `HermesIRTests` of the
  scratch tree, including `FlowLoweringTest.UnionLoweringIsCached` and
  `StaleUnionIsNotCached`, run with the shadow maps: no mismatch.
- [ ] **Step 6: Outcome.** Any stale old hash, shadow mismatch or output
  difference on a production input stops the work before publication and
  is reported with the input and the operation; the decision is the
  owner's. A stale old hash voids the argument that the maps answer alike;
  a shadow mismatch or an output difference is a behavior change.

### Task 4: Time, issues, verification

**Files:** Modify via `dz`: `dz/issues/01a28b21-3303-7de6-a228-055740c1e55b.md`;
Create via `dz`: three new issues.

- [ ] **Step 1: Scaling.** Release, both builds, median `instructions:u` of
  5 runs (`perf stat -e instructions:u`): the six generators of the facts,
  `-dump-sema` and `-emit-binary`, at n = 125, 250, 500, 1000 for the new
  build, and 125, 250 and 500 (chain also 1000) for the parent. Expected:
  the four acyclic chains near linear in the new build; the self-loop
  chain and the ring still cubic past the depth bound.
- [ ] **Step 2: Compile time.** Median `instructions:u` of 11 interleaved
  rounds, `perf stat -e instructions:u hermesc -typed -O -emit-binary FILE
  > /dev/null`, over the typed benchmarks; also `hermesc -O -emit-binary`
  over `benchmarks/octane/*.js` (untyped: should not move). Confirm any
  difference over 0.5% with callgrind (`totals:`/`summary:` line).
- [ ] **Step 3: File three dz issues** (`DZ_AUTHOR="Tzvetan Mikov
  <tmikov@gmail.com>"`, component `compiler`), each with its repro and
  measurements: Sema's generic specialization cache is cubic on deep
  distinct type arguments (`TypeArrayDenseMapInfo`, the generic chain of
  the facts; its keys change after insertion, so a fix needs more than a
  deeper hash); Flow types that reach a cycle hash alike when they agree to
  depth `kCycleDepth` (the self-loop chain and the ring, with the two
  options of "What it distinguishes"); and, found while choosing the
  benchmarks, `hermesc -typed` crashes (exit 139, Release `846590b470cb`,
  already in `-dump-transformed-ast`) on a class field without a type
  annotation, `class P { x; }` (`benchmarks/many-subclasses/many.js`).
- [ ] **Step 4: Close** `01a28b21-3303` with `dz close --as fixed -m -`:
  what the hash reads, the measured scaling, the new issues. Commit with
  the issue files.
- [ ] **Step 5: Full test.** ASan Debug `ASAN_OPTIONS=detect_leaks=0
  LIT_OPTS=-j16 ninja -j24 -C $B check-hermes`: 0 unexpected failures.
  `buck2 test fbsource//xplat/static_h:lit` passes. `arc lint` on the
  changed files: no new issues.

## Review Focus

- A key of the dumper or the lowering that reaches an uncanonicalized
  union after an error-free Sema: the hasher asserts in Debug; Task 3
  checks every input under that assertion.
- An old cached `TypeInfo::hash` of a union that went stale before a
  lookup: it voids the argument that old and new maps answer alike, and
  the parent's map could then miss an equal entry that the new map finds;
  Task 3 checks every old hash operand for staleness on the corpus and
  stops on a hit (Step 6).
- A type hashed in one batch that reaches a cycle-reaching type hashed in
  an earlier batch: `HashDoesNotDependOnOrder` and `CycleAndUnfoldingHashAlike`.
- `isEqual` with the empty or tombstone key, whose hash is 0 like a real
  key's may be: never dereferenced (the special-key check comes first).
- A chain of 100,000 Array specializations or classes (leaves to the
  hasher): `FlowLoweringTest`'s `Deep*` tests pass within the time budget
  of Task 2 Step 5.
