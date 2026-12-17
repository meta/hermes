# Deep Structural Subtyping Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use
> superpowers:subagent-driven-development to implement this plan
> task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the IR's structural kinds (`Function`, `ExactObject`, `Tuple`,
`Array`) a subtype relation that is set inclusion and agrees with Flow's
cast-free assignability, give class constructor values a nominal kind, and
remove the trusted narrow on store.

**Architecture:** Lowering and Flow's relation become standalone components
that a unit test can drive. Flow gains the omittable-parameter rule; IR
signatures get canonical optional flags. `TypeContext` gains the
`classConstructor` kind, an unfilled mark on reserved entries, and a
co-inductive subtype engine (query-local reuse in Tarjan form, a memo of
finished top-level results, a pre-filter) behind the existing hook
`isLeafSubtypeById`; union and intersection respect equivalence.
Exact-object fields get variance. A differential unit test compares the IR
relation with Flow's on lowered pairs.

**Tech Stack:** C++17; `lib/IR` (`TypeContext`), `lib/IRGen`, `lib/Sema`
(`FlowChecker`), gtest (`HermesIRTests`, `HermesOptimizerTests`), lit with
`%FileCheckOrRegen`.

**Spec:** [deep-structural-subtyping-design.md](deep-structural-subtyping-design.md)
(DS1–DS16, "Implementation steps", "Test strategy"). Context: D1–D10 in
[phase3-5-design.md](phase3-5-design.md), FC1–FC10 in
[typed-functioncode-design.md](typed-functioncode-design.md),
[HANDOFF.md](HANDOFF.md), `DESIGN-PRINCIPLES.md`.

**State at time of writing:** stack top `220e48ce612e` "[SH]: Design deep
structural subtyping" (documentation only) on `d882b0fe0a98`. Every line
number below is at that revision, verified by reading. Green bar
(`$B/check.log` of that tree): `HermesIRTests` 144 tests; `check-hermes`
4700 expected passes, 6 expected failures, 356 unsupported, 0 unexpected.

## Global Constraints

- "An IR type denotes a set of runtime values; IR subtyping is set
  inclusion." "Lowering Flow→IR is monotone: if Flow lets `A` flow into `B`
  without a cast, then `lower(A) ⊆ lower(B)`." (DS1)
- "`lower(A) <: lower(B)` iff `canAFlowIntoB(A, B).canFlowWithoutCast()`,
  except on recorded merges (DS3). Pairs that Flow accepts only with a
  checked cast are not IR subtypes. They keep their `CheckedTypeCastInst`."
  (DS2) Arity changes are such pairs.
- Recorded merges (DS3), the only places the IR may be looser than Flow:
  literals → base kind; `CPtr` and native functions → `number`; exact
  objects with an indexer → `object`; async and generator return
  annotations → `object` (DS13); signatures whose rest parameter is not an
  array. Same-set merges: `any`/`mixed` → `any`; union absorption; omittable
  parameters flagged optional. `empty` lowers to `NoType`.
- "`x?: T` means a caller may leave the argument out. The parameter's type
  is `T`." "A parameter is omittable iff it is optional or `void` flows into
  its type." "In an IR signature a parameter is optional iff it is
  omittable." "The type stays as written: `undefined` is not stripped."
  (DS4)
- Owner-confirmed (2026-12-15): the per-position rule rejects
  `a(x: number, {v})` flowing into `b(x = 1, {v})`'s type, and requiring
  every dropped parameter to be omittable rejects `m(x = 1, {v})` overriding
  `m()`; both are kept.
- "Ids are representations of types, and several ids can denote the same
  set." "Where an operation must choose among equivalent operands or arms,
  it keeps the smallest id, the representative." Invariant positions
  compare with `≡`; "There is no separate structural equality and no second
  recursive algorithm." (DS9)
- An unfilled reserved entry "answers by id"; such an answer "is
  unresolved: neither it nor any query that depends on it is memoized, and
  it never establishes that two types are unrelated for a disjointness
  rule." "`TypeContext` memoizes the results of finished top-level
  queries." (DS10)
- Budget: "no measurable compile-time regression, under 1% on Octane
  (`benchmarks/octane`) and the typed benchmarks
  (`benchmarks/nbody/fully-typed`, `benchmarks/raytracer/typed`,
  `benchmarks/octane/richards-typed`), and time linear in the input on a
  recursive-type stress test", linear measured in pair states (DS10).
- The algebra stays `const` (memo is `mutable`) and the relation creates no
  type entry: the verifier calls `isSubsetOf` and must create no type (FC5).
- One relation: optimizer, verifier and future runtime checks share
  `isSubsetOf` (anti-goal "A second relation"). The engine reuses the union
  and leaf rules of `isSubsetOf`; it does not copy them.
- No runtime change: casts to refined kinds keep checking object-ness only
  (D2); `areDisjoint` stays D5 except DS8's class-constructor rule.
- `untypedFunction` stays unrelated to every `Function` (FC6);
  `classConstructor(C)` is an object kind, unrelated to every `Function(S)`.
- Out of scope: runtime checks and descriptors, values without descriptors
  (DS14), publishing inferred return types, `Promise<T>`/generator types,
  literal IR types, indexer types, tuple variance, canonical ids
  (dz `01a27822-f6b9`), the `new c()` allocation bug (dz `01a27833-c96c`).

## Conventions

- **Build dir:** `B=$(sed -n 's/^BUILD_DIR=//p'
  /data/users/tmikov/scratch/irtype-work/deepsub-builddir.txt)` (clang,
  ASan+Debug, `-O1`, outside the checkout). Never build inside the checkout.
  One build at a time.
- **Build:** `ninja -C $B shermes hermes hermesc HermesIRTests HermesOptimizerTests`.
- **Unit tests:** `ASAN_OPTIONS=detect_leaks=0 $B/unittests/IR/HermesIRTests
  --gtest_filter=<filter>`; `$B/unittests/Optimizer/HermesOptimizerTests`.
- **Lit:** `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j12 ninja -C $B check-hermes`,
  scoped with `LIT_FILTER=<regex>`. `-j12`: the default parallelism hits
  thread-creation EAGAIN aborts on this host; rerun such a failure alone
  before suspecting the code. `check-hermes` also runs the gtest binaries.
- **Baselines:** `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j12 ninja -C $B
  update-lit` only after each failure is understood; read `sl diff` of every
  changed test and revert what the task does not explain. Hand-written
  `%FileCheck` tests are edited by hand; each task lists the ones it touches.
- **Compile time (DS10):** Release build `R=/data/users/tmikov/scratch/irtype-work/deepsub-release`:
  `cmake -S /data/users/tmikov/review-1/xplat/static_h -B $R -G Ninja
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`, then `ninja -C $R hermesc`. **Before Task 1**,
  record the baseline: for each `benchmarks/octane/*.js` (`hermesc -O`) and
  for `benchmarks/nbody/fully-typed/nbody.js`,
  `benchmarks/octane/richards-typed/richards-typed.js` and
  `benchmarks/raytracer/typed/raytracer.js` (`hermesc -typed -O`), the
  median `task-clock` of 11 separate runs of `perf stat -x, -e task-clock
  $R/bin/hermesc ... -emit-binary > /dev/null` (`perf stat -r` reports the
  mean; `-out=/dev/null` fails, the driver writes a sibling temporary file,
  `OutputStream.h:33-40`), into
  `/data/users/tmikov/scratch/irtype-work/deepsub-compile-baseline.txt`.
  The typed raytracer is measured as `raytracer.js` alone (it compiles,
  with three warnings) and labeled so in every table; the three-file
  program is recorded as unmeasured: it does not compile at this
  revision (`asciiz.js:23, 33`: "`===` cannot be applied to c_ptr and 0"),
  and `hermesc` rejects several files that are not CommonJS modules.
  Tasks 10 and 13 rebuild `$R` and compare (budget: each median within 1%).
  As built (ruling, DS10): `task-clock` medians move by several percent
  from run to run on this host and cannot resolve 1%, so the measure is
  `instructions:u` (medians of 11 interleaved rounds, run-to-run under
  0.01%), with `task-clock` or wall-clock medians as secondary evidence.
- **Recursive types** run under `timeout 60`.
- **New unit-test sources** are added to `unittests/IR/CMakeLists.txt:6-17`
  (or `unittests/Optimizer/CMakeLists.txt:6-11`); new library sources to
  `lib/CMakeLists.txt:41-62` or `lib/Sema/CMakeLists.txt:6-20`. BUCK globs
  them (`BUCK:622-640`, `:1692-1693`). New public headers go under
  `include/hermes/IRGen/` and `include/hermes/Sema/`.
- **Format/lint:** `arc f` on touched `.cpp`/`.h`; `arc lint` clean.
- **Commits:** one per task, explicit paths (`sl add` new files first),
  Meta format: `[SH]: subject` (≤ 50 chars), Summary, Test Plan (each new
  test, how it failed before the change or under the named mutation, the
  baseline changes and why, green-bar counts), `Reviewers: #hermes`. Review
  fixes are folded into the task's own commit while it is on top. Never
  `jf submit`.
- **Evidence** (DESIGN-PRINCIPLES.md §6): run every new test against the
  unchanged code or under the named mutation, record the failure, restore.
  A mutation must not be masked by another guard (e.g. a predicate that
  the pre-filter decides is mutated in `prefilterRejects`, its one
  definition, the rules only asserting it; or the test counts walks).

## Review Focus

1. **Unions of function types whose parameters are related classes**
   (`((x: Animal) => void) | ((x: Dog) => void)`). With contravariance
   the union must keep `(x: Dog) => void`, the supertype; an engine or
   normalization that applies covariance silently drops the wider arm.
   Tests: Task 10 `DeepSubtypeTest.ContravariantUnionAbsorption` (the
   union operation) and `test/shermes/deep-subtype-function-union.js` (a
   union annotation lowered by IRGen and a conditional joined by
   TypeInference, both at `-O`).
2. **Inherited static methods called through a subclass** (`B.s()` with
   `s` declared on `A`): `s`'s `this` is `classConstructor(A)` and receives
   `B`'s constructor; `-verify-ir` at `-O0` and `-O` must pass and the
   program must print the right value. Test: Task 9
   `test/shermes/class-constructor-type.js`.
3. **Recursive tagged unions whose variants differ only in a literal tag**
   (DS9's `Expr` shape) in a real program at `-O0` and `-O`: two equivalent
   ids from lowering; normalization must keep one, and the program must run
   correctly. Test: Task 11 `test/shermes/deep-subtype-tagged-union-exec.js`.
4. **Nullable, `void`-union, `any` and `mixed` parameters** in functions
   that flow into optional-parameter function types: accepted cast-free by
   the new Flow rule where omittable (Task 3 `optional-param-flow.js`:
   `void`-union, `any`, `mixed`), canonical in the IR signature (Task 4
   `omittable-param-signature.js`, `-O0` dump: nullable, `void`-union,
   `any`, `mixed`). Only the nullable parameter is run, flowing into
   `(x?: number) => number`, and verified at `-O`: Task 4
   `test/shermes/omittable-param-flow-exec.js`.
5. **A class extending `Array<T>` stored into a `T[]` slot and used at
   `-O`** (DS7): no narrow after Task 11, verification passes, values
   correct. `test/shermes/typed-new-array.js` already stores such pairs
   (`const a: number[] = this;` at `:23, 34, 38`, `const a: number[] = f;`
   with `f: Foo` at `:59`) and runs them at `-O0` and `-O` with
   `-verify-ir -exec` (`:8-10`), so Task 13's "full lit is the evidence"
   covers their behavior; it checks no IR. Test: Task 11
   `test/shermes/deep-subtype-array-subclass.js` stays: it checks the IR
   types (no narrow) and adds a static-field store.

**Order and split vs. the spec's steps.** Step 1 is two tasks (1, 2), step
2 two (3, 4), step 6 two (8, 9), step 7 two (10, 11): each half can be
rejected alone. Step 7 is split after functions, not before: the memo and
invalidation tests need a covariant position, and arrays and tuples are
invariant (an assumption is always re-checked in the reverse direction
inside the same query), so the engine lands with functions. Step 10's code
comments move into the task whose behavior makes them false; Task 14 keeps
the design documents, `HANDOFF.md` and dz.

---

### Task 1: Standalone Flow-to-IR lowering (DS15, part 1)

No behavior change; `update-lit` changes nothing. Also moves the strategy
for values without descriptors to D10 step 3 (DS14), as spec step 1 says.

**Files:**
- Create: `include/hermes/IRGen/FlowTypeLowering.h`,
  `lib/IRGen/FlowTypeLowering.cpp` — receive `FlowTypeStructuralInfo`
  (`ESTreeIRGen.h:44-55`, `ESTreeIRGen-typed-class.cpp:698-731`), the three
  caches (`ESTreeIRGen.h:630-656`), `flowTypeToIRType` (`:873-985`) and the
  helpers `lowerTypedFunction`, `lowerArrayClassType`, `lowerTupleType`,
  `lowerExactObjectType`, `beginStructuralLowering`,
  `finishStructuralLowering`, `recordStructuralLowering` (`:733-871`,
  declarations `ESTreeIRGen.h:962-1005`). Bodies move verbatim.
- Modify: `lib/IRGen/ESTreeIRGen.h` — member `FlowTypeLowering
  flowTypeLowering_` declared after `Mod` and `flowContext_`; the two
  `flowTypeToIRType` overloads (`:964-965`) become one-line forwards;
  `ESTreeIRGen.cpp:120-` constructs the member with `Mod->getTypeContext()`
  and `flowContext`.
- Modify: `lib/CMakeLists.txt:41-62` (add `IRGen/FlowTypeLowering.cpp`).
- Create: `unittests/IR/FlowTypeBuilder.h` (test helper),
  `unittests/IR/FlowLoweringTest.cpp`; modify `unittests/IR/CMakeLists.txt`.
- Docs: `doc/plans/ir-type/phase3-5-design.md:366-368` (step 2 loses "together
  with the strategy for values without descriptors"; step 3 gains it),
  `:590-594` ("must be made together with" the precise structural checks of
  D10 step 3), `doc/plans/ir-type/ir-type-system-v2-design.md:422-424` (same
  move); each cites DS14.

**Interfaces — produces:**
- `class hermes::irgen::FlowTypeLowering { public:
  FlowTypeLowering(TypeContext &tc, flow::FlowContext &flowContext);
  Type lower(flow::TypeInfo *t); Type lower(flow::Type *t); }`; it reads
  only `isArrayClassType`/`getArrayElementType` of the `FlowContext`
  (`FlowContext.h:1524-1555`). `struct FlowTypeStructuralInfo` moves to the
  header.
- `class FlowTypeBuilder` (test helper, namespace `hermes::unittest`):
  `explicit FlowTypeBuilder(flow::FlowContext &fc)` (installs a stand-in
  generic `Array` Decl with `setArrayGenericClassDecl`, `FlowContext.h:1511-1514`;
  only its address is compared, `:1520-1523`); `Identifier ident(llvh::StringRef)`;
  singletons `number() string() boolean() voidTy() nullTy() any() mixed()
  empty()` (the `get<Kind>()` getters, `FlowContext.h:1369-1376`);
  `flow::Type *forward()` and `void define(flow::Type *fwd, flow::TypeInfo *info)`
  for recursion; `flow::Type *fn(flow::Type *ret,
  llvh::ArrayRef<flow::TypedFunctionType::Param> params, flow::Type *thisTy
  = nullptr, bool isAsync = false, bool isGenerator = false)`;
  `static flow::TypedFunctionType::Param param(flow::Type *t, bool optional
  = false, bool rest = false)`; `flow::Type *unionOf(llvh::ArrayRef<flow::Type *>
  nonLooping, llvh::ArrayRef<flow::Type *> looping = {})` (canonical, through
  `UnionType::setCanonicalTypes`, `FlowContext.h:346-350`); `flow::Type
  *array(flow::Type *elem)` (one `ClassType` specialization per element,
  cached by Flow equality like the checker's, `FlowChecker.h:40-53`);
  `flow::Type *tuple(llvh::ArrayRef<flow::Type *>)`; `flow::Type
  *object(llvh::ArrayRef<flow::ExactObjectType::Field>)`.

- [ ] **Step 1: Write the failing test** `FlowLoweringTest.LowersWithoutModuleOrAST`:
  a `flow::FlowContext`, a `TypeContext`, a builder, a `FlowTypeLowering`.
  `lower(number) == Type::createNumber()`; `print(lower(fn(boolean,
  {param(number), param(string, true)})))` is
  `"function((number, string=) => boolean)"`; `F = (x: number) => F | null`
  (forward + define, union with `F` as looping arm) prints
  `"function((number) => null|^1)"`; `print(lower(array(number)))` is
  `"array(number)"`; two separately built `(x: number) => string` lower to
  one id.
- [ ] **Step 2: Run, verify it fails** (does not compile: no header).
- [ ] **Step 3: Move the code;** ESTreeIRGen forwards.
- [ ] **Step 4:** `HermesIRTests` green; full lit green; `update-lit`
  changes no file under `test/` (`sl status test` shows nothing).
- [ ] **Step 5: Commit** `[SH]: Make Flow-to-IR type lowering standalone`.

---

### Task 2: Standalone Flow relation (DS15, part 2)

No behavior change.

**Files:**
- Create: `include/hermes/Sema/FlowRelation.h`, `lib/Sema/FlowRelation.cpp`
  — receive `CanFlowResult`, `ThisFlowDirection`, `CheckedCastMode`,
  `CanFlowState` (`FlowChecker.h:794-829`), every `canAFlowIntoB` overload
  and `canAOverrideB` (`FlowChecker.h:831-900`, `FlowChecker.cpp:3174-3588`).
  The body reads only `flowContext_`'s array helpers and `widenLiteralKind`
  (`FlowContext.h:104`).
- Modify: `lib/Sema/FlowChecker.h` — member `FlowRelation relation_`
  declared after `flowContext_` (`:71`); `using CanFlowResult =
  FlowRelation::CanFlowResult;`; thin wrappers `canAFlowIntoB(Type *, Type *)`,
  `canAFlowIntoB(TypeInfo *, TypeInfo *)`, `canAOverrideB(BaseFunctionType *,
  BaseFunctionType *)`. Callers in `FlowChecker.cpp` and
  `FlowChecker-expr.cpp` (all use the two-argument forms) do not change.
- Modify: `lib/Sema/CMakeLists.txt:6-20`.
- Test: `unittests/IR/FlowRelationTest.cpp` (+ CMake).

**Interfaces — produces:** `class hermes::flow::FlowRelation { public:
explicit FlowRelation(FlowContext &flowContext); CanFlowResult
canAFlowIntoB(Type *a, Type *b); CanFlowResult canAFlowIntoB(TypeInfo *a,
TypeInfo *b); bool canAOverrideB(BaseFunctionType *a, BaseFunctionType *b); }`
with the nested types above.

- [ ] **Step 1: Write the failing test** `FlowRelationTest.CallableWithoutChecker`
  (builder from Task 1): `number` into `any` cast-free; `any` into `number`
  `canFlow && needCheckedCast`; `(x: number | string) => number` into
  `(x: number) => number | string` cast-free, the reverse `!canFlow`;
  `(x: number) => void` into `(x: number, y: number) => void` needs a cast;
  `Array<number>` into `Array<number | string>` `!canFlow`.
- [ ] **Step 2: Run, verify it fails** (no header).
- [ ] **Step 3: Move the code.**
- [ ] **Step 4:** unit tests and full lit green (Sema tests unchanged).
- [ ] **Step 5: Commit** `[SH]: Make Flow's assignability relation standalone`.

---

### Task 3: Flow's omittable rule (DS4, Flow side)

**Files:**
- Modify: `lib/Sema/FlowRelation.cpp` — the common-parameter loop (was
  `FlowChecker.cpp:3547-3554`) adds rule 2; the drop branch (was
  `:3520-3529`, `if (!extraParam.optional)`) checks every dropped parameter,
  positions `bNonRest` to `aNonRest - 1` of `A`, with the same predicate; the
  branch still sets `needCheckedCast` and keeps its rest-element checks.
- Modify: `include/hermes/Sema/FlowRelation.h` (created by Task 2) —
  declares `isParamOmittable` (Interfaces below).
- Modify: `lib/Sema/FlowChecker-expr.cpp:4149-4152` — `paramOmittable`
  calls the shared predicate.
- Test: new `test/Sema/flow/optional-param-flow.js`,
  `test/Sema/flow/optional-param-flow-error.js`.

**Interfaces — produces:** `bool FlowRelation::isParamOmittable(const
TypedFunctionType::Param &p)` — `p.optional ||
canAFlowIntoB(flowContext_.getVoid(), p.type).canFlow` (a fresh top-level
query, as the call site does today).

- [ ] **Step 1: Write the failing tests** (`-Werror -typed -dump-sema
  -fno-std-globals`, `%FileCheckOrRegen`; the error file runs
  `(! %shermes ... 2>&1)` like `default-param-error.js:8`):
  - error file, each a separate top-level case: the hole repro
    `function f(x: number): number {...} const g: (x?: number) => number = f;`;
    `f1(x?: number)` into `const h: (x: number | void) => number = f1`;
    `(x: number | void, y: number) => void` into `() => void`;
    `class A { m(): void {} }` with overrides `m(x: number | void, y: number)`
    and `m(x: number = 1, {v}: {v: number})` (two subclasses); the
    consequence `function b(x: number = 1, {v}: {v: number}): void {}`,
    `function a(x: number, {v}: {v: number}): void {}`, `let g = b; g = a;`;
    call `f1(void 0)` (`undefined` is undeclared under `-fno-std-globals`).
    Each reports an error, checked at its line: `ft: incompatible ...` for
    the flows and overrides, `ft: function parameter 'x' type mismatch:
    cannot assign void to number` for the call.
  - positive file: `(x?: number) => R` into `(x: number) => R`;
    `(x: number | void) => R` into `(x?: number) => R`;
    `(x?: number | void) => R` and `(x: number | void) => R` both ways;
    `(x: any) => R` and `(x: mixed) => R` into `(x?: number) => R`
    (omittable: `void` flows into `any` and `mixed` cast-free, the
    `_ -> any/mixed` arm, was `FlowChecker.cpp:3185-3188`) (all without
    `ImplicitCheckedCast` in the dump); `(x: number | void, y?:
    string) => void` into `() => void` (with `ImplicitCheckedCast`); override
    `m(x: number | void, y?: string)` of `m(): void` accepted; calls `f1()`,
    `f2()` with `f2(x: number | void)`.
- [ ] **Step 2: Run, verify they fail.** Today the hole repro, the default +
  destructuring override and `g = a` compile. The error file already exits
  non-zero today (`h = f1`, the `(x: number | void, y: number)` flow and
  override, and `f1(void 0)` are errors), so its failure is the FileCheck
  mismatch: no diagnostics for those three cases. The
  `(x: number | void, y?: string)` cast and override are rejected (the old
  branch tests only the first dropped parameter's flag), so the positive
  file fails. The `any` and `mixed` flows are accepted today (the common
  loop compares only types) and stay accepted: they pin the `any`/`mixed`
  side of rule 2. Mutations to record: drop rule 2 → the hole repro
  compiles; check only the first dropped parameter → the `{v}` override is
  accepted; decide omittable as "the type is a union with a `void` arm"
  instead of `canAFlowIntoB(void, type)` → the `any` and `mixed` flows are
  rejected, the `number | void` ones still accepted.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** full lit. Expected: no other test changes (survey: the
  typed tests with optional parameters — `Sema/flow/optional-param.js`,
  `default-param.js`, `recursive-flow-error.js`,
  `rest-param-variance-error.js`, `IRGen/flow/class-implicit-ctor-params.js`,
  `IRGen/flow/synthesized-signatures.js`, `shermes/typed-implicit-ctor-params.js`
  — keep their results). A test that now errors relied on the hole: change
  its program to a legal one and state why in the commit.
- [ ] **Step 5: Commit** `[SH]: Reject flows that lose omittable params`.

---

### Task 4: Canonical optional flags in IR signatures (DS4, IR side)

**Files:**
- Modify: `lib/IR/TypeContext.cpp` — `createFunction` (`:518-541`)
  canonicalizes a copy of `params` before building the intern key;
  `fillFunction` (`:492-516`) canonicalizes its copy. Canonical: `isOptional
  = isOptional || canBeUndefined(Type{typeId})`; the type is unchanged. A
  reserved entry is a refined kind, never `undefined`, so recursive and
  reserved params work.
- Modify: `include/hermes/IR/TypeContext.h:861-877` (doc: the flag means
  omittable; a required parameter whose type includes `undefined` is
  flagged optional).
- Modify: `lib/IR/IRVerifier.cpp:386-433` — `verifyFunctionSignature`
  asserts no signature parameter is required with a type that
  `canBeUndefined` ("Signature has a required parameter whose type
  includes undefined"). This guards the factories; it creates no type.
- No producer changes: lowering (`lowerTypedFunction`), FC9
  (`LowerGeneratorFunction.cpp:202-210`) and FC10
  (`ESTreeIRGen-typed-class.cpp:342-362`, `ESTreeIRGen-func.cpp:230-247,
  1350-1362`) all go through the factories.
- Test: `unittests/IR/TypeContextTest.cpp`; new
  `test/IRGen/flow/omittable-param-signature.js`; new
  `test/shermes/omittable-param-flow-exec.js` (Review Focus 4).

**Interfaces:** none new.

- [ ] **Step 1: Write the failing tests**
  - `TypeContextTest.FunctionCanonicalOptionalFlags`: with `nu =
    unionTy(number, undefined)`: `createFunction(undef, none, none, {{nu,
    false}})` equals the same with `{nu, true}`, and its param 0
    `isOptional`; `{any, false}` becomes optional; `{number, false}` stays
    required; `r = reserveFunction()` filled with param `unionTy(r,
    undefined)` required → optional.
  - `omittable-param-signature.js` (`-typed -O0 -dump-ir`, hand-written
    `%FileCheck` lines on each function's `CreateFunctionInst` code
    operand, written before the change): `f(x: number | void)`,
    `g(x?: number)`, `h(x: any)`, `k(x: ?number)`, `m(x: mixed, y:
    number)`, all `: void`. Expected: `functionCode((undefined|number=) =>
    undefined)`, `functionCode((number=) => undefined)`,
    `functionCode((any=) => undefined)`,
    `functionCode((undefined|null|number=) => undefined)`,
    `functionCode((any=, number) => undefined)`.
  - `omittable-param-flow-exec.js`: `function k(x: ?number): number {
    return x == null ? -1 : x; } const g: (x?: number) => number = k;
    print(g(), g(2));` inside `main`, RUN `%shermes -typed -O0 -verify-ir
    -exec`, `-O -verify-ir -exec`, `%hermes -typed -O -verify-ir`, expecting
    `-1 2`.
- [ ] **Step 2: Run, verify they fail:** the unit test (two ids); the IRGen
  checks, run against the unchanged compiler, find no `=` for `f`, `h`,
  `k`, `m`. The exec test passes today
  (a pin); its mutation is the factory canonicalization removed, under
  which the new verifier assert fails its `-verify-ir` runs. Record.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`. Expected diffs only: required parameters
  whose type includes `undefined` print `=`, in
  `IRGen/array-typed.js`, `IRGen/flow/class-construct-order.js`,
  `IRGen/flow/class-private-props.js`, `Optimizer/typed/checked-cast.js`.
  By hand: `Optimizer/flow/generator-inner-signature.js:62, 64, 66, 68`
  (the FC9 resume value `any` → `any=`). Full lit green.
- [ ] **Step 5: Commit** `[SH]: Flag omittable IR signature params optional`.

---

### Task 5: `empty` lowers to `NoType` (DS3)

**Files:**
- Modify: `lib/IRGen/FlowTypeLowering.cpp` — `Empty` leaves the
  `Any`/`Mixed` arm (was `ESTreeIRGen-typed-class.cpp:897-900`) and returns
  `Type::createNoType()`; `lowerTypedFunction` asserts that a present `this`
  parameter does not lower to `NoType` (DS3: it would read as no `this`).
- Modify: `lib/IRGen/ESTreeIRGen-typed-class.cpp:660-663` —
  `getDefaultInitValue`: `Empty` joins the `hermes_fatal("invalid
  typekind")` group (its `undefined` is not within `NoType` and would fail
  the strict store check, `IRVerifier.cpp:990-1000`); the `Union` arm
  (`:664-671`) skips arms that lower to `NoType`.
- No change, with the reason in the commit: a `NoType` return resets to the
  pre-pass type and marks the function `noReturn` (`TypeInference.cpp:1180-1191`),
  right for `empty`; a `NoType` signature parameter would hit the existing
  assert at `:1165-1167`, the guard. No program lowers `empty`: its only
  producer is `shadowClassTypeParams` (`FlowChecker.cpp:1571-1583`, the only
  `getEmpty()` call in `lib/Sema`), whose every use errors to `any`
  (`:3031-3036`, `FlowChecker-scopetypes.cpp:598-603`); an `empty`
  annotation is rejected (`:2946-2950`).
- Test: `unittests/IR/FlowLoweringTest.cpp`.

- [ ] **Step 1: Write the failing test** `FlowLoweringTest.EmptyLowersToNoType`:
  `lower(empty).isNoType()`; `lower(unionOf({empty, number})) == number`;
  `print(lower(fn(empty, {param(number)})))` is
  `"function((number) => notype)"`; `lower(fn(voidTy, {param(empty)}))`
  prints `"function((notype) => undefined)"` and its param 0 is required.
- [ ] **Step 2: Run, verify it fails** (`any` today).
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** full lit, no baseline change.
- [ ] **Step 5: Commit** `[SH]: Lower Flow empty to NoType`.

---

### Task 6: Lowering order of recursive types (dz `01a1c623-7eed`, DS9)

**Files:** `unittests/IR/FlowLoweringTest.cpp`; a fix in
`lib/IRGen/FlowTypeLowering.cpp` only if the test finds an order
dependence; `dz/issues/01a1c623-7eed-*.md` via `dz`.

- [ ] **Step 1: Write the test** `FlowLoweringTest.RecursiveDedupIsOrderIndependent`.
  `F1`, `F2`: two separately built `(x: number) => F_i` (Flow-equal, not
  identical); `G1 = (x: number) => G2`, `G2 = (x: number) => G1` (Flow-equal
  to `F1` co-inductively); `H = (x: F2) => F1`. Each case in a fresh
  `TypeContext` and lowering: (a) `F1` then `F2`; (b) `F2` then `F1`;
  (c) `tuple([F1, F2])`; (d) `G1` then `F1`, and `F1` then `G1`; (e) `H`,
  then `F1`. Assert equal ids for all Flow-equal types in every case
  (`lower(F1) == lower(F2)`, `lower(G1) == lower(G2) == lower(F1)`,
  `getFunctionParamType(lower(H), 0) == getFunctionReturn(lower(H))`).
- [ ] **Step 2: Run.** If every assertion holds, the doubt is disproven;
  the test stays as the pin, and its mutation goes in the Test Plan: break
  the Flow-equality lookup in `loweredStructuralTypes_` (key it by pointer:
  the lookup is `FlowTypeLowering.cpp:58-60`, the map
  `FlowTypeLowering.h:68-69`), under which (a) fails at `lower(F1) ==
  lower(F2)`: recursive IR entries are reserved, not interned, so `F2`
  gets a second id. If one assertion fails, fix the dependence (both maps
  of `beginStructuralLowering` must answer by Flow equality for every
  path) and record the failure in the Test Plan.
- [ ] **Step 3:** close the issue: `dz close 01a1c623-7eed --as fixed -m
  "<test name>; <the fix>"` if a fix was needed, else `dz close
  01a1c623-7eed --as wontfix -m "<test name>; no order dependence found"`.
- [ ] **Step 4:** unit tests and full lit green.
- [ ] **Step 5: Commit** `[SH]: Test lowering order of recursive types`
  (with the dz file).

---

### Task 7: Differential harness, soundness direction (DS16)

**Files:**
- Modify: `unittests/IR/FlowTypeBuilder.h` — adds `flow::Type *cls(
  Identifier name, flow::Type *super)` (initialized `ClassType`, no
  fields, no explicit constructor: `constructorType` null), `flow::Type
  *clsWithCtor(Identifier name, flow::Type *super,
  llvh::ArrayRef<flow::TypedFunctionType::Param> ctorParams)` (the same,
  with the explicit constructor type `(this: <the class>, ctorParams) =>
  void` that the checker builds, `FlowChecker.cpp:843-849`, passed as
  `constructorType` to `ClassType::init`, `FlowContext.h:1102-1109`; the
  class `Type` exists before the function type, so `this` can name it),
  `flow::Type *ctor(flow::Type *cls)` (`createClassConstructor`,
  `FlowContext.h:1472-1475`), literals `strLit(llvh::StringRef)`,
  `numLit(double)`, `cptr()`, `untypedFn(bool isAsync, bool isGenerator)`,
  `objectWithIndexer(...)`, and a rest parameter of type `any`; fixes
  `unionOf` and documents `array()` (Interfaces below).
- Create: `unittests/IR/DeepSubtypeDifferentialTest.cpp` (+ CMake).
- Test: `unittests/IR/FlowLoweringTest.cpp` — `BuilderUnionOfFlattensArms`,
  `BuilderArrayCachesByFlowEquality` (Step 1).

**Interfaces — produces** (file-local; Tasks 9–12 edit them):
- `class FlowNormalizer { public: FlowNormalizer(flow::FlowContext &,
  FlowTypeBuilder &); flow::Type *normalize(flow::Type *t); }` — `N` of
  DS16, memoized per `TypeInfo`, recursive through forward types:
  `mixed` → `any`; literals → base kinds; `CPtr` and native functions →
  `number`; async/generator return types → `mixed`; a parameter whose type
  `void` flows into is marked optional; `Array` specializations rebuilt
  from the normalized argument through the builder's cache; every other
  class → one memoized copy whose superclass is normalized; class
  constructors rebuilt over normalized classes; unions normalized as DS9
  (drop an arm that flows cast-free into another that does not flow back;
  of mutually flowing arms keep one, chosen by construction order). Field
  variance is erased to invariant while `kEraseVariance` is true. The
  cache alone leaves separately specialized recursive arrays apart; Task
  10 adds their unification and Task 11 makes their constructors follow
  it (DS3, DS16).
- `constexpr bool kEraseVariance = true;` and the pair filters
  `bool includePair(flow::Type *a, flow::Type *b)` (false for pairs with a
  class constructor), `bool oracleApplies(a, b)` (false for pairs that
  contain an indexer object or a rest parameter whose type is not an
  array, which DS16 says have no Flow image of their IR type, and for
  pairs with a union with looping arms, the builder's choice DS16 leaves
  open), `bool monotonicityApplies(a, b)` (false everywhere for now),
  `bool equalityApplies(a, b)` (false for now; never true where
  `oracleApplies` is false: those pairs get monotonicity only). One rule
  for the oracle-less pairs, those where `oracleApplies` is false:
  `checkPair` runs no check on them (no soundness, no equality, no
  monotonicity) until Task 12, which alone turns monotonicity on for them.
  Every filter of Tasks 10 and 11 is written `oracleApplies(a, b) && ...`.
  The filters are scaffolding that later tasks remove: Task 9 deletes
  `includePair`, and Task 12 deletes `kEraseVariance` with its branch,
  `monotonicityApplies` and `equalityApplies`, after which `checkPair`
  checks monotonicity on every pair and soundness and equality where
  `oracleApplies`.
- `void checkPair(flow::Type *a, flow::Type *b)` — lowers both with
  `FlowTypeLowering` into the test's `TypeContext`; `ir =
  isSubsetOf(lower(a), lower(b))`; `raw = rel.canAFlowIntoB(a, b)`,
  `norm = rel.canAFlowIntoB(N(a), N(b))` (cast-free answers; `N` only
  where `oracleApplies`). Where `oracleApplies`: `ir` implies `norm`
  (soundness). When the filters say so: `raw` implies `ir`
  (monotonicity) and `ir == norm` (equality). Counts true and false `ir`
  answers.
- `FlowTypeBuilder` fixes (Task 1's review minors; this task is its first
  heavy user): `unionOf` flattens one level (an arm whose info is already
  a `UnionType` contributes its non-looping arms to `nonLooping` and its
  looping arms to `looping`, `getNonLoopingTypes()`/`getLoopingTypes()`,
  `FlowContext.h:368-376`; a canonical union holds no nested union, so one
  level suffices; a forward arm stays as given) and removes duplicate
  looping arms with `UnionType::uniqueLoopingTypesSlow`
  (`FlowContext.h:437`), so its doc no longer asks for distinct looping
  arms. The doc of `array()` gains: the specialization is initialized
  empty, with no fields, constructor type or superclass (Task 2 initializes
  it: the relation walks its superclass chain), so the `ClassType`
  accessors, which assert `isInitialized()` (`FlowContext.h:1122-1133`),
  can be called; only its element type (`getArrayElementType`) and its
  class constructor type (`ctor()`) are meaningful.

- [ ] **Step 1: Write the tests.**
  - `DeepSubtypeDifferentialTest.HandPickedPairs`: every ordered pair of a
    list holding: functions with optional, rest and `this` parameters;
    arity changes; exact objects with each variance on each side; tuples
    and arrays; class constructors along a chain and across unrelated
    classes (excluded by `includePair` until Task 9); a class extending
    `Array<number>`; recursive functions, objects, arrays and a mutually
    recursive pair; the DS9 `Expr` and DS10 `U = {+n: U} | {+n: mixed}`
    examples (looping unions: `oracleApplies` is false, `checkPair` asserts
    nothing on them, and Tasks 11 and 12 assert their soundness and
    monotonicity directly); unions with related arms; `empty`; `?number`;
    `(x: number) => number` and `(x: number) => mixed` (the design's
    equality witness); the oracle-less pairs `{[string]: number}` against
    `number[]`, `{x: number}` and itself, and a signature with rest type
    `any` against itself and against `(...rest: Array<mixed>) => void`
    (no check until Task 12 turns monotonicity on for them; its Test Plan
    names them); and the oracle
    witnesses `[(x: number | void) => void]` vs `[(x?: number | void) =>
    void]`, `Array<"a">` vs `Array<string>`, a class extending `Array<"a">`
    vs `Array<string>`, and tuples of the constructors of `Array<"a">` and
    `Array<string>`.
  - `DeepSubtypeDifferentialTest.RandomPairs`: seeds 1..20 (printed with
    each failure via `SCOPED_TRACE`, with both types printed by Flow and by
    the IR); per seed 200 pairs, half of them `B` derived from `A` by
    widening covariant and narrowing contravariant components; depth ≤ 3.
    Both counts of `ir` answers are non-zero.
  - `FlowLoweringTest.BuilderUnionOfFlattensArms` (Task 1 minor):
    `unionOf({unionOf({number, string}), voidTy})` has three non-looping
    arms and is Flow-equal (`TypeInfo::equals`) to `unionOf({number,
    string, voidTy})`; with a forward `U`, `unionOf({unionOf({number},
    {U}), unionOf({string}, {U})})` holds `U` once. Mutation: no
    flattening → the inner unions stay arms (two arms, not equal).
  - `FlowLoweringTest.BuilderArrayCachesByFlowEquality` (Task 1 minor):
    for two separately built `(x: number) => string`, `e1` and `e2`
    (different pointers, Flow-equal), `array(e1) == array(e2)` and
    `lower(array(e1)) == lower(array(e2))`; `array(number) !=
    array(string)`; two undefined forward types give two specializations,
    one forward type gives one. It passes on the helper as Task 1 left it
    (a pin); mutation: cache by pointer only (`known == elem`) → the first
    assertion fails.
- [ ] **Step 2: Run, verify it passes, and that it can fail.** It passes on
  the shallow relation because `N` applies the merges in force. Record
  four mutations: `isLeafSubtypeById` answering true for any two
  `Function` entries → soundness fails on a hand-picked pair; `N` without
  optional-flag canonicalization → the first witness fails soundness;
  `equalityApplies` returning `oracleApplies(a, b)` → `(x: number) =>
  number` vs `(x: number) => mixed` fails equality (the design's "fails
  before deep subtyping"); `oracleApplies` ignoring indexer objects (its
  other exclusions kept) → soundness fails on `number[]` against
  `{[string]: number}`.
- [ ] **Step 3:** unit tests green, under `timeout 60`.
- [ ] **Step 4:** full lit green (no lit change).
- [ ] **Step 5: Commit** `[SH]: Add the deep subtyping differential test`.

---

### Task 8: The `classConstructor` kind in `TypeContext` (DS8, nominal part)

No IR user yet, so no baseline change.

**Files:**
- Modify: `include/hermes/IR/TypeContext.h` — `TypeKind::ClassConstructor`
  after `UntypedFunction`, `_RefinedLast = ClassConstructor` (`:55-63`);
  payload `struct { uint32_t instanceTypeId; } classConstructor;` in
  `TypeEntry` (`:165-227`); factory, accessor and
  `llvh::DenseMap<uint32_t, uint32_t> classConstructorInternTable_` next to
  the other intern tables (`:1198-1231`); `print` doc (`:1054-1094`); the
  private `arrayChainEnd` (Interfaces) next to `isLeafSubtypeById`
  (`:1170-1173`).
- Modify: `lib/IR/TypeContext.cpp` — `isObjectKind` (`:109-122`),
  `kindName` (`:210-`), `printLeaf` (`:770-820`), `isLeafSubtypeById`
  (`:661-684`), `areLeafTypesDisjointById` (`:686-712`); `arrayChainEnd`,
  defined beside `isSubclass` (`:647-659`).
- Test: `unittests/IR/TypeContextTest.cpp`.

**Interfaces — produces:**
- `Type TypeContext::createClassConstructor(Type instance)` — asserts
  `getKind(instance)` is `ClassInstance` or `Array`; interned by
  `instance`'s id, which may be reserved and unfilled.
- `Type TypeContext::getClassConstructorInstance(Type t) const`.
- Printing: `classConstructor(<class name>)` for a class key (empty name
  as `classInstance()` prints it), `classConstructor(<printType of the
  array>)` for an array key, e.g. `classConstructor(array(number))` (the
  spec names only the first form; the array form is this plan's choice).
- Chain end: the private member `Type TypeContext::arrayChainEnd(Type k)
  const`, for a key `k` that is a `ClassInstance` or an `Array`: `k` if it
  is an `Array`, else the first non-`ClassInstance` entry on `k`'s
  superclass chain (`NoType` for a root class), read only from reservation
  data (`TypeContext.cpp:295-305`). Task 11 calls it from both
  `TypeContext.cpp` and `TypeContextSubtype.cpp`, so it is a declared
  member, not a file-local helper.

**Algebra** (only `ClassConstructor` pairs change; against any other
refined kind the existing fallthrough already gives "not a subtype, not
disjoint", and `intersectLeafTy` returns its first operand, D9):
- `cc(kA) <: cc(kB)`: if `kB` is a class, `kA` is a class and
  `isSubclass(kA, kB)`; if `kB` is an array, `arrayChainEnd(kA) == kB` (by
  id; Task 11 makes it equivalence).
- Disjoint iff neither is a subtype and the decision compared no two
  distinct arrays (`kB` an array and `arrayChainEnd(kA)` an array, or the
  reverse); such pairs are "neither subtypes nor disjoint" (spec step 6).

- [ ] **Step 1: Write the failing tests** `TypeContextTest.ClassConstructorKind`:
  `Animal`, `Dog extends Animal`, `Plant`, `arrNum`, `arrStr`,
  `Foo`/`Bar extends arrNum` (classes over `createClassInstance(arrNum,
  ...)`); `cA`, `cD`, `cP`, `cArrNum`, `cArrStr`, `cFoo`, `cBar` their
  constructors. Interning (`createClassConstructor(Animal) == cA`, `cA !=
  cD`, kind, `getClassConstructorInstance(cA) == Animal`);
  `isSubsetOf(cD, cA)`, `!isSubsetOf(cA, cD)`, `isSubsetOf(cA, Object)`,
  `canBeObject(cA)`, `areDisjoint(cA, cP)`, `intersectTy(cA, cP).isNoType()`,
  `intersectTy(cA, cD) == cD` both orders; `isSubsetOf(cFoo, cArrNum)`,
  `!isSubsetOf(cArrNum, cFoo)`, `areDisjoint(cFoo, cBar)`,
  `!isSubsetOf(cFoo, cArrStr)`, `!areDisjoint(cFoo, cArrStr)`,
  `!areDisjoint(cArrNum, cArrStr)`, `intersectTy(cArrNum, cArrStr) ==
  cArrNum` (the nominal part's answer; Task 11 makes `cFoo`, `cArrStr`
  disjoint and rewrites that assertion; two array keys always overlap,
  DS8, so the other two are permanent); against
  `Animal`, `fnNum` and `untypedFunction`: no subtype
  either way, not disjoint, `intersectTy` returns its first operand;
  `areDisjoint(cA, number)`; a reserved `rD = reserveClassInstance(Animal)`
  gives `isSubsetOf(createClassConstructor(rD), cA)` before its fill;
  prints `"classConstructor(Animal)"`, `"classConstructor(array(number))"`.
  Extend `FactoriesAllocateOnlyOnCacheMiss` (`:1177`) with a repeated
  `createClassConstructor`. Totality samples (`:2542-2597`):
  `classConstructor(Animal)`, `classConstructor(Dog)`,
  `classConstructor(Plant)`, `Foo extends array(number)`,
  `classConstructor(Foo)`, `classConstructor(array(number))`,
  `classConstructor(Dog)|function(number)` (57 samples).
- [ ] **Step 2: Run, verify they fail** (no factory). Then with the factory
  and no algebra branch: `ClassConstructorKind` fails (`cD`, `cA` unrelated;
  `cA`, `cP` not disjoint). Mutations
  to record: contravariant comparison → `isSubsetOf(cD, cA)` fails; no
  disjointness branch → `areDisjoint(cA, cP)` fails.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `HermesIRTests` and full lit green, no baseline change.
- [ ] **Step 5: Commit** `[SH]: Add the classConstructor IR type kind`.

---

### Task 9: Lower and type class constructor values (DS8)

**Files:**
- Modify: `lib/IRGen/FlowTypeLowering.cpp` — `ClassConstructor` (was
  `ESTreeIRGen-typed-class.cpp:964-974`) lowers to
  `tc.createClassConstructor(lower(cc->getClassType()))`, with or without an
  explicit constructor; comment updated.
- Modify: `include/hermes/IR/IR.h` (next to `returnType_`, `:1580`, and the
  accessors `:1723-1733`), `lib/IR/IR.cpp:254-270` —
  `getFunctionType()`/`findFunctionType()` return the mark when set
  (`findFunctionType` still creates no type: the mark is an existing type).
- Modify: `lib/IR/IRHash.cpp:249-252` — hash the mark next to the code type.
- Modify: `lib/IRGen/ESTreeIRGen.h` — declares `markTypedClassConstructor`
  after `typedClassMethodThisType` (`:1447-1452`).
- Modify: `lib/IRGen/ESTreeIRGen-func.cpp:396-400` — `genBasicFunction`
  calls `markTypedClassConstructor(newFunction, functionNode)` right after
  `setFunctionTypeFromFlow`, before `genFunctionExpression` builds the
  closure (`:161-162`).
- Modify: `lib/IRGen/ESTreeIRGen-typed-class.cpp:428-431` — the implicit
  constructor is marked right after `setFunctionSignature`.
- Modify: `lib/IRGen/ESTreeIRGen-legacy-class.cpp:454-456` — before
  `createCreateClassInst`, if `flowContext_.findNodeType(classNode)` is a
  `ClassConstructorType`, mark `constructorCode` with its lowering (both the
  explicit and the untyped implicit constructor, `:860-884`).
- Modify: `lib/BCGen/SH/SH.cpp:2445-2450` — `case
  TypeKind::ClassConstructor:` joins the `_sh_ljs_is_object` group.
- Audit (record in the commit): the only `TypeKind` switch on refined kinds
  outside `TypeContext.cpp` is `SH.cpp:2440-2451`; HBC uses `canBeObject`
  (`PeepholeLowering.cpp:37-41`); the verifier
  (`visitBaseCreateCallableInst` reads `findFunctionType`), TypeInference
  (`TypeInference.cpp:725-737`) and the closure constructors
  (`Instrs.h:1121, 1154`) need no change.
- Modify (test helper): `unittests/IR/FlowTypeBuilder.h` —
  `ClassConstructorLowersToNominalKind` is the first user of Task 7's
  `clsWithCtor`; any builder shape it needs beyond that is added here.
- Test: `unittests/IR/FlowLoweringTest.cpp`, `IRHashTest.cpp`,
  `BuilderTest.cpp`, `IRVerifierTest.cpp`; new
  `test/shermes/class-constructor-type.js`, new
  `test/shermes/typed-class-expr-implicit-ctor-type.js`; the harness.

**Interfaces — produces:**
- `void Function::setClassConstructorType(Type t)`; `Type
  Function::getClassConstructorType() const` (`NoType` when unmarked);
  member `Type classConstructorType_ = Type::createNoType();` (`Type` has
  no default constructor; `returnType_` is initialized the same way).
- `void ESTreeIRGen::markTypedClassConstructor(Function *F,
  ESTree::FunctionLikeNode *functionNode)` — marks `F` with
  `typedClassConstructorType()` when `F` is a base or derived constructor
  and `functionNode` is the `_value` of the constructor of
  `curFunction()->typedClassContext.node`
  (`semCtx_.getConstructor(classNode)`).
- `Type ESTreeIRGen::typedClassConstructorType()` —
  `flowTypeToIRType(flowContext_.findDeclType(classDecl))` for the class of
  the current typed class context; used by `markTypedClassConstructor`,
  the implicit constructor and the static branch of
  `typedClassMethodThisType`.

- [ ] **Step 1: Write the failing tests**
  - `FlowLoweringTest.ClassConstructorLowersToNominalKind`: for `A =
    clsWithCtor(ident("A"), nullptr, {param(number())})` (an explicit
    constructor type), `B = cls(ident("B"), A)` (none: today's two
    branches, `FlowTypeLowering.cpp:286-295`), and `Array<number>`:
    `lower(ctor(A)) == createClassConstructor(lower(A))`,
    prints `"classConstructor(A)"`; `isSubsetOf(lower(ctor(B)),
    lower(ctor(A)))`; `print(lower(ctor(array(number))))` is
    `"classConstructor(array(number))"`.
  - `IRHashTest.ClassConstructorMarkChangesHash`; `BuilderTest.MarkedFunctionClosureIsClassConstructor`
    (a marked function's `findFunctionType()` and a new
    `CreateFunctionInst`'s type are the mark; unmarked: its signature);
    `IRVerifierTest.ClosureOfMarkedFunctionWithinClassConstructor` (closure
    typed with the mark: verifies; `setType(S)`: fails).
  - `class-constructor-type.js` (inside `main`): `class A { constructor(x:
    number) {} static s(): mixed { return this; } }`, `class B extends A {
    constructor(x: number) { super(x); } }`, `let c = A; c = B;`,
    `print(c === B, B.s() === B, A.s() === A);` (the baseline accepts
    `B.s()` and prints `true true true`). RUN `%shermes -typed -O0
    -dump-ir` with hand-written checks in `main`: `CreateFunctionInst
    (:classConstructor(A))`, `CreateFunctionInst (:classConstructor(B))`;
    the `CheckedTypeCastInst (:classConstructor(B))` of `B`'s load, then
    `CHECK-NOT: UnionNarrowTrustedInst` (any type) before the
    `StoreFrameInst` of that value into `c` (today `%29 =
    UnionNarrowTrustedInst (:function((this: classInstance(A), number) =>
    undefined))` sits between them); the read of `c` as
    `CheckedTypeCastInst (:classConstructor(A))`; the `CallInst` of `s`
    with callee code `functionCode((this: classConstructor(A)) => any)`
    and a `this` operand of type `classConstructor(B)`. Also `-O0`/`-O`
    `-verify-ir -exec` and `%hermes -typed -O -verify-ir`, printing
    `true true true`.
  - `typed-class-expr-implicit-ctor-type.js`, like
    `typed-class-expr-create-class-type.js` but `const L: any = class {
    m(): number { return 7; } };`: `CreateClassInst (:classConstructor())
    {{.*}}, %L(): functionCode(untyped), {{.*}}` at `-O0` and `-O`, prints
    `7`.
  - Harness: `includePair` is deleted; class-constructor pairs join the
    checks.
- [ ] **Step 2: Run, verify they fail:** closures are signature types (or
  `untypedFunction`), `c = B` is narrowed. Mutations: without the
  `SH.cpp` case, `-exec` aborts with "invalid type for checking"; without
  the legacy-class mark, the class-expression test shows
  `untypedFunction`.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`. Expected diffs: typed class constructor
  closures, class values cast to their lowered `ClassConstructorType`
  (`object` today without an explicit constructor), static methods' and
  static initializers' `this` become `classConstructor(C)`, and narrows of
  constructor values disappear — e.g. `IRGen/flow/synthesized-signatures.js`
  (lines 45-64, 100-116 of its baseline). By hand:
  `shermes/typed-class-expr-create-class-type.js:30` (`CreateClassInst
  (:classConstructor())`), `IRGen/flow/typed-class-method-this.js:33`
  (`LoadParamInst (:classConstructor(C)) %<this>: classConstructor(C)`),
  `IRGen/flow/array-class-allocation.js:37` (callee and `new.target`
  operands `classConstructor(Foo)`). Full lit green; the harness green.
- [ ] **Step 5: Commit** `[SH]: Type class constructor values nominally`.

---

### Task 10: Deep relation with functions, arrays and tuples (DS5, DS7, DS9–DS11)

**Files:**
- Modify: `include/hermes/IR/TypeContext.h` — `bool unfilled{false};` in
  `TypeEntry` (fits the padding after `kind`); private declarations below;
  `equivalent`; comments of the reserve factories (`:775-782, 795-802,
  839-847, 879-886`: unfilled entries answer by id, DS10), `createFunction`
  (`:865-870`: name the DS13 merge and dz `01a1cb5b-f083`),
  `isProperSubsetOf` (`:1014`), `intersectTy` (`:1024-1041`: D9 for leaves
  "that the relation does not relate in either direction"),
  `isLeafSubtypeById` (`:1170-1173`), `intersectLeafTy` (`:1255-1262`).
- Modify: `lib/IR/TypeContext.cpp` — reserve/fill set and clear `unfilled`
  (`:351-365, 382-404, 428-452, 477-516`); `isSubsetOf` (`:1122-1165`)
  becomes `subsetBy` (its mask fast path moves to `leafMaskSubset`);
  `isLeafSubtypeById` (`:661-684`) splits; union and
  intersection rules (`:1206-1275, 1277-1296, 1298-1327, 1329-1373,
  1452-1457`); `isProperSubsetOf` (`:983-985`).
- Create: `lib/IR/TypeContextSubtype.cpp` (the engine; `lib/CMakeLists.txt`).
- Test: new `unittests/IR/DeepSubtypeTest.cpp`; `TypeContextTest.cpp`;
  the harness; new `test/shermes/deep-subtype-store-function.js`; new
  `test/shermes/deep-subtype-function-union.js` (Review Focus 1).

**Interfaces — produces:**
- Public: `bool TypeContext::equivalent(Type a, Type b) const` (`a == b`
  or mutual `isSubsetOf`).
- Private: `template <typename LeafFn> bool subsetBy(Type a, Type b,
  LeafFn &leaf) const` — the body of `isSubsetOf` (identity, `NoType`,
  mask fast path, union-left, union-right), with the leaf test as a
  parameter; `isSubsetOf` passes `isLeafSubtypeById`, the engine its own.
  Defined out of class at the end of `TypeContext.h`, since both
  `TypeContext.cpp` and `TypeContextSubtype.cpp` instantiate it. The mask
  fast path (`TypeContext.cpp:1130-1140`) reads `kNumberMeet`, a
  `constexpr` table in the anonymous namespace of `TypeContext.cpp`
  (`:37-44`) that a header template cannot name, so it stays in the `.cpp`
  behind a non-template private member `llvh::Optional<bool>
  leafMaskSubset(Type a, Type b) const` (`None` unless both entries are
  maskable, else the mask and `kNumberMeet[na][nb] == na` test of today's
  `isSubsetOf`), which `subsetBy` calls.
  `static Type typeOf(uint32_t id)`: `SubtypeQuery` is a friend of
  `TypeContext`, not of `Type`, whose raw-id constructor is private
  (`TypeContext.h:466-476`), so it converts payload ids through this.
  `llvh::Optional<bool> shallowLeafSubtype(uint32_t a, uint32_t b) const` —
  every rule that walks no payload (identity, FunctionCode forms, refined ⊂
  `object`, class chains, class constructors, kind rules); `None` for two
  leaves of the same kind among `Array`, `Tuple`, `Function` (Task 11 adds
  `ExactObject`, class → array, array-keyed constructors).
  `struct DeepAnswer { bool holds; bool resolved; };`
  `DeepAnswer deepLeafSubtype(uint32_t a, uint32_t b) const` (memo lookup,
  else one `SubtypeQuery`; stores the result only if resolved);
  `isLeafSubtypeById(a, b)` = shallow answer, else
  `deepLeafSubtype(a, b).holds`. `bool isUnfilled(uint32_t id) const`.
  `mutable llvh::DenseMap<std::pair<uint32_t, uint32_t>, bool> subtypeMemo_`;
  `mutable uint64_t deepWalks_{0}`; `friend class SubtypeQuery`.
  Test hook (`#ifdef UNIT_TEST`, as `:1107-1116`): `uint64_t
  testDeepWalks() const`.
- `class SubtypeQuery` (in `TypeContextSubtype.cpp`): `explicit
  SubtypeQuery(const TypeContext &)`; `TypeContext::DeepAnswer run(uint32_t
  a, uint32_t b)` (starts at `leaf(a, b)`); private `sub` (= `subsetBy`
  with `leaf`), `equiv` (`sub` both ways), `leaf` (shallow answer, else
  `pair` for two leaves of one structural kind; Task 11 adds the
  cross-kind delegations), `pair`, `prefilterRejects`, and one rule per
  kind (`functionRule`, `arrayRule`, `tupleRule`); `bool unresolved_`, the
  query-wide flag. It never calls the public `isSubsetOf` and creates no
  type.

**Rules.** Functions, in DS5's order (the memo and invalidation tests rely
on it), once the pre-filter below has settled the flags, the non-rest
count and rest presence: `this` (`A` has one and `B` none: no; both:
`sub(this(B), this(A))`); for each `i` `!opt_i(B) || opt_i(A)`, then
`sub(p_i(B), p_i(A))`; with a rest on both, both rest types of kind
`Array` (else no, even for one id: DS5's "same id aside" is the identity of
the two signatures); equal rest ids hold; else if either rest array is
unfilled the rest comparison answers by id (false) and sets `unresolved_`,
as the `pair` guard does, since it reads their payloads (`reserveArray`
leaves the element `NoType`, `TypeContext.cpp:351-357`); else
`sub(elem(rest(B)), elem(rest(A)))`; `sub(ret(A), ret(B))`. Arrays: `equiv`
of elements. Tuples: `equiv` per element.
**Pre-filter** (`SubtypeQuery::prefilterRejects`, before any walk, both
entries filled): cheap header predicates only (kind, flag bits, counts),
each defined here and nowhere else: functions — non-rest parameter count,
rest presence, async and generator flags; tuples — length. The rules do
not repeat them: `functionRule` and `tupleRule` assert on entry that
`prefilterRejects` is false, so each predicate has one definition and one
mutation target.
**Fill once.** The four structural fills assert that the entry is unfilled
and clear the mark (today a second fill overwrites,
`TypeContext.cpp:360-365`): the memo relies on payloads that never change
once filled (DS10).

**Engine** (`pair(a, b)`, `a != b`, same kind; Tarjan form of DS10's work
bound; the query owns the table of finished results, the provisional
stack, and an active map from each pair on the frame stack to its
discovery index, set on push and erased on pop, so every lookup is
constant time; `unresolved_` is sticky for the whole query, so a result
that read an unfilled payload on any path makes the top-level answer
unresolved, which is conservative):
```
if isUnfilled(a) || isUnfilled(b): unresolved_ = true; return false
if prefilterRejects(a, b): return false
if memo has (a,b): return it
if table has (a,b): if provisional: caller.low = min(caller.low, e.low)
                    return e.holds
if active has (a,b) with index i: caller.low = min(caller.low, i); return true
push frame f{index = low = next++}; active[(a,b)] = f.index
mark = provisional.size(); ++deepWalks_
holds = rule(a, b)
pop f; erase active[(a,b)]
if !holds: erase every key in provisional[mark..] from the table;
          provisional.truncate(mark); table[(a,b)] = final false
elif f.low == f.index: entries in provisional[mark..] become final;
     provisional.truncate(mark); table[(a,b)] = final true
else: table[(a,b)] = provisional{low = f.low}; provisional.push((a,b));
     caller.low = min(caller.low, f.low)
return holds
```
`run` returns `{holds, !unresolved_}`; the table is dropped.
As fixed after the Codex code review (DS10 **Depth**), the engine runs
this on a work stack of its own instead of by recursion, which overflowed
the C++ stack on two long coprime cycles: `pair` is `askPair`, the frame
push and pop around `rule(a, b)` are `pushPair` and `finishPair`, each
rule is a frame that takes one step and asks at most one question at a
time (`functionStep`, `arrayStep`, `tupleStep`, `exactObjectStep`), and a
question with a union in it gets a frame for the union rules,
`TypeContext::ArmWalk`, which `isSubsetOf` drives too. The pre-filter
moved after the memo, table and active lookups, and a pair it rejects goes
into the table as a final false, so an edge that reaches a pair seen
before costs a constant (DS10 **Work bound**).

**Equivalence (DS9).** Union normalization keeps one arm per maximal class:
arm `x` is dropped if some arm `o != x` has `x <: o` and (`!(o <: x)` or
`o < x`). `createUnionImpl` collects the arms of both inputs and shares
`createUnionFromLeafArms`'s all-pairs pass ("all inputs is correct too",
DS9), so unions built before a fill are renormalized. (As fixed after the
final review: only the arms of a stale input, one whose normalization read
an unfilled entry, are compared with each other; `FlowTypeLowering` builds
a union from all its lowered arms with `TypeContext::unionOf` and caches
it; DS9, DS10 **Union width**. As fixed after the Codex code review, the
arms are kept in group order, so normalization does not visit an arm's own
group.) `unionTy`'s shortcuts return the smaller id for mutual subsets (as
fixed after the Codex code review, an operand only if it is the union of
the two and not a stale union, `absorbsSubset`; DS9); `intersectLeafTy` the
smaller id of equivalent leaves; `intersectTy`'s union path tests both
directions (mutual: smaller id; one-way: the subset operand);
`isProperSubsetOf(a, b)` is `a <: b && !(b <: a)`.

- [ ] **Step 1: Write the failing tests** (`DeepSubtypeTest`; each comment
  names its mutation; `und`, `num`, `str`, `ns = num|str`; as built,
  `ReuseWithinQuery` is in `DeepSubtypeReuseTest` and `WorkBound` and
  `DISABLED_WorkBoundTiming` in `DeepSubtypeWorkBoundTest`, which build a
  fresh `TypeContext` per size, and the review added
  `DeepSubtypeTest.MemoReuse`: a resolved answer is read from the memo,
  at the top level and as a sub-pair):
  - `FunctionRules`: flags — `async () => object` vs `() => object`
    unrelated (mutation: the flags out of `prefilterRejects`; the rule's
    entry assert calls the same predicate, so it cannot fire, and the wrong
    answer, true, fails the test); `this` —
    `(this: Animal) => und <: (this: Dog) => und`, not the reverse,
    `() => und <: (this: Dog) => und`, `(this: Dog) => und` not `<: () =>
    und` (covariant `this`; "A none" as a mismatch); params — `(ns) => und
    <: (num) => und`, not the reverse (covariant params); `(num=) => und <:
    (num) => und`, `(num) => und` not `<: (num=) => und` (drop the flag
    implication); rest — `(...array(ns)) => und <: (...array(num)) => und`,
    not the reverse; `(...any) => und` not `<: (...any) => und|null`
    (non-array rest treated as `array(any)`); return — `() => num <: () =>
    ns`, not the reverse; `untypedFunction` vs `() => any` unrelated.
  - `ContravariantUnionAbsorption` (Review Focus 1): `unionTy((Animal) =>
    und, (Dog) => und) == (Dog) => und`, both orders.
  - `ArrayTupleInvariance`: `array(num)` vs `array(ns)` unrelated both ways;
    `tuple(num)` vs `tuple(ns)` likewise (covariant elements).
  - `RecursiveTypes` (under `timeout 60`): `F = (x: number) => F` ≡ its
    unrolling `G = (x: number) => (x: number) => G`; `A = A[]` ≡ `B =
    B[][]`; `T = [number, T]` ≡ `U = [number, [number, U]]`; `P = (x: Q) =>
    number`, `Q = (x: P) => number` ≡ `H = (x: H) => number`; `F` vs `(x:
    string) => F` unrelated.
  - `UnfilledEntries`: reserved `F1`, `F2`: `!isSubsetOf(F1, F2)`,
    `!areDisjoint(F1, F2)`; fill both with `(x: number) => undefined`; now
    `isSubsetOf(F1, F2)` (memoizing unresolved answers keeps it false);
    reserved `Derived` over a filled `Base`: `isSubsetOf(Derived, Base)`,
    `!areDisjoint(Derived, Base)` before the fill. Rest arrays: `fA =
    (...RA) => und`, `fB = (...RB) => und` built by `createFunction` over
    reserved `RA`, `RB`: `!isSubsetOf(fB, fA)` before the fills; fill `RA`
    with `string`, `RB` with `number`: still false; `fC`, `fD` over two
    more reserved arrays, both later filled with `number`: false before,
    true after (mutation: read the rest elements without the unfilled
    guard → the first query answers true from two `NoType` elements and
    memoizes it).
  - `Equivalence`: `L1`, `L2` two reserved arrays filled with themselves
    (`A = A[]` twice), `L1 < L2`: `equivalent(L1, L2)`; `unionTy` and
    `intersectTy` of them are `L1` in both orders;
    `intersectTy(L2, unionTy(L1, num))` and its reverse are both `L2`;
    `isProperSubsetOf` false both ways; `subtractTy(L1, L2).isNoType()`;
    `tuple(L1)` ≡ `tuple(L2)`; `countKinds(unionTy(unionTy(L1, num),
    unionTy(L2, str))) == 3` (normalization dropping both); with `R1`, `R2`
    reserved, `U = unionTy(R1, R2)` before filling both like `L1`,
    `countKinds(unionTy(U, num)) == 2` (normalization keeping both);
    intersection returning its first operand fails the `L1` checks.
  - `MemoNotPolluted`: `A = (p: Q) => number`, `B1 = (p: R) => string`,
    `R = () => A`, `Q = () => B1`: `!isSubsetOf(A, B1)`, then
    `!isSubsetOf(R, Q)` (inside the first query `(R, Q)` held under the
    assumption `(A, B1)`; mutation: memoize finished sub-results).
  - `InvalidationAcrossUnionAlternatives`: add `B2 = (p: R) => number`,
    created after `B1` (union arms are sorted by id,
    `TypeContext.cpp:1340`, so the union-right rule tries `B1` first),
    `W = () => A`, `Z = () => B1 | B2`: `!isSubsetOf(W, Z)` (mutation: keep
    provisional entries, in the stack or the table, when a triple finishes
    false) and `!isSubsetOf(A, B2)`.
  - `ReuseWithinQuery`: `A_0 = number`, `A_i = tuple(A_{i-1}, A_{i-1})`
    interned, `B_i` the same shape by reserve/fill (distinct ids); each
    size in a fresh `TypeContext`, so no memo entry carries over. Open
    chain: `isSubsetOf(A_n, B_n)` and `testDeepWalks()` delta `== 2n - 1`
    (`(A_n, B_n)` once, then `(A_i, B_i)` and `(B_i, A_i)` for
    `1 ≤ i < n`), `ASSERT`ed first at `n = 6` (11 walks; without the table
    the mutation costs `(4^n - 1)/3` = 1365, each element compared both
    ways), then at `n = 16` and `n = 32`. Closed cycle (both built by
    reserve/fill, `A_1 = tuple(A_n, A_n)`, likewise `B`), `n = 6` then
    `n = 16`: delta `== 2n`.
  - `PreFilter`: walks unchanged for arity, rest presence, async and
    generator mismatches and tuple lengths (mutations: each check out of
    `prefilterRejects`, or `prefilterRejects` returning false; the rules'
    entry asserts call the same predicate, so they cannot fire, and the
    wrong answer or the walk count fails the test; an arity or
    tuple-length mutation also reads past the shorter list, which aborts
    in a Debug build).
  - `WorkBound` (DS10's shapes; each size in a fresh `TypeContext`; every
    pair below is related, and `isSubsetOf` must answer true): coprime
    cycles `C_i = tuple(C_{(i+1) mod 3})`, `D_j = tuple(D_{(j+1) mod 5})`:
    `isSubsetOf(C_0, D_0)`, walks `≥ 15` and `≤ 30` (`n·m` pairs, both
    directions); a deep unrolling: `F = (x: number) => F` against its
    `n`-fold unrolling `G_n`, walks(64) ≤ 2.2 × walks(32); union-heavy:
    reserve a tuple `t_1` and an array `a_1`, build `U_1 = null | t_1 |
    a_1` and `U_i = null | tuple(U_{i-1}) | array(U_{i-1})` for
    `1 < i ≤ n`, then fill `t_1 = tuple(U_n)`, `a_1 = array(U_n)`; against
    a second copy built the same way:
    walks(64) ≤ 2.2 × walks(32); shared types: `tuple(f_1, ..., f_K)`,
    `f_i = (x: T) => {k_i: number}` (`k_i` the `i`-th of `K` field names;
    constant width, the return ids shared by both sides) over `T =
    [number, T]`, against the same over a second copy `T'`: walks(2K) ≤
    2.2 × walks(K), `K = 16`;
    dependency bookkeeping: `X_i = tuple(X_{i+1})` for `i < n`, `X_n =
    tuple(X_1, ..., X_{n-1})`, against a copy: walks(64) ≤ 2.2 ×
    walks(32). Walk counts do not see the cost of the dependency
    bookkeeping (DS10: explicit dependency sets are quadratic on the last
    shape), so `DISABLED_WorkBoundTiming` builds each linear shape at
    `n = 1000` and `n = 2000`, each in a fresh `TypeContext` (a cold
    query, no memo), and times the query alone, construction excluded,
    median of 5. As built (ruling, DS10): since the walks grow linearly,
    it requires the time per walk at `n = 2000` to be at most 1.25 times
    that at `n = 1000`; Step 4 runs it in the Release tree.
  - `TypeContextTest`: `ArrayFunctionAlgebra:1830-1840` now expects
    `isSubsetOf(fnNum, fnNumOrStr)` (DS5), comment rewritten;
    `IntersectOverlappingUnrelatedReturnsFirst:2219-2236` uses an unrelated
    pair, `f1 = (number) => number`, `f2 = (string) => number`, for its
    D9 cases; `ReservedUnfilledEntriesInAlgebra:1753-1754` comment (holds
    for its own arms, DS10); totality: antisymmetry (`:2762-2766`) becomes
    "mutual subsets are `equivalent` and their union and intersection are
    the smaller id"; `IntersectionIsExactExceptD9:2719-2722` expects the
    smaller id for mutual subsets; samples `(number) => undefined`,
    `(number=) => undefined`, `(undefined|number) => undefined` (canonical),
    `(string|number) => number`, `(number) => string|number`, a second
    `A = A[]`, the `P`/`Q` pair (65 samples).
  - Harness: `monotonicityApplies`/`equalityApplies` are true for pairs
    where `oracleApplies(a, b)` holds and there is no exact object, no
    class extending an `Array` specialization and no constructor of one
    (so the oracle-less pairs of Task 7, such as the rest-`any`
    signatures, stay unchecked until Task 12). `equalityApplies` also
    leaves out pairs that contain the constructor of an `Array`
    specialization (`hasArrayKeyedConstructor`): `N` gives the
    constructors of equivalent arrays one type, while this task relates
    two array keys only by id; Task 11 removes the exclusion.
  - Harness, `N` (Task 7 ruling, recursive arrays, DS3): Flow's
    specializations of recursive type arguments are not canonical, so two
    separately built `T = T[]` are two classes in Flow and equivalent
    arrays in the IR. After each top-level `normalize`,
    `FlowNormalizer::unifyArrays` unifies every new `Array` specialization
    with a kept one whose element type is the same up to the identity of
    `Array` specializations (`ArrayBisimulation`, co-inductive) and
    redirects the normalized types that named it. Mutation: no
    unification → `HandPickedPairs` fails on its recursive-array pairs.
    The review fix makes `RandomFlowTypes` build such copies and their
    constructors, and keeps the unification of their constructor types
    (ruling: constructors follow the instance merge, DS3); Task 11 also
    redirects a constructor type normalized before its array was
    unified.
  - `deep-subtype-store-function.js` (DS16): in `main`, `function f(x:
    number): number { return x + 1; }`, `class S { static slot: (x: number)
    => mixed = f; }`, `let g: (x: number) => mixed = f;` read by a nested
    function, `S.slot = f; g = f;`, `print(S.slot(1), use())`. `-O0
    -dump-ir`: no `UnionNarrowTrustedInst` between `f`'s value and each
    `StoreFrameInst` (`CHECK-NOT` between them); `-O0`/`-O` `-verify-ir
    -exec` and `%hermes -typed -O -verify-ir` print `2 2`.
  - `deep-subtype-function-union.js` (Review Focus 1), RUN lines like
    `function-type-static-field-nullable.js:8-11`: `%shermes -typed
    -verify-ir` with `-exec` at `-O0` and `-O`, `%hermes -typed -verify-ir
    -O`, and `%shermes -typed -O -dump-ir` with `--check-prefix=IR
    --implicit-check-not='=> string)|function('`. In a function
    expression: `class Animal {}`, `class Dog extends Animal {}`,
    `onAnimal(x: Animal): string` and `onDog(x: Dog): string` returning
    `'animal'` and `'dog'`, and `pick(b: boolean): ((x: Animal) =>
    string) | ((x: Dog) => string)` (`'noinline'`) returning `b ?
    onAnimal : onDog` (Flow types a conditional as the union of its arms,
    `FlowChecker-expr.cpp:2704-2708`); `const f: (x: Dog) => string =
    pick(true); const g: (x: Dog) => string = pick(false);`,
    `print(f(new Dog()), g(new Dog()))` prints `animal dog`. `-O
    -dump-ir`: no line prints a union of two function arms (the implicit
    check), and each of the two `CallInst`s of `pick` has the supertype
    arm as its type: `IR: CallInst {{.*}}(:function((classInstance(Dog))
    => string))`, twice (the annotation's union lowered by IRGen, the
    conditional's join by TypeInference). Written before the change it
    fails on the unabsorbed union; mutation: covariant parameters in
    `functionRule` → the calls keep `(x: Animal)` and the checks fail.
- [ ] **Step 2: Run, verify they fail** (shallow relation; narrow present).
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** unit tests; `update-lit`. Expected: unions absorbing
  function arms, casts between compatible function types removed at `-O`,
  narrows of function pairs gone. By hand: `shermes/function-type-flow.js:16-31`
  (store `[[FOO]]` directly; drop the `LOC` RUN line and checks, which pin
  the narrow's location); `shermes/function-type-static-field.js:13-30` and
  `shermes/function-type-static-field-nullable.js:13-39` (no narrow, comments:
  foo's type is a subtype of bar's, DS5); `shermes/intersect-unrelated-function-types.js`
  (foo becomes `(x: number): number`, the return type `((x: string) =>
  number) | null`; IR check `CheckedTypeCastInst (:null|function((string)
  => number)) %{{[0-9]+}}: null|function((number) => number), ...`);
  `IRGen/flow/function-signature-type.js:10-46` (each case but `sameSig`
  takes two parameters instead of a union, since `optional` and
  `thisParam` now absorb: `(x?: number) => string <: (x: number) =>
  string`, and `Base`, which has no `this`, `<: (this: number, x: number)
  => string` by DS5 rule 2). Full lit green; recursive-type exec tests
  (`recursive-type-exec.js`, `tuple-object-type-exec.js`, already
  `-verify-ir` at `-O0` and `-O`) green. Compile time: rebuild `$R`, compare
  with the baseline (instruction counts within 1%, see Conventions). Work
  bound in time: `ninja -C $R HermesIRTests`, then
  `$R/unittests/IR/HermesIRTests --gtest_also_run_disabled_tests
  --gtest_filter=DeepSubtypeWorkBoundTest.DISABLED_WorkBoundTiming`, and
  record each shape's ratio of the time per walk (`n = 2000` over
  `n = 1000`) in the Test Plan; at most 1.25 (linear in pair states,
  DS10).
- [ ] **Step 5: Commit** `[SH]: Deep subtyping for functions and arrays`.

---

### Task 11: Exact objects, classes extending arrays, array-keyed constructors

DS6's relation without variance (fields compared as invariant, stricter
than Flow, sound), DS7's class rule, the rest of DS8.

**Files:** `lib/IR/TypeContextSubtype.cpp`, `lib/IR/TypeContext.cpp`
(`shallowLeafSubtype`, `areLeafTypesDisjointById`), tests as below.

**Interfaces — consumes:** Task 10's engine, `DeepAnswer` and
`prefilterRejects`; Task 8's private `Type TypeContext::arrayChainEnd(Type
k) const`, declared in `TypeContext.h`, so that `shallowLeafSubtype` and
`areLeafTypesDisjointById` (`TypeContext.cpp`) and `classToArray` and
`arrayKeyedConstructors` (`TypeContextSubtype.cpp`, through `typeOf`) call
the one definition. **Produces:** `exactObjectRule`; the cross-kind
delegations of `leaf`, `classToArray` and `arrayKeyedConstructors`, which
take no frame of their own; the exact-object clause of `prefilterRejects`
(field count, names in order), which `exactObjectRule` asserts on entry
instead of repeating.

**Rules.** Exact objects: `equiv` per field (count and names in order are
the pre-filter's). Class `A` → array `B`: `E = arrayChainEnd(A)` (from
reservation data); `E` an `Array` and `sub(E, B)`. `sub` answers identity
first, so `E == B` holds even when `B` is unfilled (DS10: identity stays
exact); distinct `E` and `B` reach `pair(E, B)`, whose guard answers an
unfilled one by id and sets `unresolved_`. Constructors: `cc(kA) <: cc(kB)`
with `kB` an array: `arrayChainEnd(kA)` an array and
`sub(arrayChainEnd(kA), kB)`, delegated the same way.
Disjointness of two constructors when the decision compared arrays (DS8):
two array keys are never disjoint, whatever their element types
(conservatively: separately specialized `Array<T>` classes can have
equivalent element types, so the IR cannot reliably tell their
constructors apart, DS8); a class key whose chain ends at an array
against a different array key is disjoint iff the array step answers
false and resolved (the other direction is decided nominally, `kB` a
class and `kA` not a subclass, takes no array step and is resolved).

- [ ] **Step 1: Write the failing tests**
  - `DeepSubtypeTest.ExactObjectInvariant`: `{x: num}` vs `{x: ns}`
    unrelated; `{x: L1}` ≡ `{x: L2}`; names or order differing: no walk
    (mutation: the exact-object clause out of `prefilterRejects`; the
    rule's entry assert calls the same predicate, so it cannot fire, and
    the wrong answer, true, fails the test).
  - `DeepSubtypeTest.ClassToArray`: `Foo extends arrNum`:
    `isSubsetOf(Foo, arrNum)`, `!isSubsetOf(arrNum, Foo)`,
    `!isSubsetOf(Foo, arrStr)`, `!areDisjoint(Foo, arrNum)`; `Foo2 extends
    array(L1)` `<: array(L2)`; `Bar = reserveClassInstance(R)` over a
    reserved, unfilled array `R`: `isSubsetOf(Bar, R)` before `R`'s fill
    (identity; mutation: route the class → array rule through the `pair`
    guard → false), and against a distinct `arrNum`: false before `R` is
    filled with `number`, true after (unresolved, not memoized; mutation:
    memoize unresolved answers → still false).
  - `DeepSubtypeTest.ClassConstructorArrayKeys`: `cc(array(L1))` ≡
    `cc(array(L2))`, union keeps the smaller id; `cc(Foo2) <:
    cc(array(L2))`; `areDisjoint(cc(Foo), cc(arrStr))`,
    `intersectTy(...).isNoType()` for `Foo extends arrNum`;
    `!areDisjoint(cc(arrNum), cc(arrStr))` and their intersection the
    first operand, both orders (two array keys always overlap, DS8); the
    constructor of a class over a reserved, unfilled array `R` and
    `cc(arrStr)` are not disjoint before `R`'s fill (unresolved) and are
    disjoint after `R` is filled with `number`.
  - `TypeContextTest.ClassConstructorKind` (Task 8) changes with this
    rule for one pair only: `areDisjoint(cFoo, cArrStr)` replaces Task 8's
    `!areDisjoint(cFoo, cArrStr)` (`Foo`'s chain ends at `arrNum`, filled
    and unrelated to `arrStr`); its comment cites DS8.
    `!areDisjoint(cArrNum, cArrStr)`, `intersectTy(cArrNum, cArrStr) ==
    cArrNum`, `intersectTy(cArrStr, cArrNum) == cArrStr` and the two-arm
    `unionTy(cArrNum, cArrStr)` stay: two array keys always overlap
    (DS8).
  - `FlowLoweringTest.ExprVariantsMerge` (DS9's `Expr`, lowered first in a
    fresh context): the top-level union has 2 arms, `min(id(neg), id(not))`
    and the `num` variant; the `arg` field's union, built while the unary
    variants were unfilled, has 3 arms and is `equivalent` to the top-level
    one. The top-level representative comes from `unionTy`'s one-way
    shortcut: the unary variant lowered first is reserved first, so it is
    the smaller id, and `unionTy(num|first, second)` returns its first
    operand. The tie-break is exercised by `unionTy(argUnion, string)`,
    which normalizes across the stale arms: 3 arms, containing
    `min(id(neg), id(not))` (mutations: dropping both equivalent arms →
    2 arms; cross-input-only normalization → 4 arms; keeping the larger id
    → the larger id present). The mutual-subset shortcut is covered by
    Task 10's `Equivalence`.
  - `FlowLoweringTest.ExprRelations` (DS9's `Expr` in a fresh context; its
    looping union makes `oracleApplies` false, so the harness asserts
    nothing on it): soundness and monotonicity asserted directly, with
    `isSubsetOf` on the lowered ids and `FlowRelation` on the Flow types,
    for the sixteen ordered pairs of `Neg`, `Not`, `Num` (the variants)
    and `Expr`. Flow is cast-free on exactly the four diagonal pairs and
    `Neg`, `Not`, `Num` into `Expr` (7 pairs). The IR is true on those and
    on `Neg` into `Not` and `Not` into `Neg` (9 pairs): the literal merge
    (DS3: `"neg"` and `"not"` both lower to `string`). Monotonicity:
    every Flow-true pair is IR-true. Soundness: the only IR-true pairs that
    Flow rejects are the two merge pairs; `Expr` into a variant and `Num`
    against `Neg` or `Not` (other field names) are false in both.
    Mutations: dropping both equivalent arms (DS9's bug) → `Neg` into
    `Expr` is false (monotonicity fails); `equiv` answering true for
    distinct ids → `Expr` into `Neg` is true (soundness fails).
  - `deep-subtype-array-subclass.js` (Review Focus 5; `typed-new-array.js:59`
    stores the same pair but checks no IR, this test pins it and adds a
    static-field store), in `main`: `class
    Foo extends Array<number> { m(): number { return 1; } }`, `class S {
    static slot: number[] = []; }`, `const f: Foo = new Foo(); const a:
    number[] = f; a.push(3); S.slot = f; print(S.slot[0], a.length);`
    (`push` is not visible on `Foo` in Flow: "property push not defined in
    class Foo"). `-O0 -dump-ir`: no `UnionNarrowTrustedInst
    (:array(number))` with a `classInstance(Foo)` operand in `main` (today
    one before the store into `a` and one before the store into `slot`);
    `-O0`/`-O` `-verify-ir -exec` and `%hermes -typed -O -verify-ir` print
    `3 1`.
  - `deep-subtype-tagged-union-exec.js` (Review Focus 3): `type Neg = {op:
    "neg", arg: Expr | null, val: number}; type Not = {op: "not", arg: Expr
    | null, val: number}; type Expr = Neg | Not;` in `main`, a recursive
    `depth(e: Expr | null): number` that returns 0 for `null`, else reads
    `node.arg` through `const node: Expr = (e: any);` (Flow does not narrow
    the union for the property read), over a three-node chain built from
    literals typed `Neg`/`Not` (a literal under the union constraint is
    rejected); `-O0`/`-O` `-verify-ir -exec`, `%hermes -typed -O
    -verify-ir`, printing `3`; and a hand-written `%FileCheck
    --match-full-lines` RUN line on `-typed -O0 -dump-ir
    -Xdump-functions=depth` that checks `depth`'s header, written before
    the change as today's header with its second top-level exact-object
    arm removed (`null` and one exact-object arm; the nested spellings in
    the header are not arms of the parameter's union).
  - Harness: equality and monotonicity extended to pairs whose exact
    objects have only invariant fields in Flow (`monotonicityApplies` is
    `oracleApplies(a, b)` and no read-only or write-only field,
    `hasVariantField`; `equalityApplies` is `monotonicityApplies`), and to
    the array-class pairs and the constructors of `Array` specializations
    (Task 10's `hasArrayKeyedConstructor` exclusion goes). An indexer
    object stays out until Task 12, and so do `Expr`'s looping unions,
    asserted directly above. `unifyArrays` also redirects the unified
    copy's class constructor type to the kept array's (ruling: the oracle
    must apply "constructors follow the instance merge" in invariant
    positions, where Flow's `equals` compares constructor types by id);
    `HandPickedPairs` gains the minimal pair, `[Class<A>]` against
    `[Class<A'>]` with `A = A[]` and a rebuilt copy `A'`.
- [ ] **Step 2: Run, verify they fail** (objects by id; no class → array
  rule; narrows present in the array-subclass dump; two exact-object arms
  in the tagged-union dump; `ClassConstructorKind`'s new assertion fails).
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`: narrows of class → array pairs and
  redundant casts between such types disappear; no hand-written test is
  known to change. Full lit and harness green.
- [ ] **Step 5: Commit** `[SH]: Deep subtyping for objects and array classes`.

---

### Task 12: Exact-object field variance (DS6; reverses D8)

**Files:**
- Modify: `include/hermes/IR/TypeContext.h` — `enum class
  ObjectFieldVariance : uint8_t { Invariant, ReadOnly, WriteOnly };`
  (named apart from `flow::FieldVariance`); `ExactObjectField` (`:649-653`)
  gains `ObjectFieldVariance variance{ObjectFieldVariance::Invariant}` (class
  fields stay invariant; `createClassInstance`/`fillClassInstance` assert
  it); `ExactObjectInternKey::Field` (`:359-402`) gains the variance (hash
  and equality); docs of the key and of `createExactObject` (`:817-837`)
  replace D8 with DS6.
- Modify: `lib/IR/TypeContext.cpp` — `createExactObject` key (`:454-467`);
  printing (`:891-903`): `+` or `-` before the possibly quoted name.
- Modify: `lib/IR/TypeContextSubtype.cpp` — `exactObjectRule` (Task 11): a
  non-invariant source field matches only the same variance; invariant
  destination `equiv`, read-only `sub(tA, tB)`, write-only `sub(tB, tA)`.
- Modify: `lib/IRGen/FlowTypeLowering.cpp` — `lowerExactObjectType` copies
  Flow's `FieldVariance` (`FlowContext.h:576-600`); the D8 comment (was
  `ESTreeIRGen-typed-class.cpp:855-860`) states DS6.
- Modify (review fix): `lib/IRGen/ESTreeIRGen-expr.cpp` —
  `emitMemberStore` sets the `nonPointer` flag of a `PrStoreInst` to
  false for a write-only field, whose type bounds the new value but not
  the one it replaces (DS6); `IRGen/flow/exact-object-variance-indexer.js`
  pins the flag, `false` for `{-x: number}` and `true` for `{x: number}`.
  Nothing reads the flag yet (dz `01a27f63-dd95`).
- Test: `DeepSubtypeTest`, `TypeContextTest`, `FlowLoweringTest`; new
  `unittests/Optimizer/Scalar/ObjectStackPromotionTest.cpp`; new
  `test/shermes/deep-subtype-store-object.js`; the harness.

- [ ] **Step 1: Write the failing tests**
  - `DeepSubtypeTest.ExactObjectVariance` (one mutation per rule):
    `{x: num} <: {+x: ns}`, `{+x: num} <: {+x: ns}`, `{+x: ns}` not `<:
    {+x: num}`; `{x: num} <: {-x: num}`, `{-x: ns} <: {-x: num}`, `{-x:
    num}` not `<: {-x: ns}`; `{+x: num}` not `<: {x: num}`; `{-x: num}`
    not `<: {+x: num}`; `{x: num}` not `<: {x: ns}`.
  - `TypeContextTest`: `{x}`, `{+x}`, `{-x}` (all `number`) are three ids;
    prints `"exactObject(+x: number)"`, `"exactObject(-x: number)"`;
    totality samples `exactObject(+x: number)`, `exactObject(-x: number)`,
    `exactObject(+x: string|number)`.
  - `FlowLoweringTest`: `{+x: number}` lowers to
    `"exactObject(+x: number)"`.
  - `FlowLoweringTest.ReadonlyUnionAfterFill` (DS10's example, needs
    read-only covariance): lower `U = {+n: U} | {+n: mixed}` in a fresh
    context; the result is `exactObject(+n: any)` (one arm); lowering the
    arm `{+n: U}` again through the same lowering returns the reserved
    entry `A`; `A`'s field type, the inner union built before `A`'s fill,
    has 2 arms and is `equivalent` to the result; `unionTy(inner, number)`
    has 2 arms, `exactObject(+n: any)` and `number`. Mutations: memoize
    unresolved answers (the result keeps both arms); cross-input-only
    normalization (3 arms). Soundness and monotonicity on `U` (its looping
    union makes `oracleApplies` false, so the harness does not see it
    before this task) are asserted directly, with `isSubsetOf` on the
    lowered ids and `FlowRelation` on the Flow types, for the nine ordered
    pairs of `A`, `M = {+n: mixed}` and `U`: Flow is cast-free on `(A, A)`,
    `(M, M)`, `(U, U)`, `(A, M)`, `(A, U)`, `(M, U)`, `(U, M)` and on no
    other, and the IR is true on exactly the same seven, so no recorded
    merge is involved. Mutation: read-only fields compared as invariant
    (Task 11's rule) → `(A, M)` is false (monotonicity fails).
  - `ObjectStackPromotionTest.FollowsTrustedNarrowChain`: with `IRBuilder`,
    the pre-promotion IR of `chain` in `object-stack-promotion-narrow.js`
    as IRGen emits it today (an `AllocTypedObjectInst` with keys `x` and
    `y`, two nested `UnionNarrowTrustedInst`s, a `PrLoadInst` through the
    second); after `PM.addObjectStackPromotion()` no `AllocTypedObjectInst`
    remains and `verifyModule` passes (mutation: non-transitive
    `collectObjectAliases`, `ObjectStackPromotion.cpp:27-35`). It keeps the
    case the lit test loses: after this task no IRGen path produces a
    narrow of a narrow. Added to `unittests/Optimizer/CMakeLists.txt`.
  - `deep-subtype-store-object.js` (DS16): `const o: {x: number} = {x: 1};`,
    a static `{+x: mixed}` field and a captured `{+x: mixed}` variable
    assigned `o`; `-O0 -dump-ir`: no narrow before the stores;
    `-verify-ir -exec` at `-O0`/`-O`: `1 1`.
  - Harness: `kEraseVariance` and its branch are deleted (`N` keeps
    variance; the Test Plan's mutation that erases it is a temporary edit
    of `normalizeObject`), and so are `monotonicityApplies`,
    `equalityApplies` and `hasVariantField`: `checkPair` checks
    monotonicity on every pair, the oracle-less pairs of Task 7 included
    (the Test Plan names them), and soundness and equality where
    `oracleApplies`.
- [ ] **Step 2: Run, verify they fail** (one id for all three; narrows;
  `ReadonlyUnionAfterFill` keeps two arms at the top under invariant
  fields). `FollowsTrustedNarrowChain` pins existing behavior: record that
  it passes before the task and fails under its mutation.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`. Expected: `Optimizer/flow/object-stack-promotion-narrow.js`
  unchanged by `update-lit` (`chain` is fully promoted before and after:
  no allocation and no narrow in its `-O` baseline); rewrite its comment
  by hand (`:57-62`: IRGen now emits one narrow, the allocation's; the
  readonly, wider store needs none),
  `Optimizer/flow/tuple-object-literal-type.js:40-56`, all in its
  auto-generated block: `widen`'s second narrow (baseline line 110)
  disappears, the store (line 111) takes the first narrow's
  `exactObject(x: number)`, and the scope (line 103) and the return type
  (line 105) print `exactObject(+x: string|number)`; its comment (`:39-43`)
  is rewritten by hand. By hand: `IRGen/flow/exact-object-variance-indexer.js:21-52`
  (headers `exactObject(+x: number)`, `exactObject(-x: number)`; the stores
  still need no narrow, now because `{x: number}` is a subtype of both
  field types; variables typed `empty|exactObject(+x: number)` and
  `empty|exactObject(-x: number)`; comments cite DS6, not D8). Full lit and
  harness green.
- [ ] **Step 5: Commit** `[SH]: Add field variance to IR exact objects`.

---

### Task 13: Remove the narrow on store (DS12)

**Files:** `lib/IRGen/ESTreeIRGen-expr.cpp:34-49` — delete the
`UnionNarrowTrustedInst` branch and its comment. The allocation narrows and
`ObjectStackPromotion`'s look-through stay. Since Tasks 9–12 every pair that
Flow accepts without a cast is a subset. The branch also covered pairs that
Flow accepts only with a checked cast (DS2: arity and rest changes; a
nullable `?S` into a supertype of `S`, through `tryNarrowType`) at stores
with no `ImplicitCheckedCast`: for-of targets, destructuring targets
(identifier, member and nested-pattern leaves) and destructuring defaults.
Those pairs get the cast an assignment gets, at every store (DS12):
`LReference::emitStore` takes the Flow type of the stored value, and
`narrowToFlowType` emits a `CheckedTypeCastInst` when
`FlowRelation::canAFlowIntoB` does not accept the flow without a cast and the
value's IR type is not already a subset of the target's. A
destructuring default that needs a cast gets an `ImplicitCheckedCast`
(`FlowChecker-expr.cpp`, as declaration patterns already do). The internal
error remains for a pair that Flow accepts cast-free but whose IR types are
not a subset, and for a disjoint pair.

As built, three more changes, from the reviews' rulings:
- **Field initializers** (Task 10 review, finding 7): `genFieldInitFunction`
  stores a static or instance field initializer's value through
  `narrowToFlowType` with the field's declared type, as other stores do
  (it stored it unchecked). The check changes no IR for an accepted
  program (each expression is already narrowed to its own Flow type, and
  the checker casts an initializer that needs a cast); a pair that the IR
  relation fails to relate becomes the internal error instead of invalid
  IR (DS12). `test/shermes/class-field-init-store.js` covers covariant
  stores at both kinds of initializer. It passes without the check too:
  only under a relation mutation do the two differ, with the internal
  error against invalid IR (the Test Plan of `[SH]: Remove the trusted
  narrow on store`).
- **Values with a default** (fix round 2): a typed value that may be
  `undefined` (an indexer's value type, a `T | void` field) is narrowed by
  `undefined` on the `!== undefined` edge in `emitOptionalInitialization`
  before it is merged with the default; an `any` value is left alone, and
  so is a value that can only be `undefined` (a `void` field), whose
  defined edge is never taken (DS12). Test:
  `test/shermes/destructuring-default-narrow.js`.
- **Parameters with a default** (fix round 2, pinned in round 3; ruling:
  parity with parameters without one, values from untyped code are D10
  step 3): they get the same merge, so the parameter is the declared type
  after it and its store has no cast. Test:
  `test/shermes/param-default-narrow.js`.

The checked-cast stores are tested in `test/shermes` by
`store-checked-cast-{arity,default,forof-pattern,maybe}.js`.

- [ ] **Step 1:** delete the branch; emit the checked cast at the stores
  above.
- [ ] **Step 2:** lit tests that store such pairs through each kind of
  target (for-of declarations and identifiers, tuple, array, object,
  indexer, nested and member destructuring targets, for-of patterns,
  defaults, `?S` into a supertype), at `-O0` and `-O` with `-verify-ir` on
  `shermes -exec` and `hermes`, each with an IR check of the
  `CheckedTypeCastInst`; each test fails with the internal error on the
  branch deletion alone. Full lit otherwise unchanged; `update-lit`
  changes no file under `test/`; harness green. Compile time vs. the
  baseline: every instruction-count median within 1% (wall-clock
  secondary, see Conventions); record the table in the Test Plan, the
  typed raytracer labeled `raytracer.js` alone (the three-file program is
  unmeasured, see Conventions).
- [ ] **Step 3: Commit** `[SH]: Remove the trusted narrow on store`.

---

### Task 14: Documents

**Files:**
- `doc/plans/ir-type/phase3-5-design.md`: D3 (`:94-96`, the operations now
  need cycle handling, DS10), D4 (deferred part done), D8 (reversed, DS6),
  D9 (`:236-242`, the pairs that qualify, DS12), the note after D10
  (`:374-386`, name the DS13 merge).
- `doc/plans/ir-type/typed-functioncode-design.md`: FC1 and FC5 (constructor
  closures, DS8), FC10 (`:396-398`, a constructor without an explicit
  signature no longer lowers to `object`).
- `doc/plans/ir-type/HANDOFF.md`: D4/D8/D9 lines (`:90-101`), "What landed"
  (this stack, one line per commit), green bar, "What remains" (`:370-387`),
  the `01a1cb5b-f083` entry (`:419-426`), the gotchas on reserved entries
  and the D8 constraint (`:343-353`).
- `doc/plans/ir-type/HANDOFF.md:380-382` (explicit item, DS14): the
  sentence "Order: class checks; deep subtyping plus the untyped-value
  strategy; structural checks" pairs the strategy for values without
  descriptors with deep subtyping, which DS14 reverses (Task 1 moved it to
  D10 step 3 in `phase3-5-design.md`). Rewrite it to: class checks; deep
  subtyping (this stack); then, with D10 step 3, the strategy for values
  without descriptors and the structural checks. Keep `:376-379` ("need
  deep structural subtyping and a strategy for values without descriptors
  first") consistent with it. Locate by text; earlier edits shift lines.
- dz: `dz comment 01a1d4ff-efd8 -m "..."`: the `widen` producer returns a
  value within its declared type since DS6 (Task 12); the async producer
  remains.

- [ ] **Step 1:** edit, the `HANDOFF.md:380-382` item included; every
  claim cites the commit or file:line.
- [ ] **Step 2:** full lit and unit tests green (documentation only).
- [ ] **Step 3: Commit** `[SH]: Document deep structural subtyping`.

---

## Self-review

- **Spec coverage:** DS1/DS2 → Global Constraints, Tasks 10–12, harness;
  DS3 → Tasks 4 (canonical), 5 (`empty`), 7 (`N`), 10 (non-array rest);
  DS4 → 3, 4; DS5 → 10; DS6 → 11 (invariant), 12; DS7 → 10, 11; DS8 → 8,
  9, 11; DS9 → 6, 10, 11; DS10 → 10 (engine, memo, unfilled, pre-filter,
  work bound, budget), 13 (budget); DS11 → 10; DS12 → 10–13, 14 (dz note);
  DS13 → 7 (`N`), 10 (comment), 14; DS14 → 1; DS15 → 1, 2; DS16 → 7, 9–12.
  Test strategy: every bullet maps to a named test above.
- **Type consistency:** `FlowTypeLowering::lower`, `FlowTypeBuilder` (1, 7),
  `FlowRelation` (2), `isParamOmittable` (3), `createClassConstructor`,
  `getClassConstructorInstance`, `arrayChainEnd` (8), `setClassConstructorType`,
  `getClassConstructorType`, `markTypedClassConstructor` (9), `equivalent`,
  `subsetBy`, `leafMaskSubset`, `typeOf`, `shallowLeafSubtype`,
  `DeepAnswer`, `deepLeafSubtype`, `prefilterRejects`, `SubtypeQuery`,
  `testDeepWalks` (10),
  `exactObjectRule` (11, 12), `ObjectFieldVariance` (12),
  `FlowNormalizer`, `oracleApplies`, `checkPair` (7). Temporary harness
  filters, built and deleted within the plan: `includePair` (7, deleted
  in 9), `kEraseVariance`, `monotonicityApplies`, `equalityApplies` (7,
  deleted in 12), `hasArrayKeyedConstructor` (10, deleted in 11),
  `hasVariantField` (11, deleted in 12).
- **Spec gaps found while planning** (no design decision changed):
  1. The work-bound stress test cannot run as compiled programs: Flow's own
     `canAFlowIntoB` has no reuse (`FlowRelation`, was `FlowChecker.cpp:3205-3215,
     3347-3366`), so FlowChecker is exponential on the `A_i` chain before
     the IR is reached; Task 10 measures the IR relation by walk counts
     and times it in a disabled unit test run in the Release tree.
  2. Hand-written tests the spec's steps do not list: `function-signature-type.js`,
     `function-type-static-field.js`, `function-type-static-field-nullable.js`,
     `intersect-unrelated-function-types.js` (Task 10);
     `typed-class-method-this.js:33`, `array-class-allocation.js:37`
     (Task 9); unit tests `ArrayFunctionAlgebra:1839-1840` and
     `IntersectOverlappingUnrelatedReturnsFirst:2219-2236`, which assert
     D4 for function pairs DS5 relates (Task 10).
  3. `test/shermes/typed-new-array.js` already stores a class extending
     `Array<T>` into `T[]` (`:23, 34, 38, 59`) and runs it at `-O0` and
     `-O` with `-verify-ir -exec`, so step 9's "full lit suite is the
     regression evidence" covers DS7's pair at run time; no test checks its
     IR (no narrow) or a static-field store. Task 11 adds one that does.
  4. After step 8 no IRGen path builds a narrow chain, so
     `object-stack-promotion-narrow.js`'s chain can only be kept as an
     `IRBuilder` unit test (Task 12).
  5. The print form of a constructor with an `Array<T>` key is not
     specified (Task 8 picks `classConstructor(array(T))`).
  6. The budget names `benchmarks/raytracer/typed`, whose three-file
     program does not compile at this revision (`asciiz.js:23, 33`);
     the plan measures `raytracer.js` alone and records the full program
     as unmeasured (Conventions).
