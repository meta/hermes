# Typing FunctionCode — design draft

Status: draft for owner review, 2026-11-11 (revised: one signature per
function). Step 2 of the agreed order: (1) typed-mode bugs (D131262352–
D131262354), (2) typed FunctionCode, (3) deep structural subtyping (D10 in
`phase3-5-design.md`).

Deep structural subtyping (`deep-structural-subtyping-design.md`) later
amended FC1, FC5 and FC10. The text added for it names it, and its line
numbers are at `[SH]: Document deep structural subtyping`.

## What exists today

**Function values never flow.** A `Function` (the IR value for a piece of
code) appears only as a direct operand:
- the code operand of `CreateFunctionInst`, `CreateClassInst` (legacy
  classes, `include/hermes/IR/Instrs.h:1132`; its result is the class
  constructor closure, inherently `object`, `TypeInference.cpp:734`) and
  `CreateGeneratorInst` (whose result is a generator object, not a
  closure) (`Instrs.h:1048`);
- `GetClosureScopeInst` (`Instrs.h:894`);
- a call target, which is a `Function` or `EmptySentinel`
  (`BaseCallInst::getTarget`, `Instrs.h:1278`);
- `CreateThisInst` (`Instrs.h:5130`).

It never goes through a phi, a variable or a store. Its type is always the
plain leaf `functionCode` (`lib/IR/IR.cpp:213`, asserted in
`include/hermes/IR/IR.h:367-372`).

**What is known about a function is stored in three places:**
1. **`Function::functionType_`** (`IR.h:1583`): its closures' type. It is
   the lowered Flow signature for a typed function, and `object`
   otherwise.
   - IRGen sets it in `setFunctionTypeFromFlow`
     (`lib/IRGen/ESTreeIRGen-func.cpp:223`).
   - `CreateFunctionInst` copies it into the closure (`Instrs.h:1120`).
2. **`JSDynamicParam` types.** IRGen sets them to the Flow types
   (`ESTreeIRGen-func.cpp:1166`). TypeInference may narrow them, never
   widen them: it intersects with the type it started from
   (`TypeInference.cpp:1009-1065, 1213-1238`).
3. **`Function::returnType_`** (`IR.h:1570`).
   - It defaults to `any`, and IRGen never sets it for typed functions.
   - TypeInference infers it from the `ReturnInst`s
     (`TypeInference.cpp:1083-1103`).
   - A call with a known target takes this type (`TypeInference.cpp:787-791`).

**What the original design intended.** The FunctionCode type "will carry
the precise function signature" (`ir-type-system-v2-design.md`, "Internal
Types", Open Question 5). The closure's `Function(sig)` type is "derived
from FunctionCode".

## Model: one signature per function

A function has exactly one signature: the type of a call to it, which is
also the type of its closures. The parameter and return types the optimizer
infers are not a second signature. They are more precise facts about the
same function, and they must stay within its signature: a narrowed type of
a used parameter, or an inferred return type, is a subset of the
signature's (unused parameters are exempt, FC5).

The previous draft's "interface vs implementation" split came from one
representation artifact, now removed (FC2): the IR signature of an async
function or a generator recorded the Flow annotation as its return type,
not what a call returns.

## Proposed decisions

### FC1. The FunctionCode type carries the signature

- **Form:** a payload form of the FunctionCode kind, `functionCode(S)`,
  where `S` is the function's `TypeKind::Function` entry (interned, or
  reserved if recursive). It is interned by `S`'s id.
- **Every function is typed.** A function whose signature is known gets
  `functionCode(S)`, whether or not it ever becomes a closure:
  - typed functions;
  - the inner function of a typed generator or async function (FC9);
  - IRGen-synthesized functions of typed classes: implicit constructors,
    instance field initializers and static initializers, with the
    signatures in FC10.

  Untyped code gets `functionCode(untyped)` (FC6). Plain `functionCode`
  remains only as the top of the kind.
- **API:**
  - `TypeContext::createFunctionCode(Type sig)`;
  - `TypeContext::createUntypedFunctionCode()` (FC6);
  - `getFunctionCodeSignature(Type)`, which returns nothing for the
    untyped and plain forms;
  - `Type::createFunctionCode()` still means the plain form.
- **Closure type, derived:** `S` if typed, `untypedFunction` for untyped code
  (FC6). Both closure-creating instructions use it: `CreateFunctionInst` and
  `CreateClassInst` (its constructor and `inferCreateClassInst`, which today
  returns `object`). The `functionType_` field is deleted; `getFunctionType()`
  derives the closure type from the code type. Its two users,
  `CreateFunctionInst`'s constructor and `inferCreateFunctionInst`, keep calling
  it.
- **Why in the type and not a field:** the signature is then visible in dumps
  and in verifier type checks, and it can be hashed: IR hashing must add
  `F.getType().hash()` to the Function hash, which today includes only the name
  and the inferred return type (`IRHash.cpp:244-250`). It also matches the
  original design. Typing the code value as `function(S)` itself is rejected:
  that is an object kind, and D2 consumers would treat code as an object.

**Class constructors, since deep structural subtyping** (DS8,
`[SH]: Type class constructor values nominally`). The constructor
`Function` of a typed class `C` is marked with `classConstructor(C)`
(`Function::setClassConstructorType`, `include/hermes/IR/IR.h:1728-1737`),
and its closures have that type instead of the derived `S`:
`findFunctionType`, and so `getFunctionType`, return the mark first
(`lib/IR/IR.cpp:254-263`). The code keeps its type, `functionCode(S)`, or
`functionCode(untyped)` for the legacy implicit constructor of a typed
class expression. IRGen sets the mark before any closure exists: for an
explicit constructor in `genBasicFunction`, through
`markTypedClassConstructor` (called at `lib/IRGen/ESTreeIRGen-func.cpp:401`,
defined at `:1324-1338`); for the typed implicit constructor right after
its signature (`ESTreeIRGen-typed-class.cpp:428-432`); and for a class
expression that Flow types as a `ClassConstructor`, before its
`CreateClassInst` (`ESTreeIRGen-legacy-class.cpp:453-459`). The IR hash
includes the mark (`lib/IR/IRHash.cpp:249-253`).

### FC2. The signature's return type is what a call returns

`lowerTypedFunction` (`lib/IRGen/ESTreeIRGen-typed-class.cpp:740`) lowers
the return type of an async function or a generator to `object`, the type
of a call, instead of the annotation. When promise and generator types
exist, it becomes `Promise<T>` or the generator type (dz `01a1cb5b-f083`).

- The async and generator flags stay in the signature and its intern key.
- `emitCall` types a typed call with the lowered signature's return type.
  This replaces its `callWrapsReturnType()` special case
  (`ESTreeIRGen-expr.cpp:1097`).
- **Flow is unchanged.** `TypedFunctionType` keeps the annotation, which it
  needs to check `return` statements. `FlowContext::getCallResultType`
  stays the Flow-side rule.
- **This erases the annotation in the IR.** Distinct Flow signatures (an
  async function returning `number` and one returning `string`) intern to
  the same IR signature. That is sound today, because no IR consumer
  needs the erased annotation for correctness: the signature's return
  field is read, but only as the type of a call. Faithful async and
  generator subtyping, and precise runtime descriptors (D10), need
  `Promise<T>` and generator types (dz `01a1cb5b-f083`), which then replace
  `object` and restore the distinction.
- **Revisits D131262353's documentation.** These currently say the IR
  return type is the annotation, or describe `functionType_`:
  - the comments on `Function::functionType_` (`IR.h:1572-1583`) and
    `TypeContext::createFunction` (`TypeContext.h:841-846`);
  - the note after D10 (`phase3-5-design.md:370-382`);
  - `HANDOFF.md`: the `functionType_` paragraph (`:139-141`) and the
    `01a1cb5b-f083` entry of the open issues (`:368-375`);
  - the body of dz issue `01a1cb5b-f083`, which says the IR `Function`
    type records the annotation and lists `emitCall` as the IR site of the
    interim `object`.

  They change to say it is the call's type, with the interim `object` set
  in `lowerTypedFunction`, and that deep subtyping then compares ordinary
  return types with no special rule.

**Constructors compiled by the legacy class lowering return `object`.** A
class expression in a typed file is lowered by the legacy class path
(`ESTreeIRGen-legacy-class.cpp`), with a typed constructor if it has an
explicit one. The constructor of a typed class declared inside one of its
methods is compiled the same way, because it inherits the legacy class
context (`genBasicFunction` copies it into every function it compiles).
Such a constructor returns the object it constructs: its epilogue and
every `return` go through `genLegacyBaseConstructorRet` or
`genLegacyDerivedConstructorRet` (`emitFunctionEpilogue`,
`genReturnStatement`). Flow types every constructor as returning `void`,
so `setFunctionTypeFromFlow` replaces the return type of its signature
with `object`, the type that `genLegacyImplicitConstructor` already gives
the implicit constructor's `returnType_`. With `undefined`, FC4 would
start `returnType_` at a type disjoint from every returned value:
TypeInference would mark the constructor `noReturn`, and `SimplifyCFG`
would end every known-target `new` of it in unreachable code. Constructors
of typed classes compiled by the typed class lowering return `undefined`
and keep Flow's return type.

### FC3. Algebra

- `functionCode(S)` is a subset of `functionCode`.
- `functionCode(S1)` and `functionCode(S2)` with `S1 != S2` are disjoint,
  and their intersection is `NoType`. A piece of code has exactly one
  signature, so D9's approximation does not apply.
- It is neither an object kind nor a refined kind, and it is not part of
  `AnyType`.

### FC4. IRGen starts inference at the signature

When IRGen sets `functionCode(S)`, it also sets `returnType_` to `S`'s
return type (today it stays `any`). Parameter types already start at `S`.
Inference intersects with these starting types, so it can only narrow
them. A call with a known target then gets the signature's return type
even before inference runs.

### FC5. Verifier invariants

For a Function `F` whose type is `functionCode(S)`:
- `F` has at most as many `JSDynamicParam`s after `this` as `S` has
  parameters, not counting the rest parameter;
- each `JSDynamicParam` after `this` that has users is a subset of the
  corresponding parameter type of `S`, plus `undefined` for an optional
  parameter. The corresponding parameter of `JSDynamicParam` `i` (`i >= 1`;
  index 0 is `this`, `Function::addJSThisParam`, `IR.cpp:765-769`) is the
  `(i-1)`-th of `S`'s parameters: `S`'s parameter list holds only the
  non-rest parameters, in order (`lowerTypedFunction`,
  `ESTreeIRGen-typed-class.cpp:750-757`), and the rest parameter, always
  the last, gets no `JSDynamicParam` (`emitParameters`,
  `ESTreeIRGen-func.cpp:1125-1137`);
- the `this` parameter, if it has users, is a subset of `S`'s `this` type,
  if `S` has one;
- `returnType_` is a subset of `S`'s return type;
- no `ReturnInst` operand, other than `NoType`, is disjoint from
  `returnType_`. A returned value is not checked to be within
  `returnType_`: two producers return overlapping values outside it today
  (dz `01a1d4ff-efd8`);
- every closure of `F` (`CreateFunctionInst`, and `CreateClassInst` for
  legacy class constructors) is a subset of `S`. Both instructions are
  checked once, in `visitBaseCreateCallableInst`, which
  `visitCreateFunctionInst` and `visitCreateClassInst` call. Since deep
  structural subtyping, every closure of a marked class constructor (FC1's
  note) is a subset of `classConstructor(C)` instead, whatever its code
  type: the check compares the closure with `findFunctionType`, which
  returns the mark (`lib/IR/IRVerifier.cpp:1088-1102`);
- since deep structural subtyping, no parameter of `S` is required while
  its type includes `undefined`: the verifier rejects such a parameter
  (`IRVerifier.cpp:408-414`). The signature factories make the optional
  flag canonical, set iff the parameter is omittable (DS4): they flag
  every required parameter whose type includes `undefined` optional
  (`flagOmittableParamsOptional`, `lib/IR/TypeContext.cpp:513-517`, called
  by `fillFunction` and `createFunction`, `:534, 562`), so valid IR always
  passes.

**No function has more parameters than its signature.** Every producer of
`JSDynamicParam`s for a function with `functionCode(S)` creates one per
parameter of `S` or fewer:
- `emitParameters` creates one per AST parameter up to the rest element,
  skipping a `this` annotation (`ESTreeIRGen-func.cpp:1111-1173`). Flow
  builds the `TypedFunctionType` parameters from the same list, one entry
  per parameter, patterns included (`FlowChecker.cpp:2710-2829`), and
  drops `this` (`:2848-2862`), so the counts are equal.
- The outer function of a generator or async function has none before
  `LowerGeneratorFunction` (FC9), which then gives it one per parameter of
  the inner function (`LowerGeneratorFunction.cpp:276-301`), i.e. of `S`.
  The inner function gets exactly `action` and `value`, the two parameters
  of its replaced signature (`:187-201`).
- The typed implicit constructor creates one per non-rest parameter of the
  constructor it forwards (`ESTreeIRGen-typed-class.cpp:430-449`), whose
  parameters its signature copies (FC10). Field and static initializers
  have none.
- No optimizer pass adds parameters: the only `createJSDynamicParam` calls
  outside IRGen are the two in `LowerGeneratorFunction`. `FuncSigOpts`
  only retypes unused parameters (`FuncSigOpts.cpp:183-188`).

So the count check holds for valid IR, and a corresponding parameter
always exists.

`NoType` (unreachable code) passes all of these checks. Parameters without
users are exempt, because `FuncSigOpts` legitimately retypes them: it
replaces the arguments of unused parameters with `0` and sets the
parameter's type to `number` (`FuncSigOpts.cpp:137-188`), which may lie
outside `S`. It runs only when all call sites are known
(`FuncSigOpts.cpp:66`), and an unused parameter's type is meaningless.

### FC6. Untyped functions get their own kind

Decision (owner, 2026-11-12): every function is typed. An untyped function
does not get the all-`any` signature `(...any) => any`. It gets a dedicated
kind that matches the Flow checker:
- **Code:** `functionCode(untyped)`. The FunctionCode payload names the
  untyped calling convention instead of a signature.
- **Closure:** a new object kind, `untypedFunction`, which carries the
  async and generator flags as Flow's `UntypedFunctionType` does.
  `functionCode(untyped)` has no payload, so the closure's flags come from
  the code's IR function class: `untypedFunction(async)` for an
  `AsyncFunction`, `untypedFunction(generator)` for a `GeneratorFunction`,
  and plain `untypedFunction` otherwise. This agrees with Flow: both read
  the same AST node, Flow for the flags of `UntypedFunctionType`
  (`FlowChecker.cpp:2864-2868`) and IRGen for the function class
  (`ESTreeIRGen-func.cpp:104-111, 143-160`; lazy: `ESTreeIRGen.cpp:370-405`).
  This matters because untyped functions flow into each other only with
  equal flags (`FlowChecker.cpp:3430-3433`), and the verifier's strict
  `StoreFrameInst` check needs the closure's type to match the variable's.
  - **Async generators** are never one IR function. Without
    `-Xasync-generators`, SemanticResolver rejects them ("async
    generators are unsupported", `SemanticResolver.cpp:1718-1724`). With
    it, `transformASTForCompilation` (`TransformAST.cpp:26-28`) rewrites
    each one, before Sema and Flow, into a plain function (async and
    generator flags false) that calls an inner plain generator
    (`AsyncGenerator.cpp:47-96, 186-230`); its Flow type and its closure
    are then those of a plain function. Only a lazily compiled one, which
    the transform skips (`AsyncGenerator.cpp:48-51`) until its body is
    compiled (`HBC.cpp:175`), keeps both flags at IRGen time, and IRGen
    then creates an `AsyncFunction`, because it tests `_async` before
    `_generator` everywhere (the sites above): its closure is
    `untypedFunction(async)`. Lazy compilation exists only for untyped
    code, where no Flow type is checked against the closure type. So
    `untypedFunction(async generator)` is representable (Flow's flag pair)
    but no IR code produces it.
- **Lowering:** Flow's `UntypedFunction` lowers to `untypedFunction`
  instead of `object` (`ESTreeIRGen-typed-class.cpp:879-880`), and the closures
  of untyped code are typed `untypedFunction`.
- **Who gets it:** untyped functions, the global function, module
  factories, and implicit constructors and initializers of untyped classes.
  Plain `functionCode` remains only as the top of the FunctionCode kind.

**Why not the all-`any` signature.**
- **The checker keeps them apart.** It rejects flows between typed and
  untyped functions in both directions (`FlowChecker.cpp:3430-3445`).
  Checked: `const t: (...args: any[]) => any = u` (with `u` untyped) and
  the reverse assignment are both errors. An untyped function is a
  different kind of value, not the top of the typed function types. The
  only bridge is through `any`.
- **Calling conventions.** Typed functions may later get their own calling
  convention. If an untyped function were a `Function(S)`, closures of
  both conventions would share one kind, so a call through a value of
  that type could not know which convention to use.

**Algebra.**
- `untypedFunction` is a subtype of `object`, and an object kind for D2
  (codegen treats it as `object`).
- It is not related to any `Function(S)` by subtyping.
- **Disjointness stays conservative** (`areDisjoint` is false between
  `untypedFunction` and `Function(S)`). Today a closure can reach either
  type through `any`, because casts check only that a value is an object
  (D2). A cast preserves identity, so `t === u` can be true for a typed
  `t` and an untyped `u` that is `t` cast through `any`; declaring the
  kinds disjoint would fold that to false (D5). They may be declared
  disjoint only when every bridge between them (casts from `any`, explicit
  casts) checks the calling convention or adapts the value; a separate
  typed calling convention alone is not enough. The intersection follows
  D9 (the first operand).
- `functionCode(untyped)` and `functionCode(S)` are disjoint: a piece of
  code has exactly one convention and signature.

**Verifier (extends FC5).** For `functionCode(untyped)`, its parameters
and return type may be anything, and its closures (`CreateFunctionInst` and
`CreateClassInst`) are subsets of its closure type, `untypedFunction` with
the code's flags.

**`CreateClassInst` typed from its code.** Its constructor sets its
inherent type, the fixed `object` (`Instrs.h:1151`, `getInherentTypeImpl`
at `:1168-1170`), and `inferCreateClassInst` returns that inherent type
(`TypeInference.cpp:734-736`). An inherent type is static, per instruction
kind, so it cannot depend on the code operand, and TypeInference resets
every instruction to its inherent type before inferring
(`clearTypesInFunction`, `TypeInference.cpp:1134-1136`). Typing a
`CreateClassInst` from its code therefore needs both changes that
`CreateFunctionInst` already has: the constructor sets
`code->getFunctionType()` (as at `Instrs.h:1120`), and
`inferCreateClassInst` returns the derived type (as
`inferCreateFunctionInst` does, `TypeInference.cpp:725-729`). The inherent
type stays `object`, the reset point.

**Cost.**
- 253 test files have untyped closures, which change from `(:object)`
  to `(:untypedFunction)`, and 263 print a FunctionCode operand (counted
  with `grep -rl` under `test/`, 263 files in their union). All of it is
  mechanical, through `update-lit`, except the hand-written tests listed
  in implementation step 10.
- One more object kind for the consumer audit (verifier, SH and HBC
  codegen, InstSimplify, the Auditor), the same kind of audit as each
  Phase 3–5 kind.
- Untyped closures and their unions (e.g. `untypedFunction|undefined` for
  a hoisted `var`) are refined, so they leave the primitive-mask fast path
  (`TypeContext.h`) that untyped code otherwise takes. Measured with
  release builds, `hermesc -O` on Octane's `typescript.js`, `pdfjs.js`
  and `mandreel.js` (1.5–5 MB) takes the same CPU time before and after
  this work (median of 9 runs, within 1%, the noise).

### FC9. Lowering passes that change a calling convention replace the signature

A signature is not frozen after IRGen. A lowering pass that changes how a
function is called also replaces its FunctionCode type, in the same step.
Today there is one such pass:
- **Before `LowerGeneratorFunction`.** The outer function of a generator or
  async function has only `this` in the IR: `emitFunctionPrologue` returns
  before `emitParameters` when declarations are not emitted
  (`ESTreeIRGen-func.cpp:848-856`). Its signature is still the user's,
  `(this: T, <params>) => object`. The inner function holds the user's
  parameters and is entered by the generator machinery with the outer's
  `this` and arguments, so its signature is `(this: T, <params>) => any`.
  The return type is `any` because `.return(v)` can complete it with any
  value; TypeInference already forces this
  (`TypeInference.cpp:1083-1092`). The inner signature has no async or
  generator flag, before or after lowering: the inner function is the
  plain resume function that the generator machinery calls, not a
  generator itself. `T` is the outer's `this` type (`NoType` if the outer's
  `S` has none), so both `this` parameters get the same type (FC10), which
  `LowerGeneratorFunction` asserts (`LowerGeneratorFunction.cpp:284-291`).
- **`LowerGeneratorFunction`.** It moves the user's parameters to the outer
  function and gives the inner function `(this, action: uint32, value: any)`
  (`LowerGeneratorFunction.cpp:187-201`). It sets the inner function's type to
  `functionCode((this: T, action: uint32, value: any) => any)` at the same time.
  (`Type::createUint32()` was an alias of `number` when this was written; since
  the integer types are live, `action` is `uint32` in both the parameter and
  the signature.) The outer's signature is unchanged; only its IR parameter
  list grows to match it.

The inner function has no closures (`CreateGeneratorInst` produces a
generator object, which is not callable), so no closure type needs to be
updated.

### FC10. Signatures of synthesized functions

(A constructor compiled by the legacy class lowering is not synthesized: it
keeps its Flow signature, with the return type `object`, FC2.)

IRGen sets each one right after `Builder.createFunction`, before any
closure of it is created, and initializes the function's parameters from
it:
- **Typed implicit constructor** (`genTypedImplicitConstructor`,
  `ESTreeIRGen-typed-class.cpp:388`): `this` is the class instance type.
  The parameters are those of the nearest ancestor's explicit constructor,
  which it forwards (`:419-481`), with their optional flags and rest, or
  none. The return type is `undefined`; no flags.
  - **Timing.** Today the ancestor-constructor lookup that yields these
    parameters (`:419-428`) runs inside the deferred compile callback
    (`compileFunc`, `:395-489`, queued at `:490-494`), after the function
    and its first closure are created (`:388-392`, `:497`). The signature
    is needed at creation, so the lookup moves before
    `Builder.createFunction` and the callback reuses its result.
    (Walking the chain unconditionally gives the same answer: when no
    super call is needed, no ancestor has an explicit constructor,
    `:375-386`, so the result is null.)
  - Forwarding matches that signature since "Fix implicit typed ctor
    param forwarding" (dz `01a1cea0-0d4c`): the rest parameter has no
    `JSDynamicParam` (the implicit constructor forwards all arguments
    with `copyRestArgs` and `applyWithNewTarget`), and optional
    parameters include `undefined`. Its `length` is 0, as for a JS
    default derived constructor; FC5 does not depend on it.
  - Since deep structural subtyping, the class constructor's Flow type
    lowers to `classConstructor(C)` with or without an explicit
    constructor (DS8, `lib/IRGen/FlowTypeLowering.cpp:337-341`), and the
    implicit constructor's closures are `classConstructor(C)` too (FC1's
    note). It used to lower to `object` without an explicit constructor,
    which lost precision on loads.
- **Instance field initializer** (`ESTreeIRGen-func.cpp:1266`):
  `(this: C) => undefined`.
- **Static initializer:** `(this: K) => undefined`, where `K` is the type
  of the class constructor closure it is called with
  (`ESTreeIRGen-typed-class.cpp:245-265`); since deep structural
  subtyping, `classConstructor(C)` (DS8). Today `emitFunctionPrologue`
  types every initializer's `this` as the instance type
  (`ESTreeIRGen-func.cpp:802-809`, with a comment that the two lower to
  the same IR type, which stops being true). It changes to initialize
  `this` from the synthesized signature.

**The `this` parameter of every function.** `emitFunctionPrologue` types
`this` from the Flow `this` annotation and otherwise falls back to the
class instance whenever a typed class context is set
(`ESTreeIRGen-func.cpp:796-809`). `genBasicFunction` copies that context
into every function it compiles (`:375, 385`), so the fallback also reaches
functions nested in a method of a typed class, typed or untyped, which
Flow types differently. Checked with a build of this stack (the two
document commits change no code):

```js
class C {
  m(): boolean {
    const f = function () { return this === undefined; };
    return f.call(undefined);
  }
}
print(new C().m());
```

`f`'s `this` is `classInstance(C)` (`-O0 -dump-ir`), `areDisjoint` makes
that disjoint from `undefined`, and `hermes -typed -O` prints `false`
(`-O0` prints `true`): a miscompile. The same fallback types the `this` of
an untyped static method `classInstance(C)` instead of the class
constructor.

`this` is therefore initialized from what Flow gives the body:
- **`S` has a `this` type:** that type. Flow gives a typed method or
  constructor its class's `this` as the signature's default `this`
  (`FlowChecker.cpp:843-849, 960-975`), and an explicit `this` annotation
  must equal it (`:2853-2859`); the synthesized signatures above have one.
- **An untyped method of a typed class** (its AST node is the value of a
  method of `typedClassContext.node`; methods without annotations are
  untyped, `FlowChecker.cpp:2686, 2832, 2864-2868`): Flow still types its
  `this` as the class's (`FlowChecker.cpp:1540-1546`,
  `ClassContext::getThisType`, `FlowChecker.h:1440-1442`): the instance
  type, or the class constructor type for a static method, lowered by
  `flowTypeToIRType`. Typing the parameter `any` would still be valid IR,
  but it drops the class type from the parameter, and `genExpression`
  then narrows each ordinary `this` expression back to Flow's type with a
  `CheckedTypeCastInst` (`enforceExprType` → `narrowToFlowType`,
  `ESTreeIRGen-expr.cpp:31-58, 74-76`), a runtime object-ness check (D2)
  that is not emitted today (some receivers, e.g. of typed `super` loads,
  `:1692`, bypass that narrowing and would just lose the type). This rule
  keeps today's IR and emitted code for untyped methods (FC8). (Async and
  generator methods are rejected in typed classes, "ft: async/generator
  methods unsupported", so such a method is always a `NormalFunction`.)
- **Otherwise:** `any`. This covers the counterexample: `f` is untyped, so
  its `this` is `any`, as in Flow (`FlowChecker.cpp:339-344`).

Implementation step 7 builds the counterexample as a test; it fixes the
miscompile, so nothing is filed for it, and its commit says so.

## Decided: inference does not replace the signature

TypeInference narrows parameter types when all call sites are known, and
the return type from the `ReturnInst`s, always intersected with the type it
started from. Should these narrowed types replace `S` in the FunctionCode
type? Options:

- **(a) No.** `S` is the function's type, replaced only by FC9-style
  lowering. The inferred types stay where they are today (`JSDynamicParam`
  types, `returnType_`) as facts about the body and the known calls, and
  the verifier keeps them within `S` (FC5). Closures always carry `S`.
- **(b) Yes, for both.** Two problems:
  - a narrowed parameter makes the function type wider, not narrower:
    `(number) => R` accepts fewer calls than `(number | string) => R`, so
    it is a supertype (contravariance). That breaks the narrow-only rule
    inference relies on (`checkAndSetPrePassType`). The narrowing also
    holds only because every caller is known: it describes the call
    graph, not the function;
  - the closure type derives from `S`, so closures would change type. A
    closure stored in a slot of the declared type would then fail the
    strict subset check (with shallow subtyping the new id is unrelated;
    with deep subtyping a narrower-parameter type is a supertype).
- **(c) Yes, but keep the closure type separately.** That brings back a
  second signature-like field.
- **(d) Only the return type.** A narrower return type is a genuine
  refinement (covariant). It is safe for closures only once deep subtyping
  makes the narrower closure type a subtype of the declared one, so it
  would come after D10 step 2.

Decision (owner, 2026-11-12): (a). The signature is the declared contract;
the parameter types and `returnType_` are refinements of it, initialized
from it by IRGen (FC4) and kept within it by the verifier (FC5). Revisit
(d) with deep subtyping.

### FC7. Printing full signatures

Both `functionCode(S)` and the `Function` closure kind print the full
signature: `this`, parameters with optional flags, rest, return type, and
the async and generator flags. Today the `Function` printer shows only
the return type (`TypeContext.cpp:720`), so distinct signatures print the
same, and a dump could not show FC9's replacement. Printing the children
reuses the enclosing-type stack (`TypeContext.cpp:694`), so recursion
through parameters, `this` or rest terminates with `^N`. Baselines change
anyway (implementation step 7).

### FC8. No runtime change in this step

D10 step 3 generates a closure's runtime descriptor from its code's
`functionCode(S)`.

FC8 holds with one exception: FC10's `this` rule fixes a miscompile
(untyped functions nested in typed methods, untyped static methods), so the
IR and emitted code of those functions change and one program's output with
them. Exec output of every existing test is unchanged. FC4 on its own
would have broken FC8 for constructors compiled by the legacy class
lowering (a known-target `new` of one aborted at `-O`); their `object`
return type (FC2) keeps it.

## Checked for counterexamples

- **Can a signature change after IRGen?** No pass creates or clones
  Functions; only `IRBuilder` does (the Mins backend aside). A lazy
  function gets its type at creation, before its body is compiled.
- **Do closures of typed code come only from `CreateFunctionInst`?** No.
  Typed constructors and methods of typed classes go through
  `genFunctionExpression` (`ESTreeIRGen-typed-class.cpp:158, 533`;
  Variable-backed methods through `emitTypedClassMethodClosureStore`,
  `ESTreeIRGen-expr.cpp:1354`). Implicit constructors and static
  initializers go through `createCreateFunctionInst` (`:247, 497`); they
  have no Flow signature and get the fixed convention signature or, in
  untyped classes, `functionCode(untyped)`. But the typed explicit
  constructor of a class expression gets its closure from the legacy
  class's `CreateClassInst`, which is typed from its code (FC6,
  "`CreateClassInst` typed from its code"). That constructor returns the
  object it constructs, so its signature returns `object` (FC2).
- **Does anything else read `functionType_`?** No. Its only readers are
  `Instrs.h:1120` and `TypeInference.cpp:728`.
- **Generator inner function.** It has a known signature at every point,
  which changes once, in `LowerGeneratorFunction` (FC9).
- **Latent bug, fixed in passing.** `inferHBCCallWithArgCountInst` returns
  `F->getType()`, which is `functionCode`, as a call's type
  (`TypeInference.cpp:793-797`). It cannot happen today, because
  TypeInference runs before `LowerCalls` in both lowering pipelines.

## Implementation steps and tests

1. **TypeContext:** the payload form, factory, accessor, algebra and
   printing. Unit tests, plus `TypeAlgebraTotalityTest` extended with
   `functionCode(S)` samples.
2. **IR:** `Value::setType` accepts the FunctionCode forms; the derived
   `getFunctionType()`; `functionType_` deleted.
3. **IRGen:**
   - FC2 in `lowerTypedFunction` and `emitCall`;
   - `setFunctionTypeFromFlow` sets the code type and `returnType_` (FC4);
   - the D131262353 comments updated.
4. **TypeInference:** fix the latent bug. **`LowerGeneratorFunction`:**
   replace the inner function's type (FC9).
5. **Verifier:** the FC5 checks, the parameter count included, each with
   an `IRVerifierTest` case that fails when the check is removed. A
   positive test keeps a typed function with an unused `string` parameter
   alive and not inlined,
   checks that `FuncSigOpts` replaced the argument, and passes
   `-verify-ir` at `-O`.
6. **Untyped kind (FC6):** add `untypedFunction` and
   `functionCode(untyped)` with the algebra and consumer audit, and lower
   Flow's `UntypedFunction` to it. `CreateClassInst` results are typed
   from their code; a legacy-class test pins it, and an `IRVerifierTest`
   case with a wrongly typed `CreateClassInst` fails the new check.
7. **Synthesized signatures (FC10):** tests: an implicit constructor
   inheriting optional and rest parameters, and a static initializer that
   captures `this`. The `this` rule: the counterexample above (an untyped
   function nested in a typed method, `-O` must print `true`), an untyped
   instance method that calls a method on `this` (stays
   `classInstance(C)` and verifies), and an untyped static method whose
   `this` becomes the class constructor type.
8. **IR hashing:** add the code type to the Function hash, with a test
   that changes only a code signature.
9. **Printing (FC7):** full signatures. A lit test with
   `-Xcustom-opt=lowergeneratorfunction` checks the inner function's
   complete signature before and after lowering, and fails if FC9's
   replacement is removed.
10. **Baselines** (counted with `grep -rl` under `test/` at this
   revision; at most 291 files in all):
   - At most 65 typed test files (`-typed` RUN lines): 43 print an IR
     function type (FC7), 37 a FunctionCode operand (FC1), and 47 a
     function header returning `any` (31 of them a `[typed]` header; the
     outer function of a typed async function or generator has no
     `[typed]` attribute). FC4 changes the return type in every typed
     `-O0` function header to `S`'s, so those headers change wherever
     `S`'s return type is not `any`; headers of untyped functions in
     typed tests do not change.
   - 263 files print a FunctionCode operand or an untyped closure (253
     have an untyped closure `(:object)`, FC6), typed files included.
   - Hand-written (`%FileCheck`, not regenerated): typed
     `IRGen/flow/{array-class-allocation,class-reserved-superclass,
     exact-object-variance-indexer,function-signature-type}.js`,
     `shermes/{function-type-flow,function-type-static-field,
     function-type-static-field-nullable,intersect-unrelated-function-types,
     typed-async-generator-call,typed-async-generator-params,
     typed-implicit-ctor-params}.js`; untyped
     `Optimizer/{dead_functions,inline-allocstack,inline-throw-into-try}.js`.

   A new IRGen test pins the types for:
   - a typed function;
   - an async function and a generator, outer and inner;
   - an untyped function.

## Out of scope

- Checking call arguments against `S` for known-target calls. Flow already
  checks typed calls.
