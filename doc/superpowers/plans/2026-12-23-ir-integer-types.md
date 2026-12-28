# Turn on the integer number types in IR: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `int32`, `uint32` and `uint31` become live IR types with a stated
meaning, without a change in generated code. Two bugs of master are fixed
first: BigInt results of `&`, `|`, `^`, and TypeInference runs that never end.

**Architecture:** `Type::createInt32()` and friends return the real kinds, and
`isNumberType()` accepts them all. Producers state exact types; `%` has one
rule, shared by TypeInference and `FModuloInst`. Consumers that compare types
or walk their arms (`isIdenticalTo`, the SH cast helper) first widen the number
part to `number`. TypeInference lets the types of phis, variables, stack slots,
parameters and return types only grow, and makes checks that cannot succeed
wait for a type.

**Tech Stack:** C++17 (Hermes conventions), llvh ADT, gtest, lit.

**Spec:** `doc/superpowers/specs/2026-12-23-ir-integer-types-design.md`. It is
the contract; section numbers below are its sections.

All paths are relative to `xplat/static_h`. Line numbers are at
`63d383c1c03a`.

## Global Constraints

- Three commits, in this order: BigInt (Task 1), termination (Task 2), integer
  types (Tasks 3 to 7, with the spec and this plan). Each builds and passes
  `check-hermes` on its own. A fix goes into the commit that introduced the
  problem. (Later a fourth one was put before the last: `[SH]: Give every
  value a type in TypeInference`.)
- Commit 3 changes no generated code relative to commit 2, except as sections 3
  and 4 allow. Commit 2 changes none for `test/` and `benchmarks/` relative to
  commit 1.
- No `getenv`, no `-enable-asserts` in a RUN line, no time limit in lit.
- Builds outside EdenFS: `mktemp -d /tmp/hermes-build-<purpose>-XXXXXX`, clang
  (`-DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par`), `-DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`. Tests on ASan Debug `-O1`. `ninja -j20` at most,
  lit with `-j8` to `-j16`, one heavy job at a time, never
  `ulimit -s unlimited`.
- Programs that hang the compiler run by hand under `timeout`, on a build
  without the fix, never through lit there.
- 80 columns, a doc comment on every declaration, members `name_`.

## Review Focus

- A place that compares type ids, or walks or counts the arms of a type, and
  can see a number (section 5 lists them; the list must be complete).
- `growTy` applied to all five: phi, stack slot, variable, parameter, return
  type. One missing brings the hang back.
- A check whose type becomes NoType after it had one, and the order: waiting
  checks before the reset step, which marks functions `noReturn`.
- A load must keep the type id of its variable or stack slot.
- `%`: -0 from a negative dividend or a dividend of -0, NaN from a zero
  divisor or an infinite dividend, `|d|` and not `d` in the bound.
- An `FModuloInst` whose divisor stops being a literal in the IR
  (`LoadConstants`) keeps its type: nothing recomputes it from then on.

Other places that see the exact type, and why each is right as it is:
- `IRHash.cpp` hashes type ids. The pass manager uses the hash to see whether a
  round of `-O4` changed the IR (`PassManager.cpp:142`); a new type is a change.
- `ESTreeIRGen-expr.cpp:27` compares ids only as a shortcut for the subset test
  after it. A literal of type `uint31` takes the slow path to the same answer.
- `LIRLoadConstInst` and the moves copy the type of their operand.
- `isSubsetOfOrUndefined` in the verifier (`IRVerifier.cpp:376`) walks the arms
  of a parameter's type and tests each for containment.

---

### Task 1: BigInt results of `&`, `|` and `^` (commit 1)

**Files:**
- Modify: `lib/Optimizer/Scalar/TypeInference.cpp` (`inferBinaryBitwise`
  `:194-205`, `inferBinaryInst` `:293-297`)
- Create: `test/hermes/bigint-bitwise-object.js`

- [x] **Step 1: The failing test.** `test/hermes/bigint-bitwise-object.js`:

```js
// RUN: %hermes -non-strict -O0 -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// An object operand of &, | and ^ can convert to a BigInt, so the result of the
// operator can be one: `typeof` must not be folded to "number".

(function () {
  function big(value) {
    return { valueOf: function () { return value; } };
  }

  function objectOnLeft(value) {
    var o = big(value);
    return [typeof (o & 1n), typeof (o | 1n), typeof (o ^ 1n)].join();
  }

  function objectOnRight(value) { ... 1n & o ... }

  function objectsOnBothSides(value) { ... o & o ... }

  print(objectOnLeft(3n));
  // CHECK: bigint,bigint,bigint
  ...
})();
```

  The three functions differ in which side is known to be a BigInt, so a fix
  that covers one side fails one of them. The operators are folded separately,
  so a fix of one operator does not hide another.

- [x] **Step 2: See it fail on master** at `-O` under `hermes` and `shermes`
  (`number,number,number`), and pass at `-O0`.
- [x] **Step 3: The fix.** Delete `inferBinaryBitwise`; the three cases return
  `inferBinaryArith(tc, BOI, Type::createInt32())`. A comment line on the
  `numberType` parameter of `inferBinaryArith` says what it is (the type of the
  result when it is a number).
- [x] **Step 4: Mutation.** With `isBigIntOrObject(LeftTy) &&
  canBeBigInt(RightTy)` for the three operators, `objectOnRight` fails; with
  the sides swapped, `objectOnLeft` fails.
- [x] **Step 5:** `check-hermes` (ASan Debug). Regenerate baselines that change
  because `bigint & bigint` is now exactly `bigint`; review each line.
  Commit.

### Task 2: TypeInference always terminates (commit 2)

**Files:**
- Modify: `lib/Optimizer/Scalar/TypeInference.cpp`
- Modify: `include/hermes/IR/Instrs.h` (`ThrowIfInst` `:4133-4188`),
  `lib/IRGen/ESTreeIRGen.cpp` (`:1729`, `:1797`)
- Test: `unittests/Optimizer/Scalar/TypeInferenceTest.cpp`
- Create: `test/Optimizer/flow/type-inference-terminates.js`,
  `test/Optimizer/type-inference-terminates-tdz.js`,
  `test/Optimizer/flow/type-inference-impossible-casts.js`,
  `test/Optimizer/flow/type-inference-casts-wait.js`,
  `dz/issues/01a2ab35-2a26-79b2-8ad6-3d3a85b64379.md`

This task was first built with a step that gave the waiting checks their types
in the order of their dependences (`resolveWaitingChecks()`). The owner dropped
it: it only improves programs with a check that cannot succeed. The dz issue has
the code, its tests and the measurements.

- [x] **Step 1: The tests.**

  `type-inference-terminates.js`, RUN: `%hermes -typed -O
  -Xdump-functions=castUnion,castClosure,castNumber -dump-ir %s |
  %FileCheckOrRegen --match-full-lines %s`. Three functions, each stored in
  `globalThis` so that it is not inlined:
  `castUnion` is the first loop of the spec's section on termination,
  `castClosure` the second, `castNumber` the first with casts to `number |
  void` and `number`, and `c = 1`. The header says that a regression shows as
  a hang, since lit has no portable time limit.

  `type-inference-terminates-tdz.js`, RUN: `%hermesc -Xenable-tdz -O
  -Xdump-functions=f -dump-ir %s`: `tdzshrink.js` of the prototype. The type
  of `x` shrinks because `ThrowIfInst` reads it before `let x` is initialized.

  `type-inference-impossible-casts.js`, RUN: `%hermesc -typed -O
  -Xdump-functions=... -dump-ir %s | %FileCheckOrRegen --match-full-lines %s`,
  so the type of every cast is checked, also in a Release build. Four functions
  in `globalThis`:
  `emptyIntersection` (`b = (a: number | string); b = (b: number | void);`),
  `onItself` (`a = (a: number | string)`, `a` starts as `undefined`),
  `onEachOther` (`a = (b: number); b = (a: string);`) and `returnsCast`, whose
  only return value is a number in an `any` variable cast to `string` (Flow
  rejects `(1: string)` itself). Before the fix `emptyIntersection` prints
  `(:notype)`, and a Debug build, which verifies the IR after each pass
  (`-verify-ir` is on there), rejects it. `returnsCast` must return `string`
  and not be marked `noReturn`; that fails if the reset step comes before the
  waiting checks.

  `TypeInferenceTest.CastOfResultOfNoReturnFunction`, IR built by hand: `g`
  only throws and its return type is `string`; `f` calls it, casts the result
  to `number` and returns that. `g` is the target operand of the call. The cast
  has no type to infer from until the reset step has given the call one, and
  then no value passes it. It must end as `number`. Fails if waiting checks are
  resolved only before the reset.

  `type-inference-casts-wait.js`, hand-written check on `-dump-ir`: a string goes
  through four casts to `number | string` that can all succeed, and the
  `typeof` after the loop must be `ReturnInst "string": string`. Fails if a check
  does not wait.

- [x] **Step 2: See the failures on commit 1.** By hand, `timeout 20 hermesc`
  on one program per function: `castUnion`, `castClosure` and the TDZ program
  time out, `castNumber` compiles. `emptyIntersection` fails in Debug with
  "NoType instruction has output". `returnsCast` and the unit test pass on
  commit 1; they fail only on the mutations of Step 5.

- [x] **Step 3: The fix**, in `TypeInferenceImpl`:

```cpp
  /// The checks found in the current sweep that no value of the type of their
  /// input can pass. A "check" is a CheckedTypeCastInst, a
  /// UnionNarrowTrustedInst or a ThrowIfInst. They have no type, as if their
  /// operand had none, because their input can still grow.
  llvh::SmallVector<Instruction *, 8> waitingChecks_{};

  /// The checks that were still waiting when no type changed any more. They
  /// never succeed, so any type is right for their result; it stays the type
  /// from before the pass, which every use was valid with.
  llvh::SmallPtrSet<Instruction *, 8> impossibleChecks_{};

  /// A type can depend on itself only through a phi, a variable, a stack slot,
  /// a parameter or a return type. The types of these five only grow while
  /// types are inferred, which guarantees that inference ends: each is a union
  /// of leaf types that exist when the pass starts, and all other types follow
  /// from them. To grow is to get a new value. A new id is not enough, since
  /// equal types can have different ids.
  /// \return \p newTy if it has a value that \p oldTy lacks, else \p oldTy.
  Type growTy(Type oldTy, Type newTy) const {
    return newTy == oldTy || typeCtx_.isSubsetOf(newTy, oldTy) ? oldTy : newTy;
  }
```

  - `inferPhi`, which has no pre-pass bound today and gets none, becomes:

```cpp
    Type newTy = originalTy;
    for (auto *input : values)
      newTy = typeCtx_.unionTy(input->getType(), newTy);
    newTy = growTy(originalTy, newTy);
    inst->setType(newTy);
    return newTy != originalTy;
```

    An equivalent union with another id is replaced by the old type, so it does
    not count as a change.
  - The other four already start from their own type. They set the new type,
    clamp it (`checkAndSetPrePassType`), and then set `growTy(originalTy,
    <the clamped type>)`: `inferInstruction` for an `AllocStackInst`,
    `propagateArgs`, `inferFunctionReturnType` and `inferMemoryType`. Each
    returns whether the stored type differs from the original one. The two
    early returns for unknown call sites and inner generators set a type that
    does not depend on the sweep; they stay.
  - `inferInstruction` returns false at once if the inferred type is the one
    the instruction has: every type set here is within the type from before the
    pass (`clearTypesInFunction` and `checkAndSetPrePassType` guarantee it).
  - `clearTypesInFunction` sets an instruction with an inherent type to
    `intersectTy(prePassTy, *inherent)`, and records no pre-pass type for
    `LoadFrameInst` and `LoadStackInst`: a load has exactly the type of its
    variable or stack slot, which the same bound already limits.
  - The three checks end in one function:

```cpp
  /// \return the type of \p inst, a check (see waitingChecks_), if the values
  ///   of its input that can pass it have type \p passingTy. If there are none,
  ///   the result is NoType and \p inst is added to waitingChecks_.
  Type inferCheck(Instruction *inst, Type passingTy) {
    Type prePassTy = prePassTypes_.find(inst)->second;
    if (LLVM_UNLIKELY(impossibleChecks_.count(inst)))
      return prePassTy;
    Type resultTy = typeCtx_.intersectTy(prePassTy, passingTy);
    if (LLVM_UNLIKELY(resultTy.isNoType()))
      waitingChecks_.push_back(inst);
    return resultTy;
  }
```

    `inferThrowIfInst` passes the input's type. The pre-pass type never
    contains the invalid types or `empty` (`IRVerifier.cpp:1810-1823`), so the
    intersection removes them. Subtracting them as well costs 0.9% of the
    compile time of the typed raytracer. Today a `uninit` input gives the saved
    type whatever the invalid types are; the two differ only for a `uninit`
    value checked for `empty` alone, which IRGen does not produce.
    `inferUnionNarrowTrustedInst` passes `intersectTy(getSavedResultType(),
    input)`, `inferCheckedTypeCastInst` `intersectTy(specified type, input)`,
    the target first (D9).
  - `runOnFunctionsAndVars` clears `impossibleChecks_` at its start and
    `waitingChecks_` at the start of each sweep. After a sweep that changed
    nothing: if checks are waiting, move them to `impossibleChecks_` and sweep
    again; otherwise the reset step, once, as today. Waiting checks go first, so that
    a function that returns the result of one gets a return type and is not
    marked `noReturn`.
  - `ThrowIfInst`: delete `savedResultType_`, `getSavedResultType()`,
    `updateSavedResultType()` and the two calls in `ESTreeIRGen.cpp`.
  - The file comment explains termination and checks in its step 3.

- [x] **Step 4: The tests pass**, on ASan Debug; then `check-hermes`. No
  existing baseline changes.
- [x] **Step 5: Mutations**, each on its own build, by hand with `timeout`:
  - first part alone (no waiting: a check with no result gets the type from
    before the pass at once; inherent types are not intersected): the four loops
    end, with wider types;
  - second part alone (`growTy` returns `newTy`; phis do not start from their
    own type): the four loops end;
  - the reset step before the waiting checks: `returnsCast` is `noReturn`;
  - waiting checks resolved only if `!haveRunReset`: the unit test fails.
  Record the results in "Results of the mutation checks" below.
- [x] **Step 6: Commit.**

### Task 3: The types and their predicates (commit 3 starts)

**Files:**
- Modify: `include/hermes/IR/TypeContext.h` (id list `:291-336`, factories
  `:559-569`, `isNumberType` `:637`, a new method after `getFirstKind`),
  `lib/IR/TypeContext.cpp` (constructor `:2067-2074`, `widenToNumber`)
- Modify: `include/hermes/IR/IR.h` (`LiteralNumber` `:776-783`)
- Test: `unittests/IR/TypeContextTest.cpp`

- [x] **Step 1: The tests** (Test 1 of the spec; Test 2, on literals, is in the
  test file of Task 4).
  `TypeContextTest.IsNumberType`: true for `number`, `int32`, `uint32`,
  `uint31` and `unionTy(int32, uint32)`, whose id is `kInt32OrUint32Id`; false
  for every other id below `kFirstDynamicId`, for `undefined | int32`,
  `undefined | number` and `bigint | uint31`.
  `TypeContextTest.WidenToNumber`: `number` for the five; `undefined | number`
  for `undefined | uint31`; `numeric` for `bigint | int32 | uint32`; `any`,
  `string`, `undefined | object` and NoType unchanged.
- [x] **Step 2: The code.** `kInt32OrUint32Id` after `kObjectOrUndefId`, with
  its union entry in the constructor, and `_kLastUnionId` moved to it: the
  constructor interns the unions up to that id. The doc comments of the
  factories state the sets of the spec's table, and that -0 is in none.
  `isNumberType()` compares with the five ids. `widenToNumber(t)`: `canBeNumber(t) ? unionTy(t,
  Type::createNumber()) : t`. `LiteralNumber` takes the smallest of `uint31`,
  `int32`, `uint32`, `number`:

```cpp
    if (isInt32Representible())
      setType(value >= 0 ? Type::createUInt31() : Type::createInt32());
    else if (isUInt32Representible())
      setType(Type::createUint32());
    else
      setType(Type::createNumber());
```

  (`isInt32Representible()` is false for -0.)

### Task 4: Producers

**Files:**
- Modify: `include/hermes/IR/Instrs.h` (`FBinaryMathInst` `:6011-6025`),
  `lib/IR/Instrs.cpp`, `lib/Optimizer/Scalar/TypeInference.cpp`
  (`:236-247`, the clear, `inferInstruction` and `inferFBinaryMathInst`),
  `lib/Optimizer/Scalar/FuncSigOpts.cpp:188`,
  `lib/IRGen/ESTreeIRGen-expr.cpp:3126-3132`
- Create: `unittests/Optimizer/Scalar/IntegerTypesTest.cpp` (listed in
  `unittests/Optimizer/CMakeLists.txt`; BUCK globs `unittests/**`),
  `test/Optimizer/modulo-uint32-after-inline.js`,
  `test/Optimizer/flow/type-inference-typed-modulo.js`,
  `test/Optimizer/func-sig-opts-omitted-argument.js`,
  `test/Optimizer/flow/type-inference-integer-casts.js`

- [x] **Step 1: The tests.**

  `IntegerTypesTest.cpp`:
  - `Literals` (Test 2): the table 0, -0, 1, -1, 2^31 - 1, 2^31, -2^31,
    -2^31 - 1, 2^32 - 1, 2^32, 0.5, NaN, +-infinity against expected types.
  - `ProducersContainTheirResults` (Test 3). One module; for each operator and
    each pair of number types one function with unknown call sites, two
    parameters whose types are set to the pair, and the instruction on two
    `LoadParamInst`s (inference bounds a parameter of such a function by the
    type it had, `TypeInference.cpp:1018-1023`, so it keeps the type). A second
    set has a literal as the right operand. `PassManager` with TypeInference
    runs once. Then for each pair of values in the operand types the result,
    computed in the test, must be in the inferred type.
    Values: 0, -0, 1, -1, 2, -2, 5.5, 0.5, -0.5, 2^31 - 1, 2^31, -2^31,
    -2^31 - 1, 2^32 - 1, 2^32, 2^40, NaN, +-infinity. The binary kinds come
    from the range of `BinaryOperatorInst` in `ValueKind`, minus the ones that
    return a boolean, and the unary kinds from `UnaryOperatorInst`, minus `!`
    and `void`: a new operator without a computed result fails the test.
    `ToInt32` and `ToUint32` are written with `fmod`, `**` with the two cases
    where JS differs from `pow` (an exponent of NaN; a base of 1 or -1 with
    an infinite exponent).
    Membership is a switch on the kinds of the arms, from the spec's table.
    The type must also be a number type. `FModuloInst`, `ImulInst`,
    `AsNumberInst`, `AsNumericInst`, `AsInt32Inst` and `AsUint32Inst` are not
    in the two ranges and are listed by name; they go through the same values
    and operand types.
  - `Modulo` (Test 4): the table of divisors against dividends of the five
    types, for `BinaryModuloInst`, for an `FModuloInst` when it is built and
    after TypeInference, and for an `FModuloInst` whose type is set to `number`
    before TypeInference. Expected values are written out, not computed.

  `modulo-uint32-after-inline.js` (Test 4), RUN: `%hermesc
  -Xcustom-opt=<passes> -Xdump-functions=rem,f -dump-ir`, hand-written check
  `FModuloInst (:uint31) %{{.*}}: uint32, 16: uint31`:

```js
'use strict';
(function () {
  function rem(x) { return x % 16; }
  function f(y) { return rem(y >>> 0); }
  globalThis.f = f;
  print(rem(1.5));
})();
```

  `rem(1.5)` makes `x` a `number`. The passes are `simplestackpromotion`,
  `simplemem2reg`, `functionanalysis`, `typeinference`, `instsimplify`,
  `inlining`, `typeinference`: the variables become values, the calls get their
  target, `%` becomes an `FModuloInst` of type `number`, and only then is `rem`
  inlined. The test also checks the `FModuloInst (:number)` in `rem`. With the
  prototype this gives the expected IR. `-O` cannot be used: it inlines before
  the first TypeInference, so the `FModuloInst` would be built with its final
  type.

  `type-inference-typed-modulo.js` (Test 4), `-typed -O4 -dump-ir`: a `%` in a
  loop that is its own dividend, and a chain of 20 `%` with a phi between each
  two. All types must be integers, and there must be no warning.

  `func-sig-opts-omitted-argument.js` (Test 7), `-O -Xdump-functions=f
  -dump-ir`: strict `function f(x, y) { "noinline"; return y; }` called as
  `f(7, 1)` and `f()`; the check is `function f(x: undefined|uint31,`.

  `type-inference-integer-casts.js` (Test 10, last part): `chain5.js`, 1 goes
  through four casts to `number` in a loop. `CHECK-NOT: PhiInst
  (:{{.*}}number` around `CHECK: PhiInst (:undefined|uint31)`.

- [x] **Step 2: The code.**
  - `Instrs.h`, before `FBinaryMathInst`:

```cpp
/// \return the type of `dividend % divisor` for two numbers.
///
/// The sign of the result is that of the dividend, and `x % 0` is NaN. So the
/// result is an integer, and not -0, if the dividend is a uint31 or a uint32
/// and the divisor is a nonzero integer. No type says the latter, so the
/// divisor has to be a literal. Then the result is at most the dividend, and
/// less than the absolute value of the divisor.
///
/// The type of an FModuloInst rests on that literal, even after the operand
/// has become another instruction, such as a load of the constant. So an
/// operand of an FModuloInst may only be replaced by the same value.
Type getModuloResultType(Type dividendTy, const Value *divisor);
```

    Defined in `Instrs.cpp`. The constructor of `FBinaryMathInst` uses it for
    `FModuloInstKind`.
  - TypeInference: `%` uses it as the number type of `inferBinaryArith`; `<<`
    and `>>` use `int32`. An `FModuloInst` is inferred like an untyped
    instruction: `isTyped()` is false for it, unlike for the other
    `FBinaryMathInst`s. (The first version
    narrowed each one after the loop, so its users saw the better type only in
    the next run. That kept a `%` that is its own dividend at `number`, and made
    a chain of `%` reach the limit on rounds at `-O4`.)
  - FuncSigOpts: `Type::createAnyType()` for the unused parameter, with a
    comment: a call that omits the argument still passes `undefined`.
  - `genUpdateExpr`: `number` if the operand is a number, `bigint` if it is a
    BigInt, else `numeric`.

### Task 5: Consumers

**Files:**
- Modify: `lib/IR/Instrs.cpp` (`isIdenticalTo` `:457`),
  `include/hermes/Optimizer/Scalar/Utils.h`, `lib/Optimizer/Scalar/Utils.cpp`
  (`replaceWithIdentical`), `lib/Optimizer/Scalar/CSE.cpp:182`,
  `lib/Optimizer/Scalar/CodeMotion.cpp:112-113`,
  `lib/BCGen/SH/SH.cpp` (`:1047-1050`, `:1085-1086`, `:1236-1244`,
  `:2513-2562`), `lib/IR/IRVerifier.cpp:1932`
- Test: `unittests/Optimizer/Scalar/IntegerTypesTest.cpp`,
  `unittests/IR/IRVerifierTest.cpp`
- Create: `test/shermes/integer-types-cast.js`,
  `test/shermes/integer-types-tdz.js`

- [x] **Step 1: The tests.**
  - `IntegerTypesTest.IdenticalModulosInCSE` and
    `IdenticalModulosInCodeMotion` (Test 11): two `FModuloInst`s with the
    same operands, `y >>> 0` and 16, one with its type set to `number`, in
    both orders. One is left, of type `uint31`, and every use of the other one
    uses it. For CodeMotion each is the first instruction of one side
    of a `CondBranchInst`.
  - `IntegerTypesTest.DifferentNarrowsInCSE`: two
    `UnionNarrowTrustedInst`s of one value, `number | string` and `undefined |
    number`, after CSE.
  - `IRVerifierTest.CheckedTypeCastToInteger` (Test 6): casts to `int32` and
    to `undefined | uint32` are rejected; to `undefined | number`, to
    `string`, and to `number` with the cast's own type set to `uint31`,
    accepted.
  - `integer-types-cast.js` (Test 5), `%shermes -typed -O`: a function kept in
    `globalThis`, and called only through it, so that it is not inlined and its
    parameters are not constants. It casts a value that is `undefined`, `a | 0`
    or `b >>> 0` to `number`. A `-dump-lir` line pins the operand of the cast as
    `undefined|int32|uint32`, and an `-emit-c` line, scoped to that function
    with `CHECK-LABEL`, pins the check as
    `if (!(_sh_ljs_is_double(...))) _sh_throw_type_error_ascii`. An `-exec` line
    checks the behavior.
  - `integer-types-tdz.js` (Test 5), `%shermes -Xenable-tdz -O`: closures in
    `globalThis` that store `a | 0` and `a >>> 0` to a `let` variable and read
    it. The same three lines: the operand is `empty|int32|uint32`, the check
    `if (!(_sh_ljs_is_double(...))) _sh_throw_empty`.
- [x] **Step 2: The code.**
  - `isIdenticalTo` compares ids first, and `widenToNumber` of the two if they
    differ. Its comment says why the caller must combine the types.
  - `replaceWithIdentical(Instruction *I, Instruction *kept)` in `Utils`:
    `kept` gets the intersection of the two types if they differ, and all uses
    of `I` become uses of `kept`. The doc comment gives the argument of
    section 5: the integer part of a type is a fact about the value, so it
    also holds where `kept` is, even if `I` was in a branch. Used by CSE, whose
    table holds `Value *` and needs a `cast<Instruction>`, and by `hoistCBI`.
  - SH: `generateCheckedTypeCastInst` and `generateThrowIfInst` widen the
    input and result types first. Delete `bothInt32` and `funcInt32Op`.
  - Verifier: the specified type of a cast contains all of `number` or no
    number.

### Task 6: Baselines (Test 12)

- [x] **Step 1:** Run `update-lit` on the ASan Debug build, then `check-hermes`
  for the tests that need edits by hand (the spec counts 16 lit tests and one
  unit test).
- [x] **Step 2:** Write `check_baselines.py` in the scratch directory. It pairs
  the removed and added lines of each hunk of the diff of existing tests, in
  order. A pair is accepted if replacing `int32`, `uint32` and `uint31` by
  `number` in both, removing duplicate arms and sorting the arms makes them
  equal. It prints the pairs that are not, and every line without a partner.
  Only the lines for `<<`, `>>` and `%` whose result was already printed as a
  type other than these, and the tests edited by hand, may remain. Read each.
- [x] **Step 3:** `check-hermes`, `HermesIRTests`, `HermesOptimizerTests`.

### Task 7: Documentation

- [x] `doc/plans/ir-type/ir-type-system.md`: the literal row, the inference
  rules for `<<`, `>>`, `%`, the meaning of the three types (with -0), growth
  and waiting checks in the algorithm, `ThrowIfInst` and `CheckedTypeCastInst`.
- [x] `doc/plans/ir-type/ir-type-system-v2-design.md`: Phase 6 (the types are
  live; `bits32` is next) and open question 1 (`Int32 ∩ Uint32` is `UInt31`).
- [x] `doc/plans/ir-type/HANDOFF.md`: TL;DR and "What remains".

### Task 8: Mutation checks of commit 3

Each on a scratch copy; results go into the table below.

- `kUInt31Id` missing from `isNumberType()`; `kInt32OrUint32Id` built from other
  arms (Test 1).
- `LiteralNumber` with -0 as `uint31`; `value > 0`; `uint32` bound off by one
  (Test 2).
- `%` always `int32`; `<<` as `uint32`; `>>>` as `int32`; `~` as `uint32`
  (Test 3).
- `d <= 2^31` in place of `|d|`; `FModuloInst` not inferred, or narrowed only
  after the loop (Test 4).
- No `widenToNumber` in SH, separately for casts and TDZ checks (Test 5).
- The verifier reads `Inst.getType()` (Test 6).
- `uint32` for the unused parameter (Test 7).
- No waiting checks (Test 10, `type-inference-integer-casts.js`).
- `isIdenticalTo` with exact types; no intersection in
  `replaceWithIdentical` (Test 11).
- Commit 3 without commit 2: `castNumber` hangs (Test 9).

### Task 9: Verification (spec, "Verification")

Release builds of master and the three commits. Scripts and results in the
scratch directory; nothing is committed.

- [x] **Generated code.** The corpus is every `.js` file of `test/` and
  `benchmarks/` at master. The files that this stack adds are not in it, since
  some of them hang or are rejected without the fix; they are checked with the
  mutations. Bytecode at `-O0`, `-O`, `-O4` and C at `-O0`, `-O`, with exit code
  and stderr (`-O4` warns there if it does not converge). The compile commands
  of the lit suite at master, recorded by wrapper scripts in place of `hermes`,
  `hermesc` and `shermes`, and replayed with `-dump-bytecode` or `-emit-c`.
  Random programs from `p6fuzz.py`, `p6fuzzT.py`, `p6fuzzTA.py`.
  Commit 3 against 2: a difference must be an exception of section 3 or 4,
  shown program by program, or it is a bug. Commit 2 against 1: none for `test/` and
  `benchmarks/`; for the random programs the totals, without those where
  commit 1 does not end or produces IR that a Debug build rejects, which are
  counted separately. Debug builds of commits 2 and 3 accept what the Release
  builds compile.
- [x] **Types at run time.** A scratch SH build that adds, after each
  instruction that produces a JS value and whose type is not NoType and is a
  subset of `int32 | uint32`, a call that checks that the value is a double,
  has no fraction, is in the range of its type and is not -0. A stack slot is
  not a value; its loads are checked. At the entry of a function it checks every
  parameter with such a type, used or not. First shown to fail with `%` typed
  `int32`. It runs the execution tests and the benchmarks. The patch is saved.
- [x] **`check-hermes`** per commit: ASan Debug for all three; debugger and JIT
  configuration (`-DHERMES_ENABLE_DEBUGGER=ON
  -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2`).
- [x] **Compile time**: `hermesc -O` under callgrind on the octane programs
  (pdfjs, typescript, zlib) and the typed raytracer, for the four builds. The
  numbers go into the summaries of commits 2 and 3.
- [x] **BUCK**: `buck2 build` of `hermes`, `hermesc`, `shermes`; `buck2 test`
  of `HermesUnitTests` and `:lit`.

## Results of the mutation checks

Each mutation was built and run by itself (Debug). "Loops" are `castUnion`,
`castClosure`, `castNumber` and the TDZ program, compiled with a time limit of
20 s.

| Commit | Mutation | What fails |
|---|---|---|
| 1 | none of the fix (master) | `bigint-bitwise-object.js` at `-O`, under `hermes` and `shermes` |
| 1 | object allowed on the left only / on the right only | the other two lines of the test |
| 2 | neither part | `castUnion`, `castClosure` and the TDZ program hang; `castNumber` ends |
| 2 | first part alone | the loops end; the types in `type-inference-terminates.js` |
| 2 | no waiting: a check with no result gets the type from before the pass at once | `type-inference-casts-wait.js` |
| 2 | inherent types not bounded | the types in `type-inference-terminates.js` |
| 2 | second part alone | nothing, as the spec says |
| 2 | reset step before the waiting checks | `type-inference-impossible-casts.js` (`returnsCast` is `noReturn`) |
| 2 | no waiting checks after the reset step | `CastOfResultOfNoReturnFunction` |
| 3 | `uint31` missing in `isNumberType()` | the build: `hermesc` asserts on the internal JS |
| 3 | `int32 \| uint32` missing there, its entry with other arms, or not interned | `IsNumberType` |
| 3 | `widenToNumber()` ignores unions | `WidenToNumber` |
| 3 | -0 as `uint31`; 0 as `int32`; no `uint32` literals | `Literals` |
| 3 | `%` as `int32`; `<<` or `~` as `uint32`; `>>>` as `int32` | `ProducersContainTheirResults` |
| 3 | `d` for `\|d\|`; `<` for `<=`; `int32` dividend; zero divisor | `Modulo` |
| 3 | `FModuloInst` not inferred | `Modulo`, `modulo-uint32-after-inline.js`, `type-inference-typed-modulo.js` |
| 3 | `FModuloInst` narrowed only after the loop | `type-inference-typed-modulo.js` |
| 3 | no widening for casts / for TDZ checks in SH | `integer-types-cast.js` / `integer-types-tdz.js` |
| 3 | verifier reads the result type, or has no rule | `CheckedTypeCastToInteger` |
| 3 | unused parameter as `uint32`, or its type kept | `func-sig-opts-omitted-argument.js` |
| 3 | no waiting checks | `type-inference-integer-casts.js` |
| 3 | `isIdenticalTo()` with exact types; kept type not narrowed | `IdenticalModulosInCSE`, `IdenticalModulosInCodeMotion` |
| 3 | `isIdenticalTo()` ignores types | `DifferentNarrowsInCSE` |
| 3 | without commit 2 | `castNumber` hangs |
| 3 | `x++` keeps an integer type | nothing: the operand never has one today (section 1 of the spec) |
