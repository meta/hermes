# Turn on the integer number types in IR

First step of Phase 6 of the IR type system
(`doc/plans/ir-type/ir-type-system-v2-design.md:639-642`). Owner-approved
design of 2026-12-23. Line numbers are at `63d383c1c03a`; all paths are
relative to `xplat/static_h`.

## Problem

The IR has the kinds `Int32`, `Uint32` and `UInt31` (= `Int32 ∩ Uint32`),
with correct union, intersection and subtraction tables
(`lib/IR/TypeContext.cpp:30-58`). Nothing can produce them:
`Type::createInt32()` and `Type::createUint32()` return `Number`
(`include/hermes/IR/TypeContext.h:562-569`). The optimizer therefore cannot
tell `a | 0` from any other number, and neither can a backend.

An earlier version of these types was deleted in September 2023
(D49193740) because "the semantics were poorly understood and untested". One
of its producers is still in the code, hidden by the alias: `%` claims
`Int32` (`lib/Optimizer/Scalar/TypeInference.cpp:242-243`), which is false
for `5.5 % 2`, `-4 % 2` (-0) and `5 % 0` (NaN).

## Goals

- Each integer type has a stated meaning, and every producer is shown to
  respect it.
- The facts are in the IR for every backend. The SH backend uses them first
  and the HBC backend, with the JIT, uses them after that, so nothing here
  may assume SH.
- The integer types change no generated code. They carry information that no
  backend reads yet, so a difference is a bug, with two harmless exceptions
  (sections 3 and 4). The bug fixes below may change code too.

## Non-goals

- Faster code of any kind. Integer instructions and unboxed values
  (`bits32`) are the next step.
- Range analysis. In `for (i = 0; i < n; i++)`, `i` stays `number`, because
  `i + 1` can leave the range.
- Integer types in Flow. A program cannot declare an `int32`; the types come
  only from inference.
- A "nonzero" type, or other ranges.

## What the types mean

A type is a set of values (DS1 in
`doc/plans/ir-type/deep-structural-subtyping-design.md`). The integer types
are these sets of JS numbers:

| Type | Values |
|------|--------|
| `int32` | the integers in [-2^31, 2^31 - 1] |
| `uint32` | the integers in [0, 2^32 - 1] |
| `uint31` | the integers in [0, 2^31 - 1] |

None of them contains -0, NaN or an infinity. -0 is excluded because it is
observable (`1 / x`, `Object.is`) and a 32-bit integer cannot hold it: a
backend may later keep an `int32` in an integer register only if converting
it there and back loses nothing. `LiteralNumber` already follows this rule
(`include/hermes/IR/IR.h:688-706`).

The types say nothing about representation. A value of an integer type is a
double in every backend, as today.

`int32 | uint32` is a union of two kinds and appears as such in dumps. Any
union that contains `number` absorbs the others.

An integer type is a fact about the value, not about the place where the
instruction is. It follows from the operation and its operands, or, for a
load, a parameter or a call, from every value that can be stored, passed or
returned. Casts and narrowings can say something that is only true where they
are, but not about integers: their result has an integer type only if the type
of their input says so. A cast names a Flow type, which has no integers. The
type of a `UnionNarrowTrustedInst` is a Flow type, a type without numbers, the
input's type without `undefined` or `empty`, or the type already inferred for
the same value (`TDZDedup.cpp:206`, `ObjectStackPromotion.cpp:233`, `:240`).
Section 5 depends on this, and new code must keep to it.

## Design

### 1. The constructors return the real types

`createInt32()` and `createUint32()` return the well-known ids `kInt32Id`
and `kUint32Id`, and a new `createUInt31()` returns `kUInt31Id`. The five
types that hold only numbers are `number`, the three above and
`int32 | uint32`. The last one has no fixed id today, so it gets one,
`kInt32OrUint32Id`, appended after `kObjectOrUndefId` as the id list
requires (`TypeContext.h:291-336`).

`Type::isNumberType()` compares against `kNumberId` alone
(`TypeContext.h:637-639`). It becomes true for exactly those five types. It
stays `constexpr` and needs no `TypeContext`, which is why the union needs a
fixed id.

Every caller of `isNumberType()` was read. They ask "is this value certainly
a number", to pick double arithmetic (`InstSimplify.cpp:165`, `:253`,
`SH.cpp:1044`, `ISel.cpp:988`), a number register class
(`lib/BCGen/RegAlloc.cpp:106`) or a verifier check, and an integer satisfies
all of them. Two callers also build a result type from the operand's:

- `inferAsNumericInst` (`TypeInference.cpp:474-477`) and the constructor of
  `AsNumericInst` (`Instrs.h:329-330`) answer `number`. That is sound and
  stays.
- `x++` and `x--` give the result the operand's own type
  (`lib/IRGen/ESTreeIRGen-expr.cpp:3127-3132`), so an `int32` operand would
  claim an `int32` result, which is false for 2147483647 + 1. The result
  becomes `number` when the operand is a number, and `bigint` when it is a
  BigInt. The operand there is a load, whose type is `any` or a Flow type,
  so no known program reaches this today.

### 2. Producers

| Producer | Type today | New type | Why it holds |
|----------|-----------|----------|--------------|
| `LiteralNumber` (`IR.h:776-783`) | `int32` if representible, else `number` | the smallest of `uint31`, `int32`, `uint32`, `number` that contains the value | by definition |
| `~`, `&`, `\|`, `^` | `int32`, or `bigint` | unchanged | ToInt32 of the result |
| `<<`, `>>` (`TypeInference.cpp:236-240`) | `number`, or `bigint` | `int32`, or `bigint` | the result is a ToInt32 |
| `>>>` (`:246-247`) | `uint32` | unchanged | the result is a ToUint32; BigInt operands throw |
| `%` | `int32`, or `bigint` | see below | |
| `AsInt32Inst`, `ImulInst` (`Instrs.h:372`, `:3326`) | `int32` | unchanged | ToInt32 |
| `AsUint32Inst`, `FastArrayLengthInst` (`Instrs.h:407`, `:5863`) | `uint32` | unchanged | ToUint32; the length is a `uint32_t` |
| Generator state, `idx`, `exception_handler_idx` (`LowerGeneratorFunction.cpp:229`, `:625`, `:736`) | `int32` | unchanged | only small integer literals are stored |
| Generator `action` parameter (`:199`, `:208`) | `uint32` | unchanged | the runtime passes 0, 1 or 2 |
| Unused parameter (`FuncSigOpts.cpp:188`) | `uint32` | `any` | see below |

An integer literal in [0, 2^31 - 1] is `uint31`, not `int32`, because it
belongs to both `int32` and `uint32`: a phi of 0 and `x >>> 0` is then
`uint32`, and one of 0 and `x | 0` is `int32`.

FuncSigOpts replaces the arguments for an unused parameter by the literal 0
and sets the parameter's type to `uint32`. Only calls that pass the argument
are changed (`FuncSigOpts.cpp:135`, `:179-190`): with `f(7)` and `f()`, the
second call still passes `undefined`. The type is not read, since the
parameter has no users, but it is false. `any` makes no claim, and the
TypeInference run that follows computes the exact type from the calls.

All other arithmetic stays `number`, including `-x` (`-0`, and
`-(-2^31)`), `x++`, and the `Math` builtins, of which `floor`, `ceil`,
`round` and `trunc` can return -0.

### 3. The type of `%`

The sign of `a % b` follows `a`, and `a % 0` is NaN. So the result is an
integer without -0 when `a` is an integer that is not negative and not -0, and
`b` is a nonzero integer. The condition on `b` cannot be read from a type,
only from a literal:

- If the dividend's type is `uint31` or `uint32`, and the divisor is a
  literal that is a finite, nonzero integer `d`, then `0 <= a % d <= a` and
  `a % d <= |d| - 1`. The type is `uint31` when `|d| <= 2^31`, and the
  dividend's type otherwise.
- In every other case it is `number`, or `bigint` where the operands allow
  it.

An `int32` dividend gives `number`: `-4 % 2` is -0. `(a % b) | 0` maps both
-0 and NaN to 0, so a backend can still use an integer remainder there; that
belongs to the next step.

The rule is one function of the dividend's type and the divisor. `%` has two
forms. `BinaryModuloInst` gets its type from TypeInference. InstSimplify
replaces it with `FModuloInst` when both operands are numbers
(`InstSimplify.cpp:270-272`), and `FBinaryMathInst` is "typed": its
constructor fixes the type (`Instrs.h:6018-6025`) and TypeInference skips it
(`TypeInference.cpp:353-356`, `:1131-1135`). For `FModuloInst` that changes:
the dividend can turn out to be an integer long after the instruction was
created, for example when it is inlined. So the rule is used in two places:

- TypeInference, for `BinaryModuloInst` and for `FModuloInst`, which is inferred
  like an untyped instruction. Its type from before the pass bounds the
  result, as for all others.
- The constructor of `FBinaryMathInst`, for `FModuloInstKind`.

An `FModuloInst` whose dividend never gets a type has none either while types
are inferred, and the verifier rejects number instructions without a type. The
commit `[SH]: Give every value a type in TypeInference` makes sure that it
gets its type from before the pass in the end.

This can change generated code in two cases. If the dividend is the result of
a call that never returns, a function that only returns `x % 1000` with such
an `x` never returns either, and a function that is only called with it as an
argument is never called. Until now the fixed type `number` of the
`FModuloInst` hid that from TypeInference for a while, and code that cannot be
reached could stay. It is now removed, as with `BinaryModuloInst`. If the
dividend is a cast that cannot succeed, the `FModuloInst` has no type as long
as the cast has none, and another cast that depends on it can get a wider type
than before (dz `01a2ab35-2a26`). That happens in 2 of 22,000 random programs
full of such casts, and makes one of them one instruction longer.

The type rests on the divisor literal, so an operand of an `FModuloInst` may
only be replaced by the same value. The passes keep to this. `LoadConstants`
replaces a literal by a load of the same literal
(`lib/BCGen/HBC/Passes.cpp:334`, `lib/BCGen/SH/LoadConstants.cpp:258`),
spilling replaces a register by a move from it (`HBC/Passes.cpp:897`), and
inlining replaces a parameter by its argument. The rule's doc comment states
the contract.

### 4. Checked casts in the SH backend

`_typeCastHelper` (`lib/BCGen/SH/SH.cpp:2465-2512`) tests either the good
kinds or the bad kinds of a value and emits one test per arm. It takes the
good ones if both sets can contain objects, and the smaller set otherwise.
With integer arms this changes the output. Take a value of type `undefined |
int32 | uint32` cast to `number`: today the good set is `{number}`, and the
code is `if (!is_double(v)) throw`. With integer types the good set has two
arms, so the helper would test `is_undefined(v)` instead. For other unions it
would test `is_double` twice. A trial build without this section showed the
first case.

There is one runtime check for all numbers, so the helper must see one
number kind. A new `TypeContext::widenToNumber(t)` returns `t` with its
number part, if it has one, replaced by all of `number`: the union of `t` and
`number` if `t` can be a number, and `t` otherwise.
`generateCheckedTypeCastInst` and `generateThrowIfInst` apply it to the input
and result types before they compute anything. That gives today's
computation.

There is one exception. An arm of a union can become redundant after the union
was built, when a type that was still being filled turns out to be equal to
another arm or a subtype of it (DS10). An operation that builds a new union
from it drops that arm, and integer types cause such operations where there
are none today: here, in the inference of a cast, and in section 5. The set of
values is the same, so the code stays correct, but it can differ from today's.
A check of the good arms can become a check of the bad ones or the reverse,
and two identical instructions whose types had different ids can be merged.
The comparison below found no such case.

This is right only if a cast never asks for an integer: no runtime check
could enforce it. Casts come from Flow types, which have none. The verifier
now says so: the specified type of a `CheckedTypeCastInst` either contains
all of `number` or no number.

The HBC lowering tests a mask of `typeof` kinds that has one bit for numbers
(`lib/BCGen/HBC/Passes/PeepholeLowering.cpp:20-44`), so the check it emits is
the same. Before that, it drops a cast whose input type is within the type of
the cast (`:114-117`), and so does InstSimplify (`InstSimplify.cpp:1087`). The
type of a cast is the intersection of its target and its input's type, so an
input that is certainly a number passes this test, as today. The only other
case is a cast that was given an integer type and whose input was then
replaced by the same value with a wider type, such as `number`. No known pass
does that. If one did, a redundant check would stay in HBC, and the code would
be correct.

No other code in `lib/BCGen` or `lib/Optimizer` counts or walks the arms of a
type.

### 5. Comparisons of type ids

Two types that used to be the same id can now differ. The places that
compare ids and can see numbers are:

- `InstSimplify.cpp:460` and `:486` turn `==` into `===` when both operands
  have the same primitive type. For two numbers with different types this no
  longer fires, but the typed simplification at the end of the same function
  (`:625`) turns both forms into `FEqualInst`, so the result is the same.
- `Instruction::isIdenticalTo` (`lib/IR/Instrs.cpp:460`) requires equal
  types, for CSE and CodeMotion. Two instructions with the same operands can
  now have different number types, depending on when each type was computed.
  For example, inlining can copy an `FModuloInst` of type `number` next to
  one of type `uint31`, and a divisor can become a literal only after the
  last TypeInference. Today both are `number` and are merged.

  So the types are compared after `widenToNumber`, which is the comparison
  made today, apart from the exception in section 4. (It does not reach into
  a function's signature. Only the generator `action` parameter puts an
  integer type there, and two identical instructions create the same
  function.)

  The instruction that is kept gets the intersection of the two types. They
  differ in the integer part, or in a redundant arm that makes no difference
  (section 4). The integer part is a fact about the value (see "What the types
  mean"), and the two instructions compute the same value from the same
  operands. So the smaller type also holds for the one that is kept, even if
  the other was in a branch. Without the intersection, a user of the removed
  one could lose a type it relies on: the verifier requires a stored value to
  be within its variable's type (`lib/IR/IRVerifier.cpp:1006`). This is done
  in the two places that merge: CSE (`CSE.cpp:182`) and `hoistCBI` in
  CodeMotion (`CodeMotion.cpp:112-113`). The third caller
  (`HBC/Passes.cpp:656`) compares two loads of a constant, whose type is that
  of the literal.
- `Verifier::visitAsNumberInst` (`lib/IR/IRVerifier.cpp:844`) requires
  exactly `number`, which is what `AsNumberInst` produces.
- TypeInference repeats its sweep until no type changes. Today that need not
  happen; see the second bug below.

### 6. Dead code

SH has a path for operations on two `int32`s, disabled by
`const bool bothInt32 = false` with the comment "We no longer track that
information" (`SH.cpp:1047-1050`, `:1085-1086`, `:1236-1238`). The comment
becomes false, and the path cannot be switched on: it covers only `%`,
ignores -0 and a zero divisor, and calls `_sh_mod_int32`, which does not
exist. It is deleted.

## Two bugs found on the way

Both are in master. They are fixed first, each in its own commit.

### BigInt results of `&`, `|` and `^`

The three operators have their own inference function, which allows a
`bigint` result only if both operands can be BigInts
(`TypeInference.cpp:194-205`). An object can also convert to one:

```js
function f(k) {
  var o = {valueOf: function () { return k; }};
  var r = o & 1n;
  return typeof r;
}
print(f(3n));   // bigint at -O0, number at -O
```

The shared `inferBinaryArith` handles this correctly for both operands
(`:184-187`), so the three operators use it with `int32` as the number type,
and their own function is deleted. The commit also makes the type of
`bigint & bigint` exactly `bigint`.

### TypeInference may never finish

This does not depend on the integer types, but they make it easier to reach.
TypeInference clears the types of a set of functions and then sweeps over them
until no type changes (`:1278-1344`). Variables, stack slots, parameters and
return types keep the type they have and only add to it (`:104`, `:1046`,
`:1086`). Phis do not: each sweep computes them again from their inputs
(`:422-444`). So a type that nothing gives any more can move around a loop
forever. It takes an instruction whose type shrinks from one sweep to a later
one. There are two sources of that.

**Checks that cannot succeed.** `CheckedTypeCastInst`,
`UnionNarrowTrustedInst` and `ThrowIfInst` ("checks" below) get their declared
type if no value of the input's type passes them (`:697-705`, `:981-983`,
`:994-1001`). When the input's type grows, the type of the check shrinks. In
this loop the variables are `any` and start as `undefined`:

```js
while (p()) {
  a = (c: number | string | void);
  c = "s";
  if (p()) c = (b: number | string);
  b = (a: number | string | void);
}
```

In the first sweep `b` is `undefined`, so the cast to `number | string` gets
that type. In the second, `b` can be a string and the cast is `string`, but
the `number` from the first sweep has reached `a`. From then on it moves
between `a`, `b` and `c`, and `hermesc -typed -O` does not terminate. Plain JS
can do the same with `-Xenable-tdz`, through `ThrowIfInst`. With integer types
even a cast to `number` can shrink, to `uint31` for example, so more programs
are affected.

**Inherent types.** Clearing gives an instruction its inherent type, if it has
one (`:1138-1139`). Its type from before the pass can be smaller. A closure
starts as `object` and gets its function type in the first sweep. No check
fails in this loop, and master does not terminate on it either:

```js
// type T = (() => void) | {x: number} | void
while (p()) {
  a = (c: T);
  c = (b: T);
  if (p()) c = function (): void {};
  b = (a: T);
}
```

The fix has two parts.

**1. Phis keep the type they have and only add to it**, like the other four.
This alone makes the loop end for every program. A type depends on itself only
through a phi, a variable, a stack slot, a parameter or a return type, and
each of these now only grows. Their types are unions of the leaf types that
exist when the pass starts, which are finitely many, so each of them grows a
finite number of times. All other types follow from these five. Nothing is
assumed about the rules for the other instructions.

For this, "grows" must mean that the type gets a value it did not have. Two
equal recursive types can have different ids, and so can two unions with such
arms, so an id can change while the set of values stays the same. The five
therefore keep their old type unless the new one has a value that the old one
lacks (`!isSubsetOf(new, old)`), and only that counts as a change. The clamp
to the type from before the pass cannot undo growth: `intersectTy` is
approximate for some pairs of object types (D9), but its result always
contains the exact intersection.

A load must have exactly the type of its variable or stack slot, by id
(`lib/IR/IRVerifier.cpp:1026-1029`, `:1043-1046`). Today the load is clamped
separately, which could give it another id of the same set. The clamp is
redundant, because the type of the variable is already clamped to the same
bound, so loads are no longer clamped.

**2. Types do not shrink.** With the first part alone, a type that was too
wide in an early sweep would stay in the phi, and `number` would hide a
`uint31`. Therefore:

- An instruction with an inherent type is cleared to the intersection of that
  type with its type from before the pass, which bounds the result anyway.
- A check that no value can pass gets no type, as if its operand had none, and
  waits. When a sweep changes nothing and checks are waiting, they can never
  succeed. All of them get the type they had before the pass, and keep it
  until the end of the run. Then the loop continues, since the types that
  depend on them can still grow, and more checks can start to wait. This comes
  before the existing reset step (`:1333`), and is repeated after it if
  necessary.

The type from before the pass is right for such a check because every use of
its result was valid with it. It is an arbitrary choice, since the value never
exists. If one waiting check depends on the result of another, it could get a
smaller type by waiting longer: its operand grows only when the other one has
its type. That is not done. In a chain of three such casts in a loop, a
`typeof` of the result stays that is folded today. An implementation that
gives the types in order is in dz `01a2ab35-2a26`, with the reasons for
leaving it out. A function that returns the result of a check that cannot
succeed is not marked `noReturn`, as today.

`ThrowIfInst` no longer needs the type it saves when it is created
(`Instrs.h:4153`). The field and its accessors are deleted, with the two calls
in `ESTreeIRGen.cpp:1729` and `:1797`.

**This fixes another bug.** The type inferred for a check is also intersected
with its type from before the pass, and the result can be empty. Then the
check ends the pass without a type, which the verifier rejects:

```js
while (p()) { b = (a: number | string); b = (b: number | void); }
```

A Debug build of master fails on this ("NoType instruction has output"); a
Release build does not notice. Now an empty intersection makes the check wait,
like an empty input.

**Compile time.** An instruction whose inferred type is the one it already has
is within its bound, so the lookup of its type from before the pass can be
skipped (`:401-405`). That is most instructions in most sweeps, and it saves
more than the rest of the fix costs. A program with waiting checks needs more
sweeps, though. In the worst case each check starts to wait only when the one
before it has its type: a row of 1,000 casts, each of the result of the
previous one and none of which can succeed, takes 0.3 s instead of 0.03 s, and
the time is quadratic. The code after the first of them never runs, so no real
program has this.

**Effect on generated code.** None for `test/` and `benchmarks/`, with and
without `-Xenable-tdz`. In 16,000 random typed programs full of casts that
cannot succeed, 14,885 have the same code and 193 other code of the same
length. Leaving out those where master does not terminate (5) or produces IR
that the verifier rejects (378), 104 programs got longer, by 205 bytecode
instructions in total, and 435 got shorter, by 2,035. The longer ones contain
a check that cannot succeed and now keeps a wider type, or have more precise
types but one more instruction.

## Commits

1. The BigInt inference fix, with its test.
2. The TypeInference termination fix, with its tests.
3. Every value has a type after TypeInference, with its tests. It was found
   later, so "the third commit" elsewhere in this document is the next one.
4. Everything else, with this document, the plan and the regenerated
   baselines.

## Tests

Each test states what it fails on. The plan records that this was checked.

1. **`isNumberType`** (`unittests/IR/TypeContextTest.cpp`): true for exactly
   the five number types; false for every other well-known id and for unions
   such as `undefined | int32`. Fails if an id is missing, or if
   `kInt32OrUint32Id` is not the id that `unionTy(int32, uint32)` returns.
   `widenToNumber` gives `number` for each of the five, `undefined | number`
   for `undefined | uint31`, and leaves a type without numbers alone.
2. **Literals**: the type of each boundary value: 0, -0, 1, -1, 2^31 - 1,
   2^31, -2^31, -2^31 - 1, 2^32 - 1, 2^32, 0.5, NaN and both infinities.
   Fails if -0 is an integer or a boundary is off by one.
3. **Producers contain their results** (`unittests/Optimizer`): for every
   arithmetic, shift and bitwise binary operator, `~`, unary `-`, `++`, `--`,
   the `As...` conversions and `ImulInst`, none of which can throw on numbers,
   for all pairs of boundary values and for every number type that contains
   each value, the test gives the operands those types, runs TypeInference,
   computes the result on the values, and checks that it is in the inferred
   type. The results and the check of membership are computed in the test, from
   the ECMAScript definitions (ToInt32, ToUint32, `fmod`) and the table above.
   `evalUnaryOperator` and `evalBinaryOperator` cannot be used alone: they
   return null for `~` (`lib/IR/IREval.cpp:69-117`) and do not cover
   `ImulInst`. A combination without a computed result fails the test. Fails on
   master's `%` with the alias removed, on `<<` typed `uint32`, on `>>>` typed
   `int32`, and on `~` typed `uint32`.
4. **`%`**: the exact type for each branch of the rule, on both
   `BinaryModuloInst` and `FModuloInst`: divisors 16, -16, 2^31, -2^31, 2^31 +
   1, -(2^31 + 1), 2^40, 0, -0, 2.5, NaN and infinity, and a divisor that is
   not a literal, for dividends of each number type. It fails if the bound
   uses `d` in place of `|d|`. Plus two lit tests. In one, only inlining shows
   that the dividend is a `uint32`; it fails if an `FModuloInst` keeps the
   type it was created with. The other has, in typed mode, a `%` in a loop
   that is its own dividend and a chain of `%` with a phi between each two; it
   also fails if an `FModuloInst` gets a better type only after the types of
   all others.
5. **SH casts** (lit, on the C output): the cast above, and a TDZ check on a
   variable of type `empty | int32 | uint32`, each emit today's single
   check. Both fail without section 4.
6. **Verifier**: a cast whose specified type is `int32`, or
   `undefined | uint32`, is rejected. A cast to `undefined | number` is
   accepted, and so is a cast to `number` whose own type has been narrowed to
   `uint31`. The last one fails if the check reads the result type.
7. **Unused parameters** (lit): with calls `f(7)` and `f()`, the type of the
   unused parameter contains `undefined`. Fails with today's `uint32`.
8. **BigInt** (first commit): `o & 1n`, `1n & o` and `o & o`, and the same
   for `|` and `^`, at `-O0` and `-O`, under `hermes` and `shermes`. Fails on
   master, and on a fix that covers only one side.
9. **Termination** (second commit): the two loops above compile, and so does
   one in plain JS with `-Xenable-tdz`. All three hang on master. A fourth,
   the first loop with casts to `number` and `c = 1`, compiles on master, and
   hangs in the third commit if the second is missing. Either part of the fix
   alone makes all four end. The plan checks the first part alone, because the
   guarantee rests on it: no program is known in which a type still shrinks
   with the second part, so no test fails if only the first is removed. Lit
   has no portable time limit, so a regression shows as a hang, and the test
   says so.
10. **Checks that have to wait** (second commit). A string goes through four
    casts to `number | string` in a loop, and the `typeof` of the last one is
    folded. All the casts can succeed. This fails if a check gets its declared
    type as soon as no value passes it. The one-line loop above compiles with
    a Debug build; it fails on master. A cast that depends only on itself, and
    two that depend on each other, get a type. In the third commit, a loop
    that passes 1 through four casts to `number` has only phis of type
    `undefined | uint31`; without the second part of the fix, some are
    `undefined | number`.
11. **Identical instructions** (unit test on IR built by hand): two
   `FModuloInst`s with the same operands and the types `number` and `uint31`
   become one of type `uint31`, whichever comes first, in CSE and in
   `hoistCBI`. In CSE, two `UnionNarrowTrustedInst`s of one value with the
   types `number | string` and `number | undefined` stay separate. No JS
   program is known to reach this, so the comparison of generated code does
   not cover it.
12. **Baselines**: about 230 tests change, because integer literals and
   operations print their new types. Most regenerate with `update-lit`; 16
   lit tests and one unit test need edits by hand. A script checks that each
   changed line differs only in the name of a number type, apart from the
   lines for `<<`, `>>` and `%` and the order of arms in a union.

## Verification

Done once, before publishing; nothing here is committed except as noted.

- **Generated code is the same.** Bytecode (`hermesc -dump-bytecode`) at
  `-O0`, `-O` and `-O4`, and C (`shermes -emit-c`) at `-O0` and `-O`, from
  Release builds of the three commits, over all programs in `test/` and
  `benchmarks/`. The lit suite's own compile commands are replayed too,
  because many tests need flags to compile. Three generators of random
  programs add number arithmetic, casts in typed loops, and both together.
  Between the second and the third commit no difference is accepted, other
  than the exceptions in sections 3 and 4. Between the first and the second, none is
  accepted for `test/` and `benchmarks/`; for the random programs the totals
  are reported.

  There is no difference between the last commit and its parent in the roughly
  2,100 of 2,745 programs that compile without flags and in the 3,200 commands
  of the lit suite. Of 22,000 random programs, 2 differ, for the second reason
  in section 3. Debug builds accept all of them.
  That is not enough alone. A trial without section 4 found no difference
  either, and neither did one without the rule for identical instructions.
  Both problems were found by reading, and have their own tests.
- **The types are true at run time.** A scratch build of SH emits, after each
  instruction that produces a JS value and whose type is not empty and is a
  subset of `int32 | uint32`, a check that the value is a double, has no
  fraction, is in the range of its type and is not -0. Stack slots are checked
  where they are loaded. At the entry of each function it checks every
  parameter with such a type, used or not. The execution tests and the
  benchmarks run with it. This covers what the unit test of the producers
  cannot: types that pass through phis, variables, parameters, returns and
  inlining. The check itself is first shown to fail with `%` typed `int32`. The
  patch is kept for the next step.
- **`check-hermes`** in ASan Debug and in the debugger and JIT
  configuration.
- **Compile time**: instruction counts of `hermesc -O` under callgrind, on the
  large octane programs and the typed raytracer. All commits together save
  0.5% (zlib) to 3.1% (pdfjs) against master, and 1.5% for the raytracer. The
  last one alone costs up to 0.1%, because there are more types to tell apart.

## Documentation

- `doc/plans/ir-type/ir-type-system.md`: the literal row (`:92`), the
  tables of inference rules (`:138-164`), and the meaning of the types.
- `doc/plans/ir-type/ir-type-system-v2-design.md`: Phase 6 and open question
  1 (whether `Int32 ∩ Uint32` can be represented; it is `UInt31`).
- `doc/plans/ir-type/HANDOFF.md`: "What remains".

## What comes next

Not part of this change; listed to show what the types are for.

1. SH: integer operations and unboxed values where both inputs and uses are
   integers, including `(a % b) | 0` with a check for a zero divisor.
2. Loop counters: a range analysis, without which most of them stay
   `number`.
3. HBC and the JIT, which need a way to hold an unboxed integer in a VM
   register, or to use the types without one.
4. Code after a check that cannot succeed never runs, so it could be cut off
   with an `UnreachableInst`, as SimplifyCFG does after a call to a function
   that never returns (`SimplifyCFG.cpp:377-411`). If the check is also
   replaced by an instruction that only throws and has no output, no type has
   to be chosen for it.

## Approaches considered

- **Leave literals as `int32` only.** The dumps would name one type less,
  but a phi of `x >>> 0` and a literal would be `int32 | uint32` instead of
  `uint32`.
- **`%` always `number`.** Simplest, but `(h >>> 0) % 16`, as in hashing, is a
  common integer operation.
- **`isNumberType()` stays exact, with a new `isAnyNumberType()`.** Every
  existing caller would have to move to the new one; each caller missed
  would silently lose the double fast path.
- **Narrow each `FModuloInst` once, after the types of all other instructions
  have been inferred.** Its users would see the better type only when the pass
  runs again. A `%` that is its own dividend in a loop would stay `number`
  forever, and of a chain of `%` with a phi between each two, each run would
  narrow one more. At `-O4`, which repeats the passes until nothing changes, a
  chain of 17 reached the limit on rounds, with its warning.
- **Only the first part of the termination fix.** One line, and enough to make
  every run end. But the types that master gets by shrinking would be lost in
  loops, also where every cast can succeed: values that start as `undefined`
  or `null` would stay `number` instead of `uint31`.
- **Types for waiting checks in the order of their dependences.** Keeps the
  `typeof` of the chain above folded. It takes 80 lines, with a list of all
  ways in which a type reaches another instruction that has to be kept
  complete by hand, and it only improves programs with a check that cannot
  succeed. See dz `01a2ab35-2a26`.
- **A limit on the number of sweeps**, after which types may only grow, or
  inference starts over with other rules. This treats the symptom. Any limit
  is also reached by some program that would have finished.
- **A smaller type for a check that cannot succeed**, such as one member of
  the union it had before the pass. The member would have to suit every use: a
  returned value, for example, must overlap with the return type of its
  function. In the trial it made more random programs shorter, but also more
  of them longer, and it changed the code of a test.
- **A type for values that never exist.** `NoType`, the empty set, is the
  right one, but the verifier and every user of a value would have to accept
  it. T134361858 rejected this for `ThrowIfInst` because of the complexity.
- **Make the type of an `FModuloInst` a function of its operands at all
  times**, so that identical instructions have equal types. Every pass that
  replaces an operand would have to recompute it.
- **Keep the helper in SH as it is and accept the different checks.** They
  are correct, but "no difference in generated code" would no longer be a
  test of this change.
