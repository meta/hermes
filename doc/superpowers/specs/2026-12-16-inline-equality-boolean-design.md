# Inline Strict Equality and Boolean Tests — Design

Roadmap: doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, Task 4.
Issues: dz 01a26bb9-48ff (JStrictEqual cost), dz 01a26bb9-4935 (toBoolean
and matchTypeOfIs in j4-schema's profile).

## Problem

The interpreter calls out of line for every strict equality, truthiness
test and typeof test:
- `JCOND_STRICT_EQ_IMPL` (lib/VM/Interpreter.cpp:1020-1028, used by
  `JStrictEqual`, `JStrictNotEqual` and their Long forms at :3232-3249)
  and `StrictEq`/`StrictNeq` (:2913-2924) call `strictEqualityTest`
  (lib/VM/Operations.cpp:1326).
- `JmpTrue`/`JmpFalse` and Long forms (:2406-2433) and `Not` (:2925) call
  `toBoolean` (Operations.cpp:260).
- `TypeOfIs` (:3028) and `JmpTypeOfIs` (:3261-3269) call `matchTypeOfIs`
  (Operations.cpp:96).

All three are non-inline functions in another translation unit
(declared include/hermes/VM/Operations.h:48, :219, :256) and the build
has no LTO, so each is a real call. Typed numeric compares go through the
same opcodes: InstSimplify turns a number `===` into `FEqualInst`, which
ISel emits as `StrictEq`/`StrictNeq` or `JStrictEqualLong`
(lib/BCGen/HBC/ISel.cpp:2358-2362, :2400-2406), and every `CondBranch`
becomes `JmpTrue`/`JmpFalse` whatever the condition's type
(ISel.cpp:1641-1657).

Static Hermes already inlines `===` (`_sh_ljs_strict_equal_inline`,
include/hermes/VM/static_h.h:1096-1117) and typeof tests
(`_sh_ljs_typeof_is_inline`, :1440), but untyped conditions and `!` call
`_sh_ljs_to_boolean` (declared :961, defined Operations.cpp:3632) from
`generateCondBranchInst` (lib/BCGen/SH/SH.cpp:1981-1995) and
`UnaryBangInst` (:911-915); the latter even for a boolean-typed operand.

## Representation facts

Interpreter registers and SH locals are 64-bit NaN-boxed values in every
heap mode: the mode changes only the heap encoding
(`SHLegacyValue` is a 64-bit union, include/hermes/VM/sh_legacy_value.h:142-151;
boxed doubles are unboxed before they reach a register,
SmallHermesValue-inline.h:93-123). So in every mode:
- Doubles are the values below the first tag (`isDouble()`/`isNumber()`,
  HermesValue.h:348, :361: one unsigned compare).
- Equal numbers with different bits: only +0 and -0.
- Identical bits that are not equal: NaN (any NaN payload).
- Strings and BigInts with different cells can be equal; same-cell
  values of other tags are equal, different-cell ones are not.
- Truthiness from tag bits alone: undefined/null false, bool its bit,
  object/symbol true, number `m != 0 && m == m`. Strings need the length
  field and BigInts a compare. Bool and symbol share a tag
  (`HVTag_BoolSymbol`, sh_legacy_value.h:160) and are told apart only by
  the extended tag (:191); `_sh_ljs_get_bool` reads the payload bit
  without checking the type (:328).
- Input domain: the operands of these opcodes and SH sites are decoded
  JS values. A register can also hold Empty (TDZ, Interpreter.cpp:3153),
  a native value that looks like a double (HermesValue.h:203) or a
  RawHV32 root (SmallHermesValue.h:435), but the compiler never feeds
  those to `===`, a condition or `!`: Empty is checked by `ThrowIfEmpty`
  before use, and native and RawHV32 values never leave the runtime code
  that made them. The truthiness helpers send every tag they do not
  decide (Empty, Invalid, RawHV32, strings, BigInts) to `toBoolean`,
  which keeps today's asserts. The equality helper decides identical
  bits and differing tags itself, as `strictEqualityTest` does today
  (Operations.cpp:1326, which has no asserts for those tags either).

## Design

### Interpreter

Two inline functions in include/hermes/VM/Operations.h, next to the
out-of-line ones:

`inline bool strictEqualityTestInline(HermesValue x, HermesValue y)`:
1. raw bits equal → `!x.isDouble() || !std::isnan(x.getDouble())`;
2. both doubles → `x.getDouble() == y.getDouble()`;
3. tags differ, or the tag is neither string nor BigInt → false;
4. else `strictEqualityTest(x, y)`.

The order and cases are `_sh_ljs_strict_equal_inline`'s, which the
interpreter then matches.

`inline bool toBooleanInline(HermesValue v)`:
- double → `m != 0 && m == m`;
- by extended tag (`getETag()`): undefined/null → false, bool →
  `getBool()`, symbol and both object ETags → true;
- anything else (strings, BigInts, Empty, Invalid, RawHV32) →
  `toBoolean(v)`.

Uses: `JCOND_STRICT_EQ_IMPL`, `StrictEq`, `StrictNeq` call
`strictEqualityTestInline`; `JmpTrue`, `JmpTrueLong`, `JmpFalse`,
`JmpFalseLong`, `Not` call `toBooleanInline`.

`matchTypeOfIs`: its `types` operand is a run-time value in the
interpreter, so SH's constant folding does not carry over; the only
saving is the call. Move its body into Operations.h as an inline
function (keeping the out-of-line symbol for other callers), and keep
the move only if `branch-typeof.js` (roadmap Task 0) improves beyond
spread in the interpreter; otherwise drop it and record the numbers in
dz 01a26bb9-4935.

### Native backend

`static inline bool _sh_ljs_to_boolean_inline(SHLegacyValue v)` in
static_h.h, deciding the same cases as `toBooleanInline`: doubles by
`_sh_ljs_is_double`, the rest by extended tag (`_sh_ljs_get_etag`, so a
symbol is never read as a bool), and calling `_sh_ljs_to_boolean` for
everything else.

SH.cpp:
- `generateCondBranchInst`: an untyped condition uses
  `_sh_ljs_to_boolean_inline` unless `smallC`, which keeps
  `_sh_ljs_to_boolean` (the same choice `===` makes at SH.cpp:1132-1158).
- `UnaryBangInst`: a boolean-typed operand uses
  `_sh_ljs_bool(!_sh_ljs_get_bool(...))`; otherwise
  `_sh_ljs_to_boolean_inline`, or `_sh_ljs_to_boolean` under `smallC`.

## Safepoints

None of the new code allocates, throws or calls anything that can.
`strictEqualityTest` and `toBoolean` themselves do not allocate.

## Tests

- `test/hermes/strict-equality-edges.js`, run by `%hermes -O0` and
  `%hermes -O` and by `%shermes -O0 -exec` and `%shermes -O -exec`, all
  with `-Xes6-block-scoping`: a table of values built at run time in an
  array and read by index inside `"noinline"` functions (so neither
  inlining nor parameter constant propagation can fold the compares,
  Inlining.cpp:554, FuncSigOpts.cpp:161): NaN, `-NaN` computed at run
  time (its sign is not guaranteed; the unit test below pins both
  signs), +0, -0, 1, equal strings in different cells (built by
  concatenation at run time), a string and an equal-looking number,
  equal BigInts in different cells, `0n`, two objects, one object
  twice, a symbol, `undefined`, `null`, `true`, `false`. Every pair, both
  orders, printed through `===` and `!==` in value form and in branch
  form, checked against `Object.is` with the +0/-0 and NaN exceptions
  spelled out. Truthiness of each value through `!v`, `if (v)` and
  `v ? 1 : 0`: -0, NaN, '', 'a', 0n, 1n, objects, symbols. A
  `-dump-bytecode` RUN line with FileCheck confirms the `-O` build
  executes `JStrictEqual`, `JStrictNotEqual`, `StrictEq`, `StrictNeq`,
  `JmpTrue`, `JmpFalse` and `Not`, and the Long forms
  (`JStrictEqualLong`, `JStrictNotEqualLong`, `JmpTrueLong`,
  `JmpFalseLong`) through branch
  bodies longer than 255 bytes (short bodies become short jumps,
  ISel.cpp:369).
- A unit test (unittests/VMRuntime) of `strictEqualityTestInline` and
  `toBooleanInline` on raw HermesValues that JS cannot produce in a
  register: positive and negative canonical NaNs (both bit patterns
  explicitly), positive NaNs with different payloads (Float64Array reads
  canonicalize NaN, JSTypedArray.h:285, HermesValue.h:272), checked
  against `strictEqualityTest` and `toBoolean`.
- `test/shermes/to-boolean-inline.js` (FileCheck on `-emit-c`): an
  untyped condition and an untyped `!` emit `_sh_ljs_to_boolean_inline`,
  both emit `_sh_ljs_to_boolean` under `-Xsmall-c`, and `!` of a
  boolean-typed value emits `_sh_ljs_get_bool` in both modes.
- The existing suite, including test/jit/strict-equal-matrix.js and
  test/jit/jmp-truthiness.js, whose `-Xjit=off` RUN lines exercise the
  interpreter in `HERMESVM_ALLOW_JIT=2` builds.
- Mutations (step E), each must fail the edges test:
  - drop the `isDouble` guard of the raw-equal case: NaN === NaN with
    identical bits returns true;
  - compare doubles by bits instead of value: 0 === -0 returns false;
  - number truthiness `m != 0` without the NaN test: NaN is truthy;
  - strings sent to the tag rule instead of out of line: '' is truthy.

## Measurement

Gate, per changed path (roadmap Task 0 micros, instructions and
cycles):
- interpreter: `strict-eq.js` and `branch-bool.js` improve beyond
  spread;
- native: `branch-bool.js` improves beyond spread; `strict-eq.js` and
  `branch-typeof.js` (unchanged paths) stay within spread;
- `matchTypeOfIs`: measured incrementally, a build with the equality
  and boolean changes against the same plus the typeof move, on
  `branch-typeof.js` in the interpreter; kept only if it improves
  beyond spread;
- interpreter loop growth: report the size of `Interpreter.cpp.o`'s
  text before and after; Octane and the React benchmarks within spread
  in the interpreter and the JIT.
dz 01a26bb9-48ff measured `JStrictEqual` at 29 instructions including
dispatch (Ibex 41), so the expected saving is the call, return and
prologue, smaller than the roadmap's "~20 instructions".

## Outcome (2026-12-16)

Measured against the gate (base: the tree before this work; same-path
Release trees, gaps/run.py 5 rounds; gate.py 9 rounds):

- Interpreter helpers kept. `branch-bool` 191.7 -> 182.1 instructions
  per iteration; `strict-eq` 342.6 -> 344.6 (no gain in the micro: the
  dispatch loop's code moves by 10-16 instructions per opcode from
  unrelated edits, as `branch-typeof` shows, 197.6 -> 181.6 with its
  code unchanged); Octane and React in the interpreter geomean +1.3%,
  with crypto, richards and the React benchmarks 3-5% faster beyond
  spread; the JIT neutral. `Interpreter.cpp.o` text 34235 -> 39262.
- `matchTypeOfIsInline`: dropped (branch-typeof slower with it).
- `_sh_ljs_to_boolean_inline`: dropped (no measurable gain: native
  `branch-bool` 116.0 -> 117.4 with it, but the base binary itself
  measured 116.0 and 117.4 in two runs, so the effect is within
  run-to-run noise; the gate requires a gain). Untyped conditions and `!` keep calling `_sh_ljs_to_boolean`;
  only a boolean-typed `!` now uses `_sh_ljs_get_bool`. The test is
  test/shermes/to-boolean-emission.js.
