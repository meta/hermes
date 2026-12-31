# Raw integers in HBC and the JIT, step 1: declared `i32` and `u32`

Date: 2026-12-29. Status: approved by the owner on 2026-12-30, and implemented. Line numbers
are at 239e7df21984, paths relative to `xplat/static_h`. This is item 5 of "What comes next" in
`doc/superpowers/specs/2026-12-26-ir-integer-ops-design.md` ("the integer design").

## Problem

IRGen computes with `bits32` for every declared `i32` and `u32`. SH keeps that. HBC turns
it back into numbers in the first pass of its lowering
(`lib/BCGen/HBC/LoweringPipelines.cpp:35`), so an addition becomes `AddN` and `ToInt32`,
and declaring an integer makes most code slower than `number`.

A prototype of this design, with typed programs at `-O` (ns per iteration):

| Interpreter | `number` | `i32` today | `i32` raw |
|---|---|---|---|
| empty loop | 4.2 | 14.4 | 3.1 |
| `h = (h ^ i) & 1023` | 15.2 | 15.0 | 5.1 |
| `s += a[i]`, typed array | 5.9 | 15.5 | 5.8 |
| field `p.x = p.x + p.y` | 5.1 | 15.2 | 11.3 |
| `fib(33)`, whole run | 215 ms | 260-275 ms | 317-324 ms |

| x86-64 JIT | `number` | `i32` today | `i32` raw |
|---|---|---|---|
| empty loop | 3.0 | 8.5 | 0.5 |
| `h = (h ^ i) & 1023` | 12.1 | 11.2 | 1.0 |
| `s += a[i]`, typed array | 3.7 | 7.8 | 3.0 |
| field | 3.0 | 8.5 | 6.4 |
| `fib(33)`, whole run | 88 ms | 111-114 ms | 118 ms |

One x86-64 container (EPYC 9D64), best of 5 to 7 runs. The programs are at the end, with the
results of the final version, also for arm64.

Locals and arrays gain. Fields gain over today, but stay slower than `number`: the optimizer
keeps this one in a register, so what is left are the conversions. Calls lose; see "Costs".

## Scope

In: raw integers that IRGen creates for declared types, in the interpreter and both JITs.

Out, for later steps: `GetByVal` and `PutByVal` with an integer key (step 2), inferred
integers and loop counters in untyped code (step 3), raw arguments, results and fields.

## Design

### 1. Representation

A frame register holds a raw integer as 64 bits: the 32 bits, extended with zeros. This is
what the integer design already uses for captured variables and unions. The bits are those
of a tiny double, so the GC ignores them, and the tag says "number".

**Invariant:** the upper 32 bits are always zero. Every opcode that writes a raw integer
guarantees it, and every reader may rely on it. A value that is extended with its sign
instead can look like a pointer. Assertions check this in the interpreter (in
`HermesValue::getNativeUInt32()`) and in the code of the JIT (`TypePred::IsBits32`, with
`-Xjit-emit-type-asserts`), because the tag of a number does not say it.

The register allocator needs no change. `bits32` is no number and no pointer, so it gets
the class `NonPtr` (`lib/BCGen/RegAlloc.cpp:58-73`). On arm64 the JIT already prefers
general registers for that class. In a function with a `try`, everything is `Other` and
lives in the frame, which works for raw integers too.

### 2. When integers are raw

One decision for the whole module, in `lowerModuleIR()`. Integers are raw if all of these
hold, and otherwise numbers, exactly as today:

- **Optimization is on.**
- **There is no full debug info** (`DebugInfoSetting::ALL`). The debugger shows and assigns
  captured variables as JS values and does not know their types. Without that setting there
  is no scoping information, so it can do neither, nor evaluate code in a scope.
- **Overflow is not checked** (`checkIntegerOverflow`). A check compares with the exact
  result on numbers, so a raw operation needs extra conversions. In the interpreter that
  was faster for loops (7.8 against 11.7) and slower for fields and calls. The JIT would gain in
  most cases.

It has to be one decision per module, because functions share captured variables. No code
that is compiled later can see them: `eval` in JS is never local, the debugger's `eval` in a
frame needs full debug info, and `-lazy` is an error with `-typed`.

Keeping both forms also gives us a reference to test against.

### 3. Opcodes

27 new ones. That leaves 31 of the 256 opcodes of one byte, since the cleanup in
`2026-12-30-hbc-opcode-cleanup-design.md`, and step 2 needs 3. `32` means raw bits, `I32` bits
read as signed, `U32` as unsigned.

| Opcodes | Operands | Meaning |
|---|---|---|
| `Add32`, `Sub32`, `Mul32`, `And32`, `Or32`, `Xor32` | Reg8 x3 | modulo 2^32 |
| `Shl32`, `ShrI32`, `ShrU32` | Reg8 x3 | the count is taken modulo 32 |
| `ToBits32` | Reg8 x2 | `ToInt32` of a number, 0 for any other value |
| `I32ToN`, `U32ToN` | Reg8 x2 | the number |
| `LoadConstBits32` | Reg8, Imm32 | the operand is signed, as in the IR dump, but the result is not extended with its sign; 0 uses `LoadConstZero`, which has the same bits |
| `JLessI32`, `JNotLessI32`, `JLessU32`, `JNotLessU32`, `JEqual32`, `JNotEqual32`, and `Long` forms | Addr, Reg8 x2 | branches |
| `FastArrayLoad32`, `FastArrayStore32` | Reg8 x3 | the index is unsigned, so a negative one is out of range |

None of them can throw or allocate, except the two array ones. They behave like today's, only
the index is raw: both can throw a RangeError, and the store can allocate where heap values are
boxed.

- **`ToBits32` accepts everything**, because the conversion is pure: the optimizer can move it
  to a place where a variable is still `undefined`. SH allows that too
  (`include/hermes/VM/static_h.h`, `_sh_is_exact_or_undefined()`). Every value that is not a
  number is a NaN as a double, so 0 costs nothing. No other instruction can get such a value: a
  narrowing cannot be hoisted above the check that it relies on, and for a missing `bits32` the
  optimizer uses 0.
- **`<=` and `>`** swap the operands or negate the branch. Integers have no NaN, so that is
  exact.
- **Equality needs its own branches.** `JStrictEqual` compares doubles
  (`include/hermes/VM/Operations.h:264`). In a process that treats tiny doubles as zero, all
  raw integers would be equal.
- **The array opcodes are here and not in step 2.** Only typed code can reach them, and the
  IR already gives them raw indexes. Without them each access needs a conversion, and an
  `i32` index is slower than a `number` one (6.9 against 5.9).

These have no opcode and are lowered to what exists:

| Operation | Lowering |
|---|---|
| a comparison whose result is a value | convert both sides, compare numbers |
| `UMod` | convert, `Mod`, and convert back only for users that need the raw result |
| conversion of a union, such as `?u32`, in either direction | a branch on the tag, and the conversion in one of the blocks |
| a conversion whose operand has nothing to convert | its operand |

### 4. Compiler

- **A new pass `LegalizeBits32`** does the lowerings of the second table if integers are raw.
  It runs after `LowerGeneratorFunction`, as in SH, because that one can turn a condition into
  a value that is stored. `LowerBits32` stays unchanged for the other case. It also removes
  conversions of phis; see "Results".
- **A comparison with a branch and other users** is split: the branches keep the raw one, and
  all other users get one on numbers. So `ISel` never sees a raw comparison: `LowerCondBranch`
  makes it a part of each branch, and DCE removes one that had several.
- **`LowerCondBranch`** also fuses a `BitsCompareInst` with its branch. That needs a
  terminator `HBCBitsCompareBranchInst` with one kind for each kind of comparison. 225 of the 256 values of
  `ValueKind` are in use, so there is room.
- **`ISel`** emits the opcodes. Its fatal errors for raw instructions stay for those without
  one.
- **`irTypeToTypeOfIsTypes()`** (`lib/BCGen/HBC/Passes/PeepholeLowering.cpp:20`) must count
  `bits32` as a number. Otherwise every cast from `?i32` to `i32` throws. The prototype hit
  this.
- **The verifier** must accept raw integers and unions with them in what the lowering makes of
  instructions that take them today: `HBCCmpBrTypeOfIsInst`, `HBCCompareBranchInst` for an
  equality with `null` or `undefined`, `LIRSpillMovInst`, and the call of the builtin
  `checkedTypeCast`, which only looks at the tag and returns its argument. No other call may
  get one.
- **`RecreateCheapValues`** handles a raw 0 like the number 0, which is the same instruction.

### 5. JIT

Both backends get all 27 opcodes. The arithmetic and the branches use general registers and
have no slow path, so there is no call for which registers must be saved. Only a shift on
x86-64 needs a certain register, for its count.

- **Type of the result:** `FRType::Number`, not `OtherNonPtr`. The bits are a valid double,
  and the type checks and `-Xjit-emit-type-asserts` go by the tag.
- **`ToBits32`** truncates to 64 bits and takes the low half. Only a number from 2^63 on, an
  infinity, and on x86-64 a NaN need more. A few instructions out of line do that, without a
  call, so all registers keep their values on both paths. The register of the result is
  allocated before the branch.
- **`FastArrayLoad32`** shares the code of `FastArrayLoad`: inline with 64-bit heap values, with
  the same `isInTry()` sync, and else a call, to `_sh_fastarray_load_u32()`.
- **`FastArrayStore32`** stays a call, to `_sh_fastarray_store_u32()`. Both functions exist.
- **x86-64** has only three callee-saved registers for variables, and numbers get them first
  (`lib/VM/JIT/x86-64/JitEmitter.cpp:150-178`). Raw integers would gain more from them. This
  step does not change that.

`BYTECODE_VERSION` stays, because it is only raised for a release. As with every new opcode in
between, `Imul` for example, the numbers of others change, and the version does not tell. So
bytecode only runs on a VM built from the same revision.

## Costs

- **Calls.** Arguments and results are JS numbers, so `fib` converts its parameter, both
  arguments and both results. It is about 20% slower than `i32` today in the interpreter and
  about 5% in the JIT. The fix is raw arguments and results for direct calls, item 2 of "What
  comes next" in the integer design. A rule that keeps some webs on numbers would only hide it.
- **Fields.** Each access converts, for the same reason.
- **Without `-O`**, `i32` stays as slow as today.
- **Debugging tools.** A heap snapshot can show a captured raw integer as a tiny number, as with
  SH today.
- **Untyped code** gets the same instructions, some with another number. The interpreter
  function gets bigger, and the table of its cases another order, which could
  move code that has nothing to do with this; see test 9.

## Tests

The prototype gives the same output as today in 224 runs of the existing typed integer
tests, in the interpreter and in the x86-64 JIT with type asserts.

1. Unit tests of the opcodes with hand-made bytecode, in the interpreter and in both JITs, with
   64-bit, 32-bit and boxed heap values. They compare all 64 bits of a result, for integers at
   the ends of the ranges, all ways in which the registers of an instruction can be the same,
   operands in the frame, in temporaries and in global registers, and both forms of a jump.
   For `ToBits32`: numbers of every magnitude and all other kinds of values, with integers and
   doubles that are live in temporaries. For the array instructions: a handler in the same
   function reads a raw integer that was only in a temporary, and the old value of the result,
   and a store that allocates moves the storage of the array.
   Each instruction is broken in each implementation, and a test must fail.
2. The existing tests in `test/hermes/flow/integer-*.js` cover both forms through `-O` and
   `-O0`. The same programs run in the JIT from files in `test/jit`, with
   `-Xjit-crash-on-error` and `-Xjit-emit-type-asserts`, and all of them once with
   `-verify-ir`. A test of the emitted code for each backend, like
   `test/jit/x86-64/imul-emitted.js`, shows that the functions really are compiled.
3. A bytecode test for the loops of the tables: the arithmetic, the branch and the index are
   raw, and only the elements of the array and the fields are converted. Fails before the
   change.
4. No raw opcode with `-O -Xcheck-integer-overflow=1`, and with full debug info. The command
   line does not allow the latter together with `-O`, and neither does the verifier, so that is
   a unit test without it. Each fails if its condition is removed.
5. Casts from unions. Verified: without the change to `irTypeToTypeOfIsTypes()`,
   `integer-unions.js` and `integer-late-variables.js` fail.
6. `===` in a branch must not compare doubles: in a process that treats tiny doubles as zero, all
   raw integers would be equal. The bytecode test shows that it becomes `JEqual32`.
7. An exception in a `try` with raw integers that are live at the catch. A generator that computes a comparison, yields,
   and then branches on it. A comparison that is used as a branch and as a value. Raw constants
   in a phi. A function with more than 256 registers.
8. The random typed programs of the integer design, against their exact model: raw and
   numbers, interpreter and both JITs.
9. Performance on Release builds: the tables above, also on arm64. Octane and callgrind counts
   of untyped code must not get worse than the parent.

## Commits

1. The opcodes: interpreter, disassembler and both JITs, with test 1. Nothing emits them yet.
2. The compiler: `LegalizeBits32`, the terminator, `ISel` and the module-wide decision, with
   the lit tests.

## Approaches considered

- **A 32-bit integer tag, like V8's Smi.** Every number operation would have to know a second
  form. Here only typed code sees raw integers, and the compiler knows where they are.
- **Integer opcodes on numbers**, such as an `AddI32` that takes and returns doubles. One
  dispatch instead of two, but every operation still converts its operands and its result.
- **Raw with overflow checks too.** Mixed results in the interpreter, and the debugger case
  would still need the other form. Can be added later, with opcodes that check.
- **Signed branches only**, with the top bit of both sides flipped for an unsigned comparison.
  Saves four opcodes, but a `u32` loop takes 3.9 instead of 3.1 ns in the interpreter.

## Decisions of the owner

1. Calls may get slower until raw arguments and results exist.
2. The two array opcodes are in step 1.
3. The four unsigned branches are in step 1 too, because there is space. That makes 30 opcodes
   for steps 1 and 2.

## Results

The final version, in ns per iteration, `fib(33)` in ms. In each cell: `number`, `i32` before,
`i32` now.

| | x86-64 interpreter | x86-64 JIT | arm64 interpreter | arm64 JIT |
|---|---|---|---|---|
| `loop` | 4.2 / 14.3 / 3.1 | 3.0 / 8.5 / 0.6 | 2.9 / 5.1 / 1.5 | 0.5 / 4.4 / 0.2 |
| `hash` | 15.2 / 15.0 / 5.3 | 12.1 / 12.4 / 1.0 | 8.8 / 9.1 / 2.2 | 7.7 / 7.7 / 0.4 |
| `arraySum` | 5.8 / 15.3 / 5.3 | 3.7 / 8.0 / 3.0 | 2.5 / 7.8 / 2.4 | 0.6 / 4.5 / 0.5 |
| `captured` | 6.7 / 20.0 / 6.4 | 3.0 / 8.5 / 1.4 | 4.2 / 9.1 / 2.8 | 3.4 / 6.8 / 1.3 |
| `field` | 12.4 / 15.3 / 4.6 | 3.0 / 8.5 / 0.7 | 1.7 / 6.2 / 1.7 | 0.5 / 4.5 / 0.2 |
| `keptField` | 8.0 / 17.6 / 14.1 | 3.0 / 8.5 / 6.4 | 5.0 / 9.3 / 9.4 | 3.4 / 6.7 / 6.6 |
| `fib` | 213 / 253 / 287 | 90 / 111 / 113 | 90 / 116 / 145 | 54 / 72 / 68 |
| `fibCasts` | 209 / 253 / 286 | 90 / 112 / 113 | 89 / 116 / 145 | 54 / 72 / 69 |

EPYC 9D64 and Apple M4 Max, best of 3 runs. 32-bit heap values give the same on x86-64. Loops this
small depend on where the compiler puts the code: some of these numbers change by a factor of two
from one program to another, like `field` with `number`, which took 4.6 in another one.

`keptField` and `fib` stay slower than `number`, because a field, an argument and a result are
numbers. Two optimizations keep other conversions out:
- `InstSimplify` runs once more at the end if the program declares integers, and always in SH,
  which also infers them. Only then are the fields of a removed object phis, which can be raw.
  This took `field` from 11.3 to 4.6 in the interpreter, and from 6.4 to 0.7 in the JIT.
- `LegalizeBits32` makes a raw phi one of numbers if it is only needed as a number, and all but
  one of its inputs are known as numbers. So `n < 2 ? n : ...` returns the parameter itself. This
  took `fib` from 311 to 287 in the interpreter. A conversion is only added if the number is needed
  in the same block, because `CodeMotion` could have moved the old one out of a loop.

Untyped code has the same bytecode: 903 programs, among them Octane, were compared.

22,000 random typed programs of the integer design give the output that their exact model computes,
raw and as numbers, in the interpreter and in both JITs. The only exception passes a wrong value
through `any` to a constant of a literal type, and gives the same result as before.

## The programs of the tables

With `number` instead of `i32` for the first column:

    hermes -typed -O -Xcheck-integer-overflow=0 [-Xjit=force] program.js

```js
'use strict';
(function(){
class P {
  x: i32; y: i32;
  constructor(x: i32, y: i32) { this.x = x; this.y = y; }
}
const a: number[] = [];
for (let i = 0; i < 1000; ++i) a.push(i);
let cap: i32 = 0;
function bump(): void { cap = cap + 1; }
// Without this, the optimizer keeps the variable in a register.
globalThis.keep = bump;

function loop(n: i32): i32 {
  let i: i32 = 0;
  for (; i < n; ++i) {}
  return i;
}
function hash(n: i32): i32 {
  let h: i32 = 0;
  for (let i: i32 = 0; i < n; ++i) h = (h ^ i) & 1023;
  return h;
}
function arraySum(n: i32): number {
  let s = 0;
  const m: i32 = 1000;
  for (let k: i32 = 0; k < n; k += 1000)
    for (let i: i32 = 0; i < m; ++i) s += a[i];
  return s;
}
function captured(n: i32): i32 {
  cap = 0;
  for (let i: i32 = 0; i < n; ++i) bump();
  return cap;
}
const kept = new P(0, 1);
globalThis.kept = kept;
// The same as in the next function, with an object that the optimizer cannot remove.
function keptField(n: i32): i32 {
  const p = kept;
  for (let i: i32 = 0; i < n; ++i) p.x = p.x + p.y;
  return p.x;
}
function field(n: i32): i32 {
  const p = new P(0, 1);
  for (let i: i32 = 0; i < n; ++i) p.x = p.x + p.y;
  return p.x;
}
function fib(n: i32): i32 { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
// The same with a parameter and a result that stay numbers.
function fibCasts(m: number): number {
  const n = (m: i32);
  return n < 2 ? n : (fibCasts(n - 1): i32) + (fibCasts(n - 2): i32);
}

function time(name: string, n: number, f: any): void {
  let best = 1e9;
  for (let r = 0; r < 7; ++r) {
    const start: number = (Date.now(): any);
    f(n);
    const ms: number = (Date.now(): any) - start;
    if (ms < best) best = ms;
  }
  print(name, best * 1e6 / n, 'ns per iteration,', best, 'ms');
}
time('loop', 1e7, loop);
time('hash', 1e7, hash);
time('arraySum', 1e7, arraySum);
time('captured', 1e7, captured);
time('field', 1e7, field);
time('keptField', 1e7, keptField);
time('fib', 33, fib);
time('fibCasts', 33, fibCasts);
})();
```
