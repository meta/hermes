# IR Type System v2 — Session Handoff

Last updated: 2026-12-23. Purpose: let a fresh session continue the IR type
work without context loss. Read this first, then the docs it points to.

## TL;DR

- **Phases 1–5 are done and green.** Every refined Flow type now lowers to a
  live refined IR type: classes to `classInstance(C)`, `Array<T>` to
  `array(T)`, typed functions to `function(...)`, class constructors to
  `classConstructor(C)` (since deep structural subtyping; before it, the
  constructors of classes with an explicit constructor signature lowered
  to `function(...)` and the others to `object`), tuples to `tuple(...)`,
  indexer-free exact objects to `exactObject(...)`.
  Recursive types through any of these lower, print and run through the
  algebra without diverging.
- The work is a stack of nine local draft commits (see "Commit stack"),
  squashed from the development history on 2026-11-08 and not resubmitted;
  the owner reviews and submits.
- **Phase 6, first step, is done**: `int32`, `uint32` and `uint31` are live
  (`doc/superpowers/specs/2026-12-23-ir-integer-types-design.md`). They change
  no generated code yet.
- **What remains**: the use of the integer types (integer operations and
  unboxed `bits32` values in SH, a range analysis for loop counters, then HBC
  and the JIT), runtime type descriptors, an `Intersection` kind, and the open
  issues listed at the end of this file.
- An external review (Codex) of every commit was addressed; the fixes are
  folded into the squashed commits. See "Codex review" below.
- **Typed FunctionCode is done** (`typed-functioncode-design.md`, FC1–FC10;
  `typed-functioncode-plan.md`): every IR `Function` has `functionCode(S)`
  or `functionCode(untyped)`, its closures are typed from it, and the
  verifier keeps parameters, `this`, the return type and closures within
  it. Local draft commits on D131447051; see "Typed FunctionCode" below.
- **Deep structural subtyping is done** (`deep-structural-subtyping-design.md`,
  DS1–DS16; `deep-structural-subtyping-plan.md`): the IR subtype relation
  is set inclusion and agrees with Flow's cast-free assignability outside
  the recorded merges (DS3), class constructor values have the nominal kind
  `classConstructor(C)`, exact-object fields keep their variance, and the
  trusted narrow on store is gone. Local draft commits; see "Deep
  structural subtyping" below.

## Commit stack (squashed 2026-11-08)

The development history (about 60 commits: task commits, review rounds and
fix sets) was squashed into nine commits, bottom first. Fixes were folded
into the commit that introduced the problem, except where a fix's test needs
a later kind (then it sits in the later commit). The stack was published
on 2026-11-10; the other diffs of the development history were abandoned.

1. `[SH]: Lower Flow classes to IR ClassInstance types` (D112825925):
   `ClassInstance` in `TypeContext` (reserve with superclass, fill,
   id-aware algebra, printing), live lowering of Flow classes, the D2
   consumer audit (verifier, SH, InstSimplify, IREval, Auditor), the SH
   negative cast check fix, lit baselines.
2. `[SH]: Delete dead flow::ArrayType; add BuiltinReceiverKind`
   (D112825921).
3. `[SH]: ClassType provenance; drop array side table` (D112825909).
4. `[SH]: Lower Flow arrays and functions to IR types` (D112825918):
   `Array`/`Function` in `TypeContext`, lowering of `Array<T>`, typed
   functions and class constructors, recursive structural lowering with
   Flow-equality dedup, cycle-safe printing (`^N`), array allocation typing.
5. `[SH]: Lower Flow tuples and exact objects to IR types` (D130912970):
   `Tuple` and
   `ExactObject` in `TypeContext`, their lowering (D7, D8), literal
   allocation typing, the factory/invalidation tests.
6. `[SH]: D9: intersectTy of unrelated types keeps 1st` (D130913111): D9,
   the subset
   rule, the type-algebra law (totality) tests.
7. `[SH]: Narrow compatible function values on store` (D130913112).
8. `[SH]: Look through trusted narrows in stack promotion` (D130913113).
9. `[SH]: Document IR type system v2 Phases 3-5` (D112825922): everything
   under `doc/plans/ir-type/`.

## Document map (all in `doc/plans/ir-type/`)

- `phase3-5-design.md` — the approved design for Phases 3–5 with the binding
  decisions **D1–D10**. Read the decisions first.
- `remaining-plan.md` — the plan that finished Phase 4 (Tasks A1–A5) and
  implemented Phase 5 (B1–B7). Supersedes tasks 7–10 of `phase4-plan.md`.
  Each task has a status line naming the development commit that
  implemented it; those commits were squashed into the stack above.
- `progress.md` — status table and context notes; the "Phase 4" and
  "Phase 5" notes are the detailed record of what landed and why.
- `phase3-plan.md`, `phase4-plan.md` — the earlier task plans (Phase 4 tasks
  1–6 were executed from `phase4-plan.md`).
- `ir-type-system-v2-design.md`, `ir-type-v2-implementation.md` — the
  original 8-phase design and C++ data structures. Their interning algorithm
  (`isLooping` routing, batch reserve/fill) was not used; see D3 below and
  the Phase 4 note in `progress.md`.
- `memory.md` — quick reference for the Phase 1–2 `TypeContext` internals.
- `typed-functioncode-design.md`, `typed-functioncode-plan.md` — typed
  FunctionCode, decisions **FC1–FC10**.
- `deep-structural-subtyping-design.md`, `deep-structural-subtyping-plan.md`
  — deep structural subtyping, decisions **DS1–DS16**; the rulings made
  while building it are recorded in the decisions.

## Decisions (one line each; full text in `phase3-5-design.md`)

- **D1**: refined types flow live end-to-end (IRGen → optimizer → codegen),
  not behind a flag.
- **D2**: codegen and the verifier treat every refined object kind exactly
  like `Object` (sound because refined ⊂ object) until runtime type
  descriptors exist.
- **D3**: recursive types are represented accurately as cycles in the
  type-id graph; lowering breaks cycles (reserve → fill), and since deep
  structural subtyping the subtype relation is co-inductive on them (DS10).
- **D4**: shallow subtyping: classes nominal through the superclass chain;
  arrays, tuples, functions and exact objects equal only to themselves (by
  id) and subtypes of `Object`. Its deferred part is done: deep
  structural subtyping relates functions (variance), exact objects (field
  by field, with variance) and arrays and tuples (equivalent elements),
  and a class extending `Array<T>` is a subtype of the arrays equivalent
  to `array(T)` (DS5–DS7, DS9).
- **D5**: `areDisjoint` is conservative: only unrelated classes and
  refined-vs-primitive are disjoint; distinct structural types overlap.
  Class constructors follow classes, except that two keyed by arrays
  always overlap (DS8).
- **D6**: `ClassInstance` stores its fields and is not interned (one entry per
  class declaration).
- **D7**: an exact object type with an indexer lowers to `object`.
- **D8**: field variance is not part of the IR exact-object type or its key.
  Reversed by DS6: exact-object fields keep their variance, which is part
  of the key.
- **D9**: `intersectTy(a, b)` of two overlapping leaves with no subtype
  relation returns `a` (approximating the meet from above). Fewer pairs
  qualify since deep structural subtyping (DS12).
- **D10**: precise runtime checks of structural kinds require deep
  structural subtyping (Phase 7 depends on it, except for classes). Its
  step 2, deep structural subtyping, is done.

## What landed in Phases 4–5 (file level)

Trust this section and `progress.md` over the plans where they differ.
Deep structural subtyping later changed parts of it (see "Deep structural
subtyping" below): the algebra relates structural types by their
payloads, `narrowToFlowType` no longer narrows on store, exact-object
fields keep their variance, and class constructors lower to
`classConstructor(C)`. The lowering left `ESTreeIRGen` (`[SH]: Make
Flow-to-IR type lowering standalone`): `FlowTypeStructuralInfo`, the
three caches and the `lower*` helpers named below are in
`irgen::FlowTypeLowering` (`include/hermes/IRGen/FlowTypeLowering.h`,
`lib/IRGen/FlowTypeLowering.cpp`), and `ESTreeIRGen::flowTypeToIRType`
forwards to it (`ESTreeIRGen.h:933-939`). `lowerTypedFunction` now
lowers only typed function signatures (`FlowTypeLowering.cpp:114-154`),
a constructor's own code signature among them (`setFunctionTypeFromFlow`,
`ESTreeIRGen-func.cpp:249-255`); it no longer lowers class constructor
values, which are `classConstructor(C)` (`FlowTypeLowering.cpp:337-341`).

### `include/hermes/IR/TypeContext.h`, `lib/IR/TypeContext.cpp`
- Interned factories, each with `reserve*`/`fill*` for recursive shapes and
  accessors: `createArray(elem)` (key: element id), `createFunction(...)`
  (key: full shallow signature; params in `paramArrays_`),
  `createTuple(elems)` (key: ordered element ids, not sorted or deduped),
  `createExactObject(fields)` (key: ordered `(name, type id)` pairs; fields
  share `fieldArrays_` with classes). Every `fill*` copies its input first,
  so inputs may point into the context's own side arrays.
- Algebra: no new rules were needed for the new kinds (the id-aware
  `isLeafSubtypeById`/`areLeafTypesDisjointById` cover every refined kind).
  `intersectLeafTy` implements D9; `intersectTy` keeps `a`'s arm first for
  unions and returns `b` exactly when `isSubsetOf(b, a)`.
- Printing: `print` → `printType` → `printLeaf`, with
  `printStructuralPayload` shared by the four structural kinds. Union
  payloads print their arms. A structural type reached again while its
  payload is printed prints `^N` (N counts enclosing structural types, 1 =
  innermost): `type F = (x: number) => F` is `function(^1)`. Functions print
  only their return type. Forms: `array(T)`, `function(R)`, `tuple(a, b)`,
  `exactObject(x: a, y: b)`.

### `lib/IRGen/`
- `ESTreeIRGen.h`: `FlowTypeStructuralInfo` (DenseMap traits: Flow's
  co-inductive `TypeInfo::equals` plus a hash that mixes in children),
  `loweringInProgress_`, `loweredStructuralTypes_`.
- `ESTreeIRGen-typed-class.cpp`: `lowerArrayClassType`, `lowerTypedFunction`
  (also used for class constructors), `lowerTupleType`,
  `lowerExactObjectType` (D7/D8 comments), all through
  `beginStructuralLowering`/`finishStructuralLowering`/
  `recordStructuralLowering` (lazy reservation + Flow-equality dedup).
- `ESTreeIRGen-expr.cpp`: allocations are trusted-narrowed to their lowered
  type right after creation: typed array literals and
  `$SHBuiltin.objectKeys/Values/Entries` (`array(T)`), tuple literals,
  typed object literals and object rest bindings. The narrow of the
  `Array<T>` prototype back to `object` is gone. `narrowToFlowType` emits a
  `UnionNarrowTrustedInst` for structurally compatible refined types that
  are neither subset of the other.
- `ESTreeIRGen-func.cpp` + `include/hermes/IR/IR.h`, `Instrs.h`: a typed
  function's signature `S` is carried in its FunctionCode type,
  `functionCode(S)`, set by `setFunctionSignature`, which also starts
  `returnType_` at `S`'s return type; `Function::getFunctionType()` derives
  the closure type from it for `CreateFunctionInst` and TypeInference (FC1,
  FC4 in `typed-functioncode-design.md`).

### Flow (`include/hermes/Sema/FlowContext.h`, `lib/Sema/`)
- `flow::ArrayType` deleted; builtin methods keyed by
  `BuiltinReceiverKind {Array, String, Number}`.
- `ClassType::genericClassDecl_`; `isArrayClassType` derives from it; the
  wrapper-keyed array side table is gone.

### Optimizer and backends
- `lib/Optimizer/Scalar/ObjectStackPromotion.cpp`: `collectObjectAliases`
  treats an allocation and the trusted narrows reachable from it as one
  object.
- `lib/Optimizer/Scalar/InstSimplify.cpp`: `===`/`!==` fold uses
  `areDisjoint`; `simplifyThrowIf` passes the invalid types first to
  `intersectTy`.
- `lib/Optimizer/Scalar/Auditor.cpp`: counts every subset of `object` as
  object.
- `lib/BCGen/SH/SH.cpp`: `_typeCastHelper` checks the accepted arms when a
  rejected and an accepted arm can both be objects.

### Tests
- `unittests/IR/TypeContextTest.cpp`: construction, interning,
  reserve/fill, fill-from-own-entries, algebra and printing for every
  kind; `TypeAlgebraTotalityTest` checks 8 laws over all 1764 ordered pairs
  of a 42-type sample (every leaf kind), self-referential entries included.
- Lit: `IRGen/flow/{function-type,function-signature-type,recursive-type,
  tuple-object-type,exact-object-variance-indexer,class-mutual-recursion,
  class-reserved-superclass}.js`,
  `shermes/{recursive-type-exec,checked-cast-refined,
  intersect-unrelated-function-types,function-type-static-field,
  function-type-static-field-nullable,tuple-object-type-exec}.js`,
  `Optimizer/flow/{array-literal-type,tuple-object-literal-type,
  object-stack-promotion-narrow}.js`.
- **Green bar (2026-11-07, end of Phase 5)**: all targets build except
  `mermes` (see What remains); `HermesIRTests` 121, `HermesVMRuntimeTests`
  405, every other unittest binary passes; full lit 4537 expected passes, 6
  expected failures, 345 unsupported, 0 unexpected; `update-lit` changes
  nothing. **After review fix set 3**: `HermesIRTests` 125; full lit 4544
  expected passes, 6 expected failures, 345 unsupported, 0 unexpected.
  **After the publication review (2026-11-10)**: `HermesIRTests` 126; full
  lit 4548 expected passes, 6 expected failures, 345 unsupported, 0
  unexpected; every commit builds and passes on its own.

### Typed FunctionCode (2026-11-13)
One commit per task of `typed-functioncode-plan.md`, bottom first:
- `[SH]: Fix result type of HBCCallWithArgCount` (the latent bug, Task 0).
- `[SH]: Add typed FunctionCode forms to TypeContext`: `createFunctionCode(
  sig)`, `createUntypedFunctionCode()`, `getFunctionCodeSignature`,
  `isUntypedFunctionCode` (FC3).
- `[SH]: Print full IR function signatures` (FC7).
- `[SH]: Carry the signature in the FunctionCode type`:
  `Function::functionType_` deleted, `getFunctionType()` derives the closure
  type, `returnType_` starts at `S`'s return type (FC1, FC2, FC4). A
  constructor compiled by the legacy class lowering (a class expression
  in a typed file) returns the object it constructs, so its signature
  returns `object` (FC2).
- `[SH]: Type generator inner functions`: `LowerGeneratorFunction` replaces
  the inner signature (FC9).
- `[SH]: Type synthesized class functions`: implicit constructors and
  initializers get signatures; `this` comes from the signature (FC10).
- `[SH]: Add untypedFunction for untyped code`: the `untypedFunction`
  object kind, `functionCode(untyped)`, `CreateClassInst` typed from its
  code (FC6).
- `[SH]: Verify signatures of typed functions`: `verifyFunctionSignature`
  in `IRVerifier.cpp` checks that no `Function` has plain `functionCode`
  and, for `functionCode(S)`, the parameter count, the used parameters
  (`undefined` allowed for optional ones, arm by arm, creating no type),
  the used `this` and `returnType_`; `visitReturnInst` checks that no
  returned value is disjoint from `returnType_`;
  `visitBaseCreateCallableInst` checks that every closure
  (`CreateFunctionInst`, `CreateClassInst`) is within its code's closure
  type, looked up with `Function::findFunctionType` so that the verifier
  creates no type (FC5, FC6). `TypeContext::getFunctionParamType`.
  Tests: ten `IRVerifierTest` cases,
  `Optimizer/flow/function-signature-verify.js` (`FuncSigOpts` retyping an
  unused parameter, an optional parameter narrowed to `undefined` at `-O`).

**Green bar (2026-11-13, end of the plan, with the final-review fixes)**:
`HermesIRTests` 144; full lit 4587 expected passes, 6 expected failures,
345 unsupported, 0 unexpected; `update-lit` changes nothing.

### Deep structural subtyping (2026-12-16)
One commit per task of `deep-structural-subtyping-plan.md`, bottom first,
above `[SH]: File dz issues found in review`, `[SH]: Design deep
structural subtyping` and `[SH]: Plan deep structural subtyping`. Review
fixes are `fold:` commits that go into their task's commit when the stack
is squashed; the dz issues filed during the build are `fold:` commits that
go into `[SH]: File dz issues found in review`.
- `[SH]: Make Flow-to-IR type lowering standalone`: `irgen::FlowTypeLowering`
  (`include/hermes/IRGen/FlowTypeLowering.h`) takes the lowering and its
  caches out of `ESTreeIRGen`; D10 moves the strategy for values without
  descriptors to step 3 (DS15, DS14).
- `[SH]: Make Flow assignability relation standalone`:
  `flow::FlowRelation` (`include/hermes/Sema/FlowRelation.h`) takes
  `canAFlowIntoB` and `canAOverrideB` out of `FlowChecker` (DS15).
- `[SH]: Reject flows that lose omittable params`: a function flows into a
  type whose callers may omit a parameter only if the source may omit it
  too, and every parameter a flow drops must be omittable; a callback's
  unannotated identifier parameters take the optional flag from the
  contextual type (an unannotated destructuring parameter keeps its own);
  TypedLib's `Map.forEach` and `Set.forEach` callbacks take required
  parameters (DS4).
- `[SH]: Flag omittable IR signature params optional`: `createFunction`
  and `fillFunction` flag a required parameter whose type includes
  `undefined` optional; the verifier checks it (DS4).
- `[SH]: Lower Flow empty to NoType` (DS3).
- `[SH]: Test lowering order of recursive types`:
  `FlowLoweringTest.RecursiveDedupIsOrderIndependent`; dz `01a1c623-7eed`
  closed, no order dependence (DS9).
- `[SH]: Add the deep subtyping differential test`:
  `DeepSubtypeDifferentialTest`, with `FlowTypeBuilder`, `RandomFlowTypes`
  and the oracle's normalization `FlowNormalizer` (DS16).
- `[SH]: Add the classConstructor IR type kind`: `TypeKind::ClassConstructor`
  and its nominal algebra (DS8).
- `[SH]: Type class constructor values nominally`: Flow's `ClassConstructor`
  lowers to `classConstructor(C)`; the constructor mark on `Function` types
  its closures; the FC5 closure rule and the IR hash read it (DS8).
- `[SH]: Deep subtyping for functions and arrays`: the co-inductive engine
  (`lib/IR/TypeContextSubtype.cpp`: `SubtypeQuery` with reuse in Tarjan
  form, the memo, the pre-filter, answers by id on unfilled entries) for
  functions, arrays and tuples, deciding its pairs on a work stack of its
  own, not by recursion (DS10 "Depth"); union, intersection and
  `isProperSubsetOf` respect equivalence (DS5, DS7, DS9–DS11).
- `[SH]: Deep subtyping for objects and array classes`: exact objects
  (fields still invariant), classes extending `Array<T>`, constructors
  keyed by arrays (DS6–DS8).
- `[SH]: Add field variance to IR exact objects`: `ObjectFieldVariance` in
  the field record and the intern key, printing, lowering and the field
  rule; reverses D8 (DS6).
- `[SH]: Remove the trusted narrow on store`: `narrowToFlowType` no longer
  narrows on store; a store of a pair that Flow accepts only with a checked
  cast (for-of and destructuring targets, destructuring defaults) gets that
  cast; class field initializers check their stored value; a typed value
  with a destructuring or parameter default is narrowed by `undefined`
  before the merge, unless it can only be `undefined` (DS12).
- `[SH]: Document deep structural subtyping`: these documents and a note on
  dz `01a1d4ff-efd8`.

**Green bar (2026-12-16, the whole stack with the fixes of the final and
Codex code reviews; the documents change no code)**: `HermesIRTests` 191
(144 before this work), `HermesOptimizerTests` 40; full lit
(`LIT_OPTS=-j12`) 4769 expected passes, 6 expected failures, 356
unsupported, 0 unexpected (4700, 6, 356 and 0 before); `update-lit`
changes nothing.

## Publication review (2026-11-10)

Before publishing, an independent reviewer read each of the nine commits.
No design or code problem was found. Commit-message and doc corrections
were made, and every reviewer nit and follow-up was fixed and folded into
the commit it belongs to:
- `isLeafSubtype`/`areLeafKindsDisjoint` assert that neither kind is
  refined; `IRBuilder::createLoadParentNoTrapsInst` asserts that the
  operand is a subset of `object`.
- One copy of the `Array` generic Decl (in `FlowContext`).
- Both `flowTypeToIRType` overloads recognize `Array<T>` in the Class arm;
  typed async and generator closures carry their function type;
  `getRawIdForTest` is gone (`getRawId` is public).
- Object rest bindings are narrowed once (see the open issues below).
- Exact-object field names that are not identifiers print quoted.
- The store narrow in `narrowToFlowType` has a source location.
- New tests: storing a narrowed object as a value keeps its allocation;
  the narrow chain and the exact-object store narrow are tested without
  rest bindings (readonly-field covariance, `{+x: number | string}`).
Skipped: making `isSubsetOf(t, object)` exclude `NoType` at its six
consumer sites. `NoType` values only occur in unreachable code there, so
any answer is sound, and excluding it in the verifier would reject valid
unreachable IR.

## Codex review (2026-11-07)

An external reviewer (Codex) reviewed every commit of the stack (its
report lived on a machine that has since been released). The fixes
(new tests, comment and doc corrections, and one real fix) were made as three
fix sets and are now folded into the squashed commits they belong to.

Outcomes:
- The one BLOCKER (the tuple/object exec test passed without the lowering)
  was refuted: the same commit's `IRGen/flow/tuple-object-type.js` baseline
  fails without it, and the exec test now also checks the IR.
- Class superclass reservation: the class arm of
  `flowTypeToIRType` used to reserve a class with no superclass and lower
  its fields before filling it, so unions inside cached structural types
  could keep a subclass arm beside its superclass, and their IR type
  depended on lowering order. The superclass is now lowered first and
  passed to `reserveClassInstance(superClass)`.
- Accepted limitation: every `fill*`
  that takes a list copies it before appending it to a side array, so the
  list may point into the context's own entries. The tests of that
  (`ClassInstanceFillFromOwnFields`, `ExactObjectFillFromOwnFields`,
  `FunctionFillFromOwnParams`; `fillTuple` has none) cannot fail on
  libstdc++ when the copy is removed, because libstdc++ tolerates the
  self-range `vector::insert`; only a `_GLIBCXX_DEBUG` build detects it.
- The commit-message findings were corrected in the squash. The wrong header
  path in `phase4-plan.md` is left as is: the plans are records.

## Working conventions (this environment)

- **Machine**: a Linux devserver; the checkout is `/data/repos/fbsource`
  (Sapling on EdenFS). Project: `xplat/static_h`.
- **Build dir outside the checkout**: never build inside EdenFS. The current
  build is `B=/data/users/tmikov/irtype/build-asan` (ASan+Debug, `-O1`,
  configured with the flags in `CLAUDE.md`). Scratch files go under
  `/data/users/tmikov/irtype/work/`.
- **Compiler**: on on-demand devservers configure with clang
  (`-DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par`); gcc configure fails
  there.
- **Build**: `ninja -C $B -j64 shermes hermes HermesIRTests` while
  iterating; `ninja -C $B -j64` (no target) for a full build.
- **Unit tests**: `ASAN_OPTIONS=detect_leaks=0
  $B/unittests/IR/HermesIRTests --gtest_filter='TypeContextTest.*'`.
- **Lit** runs multi-process (~30 s for the full suite on a large box):
  `ASAN_OPTIONS=detect_leaks=0 ninja -C $B check-hermes`; filter with
  `LIT_FILTER=<regex>`. `check-hermes` also runs the gtest binaries, so new
  unit tests raise the lit pass count. Known flake:
  `shermes/regress-bigint-type-inference.js` may abort with "Resource
  temporarily unavailable" while starting a thread; rerun it.
- **`update-lit` workflow**: `ASAN_OPTIONS=detect_leaks=0 ninja -C $B
  update-lit` regenerates `%FileCheckOrRegen` baselines. Run it only after
  you know why each test fails, then read `sl diff` of every changed test
  and revert anything you cannot explain. A clean run leaves `sl status`
  empty.
- **Recursive-type programs** run under `timeout 60`: the failure mode before
  a fix is unbounded recursion.
- **Format**: `arc f` on touched `.cpp`/`.h`.
- **Source control**: commit explicit paths only. Fold a fix into the commit
  it fixes (`sl amend`, `sl amend --to`, `sl histedit --plan`) when that is
  where it belongs; do not `jf submit` without the owner asking. Commit
  messages use the Meta format (`[SH]: subject` ≤ 50 chars, Summary, Test
  Plan with how each new test failed before the change, `Reviewers:
  #hermes`).
- **Evidence**: follow `DESIGN-PRINCIPLES.md`: cite code for every claim,
  build the counterexample before calling something unreachable, and show
  every new test failing without its change (or under a named mutation).

## Gotchas learned

- **`StoreFrameInst` is strict**: the verifier requires `isSubsetOf(value,
  variable)`. A slot typed with a refined type rejects a value typed
  `object` or an unrelated refined type. Type the value (narrow the
  allocation, or cast where Flow requires a cast) rather than widening
  slots.
- **No narrow on store** (DS12): `narrowToFlowType` emits a
  `CheckedTypeCastInst` when the value's IR type is a superset of the
  target's, or overlaps it while Flow needs a cast for the flow. A value
  disjoint from its target, or neither a subset nor a superset of it where
  Flow needs no cast, reports an internal error. Such an error is an IR
  bug: every pair Flow accepts without a cast is an IR subset (DS1).
- **D9 argument order**: `intersectTy(a, b)` is a subset of `a`, not
  necessarily of `b`. Callers pass the type they keep first (cast/narrow
  target, pre-pass type, invalid-types set). Emptiness (`isNoType()`) does
  not depend on order.
- **Passes that rewrite a value's type in place** (rather than typing a new
  value) must keep the new type a subset of the old one, because other users
  rely on it. With D9 an intersection need not be, so the old type must be
  the first operand. TypeInference's `checkAndSetPrePassType` does this: it
  writes `intersectTy(prePassType, inferred)` onto the value, a subset of
  the type it had before the pass. `LowerNanBoxedUnionNarrowT` (SH and
  `facebook/Mins` copies) also rewrites in place but has no caller, so no
  commit in the stack changes it.
- **`UnionNarrowTrustedInst` must be looked through by escape analyses.**
  Typed allocations are now followed by a trusted narrow; a pass that treats
  the narrow as an escape loses the allocation (see
  `ObjectStackPromotion`'s `collectObjectAliases`).
- **Reserved entries**: for the structural kinds (array, function, tuple,
  exact object) kind and id are valid immediately, the payload only after
  `fill*`, and each entry is filled once (asserted). The algebra may run on
  an unfilled entry: a comparison that needs its payload answers by id and
  is unresolved, so it is never memoized and never makes two types
  disjoint (DS10); the deep answer appears after the fill, and a union
  built before the fill may keep an arm that a later one drops (the two
  are equivalent, DS9). A class is reserved with its superclass
  (`reserveClassInstance(superClass)`): kind, id and superclass are valid
  at reserve, and its chain (`isSubclass`, DS7's array at the end of it)
  is exact before the fill; name and fields only after
  `fillClassInstance`. `ReservedUnfilledEntriesInAlgebra`,
  `ClassInstanceReservedWithSuperclass` and `DeepSubtypeTest`'s
  `UnfilledEntries` pin this.
- **Write-only fields** (DS6; replaces the D8 constraint): the type of an
  invariant or read-only exact-object field bounds what the field holds,
  that of a write-only field does not. Never bound a value by a write-only
  field's type (IRGen's `nonPointer` flag of `PrStoreInst` leaves them
  out).
- **Ids are not canonical** (DS9): several ids can denote one type. Use
  `TypeContext::equivalent` where "the same type" is meant; `==` is only a
  fast path.
- **Accessor invalidation**: `getClassFields`, `getExactObjectFields`,
  `getTupleElements`, `getFunctionParams` return views into side arrays that
  creation/fill and union creation can reallocate. Copy before creating
  types.
- **Flow hashes are shallow**: `TypeInfo::hash` reads only the node, so
  every function of one arity (and every tuple of one length) collides;
  `FlowTypeStructuralInfo` mixes in the children.
- **The SH backend checks every refined kind as `_sh_ljs_is_object`**, so a
  cast whose rejected and accepted arms can both be objects must check the
  accepted arms.
- **`UnionNarrowTrustedInst`/`CheckedTypeCastInst` verifiers are
  permissive**, so a wrong narrow does not fail verification; it shows up as
  a miscompile at `-O`.
- **Stale clangd diagnostics** after header edits: a real build is the
  source of truth.

## What remains

Deep structural subtyping (function variance, exact-object depth subtyping
with variance; deferred by D4) is done: see "Deep structural subtyping"
above. The trusted narrow on store is deleted, D8 is reversed and D9
applies to fewer pairs.

**Use of the integer types** (Phase 6). Nothing reads `int32`, `uint32` and
`uint31` yet. "What comes next" in
`doc/superpowers/specs/2026-12-23-ir-integer-types-design.md` lists the steps:
integer operations and unboxed `bits32` values in SH, a range analysis for loop
counters, then HBC and the JIT.

Out of scope (from `remaining-plan.md`):
- **Runtime type descriptors**, so codegen can check refined kinds precisely
  instead of as `object` (relaxing D2). Constrained by **D10**: precise checks
  of structural kinds (functions, exact objects, arrays, tuples) need deep
  structural subtyping first, which is now done; on the shallow relation
  they would have rejected valid values. The strategy for values without
  descriptors is chosen with the structural checks, not before them (D10
  step 3; DS14 in `deep-structural-subtyping-design.md`). Class checks are
  nominal and needed no deep subtyping. Order: class checks; deep
  subtyping (this stack); then, with D10 step 3, the strategy for values
  without descriptors and the structural checks. Before a structural check
  exists, every recorded merge of DS3 that it depends on must go.
- **An `Intersection` type kind** (the exact meet of two overlapping,
  unrelated types); it would replace D9.
- **Canonical ids for recursive types** (dz `01a27822-f6b9`, DS9). Several
  ids can denote one type; every type operation respects equivalence, so
  duplicates cost only printing differences and missed `==` fast paths.
  (Flow-equal types already share an id.)

Open issues, filed in `dz/` (`dz show <id>`):
- `01a1c623-785b`: at `-O`, after a class instance is scalar-replaced, the
  `LoadFrameInst` of its prototype (`?P.prototype`) stays behind unused.
- `01a1c623-7bb6`: the program wrapper's `exports` argument `{}` is typed
  `exactObject()`, so every typed IRGen dump has a narrow on it.
- `01a1c623-822f`: home objects (`?P.prototype`, `?Array.prototype`) print as
  `classInstance()` with an empty name, in `-dump-ir` and `-dump-lir`.
- `01a1c623-8582`: `mermes` (`tools/facebook/mermes`) does not link (missing
  `hermesHBCBackend`). Not caused by this work; it makes a target-less
  `ninja` exit non-zero.
- `01a1cbc6-2a5b`: `new` through an untyped callee (`new C()` with
  `C: any`) of a typed class allocates a plain object, not the class's
  typed layout or, for classes deriving from `Array`, a fast array;
  predates this work.
- `01a1d499-164a`: a class expression in a typed file is lowered by the
  legacy class path, but its typed constructor stores fields by layout slot
  into the plain object the legacy constructor allocates; predates this
  work.
- `01a1d4ff-efd8`: the verifier checks that no `ReturnInst` operand is
  disjoint from `returnType_`, but not that it is within it. One producer
  returns an overlapping value outside it today: a typed async outer
  function at `-O0` returns `spawnAsync`'s `any` under an `object` return
  type. The second, `widen` in `Optimizer/flow/tuple-object-literal-type.js`,
  returned an `exactObject(x: number)` value under a declared
  `exactObject(x: string|number)`; since DS6 (`[SH]: Add field variance to
  IR exact objects`) its declared type is `exactObject(+x: string|number)`,
  of which the value is a subtype (its `-O0` dump), and at `-O`
  TypeInference infers its `returnType_` as `exactObject(x: number)` (the
  test's line 106).
- `01a1cb5b-f083`: typed mode has no promise or generator types. For an
  async function or a generator, the return type of the Flow
  `TypedFunctionType` is the annotation (the promise's value type, or the
  generator's return value), and that of the IR `Function` type is the type
  of a call. A call is `mixed` in Flow (`FlowContext::getCallResultType`)
  and `object` in the IR (`FlowTypeLowering::lowerTypedFunction`) until
  real types exist. So two async (or two generator) IR signatures are
  related regardless of their annotations, which Flow compares: a recorded
  merge (DS13 in `deep-structural-subtyping-design.md`; the note after D10
  in `phase3-5-design.md`), which must go before any precise runtime check
  of such a signature exists.

Filed during deep structural subtyping (open):
- `01a27822-f6b9`: canonical IR type ids for recursive types (task; see
  "What remains").
- `01a27f63-dd95`: in the default `HEAP_HV_64` build, SH typed property
  stores of numbers and booleans pick a helper with no write barrier from
  the stored value's type alone, so they skip the GC barrier when the old
  value can be a pointer (a `number | string` field, or one written
  through `{-x: number}`). Predates this work.
- `01a27fac-4844`: `Array<T>.push` is typed `any`, so its arguments are
  never checked against `T`.
- `01a27feb-e3a1`: typed for-of over a tuple or an `Array<T>` subclass
  compiles but throws "iterator method is not callable" at run time.
- `01a27feb-e6c2`: the checker requires a for-of member target to have
  exactly the element type, so `for (c.h of arr)` is rejected where
  `[c.h] = t` and `c.h = arr[0]` are accepted, with a checked cast where
  needed (task; it rejects programs, not a soundness issue).
- `01a27d55-7c16`: a generic class with a static field holding one of its
  own specializations, used through a subclass of another
  specialization, miscompiles (a failed checked cast at `-O0`, an IR
  verifier failure at `-O`).
- `01a27833-c96c`: typed `new c()`, with `c` a class-constructor variable
  holding a subclass constructor, allocates the static class and never
  runs the subclass's constructor at `-O`. `classConstructor(C)` types
  `c` correctly but does not change the allocation.
- `01a27b2d-d376`: the three-file typed raytracer benchmark
  (`benchmarks/raytracer/typed`) no longer type-checks (`c_ptr === 0` in
  `asciiz.js`); `raytracer.js` alone compiles (task).
- `01a2817a-8109`: Flow's `canAFlowIntoB` has no depth bound and
  overflows the stack on two long read-only cycles (from 220 types in a
  Release `hermesc`). Predates this work; the IR relation, which
  overflowed on the same shape, now decides its pairs on a work stack
  (DS10 "Depth").
- `01a2817a-841a`: Flow's `TypeInfo::equals` takes about 100 s (Release)
  on a recursive union of 25 variants that list the recursive field
  first, 0.03 s with it last. Predates this work.
- `01a2817a-ac81`: the IR type printer prints a type reached along several
  paths once per path, so `-dump-ir` of that union writes over 4 GB
  (debug output only). Predates this work.

Closed: `01a1c623-7eed` asked whether recursive-type dedup is
order-dependent. `[SH]: Test lowering order of recursive types` lowers
Flow-equal recursive types in both orders
(`FlowLoweringTest.RecursiveDedupIsOrderIndependent`) and found no order
dependence; closed as wontfix. (A different order dependence, of class
unions inside cached structural types, was real and is fixed in "Lower
Flow classes to IR ClassInstance types".)

Fixed after the review, following `typed-mode-bugs-plan.md`:
- `01a1c623-71c5` (typed parameters of async and generator functions
  failed IR verification after `LowerGeneratorFunction`): fixed by "Keep
  param types when lowering generators".
- `01a1c623-6e9a` (a call to a typed async or generator function was typed
  with the annotated return type: a promise held in a `number` binding, and
  a generator call failed verification at `-O`): fixed by "Type
  async/generator calls as mixed/object".
- `01a1c623-7516` (`new Array<number>()` allocated a typed object, not an
  array, and `push` on it aborted): fixed by "Allocate fast arrays for new
  Array<T>()". Instances of `Array<T>` and of classes deriving from it are
  fast arrays; the FlowChecker rejects such classes with stored instance
  fields.
- `01a1cea0-0d4c` (the implicit constructor of a typed class forwarded an
  inherited rest parameter as one argument, and typed forwarded optional
  parameters without `undefined`): fixed by "Fix implicit typed ctor param
  forwarding". With a rest parameter, all arguments are copied into an
  array and applied to the super constructor.

The redundant double narrow of an object rest binding whose type equals a
recursive alias is fixed: FlowChecker records the rest type on the
`RestElementNode`, and IRGen narrows the allocation once, to its lowered
Flow type.

## How to resume

1. Read `phase3-5-design.md` (D1–D10), this file, and the Phase 4/5 notes in
   `progress.md`.
2. Check the stack: `sl log -r 'draft() & ::.' -T '{node|short}
   {desc|firstline}\n'` from the checkout that holds the stack.
3. Check the green bar: `ninja -C $B -j64 shermes hermes HermesIRTests
   HermesOptimizerTests`, `HermesIRTests`, `HermesOptimizerTests`
   (`$B/unittests/Optimizer/HermesOptimizerTests`), `ninja -C $B
   check-hermes`: expect the counts of the latest **Green bar** entry
   above, 0 unexpected.
4. New work starts with a design decision or plan of its own. Deep
   structural subtyping (D4's deferred part) is done; what is next is in
   "What remains".
