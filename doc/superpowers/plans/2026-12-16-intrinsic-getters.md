# Intrinsic Getter Fast Path (Interpreter and Native) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Reads of `length`/`byteLength`/`byteOffset` on typed arrays,
`byteLength` on ArrayBuffer and DataView, `byteOffset` on DataView and
`size` on Map and Set skip the getter call in the interpreter and in
Static Hermes native code, with identical observable behaviour; string
`length` reads skip the out-of-line call where that pays.

**Architecture:** A runtime-wide validity record per getter group, keyed
to the parent cache epoch, says whether the realm's prototypes still
hold the original getters. A no-alloc helper,
`tryGetIntrinsicGetter`, classifies the receiver by cell kind and exact
root class and computes the value; the interpreter's and native code's
GetById miss paths call it. One epoch hole (in-place accessor
redefinition) is closed.

**Tech Stack:** C++17 (lib/VM, include/hermes/VM), Static Hermes C
emission (lib/BCGen/SH), GTest (unittests/VMRuntime), lit.

**Spec:** doc/superpowers/specs/2026-12-16-intrinsic-getters-design.md
(sections "Groups and their validity", "The fast path", "String
`length`", "Safepoints and exceptions", "Tests", "Measurement"). Roadmap
Task 2 in doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md. The JIT
tier (roadmap Task 3) is a separate plan.

Read the spec in full and `DESIGN-PRINCIPLES.md` before your task. Invoke
the `gc-safe-coding` skill before editing VM C++. Paths are relative to
the worktree root `/home/tmikov/work/hermes-ibex-gaps`. Never `git
stash`, `git reset --hard` or `git clean`; stage files by exact path.

## Global Constraints

- No observable behaviour change: values, exceptions, getter identity
  (`Object.getOwnPropertyDescriptor`), order of side effects.
- `tryGetIntrinsicGetter` and revalidation never allocate and are not
  safepoints (`NoAllocScope` in debug builds). Nothing new throws.
- Every hermes/hermesc/shermes command line passes
  `-Xes6-block-scoping`.
- Code style per CLAUDE.md: 80 columns, a doc comment on every
  declaration, copyright header on new files.
- Builds that must pass `check-hermes`: `cmake-build-asan` (Debug ASan,
  JIT 2), `cmake-build-release` (HV64), `cmake-build-release-hv32`
  (HV32), `cmake-build-boxed` (boxed doubles, JIT 2). The controller
  runs the full suites; implementers run the tests named in their task.
- Run single lit tests with `/tmp/claude-1000/ibexgaps/lit.sh <build
  dir> <test path>...` (the tree's `check-hermes` lit command, limited
  to the given paths). lit joins RUN lines with `&&`: to show which RUN
  line a mutation fails, run the lines one at a time.
- Statistics compile to no-ops without `HERMES_SLOW_DEBUG`; counter
  tests carry `REQUIRES: slow_debug` and run in the ASan build.
- Detaching an ArrayBuffer in tests: `HermesInternal.detachArrayBuffer`
  with `-Xhermes-internal-test-methods` (shermes:
  `-Wx,-Xhermes-internal-test-methods`, test/hermes/DataView.js:8-10).

## Review Focus

1. A prototype, getter or instance changed after the group was found
   valid (any mutation path, including dictionary-mode prototypes and
   in-place accessor redefinition): the next read sees the new value.
   Task 1's unit tests and Task 2's case files.
2. A receiver whose getter would throw (DataView on a detached buffer)
   or would run on a different receiver (`super.length` in native
   code): same exception as today. Task 2.
3. An invalid group must not stay invalid forever when the prototypes
   are restored (recovery), and must not revalidate on every read
   while it stays invalid. Task 1.
4. A typed-array kind other than Uint8Array (Float16, BigInt64,
   Uint8Clamped): same values. Task 2's value test covers all 12.
5. Strings with the uniqued or hashed flag bits set: native
   `_sh_ljs_string_length` must mask them. Task 3.

---

### Task 1: Validity record, revalidation and the epoch fix

**Files:**
- Create: `include/hermes/VM/IntrinsicGetters.h`,
  `lib/VM/IntrinsicGetters.cpp` (add to `lib/VM/CMakeLists.txt`),
  `unittests/VMRuntime/IntrinsicGettersTest.cpp` (add to
  `unittests/VMRuntime/CMakeLists.txt`).
- Modify: `include/hermes/VM/Runtime.h` (the two epoch arrays),
  `lib/VM/JSObject.cpp:3661-3663` (bump), `lib/VM/JSLib/GlobalObject.cpp`
  (mark prototypes at the end of `initGlobalObject`),
  `include/hermes/VM/HiddenClass.h` / `lib/VM/HiddenClass.cpp`
  (shared no-alloc lookup), `lib/VM/JIT/JitHandlers.cpp:696-711` (use
  it).

**Interfaces:**
- Produces:
  - `enum class IntrinsicGetterGroup : uint8_t { TypedArray,
    ArrayBuffer, DataView, Map, Set, _count };`
  - In `Runtime` (public, doc-commented):
    `uint64_t intrinsicGetterValidEpoch_[(size_t)IntrinsicGetterGroup::_count]`
    and `uint64_t intrinsicGetterCheckedEpoch_[...]`, both zeroed.
  - `bool intrinsicGetterGroupValid(Runtime &runtime,
    IntrinsicGetterGroup g)`: the state machine of the spec (fast check,
    else revalidate once per epoch). No allocation.
  - `static bool HiddenClass::findOwnPropertyNoAlloc(HiddenClass *clazz,
    PointerBase &base, SymbolID name, NamedPropertyDescriptor &desc)`:
    `chainClassLookup`'s body (tryFindPropertyFast, then
    findPropertyNoAlloc); `chainClassLookup` calls it.
- Revalidation of a group (spec table): each holder has an own accessor
  named N whose `PropertyAccessor`'s getter is a `NativeFunction` with
  the expected function pointer (`typedArrayPrototypeLength` etc., which
  must be made visible to IntrinsicGetters.cpp through a header
  declaration if they are `static`); for TypedArray also each of the 12
  per-kind prototypes has no own `length`/`byteLength`/`byteOffset` and
  its parent is `typedArrayBasePrototype`.
- Marking: at the end of `initGlobalObject`, `setCachedUsingEpoch` on
  `typedArrayBasePrototype`, the 12 per-kind prototypes,
  `arrayBufferPrototype`, `dataViewPrototype`, `mapPrototype`,
  `setPrototype`.
- The bump: in `JSObject::updateOwnProperty`'s `dpFlags.isAccessor()`
  branch, after the slot write, `runtime.incParentCacheEpoch()` when
  `selfHandle->isCachedUsingEpoch(runtime)`.

- [ ] **Step 1: Write `IntrinsicGettersTest.cpp`** (a
  `RuntimeTestFixture` test; run JS with `runtime.run(code,
  "source/url", flags)` with default `CompileFlags`, and `EXPECT_EQ(...,
  ExecutionStatus::RETURNED)`, as unittests/VMRuntime/StaticBuiltinsTest.cpp:103
  does; `runtime` is a reference member). Build and run it with
  `cmake --build cmake-build-asan --target HermesVMRuntimeTests` and
  `cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests
  --gtest_filter='IntrinsicGetters*'`. Cases:
  - fresh runtime: all five groups valid;
  - `Object.defineProperty(Uint8Array.prototype, "length", {get(){return
    7}, configurable: true})`: TypedArray invalid, the other four valid;
  - delete that property: TypedArray valid again (recovery);
  - in-place redefinition: record `getFullParentCacheEpoch()`, run
    `Object.defineProperty(Object.getPrototypeOf(Uint8Array.prototype),
    "length", {get(){return 42}})`, the epoch increased, and TypedArray
    is invalid (**fails without the bump**);
  - `Object.setPrototypeOf(Int16Array.prototype, {})`: TypedArray
    invalid;
  - Map.prototype's `size` getter installed as `Set.prototype.size`
    (`Object.defineProperty(Set.prototype, "size",
    Object.getOwnPropertyDescriptor(Map.prototype, "size"))`): Set
    invalid, Map valid;
  - dictionary mode, each case on a fresh runtime: put the holder in
    dictionary mode first (add then delete 100 properties), call
    `intrinsicGetterGroupValid` (valid), then one mutation, then
    the expected state (invalid unless stated): (a) replace `Map.prototype.size` in place; (b) delete `size`;
    (c) `Object.defineProperty(Map.prototype, "size", {enumerable:
    true})` (a flag update that keeps the getter): the epoch moves, one
    revalidation, and the group is **valid** again (validity does not
    depend on the enumerable/configurable flags); (d) on `Int8Array.prototype` in
    dictionary mode, add an own `length`; (e) on it,
    `Object.setPrototypeOf(Int8Array.prototype, Object.prototype)` (a
    dictionary parent change);
  - checked-epoch: with a group invalid and no epoch change, a second
    and third `intrinsicGetterGroupValid` call do not revalidate:
    `Runtime::intrinsicGetterRevalidations_` (a `uint64_t` counter,
    incremented by each revalidation, public and doc-commented) does not
    move; after an epoch bump the next call revalidates once (+1).
- [ ] **Step 2: Build `HermesVMRuntimeTests` (asan) and run the test;
  expected: compile failure (no header).**
- [ ] **Step 3: Implement the record, revalidation, marking, bump and
  the shared lookup.**
- [ ] **Step 4: The test passes; `JitChainWalkTest` still passes.**
- [ ] **Step 5: Mutations, each must fail a test:** remove the bump;
  skip marking `Int16ArrayPrototype`; compare the getter by group only
  (any intrinsic getter accepted); drop the checked-epoch shortcut
  (revalidate whenever invalid).
- [ ] **Step 6: Commit.**

### Task 2: The fast path in the interpreter and native code

**Files:**
- Modify: `include/hermes/VM/IntrinsicGetters.h`,
  `lib/VM/IntrinsicGetters.cpp`, `lib/VM/Interpreter-slowpaths.cpp`
  (statistic and the call before :1563), `lib/VM/StaticH.cpp:1127`
  (`getByIdWithReceiverCore_RJS`).
- Create: `test/hermes/intrinsic-getters/` case files (below).

**Interfaces:**
- Consumes: Task 1's `intrinsicGetterGroupValid`.
- Produces: `bool tryGetIntrinsicGetter(Runtime &runtime, JSObject *obj,
  SymbolID name, HermesValue &result, IntrinsicGetterHit *hit =
  nullptr)` (it increments `NumGetByIdIntrinsic`, a
  `HERMES_SLOW_STATISTIC` defined in IntrinsicGetters.cpp, on every
  hit, so interpreter, native and JIT-miss hits all count) where `struct IntrinsicGetterHit { IntrinsicGetterGroup
  group; CellKind kind; }` reports what served the read (the JIT plan
  consumes it). Classification by cell kind, then exact root class
  (`runtime.class<Kind>`; typed arrays via a switch generated from
  TypedArrays.def), name (`Predefined::length`, `byteLength`,
  `byteOffset`, `size`), group validity, value as the spec's "Their
  values" (DataView detached: return false).
- Native hook: in `getByIdWithReceiverCore_RJS`, for an object source
  equal to the receiver, after the own/proto cache checks and before
  `getNamedWithReceiver_RJS`.

Two files per case in `test/hermes/intrinsic-getters/`:
- `<case>.js`, unconditional (runs on every build): `// RUN: %hermes
  -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s` and
  `// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck
  --match-full-lines %s` (detach cases add the internal-test-methods
  flags).
- `<case>-stats.js`, `// REQUIRES: slow_debug`, which runs the case file
  (`%S/<case>.js`) with `%hermes -Xes6-block-scoping -O -stats ... 2>&1
  | %FileCheck --check-prefix=STAT %s`, checking the exact
  `NumGetByIdIntrinsic` count derived in writing (reads before the
  mutation, plus any after it while the group is valid) and the exact
  `NumGetByIdAccessor` count, also derived in writing, counting only
  ordinary interpreter GetById accessor reads (the counter is
  incremented only there, Interpreter-slowpaths.cpp:1567; `super` reads,
  :1685, and native/JIT-miss reads, StaticH.cpp:1213, do not count):
  the getter reads that fall back after the mutation or come from a
  subclass instance, plus any accessor reads the test's own code makes;
  before the change it equals the total number of interpreter getter
  reads, so the STAT line fails today. The `-Xjit=force` RUN line
  checks only `NumGetByIdIntrinsic`, with the same count. Where `REQUIRES: jit` also
  holds (the asan build has JIT 2), a second RUN line with
  `-Xjit=force` checks the same count: JIT code's misses reach
  `_sh_ljs_get_by_id_rjs` (JitHandlers.cpp:1070-1072), the native hook,
  so this proves the native hook serves reads (put it in
  `<case>-stats-jit.js` with `REQUIRES: slow_debug, jit` if one file
  cannot hold both requirements).
Cases:
- `values.js`: every (group, name) on: a view at an offset, a
  zero-length view, a zero-size buffer, each of the 12 kinds; Map/Set
  after adds and deletes.
- `own-length-instance.js`, `setprototypeof-instance.js`,
  `subclass-instance.js` (no fast hits for the subclass reads).
- `redefine-in-place.js` (getter returning 42 on
  `%TypedArray%.prototype`), `shadow-<Kind>.js` for each of the 12 kinds (own
  `length` on that kind's prototype only, in a fresh run; the
  `-stats` file proves fast hits for that kind before the mutation;
  reads of other kinds stay correct after it), `proto-null.js`
  (`setPrototypeOf(Uint8Array.prototype, null)` → `undefined`),
  `delete-size.js`, `size-getter-swapped.js` (TypeError, as today),
  `recovery.js` (delete then re-add the original descriptor; the STAT
  count shows hits resumed), `freeze-seal.js`, and the dictionary cases
  `dict-replace.js`, `dict-delete.js`, `dict-flags.js`,
  `dict-shadow.js`, `dict-parent.js` mirroring Task 1's (a)-(e): each
  puts the holder into dictionary mode, then reads in a loop (fast hits
  proven by its `-stats` file), then mutates, then reads.
- `detached.js`: typed array 0, ArrayBuffer 0, DataView TypeError.
- `super-length.js`: `({__proto__: new Uint8Array(3), f() { return
  super.length; }}).f()` throws TypeError in both engines.

- [ ] **Step 1: Write the case files.** Values from today's build are
  the expected output (run each without the change; all pass); the STAT
  lines fail today (no statistic).
- [ ] **Step 2: Run them; expected: value RUN lines pass, STAT lines
  fail.**
- [ ] **Step 3: Implement `tryGetIntrinsicGetter`, the statistic and
  both call sites.**
- [ ] **Step 4: All case files pass in `cmake-build-asan` (all files)
  and in `cmake-build-release` (the `-stats` files are skipped there by
  their `REQUIRES`).**
- [ ] **Step 5: Mutations, each must fail a case file (run lit RUN lines
  one at a time to name the failing one):** drop the epoch compare (use
  validity without the epoch); drop Task 1's bump; remove the native
  hook (a `-stats-jit` count must fail); native hook without the
  receiver == source test; DataView detached returning 0; compare only
  the group, not the name.
- [ ] **Step 6: Commit.**

### Task 3: String `length` (measure or drop)

**Files:**
- Modify: `lib/VM/Interpreter.cpp` (`GET_BY_ID_IMPL`, the three
  `GetById` expansions only), `include/hermes/VM/sh_mirror.h`,
  `include/hermes/VM/static_h.h`, `include/hermes/VM/StringPrimitive.h` (an `inline void
  StringPrimitive::staticAsserts()` holding the mirror `static_assert`s,
  the pattern of `HiddenClass::staticAsserts`,
  include/hermes/VM/HiddenClass.h:963-1024; it can read the protected
  `lengthAndFlags_` and `LENGTH_MASK`), `lib/BCGen/SH/SH.cpp:1511` (`generateLoadPropertyInst`).
- Create: `test/shermes/string-length-inline.js`.

**Interfaces:**
- Produces: `static inline uint32_t _sh_ljs_string_length(SHLegacyValue
  v)` (precondition: v is a string): loads the mirrored
  `lengthAndFlags_` and masks bits 31 and 30;
  `static_assert`s that the mirror offset and mask equal
  `StringPrimitive`'s.
- SH emission at a `length` site, unless `smallC`:
  `_sh_ljs_is_string(x) ? _sh_ljs_double(_sh_ljs_string_length(x)) :
  _sh_ljs_get_by_id_rjs_inline(...)`.

- [ ] **Step 1: Write `test/shermes/string-length-inline.js`:** a
  FileCheck on `-emit-c` that a `.length` site emits
  `_sh_ljs_string_length` and a `.foo` site does not; under
  `-Xsmall-c` neither does; and an `-exec` run printing the lengths of
  a uniqued literal, a string used as a property key (hashed), a
  concatenated string, a UTF-16 string, and `"".length`.
- [ ] **Step 2: Run it; expected: the emit-c checks fail.**
- [ ] **Step 3: Implement the interpreter check and the SH emission.**
- [ ] **Step 4: The test passes; the existing string tests pass.**
- [ ] **Step 5: Mutation: drop the mask; the `-exec` lengths must be
  wrong.**
- [ ] **Step 6 (controller): Measure** with `python3
  benchmarks/bench-runner/resource/test-suites/micros/gaps/run.py
  --build <before-build> --build cmake-build-release --mode interp
  --mode native --rounds 5
  benchmarks/bench-runner/resource/test-suites/micros/gaps/string-length.js`
  (`<before-build>` is a Release tree at Task 2's commit). Keep each
  half only if it saves at least 30 instructions per read in its mode;
  otherwise remove that half and its test lines. Record the numbers in
  the commit message.
- [ ] **Step 7: Commit.**

### Task 4: Gate and issue

**Files:** Modify `dz/issues/01a26bb9-48d9-740e-a359-aad381920bd3.md`
(with `dz comment`).

- [ ] **Step 1 (controller): `check-hermes` on the four builds.**
- [ ] **Step 2 (controller): Measure** the getter micros
  (`getter-ta-length`, `getter-ta-bytes`, `j7-ta-sum`,
  `getter-arraybuffer`, `getter-dataview`, `getter-map-size`,
  `getter-set-size`, `string-length`) in interp, jit and native, before vs after; Octane
  and the React benchmarks within spread (roadmap measurement rules).
- [ ] **Step 3: Comment the numbers on dz 01a26bb9-48d9, including the
  string-length keep/drop numbers per mode; commit.**
