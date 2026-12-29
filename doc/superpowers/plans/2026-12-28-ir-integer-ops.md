# Integers in the IR: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the IR can hold raw 32-bit integers (`bits32`) and compute with them, in
all backends. Typed code can declare them with the types `i32` and `u32`, and an
optional pass turns inferred integers into them where that is cheaper.

**Architecture:** `bits32` becomes a live IR type, with a literal, conversions from
and to numbers, and pure instructions. It can be in a union with values that are no
numbers. SH has a register class for it, HBC lowers it to numbers. IRGen emits it for
the two new Flow types, always. `ConvertToBits32` rewrites webs of number operations,
for backends that supply costs.

**Tech Stack:** C++17 (Hermes conventions), llvh ADT, gtest, lit, C (generated code and
`static_h.h`).

**Spec:** `doc/superpowers/specs/2026-12-26-ir-integer-ops-design.md`. It is the
contract; section numbers below are its sections, and test numbers those of its list.

All paths are relative to `xplat/static_h`. Line numbers are at `d833f6e63c69`.

## Global Constraints

- The commits are those of the spec ("Commits"), in that order. Spec and plan go into
  the first one. Each builds and passes `check-hermes` on its own. A fix goes into the
  commit that introduced the problem.
- The first commit may only remove or move conversions, and remove what only a removed
  conversion used. The second one may only remove comparisons of an integer with itself.
  The commits up to the types change no generated code, for any program, and those that
  fix the checker only reject wrong programs or add a check. The types change none for
  programs that do not name `i32` or `u32`, except the reads of objects with an indexer.
  The pass changes code only in `shermes` with `-O` or `-Os`.
- `Array<T>.push` is not part of this work (owner, 2026-12-28), and nothing waits for
  it.
- No avoidable slowdown of the compiler or of generated code (callgrind, against the
  commit before). A trade-off goes to the owner with numbers.
- No `getenv`, no `-enable-asserts` in a RUN line, no time limit in lit.
- Builds outside EdenFS, clang (`-DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par`), `-DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`. Tests on ASan Debug with `-O1`, and with
  `-DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON
  -DHERMESVM_ALLOW_JIT=2`. After a change in the VM or `static_h.h`, also build
  `hermesvm` before `shermes -exec`.
- 80 columns, a doc comment on every declaration, members `name_`. Instructions are
  documented in `doc/IR.md` and not in `Instrs.h`.
- Every new test is seen to fail when the part it is for is broken (test 10).
- A bug that is found on the way and is not part of this work becomes a dz issue.

## Review Focus

- A raw integer that reaches code which expects a JS value, or a JS value that is read
  as raw: every instruction that takes "any value" (calls, stores to objects, returns,
  `typeof`, JS operators), in `-O0` too.
- The sign. The bits do not have one: each conversion to a number must know from the
  Flow type or from the operation that it replaces whether it is signed.
- A move, phi or stack slot that has the register class of one representation and gets
  a value of the other.
- Raw integers compared or tested as doubles (all are equal if the process treats tiny
  doubles as zero).
- A value that is live at a `catch`, or across a `yield`, in an integer register.
- The bound of 2^53 for `+`, `-`, `*` in an operand of a bit operation, for the pass
  and for IRGen.
- A type that is written as opposed to one that is computed: only the first can be an
  error.

---

### Task 0: Baselines

No commit. A Release build of `d833f6e63c69` (`hermes`, `hermesc`, `shermes`,
`hermesvm`), on the same machine and at the same time as the build that it is compared
with, and from both:

- [ ] Bytecode at `-O0` and `-O`, untyped and with `-typed`, and C at `-O0` and `-O`,
  for all programs in `test/` and `benchmarks/`; exit codes included.
- [ ] Instructions (callgrind) of `hermesc -O` and `shermes -O -emit-c` for pdfjs,
  typescript, zlib and the typed raytracer.
- [ ] Instructions and time of the octane programs and the typed raytracer, compiled by
  `shermes -O`, and the four loops of the spec's table.

The scripts of the first step do this (`scratch/bugfix/typeinference/verify/`: `cmp.py`,
`cg.sh`); print the number of programs that were compared, not only the differences.

### Task 1: `AsInt32Inst` and `AsUint32Inst` of numbers (section 1)

**Files:**
- Modify: `include/hermes/IR/Instrs.h` (`AsInt32Inst::getSideEffectImpl()` `:382`,
  the same for `AsUint32Inst`), `lib/Optimizer/Scalar/InstSimplify.cpp`
  (`reduceAsInt32()` `:135`, `reduceAsUint32()` `:149`), `doc/IR.md`
- Test: `unittests/Optimizer/Scalar/IntegerTypesTest.cpp`
- Create: `test/Optimizer/as-int32-number.js`, `test/hermes/as-int32-unused.js`

- [ ] **Step 1: Tests that fail.**
  - Unit test: for each of the five number types, `AsInt32Inst` of a `LoadParamInst`
    with that type is replaced by its operand if the type is a subset of `int32`, and
    stays otherwise; the same for `AsUint32Inst` and `uint32`. For each number type
    `getSideEffect()` is pure and idempotent; for `any`, `number|string`, `bigint` and
    `object` it is `Execute`, as before.
  - `as-int32-number.js` (IR at `-O`): `(x | 0) | 0` is one conversion; `(x >>> 0) | 0`
    keeps both; an unused `(+x) | 0` is gone; the same conversion of one number in both
    arms of an `if` and in a loop appears once, before it.
  - `as-int32-unused.js` (run at `-O0` and `-O`, `hermes` and `shermes`; test 3): an
    unused `o | 0` and `o >>> 0` calls `valueOf` once, throws for a symbol, and
    `1n >>> 0` throws.
- [ ] **Step 2:** The first two fail, the third passes (it guards the "nothing changes"
  part).
- [ ] **Step 3: The change.** In both instructions:

```cpp
  SideEffect getSideEffectImpl() const {
    // The conversion of a number runs no code and cannot throw.
    if (getSingleOperand()->getType().isNumberType())
      return SideEffect{}.setIdempotent();
    return SideEffect::createExecute();
  }
```

  In `reduceAsInt32()`, after the literal: `if (typeCtx_.isSubsetOf(op->getType(),
  Type::createInt32())) return op;` with the comment that the integer types contain no
  -0, so the operand is the result itself. The same for `uint32`.
- [ ] **Step 4: Mutations.** `isNumberType()` replaced by `true`: `as-int32-unused.js`
  fails. `isSubsetOf` with `number`: the unit test fails. The two integer types swapped:
  the unit test fails.
- [ ] **Step 5: The run-time check of section 1.** Repeat it with `runtime-check.py` on
  a scratch build that keeps the conversions that `InstSimplify` would remove, and
  checks their operands, over `test/hermes`, `test/shermes` and `benchmarks/`. No
  failure; with `%` typed `int32` it fails.
- [ ] **Step 6:** `check-hermes` in both configurations; the comparison with the
  baseline, where each difference is a removed or moved conversion, or an operation that
  only a removed conversion used, as the `+` in `(+x + 1) | 0;`. Look at each kind of
  difference in HBC, because a pure instruction can be hoisted out of a loop that does
  not need it. Commit.

### Task 2: Free values of `ValueKind`

**Files:** `include/hermes/IR/IR.h` (`:190`), `lib/IR/IR.cpp`

All 256 values of the 8-bit enum are in use, and this work needs about 25 more. More
than 50 of them mark the beginning and the end of a class.

- [ ] **Step 1:** The markers move to an enum of their own, `ValueKindMarker`, and are
  aliases: the enumerator after a marker sets the counter back, so that the next kind
  gets the same value. `First_X` is then the first kind of a class, and `Last_X` the
  one after its last kind. Only the `HERMES_IR_*` macros use them.
- [ ] **Step 2:** `check-hermes`; no difference in generated code; compile time by
  callgrind (budget: 0). Commit.

### Task 3: The type, the literal and the instructions (sections 2 and 3)

**Files:**
- Modify: `include/hermes/IR/{TypeContext.h,IR.h,Instrs.h,Instrs.def,ValueKinds.def,
  IRBuilder.h}`, `lib/IR/{TypeContext.cpp,IR.cpp,IRBuilder.cpp,IRHash.cpp,
  IRVerifier.cpp}`, `lib/Utils/Dumper.cpp`, `lib/Optimizer/Scalar/TypeInference.cpp`,
  `lib/BCGen/HBC/ISel.cpp` (fatal stubs `:298`, `:2643`), `doc/IR.md`
- Test: `unittests/IR/{TypeContextTest,BuilderTest,IRVerifierTest,IRHashTest}.cpp`,
  `unittests/Optimizer/Scalar/TypeInferenceTest.cpp`

**Interfaces:**

```cpp
// TypeContext.h
static constexpr Type createBits32();
constexpr bool isBits32Type() const;          // exactly bits32
bool canBeBits32(Type t) const;               // bits32 or a union with it
/// \return \p t with bits32 instead of its numbers.
Type numberToBits32(Type t);
/// \return \p t with \p number, which is int32 or uint32, instead of bits32.
Type bits32ToNumber(Type t, Type number);
// IRBuilder.h
LiteralBits32 *getLiteralBits32(uint32_t value);
/// These return an existing value if \p value is the inverse conversion, a literal, or
/// has nothing to convert.
Value *createNumberToBits(Value *value);
Value *createSBitsToNumber(Value *value);
Value *createUBitsToNumber(Value *value);
BitsBinaryInst *createBitsBinaryInst(ValueKind kind, Value *left, Value *right);
BitsCompareInst *createBitsCompareInst(ValueKind kind, Value *left, Value *right);
LIRBitsToUnionInst *createLIRBitsToUnionInst(Value *bits, Type type);
```

- [ ] **Step 1: The type** (`TypeContext.cpp`). `isNonPtrKind` (`:148`) becomes true, so
  that `bits32` and `bits32|undefined` are no pointers. `isIDZType` (`:1370`) becomes
  false. `bits32` stays non-primitive (`TypeContextTest.cpp:258`). One assertion in
  `addUnionEntry` (`:1882`), which every union with `bits32` reaches, rejects numbers,
  `any`, `empty` and `uninit` next to it. `TypeAlgebraTotalityTest`
  (`TypeContextTest.cpp:2862`) skips these pairs, and a death test covers them.
- [ ] **Step 2: The literal:** `LiteralWrapper` (`IR.h:897`) with `uint32_t`; the
  folding set and getter of `Module` (`IR.h:2275`, `IR.cpp:1065`), the builder, the
  dumper (`Dumper.cpp:182`; printed signed: `-1: bits32`), `IRHash.cpp:211`.
- [ ] **Step 3: The instructions,** on the pattern of `FBinaryMathInst` and
  `FCompareInst` (`Instrs.h:6003`, `:6057`): `SideEffect{}.setIdempotent()`; `isTyped()`
  true for the operations and comparisons, false for the three conversions, whose type
  depends on the operand; asserts that operands are plain `bits32`. The five macro lists
  that need an entry for each class: `SH.cpp:529`, `ISel.cpp:298`, `:2643`,
  `TypeInference.cpp:452`, `IRVerifier.cpp:109`. `LIRBitsToUnionInst` has a plain
  operand, and a union with `bits32` as its type.
- [ ] **Step 4: TypeInference:** the three conversions replace one part of the type and
  keep the rest; the clamp to the type before the pass (`:1330`) keeps a narrower one,
  and the old one if nothing is left.
- [ ] **Step 5: `needsNarrowerType`** (`Utils.cpp:161`) gets the old type too, and is
  true
  - for `BitsBinaryInst`, `BitsCompareInst` and `LIRBitsToUnionInst`, if the new type is
    not `bits32`;
  - for the index of a FastArray access, if the new type is not a subset of the old one;
  - for the three conversions, if it is not a subset of the old one;
  - for `==`, `!=`, `===` and `!==`, if the other operand can be `bits32` and the new
    type is not a subset of `null|undefined`;
  - for `CheckedTypeCastInst` and `UnionNarrowTrustedInst`, if their type can be
    `bits32` and the new one can be a number.
- [ ] **Step 6: The verifier** (`IRVerifier.cpp:652`, next to the check for
  environments): one table of instruction, operand number and what it accepts, and one
  for results (Appendix A). So a raw index of a FastArray access is right, and a raw
  array or element is not. Further rules:
  - Comparisons go by the type of the other operand, not by literal: after LoadConstants
    it is an instruction.
  - A phi or move with `bits32` in its type or its operand: the operand fits the type.
  - A cast or narrow never changes the representation: if its type can be `bits32`, its
    operand cannot be a number, and the reverse. The operand need not contain `bits32`:
    `CheckedTypeCastInst(null: null, :bits32)` always throws, and is what is left of
    `(x: u32)` after `x` was found to be `null`. `getValueWithoutStore()` makes such a
    narrow of `undefined` for a location that is never written.
  - A conversion has the type of its operand with only the number or `bits32` replaced,
    or a subset of that. If TypeInference narrowed the operand so far that the two have
    nothing in common, the instruction is never reached and keeps its old type, as a
    cast does (`impossible_`). The backends then print or replace it as a narrowing of
    its operand to that type.
  - The divisor of `UModInst` is a nonzero `LiteralBits32`.
  - Parameters and results of functions never contain `bits32`.
- [ ] **Step 7: Tests:** each rule of steps 1 to 6 with hand-built IR; for the verifier,
  each operand position of Appendix A with a value that it takes and one that it does
  not, and one instruction of each kind that is not listed (test 1), in all modes. A phi
  that mixes `bits32` and numbers is built with `setOperand`, because `addEntry` would
  assert. Contradictory types: an `AllocStackInst` of type `bits32` that is read before
  it is written, through `Mem2Reg` and `SimpleMem2Reg`; a cast of `null` to `bits32`
  through InstSimplify and TypeInference; a `NumberToBits` of type `bits32` whose
  operand, a phi of type `number|string`, turns out to be a `string` (the backends test
  it in Tasks 5 and 6); an inlined function whose parameter becomes `null`. Mutations:
  each row of the tables, each rule.

### Task 4: InstSimplify (section 3)

**Files:** `lib/Optimizer/Scalar/InstSimplify.cpp`, `lib/IR/IREval.cpp`,
`include/hermes/IR/IREval.h`; create
`unittests/Optimizer/Scalar/InstSimplifyBits32Test.cpp`, listed in
`unittests/Optimizer/CMakeLists.txt`

- [ ] **Step 1: Evaluation:** `evalBitsBinary(kind, uint32_t, uint32_t)` and
  `evalBitsCompare(...)` in `IREval`, with shift counts modulo 32 and `UMod` by a
  nonzero value.
- [ ] **Step 2: The folds,** in the order of the list in section 3, with these details:
  - A conversion with nothing to convert in its operand is its operand, through
    `narrowForUsers()`. TypeInference in the lowering of SH runs after the last
    InstSimplify, so the verifier and both backends accept such a conversion too. There
    it is a move if the type of the operand fits that of the conversion, and else, in
    code that is never reached, the same as a narrowing.
  - A phi becomes raw only if at least one input is the matching conversion, and no
    input can be `empty`, `uninit` or a number that is no literal in the range. The
    conversion after it goes behind all phis (`movePastFirstInBlock`).
  - `notNaN()` (`:1244`) is true for subsets of `int32|uint32`, and `simplifyFCompare()`
    (`:988`) folds a comparison of a value with itself if it is not NaN. Both make the
    check of a cast go away that converts an integer to itself.
  - `typeof` of a plain `bits32` is `"number"`.
  - The pass runs in the loop of `-O4` until nothing changes. So for each pair of folds
    that touch the same instruction, a comment says which form is final: conversions
    move down towards their users, and never up.
- [ ] **Step 3: Tests:** each fold with a case that matches and one that just does not;
  the pass is run twice, and the second run changes nothing. A property test: random
  expressions of literals and parameters are evaluated before and after, with the values
  0, 1, -1, 2^31 - 1, -2^31, 2^32 - 1 and random ones.

### Task 5: The SH backend (section 5)

**Files:**
- Modify: `lib/BCGen/SH/`: `SH.cpp`, `SHRegAlloc.h`, `SHRegAlloc.cpp`,
  `LoadConstants.cpp`, `LoweringPasses.h`, `CMakeLists.txt`,
  `include/hermes/VM/static_h.h`, `lib/VM/StaticH.cpp`, `unittests/BCGen/CMakeLists.txt`
  (it links `hermesSHBackend`) and the target of the unit tests in `BUCK`
- Create: `lib/BCGen/SH/LowerBitsToUnion.cpp`, `unittests/BCGen/SHBits32Test.cpp`

- [ ] **Step 1: Register class** `Bits32` (`SHRegAlloc.h:22`), assigned in `getRegClass`
  (`SHRegAlloc.cpp:493`) for a plain `bits32`, before the test for `try`. In C it is
  `uint32_t b<N> = 0;`, or, if the function has a `try` (`hasTry_`, which looks at all
  blocks, gets an accessor), a field `uint32_t b<N>;` after the `t<N>` fields of
  `locals`, set to 0 at the start, and not counted in `head.count`
  (`SH.cpp:2935-2979`). So `generateRegister()` prints `b<N>` or `locals.b<N>`. The dump
  of a register (`SHRegAlloc.cpp:884`) prints `b<N>` in both.
- [ ] **Step 2: `LowerBitsToUnion`,** directly after `sh::createLoadConstants()`
  (`SH.cpp:2797`), at every level: a `LIRBitsToUnionInst` for each plain integer that a
  phi or `StoreStackInst` puts into a union. For a phi it goes before
  the terminator of the predecessor. `operandMustBeLiteral()` (`LoadConstants.cpp:17`)
  keeps the divisor of `UModInst`.
- [ ] **Step 3: Printing.** Two helpers print a value as `SHLegacyValue`
  (`_sh_ljs_native_uint32()`) and as `uint32_t` (`_sh_ljs_get_native_uint32()`), from
  either class. All rows of Appendix B; casts and narrows in all four combinations of
  plain and union for operand and result. `generateRegisterPtr()` asserts that the class
  is not `Int32`.
- [ ] **Step 4: Operations:** `a + b` on `uint32_t`; `(int32_t)` for signed comparisons
  and shifts; counts `& 31`; conversions by the table in section 5, with the asserts of
  debug builds.
- [ ] **Step 5: Runtime:** `_sh_to_bits_double()` next to `_sh_to_int32_double()`
  (`static_h.h:1636`), with the unsigned second try only where
  `HERMES_TRYFAST_F64_TO_64_IS_FAST` is 0; `_sh_fastarray_load_u32()` and
  `_sh_fastarray_store_u32()` (`StaticH.cpp:2654`), which only check the bounds.
- [ ] **Step 6: Tests** with hand-built IR through `sh::generateSH()`: the C for each
  row of steps 3 and 4, with the verifier on; a function with a `try`; a `UModInst`; a
  conversion of type `bits32` with an operand of type `string`. The registers are
  checked after allocation and after `MovElimination` and `LowerStoreInstrs` (`DumpRA`
  and `DumpLRA`; test 6): phis that swap values, with constants, a union phi and a union
  stack location that get 4294967295 and an object in turns. In builds with asserts, the
  code generator checks the class of every value that it prints. `generateSH()` never
  uses the fast allocator, because nothing sets its threshold (`SHRegAlloc.h:403`); its
  test calls `SHRegisterAllocator` directly, with the header added to the include path
  of the unit tests. The C of all of them is compiled and run once by hand with clang
  and gcc; the permanent run-time tests come with the types and the
  pass.
- [ ] **Step 7:** `check-hermes`; no difference in generated code for any program.
  Commit.

### Task 6: HBC (section 7)

**Files:** create `lib/BCGen/HBC/Passes/LowerBits32.cpp`, `.h`; modify
`lib/BCGen/HBC/LoweringPipelines.cpp` (`:33`), `lib/BCGen/HBC/CMakeLists.txt`;
`unittests/BCGen/HBC.cpp`

- [ ] **Step 1: The pass** is a `ModulePass` and runs first in the lowering, because
  everything after it would see raw values. At `-O0` that is before generators are
  lowered. At all other levels they were lowered in the optimizer (`Pipeline.cpp:52`,
  `:127`, `:168`), and the variables that this created have raw types as well. The pass
  handles both. It returns at once if the module has no `bits32`. For that, the module
  has a flag, `hasRawIntegers()`. Only two places turn numbers into raw integers without
  any in the module before: IRGen, which sets it when `integerKindOf()` finds an integer
  type for the first time, and `ConvertToBits32`. Unit tests set it for the IR that they
  build. The verifier reports a `bits32` in a module without it.
- [ ] **Step 2: Unions first,** while everything is still raw: a conversion of a union
  becomes a branch on `TypeOfIsInst` number, and a phi. On one side the operand is
  narrowed to its number or `bits32` and converted, and on the other side it is narrowed
  to the rest of its type, so the phi never joins numbers and bits. If the conversion
  had a narrower type than the phi, like `uint31|string`, its users get the phi through
  `narrowForUsers()`. A conversion with nothing to convert is left for step 3. The
  conversions are collected before, and each one splits the block in which it is then.
  This is valid IR with raw values, so the types of the phis that `splitBasicBlock()`
  computes again are right.
- [ ] **Step 3: Then all types and operands, without a change of the control flow.**
  1. The types of variables and `AllocStackInst`s.
  2. In reverse post order, and then in the blocks that are not reachable: the result
     type of every instruction that has `bits32` in it, with `int32` instead; every
     operand that is a `LiteralBits32`, on any instruction, becomes a number, signed
     except for the divisor of `UModInst`; the instructions of the table in section 7
     are replaced. JS operators get `int32` or `uint32` as their type, because nothing
     infers types at `-O0`. Phis are changed with `setOperand()` and `setType()` only.
  3. A cast has `number` in its target and `int32` in its result. A
     `UnionNarrowTrustedInst` is created again, because its saved type has no setter.
  4. Where a conversion is replaced by its operand, and had a narrower type than that,
     like `uint31`, its users get the operand through `narrowForUsers()`: a store to a
     `uint31` location needs it.
- [ ] **Step 4: Tests** with hand-built IR: each row of the table, at the ends of the
  range, executed (`generateBytecodeModule`, `TestHelpers.cpp:50`) and compared with the
  result of the folds of Task 4; unions with each other type; two conversions of unions
  in one block; one in the predecessor of a loop phi that also has a raw literal;
  literals in stores, casts, comparisons and moves; conversions with the types `uint31`
  and `uint31|string` that are stored; one of type `bits32` with an operand of type
  `string`; a captured variable; a generator that was lowered before; an unreachable
  block; a second run of the lowering on the same module. The verifier accepts the
  result in every mode.
- [ ] **Step 5:** `check-hermes`, both configurations; compile time (budget: 0). Commit.

### Task 7: The Flow types `i32` and `u32` (section 6)

Short names in Tasks 7 to 11: `FC` = `lib/Sema/FlowChecker.cpp`, `FCE` =
`FlowChecker-expr.cpp`, `FCS` = `FlowChecker-scopetypes.cpp`, `CTX` = `FlowContext.cpp`,
`REL` = `FlowRelation.cpp`; `IG`, `IGE`, `IGF`, `IGS`, `IGT` =
`lib/IRGen/ESTreeIRGen{,-expr,-func,-stmt,-typed-class}.cpp`.

**Files:**
- Modify: `include/hermes/Sema/FlowContext.h`, `lib/Sema/FlowContext.cpp`,
  `lib/Sema/FlowRelation.cpp`, `lib/Sema/FlowChecker.cpp`, `FlowChecker.h`,
  `FlowChecker-scopetypes.cpp`, `lib/Sema/FlowTypesDumper.cpp`,
  `lib/IRGen/FlowTypeLowering.cpp`, `lib/IRGen/ESTreeIRGen-typed-class.cpp` (`:1008`)
- Test: `unittests/IR/RandomFlowTypes.h`, `FlowTypeBuilder.h`,
  `DeepSubtypeDifferentialTest.cpp`, `FlowRelationTest.cpp`, `FlowLoweringTest.cpp`
- Create: `test/Sema/flow/integer-types.js`, `integer-types-error.js`,
  `integer-union-error.js`

- [ ] **Step 0: Type arguments for types that are not generic** (its own commit, before
  the types). `type A = c_int<number>` crashes, because a predeclared type has no
  `astNode` for the note (FCS:634), and `i32<number>` would too. `let b: B<string>` for
  a `B` that is not generic is accepted (FC:3191). Both report "ft: type 'c_int' is not
  generic", with the note only if there is a declaration. Tests: an alias, an
  annotation, a class and an alias that are not generic, and a generic type of the
  program named `c_int`.
- [ ] **Step 1: The kinds.** `Int32` and `UInt32` in the singleton list
  (`FlowContext.h:26`), directly after `Number`, so that a union with a string has the
  same default value as one with `number`. Helpers with doc comments:

```cpp
/// \return whether \p kind is i32 or u32.
inline bool isIntegerKind(TypeKind kind);
/// \return whether \p value is an integer in the range of \p kind, which is i32 or u32.
/// -0 is: it is converted to 0.
bool integerKindContains(TypeKind kind, double value);
```

  Entries in the exhaustive switches: `getKindName` (CTX:172), the dumper
  (`FlowTypesDumper.cpp:78`), `FlowTypeLowering.cpp:246` (`int32`, `uint32`: the JS
  types), `getDefaultInitValue` (IGT:1008), and the three unit-test files.
- [ ] **Step 2: Relation** (REL:422 `ruleOf`). `i32` and `u32` into `number` without a
  cast. A number literal into an integer type that contains its value: with a cast. Then
  `DeepSubtypeDifferentialTest` with the new kinds and literals proves that each flow
  without a cast is an IR subtype; run it with 100 times the pairs once.
- [ ] **Step 3: Unions** (CTX:1640 `sortAndUniqueNonLoopingTypes`). If `number` is
  there, or both integer kinds, or one and a literal that it does not contain: all of
  them become one `number`, at its place in the order. Otherwise the integer kind
  absorbs the literals. The function gets the `number` singleton as a parameter, like
  `booleanType`; its callers are CTX:1601, 1911, 1943, FCS:1433 and the unit-test
  builder.
- [ ] **Step 4: Written unions.** `checkWrittenUnion(node, arms)` reports "ft: a union
  cannot contain an integer type and another number type". Called at FC:3083, before the
  union is built. For the unions in aliases and declarations (FCS:682-692) the node and
  the arms are recorded, and checked in `validateTypes()` (FCS:1918), where all arms are
  final. An arm whose annotation names a type parameter anywhere is left out: a
  `TypeDecl` whose `astNode` is a `TypeParameterNode`, looked up when the union is
  recorded, because the scope of the parameters is gone in `validateTypes()`. So
  `N<T> | u32` is never an error, whatever `N` is, and becomes a `number` if it has to.
  The body of a generic alias can be resolved more than once, so the checker keeps a set
  of the annotations with an error, and reports each one once. Not in
  `canonicalizeUnionType()`: it runs again for unions that the first run has already
  changed.
- [ ] **Step 5: The names.** `bindingTable_` entries for `i32` and `u32`, without the
  `nativeTypes_` entry of the `declare` lambda (FC:222), so that they are no C types.
  They need a scope around the one of the program, or a `-script` program with its own
  `type i32` stops compiling.
- [ ] **Step 6: Tests,** also for a union through aliases, forward references, nested
  aliases with a type parameter and two uses of one generic alias, and for
  `i32<number>`; mutations of steps 2 to 5: a literal without a cast (the differential
  test fails), one absorption rule less, the check called for a computed union
  (`c ? i : u` becomes an error), a missing check of an alias, `i32` as a C type.

### Task 8: Typing of expressions (section 6)

**Files:** `lib/Sema/FlowChecker-expr.cpp`, `FlowChecker.cpp`;
`test/Sema/flow/integer-operators.js`, `integer-operators-error.js`,
`integer-casts-error.js`

- [ ] **Step 1: One function for the rules:**

```cpp
/// \return the type of the operator \p op on \p left and \p right if the rules for i32
///   and u32 decide it, and null if it is the same as for `number`.
/// \param expected the type that the place of the expression expects, or null.
Type *integerBinopType(
    BinopKind op,
    ESTree::Node *left,
    ESTree::Node *right,
    Type *expected);
```

  It takes the nodes because an operand of a bit operation can be arithmetic on both
  integer types, whose own type is `number`. The table lookup after it maps both kinds
  to `Number`. Call sites: binary (FCE:2460), compound assignment (FCE:2727), with the
  type of the left side as the expected one, and a unary variant (FCE:2566).
- [ ] **Step 2:** The other places that ask for a number: `checkNumberIndex` (FCE:971),
  members of a number (FCE:1249), unknown number keys (FCE:1310), `++` and `--`
  (FCE:2152), the count of `fastArrayPop` (FCE:3445).
- [ ] **Step 3:** `===` and `!==` (FCE:2412) accept the pair, and a literal with an
  integer type, which no longer flows without a cast. The same exception for computed
  keys (FCE:1784).
- [ ] **Step 4:** The comma passes the expected type to its last operand (FCE:2005).
- [ ] **Step 5: Explicit casts** (FCE:1443): after `canFlow` fails, each part of the
  source flows into the target, or is a `number` and the target has an integer type; or
  source and target are the two plain integer types.
- [ ] **Step 6:** `tryNarrowType` (FC:3346): for `?(1 | 2)` into `u32`, try the parts
  without `null` and `void` before widening the literals.
- [ ] **Step 7: Tests:** each typing rule of section 6 with an accepted and a rejected
  program, negative literals in each kind of place (the resolver folds `-1` before the
  checker runs), types checked with `-dump-sema`; mutations: each rule removed.

### Task 9: Raw integers in IRGen: helpers, variables, casts (section 6)

**Files:** `lib/IRGen/*.cpp`, `ESTreeIRGen.h`, `include/hermes/AST/Context.h`,
`lib/CompilerDriver/CompilerDriver.cpp`, `tools/shermes/shermes.cpp`;
`test/IRGen/flow/integer-variables.js`, `integer-casts.js`

- [ ] **Step 1: Helpers.**

```cpp
/// \return i32 or u32 if raw integers represent the numbers of \p type: all parts of it
///   whose IR type contains a number are of that kind. None otherwise.
OptValue<flow::TypeKind> integerKindOf(flow::Type *type);
/// \return the IR type of \p type with raw integers, or its usual one if it has none.
Type rawTypeOf(flow::Type *type);
/// Convert a raw \p value, which can be a union, to a JS value.
Value *rawToJS(Value *value, flow::TypeKind kind);
/// Convert the JS value \p value, whose number is an integer, to its raw form.
Value *jsToRaw(Value *value);
/// Generate \p expr for a place that needs raw integers of \p kind. Its type has an
/// integer part of that kind, or literals in its range, or no number at all.
/// \return the raw form, a bits32 or a union with it, or a value that is no number.
Value *genRawExpression(ESTree::Node *expr, flow::TypeKind kind);
/// Generate \p expr in the form that a place of type \p type holds in a variable: raw if
/// integerKindOf(type) is one, and a JS value otherwise.
Value *genExpressionFor(ESTree::Node *expr, flow::Type *type);
/// Cast the JS value \p value to \p target, a type with int32 or uint32 for \p kind, and
/// check that a number in it is such an integer.
Value *castToInteger(Value *value, Type target, flow::TypeKind kind);
```

  `castToInteger` takes an IR type, because the indexer reads in patterns (IG:1427,
  1435) cast to `T | undefined`. It creates blocks; its callers read the insertion block
  after it.
- [ ] **Step 2: Variables.** `getTypedStorage` (IGT:1065) and `getAssignedVariableType`
  (IGT:1097) return the raw type, with a raw 0 where the default is a number. `emitLoad`
  and `emitStore` stay raw in and raw out. The conversions are in their callers, by the
  type of the **declaration** (`findDeclType`), because the identifier can be `any`:
  `genIdentifierExpression` (IGE:3415), `LReference` (IG:61, 89, with a raw variant and
  `enforceDeclType` IG:107), static fields (IGE:1374, 1882, IGF:1411), the `var` with
  the name of a parameter (IGF:1046), parameters (IGF:1194, after the default is
  chosen). First values and copies in loops follow the type (IGF:1057, IGS:260, 501,
  544, 573, 672, 691, 730, 906, IGT:572, 613).
- [ ] **Step 3: Casts.** `narrowToFlowType` (IGE:37), explicit and implicit casts
  (IGE:271, 278, 283), compound assignment (IGE:3270), indexer reads (IGE:1545, IG:1394,
  1427, 1435) use `castToInteger`. The load of an indexer has the type `any` (IGE:1547).
- [ ] **Step 4: Selection.** The place that needs the value decides about its form, and
  the form is passed down to each value that can be selected. If the whole expression
  has an integer type or a union with one, each selected value is generated with
  `genRawExpression(value, kind)`, so the literal in `c ? u : 5` becomes a
  `LiteralBits32`. If the whole is a `number`, as in `c ? i : u`, each value becomes a
  number by its own type before they are merged. That goes for
  - `?:` (IGE:3383) and the comma (IGE:2690);
  - `&&`, `||`, `??` (IGE:3595), which store the left value on the edge that selects it,
    narrowed there, into a temporary of the raw type;
  - `??=`, `||=` and `&&=` (IGE:3332), whose phi takes the left value: narrowed in an
    additional block for the first two; `&&=` takes it as it is;
  - `=` (IGE:3203): in `a = b = e`, `e` is generated once, in the form of its own type,
    and each store converts it to the form of its own place.

  `emitOptionalInitialization` (IG:1518) is the pattern for the additional block.
  Conditions (IGE:292 `genExpressionBranch`): `BNeq(i, 0)` for a plain integer; a union
  is converted to a JS value.
- [ ] **Step 5: The option.** `CodeGenerationSettings::checkIntegerOverflow`
  (`Context.h:33`), read like the TDZ setting (IGF:915). `-Xcheck-integer-overflow` next
  to `-Xenable-tdz` in `CompilerDriver.cpp:659, 1211` and `shermes.cpp:453, 599`; if it
  is not given, true unless the level is above `-Og`.
- [ ] **Step 6: Tests** at `-O0` (IR) and run time: every form of step 4, with
  `c ? u : 5`, `((c ? i : u): u32)`, `c ? u : (d ? 5 : 's')`, a comma, and chains of
  assignments between raw variables, `number` variables and fields; every place of the
  table "Where a declared integer is raw", read, written and captured (literals with -0,
  a variable read and written in functions before its declaration, a union with an
  inferred type parameter). The verifier runs after IRGen in all of them.

### Task 10: Raw integers in IRGen: operations (section 6)

**Files:** `lib/IRGen/ESTreeIRGen-expr.cpp`; `test/IRGen/flow/integer-operators.js`,
`integer-overflow-checks.js`; `test/hermes/flow/integer-operators.js`,
`integer-overflow.js`

- [ ] **Step 1:** Unary, update (check before the store, IGE:3148), binary (the loop for
  `+` and `-` at IGE:3011 decides for each element), compound assignment (IGE:3234),
  comparisons, `%`, shifts, array index (IGE:1253, 1411, 1948, IG:591: raw only for a
  load or store, and if the type of the index is exactly `i32` or `u32`). The table in
  section 6 is the contract.
- [ ] **Step 2: An operand of type `any`:** `(a: any) | i` stays the JS operation on JS
  values, so `valueOf` is called and a BigInt throws. Its result is narrowed (trusted)
  to `int32`, or `uint32` for `>>>`, and then converted.
- [ ] **Step 3: Operands of bit operations.** A walk over the AST that ends at anything
  but `+`, `-`, `*` and unary `-` computes the bound from types and literals, not
  recursive on the left side of long chains. It decides for the whole tree below the bit
  operation: raw where the bound allows it, doubles elsewhere, without checks. The bound
  function is shared with Task 12 (`include/hermes/IR/IntegerBound.h`:
  add, multiply and compare with 2^53, with overflow).
- [ ] **Step 4: Tests:** each row of the table in both modes, at both ends of the range,
  signed and unsigned (`-dump-ir` and run time in both backends, with the mode given
  explicitly); `((a + b) * c) | 0` with 2147483647 three times; `u * v` just above 2^53;
  the value of `x` after a failed `x++` and `x += y`; mutations of each row.

### Task 11: Run-time tests of the types (tests 7, 8, 9)

- [ ] `test/hermes/flow/integer-types.js` and `integer-unions.js`: the list of test 8,
  in both backends at `-O0`, `-Og` and `-O`, and with `hermesc -O4`, with and without
  block scoping. Also: `any | i` with an object whose `valueOf` is called once or
  throws, and with a BigInt on either side.
- [ ] `test/hermes/flow/integer-overflow-option.js`: what each level does without the
  option, and that `-Xcheck-integer-overflow` and its opposite win at each of them, in
  `hermes` and `shermes`.
- [ ] `test/hermes/flow/integer-generators.js`: a negative `i32`, a `u32` above 2^31 and
  a `u32 | string` across a `yield`, as parameter, variable, result of an operation and
  phi, at `-O0`, `-Og`, `-O` and `-O4`: generators are lowered before the HBC pass at
  all of them but the first.
- [ ] `test/shermes/flow/integer-try.js` (test 5): a raw variable that is changed in the
  `try` before a call throws, and read in the `catch` and in the `finally`, next to an
  object that the GC moves in that call. The IR shows that the raw value is live at the
  `catch`. The same in a generator. Run with clang and gcc by hand; the test itself
  fails if the integers are plain C variables there, or are counted in `head.count`.
- [ ] `test/Optimizer/flow/integer-loops.js` (test 7) in SH, without a conversion or a
  number in the loop: `sum`, the loops of the spec's table, `s += c ? a : b`, an inlined
  function with two integer returns, `while (n)`, a loop with `Math.imul`, and a loop
  over a captured raw variable.
- [ ] A process that treats tiny doubles as zero: a unit test that sets the mode, or a
  native function in a `shermes` test; the result is the same.
- [ ] A random generator for test 9 in `scratch/intops`, extended from `gent.py`: typed
  programs with `i32`, `u32` and unions with them, in both modes, with an exact model of
  the results; `shermes -O` against `-O0` and `hermes`; 20,000 programs.
- [ ] `doc/TypedLanguage.md`: the two types, the operators, overflow, -0, unions, the
  option. dz `01a2b4a3` closed.
- [ ] An existing bug that the research found becomes a dz issue: the internal error for
  a store of an unrelated type in a function before the declaration
  (`let g = () => { y = "s"; }; let y = n + 1;`, confirmed on `d833f6e63c69`).

### Task 12: `ConvertToBits32`: which operations (section 4)

**Files:**
- Create: `lib/Optimizer/Scalar/ConvertToBits32.cpp`,
  `unittests/Optimizer/Scalar/ConvertToBits32Test.cpp`,
  `test/Optimizer/convert-to-bits32.js`, `test/shermes/convert-to-bits32.js`
- Modify: `include/hermes/Optimizer/PassManager/Passes.def`,
  `lib/Optimizer/PassManager/Pipeline.cpp` (between `:94` and `:95`),
  `include/hermes/AST/Context.h` (`OptimizationSettings`), `lib/CMakeLists.txt`,
  `unittests/Optimizer/CMakeLists.txt`, `tools/shermes/shermes.cpp`

**Interfaces:**

```cpp
/// What operations and conversions cost in a backend, for ConvertToBits32.
struct Bits32Costs {
  /// An operation on numbers or raw integers.
  unsigned operation = 1;
  /// A conversion between a raw integer and a number that is known to fit.
  unsigned exactConversion = 1;
  /// A conversion of any other number to a raw integer.
  unsigned checkedConversion = 3;
  /// The remainder of two numbers, with a literal divisor.
  unsigned numberModulo = 5;
  /// The additional cost of an operation or phi on raw integers in a function whose
  /// registers are in memory.
  unsigned memoryOperation = 1;
  /// Which webs to convert, for tests.
  enum class Webs : uint8_t { IfCheaper, All, None } webs = Webs::IfCheaper;
};
```

`OptimizationSettings` gets `OptValue<Bits32Costs> bits32Costs`, documented as "none:
the backend has no raw integers in registers, do not convert".
`runFullOptimizationPasses()` adds the pass only if it is set. `shermes` sets it;
`hermes` and `hermesc` do not. The option `-Xbits32-webs=cheaper|all|none` of
`shermes` is for tests.

- [ ] **Step 1: Candidates.** One pass over the reachable blocks in reverse post order
  collects the instructions with the right kind and operand types, in both forms of
  each operation (the list in section 4). For `+`, `-`, `*`, unary `-`, `++`, `--` it
  computes the bound, in the same order: operands that are no phis come first, and a
  phi has a bound only from its type, so one pass is enough. The bound is a
  `uint64_t`; `OptValue` none is "no bound"; the products and sums check for overflow
  before they compare with 2^53. An operation keeps its bound when step 2 removes it.
  A comparison is a candidate if at least one operand is a phi, bit operation or `%`
  that is one. Those do not depend on their users, and their type is an integer type,
  which that of an arithmetic operation never is. So this is final too, because its
  operands come before it.
- [ ] **Step 2: Removal to a fixed point** with a worklist: an arithmetic operation
  goes if a user is no candidate, or a candidate that needs its number (a comparison,
  `%`, a phi). Removing it can remove the arithmetic operations among its operands, and
  nothing else. A user in a block that is not reachable is no candidate.
- [ ] **Step 3: Tests** (test 2): each rule with one case just inside and one just
  outside, as unit tests on built IR, and as a pair of an IR test and a run-time test
  in JS. The run-time tests compare `-Xbits32-webs=all`, `none` and `-O0`, with values
  the compiler does not know (`'noinline'` parameters from an array). Exact limits from
  the spec: `(x * -4194304) | 0` at `x` = -2^31, the same `+ 1`, a product with 0 of a
  value without a bound, `%` with ±(2^32 - 1) and ±2^32, `1 / (-4 % 2)`,
  `-1 === 4294967295`, `-1 < 4294967295`, `int32|uint32` phis, `t` used as a number and
  in `(t + 1) | 0`, `|` with an object on the other side. The conversions themselves
  (test 4), with values from an array: 0, -0, NaN, infinities, fractions, ±2^31, 2^32,
  ±2^53, 1e300, and shift counts that are negative, fractional, 31, 32 and 33.
- [ ] **Step 4: Mutations** (test 10): each rule removed in turn.

### Task 13: Webs, costs and the rewrite (section 4)

- [ ] **Step 1: Webs.** Union-find over the candidates, joined along operand edges.
- [ ] **Step 2: Where the conversions are.** One function computes this for each web,
  before anything is changed, and both the costs and the rewrite use its list. So the
  count cannot differ from the result.
  - The uses of a number that comes into the web are the operations, in their block, and
    the phis, at the end of the predecessor. They are sorted by the number, then by the
    position of the block in a preorder walk of the dominator tree
    (`updateDFSNumbers()`), then by the position in the block, the end of it last.
  - In that order, a use gets the last conversion of the same number if its block
    dominates the use, or is the same block. Otherwise it gets a new one directly
    before it. Looking at the last one is enough, because blocks that a block dominates
    follow it directly in that order.
  - A predecessor of a phi that is not reachable is not in the tree. The new phi gets
    the literal 0 from it.
  - Webs do not share conversions; CSE runs after the pass.
- [ ] **Step 3: Costs.** The two sums of section 4 for each web, with 64-bit counters.
  Weight 8 for a block in a loop. A conversion of a value from outside of the loop has
  weight 1 if the loop has a preheader and the definition dominates its end. This is an
  estimate of what `CodeMotion` does (`lib/Optimizer/Scalar/CodeMotion.cpp:124`), and
  only changes what is converted, not whether it is right.
- [ ] **Step 4: The rewrite.** The conversions of the list, and raw phis without inputs;
  then the operations in reverse post order; then the inputs of the phis. A member with
  users outside of the web is converted back once, after it or after the last phi of the
  block, by the type of that member: `x >>> 0` and `(x >>> 0) | 0` share their bits and
  need two conversions. A comparison gives a boolean and needs none: its users get the
  new one. Then every member of the old web has only users that are members too, which
  is asserted. Phis can use each other, so the operands of all members are cleared
  before the first one is erased.
- [ ] **Step 5: Tests:** webs on both sides of the cost limit with and without a loop;
  two phis that depend on each other, erased with ASan; a number that is used at the end
  of a block for a phi and before in it; one that is used in a dominating block only for
  a phi; a phi with a predecessor that is not reachable; a comparison whose users are
  branches; a value from outside of a loop with and without a preheader; a member used
  as a number in two places (one conversion); `x >>> 0` and `(x >>> 0) | 0` both used as
  numbers (two); a web in a function with `try` (test 5) and in a generator, where a
  value is carried over a `yield` as a number.
- [ ] **Step 6: The four loops** of the spec's table as IR tests (no conversion in the
  loop) and as run-time tests with their results.

### Task 14: Verification and measurement of the pass

- [ ] Random integer programs (test 9), untyped and typed, `webs` = cheaper, all and
  none, against `-O0` and `hermes`: at least 20,000, in a build with asserts.
- [ ] Every test of `test/hermes` and `test/shermes` that `shermes` can run, with
  `-Xbits32-webs=all`.
- [ ] Measurements of Task 0 again (test 11): the loops, also in a `try` and a
  generator, octane, the raytracer; instructions, code size, compile time. No program
  executes more than 0.5% more instructions than before. Tune the costs with them, and
  write the result into the commit message.
- [ ] `check-hermes` in both configurations, `:lit` and `:HermesUnitTests` on x86-64 and
  arm64, `HermesUnitTestsApple`.

## Appendix A: Where the verifier allows `bits32`

Everything that is not listed here rejects it.

| | Instructions |
|---|---|
| Operands, plain or in a union | phi, `MovInst`, `ImplicitMovInst`, `LIRLoadConstInst`, `LoadFrameInst`, `StoreFrameInst`, `LoadStackInst`, `StoreStackInst`, `CheckedTypeCastInst`, `ThrowIfInst`, `UnionNarrowTrustedInst`, `TypeOfInst`, `TypeOfIsInst`, `SBitsToNumberInst`, `UBitsToNumberInst` |
| The same, if the type of the other operand is a subset of `null\|undefined` | `==`, `!=`, `===`, `!==` |
| Operands, plain only | `BitsBinaryInst`, `BitsCompareInst`, `LIRBitsToUnionInst`, the index of `FastArrayLoadInst` and `FastArrayStoreInst` (not the array and the element) |
| Results | phi, `MovInst`, `ImplicitMovInst`, `LIRLoadConstInst`, `AllocStackInst`, `LoadFrameInst`, `LoadStackInst`, `CheckedTypeCastInst`, `ThrowIfInst`, `UnionNarrowTrustedInst`, `NumberToBitsInst`, `BitsBinaryInst`, `LIRBitsToUnionInst` |

`LIRDeadValueInst` is not listed: only a pass that no pipeline uses creates it.

`updateEntry()`, `removeEntry()` and `addEntry()` of a phi recompute the union of its
inputs. A phi that changes from numbers to bits one entry at a time would build
`number|bits32`, which asserts: use `setOperand()` for all of them and then `setType()`,
or a new phi.

## Appendix B: What SH prints for `bits32`

| Function in `lib/BCGen/SH/SH.cpp` | Line | Plain `bits32` | Union |
|---|---|---|---|
| `generateRegister`, `generateRegisterPtr` | 665, 696 | `b<N>` or `locals.b<N>`; no pointer to it | as today |
| The three conversions | new | the table in section 5; if there is nothing to convert, the same as `UnionNarrowTrustedInst` | a test of the tag before it |
| `generateValue` | 702 | `<N>u` for the literal | none |
| `LoadFrameInst`, `StoreFrameInst` | 943, 1711 | lower half; extended, `_np_` store | as today |
| `UnionNarrowTrustedInst` | 2399 | converts between the classes | as today |
| `CheckedTypeCastInst` (`_typeCastHelper`) | 2476, 2524 | the same, after the test of the tag | `_sh_ljs_is_double` for the integer |
| `TypeOfInst` | 845 | the string `"number"` | as today |
| `TypeOfIsInst` | 852 | the operand is extended | as today |
| `==`, `!=`, `===`, `!==` with `null` or `undefined` | 1112, 1128 | constant | as today |
| `FastArrayLoadInst`, `FastArrayStoreInst` | 2590, 2600 | the `_u32` helpers | not allowed |
| `MovInst`, `LoadStackInst`, `LIRLoadConstInst` | 832, 825, 950 | as today | as today |
