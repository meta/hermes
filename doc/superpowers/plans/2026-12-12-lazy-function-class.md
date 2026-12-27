# Lazy Function Classes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Creating a function whose parent is `Function.prototype`,
`GeneratorFunction.prototype` or `AsyncFunction.prototype` gets its lazy
class without `HiddenClass::updateObjectParentSlowPath`, and gets the same
class object as today.

**Architecture:** Three Runtime HV fields hold the lazy classes for the
three realm function prototypes, taken from `lazyObjectClass_`'s parent
transitions in `initGlobalObject`. `Runtime::getLazyHiddenClassForPrototype`
compares its argument with the three prototypes and, on a match, stores the
cached class into `clazzForPrototypeTmp` and returns that handle; anything
else keeps today's `updateObjectParent` call.

**Tech Stack:** C++17 (Hermes VM), gtest (unittests/VMRuntime),
lit/FileCheck.

**Spec:** doc/superpowers/specs/2026-12-12-lazy-function-class-design.md

Read the spec in full before your task, and `DESIGN-PRINCIPLES.md` (repo
root). Paths are relative to the worktree root
`/home/tmikov/work/hermes-closure-class`. Never `cd` out of it; never
`git stash`, `git reset --hard` or `git clean`; stage files by exact path.

## Global Constraints

- Scope is the spec's: only `getLazyHiddenClassForPrototype`, the three
  fields and their initialization. No change to
  `getHiddenClassForPrototype`, `defineLazyProperties`, `HiddenClass`, the
  JIT emitters or the bytecode.
- Every function gets the class `HiddenClass::updateObjectParent(lazyObjectClass_, proto)`
  returns today (spec, Goals).
- A cache hit stores the class into `clazzForPrototypeTmp` and returns
  `Handle<HiddenClass>::vmcast(&clazzForPrototypeTmp)` (spec, Design).
- Code style per CLAUDE.md: 80 columns, doc comment on every declaration,
  copyright header on new files. Runtime code follows the `gc-safe-coding`
  skill; invoke it before editing VM C++.
- Run individual lit tests with the controller's script, which runs lit
  with the tree's `check-hermes` parameters but only on the given paths:
  `/tmp/claude-1000/closure-class/lit.sh cmake-build-asan <absolute test paths>`.
  Do not use `LIT_FILTER` with `check-hermes`: that target also runs the
  NAPI suites, which ignore the filter.
- Builds: `cmake-build-asan` (Debug, ASan, `HERMES_SLOW_DEBUG` on, so the
  lit feature `slow_debug` is present) and `cmake-build-release` (Release,
  `HERMESVM_ALLOW_JIT=1`) already exist in the worktree. Rebuild a single
  target with `cmake --build <tree> --target <target>`. Full `check-hermes`
  runs and Release rebuilds after a header change take longer than 10
  minutes: they are the controller's, do not start them.

## Facts the tasks build on

- `getLazyHiddenClassForPrototype`: `include/hermes/VM/Runtime-inline.h:60-70`,
  declared at `include/hermes/VM/Runtime.h:664-672` with the warning that
  the result lives in a Runtime PHV field.
- `lazyObjectClass_`: `include/hermes/VM/RuntimeHermesValueFields.def:84`,
  created at `lib/VM/Runtime.cpp:1752-1758` with a null object parent.
  Runtime HV fields are public members (`include/hermes/VM/Runtime.h:244`)
  and marked as roots (`lib/VM/Runtime.cpp:643-644`). An unset object
  field decodes to `nullptr` (`PinnedValue::get`,
  `include/hermes/VM/Handle.h:256`).
- `functionPrototype` (type `NativeFunction`, `.def:21`) is set at
  `lib/VM/JSLib/GlobalObject.cpp:429-439`; `generatorFunctionPrototype` and
  `asyncFunctionPrototype` (type `JSObject`, `.def:105`, `:100`) at
  `:599-605`.
- `HiddenClass::updateObjectParent(Handle<HiddenClass>, Runtime &,
  PseudoHandle<JSObject>)` returns `HiddenClass *`
  (`include/hermes/VM/HiddenClass-inline.h:39-48`); the slow path moves the
  PseudoHandle into Locals before allocating
  (`lib/VM/HiddenClass.cpp:866-868`).
- `NumHCObjectParentChanges` (`lib/VM/HiddenClass.cpp:31-33`, incremented
  at `:846`) is a `HERMES_SLOW_STATISTIC`. `hermes -print-stats` prints
  statistics to stderr at exit, only in builds without `NDEBUG`
  (`lib/CompilerDriver/CompilerDriver.cpp:2344-2347`). The lit feature
  `slow_debug` is set for Debug builds with `HERMES_SLOW_DEBUG`
  (`CMakeLists.txt:818`, `test/lit.cfg:87-88`).
- WeakRef targets stay alive until the end of the current job; the
  existing pattern collects with `gc()` in a later task and checks in the
  task after (`test/hermes/parent-transition-retention.js`, RUN line
  `%hermes -Xmicrotask-queue -O`).
- Pointer-equality pattern for transitions:
  `unittests/VMRuntime/HiddenClassTest.cpp:840-870`.

## Review Focus

1. **A function created before its field is set** (between
   `GlobalObject.cpp:429` and `:605`, or before `initGlobalObject`): it
   must still get a correct class. Covered by the unset-field branch
   returning to the slow path; the identity unit test runs after init, so
   Task 1 Step 3 requires the code to test the field for null before
   returning it.
2. **A lazy function whose prototype is changed before materialization**
   (`Object.setPrototypeOf(f, x)`): the object moves to another class and
   the cached class stays as it is. Task 2's behaviour test checks the
   prototype and a later creation of the same kind.
3. **A user prototype seen just before a run of function creations**: must
   not stay alive. Task 2's retention test.
4. **Many creations of each kind interleaved**: one counter test with all
   five kinds in one loop body (Task 1).
5. **Derived classes and explicit parents** (`class B extends A`): still
   take the slow path and still get the correct parent. Task 2's behaviour
   test checks `Object.getPrototypeOf(B) === A`.

---

### Task 1: Fields, initialization, lookup; identity and counter tests

**Files:**
- Modify: `include/hermes/VM/RuntimeHermesValueFields.def` (after `:84`)
- Modify: `lib/VM/JSLib/GlobalObject.cpp` (after `:439` and after `:605`)
- Modify: `include/hermes/VM/Runtime-inline.h:60-70`
- Modify: `include/hermes/VM/Runtime.h:664-672` (doc comment only)
- Test: `unittests/VMRuntime/HiddenClassTest.cpp`
- Test: `test/hermes/lazy-function-class-stats.js`

**Interfaces:**
- Produces: Runtime HV fields `lazyFunctionClass_`,
  `lazyGeneratorFunctionClass_`, `lazyAsyncFunctionClass_`, all of type
  `HiddenClass`, each with a `///` comment naming its prototype.

- [ ] **Step 1: Write the identity unit test**

`TEST_F(HiddenClassTest, LazyFunctionClassMatchesParentTransitionTest)`.
Hold everything in a `Locals` struct (`PinnedValue<JSObject> proto`,
`PinnedValue<HiddenClass> cached`, `PinnedValue<HiddenClass> viaMap`).
For each pair (prototype field, class field) in
(`functionPrototype`, `lazyFunctionClass_`),
(`generatorFunctionPrototype`, `lazyGeneratorFunctionClass_`),
(`asyncFunctionPrototype`, `lazyAsyncFunctionClass_`):
```cpp
lv.cached = *runtime.getLazyHiddenClassForPrototype(*lv.proto);
lv.viaMap = HiddenClass::updateObjectParent(
    Handle<HiddenClass>::vmcast(&runtime.lazyObjectClass_), runtime,
    createPseudoHandle(*lv.proto));
EXPECT_EQ(*lv.cached, *lv.viaMap);
EXPECT_EQ(*lv.cached, runtime.<class field>.get());
EXPECT_EQ(lv.cached->getObjectParent(runtime), *lv.proto);
```
then `runtime.collect("test");` and the same three checks again. It
fails if a field holds a class outside `lazyObjectClass_`'s transitions.

- [ ] **Step 2: Write the counter test**

`test/hermes/lazy-function-class-stats.js`, `// REQUIRES: slow_debug`.
The file has a line `var N = 1000;` and a loop
`for (var i = 0; i < N; ++i)` whose body creates, and stores into a
preallocated `sink` array, one each of: `function () {}`, `() => {}`,
`function* () {}`, `async function () {}`, `class {}`. It reads no
property of them and defines no derived class. It prints `sink.length`
(5000 or 0) so the result is used. RUN lines:
```
// RUN: sed -e 's/^var N = 1000;$/var N = 0;/' %s > %t.zero.js
// RUN: %hermes -O -print-stats %t.zero.js > %t.zero.out 2>&1
// RUN: %hermes -O -print-stats %s > %t.n.out 2>&1
// RUN: %FileCheck --check-prefix=STATS %s < %t.zero.out
// RUN: %FileCheck --check-prefix=STATS %s < %t.n.out
// RUN: awk '/NumHCObjectParentChanges/ {print $1}' %t.zero.out > %t.zero.txt
// RUN: awk '/NumHCObjectParentChanges/ {print $1}' %t.n.out > %t.n.txt
// RUN: diff %t.zero.txt %t.n.txt
// STATS: NumHCObjectParentChanges
```
The STATS checks make the test fail when the counter is not printed at
all, so the diff never compares two empty files. Compare only the number:
the statistics printer pads every value to the widest value of any counter
(`external/llvh/lib/Support/Statistic.cpp:181-200`), and the loop changes
other counters, so whole lines can differ when the counts are equal. Run on the
unchanged code first: if the zero run prints no `NumHCObjectParentChanges`
line, grep fails and the test is broken; boot creates objects with other
parents, so a nonzero count is expected; report the measured value.

- [ ] **Step 3: Run both tests on the unchanged code**

Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests` fails
to compile (fields do not exist). Run:
`cmake-build-asan/bin/hermes -O -print-stats test/hermes/lazy-function-class-stats.js 2>&1 | grep NumHCObjectParentChanges`
and the same on the `N = 0` copy. Expected: the two counts differ by
exactly 5000 (one slow-path call per created function). Record both
numbers in the report.

- [ ] **Step 4: Implement**

Add the three fields after `lazyObjectClass_` in
`RuntimeHermesValueFields.def`. In `initGlobalObject`, right after
`runtime.functionPrototypeRawPtr = ...` (`:439`), set
`runtime.lazyFunctionClass_` to the result of
`HiddenClass::updateObjectParent(Handle<HiddenClass>::vmcast(&runtime.lazyObjectClass_), runtime, createPseudoHandle<JSObject>(*runtime.functionPrototype))`;
right after `runtime.asyncFunctionPrototype = ...` (`:603-605`), the
same for the other two. In `getLazyHiddenClassForPrototype`, for a
non-null `proto`, compare `proto` with `functionPrototypeRawPtr`
(`JSObject *`, `Runtime.h:939`, kept current by the GC at
`lib/VM/Runtime.cpp:648`), `generatorFunctionPrototype.get()` and
`asyncFunctionPrototype.get()` in that order. Do not use
`functionPrototype.get()`: it is a `NativeFunction *`, and `Callable.h`
includes `Runtime-inline.h` (`include/hermes/VM/Callable.h:15`) before
`NativeFunction` is defined, so the conversion to `JSObject *` does not
compile there; on a match whose class field is non-null, assign that class to
`clazzForPrototypeTmp` and return
`Handle<HiddenClass>::vmcast(&clazzForPrototypeTmp)`. Otherwise keep the
existing code. Nothing in the fast path allocates. Update the declaration's
doc comment in `Runtime.h` to say that the three function prototypes are
served from cached classes.

- [ ] **Step 5: Run the tests**

Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests hermes`
then `cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests --gtest_filter='HiddenClassTest.*'`
Expected: all pass. Run:
`/tmp/claude-1000/closure-class/lit.sh cmake-build-asan $PWD/test/hermes/lazy-function-class-stats.js`.
Expected: PASS.

- [ ] **Step 6: Prove each test fails on a mutation**

Apply each mutation alone, rebuild, run, record the failure, revert:
- M1: initialize `lazyFunctionClass_` with
  `HiddenClass::createRoot(runtime, runtime.functionPrototype, runtime.lazyObjectClass_->getFlags())`
  (a separate class with the right parent and flags): the unit test fails
  at the first `EXPECT_EQ`.
- M2: remove the Normal compare from `getLazyHiddenClassForPrototype`: the
  counter test fails; the N run is larger by 3000 (normal functions,
  arrows and base classes all have `Function.prototype` as parent,
  `lib/VM/Callable.cpp:117-127`, `include/hermes/VM/Callable.h:1149`).
- M3: remove the Generator compare; M4: remove the Async compare: the
  counter test fails each time, larger by 1000.

- [ ] **Step 7: Commit**

```bash
git add include/hermes/VM/RuntimeHermesValueFields.def lib/VM/JSLib/GlobalObject.cpp include/hermes/VM/Runtime-inline.h include/hermes/VM/Runtime.h unittests/VMRuntime/HiddenClassTest.cpp test/hermes/lazy-function-class-stats.js
git commit -m "VM: serve function lazy classes without a transition lookup"
```

### Task 2: Retention and behaviour tests, measurement, issue

**Files:**
- Test: `test/hermes/lazy-function-class-retention.js`
- Test: `test/hermes/lazy-function-class.js`
- Modify: `dz/issues/01a26bb9-4912-74cb-ac0e-ea4e58793abf.md` (via `dz close`)

**Interfaces:**
- Consumes: Task 1's fields and fast path.

- [ ] **Step 1: Write the retention test**

RUN: `%hermes -Xmicrotask-queue -O %s | %FileCheck --match-full-lines %s`.
In order, at top level of the first job:
1. `var sink = new Array(1000); var P = {}; var ref = new WeakRef(P);`
   and `setTimeout(check, 0);` where `check` is a function declared at top
   level whose body is exactly `gc(); print(ref.deref() === undefined);`.
2. `Object.create(P);` (result discarded).
3. `P = undefined;`
4. `for (var i = 0; i < sink.length; ++i) sink[i] = function () {};`
   No other object or function creation after step 2.

The check runs in the next job, after the host checkpoint has released
the WeakRef's hold on `P`; it collects first and evaluates `deref()` right
after, so no allocation between the two can collect `P` by chance. The
test checks the line `true`. It fails if a cache hit returns without
storing into `clazzForPrototypeTmp`.

- [ ] **Step 2: Write the behaviour test**

RUN: `%hermes -O %s | %FileCheck --match-full-lines %s` and
`%hermes -lazy %s | %FileCheck --match-full-lines %s`. Print, with fixed
expected output:
- `Object.getPrototypeOf(f) === Function.prototype` for a normal function,
  an arrow and a base class;
- for two generator functions `g1`, `g2`:
  `Object.getPrototypeOf(g1) === Object.getPrototypeOf(g2)`,
  `Object.getPrototypeOf(g1) !== Function.prototype`, and
  `Object.getPrototypeOf(Object.getPrototypeOf(g1)) === Function.prototype`;
  the same three for two async functions, plus
  `Object.getPrototypeOf(g1) !== Object.getPrototypeOf(a1)`;
- `class A {}; class B extends A {}`: `Object.getPrototypeOf(B) === A`;
- a lazy normal function `f` with `Object.setPrototypeOf(f, X)` before any
  property access: `Object.getPrototypeOf(f) === X`, then `f.name`,
  `f.length`, `typeof f.prototype`; and a function created afterwards
  still has `Function.prototype` as parent;
- materialization after creation: `name`, `length`, `typeof prototype` for
  a normal function, `prototype` absent on an arrow and an async function,
  present on a generator.
This test guards correctness; it passes before Task 1 too.

- [ ] **Step 3: Run both tests and prove the retention test can fail**

Run: `/tmp/claude-1000/closure-class/lit.sh cmake-build-asan $PWD/test/hermes/lazy-function-class*.js`.
Expected: all three tests PASS. Then remove the
`clazzForPrototypeTmp` store from the fast path (return the class field's
handle directly), rebuild `hermes`, and run the retention test. Expected:
FAIL (`false`). Revert. If it does not fail, find which operation after
step 2 overwrites the temporary (`lib/VM` callers of
`getHiddenClassForPrototype`) and remove it from the test.

- [ ] **Step 4: Close the issue**

```bash
dz close 01a26bb9-4912 --as fixed -m "Fixed by the lazy function class cache (spec doc/superpowers/specs/2026-12-12-lazy-function-class-design.md)."
```

- [ ] **Step 5: Commit**

```bash
git add test/hermes/lazy-function-class-retention.js test/hermes/lazy-function-class.js dz/issues/01a26bb9-4912-74cb-ac0e-ea4e58793abf.md
git commit -m "Tests for the lazy function class cache; close dz 01a26bb9-4912"
```

### Controller steps (not for implementers)

- Before Task 1: record the baseline on the unchanged `cmake-build-release`:
  `perf stat -e instructions:u` of `m-alloc-closure` (the Ibex harness
  workload, `/tmp/claude-1000/ibex-cmp/workloads/m-alloc-closure.hermes.js`,
  compiled with that tree's `hermesc -O -emit-binary`), with 20 and 0
  timed iterations; instructions per closure =
  (I20 - I0) / 20M.
- After Task 2: rebuild both trees, run `check-hermes` on both (and the
  unit tests), repeat the measurement and add both numbers to the issue
  comment and the report. Expected drop: about 130 instructions per
  closure (spec).
