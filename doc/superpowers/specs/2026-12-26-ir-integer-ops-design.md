# Integers in the IR: inferred, declared and unboxed

Second step of Phase 6 of the IR type system
(`doc/plans/ir-type/ir-type-system-v2-design.md:643-648`). The first step gave the IR
the types `int32`, `uint32` and `uint31`
(`doc/superpowers/specs/2026-12-23-ir-integer-types-design.md`). This one also builds on
`doc/superpowers/specs/2026-12-26-typed-variables-design.md`, which gives typed
variables their type in the IR. Line numbers are at D141267706; all paths are relative
to `xplat/static_h`.

Decisions of the owner (2026-12-26 and 2026-12-28):
- The integer operations are in the IR and not only in the SH backend, because HBC
  and the JIT are the long-term target.
- Integers can be inferred, or declared with the type `i32` of the
  [2023 proposal](https://fb.workplace.com/groups/271129191743522/permalink/497650582424714/).
  One design covers both.
- There is also a type `u32`, for `x >>> 0` and other unsigned integers.
- A raw integer goes into a union as it is, for example into one with a string.
- A declared integer is a raw one from the start. The programmer has decided, so there
  is nothing to infer or to weigh up.
- Converting inferred integers to raw ones is an optional optimization, with a cost
  rule.

## Problem

SH computes `x ^ y` for two `int32` values like this
(`include/hermes/VM/static_h.h:1341-1353`, called at
`lib/BCGen/SH/SH.cpp:1247`): convert both doubles to integers, check both
conversions by converting back, XOR, convert the result to a double. A slow
path for BigInt and objects stays in the code, and because it takes the
addresses of the operands, the C compiler keeps them in memory.

The C compiler cannot clean this up. The conversions are CPU intrinsics or
inline assembly (`include/hermes/Support/sh_tryfast_fp_cvt.h:482-524`,
`:621-629`), so that they are defined for every input, and it cannot see
through those. With plain C casts it does simplify straight-line code, but a
variable that changes in a loop stays a double.

Time for 50 million iterations, against the same loops written by hand in C
with `uint32_t` (x86-64, `-O3 -fno-vectorize`; clang can unroll and simplify the
integer loops):

| Loop body | SH today | Integers |
|---|---|---|
| `x ^= x << 13; x ^= x >>> 17; x ^= x << 5` | 3172 ms | 101 ms |
| `h = Math.imul(h ^ i, 16777619)`, `i` a double | 840 ms | 70 ms |
| `h = (h * 31 + i) \| 0`, `i` an `int32` | 342 ms | 11 ms |
| `s = (s + (i >>> 0) % 7) \| 0` | 463 ms | 45 ms |

The same functions without type annotations take the same time or more, so
this is not only about typed code.

## Goals

- The IR can hold a 32-bit integer that is not a JS number, and compute with it.
  Nothing in that depends on SH.
- A declared `i32` or `u32` is such an integer in all compiled code, at every
  optimization level and in every backend.
- Inferred integers become raw where that saves conversions, in loops too.
- Without `i32` or `u32` in the source, no result changes. None of the octane programs
  and the typed raytracer executes more instructions than before, beyond the noise of
  0.5%.

## Non-goals

- Range analysis. In `for (let i = 0; i < n; ++i)`, `i` stays a double unless it is
  declared as an integer.
- Raw integers in places that untyped code can see: arguments and results of functions,
  fields, and array elements. They hold JS numbers, also if they are declared `i32` or
  `u32`.
- Integer opcodes in HBC and the JIT.
- Integer types of other sizes, and functions for integer division.

## Overview

These have similar names:

| Name | Where | What it is |
|---|---|---|
| `i32` | source, a Flow type | the programmer declares an integer in [-2^31, 2^31 - 1] |
| `u32` | source, a Flow type | the same for [0, 2^32 - 1] |
| `bits32` | IR | 32 raw bits, not a JS value |
| `int32`, `uint32` | IR | a JS number that is known to be an integer in the range of `i32` or `u32`, stored as a double |

And two ways to a raw integer:

| | Declared | Inferred |
|---|---|---|
| Who knows it | the programmer | TypeInference: the result of `x \| 0` is an `int32` |
| Where it becomes `bits32` | in IRGen, always | in one optional pass, if that is cheaper |
| Instructions after that | `BAddInst`, ... | the same |

For example:

    function sum(n: i32): i32 {
      let s: i32 = 0;
      for (let i: i32 = 0; i < n; ++i) s += i;
      return s;
    }

The loop has no JS number in it. `n` and the result are numbers, because any code can
call `sum`:

    %1 = LoadParamInst (:int32) %n: int32
    %2 = NumberToBitsInst (:bits32) %1: int32
    ...
    %4 = PhiInst (:bits32) 0: bits32, %BB0, %7: bits32, %BB2       // s
    %5 = PhiInst (:bits32) 0: bits32, %BB0, %8: bits32, %BB2       // i
    %6 = SLessInst (:boolean) %5: bits32, %2: bits32
    ...
    %7 = BAddInst (:bits32) %4: bits32, %5: bits32
    %8 = BAddInst (:bits32) %5: bits32, 1: bits32
    ...
    %9 = SBitsToNumberInst (:int32) %4: bits32
         ReturnInst %9: int32

In SH the loop is `b0 = b0 + b1; b1 = b1 + 1u;`. With `u32` for all three, only the
comparison and the conversions differ: `ULessInst` and `UBitsToNumberInst`.

## Design

### 1. Simplify conversions of numbers

`InstSimplify` replaces `AsInt32Inst` by its operand if the type of the operand
is a subset of `int32`, and `AsUint32Inst` likewise for `uint32`. For such a
value both return the operand itself: the types contain no -0, no fractions and
nothing out of range.

This is the first code that relies on an integer type, so the type must hold for the
value wherever it is used. The first step established that: an integer type comes from
an operation and its operands. A cast never adds one, and a narrowing can only repeat
one that was proved for the same value ("What the types mean" in the design of the first
step). A check of every value at run time found no exception. It is repeated in a build
that keeps the conversions that `InstSimplify` would remove, and checks their operands.
Declared integers (section 6) add one more source: parameters, results, fields and
elements that have the type because it was declared.

Both instructions claim that they can run arbitrary JS, whatever their operand is
(`include/hermes/IR/Instrs.h:382-384`). If the operand has the type `number` or a
subset of it, they are pure and idempotent, as `ImulInst` already says
(`:3343-3352`). For every other operand nothing changes: a conversion of an
object, a symbol or a BigInt stays, even if its result is not used.

This helps every backend, HBC included, and does not need the rest.

### 2. The type `bits32`

The kind exists (`include/hermes/IR/TypeContext.h:50`), but nothing can produce
it. Add `Type::createBits32()`.

A `bits32` value is 32 bits. It is not a JS value, and it has no sign: an
instruction that needs one says so. It is not a pointer (`isNonPtr()`).

Constants are a new literal, `LiteralBits32`. A `LiteralNumber` cannot be used:
its type is a set of numbers, and phis, the verifier and the register allocators
go by the type.

Variables can be `bits32`, captured ones too, because only code that was compiled with
their type accesses them. The slot of a captured variable is 64 bits in all
configurations. A raw integer in it is extended with zeros, which looks like a tiny
double to the GC, so it ignores it.

A `bits32` can be part of a union, like `bits32|string` or `bits32|undefined`. The value
then has 64 bits: a raw integer is extended with zeros, and the other values are as
always. The tag of a raw integer is that of a double, so a value of such a union is an
integer if the tag says "number" (`_sh_ljs_is_double()`, which compares the bits,
`include/hermes/VM/sh_legacy_value.h:315`). So `bits32` can be in a union with
everything except a number: a small integer and a tiny double have the same bits. `any`
contains the numbers, so it cannot contain `bits32` either. Nor can it be in one with
`uninit` or `empty`, which nothing needs, because an integer always has a value.
`TypeContext` asserts all of this.

A typed variable has the type of its declaration, and one of type `i32` or `u32` starts
as 0, like one of type `number`. So it always has a value.

### 3. Instructions

All of these are pure and idempotent, so CSE, CodeMotion and DCE work on them.

| Instruction | Operands | Result | Meaning |
|---|---|---|---|
| `NumberToBitsInst` | a number, or a union with one | `bits32`, or that union with it | JS `ToInt32` |
| `SBitsToNumberInst` | `bits32`, or a union with it | `int32`, or that union with it | the number, read as signed |
| `UBitsToNumberInst` | `bits32`, or a union with it | `uint32`, or that union with it | the number, read as unsigned |
| `BAddInst`, `BSubInst`, `BMulInst` | two `bits32` | `bits32` | modulo 2^32 |
| `BAndInst`, `BOrInst`, `BXorInst` | two `bits32` | `bits32` | |
| `BShlInst`, `SShrInst`, `UShrInst` | two `bits32` | `bits32` | the count is taken modulo 32 |
| `UModInst` | `bits32` and a nonzero `LiteralBits32` | `bits32` | the divisor stays a literal in all stages of lowering |
| `BEqInst`, `BNeqInst` | two `bits32` | `boolean` | |
| `SLessInst`, `SLessEqInst`, `ULessInst`, `ULessEqInst` | two `bits32` | `boolean` | |

The three conversions leave the other values of a union as they are: `UBitsToNumber` of
a `bits32|string` gives a `uint32|string`. If TypeInference finds that no number or
integer is left in the operand, the conversion does nothing. If its type then has
nothing in common with that of its operand, it is in code that is never reached, and
keeps its type like a cast that always fails. All other operations need a plain
`bits32`.

The prefix says what the operands are: `F` numbers, `B` bits, and `S` or `U` bits
that are read as signed or unsigned, where that matters. The width is in the type
and not in the name, as in LLVM: with a type `bits64`, `BAddInst` would be a 64-bit
addition too. Both operands have the same type, and so has the result, except for
comparisons and conversions.

The operations with two operands form the class `BitsBinaryInst`, the comparisons
`BitsCompareInst`. `>` and `>=` swap their operands. A conversion to a number can
have a narrower result type, but only that of the JS value that it replaces, for
example `uint31` for `x % 10`.

These can have the type `bits32`, or a union with it, too: phis, moves and constant
loads, and variables and stack locations with their loads and stores. A value that goes
into one of them must fit its type, so a plain `bits32` can go into a union. The index
of `FastArrayLoadInst` and `FastArrayStoreInst` can be a plain `bits32`.

For a union, and for the `bits32` that TypeInference can find to be left of one, there
are also the instructions that only look at the tag: `CheckedTypeCastInst` and
`UnionNarrowTrustedInst`, which make a `bits32` or a string of a `bits32|string`, but
never a number, because that has the same tag, `TypeOfInst` and `TypeOfIsInst`, for
which a raw integer is a number, and comparisons with a value whose type is `null` or
`undefined`. No other JS operation takes such a union, also where the result would be
right today: `===` and a branch would compare the raw integers as doubles, and in a
process that treats tiny doubles as zero (`-ffast-math` turns that on), all of them are
equal.

The verifier enforces this. It rejects `bits32` and unions with it everywhere else: as
an operand of a call, as a value that is stored in an object or returned, and as the
type of a parameter or a result. So a raw integer cannot reach code that expects a JS
value. A cast or narrowing never turns a number into bits or the reverse, but one to
`bits32` can have an operand without any, like `null`: that is what is left of a cast
that always fails. The rules hold in all modes of the verifier
(`include/hermes/IR/IRVerifier.h:20`). The tests of this feature run it after every
pass, and SH runs it at the end of lowering, as today (`lib/BCGen/SH/SH.cpp:3191`).
After that, SH asserts for each value that it prints that the class of its register fits
its type.

InstSimplify folds the new instructions:
- operations and comparisons of literals;
- `NumberToBits` of `SBitsToNumber` or `UBitsToNumber`: the bits. `IRBuilder` does this
  too, so that IRGen can convert freely;
- `SBitsToNumber` of `NumberToBits` of an `int32`, and `UBitsToNumber` of
  `NumberToBits` of a `uint32`: the number;
- `(x + c1) + c2` to `x + (c1 + c2)`, the same for `*`, `&`, `|` and `^`, and
  operations with 0, 1 and -1 that do nothing;
- operations on numbers that came from bits: a bit operation or an `ImulInst` whose
  operands are all literals or conversions from bits, at least one, becomes the raw
  operation and one conversion of its result; the same for comparisons, if the
  conversions have the same sign; and a phi whose inputs are all `SBitsToNumber`, at
  least one, literals or values that are no numbers, which becomes a raw phi with the
  same conversion after it, and the same for `UBitsToNumber`. That is not for a phi that
  can be `empty` or `uninit`. For comparisons and phis, the literal numbers must be
  integers in the range of the type, and not -0. These come up after inlining, and for
  `Math.imul`;
- a branch on a number that came from a plain `bits32`, which becomes one on `BNeq` with
  0;
- casts, checks and tests of the tag of a union that came from bits, which are done
  before the conversion. A cast of `UBitsToNumber(x)` to `number` becomes
  `UBitsToNumber` of the cast of `x` to `bits32`;
- a comparison of a value of an integer type with itself, which is what is left of the
  check in a cast that cannot fail.

`ValueKind` has 8 bits, and all 256 values are in use (`include/hermes/IR/IR.h:190`).
More than 50 of them only mark the beginning and the end of a class, which can be
aliases of the kinds in it. With 16 bits instead, the compiler would be 0.1% slower. New
kinds also need an entry in the places that switch over all of them: the dumper, the
hash of the IR, and TypeInference. There their type is fixed, and that of a phi or of a
variable follows from what goes in, as today.

### 4. The pass for inferred integers

`ConvertToBits32` is an optimizer pass that rewrites operations on numbers to
operations on raw integers, where that is cheaper. Declared integers do not need it.

It runs after the last inlining, between TypeInference and CSE
(`lib/Optimizer/PassManager/Pipeline.cpp:94-95`), so CSE, InstSimplify and DCE
work on its result. The pipeline for `-O4` does not get it: only `hermesc` has that
level, so it can wait for HBC. That pipeline does not create `ImulInst` early either.
A backend turns it on by supplying the costs below. SH does, HBC does not yet.

**Which operations can be converted.** This decides about correctness. The pass starts
with all operations that have the right kind and types, and removes those that break a
rule until nothing changes. An operation on numbers can have two forms here, the
generic one, such as `BinaryAddInst`, and the one for numbers, such as `FAddInst`,
`FNegateInst` or `FLessThanInst`. Both count. "A number" means `number` or any subset of
it. `Math.imul` is the `ImulInst` that `LowerBuiltinCalls` creates, not a call.

- *Bit operations* (`|`, `&`, `^`, `~`, `<<`, `>>`, `>>>`, `Math.imul`,
  `AsInt32Inst`, `AsUint32Inst`), if all their operands are numbers.
- *`%`*, if the dividend has the type `uint32` or `uint31` and the divisor `d` is an
  integer literal with 0 < |d| < 2^32. The new divisor is |d|, because in JS the
  sign of the result is that of the dividend.
- *Phis*, if their type is a subset of `int32` or of `uint32`. A phi of type
  `int32|uint32` cannot, because the bits do not say which number it is.
- *Comparisons* of two numbers, if the types of both are subsets of `int32`, or both of
  `uint32`, and at least one of the two is a phi, bit operation or `%` of this list.
- *`+`, `-`, `*`, unary `-`, `++` and `--`* on numbers, under two conditions:

  1. *Only the low 32 bits of the result are used.* Every user is a bit operation
     or another operation of this kind, and can be converted. `(a + b) | c` is not
     enough if `c` can be an object: that `|` stays a JS operation and takes the
     whole number. So the result of a converted addition is never needed as a number.
     It could not be: the bits do not say what it was.
  2. *The double computation is exact.* The operands are integers, and the result
     cannot be larger than 2^53 in magnitude. The pass computes a bound for the
     magnitude of each value:
     - |v| for an integer literal `v`, 2^31 if the type is a subset of `int32`,
       2^32 - 1 if it is a subset of `int32|uint32`;
     - for `+` and `-` the sum of the bounds of the operands, for `*` their product,
       for `++` and `--` one more, for unary `-` the same.

     A value has no bound if one of its operands has none, even in a product with 0,
     if its bound would be larger than 2^53, or if it is anything else. The pass
     computes with integers and checks for overflow, because a double would round
     2^53 + 1 to 2^53.

  Then every double on the way is the exact integer result, and `ToInt32` of a sum
  or a product is the sum or the product modulo 2^32. This includes -0, for which
  `ToInt32` gives 0. Condition 2 is necessary: for two `int32` values,
  `(a * b) | 0` is not `Math.imul(a, b)`, because the product can need 62 bits and
  the double is rounded.

An operation that stays as it is can still be an operand of a converted one. For
`t = a + b; f(t); return (t + 1) | 0`, `t` stays, and the bits of `t + 1` are computed
from `NumberToBits(t)`. The bound of `t` still counts for the second condition.

**What is worth converting.** The operations that are left form webs: two of them are
in the same web if one is an operand of the other. A web is converted as a whole or not
at all, so the webs do not depend on each other. The pass works out where the
conversions of a web would be, and adds up the costs of both forms:

- as numbers: each operation, with the conversions that it does inside today. For a
  bit operation these are one for each operand that is no literal, and one for the
  result. Conversions to numbers that nothing uses any more after the web is converted
  count here too;
- as bits: each operation, and each conversion at its place. A number that is itself the
  result of `SBitsToNumber` or `UBitsToNumber`, for example of a declared integer, comes
  in for nothing.

A phi and a literal cost nothing. An `AsInt32Inst` or `AsUint32Inst` is nothing but its
two conversions, so it costs those as numbers and nothing as bits. The web is converted
if the second sum is smaller. A cost counts eight times in a loop (`LoopAnalysis`,
`include/hermes/IR/Analysis.h:46`). The conversion of a value from outside of the loop
counts once if `CodeMotion` can move it out: the loop has a preheader, and the
definition dominates its end. If no block gets more expensive, the loops do not matter
and are not computed. Functions without a conversion are skipped. The pass does not know
how often a branch is taken.

**Where conversions are.**
- Each use of a number that comes into the web gets its own conversion before it, or at
  the end of the predecessor for a phi. `CSE` runs right after the pass and removes
  those that another one dominates. The costs count one for each number and block.
- The pass does not move conversions out of loops. `CodeMotion` does, in the lowering of
  both backends, as for all instructions without side effects
  (`lib/Optimizer/Scalar/CodeMotion.cpp:124-145`). It does not ask whether the loop
  needs the value in every iteration, or at all, so a conversion can run once for
  nothing each time the loop is entered. This is accepted, as for other instructions
  today.
- A member that is used as a number outside the web is converted back once, after its
  definition, or after the last phi of the block for a phi. Only phis, bit operations
  and `%` have such uses. The conversion is signed or unsigned according to the type
  that the value had: `x >>> 0` and `(x >>> 0) | 0` can share their bits, but not their
  numbers.

The pass creates the raw phis without inputs, then the operations, then fills in the
phis, so phis that depend on each other need nothing special. There are no unreachable
blocks: IRGen and the passes that can create them delete them, and the verifier rejects
them.

The backend supplies the costs. The first values for SH:

| | Cost |
|---|---|
| An operation on numbers or bits | 1 |
| A bit operation on numbers, without its conversions | 2 |
| A conversion between bits and a number that is known to fit | 1 |
| A conversion of any other number to bits, with its check and slow path | 3 |
| `%` on numbers with a literal divisor | 5 |

They are tuned with the loops and programs of test 11. The first three are from a loop
with one addition, whose inputs and result are in memory as doubles (C on x86-64, 100
million additions):

| | As numbers | As bits |
|---|---|---|
| `a + b` | 36 ms | 68 ms |
| `(a + b) \| 0` | 110 ms | 68 ms |

So a single `a + b` stays as it is; it cannot be converted anyway, because its whole
value is used. A single `x ^ y` of two numbers with unknown range is converted, at 8
instead of 9: a bit operation on numbers also has a slow path, so it costs 2. A web that
costs the same in both forms, like a single `x | 0`, stays. A single `(a + b) | 0` of
two `int32` is worth it in SH, because `| 0` is itself a conversion. In the HBC
interpreter each conversion would be one more instruction, and a single operation would
not be worth it. That is why the costs belong to the backend.

### 5. SH

A new register class holds values of the type `bits32` alone. Its registers are C
variables of type `uint32_t`. The class follows from the type alone, before the other
rules for classes, the one for functions with a `try` included. Moves, phis and
constants have the same type as their source, so the steps that reuse the register of
one for the other, coalescing and the elimination of moves, cannot mix it with another
class. A union with `bits32` is in an ordinary register.

So a plain integer that goes into a union changes its register class. That is one
instruction, which extends it with zeros, and not a move: moves are removed, and their
source is then written directly to the register of the target. The lowering for SH adds
`LIRBitsToUnionInst` for each plain integer that goes into a phi or a stack location of
a union type, before anything creates moves. In the other direction, the cast or
narrowing that gives a plain integer takes the lower half. A cast or narrowing can also
have a plain operand and a union as its result, and then extends it.

The slot of a captured variable is an `SHLegacyValue`. A store extends the integer with
zeros and uses the function for values that are no pointers
(`_sh_ljs_store_np_to_env()`, `lib/VM/StaticH.cpp:635`), and a load takes the lower
half. A union is stored like any JS value, because it can be a pointer. These slots and
the registers of unions are the only places where a raw integer is in an
`SHLegacyValue`.

Arithmetic and left shifts are done on `uint32_t`, so they wrap and are always
defined. Shift counts are masked with 31. Signed comparisons, signed right shifts
and the conversion to a signed number cast to `int32_t` first. The generated code
already relies on what C compilers do for that cast and for a right shift of a
negative number (`include/hermes/VM/static_h.h:1371`, `:1388`).

`NumberToBitsInst` depends on the type of its operand. It uses the existing helpers
(`include/hermes/Support/sh_tryfast_fp_cvt.h:30-60`):

| Type | C |
|---|---|
| subset of `int32` | `_sh_tryfast_f64_to_i32_cvt(d)` |
| `uint32` | `_sh_tryfast_f64_to_u32_cvt(d)` |
| any other number | a helper like `_sh_to_int32_double(d)`, which `AsInt32Inst` uses today (`SH.cpp:795-798`) |

The first two are one instruction on x86-64 and arm64, and give the right result for
every value of the type. For other values they give some integer, unlike a C cast, which
would be undefined. A plain cast is not faster (68 ms for both in the loop with three
additions of section 6). In a build with asserts, a check before the conversion fails if
`d` is not an integer in the range, or is -0. `int32|uint32` counts as any other number.

For a union, a conversion tests the tag first, and converts only a number. So reading a
`?u32` that is stored as a JS value costs a test and a conversion, and one in a variable
only the test.

The helper in the last row differs from the existing one only on 32-bit ARM, which has
no fast 64-bit conversion: there it tries the signed conversion first and then the
unsigned one, before the slow path. So `x >>> 0` of a number from 2^31 on costs one
failed test more than today there.

`_sh_fastarray_load()` and `_sh_fastarray_store()` get variants that take the index as
`uint32_t`. A negative index is then a large one, and fails the bounds check as today.

`LoadConstants` must leave the divisor of `UModInst` as a literal.

A function with a `try` keeps all its registers in the struct `locals`, because C
variables that change after `setjmp` are lost on `longjmp`
(`lib/BCGen/SH/SHRegAlloc.cpp:496-500`). There, the integer registers become fields of
that struct too, after the registers that the GC scans. They are not counted in
`head.count`, which limits the scan (`lib/BCGen/SH/SH.cpp:2960`,
`lib/VM/Runtime.cpp:641`). Like the other fields, they are not `volatile`: the runtime
has the address of the struct, so the C compiler must assume that every call that can
throw reads and changes all of it. So an integer that is live at such a call costs a
memory access. Generators are such functions too.

### 6. Declared integers

The names `i32` and `u32` are declared like the native types
(`lib/Sema/FlowChecker.cpp:217-227`), but are no C types, and in a scope around that of
the program. So a program can declare its own types with those names, also with
`-script`. `type i32 = number` turns the integers into ordinary numbers again. The
program then does the same, except for -0 and on overflow.

**Typing.**
- `i32` and `u32` are subtypes of `number`, and neither is one of the other. They can be
  used as a `number` everywhere without a cast. In mutable places they are invariant,
  like all types: an `Array<i32>` is no `Array<number>`.
- A `number` can be cast to them explicitly, `(x: i32)` or `x as i32`, which is checked
  at run time. So can an `i32` to `u32`, and the other way. This is not done implicitly,
  so the rule belongs to the explicit casts (`lib/Sema/FlowChecker-expr.cpp:1443`) and
  not to `FlowRelation`. An `any` and a nullable type like `?i32` are cast implicitly,
  as for all types. A union with another type, like `u32 | string`, can only be cast to
  one of its types through `any`, as `number | string` today. An explicit cast to a
  union, like `number` to `?i32`, is allowed if each part of the source flows into the
  target or is a `number`. Between unions with `i32` and with `u32` there is no cast.
- An integer literal in the range flows into an integer type with a checked cast, which
  IRGen folds. It cannot do so without one: `5` is a `number` in the IR, and the literal
  type `0` contains -0. So `{+x: 5}` does not flow into `{+x: i32}`, and an array of
  literals cannot be spread into an `i32[]`. "Literal" means the type, so in
  `const P = 31; h * P` the second operand is one. A union of integer literals counts as
  one too, if all of them are in the range, as in `n += c ? 1 : 0`.
  That decides about types only. A cast from `any` to a literal type does not check the
  value today, so `const P: 31 = x` can hold any number. So IRGen trusts a value only if
  it comes from a literal in the source. Any other value of a literal type is converted
  with the check of a cast, which the optimizer folds if it knows the value.
- An expression can be used as an integer type directly if its value always fits. That
  goes for integer literals, and for the bit operations on numbers, or on a number and
  an `any`. That one stays a JS operation, which converts an object and throws for a
  BigInt, and its result is converted:

  | Expression | Fits |
  |---|---|
  | an integer literal, also with a minus sign | the types that have it in their range |
  | `a >>> b` | `u32`, and also `i32` if `b` is a literal from 1 to 31 |
  | `a & b`, if one is a literal from 0 to 2^31 - 1 | both |
  | any other bit operation, `~a` included | `i32` |

  The checker already passes the type that a place expects down to the expression, also
  through `?:`, `&&`, `||` and `??`. It has to do that for the last operand of a comma
  too (`lib/Sema/FlowChecker-expr.cpp:2005`). A bit operation that fits that type, or
  the integer type in it for a union like `?u32`, gets it:
  `const mid: i32 = (lo + hi) >>> 1` needs no cast, and in `let u: u32 = i >>> 1` the
  shift is a `u32`. `x op= y` follows the same rule, with the type of `x` as the
  expected one, so `u &= 255` and `u >>>= 1` are right. `u |= 1` is an error, because in
  JS it can make `u` negative, and `u = (u | 1) >>> 0` is not.
- Where no integer type is expected, as for the arguments of an overloaded function
  (`lib/Sema/FlowChecker-expr.cpp:4492`), a bit operation has one if an operand has one
  and the other is any number. It is the type that the result fits. If that is both, it
  is the type of the operand that is not the literal, so `i >>> 1` is an `i32` and
  `u & 255` a `u32`. As in JS, `u & v` and `~u` are `i32`. `i >>> 0` turns an `i32` into
  the `u32` with the same bits, and `u | 0` does the opposite. An operand that is `+`,
  `-`, `*` or unary `-` counts as an `i32` or `u32` for this if only integer types and
  literals are in it, so `(u + i) >>> 0` is a `u32`. Without such an operand, the type
  is `number`, as today: `let x = y | 0` and `let x = 5` declare a `number`, if `y` is
  one.
- `+`, `-` and `*` give an `i32` if one operand is an `i32` and the other one an `i32`
  or an integer literal in its range. The same holds for `u32`. `++` and `--` keep the
  type of the variable, and are an error for a union with an integer type. Unary `-` of
  an `i32` gives an `i32`.
- `u % d` is a `u32` if `u` is one and `d` a single nonzero integer literal in its
  range.
- `===` and `!==` accept an `i32` and a `u32`. Otherwise they need two types of which
  one flows into the other, as today (`lib/Sema/FlowChecker-expr.cpp:2412`). `==` and
  `!=` stay errors for two numbers.
- Everything else gives what it gives for `number`: `5 / 2` is 2.5. `+`, `-` and `*`
  give a `number` if one operand is a `number`, and also for an `i32` and a `u32`: the
  exact result is in neither range in general. Unary `-` of a `u32` is a `number` too.
- In a union, `number` absorbs `i32` and `u32`, and these absorb the integer literals in
  their range, as `number` absorbs number literals today
  (`lib/Sema/FlowContext.cpp:1640-1675`). `i32` and `u32` together become `number`, as
  `true` and `false` become `boolean` there, and so does one of them with a number
  literal out of its range: the bits could not say which of the two the value is. So
  `c ? i : u` and `c ? i : 0.5` are of type `number`, and no operation needs a rule for
  such a union.
- That is for the unions that the checker computes, and for type parameters. A program
  that writes `u32 | number`, `i32 | u32` or `u32 | -1` asks for something that does not
  exist, so that is an error: "ft: a union cannot contain an integer type and another
  number type". This is checked after all names are resolved, so it also finds `A | u32`
  for `type A = number | string`, but leaves out every part that names a type parameter,
  also as an argument, like `N<T>`.

So a program has integer types somewhere only if it names one somewhere. Nothing changes
for other programs.

The checker and IRGen ask in several places whether a type is `number`, and accept
number literals there too, for example for the index of an array
(`lib/Sema/FlowChecker-expr.cpp:973`, `:1249`, `:2157`;
`lib/IRGen/ESTreeIRGen-expr.cpp:1411`, `:1948`), or for the initial value of a field
(`lib/IRGen/ESTreeIRGen-typed-class.cpp:1028`). They must accept `i32` and `u32`
as well.

**Where a declared integer is raw.**

| Place | IR type |
|---|---|
| The value of an expression of type `i32` or `u32` | `bits32` |
| The value of an expression whose type is a union with one of them, like `?u32` | that union with `bits32` |
| A variable of these types, also a captured one, one in a generator, and a static field that is kept in a variable | the same |
| A parameter, an argument, a result | `int32` or `uint32`, or a union with it |
| A field, an array element, a value in an object with an indexer | the same |
| A place of type `number` or `any` | a number |

The bits do not say which of the two types it was. IRGen takes that from the Flow type
of the expression, also for a union. If the IR type of another part of a union contains
a number, as for `any`, `mixed`, `c_ptr` and native functions, everything here treats
the union as if it had `number` instead of the integer type: its values are ordinary JS
values, and are neither converted nor checked as integers. An integer that goes into it
is converted to a number according to its own type. The checker can leave parts of a
union that belong together, like `u32 | u32` or `number | u32`, if it inferred a type
parameter, so IRGen always looks at all parts.

The last three can be seen by code that does not know the type: untyped code can call
the function or read the field. So they need a JS number, and the integer is converted
there. A parameter is converted once, at the start of the function.

Whether a variable is raw follows from its declaration, and not from the type of the
identifier that reads it. That can be `any` for a variable whose type was inferred, in a
function that comes before it: `let g = () => y; let y = (n: i32);`. A store in such a
function needs the check of a cast, although the checker saw no conflict.

IRGen has two functions for this. `genExpression()` keeps its meaning: the result is
always a JS value, and for a declared integer it ends with a conversion to a number,
`SBitsToNumber` for `i32` and `UBitsToNumber` for `u32`. This is `N` below. For a union
with an integer type it does the same. A new one returns the raw form, `bits32` or a
union with it, and is used where a declared integer is wanted: for the operands of
integer operations and comparisons, for the value of a variable of such a type, for the
operand of a cast from such a union, of `typeof` and of a comparison with `null` or
`undefined`, and for the index of an `Array<T>` if its type is `i32` or `u32`. An index
of type `number` stays a number, because `a[0.5]` must throw. If an expression does not
compute in integers, it ends with a `NumberToBits`. Loads and stores of integer
variables convert in the same way. So code that knows nothing about declared integers
stays correct, and conversions that undo each other do not get into the IR.

The new function goes through `?:`, `&&`, `||`, `??`, the comma and assignments to the
values that they select, if the whole expression has an integer type or a union with
one. In `c ? u : 'none'`, both values are as they are. Otherwise each value becomes a
number according to its own type before they are merged: in `((c ? i : u): u32)`, -1 in
`i` and 4294967295 in `u` have the same bits, but only the second one passes the cast.
The left side of `??` is tested for `null` and `undefined` in its raw form. Where it is
selected, it is first narrowed to its type without them, so that `x ?? 7` is a plain
integer for `x: ?u32`. The same holds for `||`, `??=` and `||=`. An integer as a
condition, as in `if (i)` and `i || 5`, is `BNeq(i, 0)`. A union as a condition is
converted to a JS value for that.

What is stored in a place that is declared as an integer is converted for that place,
whatever the expression is: for a variable to the raw form, and for an argument, a
result, a field or an element to `N(n)`, where `n` are the bits. So `return -0` returns
0. A default value is chosen before that. For a union, the conversion is the same
instruction.

**Operations.** The proposal says that a program which declares `i32` promises that
nothing overflows. The same goes for `u32`, where `u - 1` overflows if `u` is 0. Two
modes follow from that:
- *Checked*, the default without optimization, `-Og` included: an operation throws a
  TypeError if the result is not in the range.
- *Unchecked*, the default with `-O`: the result wraps, as in Rust.

An option selects the mode independent of the optimization level.

| | Unchecked | Checked, in addition |
|---|---|---|
| `a + b` | `n = BAdd(a, b)` | `if (N(n) !== FAdd(N(a), N(b))) throw` |
| `a - b` | `n = BSub(a, b)` | the same with `FSubtract` |
| `a * b` | `n = BMul(a, b)` | the same with `FMultiply` |
| `-a`, for `i32` | `n = BSub(0, a)` | the same with `FNegate` |
| `++a`, `--a` | as `a + 1`, `a - 1` | the same |
| `a % d`, for `u32` | `UMod(a, d)` | nothing |
| `a < b` | `SLess(a, b)` for `i32`, `ULess(a, b)` for `u32` | nothing |
| `a === b` | `BEq(a, b)` | nothing |
| `a & b` and the like, `~a` | `BAnd(a, b)`, ..., `BXor(a, -1)` | nothing |
| `a >>> b` | `UShr(a, b)` | nothing |

If the exact product does not fit in 32 bits, the double is not in
the range either, even if it is rounded. So the check is right for `*` too.

`>`, `>=`, `<=` and `!==` are like `<` and `===`. Down to there, both operands must have
the same integer type, or one of them must be an integer literal in its range. With
another operand, the integers are converted to numbers, and the operation is the one of
today. So `i < u` and `i === u` are right for every value, but slower. For the bit
operations in the last two rows, one integer is enough, and `i32` and `u32` can be
mixed: another number goes through `NumberToBits`, which is what JS does with it. So
`x ^ (x >>> 17)` stays raw.

IRGen does this at each operation: for each one in `a + b - c`, which it emits in one
loop today (`lib/IRGen/ESTreeIRGen-expr.cpp:3011-3024`), and for `x += y` and `x++`
before the store. If the check fails, the variable keeps its value.

**Operands of bit operations.** `h = (h * 31 + c) | 0` is the usual way to write
arithmetic that wraps in JS. It must keep its meaning, and must not throw in the checked
mode. So `+`, `-`, `*` and unary `-` on declared integers are not checked if they are
directly an operand of a bit operation, or of another operation that this rule applies
to. Here `i32` and `u32` can be mixed, and a `u32` can be negated: `(u + i) >>> 0` moves
`u` by a signed distance. The bit operation gets what it gets in JS. The right side of
`|=` and the like is such an operand. A cast, an assignment, `++`, a call or anything
else in between ends it.

Most of them are integer operations as well. That is right if the bit operation needs
only the low 32 bits, and the double would be exact (section 4). So an operation is raw
if its bound allows it, and so does that of every operation between it and the bit
operation. IRGen knows the bounds from the types and literals in the expression; that of
a union of literals is the largest one. They allow sums of a few terms, and products
with a small literal, like the one above. `(a * b) | 0` is computed on doubles, because
JS can round the product, and so is all of `((a + b) * c) | 0`: the product needs the
whole sum, and not its low bits.

`Math.imul(a, b)` has the type `any` and is a call in IRGen, because a program can
replace it. If `LowerBuiltinCalls` finds that it is the builtin, it creates an
`ImulInst`, as today. With optimization, InstSimplify makes that a `BMulInst` if both
operands are integers (section 3).

**Casts.** A cast from `number` to an integer type is
`n = NumberToBits(x); if (N(n) !== x) throw; n`. From `any`, the existing
`CheckedTypeCastInst` comes first, to the same type but with `number` for `int32` or
`uint32`. If the target is a union, like `u32 | string`, nothing changes: the
conversions leave a string as it is, and it is equal to itself. A cast from a union with
an integer type to that type, as from `?u32` to `u32`, is a `CheckedTypeCastInst` of the
raw form to `bits32`, which tests the tag. Between `i32` and `u32`, the bits stay, and
the check is `if (SLess(n, 0)) throw` in both directions: the highest bit is set exactly
for the values that do not fit. An expression that always fits, as in the table above,
needs no check.

All places that emit casts do this through one function: `narrowToFlowType()`, the
explicit and implicit casts, compound assignments, and reads of objects with an indexer
(`lib/IRGen/ESTreeIRGen-expr.cpp:76`, `:269-281`, `:1550`, `:3268`;
`lib/IRGen/ESTreeIRGen.cpp:1427-1435`). `CheckedTypeCastInst` to an integer type stays
an error in the verifier.

A read of an object with an indexer, like `{[string]: i32}`, gets a type that nothing
has checked yet: IRGen gives the load the declared type or `undefined`, and the cast
after it only looks for what is wrong according to that
(`lib/IRGen/ESTreeIRGen-expr.cpp:1546-1553`). Untyped code can have stored 1.5 there.
For some unions the check already misses wrong values today (dz `01a2b4a3`). The load
must have the type `any`, as in destructuring.

**Zero.** `0 * -5` is -0 in JS, which a 32-bit integer cannot be. The result is 0, in
both modes: the check above does not see the difference, because `0 === -0`. The same
holds for the literal `-0`, and for a cast of -0. A program can tell only by `1 / x`,
`Object.is` or `Math.atan2`.

**Before the first assignment**, a variable that is declared as an integer is 0, like a
`number`. Typed mode has no temporal dead zone, so no read needs a check. The two
functions that give a variable its type, `getTypedStorage()` and
`getAssignedVariableType()` (`lib/IRGen/ESTreeIRGen-typed-class.cpp:1063`, `:1091`),
return the raw form for `i32`, `u32` and unions with them, and the first one returns a
raw 0 as the first value where it is a number today. The second one is for variables
that are always assigned first, such as simple parameters. Everything else follows from
the design of typed variables: when a variable is set to its first value again, and
where IRGen copies one. The copies for the iterations of a loop copy the bits. A `var`
that starts with the value of a parameter of the same name converts it to its own type,
in either direction.

`getDefaultInitValue()` keeps returning a number, 0 for both types. It is for the fields
of objects. Static fields in variables are variables. An optional parameter comes in as
a union with `undefined`, and so as a JS value. Its variable has the raw form of its own
type, `bits32` for `x: i32 = 1` and `bits32|undefined` for `x?: i32`, and gets its value
after the default is chosen.

**Wrong values.** Typed code can only put an integer where one is declared, except with
`Array<T>.push`, which checks its arguments for no element type. That is fixed
separately (dz `01a27fac`), and nothing here depends on it.

Typed code trusts untyped code in two places today, and integer types do not change
that:
- the arguments of a typed function that is called through `any`;
- a cast from `any` to an array, a tuple, an object or a function. It checks what kind
  of object it is, but not the types of its elements, fields, parameters or result. So
  an `Array<number>` that is cast to `Array<i32>` through `any` passes.

If 1.5 comes in that way, the result is unspecified: it can become 1, or stay 1.5 where
it is only passed on. But the behavior is never undefined, because the conversions in
section 5 are defined for every value. Native code in a build with asserts stops at the
conversion, as it does today for a `string` that comes in as a `number`.

**What it costs.** The same loop in C, with more additions between loading the inputs
from arrays of doubles and storing the result, and with a running sum (100 million
iterations):

| | `number` | `i32` |
|---|---|---|
| 1 addition | 36 ms | 69 ms |
| 3 additions | 53 ms | 69 ms |
| 6 additions | 101 ms | 77 ms |
| `s = s + a[i]` | 64 ms | 38 ms |

Code that keeps integers in variables gets faster. Code that loads, adds a few times and
stores gets slower than with `number`, as long as fields and arrays hold doubles. Where
the limit is depends on the machine and on what the C compiler can combine: on another
one, six additions take the same time either way. `u32` takes as long as `i32` in all
four loops.

The checked mode is slower than `number`: for the running sum 1.3 times as long with
`i32`, and 1.5 times with `u32`.

### 7. HBC

HBC runs typed code too, so it has to compile declared integers. Typed code is always
compiled eagerly, and `-lazy` is an error with `-typed`
(`lib/CompilerDriver/CompilerDriver.cpp:1117`, `:1294`), so the types are always there.
HBC has no opcodes for integers yet. The first pass of its lowering replaces raw
integers by numbers: a `bits32` becomes the `int32` with the same bits, also in
variables, phis and unions, and `LiteralBits32` becomes a `LiteralNumber`. At `-O0` the
pass runs before generators are lowered, and at the other levels after it, so it handles
raw variables of generators too. The debugger then sees numbers. As for all typed
variables today, it can assign a value of a wrong type.

| Raw | On numbers |
|---|---|
| `NumberToBits(x)` | `AsInt32(x)` |
| `SBitsToNumber(x)` | `x` |
| `UBitsToNumber(x)` | `AsUint32(x)` |
| `BAdd`, `BSub` | `AsInt32` of `FAdd`, `FSubtract` |
| `BMul` | `Imul` |
| `BAnd`, `BOr`, `BXor`, `BShl`, `SShr` | the JS operation |
| `UShr` | `AsInt32` of `>>>` |
| `UMod(x, d)` | `AsInt32` of `FModulo(AsUint32(x), d)`, with `d` read as unsigned |
| `BEq`, `BNeq`, `SLess`, `SLessEq` | `FEqual`, ... |
| `ULess`, `ULessEq` | `FLessThan`, ... of `AsUint32` of both |

For a union, `NumberToBits` and `UBitsToNumber` become a branch on the tag around that.
All types and literals of a function are changed before the first instruction is
replaced, so that a phi never joins bits and numbers. In the target of a cast, `bits32`
becomes `number`, because the verifier rejects casts to integer types, but the type of
the result has `int32`. Where a conversion is replaced by its operand and had a narrower
type, like `uint31`, the operand is narrowed for the users that need it. A conversion is
left out if the number already has the right integer type, or if another one follows, so
`UBitsToNumber(UShr(a, b))` is `a >>> b`.

An `i32` addition is then two bytecode instructions, one more than for `number`. `u32`
costs more where its value counts, in comparisons, `%` and conversions to numbers,
because the raw integer is held as an `int32`. For the same reason the debugger shows a
`u32` from 2^31 on as a negative number.

Later, HBC can hold raw integers in its registers: extended with zeros to 64 bits they
are valid `HermesValue`s that the GC ignores. It then needs opcodes for the
instructions, and can supply costs for the pass of section 4. Bytecode has no types, so
the opcodes have the width in their names, for example `Add32` next to `AddN`.

## Tests

1. Unit tests for the type, the literal, each instruction, each folding rule, and each
   rule of the verifier, with a move and a phi that mix `bits32` with a number, unions
   of the two and of `bits32` with `any`, and a union with `bits32` as an operand of
   each kind of instruction that does not take one.
2. IR tests for each rule in section 4, which check that the integer operation is
   there or not, each paired with a run-time test of the result. With operands that are
   not constant, a case just inside and one just outside:
   - for `x` = -2^31, `(x * -4194304) | 0` reaches the bound of 2^53 exactly, and
     `(x * -4194304 + 1) | 0` must stay 0;
   - a product with 0 of a value without a bound;
   - 4294967295 `%` ±4294967295 and ±4294967296, and `1 / (-4 % 2)`;
   - `-1 === 4294967295` and `-1 < 4294967295`;
   - an `int32|uint32` phi, phis that depend on each other;
   - a sum that is an operand of `|` with an object, and `t` in the example above;
   - webs on both sides of the cost limit, with and without a loop;
   - a value from outside of a loop, with and without a preheader.

   The loops in the table above are tests too.
3. Conversions of an object with `valueOf`, a symbol and a BigInt whose result is
   not used: they still run or throw.
4. Run-time tests against `-O0` with 0, -0, NaN, infinities, fractions, values
   around ±2^31, 2^32 and 2^53, and shift counts that are negative, fractional, 31,
   32 and more, all from values that the compiler does not know.
5. The same with `try`: raw values that are changed before a throw and read after it,
   next to objects that a GC moves, where the IR shows that a raw value is live at the
   catch. And generators that compute with raw values before and after a `yield`, and
   carry a negative one across it: an inferred one as a number, and a declared one raw.
   With clang and gcc.
6. Both register allocators, with phis that swap raw values, with constants, and with
   raw phis next to others, and with a phi and a variable of a union that get 4294967295
   and an object in turns.
7. IR tests at `-O` that `sum` above and the loops of the table have no conversion and
   no number in the loop if everything is declared `i32` and `i >>> 0` is a `u32`,
   without the pass of section 4. The same for `s += c ? a : b`, for an inlined function
   with two results of type `i32` or `u32`, for `while (n)`, and for a loop with
   `Math.imul`. For a variable that a closure changes, the loads and stores must be raw.
8. `i32` and `u32`: each typing rule with a program that is accepted and one that is
   rejected; each operation at both ends of the range in both modes, for `u32` also
   `u - 1` at 0, `u % d`, `u * v` with a product just above 2^53, and comparisons on
   both sides of 2^31; `i32` with `u32` in every operation, `-1 === 4294967295` and
   `(u + i) >>> 0` included; `>>>` by 0, 1, 31, 32 and a variable, and `&` with 2^31 - 1
   and 2^31, each stored in an `i32` and in a `u32`, also with `op=` and after a comma,
   and `(u = i >>> 1) - 1` for 0; `let x = ~u`, whose type is `i32`; `m(i >>> 1)` with
   overloads for `i32` and `u32`, which takes the first, and for `u32` and `string`,
   which is an error; `((a + b) * c) | 0` with 2147483647 three times, `a[i]` for an `i`
   that is negative or no integer, also in the middle of `a + b - c`, in `x += y` and in
   `x++`, with the value of `x` after a failed check; `((c ? i : u): u32)` with equal
   bits, and `||`, `&&` and `??` with 0 and `null` on the left; casts of every kind of
   value, and between the two types at -1, 0, 2^31 - 1 and 2^31; -0; every way into an
   array except `push`, spread included; `u32 | number`, `i32 | u32` and `i32 | 0.5`,
   which are errors where they are written and `number` where they are computed or come
   from a type parameter; `i32`, `u32` and the largest and smallest values of both in
   unions with `null`, `undefined`, a string, a boolean and an object: assigned,
   captured, read back with a cast, merged by `?:`, `??`, `&&`, `||` and the assignments
   with the last three, also at `-O0`, tested with `typeof`, `===` and as a condition,
   passed through `any`, a parameter, a result, a field and an element, kept across a
   `yield` and a GC, and in a process that treats tiny doubles as zero; unions with
   `any`, `mixed`, `c_ptr` and, in a generic function, with each of these, where 1.5
   passes a cast, a parameter and a result unchanged, and a `u32` of 4294967295 arrives
   as that number; indexers of `i32` and of `i32 | string` that untyped code wrote 1.5
   and `true` to, read directly and by destructuring; variables that are read before
   their declaration or first assignment, also in a closure, in the body of a loop, in a
   `for` loop with `continue`, and in a pattern of `for-of` with and without block
   scoping, each with the same result as for `number`; parameters with and without a
   default value, also of type `?i32`; literals in each kind of place, -0 included;
   variables with an inferred type that are read and written in functions before their
   declaration; a `var` with the name of a parameter, from `i32` to `number`, from `any`
   and `?i32` to `i32`, which is checked, and from `number` to `i32`, which is an error;
   static fields; `typeof x`, also at `-O0`; and a program with `type i32 = number` and
   `type u32 = number` that gives the same as in plain JS.
9. Random integer programs, untyped, typed and with `i32` and `u32`: `shermes -O`
   against `-O0` and against `hermes`, which tests section 7, all in the same mode of
   integer arithmetic, in a build with asserts, with the cost rule, with every web
   converted and with none. In the checked mode, the generator computes each integer
   operation exactly, and expects an error where the first one leaves the range. For
   arithmetic that is directly in the operands of a bit operation it computes what JS
   computes, and expects no error. In `(u += 1) >>> 0` the assignment ends that.
10. Each rule is broken in turn, and a test must fail.
11. The loops above, also inside a `try`, in a generator and with `i32`, the octane
    programs and the raytracer, compiled by `shermes`: instructions, code size and
    compile time, against the parent.

## Commits

1. `AsInt32Inst` and `AsUint32Inst` of numbers (section 1).
2. A comparison of an integer with itself.
3. Free values of `ValueKind`.
4. The type, the literal, the instructions and the verifier.
5. The folding.
6. The SH backend, after a workaround for a bug in clang 21, which takes the result of
   `fmod()` for a number if it knows that the first operand is one.
7. Raw integers as numbers in HBC (section 7).
8. An error for type arguments of a type that is not generic. `type A = c_int<number>`
   crashes the compiler today, and `i32<number>` would too.
9. The check of the `this` argument in `f.call(x)`, which is missing today for all
   types.
10. The types `i32` and `u32`: the types and the operators in the checker, the variables
    in IRGen, the operations in IRGen, and the run-time tests. This includes the type of
    a load from an object with an indexer, which also fixes dz `01a2b4a3`.
11. The pass for inferred integers.

The pass does not depend on the two types, nor they on the pass. No source program has
raw integers before the types, so the backends are tested with IR that unit tests build.
The run-time tests come with the types and with the pass.

## What comes next

1. Raw integers in fields and arrays. Untyped code that reads them must then know about
   it. After that, integer types also help code that mostly loads and stores.
2. Raw integers as arguments and results of direct calls, and the length of an array as
   an integer.
3. A range analysis, for loop counters that are not declared as integers. It works on
   numbers, before the pass.
4. `(a / b) | 0` and `(a % b) | 0` as integer division, the same with `>>> 0` for `u32`,
   and functions for it.
5. Opcodes for HBC and the JIT.

## Approaches considered

- **Only in the SH backend.** Smaller, but HBC and the JIT would need their own.
- **Plain C casts and nothing else.** The C compiler then simplifies chains of
  operations, but not loop variables, which is where the time goes.
- **The pass at the end, during lowering.** No optimization could then use the integer
  form. The reason for it was that every other pass would have to know two forms of
  each operation, but only InstSimplify and TypeInference know much about arithmetic.
- **Integer operations with `int32` operands and results.** An addition would then be
  the same instruction for `(a + b) | 0` and `(a + b) >>> 0`, with different results,
  and CSE takes instructions for identical if only the kind of number that they return
  differs (`lib/IR/Instrs.cpp:472-484`).
- **A declared `i32` as an `int32` number**, which the pass then converts. That recovers
  by a heuristic what the programmer has said. Where the pass does not run or decides
  otherwise, each operation has to convert a double to an integer and back: in C, the
  running sum above takes 561 ms that way, instead of 64 ms for `number` and 38 ms raw.
- **Raw integers in IRGen for inferred integers too.** IRGen does not know most of them:
  their types come from the optimizer. And an operation between numbers would need
  conversions around it, which each backend would have to remove again.
- **Numbers in variables, raw integers only in between.** Each access to a captured
  variable would convert, and turning the phis of the others into raw ones would depend
  on an optimization.
- **Signed and unsigned raw types.** The operations that differ by sign would
  not need two forms, but `x | 0` of a `uint32` would need a conversion that
  does nothing, and phis would need equal signs.
- **Deciding for each value instead of for a web.** Finds better solutions where a web
  has a hot and a cold part, but the choices then depend on each other.
- **`u32` as the type of `u | v`, `u & v` and the like.** JS reads the result as signed:
  `(2147483648 | 0) < 0` is true. `(u | v) >>> 0` is a `u32`, and costs nothing more.
- **An error for `i + u`**, as in Rust. As a `number`, the result is what JS gives, and
  storing it in an `i32` or `u32` is an error anyway.
- **Keeping the union of `i32` and `u32`.** The bits do not say which of the two it is,
  so it would have to hold numbers, and each operation would need a rule for it.
- **Numbers in unions.** A `u32` in a `?u32` would become a double, and an integer again
  when it is read. That is not needed, because the tag already tells it from the other
  values.
- **`i32` arithmetic that is undefined on overflow.** Wrapping costs nothing for raw
  integers, so there is nothing to gain.
