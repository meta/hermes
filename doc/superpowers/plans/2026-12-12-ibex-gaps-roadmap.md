# Ibex gaps: sound interpreter improvements — Roadmap Plan

> **For agentic workers:** this is a roadmap. Each task below is one work
> item, executed as its own plan-review-build-squash cycle (spec, plan,
> reviews, subagent-driven implementation, Codex review, one squashed
> commit). REQUIRED SUB-SKILL per task: plan-review-build-squash, which uses
> superpowers:subagent-driven-development. Steps use checkbox (`- [ ]`)
> syntax for tracking.

**Goal:** Close the gaps between the Hermes interpreter and Ibex that a
conformant engine can close without redesigning the VM, measured on
realistic code, not on Ibex's tuned workloads, and carry each one to the
JIT and the Static Hermes native backend wherever it applies.

**Architecture:** Additions at existing seams: fast paths in existing
interpreter, native (Static Hermes) and runtime slow paths, an out-of-line
extension of the read property cache, shared by the interpreter, the JIT
and native code, that leaves the entry layout they read unchanged, two register-allocation and code-motion improvements in the
compiler, two opcode/ABI changes, and
startup trims. No change to the value representation, object model, GC
algorithm, frame layout or environments.

**Tech Stack:** C++17 VM (lib/VM), Hermes compiler (lib/IR, lib/Optimizer,
lib/BCGen), x86-64 and arm64 baseline JITs (lib/VM/JIT), lit and GTest.

**Spec:** the dz issues on branch `ibex-gaps`. Tracker 01a26bb9-48c7 (the
audit, realistic-variant ratios, unsound Ibex transformations to avoid);
per item 01a26bb9-48d9 (typed-array length and accessors), -48eb (read
cache), -48ff (allocation), -4912 (closure class bug), -4923
(generators), -4935 (schema/JSON), -4949 (loop/call codegen), -495c
(boot), -4981 (regex prefilter and replace), -496f (initial heap). Each item's spec
argues from its issue and must re-read the code it cites.

## Global Constraints

- Block scoping is always on: every hermes and hermesc command line in
  specs, tests, benchmarks and IR/bytecode investigations passes
  `-Xes6-block-scoping`. The off default is legacy. The measurements in
  the dz issues were taken without it; Task 0 re-baselines with it on,
  and each item's spec re-checks the claims it inherits.
- Every item's spec and plan applies `DESIGN-PRINCIPLES.md` (cite
  file:line for every claim about existing code; list safepoints; try to
  build the counterexample before calling a check unnecessary; every test
  states what it fails on).
- Conformance: nothing in this roadmap may change observable behaviour.
  Do not adopt any Ibex transformation the tracker lists as unsound
  (read merging by syntactic facts, inlining script-level functions,
  hoisting `.length` out of loops by syntactic facts, typing through
  helper patterns, unguarded typed-array length, own `next` on generator
  objects).
- JIT changes land on x86-64 and arm64 in the same commit.
- The Static Hermes native backend gets the same optimizations in the
  same commit wherever they apply: its emitted C (lib/BCGen/SH/SH.cpp),
  the inline helpers in include/hermes/VM/static_h.h, and their
  out-of-line halves in lib/VM/StaticH.cpp. Each task has a "Native
  backend" part that states the change, or why there is none. There is
  no SH ABI version (static_h.h has none), so native units are built
  against the runtime of the same tree; a helper whose signature
  changes gets a new name, and the old one stays while the JIT or
  other callers use it. Native tests go in test/shermes/
  (`%shermes -exec`, `REQUIRES: shermes`), and the command-line rules
  for hermes apply to shermes too.
- Every item passes `check-hermes` on the ASan Debug build, the Release
  HV64, HV32 and boxed-double (`HERMESVM_HEAP_HV_MODE=HEAP_HV_BOXED`)
  builds, and the arm64 JIT suite under qemu when it touches the JIT.
- VM C++ follows the `gc-safe-coding` skill. No `LocalsRAII` live across
  a call that can longjmp (`_sh_throw_current`).
- No task bumps `BYTECODE_VERSION`
  (include/hermes/BCGen/HBC/BytecodeVersion.h:23): the bytecode version
  is bumped once per release, not per change, even when a task changes
  the bytecode format.
- Measurement: precompiled bytecode from each build's own
  `hermesc -O -emit-binary`, medians of 9 with the build order rotated,
  samples gated on other-CPU load from /proc/stat (limit about 1.6
  cores), spreads reported. Micro-benchmarks are compared in
  instructions and min-of-5 cycles. Both builds are measured the same
  way (both pinned or both unpinned; see dz 01a26bb9-4993). Items with
  a native part also compile their target micros with `shermes -O` and
  compare them the same way.
- Gate for every item: its target benchmarks improve beyond spread, and
  Octane (16) plus the six React benchmarks stay within spread.
- Commits: one squashed commit per item on `ibex-gaps`, message <= 72
  columns, code in ``` fences, Co-Authored-By trailer; the item's dz
  issue is commented or closed in the same commit. Never push.

## Review Focus

1. **Mutation after caching.** A prototype, getter or `next` is changed
   after a fast path or cache entry was recorded (`Object.setPrototypeOf`,
   `defineProperty` replacing an accessor in place with the same flags:
   `JSObject::updateOwnProperty` replaces the class only when the flags
   change (lib/VM/JSObject.cpp:3638-3644) and otherwise writes the slot
   in place (:3654-3663), so the parent cache epoch, bumped only by
   `updateClass` (include/hermes/VM/JSObject.h:1469-1470) and `setParent`
   (lib/VM/JSObject.cpp:367), does not move). Expected: the next read
   sees the new value. Owned by Tasks 2, 3, 5, 6, 12, 13, 16.
2. **GC during or between uses of cached data.** A collection moves or
   frees a class or string a template or cache refers to. Expected: no
   stale pointer, the cache revalidates or is cleared. Owned by Tasks 1,
   5, 6, 8, 9, 13; their tests also run on a
   `HERMESVM_SANITIZE_HANDLES=ON` build.
3. **Representation edges.** HV32 boxed doubles in literal templates,
   UTF-16 strings in concat, JSON and regex fast paths, strings at the
   size boundaries. Expected: same results as the slow path. Owned by
   Tasks 7, 8, 9, 13, 14, 15, 16, 19.
4. **Exceptions and re-entry through a fast path.** A getter that throws,
   a generator resumed while running, `gen.next.call({})`, a reviver or
   replacer that mutates its input. Expected: the same exception and
   order of side effects as today. Owned by Tasks 2, 6, 12, 13, 14, 16.
6. **Tier agreement.** The interpreter, the JIT's miss path and JIT
   seeding read the same ways. A shape learned in the interpreter and
   invalidated before or after tier-up (a class transition, an epoch
   bump, a GC that frees a way's class) must neither be emitted as live
   nor read as a hit. Owned by Tasks 5, 6.
5. **Debuggability.** `Error.stack`, the debugger's step and async stack
   traces through a generator called directly, and source locations of
   moved instructions. Expected: no frames lost or misattributed except
   as the item's spec states and tests. Owned by Tasks 10, 11, 12.

## Out of scope (dramatic or unsound)

- Flat closures that copy captured values (environment redesign).
- Parameters as callee registers (frame layout), 32-bit shape ids in
  object headers, a stop-the-world GC, heap snapshots or lazy JSLib.
- Ibex's compiler facts (whole-file syntactic proofs) and its 4x unroll.
- Literal-field forwarding: sound but, per the audit, it pays only on
  the benchmark's guard shape; revisit after Task 8 if profiles show it.
- CLI-only boot items (static libstdc++, skipping teardown at exit).
- Turning on per-iteration `let` bindings by default (a semantic change
  of its own; tracked separately).
- The default initial heap size: a policy decision, see "Decisions for
  the user".

## Order and estimates

| # | item | dz | estimate (inferred unless marked) |
|---|---|---|---|
| 0 | benchmark set (done) | tracker | - |
| 1 | closure hidden-class regression (done) | 4912 | measured: 482 -> 356 instrs per closure |
| 2 | intrinsic getter fast path + string length (interpreter, native) (done) | 48d9 | typed-array length 470 -> ~35 instrs |
| 3 | same in the JIT (done) | 48d9 | same, in JIT code |
| 4 | inline strict equality and boolean tests (done) | 48ff, 4935 | ~20 instrs per `===` |
| 5 | polymorphic read cache, shared with the JIT and native code | 48eb | j1 2/4-shape ~3.45 -> ~2.3 ms; JIT: fewer declines and recompiles |
| 6 | chain and accessor entries, shared with the JIT and native code | 48d9, 4923 | ~260 instrs per getter read; ~60 cycles per `gen.next` |
| 7 | short string concat (done) | 48ff, 4935 | measured: ~121-131 instrs saved per concat, all three engines |
| 8 | object literal templates | 48ff, 4935, 4923 | obj4 ~123 -> ~75 cycles |
| 9 | array literal templates | 48ff | arr4 ~118 -> ~80 cycles |
| 10 | loop-exit phi takes the loop register (done, 93e504598 upstream) | 4949 | the latch `Mov` is gone |
| 11 | hoist loop-invariant frame loads | 4949 | call loops -8..-10% (measured by patching) |
| 12 | generators: state order + direct `next` | 4923 | ~150 cycles per round trip |
| 13 | fused increment-compare-branch | 4949 | ~4.5 cycles per counted-loop iteration |
| 14 | JSON.parse key prediction (done) | 4935 | measured: json-parse -32%, j3 parse -31% instrs |
| 15 | JSON.stringify narrow output and key cache | 4935 | stringify -25..35% |
| 16 | String.prototype.replace fast path (unmodified RegExp, string replacement) | 4981 | Octane RegExp groups B+C: at most -7.2 of 56.1 Mcyc; j6 3.38x |
| 17 | boot trims, runtime side (done; init-lock item dropped) | 495c | measured: boot -15.6% instrs, -31 faults, -0.14..0.36 ms |
| 18 | boot trims, Hades side (done: lazy thread; JSI and mark-bit items dropped) | 495c | measured: boot -0.1..0.16 ms task-clock, 1 thread instead of 2 |
| 19 | required-literal prefilter in lib/Regex (done) | 4981 | measured: Octane RegExp +62% interp, +76% JIT; group-A micro -96% instrs |
| 20 | large built-in objects built with one hidden class (done) | 495c | measured: boot -15.7% instrs (HV64), boot heap -65.8 KB, 942 -> 448 hidden classes |
| 21 | direct property adds for built-ins under construction (done) | 495c | measured: boot -10.6% instrs (HV64), -10.1% (HV32) |
| 22 | card boundary table filled in runs (done) | 495c | measured: boot -136k instrs (-9.8% HV64, -9.1% HV32); splay -0.18%, earley-boyer -0.05% instrs |

Task 19 is the largest Octane RegExp item (86% of the gap to Ibex) and
independent of the others; with Task 16 it covers groups A-C of dz
01a26bb9-4981's per-statement table. Tasks 14-19 change runtime code
that native code reaches through
the same functions, so their native part is a `%shermes -exec` run of
their tests. Tasks 0-4, 7, 10, 14 and 17-22 are done (measurements on the tracker and on dz 48d9, 48ff and 4935); 10's register-allocator changes
were also ported to SH upstream (9bd48fc8c, ff61baab9). Tasks 2-4 are independent and small. Task 6
builds on Task 5's side structure. Task 9's compiler step waits for its
runtime step. Tasks 12, 13 and 19 each change the bytecode format (Task
19 through the regex bytecode stored in HBC files and SH units). The rest
are independent.

## Per-task procedure

Every task runs these steps; the task sections give only what is
specific to it.

- [ ] **A. Spec.** Write `doc/superpowers/specs/<date>-<item>-design.md`
  from the dz issue, re-reading every cited line. Codex reviews it;
  amendments fold into the spec commit.
- [ ] **B. Plan.** Write `doc/superpowers/plans/<date>-<item>.md` with
  bite-sized tasks. Codex reviews it.
- [ ] **C. Failing tests.** Write the task's listed tests; run each on
  the unmodified build and record that it fails (or, for a pure
  performance item, that its counter or bytecode check fails).
- [ ] **D. Implement** by subagent-driven development; run the tests and
  `check-hermes` on every build in Global Constraints.
- [ ] **E. Mutations.** For each new guard or condition, a mutation that
  removes it must fail a test (run lit RUN lines one at a time).
- [ ] **F. Measure** the gate; record numbers with spreads in the dz
  issue.
- [ ] **G. Codex review of the implementation**; squash to one commit;
  update the dz issue.

---

### Task 0: Benchmark set for the gaps (done)

**Files:**
- Create: `benchmarks/bench-runner/resource/test-suites/micros/gaps/*.js`

Our own micro-benchmarks, one per mechanism, each in the form the audit
found realistic: functions not at script level, values not from
literals, objects read in another function. Each prints `name: score`
and checks its result. Cover: typed-array, Map, ArrayBuffer and user
getter reads; polymorphic reads with 1/2/4 shapes; object literal with
placeholders; array literal with placeholders; closure creation without
a call; short concat; strict equality branches; generator driven by
`next(v)` and by for-of; counted loops with a parameter bound; calls
through a `const` binding; JSON parse and stringify with and without
reviver, replacer and space; regex replace with template, callback and
named groups; boot with an empty script. For dz 01a26bb9-4981, the
shapes its per-statement table measured: a scan where the regex never
matches (re17 on a 2.3 KB string, group A); a global replace of a 5-char
literal with 56 matches in 4 KB, replaced with '' (group B); `/\#/g` on
9-char strings with no match (group C); j6-marked; and, as regression
guards, an `exec` loop with and without matches (group D, `re1`'s URL
regex) and `split` (group E).

- [ ] Write the files and a README naming the dz issue each one serves.
- [ ] Check in the Octane RegExp per-statement harness of dz
  01a26bb9-4981 (gen.py, measure.py, profile_node.py, now in
  /tmp/claude-1000/ibex-cmp/regex-retest/stmt/) next to the micros, with
  the engine and Octane paths as arguments instead of constants, and a
  script that sums its results by the issue's groups A-F. Tasks 16 and
  19 report those sums.
- [ ] Record baseline numbers for the current `ibex-gaps` head in the
  tracker issue: interpreter, `-Xjit`, and each micro compiled with
  `shermes -O` (boot excepted). The micros must compile with shermes in
  untyped mode.
- [ ] Commit.

### Task 1: Cache the lazy hidden class per function prototype (done)

Done by "VM: give functions their lazy class without a transition
lookup", the base of this branch: three Runtime fields hold
the lazy classes for `Function.prototype`, `GeneratorFunction.prototype`
and `AsyncFunction.prototype`. Measured on m-alloc-closure (Release
HV64): 482.3 -> 356.3 instructions per iteration with `-Xjit=off`;
1744M -> 1169M cycles with `-Xjit=force`. dz 01a26bb9-4912 is closed.
Spec: doc/superpowers/specs/2026-12-12-lazy-function-class-design.md.

Left over, tracked in dz 01a26da3-9511: `getHiddenClassForPrototype`
callers whose root's parent differs from the prototype still take the
transition lookup per object, including each materialized generator or
async function. Not scheduled in this roadmap; take it up if Task 0's
profiles show it.

### Task 2: Intrinsic getter fast path and string length (interpreter, native) (done)

**Files:** `lib/VM/Interpreter-slowpaths.cpp:1500` (`doGetByIdSlowPath_RJS`),
`lib/VM/Interpreter.cpp:1893-1940` (`GET_BY_ID_IMPL`),
`include/hermes/VM/Runtime.h:715-764` (epoch), `lib/VM/JSObject.cpp:3616-3663`;
the getters and where they are installed:
- `lib/VM/JSLib/TypedArray.cpp`: `typedArrayPrototypeByteLength` :1076,
  `typedArrayPrototypeByteOffset` :1090, `typedArrayPrototypeLength`
  :1830; installed on `%TypedArray%.prototype` by
  `createTypedArrayBaseConstructor` :2898 (`defineAccessor` at :2945,
  :2954, :2963).
- `lib/VM/JSLib/ArrayBuffer.cpp`: `arrayBufferPrototypeByteLength` :162;
  installed by `createArrayBufferConstructor` :29 (at :51).
- `lib/VM/JSLib/DataView.cpp`: `dataViewPrototypeByteLength` :33,
  `dataViewPrototypeByteOffset` :48; installed by
  `createDataViewConstructor` :261 (at :291, :300).
- `lib/VM/JSLib/Map.cpp`: `mapPrototypeSizeGetter` :473; installed by
  `createMapConstructor` :20 (at :113).
- `lib/VM/JSLib/Set.cpp`: `setPrototypeSizeGetter` :476; installed by
  `createSetConstructor` :20 (at :81).
- `lib/VM/JSLib/GlobalObject.cpp`: `initGlobalObject` :284 creates the
  prototype objects (:529-557; each typed-array kind gets its own
  prototype whose parent is `typedArrayBasePrototype`, :543-546), the
  instance classes for those parents (`CREATE_CLASS_FOR_PARENT`
  :615-623) and calls the constructors above (:743-769). The prototypes
  are runtime fields, include/hermes/VM/RuntimeHermesValueFields.def:39-58.

Tests in `test/hermes/`.

Decisions:
- In `GET_BY_ID_IMPL`, before the out-of-line call to
  `doGetByIdSlowPath_RJS`: if the receiver is a string and the name is
  `length`, return the length. Today this case is already the first
  thing the miss path does, after the call: non-objects go to
  `getByIdTransient_RJS` (Interpreter-slowpaths.cpp:1511-1521), whose
  first step is `tryGetPrimitiveOwnPropertyById` (:1625-1633), yet the
  read costs 91 instructions (dz 01a26bb9-48d9). The spec measures what
  the inline check saves and drops it if the saving is under about 30
  instructions per read.
- For `length`/`byteLength`/`byteOffset` on typed arrays, `byteLength`
  on ArrayBuffer and DataView, `size` on Map and Set: check the cell
  kind, that the receiver's class has no own properties and its parent
  is the realm's prototype for that kind, and a runtime "intrinsic
  getters" epoch equal to the parent cache epoch; on success compute the
  value without allocating. For typed arrays that parent is the
  per-kind prototype and the getters live one level up on
  `typedArrayBasePrototype`. On epoch mismatch, revalidate that each
  intrinsic prototype still holds the original getter and re-record.
- Mark those prototypes, both typed-array levels included,
  `cachedUsingEpoch` (`JSObject::setCachedUsingEpoch`,
  lib/VM/JSObject.cpp:3252) at realm init.
- Fix the in-place accessor update so it bumps the parent cache epoch
  when the object is cached-using-epoch (the alternative, comparing the
  getter on every read, is the fallback if the spec finds a reason).

Native backend:
- The intrinsic-getter check is one function called from the miss path
  of `doGetByIdSlowPath_RJS` and of `getByIdWithReceiverCore_RJS`
  (lib/VM/StaticH.cpp:1127), the out-of-line half of
  `_sh_ljs_get_by_id_rjs_inline` (include/hermes/VM/static_h.h:816-842).
  The JIT's miss path forwards to `_sh_ljs_get_by_id_rjs` and gets it
  too.
- String `length`: shermes knows each GetById's property name, so
  SH.cpp's GetById emission (:1516) emits a string-length test only at
  sites named `length`, before the cache check, under the same
  measure-or-drop rule as the interpreter's.
- The value test also runs as `test/shermes/typed-array-getter-fastpath.js`.

Tests (the value test passes today and guards the new checks under the
step E mutations; the counter test fails today):
- `typed-array-getter-fastpath.js`: after warm-up, `setPrototypeOf` to
  an object with a `length` getter returns 99; redefining
  `%TypedArray%.prototype.length` in place returns 42; a view on a
  detached buffer returns 0 (detaching leaves the view's `length_`
  unchanged, lib/VM/JSArrayBuffer.cpp:210-224, and the getter checks
  `attached`, TypedArray.cpp:1838-1839; this tree has no resizable
  ArrayBuffers, so there are no length-tracking views,
  lib/VM/JIT/x86-64/JitEmitter-property.cpp:364-365); same for
  `byteLength`, `byteOffset`, `Map.prototype.size`, ArrayBuffer and
  DataView `byteLength`; a getter that throws propagates.
- Counter: a new `HERMES_SLOW_STATISTIC(NumGetByIdIntrinsic, ...)` next
  to the GetById statistics (Interpreter-slowpaths.cpp:27-47), printed by
  `-stats` with `REQUIRES: slow_debug` (statistics compile to no-ops in
  Release and without `HERMES_SLOW_DEBUG`,
  include/hermes/Support/Statistic.h:28-60, so Release runs only the
  value test):
  `RUN: %hermes -O -stats %s 2>&1 | %FileCheck --check-prefix=STAT %s`
  with `// STAT: <n> vm - NumGetByIdIntrinsic`, `<n>` derived in
  writing. A second RUN checks that `NumGetByIdAccessor` (incremented
  today for every such read, Interpreter-slowpaths.cpp:1567-1568) stays
  below the loop of 1000 reads:
  `// CHECK-NOT: {{[0-9][0-9][0-9][0-9]+}} vm - NumGetByIdAccessor`.

Gate: Task 0 getter micros; j7 shape with `buf` from a parameter.

### Task 3: Typed-array and collection getter tier in the JIT (done)

**Files:** `lib/VM/JIT/JitHandlers.cpp:768-802` (`prepareByIdString`,
which picks the string-length tier at :776-781),
`lib/VM/JIT/x86-64/JitEmitter-property.cpp:919-1149`
(`GetByIdImpl::emitFastPath` :919-1097, `emitStringBlock` :1106-1149),
`lib/VM/JIT/arm64/JitEmitter-property.cpp:1030-1253` (`emitFastPath`
:1030-1202, `emitStringBlock` :1211-1253),
`lib/VM/JIT/RuntimeOffsets.h:416-422` (`jsTypedArrayBaseLength` :418,
`jsArrayBufferData` :422), `include/hermes/VM/JIT/JitCounters.h`; tests
in `test/jit/`.

Decision: a GetById tier next to the string-length tier that emits the
kind check, the class-parent check, the epoch compare from Task 2, and a
load of the length field after a null check of the buffer's `data_`
(detaching nulls `data_` but leaves the view's `length_`,
lib/VM/JSArrayBuffer.cpp:220; the typed-array GetByVal tier uses the
same check, x86-64 JitEmitter-property.cpp:1804-1806); the
getter-specific values reuse Task 2's helpers out of line for kinds that
need more than a load.

Native backend: no separate tier. The JIT picks this tier from what a
site has seen at run time; native code is compiled ahead of time with no
such profile, so it relies on Task 2's out-of-line check.

Tests: the Task 2 value test run under `-Xjit=force`, plus a counter
test that the tier is selected, on both backends. The mechanism is the
JIT counters: add `NumByIdIntrinsicHits` to `JIT_COUNTERS`
(include/hermes/VM/JIT/JitCounters.h), incremented by the emitted code
with `emitIncrementCounter` as the string tier does for
`NumByIdStringHits` (x86-64 JitEmitter-property.cpp:1114, arm64 :1218).
`-Xjit-emit-counters` makes the console host print them to stderr at
exit as `Name: value` (lib/ConsoleHost/ConsoleHost.cpp:1100-1103); they
exist in Release builds and need only `REQUIRES: jit`. Use the form of
test/jit/getbyid-string-length.js:11,127, with `<n>` derived in writing:
```
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// CNT: NumByIdIntrinsicHits: <n>{{$}}
```

### Task 4: Inline strict equality and boolean tests (interpreter, native) (done)

**Files:** `lib/VM/Interpreter.cpp:1016` (`JCOND_STRICT_EQ_IMPL`),
`:2909-2920` (`StrictEq`/`StrictNeq`), `:2402-2429`
(`JmpTrue`/`JmpFalse`), `:3257` (`JmpTypeOfIs`);
`lib/VM/Operations.cpp:1326` (`strictEqualityTest`), `:260`
(`toBoolean`), `:96` (`matchTypeOfIs`).

Decision: before calling `strictEqualityTest`, decide inline when both
values have identical raw bits and are not doubles, or both are doubles;
`JmpTrue`/`JmpFalse` (which call the out-of-line `toBoolean`) and
`JmpTypeOfIs` (which calls `matchTypeOfIs`) decide booleans inline.

Native backend: `_sh_ljs_strict_equal_inline`
(include/hermes/VM/static_h.h:1096-1117) already decides identical bits
and two numbers inline, and `_sh_ljs_typeof_is_inline` (:1440) is
inline; the interpreter change follows the same logic. Untyped
conditions still call the out-of-line `_sh_ljs_to_boolean` (:961), which
SH.cpp emits for `CondBranchInst` (:1987) and for `!` (:912). Add
`_sh_ljs_to_boolean_inline`, which decides the same cases inline as the
interpreter, and emit it at both places unless `smallC`. The edge test
also runs under `%shermes -exec`.

Tests: `strict-equality-edges.js` covering NaN, +0/-0, strings with
equal contents in different cells, bigint, and object identity; the
existing suite. Mutation: dropping the double case must fail on NaN or
-0.

### Task 5: Polymorphic read cache shared by the interpreter and the JIT

**Files:** `include/hermes/VM/PropertyCache.h:84-121`,
`include/hermes/VM/CodeBlock.h:149,375-378` (read cache storage and
`getReadCacheEntry`), `lib/VM/CodeBlock.cpp:342-351`
(`markWeakElementsInCaches`), `lib/VM/Interpreter.cpp:1893-1940`
(`GET_BY_ID_IMPL`), `lib/VM/Interpreter-slowpaths.cpp:1500-1617`
(`doGetByIdSlowPath_RJS`, its own fill :1530-1546),
`lib/VM/StaticH.cpp:1127` (`getByIdWithReceiverCore_RJS`, the own fill
behind `_sh_ljs_get_by_id_rjs` :1437), `lib/VM/JSObject.cpp:1356-1378`
(the prototype fill in `getNamedWithReceiver_RJS`, shared by both),
`lib/VM/JIT/JitHandlers.cpp` (`addCacheShape` :597, `prepareByIdPolyChain`
:631, `recordByIdObservation` :829, `_jit_get_by_id` :1044,
`_jit_get_by_id_refresh` :1102), `lib/VM/JIT/JitCompiler.cpp` (the
demotion that installs `_sh_ljs_get_by_id_rjs` :399-401 and :458-469);
native: `include/hermes/VM/static_h.h:816-842`, `lib/VM/SHUnitExt.h`,
`lib/VM/StaticHUnit.cpp:119,252-266`, `lib/BCGen/SH/SH.cpp:1516,1580`.

Step 0 (gate): add a debug statistic of executed read-cache sites that
change class two or more times, run Octane, the React benchmarks and
Task 0; record the share in the dz issue. Continue with the 4-way design
if polymorphic sites carry a meaningful share of misses; otherwise
implement only the megamorphic table described in dz 01a26bb9-48eb and
record the decision.

Why the JIT is in this task: the read cache is already one structure
shared by the tiers. JIT code for a GetById has specialised code that
compares compiled-in lazy class IDs, a generic tier that loads way 0 of
the same per-CodeBlock cache the interpreter uses, and a miss path that
refills way 0 through `_sh_ljs_get_by_id_rjs`. What is duplicated is
learning the shapes. On its first compile a site has an empty
`JitByIdSiteRecord`, so `prepareByIdPolyChain` returns at its "any live
entry" test (:638-642), and when `numGoodChanges > 1` the emitter falls
through to the generic tier alone (x86-64 JitEmitter-property.cpp:999-1009,
arm64 :1110-1120). The JIT then relearns the shapes one decline at a
time, each a slow call, until a crossing of `declineThreshold`
recompiles. If ways 1-3 are interpreter-only, the shapes the interpreter
learned are thrown away at tier-up.

Decisions:
- `ReadPropertyCacheEntry` and `SHReadPropertyCacheEntry`
  (include/hermes/VM/sh_mirror.h:38) stay unchanged as way 0, so
  emitted code and the gates that read way 0 are untouched: the
  recompile gate (JitCompiler.cpp:504-505) and the emitters'
  specialization gate (x86-64 :1009, arm64 :1120).
- Ways 1-3 live in a per-CodeBlock array of (weak class, slot), indexed
  by cache index, allocated on a site's second good change. They are
  weak roots marked with way 0.
- One probe-and-fill function, keyed by (owner, cache index), holds
  the 4-way policy: fill until full, never evict, count insertions in
  `numGoodChanges` so the JIT's polymorphism test
  (`numGoodChanges == 1`) keeps its meaning. The owner of ways 1-3 is a
  CodeBlock or a native unit. It reports which way hit or was inserted.
  The interpreter's slow path, the JIT's miss helpers and the native
  miss helpers call it for the own fill and the prototype fill; the spec
  decides how the prototype fill in `getNamedWithReceiver_RJS` reaches
  it (for example a scratch entry the caller inserts).
- Interpreter: the probe of ways 1-3 runs out of line, at the top of
  `doGetByIdSlowPath_RJS`; `GET_BY_ID_IMPL` and the rest of
  `interpretFunction` stay unchanged. The loop is register- and
  layout-sensitive (an unused `var` moved j1 by 15%), and a miss already
  pays the call, so inlining the probe would save little and risk the
  hit path of every other opcode. Check: `interpretFunction`'s
  disassembly is the same instruction sequence before and after
  (CodeBlock field displacements may differ). Inlining is a separate,
  measured experiment, not part of this task.
- JIT miss path: `_jit_get_by_id`, `_jit_get_by_id_refresh`, and a new
  demoted helper that replaces the bare `_sh_ljs_get_by_id_rjs` the
  demotion installs, call the shared function before the full lookup.
  They reach the CodeBlock through `vd->codeBlock`, and both backends
  already pass the version data and the site record on every recorded
  call (x86-64 r8/r9, JitEmitter-property.cpp:851-857; arm64 x4/x5,
  :958), so no emitter changes. Sites emitted without a record keep
  calling `_sh_ljs_get_by_id_rjs`.
- JIT seeding: `prepareByIdPolyChain` folds ways 0-3 into the site
  record (own and prototype shapes, through `addCacheShape`) before its
  "any live entry" test, whenever the ways hold two or more shapes. The
  first compile of a site the interpreter saw as polymorphic then emits
  the poly chain directly. This is shared JitHandlers code, so both
  backends get it unchanged.
- `recordByIdObservation` takes the way the fill reported instead of
  re-deriving the shape from way 0 (:849-873). Its other jobs (string
  receivers, megamorphic, the chain walk, `changed`) are unchanged.
- Kept per compiled version: the site records, their emitted flags, and
  chain epochs whose addresses emitted code embeds
  (include/hermes/VM/JIT/JitFunctionData.h:292-297). Emitted code keeps
  comparing compiled-in IDs and never loads ways 1-3.
- Native backend: a native unit's way 0 is its `read_prop_cache` array
  (lib/BCGen/SH/SH.cpp:3259). Its ways 1-3 live in the unit's
  runtime-owned `SHUnitExt` (lib/VM/SHUnitExt.h:21, created at
  lib/VM/StaticHUnit.cpp:119), indexed by cache index, and are marked
  in `sh_unit_mark_weak_roots` (StaticHUnit.cpp:252-266) with way 0.
  Native code misses through `_sh_ljs_get_by_id_rjs_inline`
  (include/hermes/VM/static_h.h:816-842; `_sh_ljs_get_by_id_rjs`
  directly under `smallC`, SH.cpp:1516) and `_sh_ljs_try_get_by_id_rjs`
  (SH.cpp:1580), which receive only the entry. Add variants that also
  take the unit, which every emitted function has in scope as `shUnit`
  (SH.cpp:2945), and emit them. As in the interpreter, the probe of
  ways 1-3 stays out of line: the inline wrapper still checks only
  way 0.

Tests:
- `read-cache-poly.js`: 2- and 4-shape reads return correct values when
  a shape gains a property between calls, when a shape's object becomes
  a dictionary, and across a GC.
- Counter test: one site reads 4 shapes 1000 times each after warm-up,
  with `REQUIRES: slow_debug` (the GetById statistics are
  `HERMES_SLOW_STATISTIC`s, Interpreter-slowpaths.cpp:27-47) and
  `RUN: %hermes -O -stats %s 2>&1 | %FileCheck %s`.
  Today every read replaces way 0 and counts an eviction (:1542-1546),
  so `NumGetByIdCacheEvicts` is at least 4000. Check
  `// CHECK-NOT: {{[0-9][0-9][0-9][0-9]+}} vm - NumGetByIdCacheEvicts`
  (check the empty-script count first) and an exact count of a new
  `NumGetByIdPolyHits` statistic, derived in writing. Fails today.
- `test/jit/getbyid-seed-poly.js`: a 3-shape site warmed in the
  interpreter, then compiled with `-Xjit -Xjit-threshold=N
  -Xjit-max-recompiles=0 -Xdump-jitcode=3`; version 1's
  `JIT ById sites:` line reports the site polymorphic, and
  `-Xjit-emit-counters` shows no decline at it after tier-up. Mutation:
  dropping the seeding fails both checks. Also run with
  `-gc-sanitize-handles=1`, and on arm64 under qemu.
- `test/jit/getbyid-poly-generic.js`: a site past the chain cap (5+
  shapes) still hits ways 1-3 on the generic tier's miss path, and a
  demoted site keeps doing so.
- `test/shermes/read-cache-poly.js`: the `read-cache-poly.js` program
  under `%shermes -exec`. The poly-hit statistic lives in the shared
  function; the spec checks whether a shermes-built program can print
  `-stats` output, and otherwise states another way the native test
  fails without ways 1-3.

Gate: Task 0 polymorphic micro; j1 realistic variants; no Octane/React
regression in the interpreter (the monomorphic hit path is unchanged);
with `-Xjit`, declines and recompiles at polymorphic GetById sites on
Octane and React go down, and steady-state scores do not regress; the
polymorphic micro compiled with `shermes -O` improves.

### Task 6: Chain and accessor entries in the shared read cache

**Files:** Task 5's side structure and probe-and-fill function;
`lib/VM/JSObject.cpp:1356-1378` (the cache fill in
`JSObject::getNamedWithReceiver_RJS`, :1326); `lib/VM/JIT/JitHandlers.cpp`
(`isChainExcluded` :688, `jitWalkChain` :713, which walks the chain by
class lookups and reads no cache entry, `chainAfterForward` :980,
`prepareByIdPolyChain` :631).

Decisions:
- Holders at any prototype depth are cached in the side structure as
  (receiver class, depth, slot, epoch), the tuple of the JIT's `Chain`
  entries (`JitByIdShapeEntry::makeChain`, JitFunctionData.h). They are
  guarded by `Runtime::getFullParentCacheEpoch()` (Runtime.h:723), the
  guard the JIT chain entries already use (JitHandlers.cpp:951, :988;
  x86-64 JitEmitter-property.cpp:1241, arm64 :1343), and follow the same
  path rules (`isChainExcluded`: no dictionary, lazy, host or proxy
  class on the path).
- Accessor hits are cached with an explicit kind field (not encoded by
  nullness) and still call the getter; data hits are unchanged.
- The JIT learns chain shapes from the shared entries: `chainAfterForward`
  uses the entry for the receiver's class when its epoch is current,
  and calls `jitWalkChain` only when there is none; `prepareByIdPolyChain`
  seeds `Chain` entries from the ways as Task 5 seeds own and prototype
  shapes. The site record's `Chain` entries stay as the per-version
  copy, because emitted code embeds the address of their epoch.
  Accessor entries are not seeded: the poly chain has no getter kind.
- Native backend: the entries live in the same per-unit ways, so native
  code gets them through the shared function, with no change to the
  emitted C beyond Task 5's.

Tests:
- `read-cache-chain.js`: a property three prototypes up is re-read
  correctly after an intermediate prototype gains a shadowing property,
  after `setPrototypeOf` on an intermediate object, and after the holder
  redefines it as an accessor; `gen.next` after `%GeneratorPrototype%.next`
  is replaced calls the replacement.
- `read-cache-accessor.js`: a user getter cached at depth 1 is called
  once per read; replacing the getter in place is seen (depends on Task
  2's epoch fix); a throwing getter propagates.
- `test/jit/getbyid-chain-seed.js`: a depth-2 property read in the
  interpreter, then compiled with `-Xjit -Xjit-threshold=N
  -Xjit-max-recompiles=0 -Xdump-jitcode=3`; version 1 reports a chain
  entry, and an epoch bump after tier-up (an unrelated `setPrototypeOf`)
  still reads the right value. The existing `test/jit/getbyid-chain*.js`
  tests pass unchanged. Run on arm64 under qemu too.
- `read-cache-chain.js` and `read-cache-accessor.js` also run under
  `%shermes -exec`.

Gate: getter micro, generator micro, subclass method micro; with
`-Xjit`, chain walks (`jitWalkChain` calls) at chain sites on Octane and
React go down.

### Task 7: Short string concat (done)

**Files:** `lib/VM/StringPrimitive.cpp:305-352` (`concat`);
context: `include/hermes/VM/StringPrimitive.h:170`
(`CONCAT_STRING_MIN_SIZE`, 256), `lib/VM/Operations.cpp:1346`
(`addOp_RJS`).

Decisions: in `StringPrimitive::concat`, below
`CONCAT_STRING_MIN_SIZE` with the left operand not buffered, allocate
the result directly and copy without StringBuilder or Locals when the
operands are ASCII + ASCII, UTF-16 + UTF-16 or UTF-16 + ASCII; re-read
the operands after the allocation. UTF-16 + ASCII is the step a string
built by repeated `+` takes once it holds a non-ASCII character (the
pieces appended to it are mostly literals and numbers, which are
ASCII); its result is UTF-16 and the ASCII operand is widened while
copied. ASCII + UTF-16 happens about once per such string, where it
turns UTF-16, and keeps the StringBuilder path.

No inline string + string test in the interpreter's `Add` or in native
code's `_sh_ljs_add_rjs_inline`: every engine reaches `concat` through
`addOp_RJS` (interpreter `Add`, JIT `_sh_ljs_add_rjs`, native
`_sh_ljs_add_rjs`, Operations.cpp:3151) or `AddS` (interpreter :2514,
JIT `_sh_ljs_string_add`, lib/VM/JIT/JitHandlers.cpp:300), so all of
them get the change through `concat`. `concat-short.js` also runs
under `%shermes -exec`.

Tests: `concat-short.js` covering ASCII + ASCII, UTF-16 + UTF-16 and
UTF-16 + ASCII (fast path), ASCII + UTF-16 (StringBuilder path), empty
operands, results of length 255/256/257 around the threshold, and a
concat that triggers a GC (run with a small young generation).

### Task 8: Object literal templates

**Files:** `lib/VM/Interpreter.cpp:2653` (`NewObjectWithBuffer`),
`lib/VM/Interpreter-slowpaths.cpp:1919-2085` (`getHiddenClassForBuffer`,
`createObjectWithParent`, `createObjectFromBuffer`),
`lib/VM/RuntimeModule.cpp:437-463` (`findCachedLiteralHiddenClass`,
`setCachedLiteralHiddenClass`), `include/hermes/VM/RuntimeModule.h:439`,
`lib/VM/JIT/x86-64/JitEmitter-object.cpp:225` and
`lib/VM/JIT/arm64/JitEmitter-object.cpp:217` (`newObjectWithBuffer`),
`lib/VM/JIT/JitHandlers.cpp:315` (`_jit_new_empty_object_for_buffer`).

Decisions:
- Per literal shape-table index, cache the hidden class and the decoded
  slot values on first execution in `RuntimeModule`, next to
  `objectLiteralHiddenClasses_` (include/hermes/VM/RuntimeModule.h:168-170).
- Only literals whose constants need no GC pointer are templated:
  booleans, null, undefined and numbers that encode without boxing in
  the current HV mode; others take today's path. (Open question for the
  spec: string constants as StringIDs resolved at copy time.)
- The opcode handler checks the template, allocates, copies and fills
  the rest with undefined, without Locals; the JIT reads the same
  template.

Native backend: native object literals call
`_sh_ljs_new_object_with_buffer` and
`_sh_ljs_new_object_with_buffer_and_parent` (lib/VM/StaticH.cpp:2011,
:2026; emitted at SH.cpp:2292-2294), which use StaticH.cpp's own
`createObjectFromBuffer` (:1891), separate from the interpreter's
(Interpreter-slowpaths.cpp:2018). Native templates are cached per unit in
`SHUnitExt` with the same rules; the template build and copy are written
once and called from both. `object-literal-template.js` also runs under
`%shermes -exec`.

Tests: `object-literal-template.js` with literals whose prototype was
modified, computed and duplicate keys, placeholders filled with objects,
values read back after a GC; an HV32 run with a non-int double constant
(must take the slow path and still be correct).

Gate: obj4 micro and the realistic variants (object read in another
function); React benchmarks (JSX props objects).

### Task 9: Array literal templates

**Files:** `lib/VM/Interpreter.cpp:2721` (`NewArray`),
`lib/VM/Interpreter-slowpaths.cpp:2110` (`createArrayFromBuffer`),
`lib/VM/JSArray.cpp:562` (`JSArray::createNoAllocPropStorage`),
`lib/IRGen/ESTreeIRGen-expr.cpp:322-445` (`genArrayFromElements`; the
first non-literal ends the buffered prefix at :373-382),
`lib/VM/JIT/{x86-64,arm64}/JitEmitter-array.cpp:16,29` (`newArray`,
`newArrayWithBuffer`).

Steps specific to this task:
- [ ] Runtime first: inline `NewArray` fast path and a template copy in
  `createArrayFromBuffer` (same rules as Task 8). Measure that
  `NewArrayWithBuffer` becomes cheaper than `NewArray` plus stores.
- [ ] Only then the compiler: buffers with placeholder elements for
  non-literal entries, followed by stores for those entries only.

Native backend: `_sh_ljs_new_array` and `_sh_ljs_new_array_with_buffer`
(lib/VM/StaticH.cpp:2078, :2091; emitted at SH.cpp:1733) copy the buffer
on their own and get the same template copy, cached per unit. The
compiler step is in IRGen, shared by shermes, so native code gets the
longer buffers too: the native runtime step lands before the compiler
step, like the interpreter's. `array-literal-template.js` also runs
under `%shermes -exec`.

Tests: `array-literal-template.js` with an index accessor on
`Array.prototype` (must not run for literal elements), holes and
spreads (must not be templated), mixed types, and a bytecode test
(`-dump-bytecode`, FileCheck) that `[x, 1, 2, 3]` uses the buffer.

### Task 10: Give the loop-exit phi the loop variable's register (done)

Done upstream in static_h by 93e504598 ("Coalesce intervals whose
overlap holds copies of the same value"), which this branch is now
based on. It fixes both causes this task named: a phi operand no longer
gets the linear segment from its MOV to the phi, and `coalesce` merges
an already coalesced operand's whole interval when the overlapping
members copy the same value. Its neighbours bbceb73a5 (copy a phi only
when its value can be clobbered) and 1de240980 (coalesce intervals that
only overlap in holes) remove more loop MOVs, and 9bd48fc8c and
ff61baab9 port the same to the SH allocator. Tests:
test/BCGen/HBC/RA/coalesce_copies.js and coalesce_reg_class.js.

Checked on the sum loop (`-O -Xes6-block-scoping`): the loop is now
`BitAnd r3,r1,r2; AddN r0,r0,r3; AddN r1,r1,r2; JLess L2,r1,r5`, and
the exit returns `r0` directly, with no `Mov`.

### Task 11: Hoist loop-invariant frame loads out of loops

**Files:** `lib/Optimizer/Scalar/CodeMotion.cpp:124-176`
(`canHoistFromLoop`, `hoistInstructionsFromLoop`),
`include/hermes/IR/Instrs.h:944-946` (`LoadFrameInst` is not pure, so
`canHoistFromLoop` rejects it at CodeMotion.cpp:132-133),
`lib/Optimizer/Scalar/SimpleStackPromotion.cpp:60-70` (the existing
"stored only through its own `CreateScopeInst`" test),
`lib/Optimizer/Scalar/Utils.cpp:21` (`isStoreOnceVariable`),
`include/hermes/IR/IR.h:1970-1975` (`Function::isInnerGenerator`) and
:2075 (`GeneratorFunction`).

Decision (explicit): the rule is about stores, not the declaration
keyword. `let`, `const`, `var` and captured function declarations are
treated alike. The declaration kind adds nothing at the IR level: a
captured `const f = g()` and `let f = g()` produce identical IR, two
`StoreFrameInst`s (`undefined`, then the value) and a `LoadFrameInst` in
the loop (observed with `-dump-ir -Xes6-block-scoping`). A
`LoadFrameInst` in a loop is hoisted to the preheader when all of these
hold:
1. Its environment operand is defined outside the loop. With block
   scoping on, a variable declared in the loop body gets a new scope each
   iteration (`CreateScopeInst` inside the loop), so this already
   excludes it.
2. Every `StoreFrameInst` to the variable stores through the
   `CreateScopeInst` of the function that owns the scope, as
   `tryCopyToStack` requires (SimpleStackPromotion.cpp:60-70); no nested
   function stores to it. While a loop in another function runs, the
   owner's activation that created this environment has either returned
   or is waiting below on the stack and cannot execute its stores. A new
   call of the owner creates a new environment.
3. The owner cannot be suspended and resumed: it is not a
   `GeneratorFunction` and not `isInnerGenerator()` (async functions are
   lowered to generators). Otherwise the loop can resume the owner, whose
   stores then run during the loop. This hole also existed in the earlier
   `const`-only rule: with TDZ checks off (the default), a generator's
   `const` initialiser can run during a loop that reads it.
4. If the loop is in the owner itself, no store to the variable is
   inside the loop.
5. The load is not guarded by a TDZ check.

The use list is complete because the optimizer does not run under lazy
compilation. The analysis is one scan of the variable's users per variable, the same kind
of scan `SimpleStackPromotion` already does, so the general rule costs
no more than the `const` one.

Native backend: shermes runs the same `runFullOptimizationPasses`
(tools/shermes/shermes.cpp:1020), and lowers generators with the same
pass (lib/BCGen/SH/SH.cpp:2752), so the hoisting applies unchanged. The
execution tests, including `hoist-frame-load-generator.js`, also run
under `%shermes -exec`.

Tests (compiled with `-Xes6-block-scoping`):
- IR FileCheck: the load moves for a captured `let`, a captured `const`,
  a captured `var` and a captured function declaration.
- IR FileCheck plus execution: the load stays when a nested function
  called from the loop assigns the variable (the loop sees the new value).
- `hoist-frame-load-generator.js`: the scope owner is a generator whose
  `const f` is initialised by `it.next()` called from the loop; the loop
  prints `undefined,function,function,`. An async-function variant.
  Mutation: dropping condition 3 must fail this test.
- Execution: a variable stored inside a loop in its own function; a
  variable declared in the loop body and read by closures created in the
  loop (each sees its own iteration's value).
- With `-Xenable-tdz` (an unsupported, default-off compiler flag,
  lib/CompilerDriver/CompilerDriver.cpp:648-653): a loop that can run
  before initialisation keeps the load and throws ReferenceError.

### Task 12: Generators: state order and a direct call for `next`

**Files:** `lib/Optimizer/Scalar/LowerGeneratorFunction.cpp:193-212,474-539,592-668`
(inner parameters; `lowerResumeGenerator`; the state checks at the top
of `lowerToSwitch`), `lib/VM/JSLib/GeneratorPrototype.cpp:89-118`
(`generatorPrototypeResume`), `lib/VM/Interpreter.cpp` (doCall :1246;
its non-JSFunction branch calls `handleCallSlowPath` at :1340, defined
at :281), JIT call emission on both backends, `BytecodeVersion.h`.

Decisions:
- Lowering tests the resumed-at-yield state with a `next` action first.
- The inner function's parameters, today `(action, value)`
  (LowerGeneratorFunction.cpp:193-201, passed in that order by
  GeneratorPrototype.cpp:105-110), become `(value, action)`, with
  `action` undefined meaning `next`, so a call `gen.next(v)` can reuse
  the caller's argument area.
- When the callee is the built-in `next` native, `this` is a generator
  object in a resumable state, the interpreter and the JIT call the inner
  function directly; every other case keeps the native path.

Native backend:
- The parameter order is set in `LowerGeneratorFunction`, which SH also
  runs (lib/BCGen/SH/SH.cpp:2752), so native generators get it. Native
  units come from the same tree as the runtime (no SH ABI version), so
  no compatibility shim; the spec confirms nothing loads units built by
  another version.
- Native calls go through `_sh_ljs_call` and StaticH.cpp's own `doCall`
  (lib/VM/StaticH.cpp:411-461), a separate copy of the call dispatch.
  The direct-`next` check goes there too.
- `generator-direct-next.js` also runs under `%shermes -exec`.

Tests:
- `generator-direct-next.js`: `gen.next.call({})` throws TypeError;
  re-entering a running generator throws; replaced
  `%GeneratorPrototype%.next` is called; `return`/`throw` still work;
  `Object.getOwnPropertyNames(gen)` is `[]`; `Error.stack` from inside
  the generator (the spec states the expected frames).
- Debugger stepping into a generator via `next` (existing debugger lit
  tests, plus one new).

Gate: generator micro with explicit `next(v)`, for-of variant, async
functions (they share the lowering).

### Task 13: Fused numeric increment-compare-branch

**Files:** `include/hermes/BCGen/HBC/BytecodeList.def`,
`lib/BCGen/HBC/ISel.cpp`, `lib/VM/Interpreter.cpp`, both JIT backends,
`BytecodeVersion.h`.

Step 0 (gate): an opcode-pair profile of Octane and the React
benchmarks; proceed only if the `AddN`+`JLessN` (and `JLessEqualN`)
pair is a meaningful share of executed instructions; record the
numbers. A `HERMESVM_PROFILER_OPCODE` build (CMakeLists.txt:127) counts
single opcodes only (`opcodeExecuteFrequency`,
include/hermes/VM/Profiler.h:49-61, include/hermes/VM/Runtime.h:1006-1011,
printed at exit by lib/ConsoleHost/ConsoleHost.cpp:1074-1076) and only
in the interpreter, so the profile needs a local change that also
counts (previous, current) pairs. Count the generic `JLess`/`JLessEqual`
too: ISel emits the `N` forms only when both operands are typed number
(lib/BCGen/HBC/ISel.cpp:1676-1717), so a loop bounded by a parameter or
by `a.length` ends in `JLess`. Since Task 10 (93e504598 upstream) the
`AddN` and the branch are adjacent, as in the sum loop's
`AddN r1,r1,r2; JLess L2,r1,r5`.

Decision: one opcode for an increment by 1 (today `AddN` with a register
holding 1, not `Inc`) of a typed-number induction variable feeding a
less-than branch, selected in ISel, in two forms: one for a typed-number
bound (`JLessN` today) and one for an untyped bound (`JLess` today) that
compares numbers inline and falls back to the generic comparison
otherwise. The second form is the one realistic loops need (a parameter
or `a.length` bound). The JIT backends lower each form as the existing
operations.

Native backend: none. Native loops have no dispatch to save, and
the number test the untyped form adds already exists inline in
`_sh_ljs_inc_rjs_inline` and `_sh_ljs_less_rjs_inline`
(include/hermes/VM/static_h.h:1243, :994).

Tests: bytecode FileCheck for a counted loop with a constant, a
parameter and an `a.length` bound; execution tests with NaN, Infinity,
fractional, string and object (`valueOf`, called once per comparison)
bounds, and a bound that changes inside the loop.

### Task 14: JSON.parse key prediction (done)

**Files:** `lib/VM/JSLib/JSONLexer.cpp:283-330` (`scanString` :263, its
scan, hash and `getSymbolID` for keys),
`lib/VM/JSLib/RuntimeJSONParse.cpp:415-473` (`parseValue`'s existing
per-depth hidden-class cache, `hcCache`).

Decision: per (depth, property index) remember the raw bytes and
SymbolID of the previous key; compare the input bytes before scanning
and hashing; fall back on any mismatch. The spec checks whether the
input buffer can move during a parse.

Tests: `json-parse-keys.js` with reordered keys, duplicate keys,
escaped keys equal to a previous raw key, `__proto__` keys (own data
property), a reviver that mutates, and UTF-16 input.

### Task 15: JSON.stringify narrow output and per-class key cache

**Files:** `lib/VM/JSLib/RuntimeJSONStringify.cpp:89,376,604,688,858-880,1113`
(the UTF-16 `output_` buffer; the `toJSON` lookup in
`operationStrValue`; `quoteStringForJSON`; `operationQuote`; the
hidden-class fast path in `operationJO`; the final
`StringPrimitive::create`).

Decisions: write to an 8-bit buffer until the first non-ASCII unit;
cache escaped key bytes per hidden class; skip the `toJSON` lookup when the
receiver's hidden class has no own `toJSON` (recorded with the per-class
key cache; dictionary objects always look up), its prototype is
`Object.prototype` or `Array.prototype`, and an invalidation flag (set
when either prototype gains a `toJSON`) is clear.

Tests: `json-stringify-fast.js`: `toJSON` added to either prototype
between two calls of the same shape; an own `toJSON` on one object of a
shape whose other objects lack it; non-ASCII appearing mid-output;
replacer and space arguments (unchanged path); keys needing escapes.

### Task 16: String.prototype.replace fast path for an unmodified RegExp and a string replacement

Goal: make `str.replace(re, string)` on an unmodified RegExp cost what
its matcher costs plus one output buffer. dz 01a26bb9-4981 ("Octane
RegExp, every statement measured") puts about 25% of the Octane RegExp
gap to Ibex here, and all of j6-marked's 3.38x. The matcher is about 6%
of a short replace; the rest is the generic path around it.

Measured (Release HV64, `-Xjit=off`, cycles, from the issue):

| group | Hermes | Ibex | H/I | share of gap |
|---|---|---|---|---|
| B: global replace, 4 KB, ~56 matches (4 statements) | 7.31 M | 2.71 M | 2.69 | 16% |
| C: replace on short strings (706 statements) | 9.34 M | 6.72 M | 1.39 | 9% |
| B micro: 5-char literal, 56 matches in 4 KB, '' | 620 / match | 88 / match | 7.0 | |
| C micro: `/\#/g` on 9 chars, no match | 627 / call | 148 / call | 4.2 | |

In Octane, group B costs about 700 cycles per match (Ibex 260); group C
about 790 per call with no match (Ibex 350) and 900 with matches
(Ibex 730).

What the code does today for `s.replace(re, str)`, read at this tree:
- Per call: `String.prototype.replace` looks up `@@replace` with
  `getMethod` (lib/VM/JSLib/String.cpp:2210) and calls it through
  `Callable::executeCall2` (:2220). `regExpPrototypeSymbolReplace`
  (lib/VM/JSLib/RegExp.cpp:2629) runs `toString_RJS` on both arguments,
  `getRegExpFlagsInfo` (:2681; its unmodified-prototype check
  `canReadFlagsFromInternalSlot` :2074 is f9e6fd3b4), the
  `Set(rx, "lastIndex", 0)` of a global regexp (:2701), and
  `hasBuiltinExec` (:1926, :2711), which looks `exec` up by name.
- Per exec: since c6d6357f5 the builtin `exec` no longer builds a result
  array in phase 1; `execBuiltinOrGeneric` (:2737) collects match ranges.
  But each exec still runs in its own native frame
  (`runInBuiltinExecFrame` :1234), reads and converts `lastIndex`
  (:976-984) and writes it back on a match (:1061) and on the final
  failure (:1034).
- Per match (phase 2, `replaceBuiltinMatch` :2552): a substring for the
  whole match (:2573), a captures `ArrayStorageSmall` with one substring
  per group (:2580), `getSubstitution` (:2509, defined at :1574), which
  re-parses the template and allocates the replacement string, and two
  `appendUTF16String` calls (:2537-2538) into a UTF-16 accumulator
  (`SmallU16String<32>`, :2796), narrowed again by `createEfficient`
  (:2947, :2954). An ASCII subject and template are widened to UTF-16
  and back; the issue's profile shows `StringView::getUTF16Ref` at 5%.

Decisions:
- The fast path applies when: `searchValue` is a `JSRegExp` whose
  `@@replace` is the intrinsic one, its `exec` is the builtin, its flags
  can be read from the internal slot (the existing check), `lastIndex`
  is a writable own data property holding a number, and the replacement
  is not callable. Extend `RegExpFlagsFastPathCache` (or a sibling with
  the same class-plus-slot scheme) to cover `@@replace` and `exec` on
  `%RegExp.prototype%`, so the check is a class compare and slot loads.
  `lastIndex` must be checked, not assumed: `Object.defineProperty(re,
  "lastIndex", {writable: false})` keeps the own property count the flags
  check uses but makes the spec's `Set` throw, and a non-global regexp
  whose `lastIndex` holds an object runs its `valueOf` in exec.
- Order of checks follows the spec's order of observable steps: the
  `@@replace` check replaces `GetMethod` in `String.prototype.replace`;
  the rest runs after `ToString(string)` and `ToString(replaceValue)`,
  which can run user code that changes the regexp or its prototype.
- Inside the fast path no user code runs, so the intermediate
  `lastIndex` values are not observable: write only the final value the
  spec leaves (0 after a global replace; unchanged for non-global,
  non-sticky). Sticky regexps take the existing path in the first
  version. The legacy RegExp statics (`regExpLastMatch` and friends,
  lib/VM/JSRegExp.cpp:405-410) still reflect the last successful match.
- Parse the template once per call into literal runs and references
  (`$&`, `` $` ``, `$'`, `$n`, `$nn`, `$<name>`, `$$`). `$<name>` reads the
  capture through the group-name mapping: the groups object is created
  with a null prototype (`buildGroupsObject` :746), so skipping it is
  unobservable.
- Collect match ranges, then write the output once: source runs and
  expanded references straight into one buffer, 8-bit when the subject
  and template are ASCII, UTF-16 otherwise; no per-match substrings,
  captures arrays or replacement strings.
- Frames: today each exec gets the exec frame so stack traces, the
  debugger and the sampling profiler see a call of `exec`
  (:1226-1233). Keep one exec frame around each search unless the
  profile shows it matters; dropping it is a Review Focus 5 decision
  with its own test.
- Callbacks and the generic path are unchanged.

Native backend: none beyond tests. Every tier and native code reach
`String.prototype.replace` as the same native function, so the fast
path applies to them unchanged; the tests also run under
`%shermes -exec`.

Tests:
- `regexp-replace-fast.js`, each case compared with the expected
  spec result (Node 22 is not an oracle for `flags`, see dz
  01a26d28-efb9): `$&`, `` $` ``, `$'`, `$1`, `$01`, `$10` with fewer
  than 10 groups, `$<name>` with and without named groups, `$$`, a
  trailing `$`; empty matches with and without `u` over a surrogate
  pair; global and non-global; ASCII subject with a non-ASCII template
  and the reverse.
- Fallbacks, each must give the spec result and fails if the fast path
  ignores the condition: an own `exec` on the regexp (called once per
  exec); a replaced `RegExp.prototype[Symbol.replace]`; a non-writable
  `lastIndex` on a global regexp (TypeError); an object `lastIndex` on a
  non-global regexp (its `valueOf` runs once); a replacement whose
  `toString` adds an own `exec` to the regexp (the added `exec` runs);
  a subclass of RegExp; `lastIndex` after the call (0 for global).
- `RegExp.lastMatch`/`RegExp.$1` after a fast-path replace.
- Counter: a `HERMES_SLOW_STATISTIC` for fast-path calls, checked with
  `REQUIRES: slow_debug`, with exact counts derived in writing, so the
  fallback tests prove they fell back.

Gate: the B and C micros and j6-marked (Task 0); the per-statement
harness sums for groups B and C; groups D (exec) and E (split) must not
regress. The bound: if Hermes reached Ibex's per-match and per-call
costs, groups B and C would save 4.60 + 2.62 = 7.2 Mcyc of the 56.1;
the spec sets the target from Step A's profile.

### Task 17: Boot trims, runtime side (done)

**Files:** `lib/InternalJavaScript/05-IteratorHelperDependencies.js`,
`lib/VM/GCBase.cpp:66-73` (two `std::random_device` calls per key on
64-bit), `lib/VM/ComputedPropertyCache.cpp:36-37` (the constructor
allocates the table), `lib/VM/Runtime.cpp` (init).

Decisions: replace the es-shims intrinsic table in file 05 with direct
references; fill the pointer-encryption keys with one OS random call;
allocate the computed property cache on first use; hold the GC mutex
once for the duration of runtime initialisation.

Tests: iterator-helper tests (existing lit and test262 subset) pass;
`Object.getOwnPropertyNames(Iterator.prototype)` order unchanged (new
test); a unit test that the encryption keys differ between runtimes.

Gate: `hvm` boot instructions and page faults (perf stat, 200 runs).

### Task 18: Boot trims, Hades side (done)

**Files:** `lib/VM/gcs/HadesGC.cpp:1174-1221,1450-1451,3648` (the
`Executor` class, which starts its thread in the constructor; its
creation in the `HadesGC` constructor; `markBitArray().set()` in
`createSegmentImpl`), `API/hermes/hermes.cpp:1165-1168`
(`HFContext::finalize`), `lib/Support/SerialExecutor.cpp:34-93`
(`SerialExecutor::add`, which already starts its thread on the first
task).

Decisions: start the background executor on the first old-generation
collection; set segment mark bits lazily (the spec must show the sweep
invariants hold) or skip this part; finalize JSI host-function contexts
inline when the executor has no thread.

Tests: GC lit tests on Release and Debug (HV32 Release changes the
schedule); a test that a runtime that never collects the old generation
creates no thread; existing JSI finalizer tests.

### Task 19: Required-literal prefilter in the regex engine (done)

Goal: reject a search, before running the matcher, when the input lacks
a literal that every match must contain. dz 01a26bb9-4981 ("Retest" and
"Octane RegExp, every statement measured") traces 86% of the Octane
RegExp gap to Ibex to one regex that never matches, `re17`,
`/(^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\"/g`, in two `replace(re17, '')`
statements of block 1 (group A: Hermes 24.70 Mcyc, Ibex 0.70, 35.5x).
Its first character can be anything but a backslash, so the start
filter (lib/Regex/Executor.cpp:1055-1100, used by `Context::match`
:1120-1190) passes almost every position and the backtracking matcher
starts at each one: about 290 instructions per position, 67M
instructions per 100 replaces on a 2.3 KB string. Ibex searches for the
literal `"\/Qngr(` and rejects the string in 0.3M instructions per 100
replaces, with nothing cached across strings.

Expected gain: group A from 24.70 Mcyc to near Ibex's 0.70 (what remains
is the per-call replace cost, Task 16's group C); the Octane RegExp
per-statement sum from 56.1 to about 32 Mcyc (Ibex 28.2), so the ratio
from 1.99 to about 1.14. Any non-matching scan with a mandatory literal
gains the same way; matching inputs pay one substring search more.

**Files:** `include/hermes/Regex/Regex.h:408-416` (in
`parseWithBackRefLimit`, where the match constraints and the start set
are computed; the new analysis goes next to them), `:164-181`
(`compile()`, which writes the header), `include/hermes/Regex/RegexNode.h`
(`matchConstraintsForList` :162, `addStartSetForList` :185, and the node
classes: `LoopNode` :284, `AlternationNode` :438, `BackRefNode` :622,
`MatchAnyNode` :766, `MatchCharNode` :847, `BracketNode` :1002,
`LookaroundNode` :1475), `include/hermes/Regex/RegexBytecode.h:286-315`
(`RegexBytecodeHeader`, packed, 24 bytes, `static_assert`),
`lib/Regex/Executor.cpp:1721-1778` (`searchWithBytecodeImpl`; its early
reject `satisfiesConstraints` at :1736 is where the prefilter goes),
`lib/Regex/RegexSerialization.cpp:355` (the dump's `StartSet:` line),
`lib/VM/JSRegExp.cpp:320-410` (`performSearch`, `JSRegExp::search`;
ASCII input takes the 8-bit path at :384).

Decisions:
- Analysis at compile time, by a per-node method like `addStartSet`
  whose base answers "no literal", so a node type that does not override
  it loses the prefilter rather than matches. A literal is taken only
  from nodes every match consumes: a run of `MatchCharNode`s and
  single-member brackets in sequence; a loop with `min >= 1` contributes
  its body once; an alternation contributes only a literal common to
  all alternatives (or nothing; a set of literals is a later extension).
  Lookarounds contribute nothing: a lookbehind may read before the
  search start. Back-references, `.`, multi-member brackets and `v`-flag
  class strings end a run.
- Keep the longest run (ties: the one whose rarest byte is rarest by a
  fixed byte-frequency table), up to a small cap (e.g. 16 units).
  Case-insensitive regexps get no literal in the first version: under
  `/iu`, U+017F and U+212A fold to `s` and `k` (the start filter handles
  this case already, see 01f31d748), so an ASCII search would miss
  matches.
- Search the literal in `[start, length)` once per search, with
  `memchr` on its rarest byte then a compare (8-bit input) or the same on
  `char16_t` units; no match means `NoMatch` before the matcher runs.
- Only searches that try several positions use it, as the start filter
  (Executor.cpp:1129-1140): sticky and `^`-anchored searches
  (`onlyAtStart`, :1755) skip it, so a sticky loop, which tries one
  position per call, stays linear rather than rescanning the rest of the
  input per call. `@@split` searches without sticky (the spec's sticky
  splitter is emulated, lib/VM/JSLib/RegExp.cpp:3013-3019, :3104), so it
  gets the prefilter.
- Optional, in the spec only if it measures: when the regex's prefix
  before the literal has a bounded width `W`, start the matcher at
  `max(start, p - W)` for the first occurrence `p`. Any match starting
  at `q` contains an occurrence at some `p' >= q`, and `p' <= q + W`,
  so `q >= p - W`. Under `/u` the start must not split a surrogate pair:
  `advanceStringIndex` never tries a low surrogate after a high one.
- The literal is stored in the regex bytecode (a header extension or a
  leading instruction), which HBC files and SH units carry: a bytecode
  format change (no version bump, Global Constraints), and C generated
  by an older shermes must be regenerated, as with the start filter
  (01f31d748).
  The dump prints it.

Native backend: none beyond tests. The prefilter is in lib/Regex, which
the interpreter, the JIT and native code all reach through
`JSRegExp::search`; tests also run under `%shermes -exec`.

Tests:
- `test/Regex/required-literal-dump.js` (bytecode dump, FileCheck): the
  literal chosen for `re17`, for a literal inside a `+` loop, for an
  alternation with and without a common literal, and none for `/i`,
  lookarounds, back-references and `x*`.
- `regexp-required-literal.js` (execution; compare with the spec
  result): non-matching scans of `re17` and of a literal in each position
  of the pattern; matching inputs where the literal occurs only inside
  the match, first at the very end of the input, and overlapping a
  failed earlier attempt; `lastIndex` at, before and past the literal;
  a lookbehind that reads before `lastIndex`; non-ASCII subjects (8- and
  16-bit paths); `/u` with surrogate pairs; sticky and anchored regexps
  (prefilter off). Mutation: dropping the `min >= 1` condition on loops
  fails the `x*` and `(?:ab)*c` cases.
- A counter (`HERMES_SLOW_STATISTIC` of prefilter rejects, `REQUIRES:
  slow_debug`) on the non-matching scan, with the count derived in
  writing, so the test fails before the feature.

Gate: the group-A micro and the per-statement harness sum for group A;
Octane RegExp; groups D (exec) and E (split) must not regress.

### Task 20: Large built-in objects built with one hidden class (done)

Done by "VM: build the large built-in objects with one hidden class".
Spec: doc/superpowers/specs/2026-12-19-builtin-single-owner-classes-design.md;
plan: doc/superpowers/plans/2026-12-21-builtin-single-owner-classes.md.

Each of 27 built-in objects with five or more properties of its own is
filled inside a `BuiltinObjectScope`: a presized dictionary while it is
filled, published at the end as a single-owner hidden class, which the
property caches treat as an ordinary class. (The global object has more
than 64 properties by then in most configurations and stays a
dictionary, as today.) While the class is
single-owner, a change to the object's shape replaces it with a fresh
class; a delete, the add past 64 properties and the fourth prototype
change make it a dictionary, as today. Objects that share a class today
are not marked and still share it.

Measured (Release `hvm`, boot-empty, per runtime): HV64 1.839M -> 1.551M
user instructions (-15.7%), HV32 1.976M -> 1.671M (-15.4%); bytes
allocated at boot 216.5 -> 150.7 KB (HV64), 170.5 -> 115.9 KB (HV32);
hidden classes created 942 -> 448. Octane and React unchanged (geomean
1.003 interpreter, 1.000 JIT).

Next for start-up: static tables for the built-ins' methods (the other
half of `defineMethod`), then the GC mutex held for all of runtime
creation, which Task 17 dropped.

### Task 21: Direct property adds for built-ins under construction (done)

Done by "VM: add properties to built-in objects under construction
directly".
Spec: doc/superpowers/specs/2026-12-23-builtin-direct-property-add-design.md;
plan: doc/superpowers/plans/2026-12-23-builtin-direct-property-add.md.

This replaced the static tables planned after Task 20: filling an object
lazily from a table moves the cost to first use, and a table filled
eagerly still pays for each add. An object inside a `BuiltinObjectScope`
already has room for its properties, so `JSObject::addBuiltinProperty`
appends to the map and stores the slot without the lookup, the checks
and the growth of `defineOwnProperty`. It asserts its preconditions and
aborts in every build if it finds no room. `defineMethod`,
`defineAccessor` and `defineProperty` have overloads that take the scope
and use it (293 call sites), and `defineSystemConstructor` adds the
global property the same way. The bound of the global object's scope is
now exact for the build (66, +1 with the debugger, +4 with Intl), so a
debug build of any configuration catches a global added without raising
it, in a runtime created with every option on.

Measured (Release `hvm`, boot-empty, per runtime): HV64 1.551M -> 1.387M
user instructions (-164k, -10.6%), HV32 1.671M -> 1.501M (-169k,
-10.1%); a cold process 4.014M -> 3.850M (HV64). In-place adds on the
general path during runtime creation: 552 -> 86. The estimate was
205k-240k: each of the 466 adds that moved saves about 350
instructions, not the 470 estimated. The built-in objects are unchanged (a dump of
every object reachable from the global object is identical on HV64,
HV32 and boxed doubles). Octane and React: geomean 0.997 interpreter,
1.000 JIT. In the interpreter deltablue is up 5%, gbemu down 4% and
navier-stokes down 5%; the interpreter loop's code is identical in the
two binaries and sits 112 bytes further, and the JIT runs show none of
the three.

The 86 adds left on the general path: 25 direct `defineOwnProperty`
calls in `initGlobalObject`, 17 in
`Callable::defineNameLengthAndPrototype`, 11 for the console bindings,
16 for the `Math` and `Number` constants, and the rest in ones and
twos. No Intl build was run (Linux cannot configure it); its counts
were checked by reading.

### Task 22: Card boundary table filled in runs (done)

Done by "Hades: fill the card boundary table in runs".
Plan: doc/superpowers/plans/2026-12-25-card-boundary-run-fill.md.

`CardBoundaryTable::updateBoundaries` wrote one table entry per
512-byte card that a cell covers, one entry per loop iteration, at
about 17 instructions each. Its only caller outside the unit test is
`FixedSizeHeapSegment::setCellHead`, which Hades calls for the cells
and free-list cells it creates in the old generation's fixed-size
segments (jumbo segments have no table). After the first card the
entries are runs of equal values (one entry with exponent 0, two with
exponent 1, four with exponent 2, and so on), and each run is now
filled with `memset`. The table's contents and the function's contract
do not change; a unit test pins every entry. Cells that cross one
boundary write one entry and call nothing, as before.

Where the cost was (Release HV64, x86-64, 2026-12-25): the rest of each
new old-generation segment goes on the free list as one cell of about
4 MB (`OldGen::addSegment`), so one call wrote 8030 entries. For the
first segment that was 9.7% of the instructions of creating a runtime.
In running programs the sweeper's coalescing produces the other large
cells: on splay 25,956 of 1,285,297 calls were for cells of 16 cards or
more, and 1,241,920 were for cells under 512 bytes.

Measured (Release, x86-64):

- Runtime creation, per runtime in a loop of 2000, medians of 6: HV64
  1.385M -> 1.249M user instructions (-136k, -9.8%) and 594k -> 564k
  cycles (-5.0%, ranges disjoint); HV32 1.500M -> 1.364M (-136k, -9.1%)
  and 612k -> 577k cycles (-5.7%). Task-clock per runtime: HV32 284 ->
  278 us (ranges disjoint), HV64 281 -> 276 us (ranges overlap).
- Running programs, fixed work, interpreter, medians of 5:
  earley-boyer 377.158G -> 376.955G instructions (-0.054%, each range
  0.005% wide); splay 51.486G -> 51.391G (-0.18%) and relay-feed-long
  55.891G -> 55.831G (-0.11%), both with overlapping ranges. None rose.
- The share of instruction samples overstated the gain. Before the
  change `updateBoundaries` had 0.53% of the samples on splay (0.26% on
  relay-feed-long, 0.12% on earley-boyer, at most 0.13% on the rest of
  Octane and React). After it the function has 0.42% on splay and
  `memset` went from 0.02% to 0.09%: most of the samples are on the
  calls for cells that cross one boundary, which this change leaves as
  they were.
- Octane and React, 9 rounds: geomean 1.001 interpreter, 1.003 JIT;
  every benchmark between 0.989 and 1.026 with overlapping ranges.

Native backend and JIT: no part; neither names the table.

Next for start-up: the GC mutex held for all of runtime creation, which
Task 17 dropped.

## Decisions for the user

- Default initial heap (dz 01a26bb9-496f): lowering `InitHeapSize` from
  32 MiB to 8 MiB halved peak RSS on the JSON workload at +2.5%
  instructions. This is a product default; decide before anyone changes
  it.
