# Direct Property Adds for Built-in Objects, Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a property defined on a built-in object inside its
`BuiltinObjectScope` is appended to the object's map and stored in its
slot directly, without the general `defineOwnProperty` path.

**Architecture:** one function, `JSObject::addBuiltinProperty`, encodes
the value and then does the append and the store with no allocation; it
asserts what its caller guarantees and aborts if the map or the slot
storage has no room. The JSLib helpers get overloads that take the scope
and call it; the calls inside the 27 scopes switch to the overloads.

**Tech Stack:** C++17 (lib/VM, lib/VM/JSLib), GTest.

**Spec:** doc/superpowers/specs/2026-12-23-builtin-direct-property-add-design.md

Read the spec and `DESIGN-PRINCIPLES.md` before your task. Paths are
relative to `/home/tmikov/work/hermes-ibex-gaps`; shell commands start
with `cd /home/tmikov/work/hermes-ibex-gaps &&`. Line numbers are at the
commit "VM: build the large built-in objects with one hidden class".
Invoke the `gc-safe-coding` skill before editing VM C++.

## Global Constraints

- Never `git stash`, `git reset --hard` or `git clean`; stage files by
  exact path; never push; never bump `BYTECODE_VERSION`.
- Always pass `-Xes6-block-scoping` to `hermes` and `hermesc`.
- No change to what a JS program can observe: every built-in object has
  the same properties in the same order with the same attributes and
  values, and the same class kind after its scope closes.
- The general path is untouched. Only two existing functions outside
  `lib/VM/JSLib` may be edited, `DictPropertyMap::findOrAdd` and
  `JSObject::addOwnProperty`, and only to share code with the new
  functions; the Release code generated for each must be the same before
  and after (Task 1, Step 7). If it is not, the new function carries its
  own copy of those lines, with a comment in both places naming the
  other.
- Nothing is decided at run time: the direct add asserts its
  preconditions and has no fallback. Its only checks in a Release build
  are the two for room, and each calls `hermes_fatal`.
- A helper call on an object outside a scope, and a call that defines a
  property the object already has, are not changed.
- No interpreter, JIT or `StaticH.cpp` code changes.
- Code style per CLAUDE.md: 80 columns, a doc comment on every
  declaration, only one-line methods inline in a class body.
- Every test states in a comment what it fails on. The implementer
  proves it by breaking the code as the task's "Mutations" step says,
  seeing the named test fail, and restoring the code. Report each
  mutation and the test that failed.
- Commit message trailer:
  `Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>`
  This is the repository owner's rule for this branch.

## Decisions taken here

- **The unit tests compare the direct add with
  `JSObject::defineOwnProperty`, not the overloads with the general
  helpers.** `lib/VM/JSLib/JSLibInternal.h` is private to JSLib and no
  unit test includes it. The overloads are covered by every existing
  test, since every built-in is defined through them, and by the
  comparison of the built-ins before and after (Task 2, Step 6). The
  spec's line is amended in this plan's commit.
- **The direct add takes handles and encodes the value itself.** The
  spec has it take the encoded value. With handles, the one allocation
  (boxing a number) and the raw pointers that follow it are in one
  function, which a unit test reaches, and no JSLib code holds a raw
  pointer. The spec's lines are amended in this plan's commit.
- **Two fatal messages**, so that each death test proves its own check:
  `"BuiltinObjectScope count is too small: property map is full"` and
  `"BuiltinObjectScope count is too small: slot storage is full"`.
- **Three assertion messages**, for the same reason:
  `"direct add of a property that exists"`,
  `"direct add to an object that is not under construction"` and
  `"direct add of an index-like name"`.
- **A boxed-doubles tree that sanitizes handles**,
  `cmake-build-boxed-san` (Debug, MallocGC, `HEAP_HV_BOXED`,
  `HERMESVM_SANITIZE_HANDLES=ON`), made in Task 0. No existing tree both
  boxes numbers and moves the heap at every allocation
  (`cmake-build-malloc-san` and `cmake-build-jit-san` are `HEAP_HV_64`).
- **The death tests build their state inside the death statement.**
  `beginBuiltinConstruction` is private, and a scope with a deliberately
  wrong count fails the assertion at its close in a debug build; inside
  `EXPECT_DEATH_IF_SUPPORTED` the scope never closes.
- **Two calls inside scopes keep the general helper**:
  `lib/VM/JSLib/WeakMap.cpp:97` and `lib/VM/JSLib/WeakSet.cpp:73`. Each
  defines `constructor` after `defineSystemConstructor` already did
  (found with a breakpoint on `JSObject::updateOwnProperty`). The other
  redefinitions during runtime creation are not helper calls on a
  scope's object (`lib/VM/JSLib/GlobalObject.cpp:454`, `:707`, `:714`,
  `lib/VM/JSLib/GeneratorFunction.cpp:51`,
  `lib/VM/JSLib/AsyncFunction.cpp:66`).
- **Tools and baselines live in `/tmp/claude-1000/ibexgaps/direct/`**,
  made by the controller in Task 0 before anything is rebuilt.

## Review Focus

1. **A number through the direct add when numbers are boxed.** Encoding
   it allocates, so every raw pointer must be read after it. No built-in
   defines a number through the helpers today (`Math.PI` and the `Number`
   constants call `JSObject::defineOwnProperty`,
   `lib/VM/JSLib/Math.cpp:422`, `lib/VM/JSLib/Number.cpp:98`), so only a
   unit test can show it: Task 1's `DirectAddBoxedNumber`, run on
   `cmake-build-boxed-san`.
2. **Direct adds interleaved with general adds in one scope.** Each must
   leave the map and the storage as the other expects. Task 1's
   `DirectAddMixedWithGeneral` test. (A general add that grows the map
   or the storage before a direct add needs a wrong count or a delete,
   both outside the contract; `DirectAddStorageFullDies` still passes
   through a grown map on its way to the abort.)
3. **A scope with `Count::AtMost` that ends below its bound**, filled
   with direct adds: unused capacity is left in the map and the storage
   when the class is published. Task 1's `AtMostWithFewerDirect` test.
4. **A build that moves the heap at every allocation.** The fixture of
   Task 1's tests sanitizes handles at rate 1.0; Task 3 runs
   `check-hermes` on the two handle-sanitizing trees.
5. **A configuration this machine cannot build (Intl).** A wrong bound
   for the global object there aborts at the first runtime creation.
   Nothing here can test it; Task 3's report says so.

---

### Task 0: Tools and baselines (run by the controller)

**Files:**
- Create (not committed): `/tmp/claude-1000/ibexgaps/direct/dump-builtins.js`,
  `disasm-fn.sh`, `count-inplace.gdb`, and `before/`.

- [ ] **Step 1: Save the binaries of the base commit.** Copy
  `bin/hermes` and `bin/hvm` from `cmake-build-release`,
  `cmake-build-release-hv32` and `cmake-build-boxed` to
  `before/{hv64,hv32,boxed}/`. They were built from the base commit's
  code; confirm with `git diff --stat 128cb8ad5 HEAD -- lib include` (no
  output).
- [ ] **Step 2: `dump-builtins.js`.** Walk every object reachable from
  `globalThis` through own properties (values, getters, setters) and
  prototypes, numbering objects in the order first reached. For each
  object print its number and, for each key of
  `Reflect.ownKeys` in order, the key, the attributes, and the value: a
  primitive as itself (`-0`, `NaN` and strings distinguishable), an
  object as its number, an accessor as the numbers of its getter and
  setter. Print the prototype's number too. Save the output of the three
  `before` binaries.
- [ ] **Step 3: `disasm-fn.sh <binary> <demangled-name-prefix>`.** Print
  the disassembly of one function in a form that is equal for equal code
  in two binaries: no instruction addresses or raw bytes; call targets
  by symbol; internal branch targets as function+offset; each
  rip-relative data reference as the C string, or the 8 bytes, it points
  to. Save the output for
  `hermes::vm::DictPropertyMap::findOrAdd` and
  `hermes::vm::JSObject::addOwnProperty` from `before/hv64/hvm`.
- [ ] **Step 4: `count-inplace.gdb`.** The script of the spec's
  Measurements: a breakpoint on `HiddenClass::addPropertyInPlace` that
  counts hits by the nearest caller outside the general path. Save its
  output on the frame-pointer tree `/tmp/claude-1000/ibexgaps/build-fp`
  (552 hits).
- [ ] **Step 5: Baseline instructions.** `measure-so.sh` on
  `before/hv64/hvm` with `boot2/boot.hbc` and on `before/hv32/hvm` with
  `boot2/boot32.hbc`; record both.
- [ ] **Step 6: Configure `cmake-build-boxed-san`** as in "Decisions
  taken here" and build `HermesVMRuntimeTests` and `hermes` in it.

### Task 1: The direct add

**Files:**
- Modify: `include/hermes/VM/DictPropertyMap.h`, `lib/VM/DictPropertyMap.cpp`
- Modify: `include/hermes/VM/HiddenClass.h`, `lib/VM/HiddenClass.cpp`
- Modify: `include/hermes/VM/JSObject.h`, `lib/VM/JSObject.cpp`
- Modify: `include/hermes/VM/BuiltinObjectScope.h`
- Test: `unittests/VMRuntime/BuiltinObjectScopeTest.cpp`

**Interfaces:**
- Consumes: `DictPropertyMap::lookupEntryFor`
  (`include/hermes/VM/DictPropertyMap.h:589-625`),
  `DictPropertyMap::allocatePropertySlot`
  (`lib/VM/DictPropertyMap.cpp:277-299`), `HiddenClass::computeFlags`
  (`include/hermes/VM/HiddenClass.h:1079-1088`),
  `Runtime::incParentCacheEpoch` (`include/hermes/VM/Runtime.h:756`),
  the test accessors `DictPropertyMap::getCapacityForTest`,
  `HiddenClass::getPropertyMapForTest`, `JSObject::getPropStorageForTest`.
- Produces:
  - `static bool DictPropertyMap::addNewWithinCapacity(DictPropertyMap *self, Runtime &runtime, SymbolID id, NamedPropertyDescriptor desc)`:
    \pre `id` is not in the map (asserted). Returns false with the map
    unchanged if the descriptor array is full. Does not allocate.
  - `static SlotIndex HiddenClass::addBuiltinProperty(HiddenClass *self, Runtime &runtime, SymbolID name, PropertyFlags propertyFlags)`:
    \pre `self` is a dictionary; `name` is not a property and is not
    index-like (asserted). `hermes_fatal` with the map message if the map
    is full. Does not allocate. Returns the slot.
  - `static void JSObject::addBuiltinProperty(Handle<JSObject> selfHandle, Runtime &runtime, SymbolID name, PropertyFlags propertyFlags, Handle<> valueOrAccessor)`:
    public. \pre as in the spec, "The direct add". Encodes the value
    with `SmallHermesValue::encodeHermesValue`, which allocates for a
    number that has to be boxed; nothing after that allocates.
    `hermes_fatal` with the storage message if the slot does not fit.
  - `static PropertyFlags JSObject::newPropertyFlags(DefinePropertyFlags dpFlags)`:
    public, inline. The conversion at `lib/VM/JSObject.cpp:3362-3377`;
    `addOwnProperty` calls it. (As built: Step 7's fallback was taken,
    so it is a copy, and `NewPropertyFlagsSameAsGeneral` compares the
    two over every flag combination.)
  - `Runtime &BuiltinObjectScope::getRuntime() const` and
    `Handle<JSObject> BuiltinObjectScope::getObject() const`.

- [ ] **Step 1: Write the failing tests** in
  `unittests/VMRuntime/BuiltinObjectScopeTest.cpp`, in the
  `BuiltinObjectScopeTest` fixture (it sanitizes handles at rate 1.0).

  - `DirectAddSameAsGeneral`: two fresh objects, each in a scope of
    `D + 3` properties. Object A gets them through
    `JSObject::addBuiltinProperty` with
    `JSObject::newPropertyFlags(dpf)`, object B through
    `JSObject::defineOwnProperty` with the same `dpf`. The properties, in
    this order: `D` data properties with
    `DefinePropertyFlags::getNewNonEnumerableFlags()`; one accessor
    (`PropertyAccessor::create`, flags as `defineAccessor` builds them,
    `lib/VM/JSLib/JSLibInternal.cpp:198-204`); one data property with
    writable 0 and configurable 0; the last one the number `7`. Assert,
    before and after the scopes close: equal property counts; for each
    name, equal `NamedPropertyDescriptor` flags and slot and equal slot
    values (the two accessor objects by identity with what was passed);
    the same order from
    `HiddenClass::forEachProperty`; equal class flags; after the close,
    both classes single-owner. Fails if a store, a flag, the count or
    the storage size is wrong.
  - `DirectAddMixedWithGeneral`: one scope of `2 * D` properties filled
    alternately through the two ways; every value reads back and the
    order is the order of the adds. Fails if the direct add does not
    leave the map and the storage as the general add expects, or the
    reverse.
  - `DirectAddBoxedNumber`: a scope of `D + 1` properties; `D` direct
    adds of objects, then a direct add of the double `0.1`, which does
    not fit a compressed value
    (`HermesValue32::canInlineCompressibleOrNumberHV64`,
    `include/hermes/VM/SmallHermesValue.h:338`). Under
    `#ifdef HERMESVM_BOXED_DOUBLES`, assert that the slot
    `isBoxedDouble()`. Every value reads back, and the object's class
    has `D + 1` properties. Fails, on `cmake-build-boxed-san`, if the
    object, its class, map or storage is read before the value is
    encoded.
  - `AtMostWithFewerDirect`: a scope with `Count::AtMost` of `D + 6`
    that gets `D + 2` direct adds; after the close the class is
    single-owner with `D + 2` properties and every value reads back.
  - `DirectAddEpoch`: an object marked with
    `JSObject::setCachedUsingEpoch` before its scope opens, as
    `OpenBumpsEpoch` does
    (`unittests/VMRuntime/BuiltinObjectScopeTest.cpp:328-349`); inside
    the scope a direct add changes `runtime.getFullParentCacheEpoch()`.
    A direct add to an unmarked object in a scope does not. Fails if the
    increment is dropped, or done unconditionally.
  - `DirectAddMapFullDies`: inside `EXPECT_DEATH_IF_SUPPORTED(...,
    "property map is full")`: a fresh object, a scope of 2, two direct
    adds, then a setup check that
    `getCapacityForTest() == 2` (if not, `hermes_fatal("test setup")`),
    then a third direct add. Runs in every build. Fails if the map check
    is removed.
  - `DirectAddStorageFullDies`: inside `EXPECT_DEATH_IF_SUPPORTED(...,
    "slot storage is full")`: a fresh object, a scope of 2, `D` adds
    through `JSObject::defineOwnProperty` (they grow the map by
    doubling, to 8, `lib/VM/DictPropertyMap.cpp:175-183`; no indirect
    storage is allocated below `D` slots), a setup check that the map's
    capacity is above `D` and `getPropStorageForTest()` is null (else
    `hermes_fatal("test setup")`), then one direct add. Runs in every
    build. Fails if the storage check is removed.
  - `DirectAddAssertions`, debug builds only (`#ifndef NDEBUG`), one
    `EXPECT_DEATH_IF_SUPPORTED` each, matching the assertion's own
    message from "Decisions taken here", with the whole setup inside the
    death statement: a name the object already has (in a scope of 2,
    after one direct add of that name); an object with an ordinary class
    (no scope); an index-like name, `"0"` (in a scope of 1). Each fails
    if its assertion is removed: the death then has another message or
    does not happen.

- [ ] **Step 2: Run them to see them fail.**

  Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests`
  Expected: compile errors for the undeclared functions.

- [ ] **Step 3: Implement `DictPropertyMap::addNewWithinCapacity`.**
  One probe with `lookupEntryFor`; assert not found; return false if
  `numDescriptors_ == descriptorCapacity_`; then the lines of
  `findOrAdd` after its growth check
  (`lib/VM/DictPropertyMap.cpp:236-247`): the name is written before
  `numDescriptors_` is incremented; then assign the descriptor. Share
  those lines with `findOrAdd` through a private inline function if Step
  7 allows it.

- [ ] **Step 4: Implement `HiddenClass::addBuiltinProperty`.** What
  `addPropertyInPlace` does (`lib/VM/HiddenClass.cpp:602-626`) with
  index-like taken as false: `computeFlags`, `allocatePropertySlot`, the
  map add (`hermes_fatal` on false), `++numProperties_`.

- [ ] **Step 5: Implement `JSObject::newPropertyFlags` and
  `JSObject::addBuiltinProperty`.** The second encodes the value first;
  everything after that runs under a `NoAllocScope` with raw pointers
  read from the handle. Assertions first: the class is a dictionary,
  extensible, not lazy, not a proxy, not a host object;
  `PropStorage::vt.trimSize_ == nullptr`. Then the class add, the check
  that the slot is direct or below the indirect storage's `capacity()`
  (a null storage has capacity 0), the store as
  `allocateNewSlotStorage` does it (`lib/VM/JSObject.cpp:456-460`,
  `:492-507`), and `incParentCacheEpoch` if `isCachedUsingEpoch`.
  The room check comes after the class add because a deleted slot is
  reused from below the storage's size; nothing needs undoing, since the
  failure aborts.

- [ ] **Step 6: `BuiltinObjectScope`.** Add the two accessors. Extend
  the class comment: an object filled with `JSObject::addBuiltinProperty`
  must not have a property deleted inside the scope (a deleted property
  keeps its descriptor), and a direct add that finds no room aborts.

- [ ] **Step 7: Check the two edited functions.**

  Run: `cmake --build cmake-build-release --target hvm`, then
  `/tmp/claude-1000/ibexgaps/direct/disasm-fn.sh cmake-build-release/bin/hvm`
  with `'hermes::vm::DictPropertyMap::findOrAdd('` and
  `'hermes::vm::JSObject::addOwnProperty('`, and `diff` each against
  `/tmp/claude-1000/ibexgaps/direct/before/findOrAdd.dis` and
  `before/addOwnProperty.dis`.
  Expected: no difference. If one differs, give the new function its own
  copy of the lines, restore the old function, add the two comments, and
  run this step again.

- [ ] **Step 8: Run the tests.**

  Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests &&
  cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests
  --gtest_filter='BuiltinObject*:HiddenClass*:DictPropertyMap*'`
  Expected: all pass. Then the same filter on `cmake-build-release`
  (the two no-room death tests must pass there too) and on
  `cmake-build-boxed-san`.

- [ ] **Step 9: Mutations.** One at a time, each restored after:
  1. drop the epoch increment: `DirectAddEpoch` fails;
  2. make the epoch increment unconditional: `DirectAddEpoch` fails;
  3. remove the map check: `DirectAddMapFullDies` fails;
  4. remove the storage check: `DirectAddStorageFullDies` fails;
  5. skip extending the storage's size: `DirectAddSameAsGeneral` fails;
  6. pass the property flags as zero to `computeFlags`:
     `DirectAddSameAsGeneral` fails (class flags, the accessor);
  7. read the object's class into a raw pointer before the value is
     encoded and use it after: `DirectAddBoxedNumber` fails on
     `cmake-build-boxed-san`;
  8. remove each of the three assertions in turn: its case of
     `DirectAddAssertions` fails.

- [ ] **Step 10: Commit.**

  ```bash
  git add include/hermes/VM/DictPropertyMap.h lib/VM/DictPropertyMap.cpp \
    include/hermes/VM/HiddenClass.h lib/VM/HiddenClass.cpp \
    include/hermes/VM/JSObject.h lib/VM/JSObject.cpp \
    include/hermes/VM/BuiltinObjectScope.h \
    unittests/VMRuntime/BuiltinObjectScopeTest.cpp
  git commit -m "VM: add a property to a built-in under construction directly"
  ```

### Task 2: The overloads and the call sites

**Files:**
- Modify: `lib/VM/JSLib/JSLibInternal.h`, `lib/VM/JSLib/JSLibInternal.cpp`
- Modify: the files in `lib/VM/JSLib` that declare a
  `BuiltinObjectScope` (`grep -n BuiltinObjectScope lib/VM/JSLib/*.cpp`:
  27 scopes in 23 files)

**Interfaces:**
- Consumes: from Task 1,
  `static void JSObject::addBuiltinProperty(Handle<JSObject> selfHandle, Runtime &runtime, SymbolID name, PropertyFlags propertyFlags, Handle<> valueOrAccessor)`,
  `static PropertyFlags JSObject::newPropertyFlags(DefinePropertyFlags dpFlags)`,
  `Runtime &BuiltinObjectScope::getRuntime() const`,
  `Handle<JSObject> BuiltinObjectScope::getObject() const`.
- Produces, in `JSLibInternal.h`, each next to the helper it overloads,
  with the same remaining parameters and return value:
  - `NativeFunction *defineMethod(BuiltinObjectScope &scope, SymbolID propertyName, SymbolID methodName, void *context, NativeFunctionPtr nativeFunctionPtr, unsigned paramCount, DefinePropertyFlags dpf)`
  - `NativeFunction *defineMethod(BuiltinObjectScope &scope, SymbolID name, void *context, NativeFunctionPtr nativeFunctionPtr, unsigned paramCount)`
  - `void defineAccessor(BuiltinObjectScope &scope, SymbolID propertyName, SymbolID methodName, void *context, NativeFunctionPtr getterFunc, NativeFunctionPtr setterFunc, bool enumerable, bool configurable)`
  - `void defineAccessor(BuiltinObjectScope &scope, SymbolID name, void *context, NativeFunctionPtr getterFunc, NativeFunctionPtr setterFunc, bool enumerable, bool configurable)`
  - `void defineProperty(BuiltinObjectScope &scope, SymbolID name, Handle<> value)`
  - `void defineProperty(BuiltinObjectScope &scope, SymbolID name, Handle<> value, DefinePropertyFlags dpf)`

- [ ] **Step 1: Implement the overloads.** Each builds the same
  function, accessor or value and the same `DefinePropertyFlags` as the
  helper it overloads (`lib/VM/JSLib/JSLibInternal.cpp:67-92`,
  `:111-128`, `:130-212`, `:214-236`), converts the flags with
  `JSObject::newPropertyFlags`, and calls `JSObject::addBuiltinProperty`
  with the scope's object handle and the value's handle. No overload
  holds a raw pointer. The code that creates the function or the
  accessor is shared with the general helper, not copied. (As built:
  the accessor code is shared; for a method the shared code is the one
  call of `NativeFunction::create`, which both forms make.)

- [ ] **Step 2: `defineSystemConstructor`.** Replace the
  `JSObject::defineOwnProperty` on the global object
  (`lib/VM/JSLib/JSLibInternal.cpp:52-61`) with
  `JSObject::addBuiltinProperty` on `runtime.getGlobal()`, same flags. Add to its doc comment in
  `JSLibInternal.h`: it must be called while the `BuiltinObjectScope` of
  the global object is open, which `initGlobalObject` guarantees
  (`lib/VM/JSLib/GlobalObject.cpp:300`).

- [ ] **Step 3: Convert the call sites.** In each of the 27 scopes,
  every call of `defineMethod`, `defineAccessor` or `defineProperty`
  whose object is the scope's object, made while the scope is open,
  takes the scope in place of the runtime and the object. Rules:
  - a call on another object (a constructor without a scope, for
    example) is not changed;
  - `lib/VM/JSLib/WeakMap.cpp:97` and `lib/VM/JSLib/WeakSet.cpp:73` are
    not changed, with a comment saying the property exists already;
  - where the calls are in a lambda, a macro or a function that receives
    the object (the `Math` table, the typed array macros, the
    `HermesInternal` lambdas), pass or capture the scope;
  - a call of `JSObject::defineOwnProperty` is not changed.

- [ ] **Step 4: Build and run the debug suite.**

  Run: `cmake --build cmake-build-asan --target check-hermes`
  Expected: all pass. The assertions of the direct add run for every
  built-in in every test, so a call converted wrongly fails here.

- [ ] **Step 5: Every call was converted.**

  Run: `cmake --build /tmp/claude-1000/ibexgaps/build-fp --target hvm`,
  then `gdb -q -batch -x /tmp/claude-1000/ibexgaps/direct/count-inplace.gdb
  --args /tmp/claude-1000/ibexgaps/build-fp/bin/hvm
  /tmp/claude-1000/ibexgaps/boot2/boot.hbc`
  Expected: no hit whose caller is `defineMethod`, `defineAccessor` or
  `defineSystemConstructor`. Put the remaining callers and counts in the
  report, with the reason each stays.

- [ ] **Step 6: The built-ins are unchanged.**

  Run: `cmake --build cmake-build-release --target hermes`, then
  `cmake-build-release/bin/hermes -Xes6-block-scoping
  /tmp/claude-1000/ibexgaps/direct/dump-builtins.js` and `diff` with
  `/tmp/claude-1000/ibexgaps/direct/before/hv64.dump`.
  Expected: no difference.

- [ ] **Step 7: Mutations.** One at a time, each restored after:
  1. convert `lib/VM/JSLib/WeakMap.cpp:97` to the overload:
     `cmake-build-asan/bin/hermes` on an empty script dies on the
     assertion that the name is new;
  2. lower the count of the `Array.prototype` scope by one
     (`lib/VM/JSLib/Array.cpp:142`): `cmake-build-release/bin/hermes` on
     an empty script dies with one of the two fatal messages;
  3. in the 5-parameter `defineMethod` overload, use
     `DefinePropertyFlags::getDefaultNewPropertyFlags()`: Step 6's
     `diff` shows methods enumerable.

- [ ] **Step 8: Commit.**

  ```bash
  git add lib/VM/JSLib/JSLibInternal.h lib/VM/JSLib/JSLibInternal.cpp \
    <each converted file by path>
  git commit -m "JSLib: define the built-ins' properties with the direct add"
  ```

### Task 3: Suites and measurements (run by the controller)

- [ ] **Step 1: `check-hermes`** on `cmake-build-release`,
  `cmake-build-release-hv32`, `cmake-build-asan`, `cmake-build-boxed`,
  `cmake-build-jit2-hv32`, `cmake-build-malloc`, `cmake-build-debugger`,
  `cmake-build-malloc-san`, `cmake-build-jit-san` (one known unrelated
  failure there, dz 01a29ba1-6153), and the unit tests on
  `/tmp/claude-1000/ibexgaps/build-snap` and `cmake-build-boxed-san`. The arm64 trees: `test/jit`
  under qemu.
- [ ] **Step 2: The built-ins dump** on HV32 and boxed-doubles Release
  against `before/hv32.dump` and `before/boxed.dump`: no difference.
- [ ] **Step 3: test262** (`~/3rd/test262`, Release, `-j8`): the same
  38958 passes and 0 failures as before.
- [ ] **Step 4: Instructions per runtime**, HV64 and HV32, against Task
  0's baselines. Gate: at least 160k fewer on HV64.
- [ ] **Step 5: Octane and React gate** (the harness and the load gate
  Task 20 used): no benchmark beyond noise.
- [ ] **Step 6: Record.** A roadmap entry after Task 20 in
  `doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md` and a comment
  with the numbers on dz 01a26bb9-495c. The report states that no Intl
  build was run.
