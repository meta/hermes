# Inline Strict Equality and Boolean Tests Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The interpreter decides `===`/`!==`, truthiness and (if it
pays) typeof tests inline for the common cases; Static Hermes native
code decides truthiness inline for untyped conditions and `!`.

**Architecture:** Two inline functions in
include/hermes/VM/Operations.h, `strictEqualityTestInline` and
`toBooleanInline`, used by the interpreter's opcodes, falling back to
the existing out-of-line functions for strings and BigInts; a matching
`_sh_ljs_to_boolean_inline` in static_h.h emitted by SH.cpp.

**Tech Stack:** C++17 (lib/VM, include/hermes/VM), Static Hermes C
emission (lib/BCGen/SH), GTest (unittests/VMRuntime), lit.

**Spec:** doc/superpowers/specs/2026-12-16-inline-equality-boolean-design.md.
After measurement, `_sh_ljs_to_boolean_inline` (Task 2) and the
inline matchTypeOfIs (Task 3) were dropped; see the spec's Outcome.
Roadmap Task 4 in doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md.

Read the spec in full and `DESIGN-PRINCIPLES.md` before your task. Invoke
the `gc-safe-coding` skill before editing VM C++. Paths are relative to
the worktree root `/home/tmikov/work/hermes-ibex-gaps`. Never `git
stash`, `git reset --hard` or `git clean`; stage files by exact path.

## Global Constraints

- No observable behaviour change, in every heap mode.
- The equality helper's order is the spec's (raw-equal and not a NaN;
  both doubles by value; differing tags or not string/BigInt → false;
  else `strictEqualityTest`). The truthiness helpers decide doubles,
  undefined, null, bool, symbol and both object ETags by extended tag,
  and send everything else to the out-of-line function.
- SH emits the inline variants only when `!options_.smallC`.
- Every hermes/hermesc/shermes command passes `-Xes6-block-scoping`.
- Code style per CLAUDE.md: 80 columns, doc comments, copyright headers.
- Run single lit tests with `/tmp/claude-1000/ibexgaps/lit.sh <build
  dir> <test path>...`; run RUN lines one at a time to name the line a
  mutation fails.
- Builds that must pass `check-hermes` (run by the controller):
  `cmake-build-asan`, `cmake-build-release`, `cmake-build-release-hv32`,
  `cmake-build-boxed`.

## Review Focus

1. NaN (any sign) compared with itself in a register: `===` false. Task
   1's tests.
2. +0 against -0 across cells: `===` true; truthiness of -0 false. Task
   1.
3. A symbol in a condition: truthy (bool and symbol share a tag). Tasks
   1 and 2.
4. The Long jump forms and `Not`: decided the same as the short forms.
   Task 1's bytecode-checked test.
5. `-Xsmall-c`: emits only the out-of-line calls. Task 2.

---

### Task 1: Interpreter

**Files:**
- Modify: `include/hermes/VM/Operations.h` (the two inline functions),
  `lib/VM/Interpreter.cpp` (`JCOND_STRICT_EQ_IMPL` :1020-1028,
  `StrictEq`/`StrictNeq` :2913-2924, `JmpTrue`/`JmpFalse` and Long
  forms :2406-2433, `Not` :2925).
- Create: `test/hermes/strict-equality-edges.js`,
  `unittests/VMRuntime/InlineEqualityTest.cpp` (add to the
  CMakeLists).

**Interfaces:**
- Produces: `inline bool strictEqualityTestInline(HermesValue x,
  HermesValue y)` and `inline bool toBooleanInline(HermesValue v)` in
  `Operations.h`, doc-commented with the spec's case list.

- [ ] **Step 1: Write the unit test:** for a list of raw HermesValues —
  positive canonical NaN, negative canonical NaN (bit patterns written
  out), positive NaNs with two other payloads, +0, -0, 1, true, false,
  undefined, null — every pair: `strictEqualityTestInline` equals
  `strictEqualityTest`; every value: `toBooleanInline` equals
  `toBoolean`. Also strings and BigInts made in the runtime (equal
  contents, different cells), and a symbol.
- [ ] **Step 2: Write `test/hermes/strict-equality-edges.js`:** the
  spec's value table built at run time into an array, read by index in
  `"noinline"` functions; every pair in both orders through `===` and
  `!==` in value form and branch form, and every value through `!v`,
  `if (v)` and `v ? 1 : 0`, printed; branch bodies padded past 255
  bytes in one variant of each branch function so `JStrictEqualLong`,
  `JStrictNotEqualLong`, `JmpTrueLong`, `JmpFalseLong` are emitted. RUN
  lines: `%hermes -O0`, `%hermes -O`, `%shermes -O0 -exec`,
  `%shermes -O -exec`, all `-Xes6-block-scoping`, one shared CHECK
  output; and `%hermesc -O -Xes6-block-scoping -dump-bytecode` with a
  BC prefix checking each of `JStrictEqual`, `JStrictNotEqual`,
  `StrictEq`, `StrictNeq`, `JmpTrue`, `JmpFalse`, `Not` and the four
  Long forms appear. Oracle (spec, Tests): each `===` result is checked
  in the test itself against `Object.is(a, b)` with the two exceptions
  spelled out (+0/-0 equal, NaN unequal), each `!==` against its
  negation, and each truthiness result against a table in the test;
  the test counts mismatches (printing each one) and ends with
  `bad <mismatches> done <count>`, so CHECK is `bad 0 done <n>` with n
  derived in writing (the form of test/jit/strict-equal-matrix.js:50-59,
  :143-144).
- [ ] **Step 3: Run both; expected: the unit test fails to compile
  (no inline functions); the lit test passes on today's build.** Unit
  test: `cmake --build cmake-build-asan --target HermesVMRuntimeTests`,
  then `cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests
  --gtest_filter='InlineEquality*'`.
- [ ] **Step 4: Implement the two functions and switch the opcodes.**
- [ ] **Step 5: Both tests pass; also test/jit/strict-equal-matrix.js
  and test/jit/jmp-truthiness.js in `cmake-build-asan`.**
- [ ] **Step 6: Mutations, each must fail the lit edges test (not only
  the unit test: the edges test failing is what proves the interpreter
  opcodes call the new helpers; run its RUN lines one at a time and
  name the failing ones):** drop the `isDouble`/NaN guard of the
  raw-equal case; compare doubles by bits; number truthiness without
  the NaN test; strings decided by tag (always true); `getBool()`
  applied to the shared bool/symbol tag.
- [ ] **Step 7: Commit.**

### Task 2: Static Hermes

**Files:**
- Modify: `include/hermes/VM/static_h.h` (next to `_sh_ljs_to_boolean`
  :961), `lib/BCGen/SH/SH.cpp` (`generateCondBranchInst` :1981-1995,
  `UnaryBangInst` :911-915).
- Create: `test/shermes/to-boolean-inline.js`.

**Interfaces:**
- Consumes: Task 1's case list (same decisions).
- Produces: `static inline bool _sh_ljs_to_boolean_inline(SHLegacyValue
  v)`.

- [ ] **Step 1: Write `test/shermes/to-boolean-inline.js`:** FileCheck
  on `%shermes -Xes6-block-scoping -O -emit-c -o - %s` (`-o -` sends
  the C to stdout, as test/shermes/strict-equal-inline-fastpath.js:8-9
  does): an untyped `if (v)` and
  an untyped `!v` emit `_sh_ljs_to_boolean_inline`; with `-Xsmall-c`
  both emit `_sh_ljs_to_boolean`; `!` of a boolean-typed value (e.g.
  `!(a === b)`) emits `_sh_ljs_get_bool` in both modes. Plus an `-exec`
  RUN printing the truthiness of the spec's values (symbol included).
- [ ] **Step 2: Run it; expected: the emit-c checks fail.**
- [ ] **Step 3: Implement the helper and the emission.**
- [ ] **Step 4: The test and test/hermes/strict-equality-edges.js
  (shermes lines) pass; the existing test/shermes suite passes.**
- [ ] **Step 5: Mutations:** the helper reads the bool bit for symbols
  (the `-exec` output must change); the emission ignores `smallC`.
- [ ] **Step 6: Commit.**

### Task 3: `matchTypeOfIs` inline (measure or drop)

**Files:** Modify `include/hermes/VM/Operations.h`,
`lib/VM/Operations.cpp:96`, `lib/VM/Interpreter.cpp` (`TypeOfIs`
:3028, `JmpTypeOfIs` :3261).

- [ ] **Step 1: Move `matchTypeOfIs`'s body into an inline
  `matchTypeOfIsInline` in Operations.h; the out-of-line function calls
  it; `TypeOfIs` and `JmpTypeOfIs` call the inline one.**
- [ ] **Step 2: test/hermes/typeof-check.js and the existing suite
  pass.**
- [ ] **Step 3: Commit (the candidate).**
- [ ] **Step 4 (controller): Measure** in the interpreter, a Release
  tree at Task 2's commit (`<before>`) against `cmake-build-release`
  at this commit: `python3
  benchmarks/bench-runner/resource/test-suites/micros/gaps/run.py
  --build <before> --build cmake-build-release --mode interp --rounds 5
  benchmarks/bench-runner/resource/test-suites/micros/gaps/branch-typeof.js`.
  Keep the commit only if `branch-typeof` improves beyond spread;
  otherwise `git revert` it and record the numbers in the ledger and
  the Task 4 issue comment.

### Task 4: Gate and issues (controller)

- [ ] **Step 1: `check-hermes` on the four builds.**
- [ ] **Step 2: Measure per the spec's gate:** interpreter `strict-eq`
  and `branch-bool` beyond spread; native `branch-bool` beyond spread,
  `strict-eq` and `branch-typeof` within; `Interpreter.cpp.o` text size
  before and after; Octane and the React benchmarks within spread in
  the interpreter and the JIT.
- [ ] **Step 3: Comment the numbers on dz 01a26bb9-48ff and
  01a26bb9-4935 (`dz comment`); commit.**
