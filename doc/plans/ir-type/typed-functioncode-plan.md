# Typed FunctionCode Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use
> superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use
> checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give every IR `Function` exactly one signature, carried in its
FunctionCode type (`functionCode(S)`, or `functionCode(untyped)` for untyped
code), derive closure types from it, and keep the inferred parameter and
return types within it.

**Architecture:** `TypeContext` gets payload forms of the FunctionCode kind
and a new refined object kind `untypedFunction`. `Function::functionType_` is
deleted; `Function::getFunctionType()` derives the closure type from the
code type. IRGen sets the code type (and `returnType_`) when it creates each
function; `LowerGeneratorFunction` replaces the inner function's signature;
the verifier enforces FC5.

**Tech Stack:** C++17, Hermes IR (`include/hermes/IR`, `lib/IR`), IRGen
(`lib/IRGen`), optimizer (`lib/Optimizer/Scalar`), SH backend, gtest
(`HermesIRTests`, `HermesOptimizerTests`), lit with `%FileCheckOrRegen`.

**Spec:** [typed-functioncode-design.md](typed-functioncode-design.md)
(decisions FC1–FC10). Context: D1–D10 in
[phase3-5-design.md](phase3-5-design.md), [HANDOFF.md](HANDOFF.md).

**State at time of writing** (stack top 4420642f944d "[SH]: Design typed
FunctionCode", on D131447051; every line number below is at that
revision, verified by reading). Green bar at D131447051: `HermesIRTests`
126 passed, `check-hermes` 4555 expected passes, 0 unexpected.

## Global Constraints

- One signature per function: the type of a call to it and of its closures
  (spec, "Model"). Inference never replaces it (decision (a)); only a
  lowering that changes the calling convention does (FC9).
- `functionCode(S)` ⊂ `functionCode`; `functionCode(S1)`, `functionCode(S2)`
  (S1 ≠ S2) and `functionCode(untyped)` are pairwise disjoint; no
  FunctionCode form is an object kind, refined, or part of `AnyType` (FC3).
- Plain `functionCode` (`Type::createFunctionCode()`) remains only as the
  top of the kind; after Task 6 no `Function` has it (FC1, FC6).
- `untypedFunction` ⊂ `object`, an object kind for D2; not a subtype or
  supertype of any `Function(S)`; `areDisjoint` with `Function(S)` stays
  false; intersections follow D9 (FC6).
- The return type of an async function's or generator's signature is
  `object`, the type of a call (FC2), until promise/generator types exist
  (dz `01a1cb5b-f083`). Flow's `TypedFunctionType` keeps the annotation.
- `Type::createUint32()` is an alias of `number` (`TypeContext.h:499-501`),
  so the lowered inner generator's `action` is `number` (FC9).
- No runtime change (FC8), except Task 5's fix of the `this` miscompile
  (untyped functions nested in typed methods, untyped static methods; spec
  FC10): codegen treats every new kind as `object` (D2); exec output of
  every existing test is unchanged.
- Out of scope: checking call arguments against `S`.

## Conventions

- **Build dir:** `B=$(sed -n 's/^BUILD_DIR=//p'
  /data/users/tmikov/scratch/irtype-work/fctype-builddir.txt)` (clang,
  ASan+Debug, outside the checkout). Never build inside the checkout. One
  build at a time.
- **Build:** `ninja -C $B shermes hermes HermesIRTests` (add
  `HermesOptimizerTests` in Task 0).
- **Unit tests:** `ASAN_OPTIONS=detect_leaks=0 $B/unittests/IR/HermesIRTests
  --gtest_filter=<filter>`.
- **Lit:** `ASAN_OPTIONS=detect_leaks=0 ninja -C $B check-hermes`, scoped with
  `LIT_FILTER=<regex>`. `check-hermes` also runs the gtest binaries.
- **Baselines:** `ASAN_OPTIONS=detect_leaks=0 ninja -C $B update-lit` only
  after the expected diffs are understood; read `sl diff` of every changed
  test and revert anything the task does not explain. Tests with hand-written
  `%FileCheck` lines are not regenerated; fix them by hand. Known ones:
  function types — `IRGen/flow/class-reserved-superclass.js`,
  `IRGen/flow/function-signature-type.js`,
  `shermes/function-type-static-field.js`,
  `shermes/function-type-static-field-nullable.js`,
  `shermes/intersect-unrelated-function-types.js`,
  `shermes/function-type-flow.js`, `shermes/typed-async-generator-call.js`;
  function headers (Task 3) —
  `IRGen/flow/exact-object-variance-indexer.js`,
  `shermes/typed-async-generator-params.js` (and three tests above:
  the two `IRGen/flow` ones and `typed-async-generator-call.js`);
  FunctionCode operands and untyped closures —
  `IRGen/flow/array-class-allocation.js`, `Optimizer/dead_functions.js`,
  `Optimizer/inline-allocstack.js`, `Optimizer/inline-throw-into-try.js`,
  `shermes/typed-implicit-ctor-params.js`. This is the full hand-written
  list (spec, implementation step 10).
- **Recursive types** run under `timeout 60`.
- **Format/lint:** `arc f` on touched `.cpp`/`.h`; `arc lint` clean.
- **Commits:** one commit per task, explicit paths, Meta format: `[SH]:
  subject` (≤ 50 chars), Summary, Test Plan (each new test, how it failed
  before the change or under the named mutation, and the green-bar counts),
  `Reviewers: #hermes`. Review fixes are folded into the task's own commit
  while it is on top. Never `jf submit`.
- **Evidence** (DESIGN-PRINCIPLES.md §6): run every new test against the
  unchanged code (or the named mutation), record the failure, then restore.

## Review Focus

1. **`this` of functions in typed classes** (spec FC10, "The `this`
   parameter of every function"). `genBasicFunction` propagates
   `typedClassContext` to every function it compiles
   (`ESTreeIRGen-func.cpp:375, 385`), and `emitFunctionPrologue` types `this`
   as the class instance whenever there is no Flow `this` (`:802-809`). An
   untyped `function () { return this === undefined; }` inside a typed
   method therefore gets `this: classInstance(C)`, which `areDisjoint` makes
   disjoint from `undefined`; `hermes -typed -O` prints `false` (reproduced,
   spec FC10). Expected: `this` is `any`. But an untyped method of a typed
   class keeps the class's `this` (Flow types it so; with `any`, IRGen
   would cast `this` at its uses), and an untyped static method gets the
   class constructor type. Tests in Task 5.
2. **Recursive signatures through `this`, a parameter or the rest type**,
   and the FunctionCode of a recursive signature: printing must terminate
   with the right `^N`. Tests in Task 2.
3. **Optional parameters narrowed at `-O`** (`f(x?: number)` called only as
   `f()`): the narrowed `JSDynamicParam` is `undefined`, inside `S`'s
   parameter only through the optional `undefined` (FC5). Test in Task 7.
4. **Generators with non-simple parameters** (defaults, destructuring) and
   **async arrows** (`GeneratorInnerArrow`, no `this`) through
   `LowerGeneratorFunction`. Tests in Task 4.
5. **Untyped (legacy) classes and untyped closures in typed files at `-O`
   with `-verify-ir`**, on both backends. Test in Task 6.

---

### Task 0: Fix the result type of `HBCCallWithArgCountInst`

`inferHBCCallWithArgCountInst` returns the callee's `getType()`, the
`functionCode` leaf, as the call's type (`TypeInference.cpp:793-798`), where
`inferCallInst` returns `F->getReturnType()` (`:787-792`). TypeInference runs
before `LowerCalls` in both lowering pipelines
(`lib/BCGen/HBC/LoweringPipelines.cpp:43, 62`; `lib/BCGen/SH/SH.cpp:2762,
2790`), so no compiler pipeline reaches it; a unit test can. With the bug,
the inferred `functionCode` is intersected with the pre-pass type `any`
(`checkAndSetPrePassType`, `:1215-1236`), which is disjoint from it, so the
call ends up `notype`.

**Files:**
- Modify: `lib/Optimizer/Scalar/TypeInference.cpp:796`
- Create: `unittests/Optimizer/Scalar/TypeInferenceTest.cpp`
- Modify: `unittests/Optimizer/CMakeLists.txt:6-10` (add the source)

**Interfaces:** none.

- [ ] **Step 1: Write the failing test**
  `TEST(TypeInferenceTest, HBCCallWithArgCountTakesCalleeReturnType)`:
  build a `Module`; a callee `F` (`IRBuilder::createFunction`) whose body is
  `ReturnInst(getLiteralNumber(1))`; a `createTopLevelFunction("global",
  true)` whose body is `call = createHBCCallWithArgCount(/*callee*/
  getLiteralUndefined(), /*target*/ F, false, getEmptySentinel(),
  getLiteralUndefined(), getLiteralNumber(1), getLiteralUndefined(), {})`
  then `ReturnInst(call)`. Run `PassManager PM; PM.addTypeInference();
  PM.run(&M);`. Assert `EXPECT_EQ(call->getType(), Type::createNumber())`
  and `EXPECT_EQ(F->getReturnType(), Type::createNumber())`.
- [ ] **Step 2: Run it, verify it fails**
  `ninja -C $B HermesOptimizerTests && $B/unittests/Optimizer/HermesOptimizerTests
  --gtest_filter='TypeInferenceTest.*'`. Expected: FAIL, the call's type is
  `notype` (print it with `M.getTypeContext().fmt(...)` in the failure
  message).
- [ ] **Step 3: Fix:** return `F->getReturnType()` at `:796`.
- [ ] **Step 4: Run it, verify it passes;** run `HermesIRTests` and full lit
  (no baseline changes expected).
- [ ] **Step 5: Commit** `[SH]: Fix result type of HBCCallWithArgCount`.

---

### Task 1: FunctionCode forms in `TypeContext`

FC1, FC3, and the code half of FC6. No IR user yet, so no baseline changes.

**Files:**
- Modify: `include/hermes/IR/TypeContext.h` — `TypeEntry` union
  (`:160-207`): add `struct { uint32_t sigTypeId; bool isUntyped; }
  functionCode;`; factories and accessors next to the Function ones
  (`:837-891`); intern table next to `functionInternTable_`
  (`:1120-1124`); doc of `Type::createFunctionCode`/`isFunctionCodeType`
  (`:514-516`, `:581-583`: "the plain form, the top of the kind").
- Modify: `lib/IR/TypeContext.cpp` — factories after `createFunction`
  (`:508-563`); `isLeafSubtypeById` (`:579-598`); `areLeafTypesDisjointById`
  (`:600-621`); constructor entry 12 (`:1452-1454`) sets the plain payload
  explicitly (`sigTypeId = kNoTypeId`, `isUntyped = false`).
- Test: `unittests/IR/TypeContextTest.cpp`.

**Interfaces — produces:**
- `Type TypeContext::createFunctionCode(Type sig)` — asserts
  `getKind(sig) == TypeKind::Function`; interned by `sig`'s id
  (`llvh::DenseMap<uint32_t, uint32_t> functionCodeInternTable_`); `sig` may
  be a reserved, still unfilled Function (only its id is stored). Entry kind
  `TypeKind::FunctionCode`, `primMask` `kNotMaskable`.
- `Type TypeContext::createUntypedFunctionCode()` — one entry per context,
  created on first use (`isUntyped = true`, `sigTypeId = kNoTypeId`).
- `llvh::Optional<Type> TypeContext::getFunctionCodeSignature(Type t) const`
  — asserts kind FunctionCode; `None` for the plain and untyped forms.
- `bool TypeContext::isUntypedFunctionCode(Type t) const` — true only for
  the untyped form.

**Algebra (the only code change in the algebra):**
- `isLeafSubtypeById(a, b)`, after `a == b`: if both kinds are
  FunctionCode, return `b == kFunctionCodeId`.
- `areLeafTypesDisjointById(a, b)`: if both kinds are FunctionCode, return
  `a != b && a != kFunctionCodeId && b != kFunctionCodeId`.
- Everything else follows: `intersectLeafTy` returns the subset or `NoType`
  (its D9 assert at `:1164-1166` is never reached); unions keep distinct
  payload forms and drop them under plain `functionCode`.

- [ ] **Step 1: Write the failing tests**
  - `TypeContextTest.FunctionCodeConstructionAndInterning`: with
    `S1 = createFunction(num, none, none, {}, false, false)` and
    `S2 = createFunction(str, none, none, {}, false, false)`:
    `createFunctionCode(S1) == createFunctionCode(S1)`;
    `createFunctionCode(S1) != createFunctionCode(S2)`;
    `getKind(c1) == TypeKind::FunctionCode`;
    `*getFunctionCodeSignature(c1) == S1`;
    `!getFunctionCodeSignature(Type::createFunctionCode())`;
    `u = createUntypedFunctionCode()`, `createUntypedFunctionCode() == u`,
    `u != Type::createFunctionCode()`, `isUntypedFunctionCode(u)`,
    `!getFunctionCodeSignature(u)`, `!isUntypedFunctionCode(c1)`,
    `!isUntypedFunctionCode(Type::createFunctionCode())`; a reserved
    `r = reserveFunction()` gives `*getFunctionCodeSignature(
    createFunctionCode(r)) == r` before and after `fillFunction`.
  - `TypeContextTest.FunctionCodeAlgebra`: `isSubsetOf(c1, plain)`,
    `!isSubsetOf(plain, c1)`, `!isSubsetOf(c1, c2)`, `areDisjoint(c1, c2)`,
    `areDisjoint(c1, u)`, `!areDisjoint(c1, plain)`,
    `intersectTy(c1, c2).isNoType()`, `intersectTy(c1, plain) == c1`,
    `intersectTy(plain, c1) == c1`, `unionTy(c1, plain) == plain`,
    `countKinds(unionTy(c1, c2)) == 2`, `!isSubsetOf(c1, Object)`,
    `!isSubsetOf(c1, any)`, `areDisjoint(c1, S1)` (code vs closure),
    `!canBeObject(c1)`, `testPrimMask(c1) == kNotMaskable`,
    `subtractTy(c1, c2) == c1`.
  - Extend `FactoriesAllocateOnlyOnCacheMiss` (`:1177`): a repeated
    `createFunctionCode(S1)` and `createUntypedFunctionCode()` add no entry.
  - `TypeAlgebraTotalityTest` (`:2219-2315`): add samples
    `{"functionCode(fnNum)", createFunctionCode(fnNum)}`,
    `{"functionCode(fnStr)", createFunctionCode(fnStr)}`,
    `{"functionCode(F)", createFunctionCode(selfFn)}`,
    `{"functionCode(untyped)", createUntypedFunctionCode()}`,
    `{"functionCode(fnNum)|functionCode(fnStr)", unionTy(...)}` (47 samples).
- [ ] **Step 2: Run, verify they fail** — they do not compile (no
  factories). Then implement the factories with the algebra branches
  removed and run `--gtest_filter='TypeContextTest.FunctionCode*:
  TypeAlgebraTotalityTest.*'`: expected FAIL in `SubsetIsPartialOrder`
  (antisymmetry: `functionCode(fnNum)` and `functionCode(fnStr)` are
  mutual subsets, because `isLeafSubtype` compares kinds) and in
  `FunctionCodeAlgebra`. Record both.
- [ ] **Step 3: Add the two algebra branches.** Mutation to record: drop
  only the `areLeafTypesDisjointById` branch — `FunctionCodeAlgebra` fails
  (or the `intersectLeafTy` assert fires).
- [ ] **Step 4: Run `HermesIRTests` and full lit;** all green, no
  baseline change.
- [ ] **Step 5: Commit** `[SH]: Add typed FunctionCode forms to TypeContext`.

---

### Task 2: Print full signatures (FC7)

Today a `Function` prints only its return type
(`printStructuralPayload`, `TypeContext.cpp:720-722`), so
`IRGen/flow/function-signature-type.js` checks seven distinct signatures
that all print `function(string)`.

**Format (exact copy).** `SIG(S)` is `FLAGS "(" PARAMS ") => " RET`:
- `FLAGS`: `""`, `"async "`, `"generator "` or `"async generator "`;
- `PARAMS`, joined by `", "`: `this: T` if `S` has a `this` type; each
  fixed parameter's type, followed by `=` if it is optional; `...R` for the
  rest type `R` (the lowered rest annotation, e.g. `array(number)`);
- `RET`: the return type.

Each type is printed by `printType` with the existing enclosing stack.
- `Function`: `function(` SIG `)`, e.g. `function(() => number)`,
  `function((this: classInstance(C), number, string|number=,
  ...array(number)) => undefined)`, `function(async (number) => number)`.
- `functionCode(S)`: `functionCode(` SIG(S) `)`, with `S`'s id pushed on the
  enclosing stack while SIG is printed, so `^N` counts it.
- `functionCode(untyped)`: `functionCode(untyped)`; plain: `functionCode`.

**Files:**
- Modify: `lib/IR/TypeContext.cpp` — `printLeaf` (`:679-709`), the Function
  case of `printStructuralPayload` (`:720-722`).
- Modify: `include/hermes/IR/TypeContext.h:995-1018` (doc and examples of
  `print`: `type F = () => F | null` prints `function(() => null|^1)`).
- Test: `unittests/IR/TypeContextTest.cpp`; lit baselines.

**Interfaces — consumes:** Task 1 accessors.

- [ ] **Step 1: Write the failing tests**
  - `TypeContextTest.FunctionPrintFullSignature` (expected strings written
    by hand from the format):
    `(number) => string` → `"function((number) => string)"`;
    `this: number`, params `number`, optional `string|number`, rest
    `array(number)`, ret `undefined` →
    `"function((this: number, number, string|number=, ...array(number)) => undefined)"`;
    async, generator and both, `() => number` →
    `"function(async () => number)"`, `"function(generator () => number)"`,
    `"function(async generator () => number)"`;
    `type G = (g: G) => number` → `"function((^1) => number)"`;
    `type H = (this: H) => void` → `"function((this: ^1) => undefined)"`;
    `type R = (...r: R[]) => void` → `"function((...array(^2)) => undefined)"`.
  - `TypeContextTest.FunctionCodePrint`: `createFunctionCode((number) =>
    string)` → `"functionCode((number) => string)"`; with `type F = (x:
    number) => F | null` built by reserve/fill, `"functionCode((number) =>
    null|^1)"`; `"functionCode(untyped)"`; plain `"functionCode"`.
  - Update the expected strings of the existing tests that print functions
    (`ArrayFunctionPrint` `:1733-1749`, `RecursiveTypePrint` `:1775-1812`,
    `TupleExactObjectPrint` `:2070-2073`, `RecursiveTupleExactObjectPrint`
    `:2150-2151`) to the new format, derived by hand.
  - `IRGen/flow/function-signature-type.js`: change each
    `function(string)` to the full signature of its alias, so every pair
    is visibly distinct.
- [ ] **Step 2: Run, verify they fail** (old format printed).
- [ ] **Step 3: Implement** the format in `printLeaf`/
  `printStructuralPayload`. `PrintingTerminates` and `timeout 60` guard
  recursion.
- [ ] **Step 4:** `HermesIRTests` green; `update-lit`; the only expected
  baseline diffs are `function(R)` → `function(SIG)` (in typed tests,
  e.g. `IRGen/flow/function-type.js`, `recursive-type.js`,
  `function-type-async-generator.js`). Fix the hand-written tests listed in
  Conventions. Full lit green.
- [ ] **Step 5: Commit** `[SH]: Print full IR function signatures`.

---

### Task 3: The code type carries the signature (FC1, FC2, FC4, hashing)

Kept as one task because deleting `functionType_` (spec step 2) without
IRGen setting the code type (step 3) would make every typed closure
`object` and break the typed baselines and `StoreFrameInst`'s strict subset
check in between.

**Files:**
- Modify: `include/hermes/IR/IR.h` — `Value::setType` (`:357-374`): the
  debug check becomes a call to an out-of-line helper (Function is
  incomplete here), declared before `Value`:
  `void assertValidFunctionCodeType(const Value *V, Type type);` (under
  `#ifndef NDEBUG`), asserting
  `getTypeContext().getKind(type) == TypeKind::FunctionCode` for a
  `Function`; delete `functionType_` (`:1572-1583`) and `setFunctionType`
  (`:1733-1736`); `getFunctionType()` (`:1724-1730`) becomes out of line.
- Modify: `lib/IR/IR.cpp` — define the helper and
  `Type Function::getFunctionType() const`: `S` if
  `getFunctionCodeSignature(getType())` has a value, otherwise
  `Type::createObject()` (Task 6 replaces this with `untypedFunction`).
- Modify: `lib/IRGen/ESTreeIRGen-func.cpp:223-229` and `ESTreeIRGen.h:1489-1495`
  — new `void ESTreeIRGen::setFunctionSignature(Function *F, Type sig)`:
  `F->setType(tc.createFunctionCode(sig))` and
  `F->setReturnType(tc.getFunctionReturn(sig))` (FC4);
  `setFunctionTypeFromFlow` calls it with the lowered Flow type, whose
  return type it replaces with `object` for a constructor compiled by the
  legacy class lowering (spec FC2; added by the final review).
- Modify: `lib/IRGen/ESTreeIRGen-typed-class.cpp:746` — FC2: `Type ret =
  ft->callWrapsReturnType() ? Type::createObject() :
  flowTypeToIRType(ft->getReturnType());`, with a comment naming FC2 and
  dz `01a1cb5b-f083`.
- Modify: `lib/IRGen/ESTreeIRGen-expr.cpp:1092-1100` — `emitCall` types a
  typed call `tc.getFunctionReturn(flowTypeToIRType(typedFunc))`; the
  `callWrapsReturnType()` use goes (Flow's `getCallResultType`,
  `FlowContext.h:1392-1394`, keeps it).
- Modify: `lib/IR/IRHash.cpp:249-250` — add `F.getType().hash()`.
- Modify comments: `Instrs.h:1117-1119`, `TypeInference.cpp:726-727`,
  `TypeContext.h:841-846` (`createFunction`: for async/generator `ret` is
  the call's type, `object` until promise/generator types),
  `phase3-5-design.md:370-382` (the note after D10: the IR return type is
  the call's type, deep subtyping compares ordinary return types; Flow
  keeps the annotation), `HANDOFF.md:139-141` (functionType_) and
  `:368-375` (dz entry), dz issue `01a1cb5b-f083` body (the IR records the
  call type; the interim `object` now sits in `lowerTypedFunction`).
- Test: `unittests/IR/IRHashTest.cpp`, `unittests/IR/BuilderTest.cpp`, new
  `test/IRGen/flow/function-code-type.js`.

**Interfaces — produces:** `Type Function::getFunctionType() const`
(derived); `void ESTreeIRGen::setFunctionSignature(Function *F, Type sig)`.
Callers of `getFunctionType()` stay `Instrs.h:1120` and
`TypeInference.cpp:728`.

- [ ] **Step 1: Write the failing tests**
  - `IRHashTest.FunctionCodeTypeChangesHash`: one function;
    `F->setType(createFunctionCode(S1))`, `h = M.hash()`;
    `F->setType(createFunctionCode(S2))`; `EXPECT_NE(M.hash(), h)`.
  - `BuilderTest.ClosureTypeFromFunctionCode`: a new function's
    `getFunctionType() == Type::createObject()`; after
    `F->setType(createFunctionCode(S))`, `getFunctionType() == S` and a new
    `createCreateFunctionInst(scope, F)` has type `S`.
  - `test/IRGen/flow/function-code-type.js` (`%shermes -typed -O0 -dump-ir`,
    `%FileCheckOrRegen`, inside `function main()`): `function f(x: number,
    y?: string): number`, `async function af(): number`, `async function
    as(): string`, `function* gf(x: number): number`, an async arrow, a
    call `f(1)` and a call `af()`. The baseline must show
    `%f(): functionCode((number, string=) => number)`, closure
    `(:function((number, string=) => number))`, header `function f(x:
    number, y: undefined|string): number [typed]`, `af` and `as` with the
    same closure type `function(async () => object)`, `CallInst (:object)`
    for `af()` and `(:number)` for `f(1)`.
- [ ] **Step 2: Run, verify they fail,** in two stages, because
  `Value::setType` asserts the plain form today (`IR.h:366-372`;
  `isFunctionCodeType` is `id_ == kFunctionCodeId`, `TypeContext.h:581-583`)
  and both unit tests start with `F->setType(createFunctionCode(S))`:
  (i) against the unchanged code, both unit tests abort on that assert
  (record it); (ii) with only the `assertValidFunctionCodeType` change
  applied, `IRHashTest.FunctionCodeTypeChangesHash` fails (equal hashes)
  and `BuilderTest.ClosureTypeFromFunctionCode` fails (`getFunctionType()`,
  which exists today, `IR.h:1727-1730`, still returns `functionType_` =
  `object`, not `S`); record both. The lit baseline shows `functionCode`,
  `: any` headers and `async () => number`. Record the mutations: without
  FC4 the header is `: any`; without FC2 the async closure is
  `function(async () => number)`.
- [ ] **Step 3: Implement** the changes above.
- [ ] **Step 4:** unit tests green; `update-lit`. Expected diffs only:
  FunctionCode operands of typed functions print `functionCode(SIG)`;
  typed `-O0` headers print `S`'s return type instead of `any`; async and
  generator closure types return `object`; and types inferred from these at
  `-O` (return headers, known-target call results, variables, phis). Fix
  the hand-written tests, including two header checks:
  `shermes/typed-async-generator-params.js:96, 101` (outer `af` and `g`,
  `IR` prefix, no TypeInference in that RUN line) become `function af(x:
  number, s: string): object` and `function g(x: number, s: string):
  object`; `shermes/typed-async-generator-call.js:64` (`function main():
  any [typed]`) becomes `function main(): undefined [typed]`. Full lit green.
- [ ] **Step 5: Commit** `[SH]: Carry the signature in the FunctionCode type`.

---

### Task 4: Signature of the generator inner function (FC9)

**Files:**
- Modify: `lib/IRGen/ESTreeIRGen-func.cpp` — `setFunctionTypeFromFlow`: if
  `F->isInnerGenerator()` (`IR.h:1971-1975`), call `setFunctionSignature(F,
  tc.createFunction(any, getFunctionThis(S), getFunctionRest(S),
  <copy of getFunctionParams(S)>, false, false))` (copy the params first:
  `createFunction` can reallocate `paramArrays_`); drop the inner-function
  guards at `:250` and `:351` so both inner kinds get it.
- Modify: `lib/Optimizer/Scalar/LowerGeneratorFunction.cpp:186-201` — when
  `getFunctionCodeSignature(inner_->getType())` is `S_in`, set
  `inner_->setType(tc.createFunctionCode(tc.createFunction(any,
  getFunctionThis(S_in), none, {{number id, false}, {any id, false}},
  false, false)))` right after the `action`/`value` params are created.
- Test: new `test/Optimizer/flow/generator-inner-signature.js`;
  `IRGen/flow/function-code-type.js` baseline.

**Interfaces — consumes:** `setFunctionSignature` (Task 3), Task 1
accessors. **Produces:** inner functions of typed generators and async
functions have `functionCode((this: T, <params>) => any)` until
`LowerGeneratorFunction`, then `functionCode((this: T, number, any) =>
any)`; their `returnType_` starts at `any`.

- [ ] **Step 1: Write the failing test** (hand-written `%FileCheck`, two RUN
  lines: `%shermes -typed -O0 -dump-ir` with prefix `IRGEN` and `%shermes
  -typed -O0 -Xcustom-opt=lowergeneratorfunction -dump-ir` with prefix
  `LOWERED`, like `shermes/typed-async-generator-params.js:11`): a class
  `C`, `function* g(this: C, x: number, y?: string): number`, `function*
  d(x: number = 1, {a}: {a: number}): number` (non-simple params), and an
  async arrow `async (x: number): number => x`. Check the inner function
  operand of each `CreateGeneratorInst`:
  `IRGEN`: `functionCode((this: classInstance(C), number, string=) => any)`;
  `LOWERED`: `functionCode((this: classInstance(C), number, any) => any)`;
  the arrow's inner `functionCode((number) => any)` then
  `functionCode((number, any) => any)`; the outer functions' code types are
  unchanged by lowering.
- [ ] **Step 2: Run, verify it fails** (inner is plain `functionCode`).
  Mutation to record: remove the `LowerGeneratorFunction` change — only the
  `LOWERED` checks fail (the user parameters still print).
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`: only the inner functions' FunctionCode
  operands (of `CreateGeneratorInst`) change; inner headers do not (their
  parameters are unchanged and their return type stays `any`, `IR.h:1570`;
  headers print parameters and return type, `Dumper.cpp:247-269`). Full lit
  green, including `shermes/typed-async-generator-params.js` (`-verify-ir`).
- [ ] **Step 5: Commit** `[SH]: Type generator inner functions`.

---

### Task 5: Signatures of synthesized functions (FC10)

**Files:**
- Modify: `lib/IRGen/ESTreeIRGen-typed-class.cpp:342-498` — move the
  nearest-explicit-ancestor walk (`:419-428`) before `Builder.createFunction`
  (`:388-392`) and capture its result in `compileFunc`; right after
  `createFunction`, `setFunctionSignature(func,
  implicitConstructorSignature(classType, superCtorTypeInfo))`.
- Modify: `lib/IRGen/ESTreeIRGen-func.cpp:1244-1344` — `genFieldInitFunction`
  takes the `this` type and sets `(this: thisType) => undefined` right after
  `createFunction` (`:1266`); the late `setReturnType` (`:1341`) goes.
  Callers: `ESTreeIRGen-typed-class.cpp:246` passes `consFunction->getType()`
  (K, the closure type it is called with at `:256-265`);
  `emitCreateTypedFieldInitFunction` (`ESTreeIRGen-func.cpp:1348`) passes
  `flowTypeToIRType(classType)`.
- Modify: `lib/IRGen/ESTreeIRGen-func.cpp:796-809` — the spec's FC10 `this`
  rule replaces both old branches: (1) the `this` type of
  `getFunctionCodeSignature(newFunc->getType())` when it has one (typed
  functions' `S.this` is the lowered Flow `this`: constructors and methods
  get a default `this` from FlowChecker, `lib/Sema/FlowChecker.cpp:843-849,
  960-975`); (2) else `typedClassMethodThisType(funcNode)` when it has a
  value; (3) else `any`.
- Add `llvh::Optional<Type> ESTreeIRGen::typedClassMethodThisType(
  ESTree::FunctionLikeNode *funcNode)` (`ESTreeIRGen-func.cpp`, declared in
  `ESTreeIRGen.h`): `None` unless `funcNode` is non-null and is the `_value`
  of a `MethodDefinitionNode` in the body of
  `curFunction()->typedClassContext.node`; then
  `flowTypeToIRType(typedClassContext.type)` for an instance method, and
  for a static one the lowered `ClassConstructorType` of the class
  (`flowContext_.findDeclType(getIDDecl(node->_id))`, as
  `genClassDeclaration` finds it, `ESTreeIRGen-typed-class.cpp:66-76`).
  Only untyped methods reach it (typed ones have `S.this`).
- Modify: `lib/IRGen/ESTreeIRGen.h:845, 1698`.
- Test: new `test/IRGen/flow/synthesized-signatures.js`, new
  `test/shermes/typed-class-nested-untyped-this.js`, new
  `test/IRGen/flow/typed-class-method-this.js`.

**Interfaces — produces:**
- `Type ESTreeIRGen::implicitConstructorSignature(flow::ClassType *classType,
  flow::TypedFunctionType *superCtor)` — `this` = `flowTypeToIRType(classType)`;
  params and rest copied from `flowTypeToIRType(superCtor)` (none if
  `superCtor` is null); return `undefined`; no flags.
- `Function *ESTreeIRGen::genFieldInitFunction(bool staticElements, Type
  thisType)`.

- [ ] **Step 1: Write the failing tests**
  - `synthesized-signatures.js` (`-typed -O0 -dump-ir`, `%FileCheckOrRegen`):
    `class A { constructor(x: number, y?: string, ...r: number[]) {} }`,
    `class B extends A { f: number = 1; static s: number = 2; static g: () =>
    mixed = () => this; }`. The baseline must show B's implicit constructor
    `functionCode((this: classInstance(B), number, string=,
    ...array(number)) => undefined)` with closure type `function(<same
    SIG>)`, the instance initializer `functionCode((this:
    classInstance(B)) => undefined)`, the static initializer
    `functionCode((this: function(<B ctor SIG>)) => undefined)` and its
    `%<this>` typed `function(<B ctor SIG>)`. If FlowChecker rejects `this`
    in a static initializer, use a static arrow assigned in a static method
    instead and keep a use of the initializer's `this`.
  - `typed-class-nested-untyped-this.js`: the spec's FC10 counterexample,
    `class C { m(): boolean { const f = function () { return this ===
    undefined; }; return f.call(undefined); } } print(new C().m());` (the
    `.call` keeps `f`'s call sites unknown, so it is neither inlined nor
    given a narrowed `this`; a member call such as `[f][0]()` would pass
    the array as `this`). RUN `%shermes -typed -O0 -Xdump-functions=f
    -dump-ir` checking `LoadParamInst (:any) %<this>`, and `%shermes
    -typed -O -exec` and `%hermes -typed -O`, both `-verify-ir`, printing
    `true`.
  - `typed-class-method-this.js` (`%shermes -typed -O0 -verify-ir
    -dump-ir`, hand-written `%FileCheck`): `class C { x: number;
    constructor() { this.x = 1; } u() { return this.v(); } v(): number {
    return this.x; } static s() { return this; } }`, both `u` and `s`
    called. Check `u`'s `[[THIS:%[0-9]+]] = LoadParamInst
    (:classInstance(C)) %<this>` and `TypedLoadParentInst (:object)
    [[THIS]]: classInstance(C)` (no cast in between), and `s`'s `%<this>`
    typed with the lowered class constructor type, `function((this:
    classInstance(C)) => undefined)`.
- [ ] **Step 2: Run, verify they fail:** synthesized functions print plain
  `functionCode`, closures `object`, static `this` `classInstance(B)`. The
  nested test: `this` is `classInstance(C)` and `%hermes -typed -O` prints
  `false` (reproduced at this revision, spec FC10); the commit says the
  task fixes this miscompile and that nothing is filed for it.
  `typed-class-method-this.js`: `s`'s `this` is `classInstance(C)`; `u`'s
  checks pass before the change (a pin). Mutation to record: drop rule
  (2) — `u`'s `%<this>` becomes `LoadParamInst (:any)` and `genExpression`
  narrows it to Flow's type (`enforceExprType` → `narrowToFlowType`,
  `ESTreeIRGen-expr.cpp:31-58, 74-76`), so a `CheckedTypeCastInst
  (:classInstance(C))` appears before the `TypedLoadParentInst`, whose
  `[[THIS]]` check then fails. Today `s` returns `this` through a
  `UnionNarrowTrustedInst (:function(...)) %0: classInstance(C)`; after the
  change the narrow is gone (no `UnionNarrowTrustedInst` in `s`).
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`; expected diffs: synthesized FunctionCode
  operands and closure types, static initializers' `this`; implicit
  constructor and initializer headers `: any` → `: undefined` (FC4 sets
  `returnType_` from the signature; e.g.
  `IRGen/flow/class-implicit-ctor-params.js:36`, `derived constructor
  B(x: number, y: undefined|number): any`, and
  `IRGen/flow/class-static.js:94`, `function A(): any`); and the
  `this` retyping of rules (2) and (3) — untyped static methods and
  untyped functions nested in typed methods — wherever existing baselines
  show them. Revert any other diff. Run the existing
  `shermes/typed-implicit-ctor-params.js` and
  `IRGen/flow/class-implicit-ctor-params.js` (fix the hand-written
  FunctionCode checks). Full lit green.
- [ ] **Step 5: Commit** `[SH]: Type synthesized class functions`.

---

### Task 6: `untypedFunction` and `functionCode(untyped)` for untyped code (FC6)

**Files:**
- Modify: `include/hermes/IR/TypeContext.h:54-61` — `UntypedFunction` after
  `ExactObject`, `_RefinedLast = UntypedFunction`; payload `struct { bool
  isAsync; bool isGenerator; } untypedFunction;`; factory and accessors.
- Modify: `lib/IR/TypeContext.cpp` — `isObjectKind` (`:109-121`), `kindName`
  (`:209-261`), `printLeaf` (`:679-709`). No other algebra change: refined
  kinds already get ⊂ `object`, no subtyping with other refined kinds, and
  no disjointness from them (`:579-621`).
- Modify: `lib/IR/IR.cpp` — `Function` constructor (`:213`) sets
  `parent->getTypeContext().createUntypedFunctionCode()`;
  `getFunctionType()` returns `createUntypedFunction(isa<AsyncFunction>(this),
  isa<GeneratorFunction>(this))` for untyped code and asserts on the plain
  form. The flags come from the IR function class (spec FC6), which IRGen
  picks from the same AST node as Flow's flags; no IR function is both
  (async generators are rejected or rewritten before IRGen, FC6).
- Modify: `include/hermes/IR/Instrs.h:1151` — `CreateClassInst` takes
  `code->getFunctionType()`; `lib/Optimizer/Scalar/TypeInference.cpp:734-736`
  — `inferCreateClassInst` returns it (`clearTypesInFunction` resets the
  instruction to its `object` inherent type first, `:1134-1136`).
- Modify: `lib/IRGen/ESTreeIRGen-typed-class.cpp:879-880` — Flow
  `UntypedFunction` lowers to `createUntypedFunction(isAsync(),
  isGenerator())`.
- Modify: `lib/BCGen/SH/SH.cpp:2435-2440` — add `case
  TypeKind::UntypedFunction:` to the `_sh_ljs_is_object` group (today it
  would reach `hermes_fatal("invalid type for checking")`, `:2443`).
- Audit (record the commands and results in the commit): `grep -rn
  'TypeKind::' lib/IR lib/IRGen lib/Optimizer lib/BCGen include/hermes/IR`
  and `grep -rn 'isObjectType()\|createObject()' ...` outside
  `TypeContext.*`. At this revision the only `TypeKind` switch outside
  `TypeContext` is `SH.cpp:2402`; there are no exact-`Object` checks;
  InstSimplify, IREval (`IREval.cpp:21-26, 694`), the Auditor and
  TypeInference use `isSubsetOf`/`intersectTy`.
- Test: `unittests/IR/TypeContextTest.cpp`, `unittests/IR/BuilderTest.cpp`,
  new `test/IRGen/untyped-function-code.js`, new
  `test/Optimizer/untyped-class-create-class-type.js`, new
  `test/shermes/untyped-function-type-exec.js`, `function-code-type.js`.

**Interfaces — produces:** `Type TypeContext::createUntypedFunction(bool
isAsync, bool isGenerator)` (interned by the flags);
`bool TypeContext::getUntypedFunctionIsAsync(Type t) const`;
`bool TypeContext::getUntypedFunctionIsGenerator(Type t) const`. Printing:
`untypedFunction`, `untypedFunction(async)`, `untypedFunction(generator)`,
`untypedFunction(async generator)`.

- [ ] **Step 1: Write the failing tests**
  - `TypeContextTest.UntypedFunctionConstructionAndAlgebra`: interning by
    flags (4 distinct, repeated calls equal); with `u =
    createUntypedFunction(false, false)`: `isSubsetOf(u, Object)`,
    `isSubsetOf(u, any)`, `canBeObject(u)`, `!isSubsetOf(u, fnNum)`,
    `!isSubsetOf(fnNum, u)`, `!areDisjoint(u, fnNum)`,
    `intersectTy(u, fnNum) == u`, `intersectTy(fnNum, u) == fnNum`,
    `areDisjoint(u, Type::createNumber())`, `areDisjoint(u,
    createUntypedFunctionCode())`; prints of the four forms.
  - Totality samples: `untypedFunction`, `untypedFunction(async)`,
    `untypedFunction|function(number)` (50 samples).
  - `BuilderTest.ClosureTypeFromFunctionCode` (Task 3) changes: a new
    function's code type is `functionCode(untyped)` and its
    `getFunctionType()` is `untypedFunction`.
  - `test/IRGen/untyped-function-code.js` (`%hermesc -O0 -dump-ir`,
    `%FileCheckOrRegen`): an untyped `function u(x) {}`, a generator, an
    async function and a legacy `class K { constructor(x) {} }`; the
    baseline shows `functionCode(untyped)`, closures `untypedFunction`,
    `untypedFunction(generator)`, `untypedFunction(async)`, and
    `CreateClassInst (:untypedFunction)`.
  - `test/Optimizer/untyped-class-create-class-type.js` (`%hermesc -O
    -verify-ir -dump-ir`, hand-written `%FileCheck`; Review Focus 5): a
    legacy `class K { constructor(x) { this.x = x; } }` kept alive by
    `globalThis.K = K;`. Check `CreateClassInst (:untypedFunction)` after
    TypeInference at `-O`. Without the `inferCreateClassInst` change
    `clearTypesInFunction` leaves the inherent `object`
    (`CreateClassInst (:object)`) and the check fails; the `-O0` check in
    `untyped-function-code.js` does not cover it (TypeInference does not
    run there).
  - `function-code-type.js` (Task 3's file, `-typed -O0 -dump-ir`; spec
    step 10): add an untyped `function u(x) { return x; }` inside `main`
    and a use of it. The baseline must show `%u(): functionCode(untyped)`
    and its closure `(:untypedFunction)`. Mutations to record: without the
    `Function` constructor change the operand prints plain `functionCode`;
    without the `getFunctionType()` change the closure is `(:object)`.
  - `test/shermes/untyped-function-type-exec.js`: typed file; `function u()
    { return 1; }` (untyped); `let v = u; const a: any = function () {
    return 2; }; v = a; print(v());` RUN `%shermes -typed -O0 -exec`,
    `-O -exec`, `%hermes -typed -O`, all `-verify-ir`, expecting `2`; and an
    `-O0 -dump-ir` check of `CheckedTypeCastInst (:untypedFunction)`.
    Mutation to record: without the `SH.cpp` case, shermes aborts with
    "invalid type for checking".
- [ ] **Step 2: Run, verify they fail** (no kind; closures `object`).
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `update-lit`; expected diffs only: untyped closures
  `(:object)` → `(:untypedFunction...)`, FunctionCode operands of untyped
  code `functionCode` → `functionCode(untyped)`, variables of Flow
  untyped-function type `object` → `untypedFunction`, legacy
  `CreateClassInst` results, and every type inferred from an untyped
  closure at `-O`: function return headers (e.g.
  `Optimizer/no_capture_store.js:73`, `main(p: any): object`), known-target
  call results, frame variables, phis and loads become `untypedFunction...`
  or unions with it. 263 files print a FunctionCode operand or an untyped
  closure (spec step 10). Fix the hand-written ones.
  Full lit green.
- [ ] **Step 5: Commit** `[SH]: Add untypedFunction for untyped code`.

---

### Task 7: Verifier invariants (FC5, FC6)

Last, because the plain-form check needs Task 6 and the parameter and
closure checks need Tasks 4–6 (the inner signature replacement, typed
synthesized functions, `CreateClassInst` typed from its code). The
`CreateClassInst` verifier test that the spec puts in its step 6 is here,
with the check it tests.

**Files:**
- Modify: `lib/IR/IRVerifier.cpp` — `visitFunction` (`:247`), via
  `bool Verifier::verifyFunctionSignature(const Function &F)`; the closure
  check lives once in `visitBaseCreateCallableInst` (`:964-973`):
  `isSubsetOf(Inst.getType(), Inst.getFunctionCode()->getFunctionType())`.
  `visitCreateFunctionInst` (`:974-977`) already calls it;
  `visitCreateClassInst` (`:1009-1012`) checks nothing and must be changed
  to call it.
- Test: `unittests/IR/IRVerifierTest.cpp` (inside `#ifdef
  HERMES_SLOW_DEBUG`), new `test/Optimizer/flow/function-signature-verify.js`.
- Docs: `HANDOFF.md` (What landed, green bar, open issues).

**Checks** (`verifyFunctionSignature`; none may create types — the verifier
runs between passes — so "⊆ T ∪ undefined" is checked arm by arm with
`TypeContext::arms`):
- `F.getType()` is `functionCode(S)` or `functionCode(untyped)`, never plain.
- Let `base = F.jsThisAdded() ? 1 : 0` (`IR.h:1713-1715`): IRGen always
  creates `this` first (`ESTreeIRGen-func.cpp:796`), but `IRBuilder`-built
  unit-test functions need not.
- With `S`: `F.getJSDynamicParams().size() - base <= params(S).size()`
  (spec FC5: no producer creates more; the rest parameter has no
  `JSDynamicParam`, `ESTreeIRGen-func.cpp:1125-1137`).
- With `S`: each `JSDynamicParam` `i ≥ base` that has users is ⊆
  `params(S)[i-base]`, plus `undefined` if optional (it exists, by the
  count check).
- With `S`, `F.jsThisAdded()` and `this(S)` not `NoType`: param 0, if it
  has users, ⊆ `this(S)`.
- With `S`: `F.getReturnType()` ⊆ `ret(S)`.
- With `S` (`visitReturnInst`, added by the final review): no `ReturnInst`
  operand other than `NoType` is disjoint from `F.getReturnType()`; the
  subset check is dz `01a1d4ff-efd8`. Test:
  `ReturnedValueDisjointFromReturnType`.
- Untyped: nothing for parameters and return type.

- [ ] **Step 1: Write the failing tests** — each builds a minimal correct
  module, `EXPECT_TRUE(verifyModule(M, &llvh::nulls()))`, then makes one
  change and `EXPECT_FALSE`, except where noted:
  `FunctionTypeIsNotPlainFunctionCode` (`F->setType(createFunctionCode())`);
  `MoreParamsThanSignature` (S `(number) => any`, a second unused
  `JSDynamicParam` after `this` and the first);
  `UsedParamOutsideSignature` (S `(number) => any`, used param `string`);
  `OptionalParamAllowsUndefined` (S `(number=) => any`; used param
  `undefined|number` passes, `undefined|string` fails);
  `UnusedParamExemptFromSignature` (unused `string` param: TRUE);
  `UsedThisOutsideSignature` (S `(this: number) => any`, used `this`
  `string`); `ReturnTypeOutsideSignature` (S ret `number`,
  `setReturnType(string)`; `NoType` passes);
  `CreateFunctionInstOutsideSignature` (closure `setType(object)`);
  `CreateClassInstOutsideCodeType` (untyped code, `CreateClassInst`
  `setType(object)`). Both closure tests go through the single check in
  `visitBaseCreateCallableInst`.
  - `function-signature-verify.js` (`%shermes -typed -O -verify-ir`,
    `-Xdump-functions=keep,opt -dump-ir`, hand-written checks): `function
    keep(x: number, s: string): number { return x; }` called from two
    sites with string arguments and kept out of line (large enough not to
    inline, as `typed-implicit-ctor-params.js` does), so `FuncSigOpts`
    replaces `s`'s arguments by `0` and types `s` `number`
    (`FuncSigOpts.cpp:177-188`): check the `0` arguments and `s: number`.
    And `function opt(x?: number): number` called only as `opt()`, kept out
    of line: check `x: undefined` and that verification passes.
- [ ] **Step 2: Run, verify they fail** (no checks yet), except the TRUE
  cases. For each check, record the mutation: removing it makes exactly its
  test pass verification.
- [ ] **Step 3: Implement.**
- [ ] **Step 4:** `HermesIRTests`, full lit (many tests run `-verify-ir`),
  `update-lit` must be a no-op. Update `HANDOFF.md`.
- [ ] **Step 5: Commit** `[SH]: Verify signatures of typed functions`.

---

## Self-review

- **Spec coverage:** FC1 → Tasks 1, 3 (core), 4, 5 (every function typed),
  6 (untyped); FC2 → 3; FC3 → 1; FC4 → 3, 4, 5; FC5 → 7; FC6 → 1 (code
  form), 6, 7; FC7 → 2; FC8 → Global Constraints, exec tests in 5–7; FC9 →
  4; FC10 → 5; decision (a) → Global Constraints; IR hashing → 3; latent
  bug → 0; implementation step 10's IRGen test → `function-code-type.js`,
  grown in Tasks 3, 4 and 6.
- **Order vs. the spec's steps:** printing (spec step 9) comes second so
  that every later baseline shows full signatures; the verifier (spec step
  5) comes last for the reasons at Task 7; untyped code (spec step 6) comes
  after synthesized signatures (spec step 7) so that, at Task 7, no
  function is left with plain `functionCode`.
- **Type consistency:** `createFunctionCode`, `createUntypedFunctionCode`,
  `getFunctionCodeSignature`, `isUntypedFunctionCode` (Task 1),
  `setFunctionSignature` (Task 3), `implicitConstructorSignature`,
  `genFieldInitFunction(bool, Type)` (Task 5), `createUntypedFunction`,
  `getUntypedFunctionIsAsync/IsGenerator` (Task 6),
  `verifyFunctionSignature` (Task 7) are used with these names throughout.
- **Untested risk:** Review Focus item 1 is a reachable miscompile,
  reproduced with a build of this revision (spec FC10); Task 5's test is
  that program.
