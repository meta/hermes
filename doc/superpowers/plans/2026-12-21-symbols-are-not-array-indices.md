# Symbols Are Not Array Indices Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Only an interned string names an array index: a Symbol whose
description looks like an index (such as `Symbol("5")`) is never treated
as one, in property operations or in heap snapshots.

**Architecture:** A `SymbolID` is either uniqued (an interned string) or
not uniqued (`include/hermes/VM/SymbolID.h:94-101`): a JS Symbol, a
private name or an internal property. `symbolToArrayIndex` parses the
identifier-table entry's text, which for a Symbol is its description,
without looking at the tag. It returns `None` for a not-uniqued
`SymbolID` before parsing. Every caller means string keys, so no caller
needs another change. The heap snapshot writer parses property names
itself and gets the same tag check.

**Tech Stack:** C++17 (VM runtime), lit/FileCheck, gtest (VMRuntime and
JSI API unit tests).

**Spec:** dz issue `01a29180-1011`,
`dz/issues/01a29180-1011-7ee5-8a37-6ba683e49639.md`. Closed by this
change. It is a prerequisite of the sparse `ArrayImpl` design, which
needs that no `ArrayImpl` class ever has `hasIndexLikeProperties`.

## Facts the plan builds on (master e37b8ecfea36)

- `lib/VM/IdentifierTable.cpp:137-149`: `symbolToArrayIndex` parses the
  entry (a `StringPrimitive`, or a lazy ASCII/UTF-16 ref) with
  `toArrayIndex`. It never looks at `id.isUniqued()`. Declared with its
  doc comment at `include/hermes/VM/IdentifierTable.h:150-152`.
- Not-uniqued IDs: a Symbol (`Symbol("5")`, and `Symbol.for("5")`,
  registered but still a Symbol) comes from `createNotUniquedSymbol`
  (`lib/VM/IdentifierTable.cpp:564-593`), whose entry is the description
  string, so its text parses as an index. Private names use the same
  function (`lib/VM/Interpreter-slowpaths.cpp:135`,
  `lib/VM/StaticH.cpp:1779`). Well-known symbols use
  `createNotUniquedLazySymbol` (`IdentifierTable.cpp:556`, registered
  at `lib/VM/Runtime.cpp:1743`), with
  descriptions such as `Symbol.iterator`. Internal property IDs carry
  the not-uniqued bit too (`isSymbolPrimitive` excludes them,
  `include/hermes/VM/Operations.h:590`). None of these should ever be an
  index. Uniqued entries can be eager strings or lazy ASCII/UTF-16
  (`registerLazyIdentifier`, `IdentifierTable.h:120-128`).
- Callers, and what the bug does at each:
  - `lib/VM/JSArray.cpp:797-843`, `JSArray::setLength`: when the class
    has `hasIndexLikeProperties` and the array shrinks, it walks all
    named properties. An index-like name that is not configurable raises
    `adjustedLength` past it (`:824`); configurable ones at or above the
    final `adjustedLength` are deleted. A configurable symbol property
    described `"5"` is deleted; a non-configurable one blocks the
    truncation. Reproduced on a 2026-11-26 build: after
    `s = Symbol("5"); a = [1,2,3,4,5,6]; a[s] = "sym"; a.length = 2`,
    `a[s]` is `undefined` (node: `"sym"`).
  - `lib/VM/HiddenClass.cpp:470`, `:535`, `:556`, `:751`
    (`addProperty` and friends): `isIndexLike` sets the class's
    `hasIndexLikeProperties` (`computeFlags`,
    `include/hermes/VM/HiddenClass.h:955-962`), which is never cleared
    and turns off `hasFastIndexProperties()` and every fast indexed path
    for that object. A symbol property described `"0"` sets it. That is
    also what makes `setLength` above take the named walk.
  - `lib/VM/JSObject.cpp:1411-1430` `getNamedOrIndexed`, `:1550-1567`
    `hasNamedOrIndexed`, `:1901-1924` `putNamedOrIndexed`: on an object
    with indexed storage they route an index-like name to the indexed
    path. JSI's `getProperty`/`hasProperty`/`setProperty` with a
    `PropNameID` call them (`API/hermes/hermes.cpp:2931-2940`,
    `:2964-2973`, `:3003-3018`), and `PropNameID::forSymbol` makes a
    Symbol `PropNameID`. So on an array `[10, 20]`, reading
    `PropNameID::forSymbol(Symbol("0"))` returns `10`, and writing it
    writes element 0.
  - `include/hermes/VM/JSObject.h:1147-1153`: a `HERMES_SLOW_DEBUG`
    assert in the named `defineOwnProperty` that the name is not an
    index. It fires for such a Symbol.
  - `lib/VM/JSObject.cpp:3011-3043`, `JSObject::_snapshotAddEdgesImpl`
    (heap snapshots, `HERMES_MEMORY_INSTRUMENTATION` only; arrays reach
    it from `lib/VM/JSArray.cpp:34-40`): it converts every named key to
    UTF-8 with `convertSymbolToUTF8` and, if `toArrayIndex` accepts the
    text, adds an `Element` edge instead of a `Property` edge. A Symbol
    described `"5"` becomes element 5.
  - Unaffected, because they only see uniqued strings:
    `lib/VM/JSObject.cpp:698` (after the `isPropertyNamePrimitive`
    filter at `:677`) and `:784` (in the `else` of
    `id.isNotUniqued()` at `:768`); `lib/VM/JSLib/Object.cpp:1252`
    (after `isPropertyNamePrimitive` at `:1250`);
    `API/napi/hermes_napi_object.cpp:518` (the symbol comes from
    `getSymbolFromPrimitive` on a string).
- `unittests/API/APITest.cpp`: `HermesRuntimeTest` is parameterized over
  `runtimeGeneratorsWithSandBox()` (`APITest.cpp:4668`), which includes
  `HermesSandboxRuntime`; the sandbox's VM is generated C from the
  revision it was last generated at (`APITest.cpp:457-461`), so it keeps
  the old behavior. Tests skip
  it with `if (dynamic_cast<HermesSandboxRuntime *>(rt.get())) return;`
  and a comment (for example `APITest.cpp:972-975`).
  `SymbolKeys` (`APITest.cpp:2303-`) is the existing Symbol-versus-String
  key test on a plain object.
- `unittests/VMRuntime/IdentifierTableTest.cpp:189-209`
  (`NotUniquedSymbol`) shows the rooted slots for making a not-uniqued
  symbol in a test (`createNotUniquedSymbol(runtime, desc)`, `desc` a
  rooted `StringPrimitive`); check the `CallResult` instead of copying
  its unchecked dereference. `getSymbolHandleForTest(runtime, str, out)`
  (`unittests/VMRuntime/VMRuntimeTestHelpers.h:529-537`) interns a
  string into a rooted slot.
- lit joins a test's `RUN` lines with `&&` (`test/lit.cfg:12`), so when
  the first fails the later ones do not run. Pre-fix and mutation checks
  therefore run each backend directly.
- `unittests/VMRuntime/HeapSnapshotTest.cpp` builds only with
  `HERMES_MEMORY_INSTRUMENTATION`; `PropertyUpdatesTest` (`:1185-1269`)
  checks `Property` edges by name and `ArrayElementsCaptureNumeric`
  (`:1271-`) `Element` edges by index.

## Global Constraints

- Work only in `/data/users/tmikov/jsarray-sparse` (project dir
  `xplat/static_h`). Never `cd`; never touch other checkouts.
- The worktree holds untracked files that belong to other work
  (`doc/superpowers/specs/2026-12-19-jsarray-sparse-mode-design.md` and
  six other `dz/issues/01a2917d-*.md`). Never `sl add` them, never
  commit them, never delete them.
- Build trees (ASan Debug, HV64, outside EdenFS; never build inside the
  repo), both configured with `-G Ninja -DCMAKE_BUILD_TYPE=Debug
  -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS=-O1
  -DCMAKE_C_FLAGS=-O1 -DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`:
  - `B=/data/users/tmikov/scratch/jsarray-sparse-asan` (default options);
  - `B2=/data/users/tmikov/scratch/jsarray-sparse-asan-mi`, adding
    `-DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON
    -DHERMESVM_ALLOW_JIT=2`; the only tree that builds
    `HeapSnapshotTest`.
- One build or test job at a time (shared devserver). Build with
  `ninja -C $B -j16`. lit (also runs the gtest unit tests):
  `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER=<regex> ninja -C $B -j16 check-hermes`.
  Rerun a failure alone before suspecting the code.
- Read `xplat/static_h/.claude/skills/gc-safe-coding/SKILL.md` before
  editing `include/hermes/VM/` or `lib/VM/`, and follow it in tests too.
- 80 columns, 2-space indent, doc comment on every declaration. Comments
  state the contract, not the history of the change.
- Commit with `sl commit FILE... -m MSG` (no staging area), title
  `[SH]: ...`. Never `jf submit`, never land.

## Review Focus

1. Uniqued numeric strings keep their index meaning, eager and lazy.
   JSI `PropNameID::forAscii(rt, "0")` on an array still reads element
   0; truncation still deletes an index-like named property (an element
   redefined non-writable becomes one); lazy ASCII and UTF-16
   identifiers still parse. Pinned by controls in the APITest, the lit
   test and the IdentifierTable test.
2. A non-configurable Symbol property described `"5"` must not block
   truncation. Pinned in the lit test.
3. Registered symbols (`Symbol.for("4")`) and lazy not-uniqued symbols
   are not indices either. Pinned in the lit test and the
   IdentifierTable test.
4. Objects with indexed storage other than arrays: a typed array read
   through a Symbol `PropNameID` described `"0"`. Pinned in the APITest.
5. Heap snapshots show a Symbol key described `"5"` as a property.
   Pinned in the HeapSnapshot test.

---

### Task 1: only uniqued SymbolIDs name array indices, close the issue

**Files:**
- Modify: `lib/VM/IdentifierTable.cpp` (`symbolToArrayIndex`)
- Modify: `include/hermes/VM/IdentifierTable.h` (its doc comment)
- Modify: `lib/VM/JSObject.cpp` (`_snapshotAddEdgesImpl`)
- Create: `test/hermes/symbol-index-like-description.js`
- Modify: `unittests/VMRuntime/IdentifierTableTest.cpp`
- Modify: `unittests/VMRuntime/ArrayTest.cpp`
- Modify: `unittests/VMRuntime/HeapSnapshotTest.cpp`
- Modify: `unittests/API/APITest.cpp`
- Add and modify: `dz/issues/01a29180-1011-7ee5-8a37-6ba683e49639.md`
  (untracked today; via `dz`)

**Interfaces:**
- Produces: `OptValue<uint32_t> IdentifierTable::symbolToArrayIndex(SymbolID id) const`
  returns `llvh::None` when `id.isNotUniqued()`; unchanged otherwise.

- [ ] **Step 1: Write the lit test**
  `test/hermes/symbol-index-like-description.js`: copyright header,
  `// RUN: %hermes -O %s | %FileCheck --match-full-lines %s` and
  `// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s`, a
  one-line comment saying what it checks (a Symbol whose description is
  an index is not an array index), then:

```js
var s = Symbol("5");
var r = Symbol.for("4");
var a = [1, 2, 3, 4, 5, 6];
a[s] = "sym";
a[r] = "reg";
// An index-like named property: the class has index-like properties
// whether or not symbols count as such, so truncation walks the named
// properties and must skip the symbols.
Object.defineProperty(a, "3", {writable: false});
print(JSON.stringify(Object.getOwnPropertyDescriptor(a, "3")));
// CHECK: {"value":4,"writable":false,"enumerable":true,"configurable":true}
a.length = 2;
print(a.length, String(a[s]), String(a[r]), s in a, r in a,
      Object.getOwnPropertySymbols(a).length,
      String(Object.getOwnPropertyDescriptor(a, "3")));
// CHECK-NEXT: 2 sym reg true true 2 undefined

// A non-configurable Symbol property must not stop the truncation.
var t = Symbol("5");
var b = [1, 2, 3, 4, 5, 6];
Object.defineProperty(b, t, {value: "t"});
print(Reflect.set(b, "length", 2), b.length, b[t]);
// CHECK-NEXT: true 2 t
```

  The `defineProperty(a, "3", ...)` line keeps the named walk running
  after the fix (otherwise the fixed class has no index-like names and
  `setLength` skips the walk), and the string-key descriptor of `"3"`
  after truncation is the control that the walk still deletes a real
  index-like name (a numeric `3 in a` would not see a surviving named
  property). Expected before the fix: line 2 is
  `2 undefined undefined false false 0 undefined`, line 3 is
  `false 6 t`.

- [ ] **Step 2: Write the unit tests.** Root every heap value in
  `Locals` slots, put a newly created `SymbolID` into a rooted slot
  before the next allocation, and check every `CallResult` with
  `ASSERT_FALSE(isException(...))` before dereferencing it.
  - `IdentifierTableTest.cpp`,
    `TEST_F(IdentifierTableTest, OnlyUniquedSymbolsAreArrayIndices)`:
    Build every string ref with `createASCIIRef` / `createUTF16Ref`
    (`include/hermes/VM/StringRefUtils.h:29-32`), which exclude the
    terminating NUL; an `ASCIIRef("7")` would include it and never parse.
    - a not-uniqued symbol from `createNotUniquedSymbol` with
      description `"5"`, and a not-uniqued lazy symbol from
      `createNotUniquedLazySymbol(createASCIIRef("7"))`: each gives
      `EXPECT_FALSE(idTable.symbolToArrayIndex(sym).hasValue())`;
    - the uniqued identifier for `"5"` (`getSymbolHandleForTest`), a lazy
      ASCII identifier from
      `registerLazyIdentifier(runtime, createASCIIRef("123457"))` and a
      lazy UTF-16 one from
      `registerLazyIdentifier(runtime, createUTF16Ref(u"123458"))` (text
      nothing else interns): each gives
      `ASSERT_TRUE(idTable.symbolToArrayIndex(id).hasValue())` and then
      `EXPECT_EQ` its number. Under `#ifdef HERMES_SLOW_DEBUG` (on in
      both Debug trees), check that the two lazy entries stay lazy:
      `idTable.getStringForSymbol(id) == nullptr` before and after the
      call (`include/hermes/VM/IdentifierTable.h:217-219`).
  - `ArrayTest.cpp`, `TEST_F(ArrayTest, SymbolKeyIsNotIndexLike)`:
    create a `JSArray` with two elements (store `10.0` and `20.0`) and a
    not-uniqued symbol described `"0"`, and store `99.0` under it with
    `JSObject::putComputed_RJS(array, runtime, key, value)`, `key`
    holding `HermesValue::encodeSymbolValue(sym)`. Require the result to
    be `true`. Then
    `EXPECT_FALSE(array->getClass(runtime)->getHasIndexLikeProperties())`,
    `EXPECT_TRUE(array->hasFastIndexProperties(runtime))`, reading the
    symbol key back with `getComputed_RJS` gives `99`, and element 0 is
    still `10`.
  - `HeapSnapshotTest.cpp`,
    `TEST_F(HeapSnapshotRuntimeTest, SymbolKeyWithIndexDescriptionIsProperty)`:
    run `var o = {}; o[Symbol("5")] = {}; o` the way
    `ArrayElementsCaptureNumeric` runs its source, take a snapshot, and
    find `o`'s node and edges as that test does. Expect a `Property`
    edge named `"5"` to the value's object ID and no `Element` edge.
  - `APITest.cpp`,
    `TEST_P(HermesRuntimeTest, SymbolKeyWithIndexDescription)`: skip
    `HermesSandboxRuntime` (comment: its VM comes from the revision the
    sandbox was last generated at). On `arr = eval("[10, 20]")`, a Symbol
    `sym = eval("Symbol('0')")` and
    `symProp = PropNameID::forSymbol(*rt, sym)`:
    `EXPECT_FALSE(arr.hasProperty(*rt, symProp))`;
    `EXPECT_TRUE(arr.getProperty(*rt, symProp).isUndefined())`;
    `arr.setProperty(*rt, symProp, 99)`; then `arr.getProperty(*rt,
    symProp)` and `arr.getProperty(*rt, Value(*rt, sym))` are each a
    number equal to `99`, and element 0
    (`arr.getProperty(*rt, PropNameID::forAscii(*rt, "0"))`, the control)
    is a number equal to `10`. Check `isNumber()` before each
    `getNumber()`. Then the same `hasProperty` / `getProperty` checks on
    `eval("new Uint8Array([7])")` with `symProp`: not present,
    `undefined`.

- [ ] **Step 3: Run everything on the unchanged code.** `$B` and `$B2`
  are the two trees in Global Constraints. Build:
  `ninja -C $B -j16` and `ninja -C $B2 -j16`. lit test, each backend on
  its own (lit stops at the first failing `RUN` line):
  `$B/bin/hermes -O test/hermes/symbol-index-like-description.js` and
  `$B/bin/shermes -exec test/hermes/symbol-index-like-description.js`.
  Unit tests:
  `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER='OnlyUniquedSymbolsAreArrayIndices|SymbolKeyIsNotIndexLike|SymbolKeyWithIndexDescription' ninja -C $B -j16 check-hermes`,
  and on `$B2` with
  `LIT_FILTER=SymbolKeyWithIndexDescriptionIsProperty`. Expected and
  recorded in the report:
  - both backends print lines 2 and 3 as given at the end of Step 1;
  - the IdentifierTable test fails on the two not-uniqued symbols only;
  - the ArrayTest fails on the class flag;
  - the HeapSnapshot test finds an `Element` edge 5;
  - the APITest sees `hasProperty` true and `getProperty` `10`, after
    the write the `PropNameID` read is `99`, the `Value` read is
    `undefined`, element 0 is `99`; the typed array reports present and
    `7`.

- [ ] **Step 4: In `lib/VM/IdentifierTable.cpp`** `symbolToArrayIndex`,
  return `llvh::None` first when `id.isNotUniqued()`. Rewrite the doc
  comment in `IdentifierTable.h`: \return the array index (as in
  `toArrayIndex`) that the string of \p id names, if any. Only a uniqued
  \p id (an interned string) can name one; a not-uniqued \p id (a
  Symbol, a private name or an internal property) never does. Does not
  allocate or materialize lazy identifiers.

- [ ] **Step 5: In `lib/VM/JSObject.cpp`** `_snapshotAddEdgesImpl`, treat
  the name as an index only when `id.isUniqued()`: an edge for a
  not-uniqued name is a `Property` edge. The early returns for internal
  properties and for values without a snapshot ID stay as they are.

- [ ] **Step 6: Run Step 3 again.** Expected: the lit test passes through
  lit
  (`ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER=symbol-index-like-description ninja -C $B -j16 check-hermes`)
  and all unit tests pass on both trees.

- [ ] **Step 7: Prove each test can fail.** Revert only Step 4: the lit
  test (each backend run directly), the IdentifierTable, ArrayTest and
  APITest cases fail again as in Step 3. Restore it. Revert only Step 5:
  the HeapSnapshot test fails. Restore it. Record both.

- [ ] **Step 8: Wider suite.**
  `LIT_FILTER='hermes/|VMRuntime|API'` on `$B` and
  `LIT_FILTER='VMRuntime|API'` on `$B2`: no new failures.

- [ ] **Step 9: Close the issue** with
  `dz close 01a29180 --as fixed -m - --json` and a two-sentence message:
  only uniqued SymbolIDs name array indices (`symbolToArrayIndex` and
  the heap snapshot writer), and the tests that pin it. Then `sl add`
  that one issue file.

- [ ] **Step 10: Commit** the nine files:
  `[SH]: Do not treat symbols with numeric descriptions as array indices`.

## Verification matrix (controller, after the final review)

One tree at a time:

- `$B`, full `check-hermes`.
- `$B2` (debugger, memory instrumentation, JIT forced), full
  `check-hermes`. `jit/x86-64/strings.js` failed on master in this
  configuration on 2026-12-17; if it fails, confirm the same failure at
  the base commit before ignoring it.
