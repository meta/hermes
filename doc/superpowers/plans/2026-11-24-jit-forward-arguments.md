# JIT Forward-Arguments Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** JIT code that executes `CallBuiltin applyArguments`
(`f.apply(thisVal, arguments)` and the implicit constructor of a derived
class) builds the target's frame and enters the target through one C++
helper, on x86-64 and arm64, with the results, exceptions and stack
traces it has today.

**Architecture:** A helper `_jit_forward_arguments` in
`lib/VM/JIT/JitHandlers.cpp`, with the signature and frame contract of
`_jit_call_builtin`. It writes the builtin's frame, builds the target's
frame from the calling function's arguments and calls
`VTable::jitCallArray[kind]`, with no handles and no scopes. Both
backends' `Emitter::callBuiltin` pick it at compile time for the one
builtin index. A counter, `NumForwardedCalls`, lets the tests tell the
fast path from a decline.

**Tech Stack:** C++17 (Hermes VM, asmjit emitters), lit/FileCheck, arm64
under qemu-user.

**Spec:** doc/superpowers/specs/2026-11-24-jit-forward-arguments-design.md

Read the spec in full before your task, and `DESIGN-PRINCIPLES.md` (repo
root). Where this plan settles something the spec left open it says
"Spec resolution"; the list is repeated in the last section.

## Global Constraints

- Scope and non-goals are the spec's: JIT only. No change to the
  interpreter, the compiler, the bytecode, `hermesBuiltinApplyArguments`,
  `HermesBuiltin.apply` or `applyWithNewTarget`.
- The helper is exactly
  ```cpp
  SHLegacyValue _jit_forward_arguments(
      SHRuntime *shr,
      SHLegacyValue *frame,
      uint32_t argCount,
      uint32_t builtinMethodID);
  ```
  It holds no `Handle`, `GCScope`, `Locals`, `GCScopeMarkerRAII` or any
  object with a destructor: the call it makes throws by `longjmp`.
- The counter is `JitCounter::NumForwardedCalls`, appended last in
  `JIT_COUNTERS`, incremented once per call that passes the decline
  check, through `runtime.getJITContext().incrementCounter`.
- Every JIT change is made on x86-64 and arm64 in the same task.
- Every C++ change under `lib/VM/` or `include/hermes/VM/` is written
  after invoking the `gc-safe-coding` skill.
- 80 columns, 2-space indent, a doc comment on every declaration.
  Before each commit, format only the changed lines. `git clang-format`
  refuses files with unstaged changes, so:
  `git add <files> && git clang-format HEAD -- <files> && git add <files>`.
- Never `cd`; use absolute paths, `git -C`, or `( cd dir; cmd; )`. The
  working directory is the repo root, `/home/tmikov/work/hermes-x86-jit`
  (`R` below); paths are relative to it.
- Never push or fetch. Never `git stash`, `git reset --hard` or
  `git clean`. Never `git add -A`, `git add .` or `git add dz/issues`:
  stage exact paths. Never touch the untracked
  `2026-09-08-putbyval-typed-array-measurements.md`, `HANDOFF.md`,
  `doc/superpowers/plans/2026-11-18-computed-put-cost-cuts.md` and
  `dz/issues/01a063df-0527-71dc-89c2-2464bff4a1e4.md`.
- Build trees (configured, in the repo root):
  - x86-64, ASan Debug, Hades, JIT forced, `HERMES_SLOW_DEBUG`:
    `cmake-build-x86jit` (HV64, the reference tree),
    `cmake-build-x86jit-hv32` (`HEAP_HV_PREFER32`),
    `cmake-build-x86jit-boxed` (`HEAP_HV_BOXED`);
  - x86-64, ASan Debug, MallocGC: `cmake-build-x86jit-malloc`, and
    `cmake-build-x86jit-hsan` (Handle-SAN);
  - arm64, Debug, Hades, no ASan, run under qemu-user
    (`aarch64/README.md`): `cmake-build-arm64` (HV64),
    `cmake-build-arm64-hv32`, `cmake-build-arm64-boxed`;
  - Release, x86-64: `cmake-build-jit2` (HV64), `cmake-build-jit2-hv32`;
  - `cmake-build-host`: host compilers for the arm64 trees. Before
    building any arm64 tree, once per task:
    `cmake --build cmake-build-host --target hermesc shermes`.

  "The six trees" below are the three x86-64 Hades trees and the three
  arm64 trees.
- Build a tree with `cmake --build <tree> --target hermes hermesc`.
  Rebuild before running tests in it, after every mutation and after
  every restore.
- Lit for a subset, without relinking the unit tests:
  ```bash
  # runlit <tree> <regex>: the lit tests whose path matches <regex>.
  runlit() {
    ( export LIT_FILTER="$2"
      eval "$(ninja -C "$1" -t commands check-hermes | tail -1)" )
  }
  runlit cmake-build-x86jit 'jit/forward-arguments'
  ```
  The whole suite, lit and unit tests:
  `cmake --build <tree> --target check-hermes`. The JIT suite:
  `runlit <tree> 'jit/'`. On the parent commit the reference tree's lit
  suite reports 4833 passes, 6 expected failures, 163 unsupported.
- An arm64 binary by hand:
  `qemu-aarch64-static -L /usr/aarch64-linux-gnu <tree>/bin/hermes ...`.
- Prove-can-fail: every test is shown to FAIL with the mutation the plan
  names for it, on each of the six trees; then the code is restored, the
  tree rebuilt and the test re-run green. A mutation that does not fail
  somewhere is a defect of the test: strengthen the test, do not waive
  the tree. Report each mutation, tree and the failure it produced.
- Measurements only from precompiled bytecode, each build's own
  `hermesc -O -emit-binary`, `taskset -c 2`, rotated order, medians, on
  an otherwise idle machine (no build running).
- `S=/tmp/claude-1000/perf-nov23/fwd`; every temporary file goes there,
  never in the repo. `$S/tests/` holds the six test files of the
  appendix as files, and `$S/trial.patch` a trial of Task 2's code
  against the parent commit, both from the planning; the appendix and
  Task 2 are what binds.
- Commits: one per task; fix rounds are folded into the task's commit
  (`git commit --amend`). Messages follow the `tightening-commit-messages`
  skill: subject at most 72 columns, body wrapped at 72, ``` fences for
  code, last line
  `Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>`.

## Facts measured on the parent commit

Planning ran these on 38ed5445c (the spec's commit; its code is
f70e901c1's), in `cmake-build-x86jit` and, where noted, under qemu in
`cmake-build-arm64`:

- All six test files of the appendix, without their counter RUN lines,
  pass in the interpreter, `-Xjit=force` and `-Xjit -Xjit-threshold=4`;
  the four behaviour files also pass on arm64. The emission test fails:
  the site calls `_jit_call_builtin`.
- `-Xdump-jitcode=3` prints `// CallBuiltin r<N>, <name>, <argc>` at a
  site and `// call <helper>` at each runtime call, on both backends
  (x86-64 `JitEmitter-call.cpp:458-462`, `JitEmitter.cpp:649`; arm64
  `JitEmitter-call.cpp:424-428`, `JitEmitter.cpp:609`).
- Under `-lazy` no `f.apply(this, arguments)` is lowered (no
  `applyArguments` site in the dump), while the implicit constructor of
  a derived class still has `CallBuiltin HermesBuiltin.applyArguments, 4`.
- With `-max-register-stack=1024` the sweep of
  `forward-arguments-stack.js` prints `sweep 453 true` in all three
  tiers, on x86-64 and on arm64.
- With Task 2's code applied as a trial (`$S/trial.patch`), the
  reference tree built without warnings from the new code, every RUN
  line of the six files passed, and the counters were 56, 79, 16 (15
  under `-lazy`) and 6: the numbers derived in the test files (the
  construct test's became 18 and 17 after the final review).
- With the trial applied, each of M1 to M17 of Task 3 was made in turn
  in the reference tree: every one failed the files its row names
  (`$S/dryrun-x86jit.txt`; the "Fails" column is what was seen). That
  is one tree of six; Task 3 does all of them on the committed code.
- In a debug build an `Error` created while a forward is on the stack
  walks the frames and asserts that every JS frame's caller has a
  `SavedIP` (`lib/VM/JSError.cpp:490`). A wrong `SavedIP` in the
  builtin's frame therefore stops there, before any catch dispatch,
  unless the value thrown was made earlier. The `premade` section of
  `forward-arguments-catch.js` throws such a value; under M8 it printed
  `outer handler Error` for `wInner` and `inner handler Error` for
  `wBetween`.
- An async function does not forward (`lib/InternalJavaScript/
  02-AsyncFn.js:24-26`: it "creates the generator object directly").
  Async generators do (`04-AsyncIterator.js:271-275`), so the tests use
  none.

## Review Focus

Inputs the spec implies but none of its tests names. Each has a case in
a test file of Task 1.

1. The wrapper itself is called with `new` and forwards with a plain
   call (RayTrace's shape, `benchmarks/octane/raytrace.js:423-429`): the
   target must see `new.target` undefined although the wrapper's frame
   has one. `V` in `forward-arguments.js`.
2. A wrapper with declared parameters called with fewer and with more
   arguments than it declares: the count forwarded is the call's, not
   the declaration's. `declared` in `forward-arguments.js`.
3. A target that calls the wrapper again, twenty levels deep: the
   frames nest and each level's return restores the level below.
   `wFact` in `forward-arguments.js`.
4. A recursion through a forward: a `RangeError`, and forwards work
   afterwards. With the default register stack it ends at the register
   stack; a second `DEFAULT` run with `-max-register-stack=4194304` ends
   at the native stack. The `DEFAULT` runs of
   `forward-arguments-stack.js`.
5. A target with its own `apply` property: the compiler's guard fails,
   the method is called, and the helper is not reached (the counter
   does not move). `wOwn` in `forward-arguments-decline.js`. A primitive
   receiver forwarded by a strict wrapper (`strictWrap`) is in
   `forward-arguments.js`.

---

### Task 1: The behaviour tests, on the unchanged build

The tests of the spec's sections 1 to 4 pass before the change: the
behaviour is the same by design. Writing them first pins that behaviour
on the parent's code.

**Files:**
- Create: `test/jit/forward-arguments.js`
- Create: `test/jit/forward-arguments-catch.js`
- Create: `test/jit/forward-arguments-construct.js`
- Create: `test/jit/forward-arguments-decline.js`
- Create: `test/jit/forward-arguments-stack.js`

**Interfaces:**
- Consumes: nothing.
- Produces: the five files, each still without its counter lines. Task 2
  adds those lines, which are in the appendix and marked there.

- [ ] **Step 1: Write the five files from the appendix**

Each file is given in full in "Appendix: test files". Copy it exactly,
leaving out every line the appendix marks as a counter line: the RUN
lines that contain `-Xjit-emit-counters`, and the `// CNT:` and
`// CNTLAZY:` lines. `forward-arguments-stack.js` has none.
`forward-arguments-emitted.js` is Task 2's.

- [ ] **Step 2: Rebuild the reference tree and the arm64 HV64 tree**

```bash
cmake --build cmake-build-host --target hermesc shermes
cmake --build cmake-build-x86jit --target hermes hermesc
cmake --build cmake-build-arm64 --target hermes hermesc
```

- [ ] **Step 3: Run the five tests in both trees**

```bash
runlit cmake-build-x86jit 'jit/forward-arguments'
runlit cmake-build-arm64 'jit/forward-arguments'
```

Expected in each: 5 passed, 0 failed. A failure here means the file
differs from the appendix or the tree is stale; it is not a reason to
edit expected output.

- [ ] **Step 4: Commit**

```bash
git add test/jit/forward-arguments.js test/jit/forward-arguments-catch.js \
  test/jit/forward-arguments-construct.js \
  test/jit/forward-arguments-decline.js test/jit/forward-arguments-stack.js
git commit   # subject: "JIT: tests for forwarding the caller's arguments"
```

---

### Task 2: The helper, the counter, the emitters, the documentation

**Files:**
- Create: `test/jit/forward-arguments-emitted.js`
- Modify: `test/jit/forward-arguments.js`, `forward-arguments-catch.js`,
  `forward-arguments-construct.js`, `forward-arguments-decline.js` (the
  counter lines)
- Modify: `include/hermes/VM/JIT/JitCounters.h` (end of `JIT_COUNTERS`)
- Modify: `lib/VM/JIT/JitHandlers.h` (after `_jit_call_builtin`, line 183)
- Modify: `lib/VM/JIT/JitHandlers.cpp` (after `_jit_call_builtin`, which
  ends at line 1277)
- Modify: `lib/VM/JIT/x86-64/JitEmitter-call.cpp:457-496`
- Modify: `lib/VM/JIT/arm64/JitEmitter-call.cpp:423-462`
- Modify: `doc/JIT.md` ("Calls to JS (`callImpl`)", line 227; the
  counters item of "Debugging aids", line 1591)

**Interfaces:**
- Consumes: the five test files of Task 1.
- Produces: `_jit_forward_arguments` and `JitCounter::NumForwardedCalls`
  as in Global Constraints; the dump line `// call
  _jit_forward_arguments`; the exit line `NumForwardedCalls: <n>` under
  `-Xjit-emit-counters`. Task 3's mutations are edits of the helper
  body given in Step 4.

- [ ] **Step 1: Write the emission test and add the counter lines**

`test/jit/forward-arguments-emitted.js` from the appendix, exactly. In
the four other files add the lines the appendix marks as counter lines,
at the places it shows them.

- [ ] **Step 2: Run the six tests in the reference tree; see them fail**

```bash
runlit cmake-build-x86jit 'jit/forward-arguments'
```

Expected: `forward-arguments-stack.js` passes; the other five fail.
The emission test fails with `CHECK: // call _jit_forward_arguments`
not found; the four counter runs fail with `CNT: NumForwardedCalls:`
not found (the counter does not exist).

- [ ] **Step 3: Add the counter**

Append to `JIT_COUNTERS` in `include/hermes/VM/JIT/JitCounters.h`,
after `X(NumPutOwnBySlotIdxBoxFallbacks)`, which gains a continuation
backslash:

```cpp
  /* HermesBuiltin.applyArguments calls that                       \
   * _jit_forward_arguments() made itself, not the ones it         \
   * declined to the builtin. Counted by the helper, so only with  \
   * -Xjit-emit-counters. */                                       \
  X(NumForwardedCalls)
```

Both backends print the list from the macro (`lib/VM/JIT/x86-64/
JIT.cpp:37-44`, `lib/VM/JIT/arm64/JIT.cpp:36`); nothing else names the
counters one by one.

- [ ] **Step 4: Add the helper**

Invoke the `gc-safe-coding` skill first. Declaration in
`lib/VM/JIT/JitHandlers.h`, after `_jit_call_builtin`:

```cpp
/// HermesBuiltin.applyArguments called from JIT code, with the signature and
/// frame contract of _jit_call_builtin(): the builtin's frame is at the top of
/// the stack with its arguments populated, the target in the first, the
/// receiver in the second and, when \p argCount is 3, new.target in the
/// third. Builds the target's frame with the arguments of the calling
/// function, whose frame is \p frame, and enters the target the way JIT code
/// enters a callee. A target that is not callable, or a register stack
/// without room for the target's frame, is left to _jit_call_builtin().
SHLegacyValue _jit_forward_arguments(
    SHRuntime *shr,
    SHLegacyValue *frame,
    uint32_t argCount,
    uint32_t builtinMethodID);
```

Definition in `lib/VM/JIT/JitHandlers.cpp`, after `_jit_call_builtin`.
The body is given in full because Task 3's mutations are edits of it.
Its blocks are the spec's seven steps ("The helper"), in order: read and
size (1), decline (2), the builtin's frame (3), the target's frame (4),
the call (5), the restore (6), the construct result (7).

```cpp
SHLegacyValue _jit_forward_arguments(
    SHRuntime *shr,
    SHLegacyValue *frame,
    uint32_t argCount,
    uint32_t builtinMethodID) {
  Runtime &runtime = getRuntime(shr);
  // The builtin's frame. Its arguments are in place and its metadata is not
  // written yet, so getArgRef(), which checks the argument count, cannot be
  // used on it.
  PinnedHermesValue *sp = runtime.getStackPointer();
  auto args = StackFramePtr{sp}.argsBegin();
  StackFramePtr caller{toPHV(frame)};
  HermesValue fn = args[0];
  uint32_t n = caller.getArgCount();
  uint32_t regs = StackFrameLayout::callerOutgoingRegisters(n);

  // Nothing has been written yet, so the builtin sees what it would have
  // seen, and raises the TypeError or the stack overflow itself.
  if (LLVM_UNLIKELY(
          !vmisa<Callable>(fn) || !runtime.checkAvailableStack(regs))) {
    return _jit_call_builtin(shr, frame, argCount, builtinMethodID);
  }
  runtime.getJITContext().incrementCounter(JitCounter::NumForwardedCalls);

  HermesValue newTarget = argCount > 2
      ? static_cast<HermesValue>(args[2])
      : HermesValue::encodeUndefinedValue();
  bool isConstructCall = !newTarget.isUndefined();

  // The builtin's frame, as _jit_call_builtin() writes it. Nothing runs in
  // it, but it is read: a handler in the calling function is chosen by its
  // SavedIP (_jit_find_catch_target()), stack traces print it, and a bound
  // target takes the current frame as the previous frame of the one it
  // builds.
  auto builtinFrame = StackFramePtr::initFrame(
      sp,
      caller,
      runtime.getCurrentIP(),
      /* savedCodeBlock */ nullptr,
      /* locals */ nullptr,
      argCount,
      HermesValue::encodeObjectValue(
          runtime.getBuiltinCallable(builtinMethodID)),
      HermesValue::encodeUndefinedValue());
  builtinFrame.getThisArgRef() = HermesValue::encodeUndefinedValue();
  runtime.setCurrentFrameToTopOfStack();

  // The target's frame, as ScopedNativeCallFrame and the builtin's copy loop
  // build it. Every slot of it is written before the call, the first thing
  // that can allocate.
  PinnedHermesValue *stack = runtime.allocUninitializedStack(regs);
  auto newFrame = StackFramePtr::initFrame(
      stack,
      builtinFrame,
      runtime.getCurrentIP(),
      /* savedCodeBlock */ nullptr,
      /* locals */ nullptr,
      n,
      fn,
      newTarget);
  newFrame.getThisArgRef() = args[1];
  for (uint32_t i = 0; i < n; ++i)
    newFrame.getArgRef(i) = caller.getArgRef(i);

  // Throws by longjmp. Nothing here needs unwinding: no handles, no scopes.
  auto *callee = vmcast<Callable>(fn);
  HermesValue res =
      VTable::jitCallArray[(uint8_t)callee->getKind()](&runtime, callee);

  // The callee left the stack pointer at its own frame and made the
  // builtin's frame current again.
  runtime.restoreStackAndPreviousFrame(StackFramePtr{sp});

  // What Callable::construct() does. The receiver is read from the frame
  // here, after the call: a collection may have moved it.
  if (LLVM_UNLIKELY(isConstructCall && !res.isObject()))
    return args[1];
  return res;
}
```

Why each line is as it is, against the declarations:

- `args[i]` and not `getArgRef(i)` on the builtin's frame:
  `getArgRef` asserts `n < getArgCount()`
  (`include/hermes/VM/StackFrame.h:207-210`), and that slot is not
  written until step 3. `argsBegin()[i]` is the same slot without the
  assertion (`:200-202, 214-216`). On `caller` and `newFrame` the
  metadata is written, so `getArgRef` is right there.
- `isConstructCall` is computed before the call: after it, `newTarget`
  is a raw value that a collection may have left stale. Only its tag
  was needed.
- `fn` and `callee` are raw across no allocation: everything up to the
  table call is `checkAvailableStack`, `incrementCounter`, `initFrame`,
  `getBuiltinCallable` (non-allocating, `JitHandlers.cpp:1251-1254`),
  `allocUninitializedStack` and stores to the register stack.
- `initFrame` writes seven slots (`StackFrame.h:226-249`); the eighth,
  `thisArg`, is written by the next line, for both frames.
- `restoreStackAndPreviousFrame(StackFramePtr{sp})` asserts that the
  current frame is `sp` (`include/hermes/VM/Runtime.h:2483-2491`). Spec
  "The helper" step 6 says why it holds for every callee kind.

- [ ] **Step 5: Call it from both emitters**

In `Emitter::callBuiltin` of `lib/VM/JIT/x86-64/JitEmitter-call.cpp`
and of `lib/VM/JIT/arm64/JitEmitter-call.cpp`, replace the one
`EMIT_RUNTIME_CALL(..., _jit_call_builtin);` with

```cpp
  // Forwarding the caller's arguments has its own helper, with the same
  // signature and frame contract.
  if (builtinIndex == BuiltinMethod::HermesBuiltin_applyArguments) {
    EMIT_RUNTIME_CALL(
        *this,
        SHLegacyValue (*)(SHRuntime *, SHLegacyValue *, uint32_t, uint32_t),
        _jit_forward_arguments);
  } else {
    EMIT_RUNTIME_CALL(
        *this,
        SHLegacyValue (*)(SHRuntime *, SHLegacyValue *, uint32_t, uint32_t),
        _jit_call_builtin);
  }
```

The macro stringizes its last argument for the `// call` comment
(`JitEmitter-internal.h:46-52` on x86-64, `:837-843` on arm64), so the
choice is two invocations, not one with a variable. Nothing before or
after it changes: the argument registers are loaded above and the
result is taken from the first return register below, the same for
both helpers. In the comment above the `#ifndef NDEBUG` block of both
files, "`_jit_call_builtin` initializes it" becomes "the helper called
below initializes it".

- [ ] **Step 6: Build and run in the reference tree and on arm64**

```bash
cmake --build cmake-build-x86jit --target hermes hermesc
runlit cmake-build-x86jit 'jit/forward-arguments'
cmake --build cmake-build-host --target hermesc shermes
cmake --build cmake-build-arm64 --target hermes hermesc
runlit cmake-build-arm64 'jit/forward-arguments'
```

Expected in each: 6 passed. No new compiler warning from the changed
files.

- [ ] **Step 7: The JIT suite in both trees**

```bash
runlit cmake-build-x86jit 'jit/'
runlit cmake-build-arm64 'jit/'
```

Expected: no failure. (The whole suites, on all trees, are Task 3's.)

- [ ] **Step 8: Document it in `doc/JIT.md`**

In "Calls to JS (`callImpl`)", the paragraph that begins "`CallBuiltin`
instead calls the `_jit_call_builtin` C++ handler" gains, after its
first sentence, what the spec's "Docs" section asks for, in the
document's own voice: that the one builtin `HermesBuiltin.applyArguments`
goes to `_jit_forward_arguments` instead, chosen at compile time by the
builtin index; that the helper writes the builtin's frame, builds the
target's frame from the calling function's arguments and calls
`VTable::jitCallArray[kind]`, declining to `_jit_call_builtin` for a
target that is not callable or a register stack without room; that the
builtin's frame stays because the calling function's catch dispatch
reads its `SavedIP` and stack traces print it; and that the interpreter
still calls the builtin. In "Debugging aids", add `NumForwardedCalls`
to the counter list and to the counters that go through
`JITContext::incrementCounter`.

- [ ] **Step 9: Commit**

Format as Global Constraints says, then:

```bash
git add include/hermes/VM/JIT/JitCounters.h lib/VM/JIT/JitHandlers.h \
  lib/VM/JIT/JitHandlers.cpp lib/VM/JIT/x86-64/JitEmitter-call.cpp \
  lib/VM/JIT/arm64/JitEmitter-call.cpp doc/JIT.md \
  test/jit/forward-arguments.js test/jit/forward-arguments-catch.js \
  test/jit/forward-arguments-construct.js \
  test/jit/forward-arguments-decline.js \
  test/jit/forward-arguments-emitted.js
git commit   # subject: "JIT: forward the caller's arguments in one helper"
```

---

### Task 3: Every mutation on the six trees, then the whole suites

**Files:**
- Modify: `test/jit/forward-arguments*.js`, only if a mutation does not
  fail somewhere and a test has to be strengthened
- Scratch: `$S/mut/` (patches, logs, the result table)

**Interfaces:**
- Consumes: the helper body of Task 2 Step 4, the emitter change of
  Step 5, the six test files.
- Produces: `$S/mut/results.txt`, one line per mutation and tree, and
  the suite results; no source change is left behind.

The mutations. Each is a minimal edit of the code as committed by Task
2; "fails" names the test files that must fail and the first thing that
does. `forward-arguments` is abbreviated `fa`.

| # | Edit | Fails |
|---|---|---|
| M1 | copy loop `i + 1 < n` (copies `n - 1`) | `fa.js` (the last argument is whatever the slot held), and four others |
| M2 | `newFrame.getThisArgRef() = args[0];` | `fa.js` (the receiver lines), `fa-construct.js` |
| M3 | the `restoreStackAndPreviousFrame` line removed (step 6) | `fa.js` ("then calls") and `fa-catch.js` (`again()`): the ordinary call after the forward asserts in `assertTopCodeBlockContainsIP` |
| M4 | `runtime.setCurrentFrameToTopOfStack();` removed | `fa.js`, `fa-catch.js`, `fa-construct.js`: the bound targets. `_boundCall` takes the wrapper's frame for its caller (`lib/VM/Callable.cpp:796, 873-876`) and leaves it current, so step 6's assertion fires (`include/hermes/VM/Runtime.h:2485-2487`) |
| M5 | target's `initFrame` gets `caller` as previous frame | all six: step 6's assertion |
| M6 | builtin frame's callee is `HermesValue::encodeUndefinedValue()` | all six |
| M7 | builtin frame's `savedIP` is `nullptr` | `fa-catch.js`: `getOffsetOf` asserts in the catch dispatch of the `premade` section; `fa.js`, `fa-construct.js`, `fa-stack.js`: the trace recorder asserts |
| M8 | builtin frame's `SavedIP` slot restored to what it held before `initFrame` (the slot "not written") | `fa-catch.js`: the `premade` section prints `outer handler Error` for `wInner` and `inner handler Error` for `wBetween`; later the trace recorder asserts, there and in three other files |
| M9 | target's `initFrame` gets `HermesValue::encodeUndefinedValue()` as `newTarget` | `fa-construct.js`, `fa-emitted.js` (its `new Derived` throws) |
| M10 | the final `if` removed (step 7; `return res;` always) | `fa-construct.js`: `D` |
| M11 | the final `if` tests `!args[1].isObject()` | `fa-construct.js` from its first line, `fa-emitted.js` |
| M12 | the final `if` tests `isConstructCall` alone | `fa-construct.js` from its first line, `fa-emitted.js` |
| M13 | the final `if` returns a `HermesValue` copy of `args[1]` taken before the call | `fa-construct.js`: `D`. ASan reports use-after-poison on x86-64; on the arm64 debug trees the store of the stale pointer into the array asserts in the collector's `validPointer` check (in a build without assertions, `d === lastThis` is false) |
| M14 | decline condition is `true` | the `CNT` runs of four files (0). lit stops a file at its first failing RUN line, so the `CNTLAZY` run is not reached |
| M15 | `!vmisa<Callable>(fn) \|\|` removed | `fa-decline.js`: `vmcast<Callable>` of the object that is not callable asserts (`wObj` runs first) |
| M16 | `\|\| !runtime.checkAvailableStack(regs)` removed | `fa-stack.js`: `_sh_alloc_uninitialized_stack` asserts once the frame no longer fits at all (a build without assertions would print a larger count) |
| M17 | x86-64 emitter compares with `BuiltinMethod::HermesBuiltin_apply` | on the x86-64 trees: `fa-emitted.js` and every `CNT` run |
| M18 | arm64 emitter, the same | on the arm64 trees: the same |

M17 is run on the three x86-64 trees and M18 on the three arm64 trees;
M1 to M16 on all six. M8 is written as: read
`sp[StackFrameLayout::SavedIP]` into a local before the first
`initFrame`, store it back after.

- [ ] **Step 1: Write the eighteen patches**

For each mutation: make the edit, `git diff > $S/mut/M<nn>.patch`,
`git checkout -- <the edited file>`. Check that every patch applies to
the clean tree with `git apply --check`.

- [ ] **Step 2: Baseline: build the six trees and run the six tests**

```bash
cmake --build cmake-build-host --target hermesc shermes
for t in cmake-build-x86jit cmake-build-x86jit-hv32 \
    cmake-build-x86jit-boxed cmake-build-arm64 cmake-build-arm64-hv32 \
    cmake-build-arm64-boxed; do
  cmake --build $t --target hermes hermesc
  runlit $t 'jit/forward-arguments'
done
```

Expected: 6 passed in each of the six.

- [ ] **Step 3: Run the matrix**

A driver in `$S/mut/run.sh` that, for each patch: applies it
(`git apply`), builds the trees it is run on (the builds of different
trees may run at the same time), runs
`runlit <tree> 'jit/forward-arguments'` in each and appends to
`$S/mut/results.txt` one line per tree with the mutation, the tree, the
names of the failed tests and, for each, the first line of its failure
from the lit output; then reverses the patch (`git apply -R`) and
checks `git diff --quiet -- lib include`. A build failure is not a
test failure: it is reported as such and the patch is fixed.

Expected: every (mutation, tree) line names at least the test files of
the table's "Fails" column. A file failing is not enough for M8, whose
claim is which handler runs: for M8 the driver also runs, in each tree,

```bash
<tree>/bin/hermes -fno-inline -Xjit=force test/jit/forward-arguments-catch.js 2>&1 | head -3
```

(through `qemu-aarch64-static -L /usr/aarch64-linux-gnu` on arm64) and
records the output, which must be `premade`, `outer handler Error`,
`inner handler Error`. Eighteen mutations at one relink of six
trees each: allow about an hour.

- [ ] **Step 4: Deal with any mutation that did not fail**

If a line has no failed test, or not the one the table names: find out
why on that tree (read the output; do not guess), strengthen the test
so that it fails there, re-verify the test on the parent's behaviour
(interpreter run of the file), re-run that mutation on all its trees,
and note in the report what was changed. The changed test file is then
part of this task's commit. If the table itself is wrong about which
file fails, say so in the report with the output; do not edit the table
to fit.

- [ ] **Step 5: Restore, rebuild, and run the whole suites**

`git diff --quiet -- lib include` must hold. Then:

```bash
for t in cmake-build-x86jit cmake-build-x86jit-hv32 \
    cmake-build-x86jit-boxed; do
  cmake --build $t --target check-hermes
done
for t in cmake-build-arm64 cmake-build-arm64-hv32 cmake-build-arm64-boxed; do
  cmake --build $t --target hermes hermesc
  runlit $t 'jit/'
done
for t in cmake-build-x86jit-malloc cmake-build-x86jit-hsan; do
  cmake --build $t --target hermes hermesc
  runlit $t 'jit/forward-arguments'
done
```

Expected: no failure anywhere. The last loop is beyond the spec's
criteria: MallocGC and Handle-SAN run the six new tests only. If one of
them cannot pass there for a reason that is the configuration's and not
the helper's (the existing emission tests carry
`// UNSUPPORTED: handle_san || gc_malloc` for theirs), give the file
the narrowest `UNSUPPORTED` line with a comment that says why, and
report it.

- [ ] **Step 6: Commit, if a test changed**

Only the strengthened test files, staged by path; the message says
which mutation each change makes fail. If nothing changed there is no
commit; the report is the deliverable.

---

### Task 4: Benchmarks and issues

**Files:**
- Create: four files under `dz/issues/` (by `dz add`)
- Modify: `dz/issues/01a20bbb-3dec-76c8-bd4e-c18eecc4f395.md` (by
  `dz comment`)
- Scratch: `$S/new-64`, `$S/new-32`, `$S/bcn64/`, `$S/bcn32/`,
  `$S/bench-64.txt`, `$S/bench-32.txt`

**Interfaces:**
- Consumes: the committed code of Task 2. From the planning, built on
  the parent commit 38ed5445c: `$S/parent-64`, `$S/parent-32` (Release
  `hermes`), `$S/bcp64/`, `$S/bcp32/` (22 benchmarks compiled by the
  parent's own `hermesc`), and the driver
  `/tmp/claude-1000/perf-nov23/bench.py`.
- Produces: the two result tables, and the issue changes.

- [ ] **Step 1: Build the Release trees and compile the bytecode**

```bash
cmake --build cmake-build-jit2 --target hermes hermesc
cmake --build cmake-build-jit2-hv32 --target hermes hermesc
cp cmake-build-jit2/bin/hermes $S/new-64
cp cmake-build-jit2-hv32/bin/hermes $S/new-32
mkdir -p $S/bcn64 $S/bcn32
for f in $S/bcp64/*.hbc; do
  b=$(basename $f .hbc)
  for d in /tmp/claude-1000/perf-nov23/src benchmarks/octane \
      /home/tmikov/work/react-benchmarks; do
    [ -f $d/$b.js ] && src=$d/$b.js && break
  done
  cmake-build-jit2/bin/hermesc -O -emit-binary -out $S/bcn64/$b.hbc $src
  cmake-build-jit2-hv32/bin/hermesc -O -emit-binary -out $S/bcn32/$b.hbc $src
done
```

Expected: 22 files in each directory, each byte-identical to the
parent's (`cmp`): the compiler did not change. A difference is a
finding to report before measuring.

- [ ] **Step 2: Measure**

Nothing else may be running: check `uptime` (load below 1) and that no
build or test is in progress. `bench.py` takes bytecode directories
relative to `/tmp/claude-1000/perf-nov23`:

```bash
ALL=$(ls $S/bcp64 | sed 's/\.hbc$//' | paste -sd,)
python3 /tmp/claude-1000/perf-nov23/bench.py -r 9 -b $ALL \
  parent=$S/parent-64:fwd/bcp64 new=$S/new-64:fwd/bcn64 | tee $S/bench-64.txt
python3 /tmp/claude-1000/perf-nov23/bench.py -r 9 -b $ALL \
  parent=$S/parent-32:fwd/bcp32 new=$S/new-32:fwd/bcn32 | tee $S/bench-32.txt
```

It runs every benchmark under `-Xjit`, pinned with `taskset -c 2`,
rotating the order, and prints the medians, the ratio and each
configuration's spread (max minus min over the median, in percent).

- [ ] **Step 3: Check the spec's criteria**

- `raytrace`: ratio at least 1.15 in `bench-64.txt` and 1.10 in
  `bench-32.txt`. Where the number comes from: the spike measured
  x1.210 and x1.151 without the builtin's frame (spec "Problem"); this
  helper adds that frame's eight stores and the counter's test, so
  somewhat less is expected, and the ceiling is x1.277 / x1.195.
- Every other benchmark: `100 * |ratio - 1|` no larger than the larger
  of its two spreads, which `bench.py` prints in percent
  (`bench.py:36`; the ratio it prints is a plain quotient). One that is
  outside gets a second run of that benchmark alone with `-r 15`;
  report both.

If `raytrace` is below its bar, or another benchmark is outside its
spread in both runs: stop and report the tables. Do not tune the
helper.

- [ ] **Step 4: File the follow-ups and record the result**

Four issues, `dz add --type task --component jit "<title>" -m -` with
the body on stdin (`--component compiler` for the second). Each body
says what and why in a few lines and names the spec section it comes
from (`doc/superpowers/specs/2026-11-24-jit-forward-arguments-design.md`,
"Non-goals" or "Follow-ups"):

1. Interpreter: make `CallBuiltin applyArguments` an in-loop call.
   About x1.13 on RayTrace in the interpreter (8.0K to 9.0K with the
   wrapper rewritten as a plain call); needs a design for the return
   path, since `Ret` leaves the stack pointer at the callee's frame.
2. `LowerBuiltinCalls`: lower `f.apply(x, arguments)` when `arguments`
   has more than one user. 53 of Box2D's 135 forwarding functions
   forward twice and get no fast path
   (`lib/Optimizer/Scalar/LowerBuiltinCalls.cpp:303-304`).
3. JIT: run a forward's target on the wrapper's own incoming arguments
   when the forward is the last thing the wrapper does. Saves the
   argument copy and the metadata stores; removes the wrapper from
   stack traces.
4. JIT: the cost of `new` on a plain function: `_sh_ljs_create_this`,
   `JSObject::create` and the `prototype` lookup were 25% of a loop of
   `new V(i, 2, 3)` with a three-field constructor.

Then `dz comment 01a20bbb -m -` on the costs issue: the RayTrace
`apply` item is done by this work, with the two measured ratios, and
the four new issue ids.

- [ ] **Step 5: Commit**

```bash
git add dz/issues/<each of the four new files, by exact name> \
  dz/issues/01a20bbb-3dec-76c8-bd4e-c18eecc4f395.md
git commit   # subject: "dz: file the follow-ups of the argument forward"
```

The commit message carries the two `raytrace` lines of the tables.

---

## Spec resolutions

1. **Test files.** The spec's test 4 is two files:
   `forward-arguments-decline.js` (targets that are not callable, with
   an exact counter) and `forward-arguments-stack.js` (the register
   stack boundary and the recursion, compared with the interpreter by
   `diff`, with no counter: how many forwards succeed there is the
   thing being measured). The emission test is one file for both
   backends; it checks comments only.
2. **`-lazy`.** The lazy target is in the construct test, not in test
   1: under `-lazy` the optimizer lowers no `f.apply(this, arguments)`,
   and the implicit constructor's forward, which IRGen emits, is the
   only one left. The spec's text was amended with this plan.
3. **Per-file dump.** The spec's first draft asked for a
   `-Xdump-jitcode` run of each behaviour file. The exact counter says
   more (every forward the file makes took the fast path), so emission
   is pinned once, in the emission test. The spec's text was amended
   with this plan.
4. **Mutations.** The spec's "SavedIP not written, or written as null"
   is two mutations (M8, M7), and "step 7 testing the wrong value" is
   two (M11, M12). The catch test has one thrower more than the spec's
   first draft listed, the one that throws a value made before the
   call; without it M8 never reaches a handler ("Facts measured"). The
   spec's text was amended with this plan.
5. **More cases than the spec lists**: the five of "Review Focus".
6. **Threshold runs** use `-Xjit -Xjit-threshold=4`, as the existing
   tests do (`test/jit/putbyid-add-emitted.js:8`).
7. **MallocGC and Handle-SAN** trees run the new tests only; the spec
   does not ask for them.
8. **After the whole-branch review**: the stack test gained the run
   with 4194304 registers, which is the one bound by the native stack.
   The construct test gained two native-constructor bases, so its
   counters are 18 and 17. Two traces of the calls test start at the
   builtin's frame.

## Appendix: test files

Verbatim. The counter lines, which Task 1 leaves out and Task 2 adds,
are exactly the RUN lines that contain `-Xjit-emit-counters` and the
lines that begin `// CNT`.

### `test/jit/forward-arguments.js`

```js
/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): calls.
// Every case prints the same in the interpreter and under the JIT. The
// forwards counter is the test's own count of forwards made; the CNT run
// checks that the helper's fast path made exactly that many.
//
// Forwards: values 4, V 3, declared 2, wFact 20 (n = 20 down to 1), this 2,
// then-calls 6, targets 12, generators 3, gc 4: 56.

var forwards = 0;

// One code block for every wrapper below: mk(f) forwards to f.
function mk(f) {
  return function w() {
    ++forwards;
    return f.apply(this, arguments);
  };
}

// The frames of a trace, without the source positions.
function frames(e) {
  return e.stack
    .split('\n')
    .slice(1)
    .map(function (l) {
      return l.trim().replace(/\(.*:[0-9]+:[0-9]+\)/, '(js)');
    })
    .join(' < ');
}

function trace(f) {
  try {
    f();
    print('no exception');
  } catch (e) {
    print(e.name + ': ' + frames(e));
  }
}

// The same, from the builtin's frame outwards: for targets whose own
// frames belong to machinery this test is not about.
function traceFromApply(f) {
  try {
    f();
    print('no exception');
  } catch (e) {
    print(
      e.name + ': ' +
        frames(e).replace(/^.* < at apply \(native\)/, 'at apply (native)'),
    );
  }
}

function show() {
  var s = String(this && this.tag) + ' ' + arguments.length + ':';
  for (var i = 0; i < arguments.length && i < 9; ++i)
    s += ' ' + typeof arguments[i] + '=' + String(arguments[i]);
  return s;
}

function sum() {
  var s = 0;
  for (var i = 0; i < arguments.length; ++i) s += arguments[i];
  return this.tag + ' ' + arguments.length + ' ' + s + ' ' +
    arguments[arguments.length - 1];
}

function thrower(x) {
  if (x === 'throw') throw new Error('thrown');
  return 'thrower ' + x;
}

// Called once each, after w() is hot: interpreted in the threshold run.
function coldOnce(x) {
  return 'cold ' + x + ' ' + arguments.length;
}
function coldThrow(x) {
  throw new Error('cold ' + x);
}

function id(x) {
  return x;
}
function thenCalls(a, b) {
  ++forwards;
  var r = show.apply(this, arguments);
  return id(r) + ' | ' + id(a) + id(b);
}

// The wrapper is called with new and forwards with a plain call.
function V() {
  ++forwards;
  this.initialize.apply(this, arguments);
}
V.prototype.initialize = function (x, y) {
  this.x = x;
  this.y = y;
  this.n = arguments.length;
  this.nt = new.target === undefined;
};

// Three declared parameters, called with fewer and with more.
function declared(a, b, c) {
  ++forwards;
  return show.apply(this, arguments);
}

// The target calls the wrapper again.
function fact(n) {
  return n <= 1 ? 1 : n * wFact(n - 1);
}
var wFact = mk(fact);

function sloppyThis() {
  return typeof this;
}
function strictThis() {
  'use strict';
  return typeof this;
}

// A strict wrapper forwards a primitive receiver as it is.
function strictWrap() {
  'use strict';
  ++forwards;
  return strictThis.apply(this, arguments);
}

function gcTarget(a, b) {
  gc();
  return a.v + b.v;
}

function* gen(a, b) {
  yield a;
  yield b;
  yield arguments.length;
}
function boom() {
  throw new Error('init');
}
function* genInit(a = boom()) {
  yield a;
}
async function asyncThrow(x) {
  throw new Error('async ' + x);
}

var recv = {tag: 'recv'};

print('values');
var wShow = mk(show);
print(wShow.call(recv));
print(wShow.call(recv, 1));
print(wShow.call(undefined, 1, 2.5, 's', null, undefined, true, 10n));
var big = [];
for (var i = 0; i < 300; ++i) big.push(i);
print(mk(sum).apply(recv, big));

for (var i = 0; i < 3; ++i) {
  var v = new V(i, 's', 4);
  print(v.x, v.y, v.n, v.nt, v instanceof V);
}
print(declared.call(recv, 1));
print(declared.call(recv, 1, 2, 3, 4, 5));
print(wFact(20));
print(mk(sloppyThis).call(5), strictWrap.call(5));

print('then calls');
for (var i = 0; i < 6; ++i) print(thenCalls.call(recv, i, 'x'));

print('targets');
var wThrower = mk(thrower);
for (var i = 0; i < 6; ++i) thrower(i);
print(wThrower(1));
trace(function () {
  wThrower('throw');
});
print(mk(coldOnce)(1, 2));
trace(function () {
  mk(coldThrow)(3);
});
print(mk(Math.max)(3, 9, 4));
trace(function () {
  mk(JSON.parse)('{');
});
var bound = show.bind(recv, 'b1', 'b2');
print(mk(bound)(3));
trace(function () {
  mk(thrower.bind(null, 'throw'))();
});
var bound2 = bound.bind(null, 'c1');
print(mk(bound2)(4, 5));
trace(function () {
  mk(thrower.bind(null).bind(null, 'throw'))();
});
var proxy = new Proxy(show, {
  apply: function (target, thisVal, args) {
    if (args[0] === 'throw') throw new Error('trap');
    return 'trap ' + thisVal.tag + ' ' + args.length + ' ' + args[1];
  },
});
print(mk(proxy).call(recv, 1, 2, 3));
traceFromApply(function () {
  mk(proxy)('throw');
});

print('generators');
var it = mk(gen)(7, 8, 9);
print(it.next().value, it.next().value, it.next().value, it.next().done);
traceFromApply(function () {
  mk(genInit)();
});
mk(asyncThrow)(5).catch(function (e) {
  // Only the frames from the async function outwards: the ones inside it
  // belong to the internal async machinery.
  print(
    'async',
    e.message,
    frames(e).replace(/^.* < at asyncThrow/, 'at asyncThrow'),
  );
});

print('gc');
var wGc = mk(gcTarget);
for (var i = 0; i < 4; ++i) {
  var a = {v: i};
  var b = {v: i * 10};
  print(wGc(a, b), a.v, b.v);
}

print('forwards', forwards);

// CHECK: values
// CHECK-NEXT: recv 0:
// CHECK-NEXT: recv 1: number=1
// CHECK-NEXT: undefined 7: number=1 number=2.5 string=s object=null undefined=undefined boolean=true bigint=10
// CHECK-NEXT: recv 300 44850 299
// CHECK-NEXT: 0 s 3 true true
// CHECK-NEXT: 1 s 3 true true
// CHECK-NEXT: 2 s 3 true true
// CHECK-NEXT: recv 1: number=1
// CHECK-NEXT: recv 5: number=1 number=2 number=3 number=4 number=5
// CHECK-NEXT: 2432902008176640000
// CHECK-NEXT: object number
// CHECK-NEXT: then calls
// CHECK-NEXT: recv 2: number=0 string=x | 0x
// CHECK-NEXT: recv 2: number=1 string=x | 1x
// CHECK-NEXT: recv 2: number=2 string=x | 2x
// CHECK-NEXT: recv 2: number=3 string=x | 3x
// CHECK-NEXT: recv 2: number=4 string=x | 4x
// CHECK-NEXT: recv 2: number=5 string=x | 5x
// CHECK-NEXT: targets
// CHECK-NEXT: thrower 1
// CHECK-NEXT: Error: at thrower (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: cold 1 2
// CHECK-NEXT: Error: at coldThrow (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: 9
// CHECK-NEXT: SyntaxError: at parse (native) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: recv 3: string=b1 string=b2 number=3
// CHECK-NEXT: Error: at thrower (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: recv 5: string=b1 string=b2 string=c1 number=4 number=5
// CHECK-NEXT: Error: at thrower (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: trap recv 3 2
// CHECK-NEXT: Error: at apply (native) < at w (js) < at anonymous (js) < at traceFromApply (js) < at global (js)
// CHECK-NEXT: generators
// CHECK-NEXT: 7 8 3 true
// CHECK-NEXT: Error: at apply (native) < at w (js) < at anonymous (js) < at traceFromApply (js) < at global (js)
// CHECK-NEXT: gc
// CHECK-NEXT: 0 0 0
// CHECK-NEXT: 11 1 10
// CHECK-NEXT: 22 2 20
// CHECK-NEXT: 33 3 30
// CHECK-NEXT: forwards 56
// CHECK-NEXT: async async 5 at asyncThrow (js) < at apply (native) < at w (js) < at global (js)

// CNT: NumForwardedCalls: 56{{$}}
```

### `test/jit/forward-arguments-catch.js`

```js
/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): the
// forwarding function catches what the target throws. The handler is chosen
// by the SavedIP of the builtin's frame, which the helper writes.
//
// Forwards: a round that throws makes 10 (5 wrappers, 5 again()), one that
// returns makes 5. premade 2 * 2, compiled 3 * 10 + 5, interpreted 5 * 2,
// native 10 + 5, bound 10 + 5: 79.

// The forwarding function has the try. T is the target of every forward.
var T;
var fin = 0;

function ok(x) {
  return 'ok ' + x;
}
function noThrow() {
  return 1;
}
function id(x) {
  return x;
}
// A second forwarding function, called from the handlers. It makes an
// ordinary call after its forward, which needs the stack pointer back where
// it was.
function again() {
  var r = ok.apply(this, arguments);
  return id(r);
}

function wCatch() {
  try {
    return T.apply(this, arguments);
  } catch (e) {
    var o = {m: e.name};
    return 'caught ' + o.m + ', ' + again(1);
  }
}

function wFinally() {
  try {
    return T.apply(this, arguments);
  } finally {
    ++fin;
  }
}
function outFinally(x) {
  try {
    return wFinally(x);
  } catch (e) {
    var o = {m: e.name};
    return 'outer caught ' + o.m + ' fin=' + fin + ', ' + again(2);
  }
}

// The forward is in the inner region. noThrow() is called in the outer
// region only, at the same outgoing frame.
function wInner() {
  try {
    noThrow();
    try {
      return T.apply(this, arguments);
    } catch (e) {
      var o = {m: e.name};
      return 'inner handler ' + o.m + ', ' + again(3);
    }
  } catch (e) {
    return 'outer handler ' + e.name;
  }
}

// The forward is between the two regions. noThrow() is called in the inner
// one.
function wBetween() {
  try {
    try {
      noThrow();
    } catch (e) {
      return 'inner handler ' + e.name;
    }
    return T.apply(this, arguments);
  } catch (e) {
    var o = {m: e.name};
    return 'outer handler ' + o.m + ', ' + again(4);
  }
}

function wRethrow() {
  try {
    return T.apply(this, arguments);
  } catch (e) {
    throw new RangeError('rethrown ' + e.name);
  }
}
function outRethrow(x) {
  try {
    return wRethrow(x);
  } catch (e) {
    var o = {m: e.name};
    return o.m + ' ' + e.message + ', ' + again(5);
  }
}

// The nested shapes go first: they are the ones a stale SavedIP sends to the
// wrong handler, and nothing before them in a round can fail on it.
function round(arg) {
  print(wInner(arg));
  print(wBetween(arg));
  print(wCatch(arg));
  print(outFinally(arg));
  print(outRethrow(arg));
}

// Throws a value made before the call. No stack trace is recorded during
// the forward, so the catch dispatch is the only reader of the builtin's
// frame, and a wrong SavedIP shows as the wrong handler.
var premade = new Error('premade');
function throwPremade() {
  throw premade;
}

function thrower(x) {
  if (x === 'no') return 'returned';
  throw new Error('thrown');
}
// Called once each, after the wrappers are hot: interpreted in the threshold
// run.
function cold1() {
  throw new TypeError('cold');
}
function cold2() {
  throw new TypeError('cold');
}
function cold3() {
  throw new TypeError('cold');
}
function cold4() {
  throw new TypeError('cold');
}
function cold5() {
  throw new TypeError('cold');
}

print('premade');
T = throwPremade;
print(wInner());
print(wBetween());

print('compiled');
T = thrower;
for (var i = 0; i < 3; ++i) round('yes');
round('no');

print('interpreted');
T = cold1;
print(wInner());
T = cold2;
print(wBetween());
T = cold3;
print(wCatch());
T = cold4;
print(outFinally());
T = cold5;
print(outRethrow());

print('native');
T = JSON.parse;
round('{');
round('1');

print('bound');
T = thrower.bind(null);
round('yes');
round('no');

// CHECK: premade
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: compiled
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=1, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=2, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=3, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: interpreted
// CHECK-NEXT: inner handler TypeError, ok 3
// CHECK-NEXT: outer handler TypeError, ok 4
// CHECK-NEXT: caught TypeError, ok 1
// CHECK-NEXT: outer caught TypeError fin=5, ok 2
// CHECK-NEXT: RangeError rethrown TypeError, ok 5
// CHECK-NEXT: native
// CHECK-NEXT: inner handler SyntaxError, ok 3
// CHECK-NEXT: outer handler SyntaxError, ok 4
// CHECK-NEXT: caught SyntaxError, ok 1
// CHECK-NEXT: outer caught SyntaxError fin=6, ok 2
// CHECK-NEXT: RangeError rethrown SyntaxError, ok 5
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: bound
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=8, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned

// CNT: NumForwardedCalls: 79{{$}}
```

### `test/jit/forward-arguments-construct.js`

```js
/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// RUN: %hermes -lazy -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNTLAZY %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): the
// implicit constructor of a derived class, which forwards new.target too.
//
// Forwards: B 6 + 1, C 1, D 3, E 1, F 1, G 2 (G to B, B to A), MyError 1,
// MyArray 1, callsClass 1: 18. Under -lazy the optimizer does not lower
// callsClass's apply, so 17; the implicit constructors forward in IRGen and
// are lowered either way, and their bases are lazy when first forwarded to.

// Every `new` of a derived class below runs its implicit constructor, which
// forwards its arguments and new.target to the base.

class A {
  constructor(a, b) {
    this.nt = new.target.name;
    this.n = arguments.length;
    this.a = a;
    this.b = b;
  }
}
class B extends A {}

function RetObj(a, b) {
  return {kind: 'obj', nt: new.target.name, n: arguments.length, b: b};
}
class C extends RetObj {}

// Returns a primitive after a collection: the result is the receiver, which
// has moved. lastThis keeps the receiver for the identity check.
var lastThis;
function RetPrim(a) {
  this.a = a;
  this.nt = new.target.name;
  lastThis = this;
  gc();
  return 42;
}
class D extends RetPrim {}

function Plain(x, y) {
  this.x = x;
  this.y = y;
  this.nt = new.target.name;
}
var BoundBase = Plain.bind(null, 'bound');
BoundBase.prototype = Plain.prototype;
class E extends BoundBase {}

var ProxyBase = new Proxy(A, {
  construct: function (target, args, newTarget) {
    return {kind: 'trap', n: args.length, nt: newTarget.name};
  },
});
class F extends ProxyBase {}

// Three levels: G's implicit constructor forwards to B's, which forwards to
// A's.
class G extends B {}

// Native constructors as bases: the receiver passed is undefined and the
// base makes the object.
class MyError extends Error {}
class MyArray extends Array {}

function callsClass() {
  return A.apply(this, arguments);
}

print('construct');
for (var i = 0; i < 6; ++i) {
  var b = new B(i, 'x');
  print(b.nt, b.n, b.a, b.b, b instanceof B, b instanceof A);
}
var b0 = new B();
print(b0.nt, b0.n, b0.a);
var c = new C(1, 2, 3);
print(c.kind, c.nt, c.n, c.b, c instanceof C);
for (var i = 0; i < 3; ++i) {
  var d = new D(i);
  // Reuse the memory the receiver was in before it moved.
  var junk = [];
  for (var j = 0; j < 200; ++j) junk.push({a: 'junk', nt: 'junk'});
  d.extra = i + 100;
  print(
    d === lastThis,
    d.a,
    d.nt,
    d.extra,
    d instanceof D,
    Object.keys(d).join(),
  );
}
var e = new E('arg');
print(e.x, e.y, e.nt, e instanceof E, e instanceof Plain);
var f = new F(1, 2, 3, 4);
print(f.kind, f.n, f.nt);
var g = new G(8, 9);
print(g.nt, g.n, g.a, g.b, g instanceof G);
var me = new MyError('msg');
print(me instanceof MyError, me instanceof Error, me.message);
var ma = new MyArray(3);
print(ma instanceof MyArray, Array.isArray(ma), ma.length);
try {
  callsClass(1);
} catch (err) {
  print(err.name, err.message);
}

// CHECK: construct
// CHECK-NEXT: B 2 0 x true true
// CHECK-NEXT: B 2 1 x true true
// CHECK-NEXT: B 2 2 x true true
// CHECK-NEXT: B 2 3 x true true
// CHECK-NEXT: B 2 4 x true true
// CHECK-NEXT: B 2 5 x true true
// CHECK-NEXT: B 0 undefined
// CHECK-NEXT: obj C 3 2 false
// CHECK-NEXT: true 0 D 100 true a,nt,extra
// CHECK-NEXT: true 1 D 101 true a,nt,extra
// CHECK-NEXT: true 2 D 102 true a,nt,extra
// CHECK-NEXT: bound arg E true true
// CHECK-NEXT: trap 4 F
// CHECK-NEXT: G 2 8 9 true
// CHECK-NEXT: true true msg
// CHECK-NEXT: true true 3
// CHECK-NEXT: TypeError Class constructor invoked without new

// CNT: NumForwardedCalls: 18{{$}}
// CNTLAZY: NumForwardedCalls: 17{{$}}
```

### `test/jit/forward-arguments-decline.js`

```js
/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): targets
// the helper declines, which go to the builtin and raise there.
//
// Forwards: wOk 6. wObj and wPrim decline; wOwn fails the compiler's guard
// and never reaches the builtin.

// A target that is not callable. The compiler lowers o.apply(this,
// arguments) whatever o is, behind a guard that o.apply is the real
// Function.prototype.apply, so the builtin's first argument is o.
var o = {apply: Function.prototype.apply};
function wObj() {
  return o.apply(this, arguments);
}
Number.prototype.apply = Function.prototype.apply;
var prim = 5;
function wPrim() {
  return prim.apply(this, arguments);
}
function ok(x) {
  return 'ok ' + x;
}
function wOk() {
  return ok.apply(this, arguments);
}

// A target with its own apply: the guard fails and the forward is an
// ordinary call of that method.
function own() {}
own.apply = function (t, args) {
  return 'own apply ' + args.length;
};
function wOwn() {
  return own.apply(this, arguments);
}

function attempt(f) {
  try {
    print(f(1, 2));
  } catch (e) {
    print(e.name + ': ' + e.message);
  }
}

for (var i = 0; i < 6; ++i) {
  attempt(wObj);
  attempt(wPrim);
  attempt(wOk);
  attempt(wOwn);
}

// CHECK: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2

// CNT: NumForwardedCalls: 6{{$}}
```

### `test/jit/forward-arguments-stack.js`

```js
/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off -max-register-stack=1024 %s > %t.int
// RUN: %FileCheck --match-full-lines %s < %t.int
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -max-register-stack=1024 %s > %t.force && diff %t.int %t.force
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -max-register-stack=1024 %s > %t.thr && diff %t.int %t.thr
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines --check-prefix=DEFAULT %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -max-register-stack=4194304 %s | %FileCheck --match-full-lines --check-prefix=DEFAULT %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): the
// register stack boundary. With 1024 registers the forward in wMax() stops
// fitting at some argument count below 1024; the interpreter's count is the
// reference and the JIT runs must print the same. The helper declines when
// fewer than the target's frame plus the 32-register reserve are free, as
// the builtin does.
//
// Neither DEFAULT run reaches the sweep's boundary. With the default
// register stack the recursion ends when the register stack does, through
// the helper's decline. With 4194304 registers it ends when the native
// stack does, which the helper does not check itself and leaves to the
// callee.

function wMax() {
  return Math.max.apply(this, arguments);
}

// The largest argument count the forward in wMax() has room for. The target
// is native, so nothing but the forward's own frame is allocated.
function sweep(limit) {
  var a = [];
  var largest = -1;
  var successes = 0;
  for (var n = 0; n <= limit; ++n) {
    try {
      if (wMax.apply(null, a) !== (n === 0 ? -Infinity : n - 1))
        throw new Error('wrong result for ' + n);
      largest = n;
      ++successes;
    } catch (e) {
      if (!(e instanceof RangeError)) throw e;
    }
    a.push(n);
  }
  return largest + ' ' + (successes === largest + 1);
}

function rec() {
  return rec.apply(this, arguments);
}

print('sweep', sweep(1024));
try {
  rec(1, 2);
} catch (e) {
  print('recursion', e.name);
}
print('after', wMax(1, 5, 3));

// CHECK: sweep {{[0-9][0-9][0-9]}} true
// CHECK-NEXT: recursion RangeError
// CHECK-NEXT: after 5

// DEFAULT: sweep 1024 true
// DEFAULT-NEXT: recursion RangeError
// DEFAULT-NEXT: after 5
```

### `test/jit/forward-arguments-emitted.js`

```js
/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck %s
// REQUIRES: jit

// What CallBuiltin emits: a call to _jit_forward_arguments for
// HermesBuiltin.applyArguments, with and without new.target, and a call to
// _jit_call_builtin for every other builtin. Only comments are checked, which
// are the same on every backend. Functions are compiled in the order of
// their first call.

function target(a) {
  return a;
}
function wrap() {
  return target.apply(this, arguments);
}
class Base {
  constructor(a) {
    this.a = a;
  }
}
class Derived extends Base {}
function spread(o) {
  return {...o};
}
print(wrap(1), new Derived(2).a, spread({x: 3}).x);

// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'wrap'
// CHECK: // CallBuiltin r{{[0-9]+}}, HermesBuiltin.applyArguments, 3
// CHECK-NOT: // call _jit_call_builtin
// CHECK: // call _jit_forward_arguments
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'Derived'
// CHECK: // CallBuiltin r{{[0-9]+}}, HermesBuiltin.applyArguments, 4
// CHECK-NOT: // call _jit_call_builtin
// CHECK: // call _jit_forward_arguments
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'spread'
// CHECK: // CallBuiltin r{{[0-9]+}}, HermesBuiltin.copyDataProperties, 3
// CHECK-NOT: // call _jit_forward_arguments
// CHECK: // call _jit_call_builtin
// CHECK: 1 2 3
```
