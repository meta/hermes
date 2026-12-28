# Built-in Objects Without Intermediate Hidden Classes, Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the 27 large built-in objects are each built with one hidden
class, one property map and one slot storage of the right size, and end
with a class the property caches treat as an ordinary class.

**Architecture:** a third kind of `HiddenClass`, *single-owner*: no
parent, no children, always owns its map, replaced by a fresh class on
every structural change. A stack object, `BuiltinObjectScope`, turns an
object into a presized dictionary when it is constructed and publishes
the dictionary in place as single-owner when it is destroyed.

**Tech Stack:** C++17 (lib/VM, lib/VM/JSLib), GTest, lit.

**Spec:** doc/superpowers/specs/2026-12-19-builtin-single-owner-classes-design.md

Read the spec and `DESIGN-PRINCIPLES.md` before your task. Paths are
relative to `/home/tmikov/work/hermes-ibex-gaps`; shell commands start
with `cd /home/tmikov/work/hermes-ibex-gaps &&`. Line numbers are at the
commit "VM: define a native function's name and length on first use".
Invoke the `gc-safe-coding` skill before editing VM C++.

## Global Constraints

- Never `git stash`, `git reset --hard` or `git clean`; stage files by
  exact path; never push; never bump `BYTECODE_VERSION`.
- Always pass `-Xes6-block-scoping` to `hermes` and `hermesc`.
- No change to what a JS program can observe (spec, "Anti-goals").
- A second object never gets a marked object's class.
- An object that is not marked gets the classes it gets today.
- The code that executes a cached property add in the interpreter and
  the JIT is not touched. No JIT emitter and no `StaticH.cpp` code
  changes: they read `isDictionary()` or masks that do not include the
  new bit (`lib/VM/JIT/RuntimeOffsets.h:394-405`, `:486-490`).
- Code style per CLAUDE.md: 80 columns, a doc comment on every
  declaration, only one-line methods inline in a class body.
- Every test states in a comment what it fails on. The implementer
  proves it by breaking the code as the task's "Mutations" step says,
  seeing the named test fail, and restoring the code. Report each
  mutation and the test that failed.
- Commit message trailer:
  `Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>`

## Decisions taken here

- **The for-in cache test is a unit test.** No statistic counts for-in
  cache use (`lib/VM/JSObject.cpp:4180-4195`, `:4232`); the unit test
  reads `HiddenClass::getForInCache` (`include/hermes/VM/HiddenClass.h:574`).
  The spec's line is amended in this plan's commit.
- **The statistics the cache lit tests read exist only in slow-debug
  builds** (`include/hermes/Support/Statistic.h:54-60`) and are counted by
  the interpreter only, so those tests have `REQUIRES: slow_debug` and
  run without the JIT. They are process-wide and include start-up, so the
  add-cache test compares two runs, as
  `test/hermes/lazy-function-class-stats.js:8-17` does.
- **Test access to private state uses public `...ForTest` accessors**,
  the existing convention (`include/hermes/VM/ArrayStorage.h:116`).
- **`HermesInternal`'s upper bound is 21**: `concat`, six methods, one
  under `HERMES_ENABLE_FUZZILLI`, six more under `enableHermesInternal`,
  seven under `enableHermesInternalTestMethods`
  (`lib/VM/JSLib/HermesInternal.cpp:818-907`).
- **The global object's upper bound is 71**: 61 unconditional adds, plus
  `Proxy` and `Reflect` (`runtime.hasES6Proxy()`,
  `lib/VM/JSLib/GlobalObject.cpp:845-878`), `WeakRef` and
  `queueMicrotask` (`hasMicrotaskQueue()`, `:812-815`, `:932-934`), `gc`
  (`enableHermesInternal`, `:982-984`), `DebuggerInternal`
  (`HERMES_ENABLE_DEBUGGER`, `:892-902`), and `Intl` with three
  constructors (`:987-1000`, `lib/VM/JSLib/Intl.cpp`). The measurement
  build saw 66 in `hvm`: 61 + 2 + 2 + 1.
- **The counts in Task 3's table were read from a measurement build**
  (`hvm`, Release, no Intl, no debugger), which printed for each scope
  the class's property count when it opened and the number added before
  it closed. Each one equals the object's visible property count after
  boot less what it had at creation, so no marked object gets a native
  property outside its scope. `%GeneratorPrototype%` was found while Task 3
  was implemented; its count was read from its source.
- **`seal` and `freeze` on a single-owner class return the class itself
  when it is already sealed or frozen**, as `JSObject::seal` and `freeze`
  test the class flag before calling them
  (`lib/VM/JSObject.cpp:3120-3166`).

## Review Focus

1. A property added to a marked built-in by a polyfill, by `PutById` and
   by a computed key: the property is there, the add is not recorded in
   an add cache, and reads of the built-in's other properties from
   cached sites still return the right values. (Task 3, `add.js`.)
2. `Object.freeze(Array.prototype)` and `Object.seal(Math)`, common in
   hardened environments: descriptors and extensibility are right, and
   a second freeze changes nothing. (Task 3, `extensible.js`,
   `freeze-array-prototype.js`.)
3. `Object.setPrototypeOf` on a marked built-in four times: the fourth
   change exceeds `parentChangeCounter` and must end as a dictionary
   that still finds its properties. (Task 1 unit test, Task 3
   `set-prototype.js`.)
4. A build whose configuration gives the global object or
   `HermesInternal` fewer properties than the bound (no Proxy, no
   microtask queue, `enableHermesInternal` off): the scope must close
   without an assertion and the object must work. (Task 3 unit test.)
5. `-fstatic-builtins` bytecode, which calls `Runtime::freezeBuiltins`
   (`lib/VM/Runtime.cpp:2012-2068`) on single-owner built-ins. (Task 3,
   `static-builtins.js`.)

---

### Task 1: The single-owner class

**Files:**
- Modify: `include/hermes/VM/HiddenClass.h` (`ClassFlags` `:31-142`,
  class body from `:350`, `clearPropertyMap` `:588-591`)
- Modify: `lib/VM/HiddenClass.cpp` (`create` `:241-262`,
  `copyToNewDictionary` `:264-309`, `addProperty` `:476-530`,
  `updateProperty` `:635-742`, `updateClassFlags` `:777-849`,
  `updateObjectParentSlowPath` `:858-925`, `seal` `:927-976`, `freeze`
  `:978-1059`)
- Modify: `include/hermes/VM/DictPropertyMap.h`, `lib/VM/DictPropertyMap.cpp`
- Modify: `lib/VM/JSLib/Array.cpp:480`, `:580` (they assign
  `unusedPadding`)
- Test: `unittests/VMRuntime/HiddenClassTest.cpp`

**Interfaces:**
- Consumes: nothing from other tasks.
- Produces (all in `HiddenClass`, public unless marked):

```cpp
// ClassFlags: the bit named unusedPadding becomes
uint16_t singleOwner : 1;

bool isSingleOwner() const;  // flags_.singleOwner

/// \return a new cacheable dictionary class with the flags (plus
/// dictionaryMode), object parent, property count and properties of
/// \p selfHandle, with the same slots and order, whose property map has
/// capacity max(capacity, DictPropertyMap::DEFAULT_CAPACITY).
/// \p selfHandle keeps its own property map and stays usable.
/// \pre \p selfHandle is not a dictionary, typed, lazy or single-owner,
///   and capacity >= selfHandle->getNumProperties().
static PseudoHandle<HiddenClass> copyToPresizedDictionary(
    Handle<HiddenClass> selfHandle, Runtime &runtime, unsigned capacity);

/// Turn this dictionary into a single-owner class in place: clear
/// dictionaryMode and dictionaryNoCacheMode, set singleOwner.
/// \pre isDictionary() && getNumProperties() <= kDictionaryThreshold.
void publishAsSingleOwner();

/// Clear dictionaryNoCacheMode in place. \pre isDictionary().
void makeDictionaryCacheable();

/// \return the property map, or nullptr if the class has none.
DictPropertyMap *getPropertyMapForTest(PointerBase &base) const;

// private:
/// \return a new single-owner class with the flags, object parent and
/// property count of \p selfHandle and no parent class, to which the
/// property map of \p selfHandle has been moved. \p selfHandle is left
/// without a map. The for-in cache is not carried over.
static PseudoHandle<HiddenClass> replaceSingleOwner(
    Handle<HiddenClass> selfHandle, Runtime &runtime);
```

  In `DictPropertyMap`, public:

```cpp
/// \return a new map with capacity \p capacity holding the properties
/// of \p self with the same descriptors and order. \p self is unchanged.
/// \pre capacity >= self->size() and self has no deleted entries.
static CallResult<PseudoHandle<DictPropertyMap>> copyWithCapacity(
    Handle<DictPropertyMap> self, Runtime &runtime, size_type capacity);

size_type getCapacityForTest() const;  // descriptorCapacity_
```

**Behaviour of each operation on a single-owner class.** The spec's
table ("The single-owner class") is the requirement; this is where each
row goes.

| Function | Single-owner branch |
|---|---|
| `create` | the assertion at `:249-251` also accepts `flags.singleOwner` |
| `clearPropertyMap` | also exempts `isSingleOwner()` |
| `copyToNewDictionary` | clears `singleOwner` in `newFlags` (`:277`) |
| `addProperty` | tested together with `isDictionary()` in one test of the flags word, so the ordinary path gains no branch. If `numProperties_ == kDictionaryThreshold`: `copyToNewDictionary`; otherwise `replaceSingleOwner`. Then the statements of the dictionary branch (`:485-511`) on the result, which is returned in `out` |
| `deleteProperty` | no change: `copyToNewDictionary(selfHandle, runtime, selfHandle->isDictionary())` already gives a cacheable dictionary |
| `updateProperty` | flags equal: return self. Otherwise `replaceSingleOwner`, then `flags_ = computeFlags(flags_, newFlags, false)` and the descriptor's flags set, on the replacement. `pos` stays valid: the map object is the same. No `copyToNewDictionary(noCache)` |
| `updateClassFlags` | after the equality test (`:781-784`): `replaceSingleOwner`, then the replacement's flags set to `newFlags`. No transition lookup (`:814-820`): `ClassFlags` is part of the transition key |
| `updateObjectParentSlowPath` | the existing counter test (`:889-895`) comes first and gives a dictionary. Otherwise `replaceSingleOwner`, then the object parent set and `parentChangeCounter` incremented on the replacement. No `parentTransitionMap_` |
| `seal`, `freeze` | if the class flag is already set, return self. Otherwise one `replaceSingleOwner`; then every descriptor changed in place with `DictPropertyMap::forEachMutablePropertyDescriptor` (as `:1082-1103` does), `flags_` recomputed with `computeFlags` for each changed descriptor, and the class flags set. No call to `updateProperty`, no transition lookup or insert |
| `updatePropertyFlagsWithoutTransitions` | no change |
| `initializeMissingPropertyMap`, `stealPropertyMapFromParent` | assert `!isSingleOwner()` |

  `Array.cpp:480` and `:580` clear the bit under its new name, so that
  the array fast-path flag comparison keeps ignoring it.

- [ ] **Step 1: Write the failing tests** in
  `unittests/VMRuntime/HiddenClassTest.cpp`. A file-local helper builds
  a single-owner class at the class level:

```cpp
/// \return a single-owner class with properties p0..p(n-1) in slots
/// 0..n-1 and a property map of capacity \p capacity.
static Handle<HiddenClass> makeSingleOwner(
    Runtime &runtime, unsigned n, unsigned capacity,
    MutableHandle<HiddenClass> out);
// root -> n * addPropertyForTest -> copyToPresizedDictionary(capacity)
// -> publishAsSingleOwner()
```

  Tests and their assertions (`so` is the single-owner class, `map` its
  `getPropertyMapForTest` before the operation):

  - `SingleOwnerPublish` (n=3, capacity=5): `!so->isDictionary()`,
    `so->isSingleOwner()`, `so->getNumProperties() == 3`, map capacity
    `== 5`; the source class's map pointer is unchanged and
    `HiddenClass::findProperty` on the source still finds `p1` at slot 1.
    Fails if the copy steals the source's map or publishing leaves a
    dictionary flag.
  - `PresizedDictionaryMinimumCapacity` (n=0, capacity=0): map capacity
    `== DictPropertyMap::DEFAULT_CAPACITY`; after publishing, adding a
    property gives slot 0 and `findProperty` finds it. Fails if the map
    is created with capacity zero.
  - `SingleOwnerAdd` (n=3, capacity=4): result `!= so`, single-owner,
    not a dictionary, slot `== 3`, result's map pointer `== map`,
    `so->getPropertyMapForTest() == nullptr`, `forEachProperty` on the
    result gives p0, p1, p2, new in that order. Fails if the add mutates
    `so` in place.
  - `SingleOwnerAddAtThreshold`: build a presized dictionary of capacity
    65, add 65 properties to it in place, `deleteProperty` the first,
    publish (64 properties). Add one: result `isDictionary()`,
    `!isDictionaryNoCache()`, `!isSingleOwner()`, slot `== 0`. Fails if
    the add takes `numProperties_` (64, in use) as the slot, or keeps
    `singleOwner` on a dictionary.
  - `SingleOwnerDelete`: result is a cacheable dictionary, not
    single-owner, with 2 properties.
  - `SingleOwnerUpdateProperty`: same flags returns `so`; clearing
    `writable` of p1 returns a different single-owner class that is not
    a dictionary, whose descriptor for p1 is not writable, and leaves
    `so` without a map. Fails if the change is made in place or takes
    the no-cache step.
  - `SingleOwnerClassFlags`: `markNoExtend` returns a different
    single-owner class with `noExtend`; a second `markNoExtend` on the
    result returns the result. `markAsCachedUsingEpoch` likewise.
  - `SingleOwnerParentChange`: three `updateObjectParent` calls with
    three different parents each return a new single-owner class with
    that object parent; the fourth returns a cacheable dictionary that
    is not single-owner, has the fourth parent and still finds p1.
  - `SingleOwnerSeal`, `SingleOwnerFreeze` (n=3, one property an
    accessor for freeze): result is single-owner with the class flags
    set, every descriptor non-configurable (freeze: data properties also
    non-writable, the accessor's `writable` untouched), slots and order
    kept; sealing or freezing the result again returns the result;
    `so->isKnownLeaf()` afterwards (`include/hermes/VM/HiddenClass.h:454`).
    Fails for freeze if the single-owner branch is missing: the existing
    code inserts a transition into `so` (`:1048-1055`).
  - `SingleOwnerSealAllocatesOnce`, `SingleOwnerFreezeAllocatesOnce`
    (under `#ifndef NDEBUG`): sample `runtime.getHeap().nextObjectID()`
    (`include/hermes/VM/GCBase.h:1330`; every allocation takes one,
    `include/hermes/VM/GCBase-inline.h:98`) before and after sealing or
    freezing a single-owner class with three configurable properties:
    the two samples differ by 2, one for the replacement class and one
    for the second sample. Fails if the branch is missing: the existing
    code replaces once per property and once for the class flags.
  - `SingleOwnerBulkFlags`: `updatePropertyFlagsWithoutTransitions`
    clearing `writable` on all properties returns a cacheable dictionary
    that is not single-owner, with the descriptors changed.
  - `SingleOwnerKeepsMapWhenCleared`: `so->clearPropertyMap(
    runtime.getHeap())` leaves `getPropertyMapForTest() != nullptr`.
    Fails without the exemption.
  - `SingleOwnerReplacedClassAfterCollection`: keep `so` in a handle,
    add a property, `runtime.collect("test")`; then
    `so->getNumProperties() == 3`, `so->getFlags().singleOwner`,
    `so->getForInCache(runtime)` is null, and the result still finds
    all four properties.

- [ ] **Step 2: Run them; they must not compile or must fail.**

  Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests`
  Expected: compile errors for the missing declarations.

- [ ] **Step 3: Implement** the Interfaces block and the table.

- [ ] **Step 4: Run the tests.**

  Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests && cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests --gtest_filter='HiddenClassTest.*'`
  Expected: all pass. Then `cmake --build cmake-build-asan --target check-hermes`: all pass (nothing creates a single-owner class yet).

- [ ] **Step 5: Mutations.** Each must make the named test fail:
  - `addProperty` mutates the single-owner class in place instead of
    replacing it: `SingleOwnerAdd`.
  - at 64 properties use `numProperties_` as the slot:
    `SingleOwnerAddAtThreshold`.
  - `copyToNewDictionary` keeps `singleOwner`: `SingleOwnerDelete`.
  - `updateProperty`'s branch ends with `copyToNewDictionary(noCache)`:
    `SingleOwnerUpdateProperty`.
  - `clearPropertyMap` without the exemption:
    `SingleOwnerKeepsMapWhenCleared`.
  - `copyToPresizedDictionary` moves the source's map instead of
    copying: `SingleOwnerPublish`.
  - no minimum capacity: `PresizedDictionaryMinimumCapacity`.
  - parent change ignores the counter: `SingleOwnerParentChange`.
  - `seal` without its single-owner branch:
    `SingleOwnerSealAllocatesOnce`; `freeze` without it:
    `SingleOwnerFreezeAllocatesOnce` and `SingleOwnerFreeze`.

- [ ] **Step 6: Commit.**

```bash
git add include/hermes/VM/HiddenClass.h lib/VM/HiddenClass.cpp \
  include/hermes/VM/DictPropertyMap.h lib/VM/DictPropertyMap.cpp \
  lib/VM/JSLib/Array.cpp unittests/VMRuntime/HiddenClassTest.cpp
git commit -m "VM: single-owner hidden classes"
```

### Task 2: Construction scopes

**Files:**
- Create: `include/hermes/VM/BuiltinObjectScope.h`
- Modify: `include/hermes/VM/JSObject.h`, `lib/VM/JSObject.cpp`
  (`addOwnPropertyImpl` `:3493-3553`, `tryCacheAddProperty`,
  `tryCacheComputedAdd` `:3476-3484`)
- Modify: `lib/VM/JSLib/RegExp.cpp:759`,
  `lib/VM/JSLib/RuntimeJSONParse.cpp:482`
- Create: `unittests/VMRuntime/BuiltinObjectScopeTest.cpp`; add it to
  `unittests/VMRuntime/CMakeLists.txt`

**Interfaces:**
- Consumes from Task 1: `HiddenClass::copyToPresizedDictionary`,
  `publishAsSingleOwner`, `makeDictionaryCacheable`, `isSingleOwner`,
  `getPropertyMapForTest`, `DictPropertyMap::getCapacityForTest`.
- Produces:

```cpp
// include/hermes/VM/BuiltinObjectScope.h
/// While an instance exists, the object is a dictionary with a property
/// map and slot storage sized for \p count more properties; when it is
/// destroyed, the object's class is published as a single-owner class.
/// See doc/superpowers/specs/2026-12-19-builtin-single-owner-classes-design.md.
class BuiltinObjectScope {
 public:
  /// Whether \p count is the exact number of properties added inside
  /// the scope or an upper bound.
  enum class Count { Exact, AtMost };

  /// \param obj must stay valid for the lifetime of the scope: a
  ///   Runtime field or a PinnedValue declared before the scope.
  BuiltinObjectScope(
      Runtime &runtime,
      Handle<JSObject> obj,
      unsigned count,
      Count kind = Count::Exact);
  ~BuiltinObjectScope();
  BuiltinObjectScope(const BuiltinObjectScope &) = delete;
  void operator=(const BuiltinObjectScope &) = delete;
};

// JSObject, private, with `friend class BuiltinObjectScope;`
/// \return the property count of the object's class before the call.
static unsigned beginBuiltinConstruction(
    Handle<JSObject> selfHandle, Runtime &runtime, unsigned count);
static void endBuiltinConstruction(Handle<JSObject> selfHandle, Runtime &runtime);

// JSObject, public
/// \return the indirect property storage, or nullptr if there is none.
PropStorage *getPropStorageForTest(PointerBase &base) const;
```

**Requirements** (spec, "Construction scopes"):

- `beginBuiltinConstruction`: materialize a lazy object first
  (`initializeLazyObject`, `lib/VM/JSObject.cpp:196`). Assert the class
  is not a dictionary, typed or single-owner and the object is not a
  proxy or host object. *total* = the class's property count + `count`.
  Install `copyToPresizedDictionary(clazz, total)` with `updateClass`
  (`include/hermes/VM/JSObject.h:1460`), which bumps the parent-cache
  epoch for an object cached by epoch, as every other class change does.
  If *total* exceeds `DIRECT_PROPERTY_SLOTS`, give the object a
  `PropStorage` of capacity *total* − `DIRECT_PROPERTY_SLOTS` whose size
  and elements are those of the storage it had (size 0 if none).
- `endBuiltinConstruction`: allocates nothing. Works on the class the
  object has now. Property count at most `kDictionaryThreshold`:
  `publishAsSingleOwner()`. Otherwise `makeDictionaryCacheable()`.
- The destructor asserts, in builds with assertions, that the class's
  property count is the count at opening plus `count` (`Exact`) or at
  most that (`AtMost`).
- `addOwnPropertyImpl`: both recording branches (`:3538`, `:3548`) also
  require `!lv.startClazz->isSingleOwner()`. `tryCacheAddProperty` and
  `tryCacheComputedAdd` assert that their start class is not
  single-owner, before their existing assertions.
- The `JSObject` constructors (`include/hermes/VM/JSObject.h:297-330`)
  assert `!clazz->isSingleOwner()`.
- `RegExp.cpp:759` and `RuntimeJSONParse.cpp:482`: the fast path also
  requires `!isSingleOwner()`.

- [ ] **Step 1: Write the failing tests** in
  `unittests/VMRuntime/BuiltinObjectScopeTest.cpp`. The fixture sets the
  handle-sanitizer rate to 1, as
  `unittests/VMRuntime/ComputedPropertyCacheTest.cpp:30-44` does, so
  that in a handle-sanitizer build every allocation moves the heap:

```cpp
class BuiltinObjectScopeTest : public RuntimeTestFixtureBase { ... };
```

  `D` is `JSObject::DIRECT_PROPERTY_SLOTS`. Tests:

  - `OpenKeepsProperties`: two objects from `JSObject::create(runtime)`
    get `a`, `b`, `c` (the same class). Open a scope on the first with
    count `D`. Inside: its class is a cacheable dictionary; `a`, `b`,
    `c` have slots 0, 1, 2, their values and attributes; the map's
    capacity is `3 + D`; `getPropStorageForTest()->capacity()` equals
    `PropStorage::capacityForAllocationSize(heapAlignSize(
    PropStorage::allocationSize(3)))` and its `size()` is 0. Then the
    second object adds `d` and reads `a` (its class still works). Fill
    the first to the count: the map and the storage are the same cells
    as before the first add. Fails if the scope steals the shared map,
    renumbers slots, sizes from anything but *total*, or creates the
    storage at its final size.
  - `OpenWithIndirectStorage`: an object with `D + 2` properties; scope
    with count 3: the storage's size is 2 and both values are in place.
  - `EmptyScope`: count 0 on a fresh object; after the scope the class
    is single-owner; adding a property works.
  - `DeleteInsideScope`: count 4: add `p0..p3`, delete `p1`, add `p4`;
    the scope closes without an assertion; `p4` has slot 1; own keys
    are p0, p2, p3, p4 with their values. Fails if the freed slot is
    not reused or the map's reallocation loses an entry.
  - `ClosePublishes`: after a scope with an attribute change inside
    (define `p0` non-writable after adding it, which makes the
    dictionary non-cacheable): `isSingleOwner()`, `!isDictionary()`.
  - `CloseAbove64`: `Count::AtMost`, 65 properties, one attribute
    change inside: after the scope `isDictionary()`,
    `!isDictionaryNoCache()`, `!isSingleOwner()`.
  - `LazyFunction`: a lazy `NativeFunction` (the five-argument
    `NativeFunction::create`, `include/hermes/VM/Callable.h`), scope
    with count 1, one property added: after the scope `name` and
    `length` are own properties with the function's name and parameter
    count, and the class is single-owner. Fails if the scope converts
    the lazy class.
  - `ThresholdWithFreeSlot`: scope `AtMost` 65: add 65, delete the
    first; after the scope add one more: its value and the 65th
    property's value are both right when read back. Fails if the add at
    64 takes the property count as the slot.
  - `SurvivesCollectionUnrooted`: after a scope closes, with only the
    object in a handle, `runtime.collect("test")`, then read every
    property. In a MallocGC slow-debug build this fails if
    `clearPropertyMap` does not exempt single-owner.
  - `AtMostWithFewer`: `AtMost` 10 with 4 added closes without an
    assertion and gives a single-owner class.
  - `NamedAddIsNotCached`: run `(function(o){ o.zzz1 = 1; })` through
    `runtime.run` and call it with a single-owner object; the property
    is there. Fails (the new assertion in `tryCacheAddProperty` fires)
    if the `PutById` recording site (`:3538`) does not skip a
    single-owner start class.
  - `ComputedAddIsNotCached`: add a property to a single-owner object
    with `JSObject::putComputed_RJS` and a uniqued key, built as
    `keyOf` does in
    `unittests/VMRuntime/ComputedPropertyCacheTest.cpp:56-61` (the test
    `AddFillsAndHits`, `:992`, shows the call that records for an
    ordinary class). The property is there and
    `runtime.getComputedPropertyCache().lookup(startClass, key)` finds
    no entry. A key that is not uniqued is never recorded
    (`lib/VM/JSObject.cpp:2245`), so a key built in JS by concatenation
    would not test this. Fails if the computed recording site (`:3548`)
    does not skip a single-owner start class.

- [ ] **Step 2: Run them; they must not compile.**

- [ ] **Step 3: Implement.**

- [ ] **Step 4: Run.**

  Run: `cmake --build cmake-build-asan --target HermesVMRuntimeTests && cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests --gtest_filter='BuiltinObjectScopeTest.*:HiddenClassTest.*'`, then `cmake --build cmake-build-asan --target check-hermes`.
  Expected: all pass.

- [ ] **Step 5: Mutations.**
  - storage created with `allocatePropStorage` (size = capacity):
    `OpenKeepsProperties`.
  - map capacity `count` instead of *total*: `OpenKeepsProperties`.
  - the destructor publishes without clearing `dictionaryNoCacheMode`,
    or skips a non-cacheable class: `ClosePublishes`.
  - no `makeDictionaryCacheable` above 64: `CloseAbove64`.
  - no lazy materialization: `LazyFunction`.
  - the `PutById` recording site without the skip:
    `NamedAddIsNotCached`; the computed one without it:
    `ComputedAddIsNotCached`. One at a time.

- [ ] **Step 6: Commit.**

```bash
git add include/hermes/VM/BuiltinObjectScope.h include/hermes/VM/JSObject.h \
  lib/VM/JSObject.cpp lib/VM/JSLib/RegExp.cpp \
  lib/VM/JSLib/RuntimeJSONParse.cpp \
  unittests/VMRuntime/BuiltinObjectScopeTest.cpp \
  unittests/VMRuntime/CMakeLists.txt
git commit -m "VM: construction scopes for built-in objects"
```

### Task 3: Mark the built-ins

**Files:**
- Modify: the files in the table below
- Test: `unittests/VMRuntime/BuiltinObjectScopeTest.cpp`,
  `test/hermes/builtin-single-owner/*.js` (new)

**Interfaces:**
- Consumes from Task 2: `BuiltinObjectScope`, `Count::AtMost`.
- Produces: nothing for later tasks.

Each scope is declared in the function that fills the object.

- A prototype's handle views a `Runtime` field, so its scope can be
  declared anywhere: put it before the first statement that adds to the
  prototype, the `defineSystemConstructor` call (which adds
  `constructor`, `lib/VM/Callable.cpp:296-307`) included. In
  `createNumberConstructor` the first six methods are defined at
  `Number.cpp:31-71`, before the function's `LocalsRAII` (`:84`): the
  scope goes before `:31`.
- A constructor's or a namespace object's handle views a `PinnedValue`
  in the function's `Locals`: its scope is declared right after
  `defineSystemConstructor` returns, or right after the object is
  created, and so after the `LocalsRAII` and destroyed before it.

| Object | Handle | Function, file | Count |
|---|---|---|---|
| global object | `runtime.getGlobal()` | `initGlobalObject`, `lib/VM/JSLib/GlobalObject.cpp:284` | `AtMost` 71 |
| `Object.prototype` | `runtime.objectPrototype` | `createObjectConstructor`, `Object.cpp:30` | 12 |
| `Object` | `lv.cons` | same, after `:39-45` | 23 |
| `Error.prototype` | `runtime.ErrorPrototype` | `createErrorConstructor`, `Error.cpp:27` | 5 |
| `%CallSite.prototype%` | `runtime.callSitePrototype` | `populateCallSitePrototype`, `CallSite.cpp` | 18 |
| `String.prototype` | `runtime.stringPrototype` | `createStringConstructor`, `String.cpp` | 39 |
| `BigInt.prototype` | `runtime.bigintPrototype` | `createBigIntConstructor`, `BigInt.cpp` | 5 |
| `Function.prototype` | `runtime.functionPrototype` | `createFunctionConstructor`, `Function.cpp` | 8 |
| `Number.prototype` | `runtime.numberPrototype` | `createNumberConstructor`, `Number.cpp:28` | 7 |
| `Number` | `lv.cons` | same, after `:86-92` | 14 |
| `Date.prototype` | `runtime.datePrototype` | `createDateConstructor`, `Date.cpp` | 48 |
| `RegExp.prototype` | `runtime.regExpPrototype` | `createRegExpConstructor`, `RegExp.cpp:59` | 19 |
| `RegExp` | `lv.cons` | same, after `:67-73` | 20 |
| `Array.prototype` | `runtime.arrayPrototype` | `createArrayConstructor`, `Array.cpp` | 40 |
| `ArrayBuffer.prototype` | `runtime.arrayBufferPrototype` | `createArrayBufferConstructor`, `ArrayBuffer.cpp` | 5 |
| `DataView.prototype` | `runtime.dataViewPrototype` | `createDataViewConstructor`, `DataView.cpp` | 27 |
| `%TypedArray%.prototype` | `runtime.typedArrayBasePrototype` | `createTypedArrayBaseConstructor`, `TypedArray.cpp` | 35 |
| `Set.prototype` | `runtime.setPrototype` | `createSetConstructor`, `Set.cpp` | 19 |
| `Map.prototype` | `runtime.mapPrototype` | `createMapConstructor`, `Map.cpp` | 15 |
| `WeakMap.prototype` | `runtime.weakMapPrototype` | `createWeakMapConstructor`, `WeakMap.cpp` | 8 |
| `WeakSet.prototype` | `runtime.weakSetPrototype` | `createWeakSetConstructor`, `WeakSet.cpp` | 5 |
| `Symbol.prototype` | `runtime.symbolPrototype` | `createSymbolConstructor`, `Symbol.cpp:23` | 6 |
| `Symbol` | `lv.cons` | same, after `:33-39` | 13 |
| `%GeneratorPrototype%` | `runtime.generatorPrototype` | `populateGeneratorPrototype`, `GeneratorPrototype.cpp:22`, before `:30` | 5 |
| `Math` | `lv.math` | `createMathObject`, `Math.cpp:397`, after `:407` | `AtMost` 46 (45 native, one for `sumPrecise`) |
| `Reflect` | `lv.reflect` | `createReflectObject`, `Reflect.cpp:222`, after `:228` | 14 |
| `HermesInternal` | `lv.intern` | `createHermesInternalObject`, `HermesInternal.cpp:768`, after `:778` | `AtMost` 21 |

For each row, read the function and count the adds between the scope and
the function's end; the count must agree with the table, and where it
does not, find out why before changing the number (a conditional add is
the likely cause: then the scope is `AtMost` and the report says so).
The `#ifdef HERMES_ENABLE_INTL` and `#ifndef NDEBUG` blocks in
`String.cpp`, `Date.cpp`, `Number.cpp`, `Array.cpp` and `TypedArray.cpp`
must be read: report whether any adds or removes a property.

Also read every other function `initGlobalObject` calls and report any
object that gets at least five property adds inside one such function
and is not in the table and not in the spec's "Not marked" list. Do not
mark it; report it.

- [ ] **Step 1: Write the behaviour lit tests** in a new directory
  `test/hermes/builtin-single-owner/`, before any scope exists, and
  take their expected output from the unmodified build: it is what the
  code prints today.

  A delete turns the receiver into a dictionary
  (`lib/VM/HiddenClass.cpp:453`), after which nothing reaches a
  single-owner branch. So each file is its own process, uses each
  built-in for one scenario, and does the operation under test first.
  RUN lines for each: `%hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s`,
  the same with `-O0`, and
  `%shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s`.
  Each test is wrapped in a `main()`.

  - `add.js`, on `Array.prototype`, `RegExp` and `Function.prototype`,
    which nothing else in the file changes: `Reflect.ownKeys(o).length`
    and the last key, and a read of an existing method through an
    instance in a loop of 20 (`[].push === Array.prototype.push`),
    before and after each of: `o.zzz = 1`, `o[k] = 2` with `k` a
    parameter, `Object.defineProperty(o, "zzx", {value: 3})`.
  - `attributes.js`, on `Object` and `Number.prototype`:
    `Object.defineProperty(o, existing, {writable: false})`, then the
    descriptor, a failed strict-mode write caught and printed, own keys
    in order, and a second identical `defineProperty`.
  - `delete.js`, on `Reflect` and `String.prototype`: `delete` of an
    existing method, own keys, a re-add, a read through an instance.
  - `set-prototype.js`: `Object.setPrototypeOf(Math, p)` four times
    with four different `p`, printing after each `Math.abs(-1)`, a
    property inherited from that `p`, and `Reflect.ownKeys(Math).length`;
    then an add to `Math`. Nothing else touches `Math` first.
  - `extensible.js`: on `Math`, in this order, each followed by
    `Object.isExtensible/isSealed/isFrozen`, a failed add, and the
    descriptor of `Math.abs`: `Object.preventExtensions`, `Object.seal`,
    `Object.freeze`, a second `Object.freeze`.
  - `freeze-array-prototype.js`: `Object.freeze(Array.prototype)` as
    the first statement, then `[1, 2].map(x => x + 1)`, a failed
    strict-mode `Array.prototype.zzz = 1`, and the descriptor of
    `Array.prototype.push`.

- [ ] **Step 2: Write the failing unit tests** (in
  `BuiltinObjectScopeTest.cpp`, with a fixture using the default test
  runtime configuration):
  - `BuiltinsAreSingleOwner`: each of the 26 objects other than the
    global object (Runtime fields; `Math`, `Reflect`, `HermesInternal`,
    `Object`, `Number`, `RegExp`, `Symbol` read from the global object)
    has `getClass()->isSingleOwner()`. The global object's class is
    single-owner or a cacheable dictionary. Fails if a scope is missing.
  - `SharedClassesStayShared`: `runtime.Int8ArrayConstructor` and
    `runtime.Float64ArrayConstructor` have the same class; so do
    `Int8ArrayPrototype` and `Float64ArrayPrototype`,
    `TypeErrorPrototype` and `RangeErrorPrototype`,
    `TypeErrorConstructor` and `RangeErrorConstructor`,
    `weakSetConstructor` and `weakMapConstructor`; none is
    single-owner. This test passes before the change; it fails if a
    member of a sharing group is marked. Run it before Step 3 to confirm
    the pairs share today, and replace a pair that does not with one
    from the spec's list that does.
  - `MinimalConfiguration`: a runtime created with
    `withES6Proxy(false)` and `withEnableHermesInternal(false)` is
    created without an assertion, and `Math.abs(-1)` evaluates to 1 in
    it. `withMicrotaskQueue(false)` is not used: the `Runtime`
    constructor rejects it (`lib/VM/Runtime.cpp:338-340`).
  `Runtime::freezeBuiltins` is private
  (`include/hermes/VM/Runtime.h:1316`) and runs when bytecode compiled
  with static builtins is loaded (`lib/VM/Runtime.cpp:1158-1162`), so
  its test is a lit test, `test/hermes/builtin-single-owner/static-builtins.js`,
  RUN `%hermes -Xes6-block-scoping -O -fstatic-builtins %s | %FileCheck --match-full-lines %s`:
  it prints the `writable` and `configurable` of
  `Object.getOwnPropertyDescriptor(Math, "abs")` (false, false) and of
  `Math.random` (true, true), `Math.abs(-1)`, the number of own keys of
  `Math`, and the result of adding a property to `Math` afterwards and
  reading it and `Math.max(1, 2)` back. Those do not tell a frozen
  property with the `staticBuiltin` flag (`lib/VM/Runtime.cpp:2026`)
  from one without it, so the file is not strict and also calls
  `function set(o) { o.abs = 1; }` as `set(Math)` in a `try` and prints
  the caught error's message: an assignment to a static builtin throws
  even in loose code, while an ordinary read-only property rejects it
  silently (`lib/VM/JSObject.cpp:1765-1773`). The receiver is a
  parameter so that the compiler cannot see the assignment's target.
  Write it with the tests of Step 1 and take its expected output from
  the unmodified build. Fails if the bulk flag update loses the
  `staticBuiltin` flag on a single-owner class (checked in Step 5).

- [ ] **Step 3: Add the scopes.**

- [ ] **Step 4: Run.**

  Run: `cmake --build cmake-build-asan --target check-hermes`
  Expected: all pass. The destructor assertion checks every count in
  this configuration. Then
  `cmake --build cmake-build-release --target check-hermes`: all pass.

- [ ] **Step 5: Mutations.**
  - one exact count off by one (`Array.prototype` 41): every lit test
    aborts in `~BuiltinObjectScope`; show one.
  - `Math` without a scope: `BuiltinsAreSingleOwner`.
  - `setFlags.staticBuiltin = 1` removed at `lib/VM/Runtime.cpp:2026`:
    `static-builtins.js` (no error is printed for `set(Math)`).
  - a scope added to `createTypeErrorConstructor`'s prototype (in the
    `ERR_HELPER` macro, `Error.cpp:133`): `SharedClassesStayShared`.
  - global bound 60: `BuiltinsAreSingleOwner` or any test aborts in the
    destructor (default configuration has 66).

- [ ] **Step 6: Commit.**

```bash
git add lib/VM/JSLib/GlobalObject.cpp lib/VM/JSLib/Object.cpp ... \
  unittests/VMRuntime/BuiltinObjectScopeTest.cpp \
  test/hermes/builtin-single-owner/add.js ...
git commit -m "VM: build the large built-in objects in construction scopes"
```

  (List every modified file by exact path.)

### Task 4: Cache and collection tests

**Files:**
- Create: `test/hermes/builtin-single-owner/proto-cache.js`,
  `test/hermes/builtin-single-owner/add-cache.js`,
  `test/jit/builtin-single-owner-class-change.js`
- Modify: `unittests/VMRuntime/BuiltinObjectScopeTest.cpp`

**Interfaces:**
- Consumes: the marked built-ins from Task 3.
- Produces: nothing.

These tests pass on the code as Task 3 left it; each is proved by a
mutation. If one fails on correct code, stop and report: the design, not
the test, may be wrong.

- [ ] **Step 1: Prototype read cache with a built-in receiver.**
  `test/hermes/builtin-single-owner/proto-cache.js`, `REQUIRES: slow_debug`,
  one RUN line for the output,
  `%hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s`,
  and the statistic taken as the difference of two runs with `-stats`,
  one with the loop count set to 0 by `sed`, as `add-cache.js` does
  (the check is `STAT: 2 99`: both runs printed statistics, and the
  loop added 99 hits). An absolute count would depend on what start-up
  hits.

```js
function rd(o) { return o.toString; }
function main(M) {
  var r;
  for (var i = 0; i < 100; ++i) r = rd(M);
  print(r === Object.prototype.toString);
  M.toString = main;
  print(rd(M) === main);
}
main(Math);
// CHECK: true
// CHECK-NEXT: true
```

  100 reads of one site: the first fills the entry, 99 hit
  (`lib/VM/Interpreter.cpp:1921`). The unmodified build gives 99 too.
  Confirm it on `cmake-build-asan` before relying on the number. Fails if a
  published class is a dictionary (`lib/VM/JSObject.cpp:1362` does not
  record a dictionary receiver: 0 hits) and if a change keeps the class
  (the second line prints false).

- [ ] **Step 2: Add-property cache under `Object.prototype`.**
  `test/hermes/builtin-single-owner/add-cache.js`, `REQUIRES: slow_debug`,
  two runs compared as `test/hermes/lazy-function-class-stats.js:8-17`
  does, with `N = 0` and `N = 100`:

```js
var N = 100;
function C(i) { this.a = i; this.b = i; }
function main() {
  for (var i = 0; i < N; ++i) new C(i);
  Object.prototype.zzz = 1;
  for (var i = 0; i < N; ++i) new C(i);
}
main();
```

  The RUN lines extract `NumPutByIdTransitionHits` from both runs and
  check that the difference is 396: each loop of 100 misses two adds on
  its first object and hits 2 × 99 afterwards, and the add to
  `Object.prototype` bumps the parent-cache epoch
  (`lib/VM/Interpreter.cpp:2087-2096`), so the second loop misses once
  more. Confirm 396 on the unmodified build first. Fails if a published
  class or its replacement is a dictionary
  (`parentsAllowEpochCaching`, `lib/VM/JSObject.cpp:3403-3412`: 0 hits).

- [ ] **Step 3: For-in cache (unit test `ForInCacheUnderObjectPrototype`).**
  Run `var o = {a:1,b:2,c:3,d:4,e:5,f:6,g:7,h:8}; for (var k in o) {} o;`
  and assert `obj->getClass(runtime)->getForInCache(runtime)` is not
  null. Then run `Object.prototype.zzz = 1;` and the same loop on a new
  object: not null again. Eight own properties keep the
  prototype-share guard (`lib/VM/JSObject.cpp:4225`) from refusing.
  Fails if `Object.prototype` is a dictionary
  (`include/hermes/VM/JSObject.h:2319-2323`).

- [ ] **Step 4: JIT site that holds a replaced class.**
  `test/jit/builtin-single-owner-class-change.js`, `REQUIRES: jit`, with
  the four RUN lines of `test/jit/getbyid-string-class-change.js:8-11`
  and their options
  (`-fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8`;
  then the same with `-gc-sanitize-handles=1`, with `-Xdump-jitcode=3`,
  and with `-Xjit-emit-counters`). `-Xjit=force` alone compiles a site
  before it has a profile, and a cold site gets the generic cache path,
  not a class guard (`lib/VM/JIT/x86-64/JitEmitter-property.cpp:1041`),
  so the lowered recompile threshold is what makes the sites specialize.

```js
function rd(o) { return o.toString; }
function own(o) { return o.abs; }
function main(M) {
  var a = own(M), t = rd(M);
  for (var i = 0; i < 50; ++i) { rd(M); own(M); }
  M.zzz = 1;            // replaces Math's class
  gc();
  for (var i = 0; i < 50; ++i) { rd(M); own(M); }
  print(own(M) === a, rd(M) === t);
  M.toString = main;    // replaces it again
  gc();
  print(own(M) === a, rd(M) === main);
}
main(Math);
// OUT: true true
// OUT-NEXT: true true
```

  The DUMP prefix checks that `rd` was recompiled with a profile
  before the first change (a `JIT compilation of FunctionID
  {{[0-9]+}}, 'rd' (version 2)` line, as `:46` of the reference test
  does; take the exact version and the name of the specialized block
  from the dump). `rd` reads through the prototype, so version 1 calls
  the helper on every read, and the helper counts a decline
  (`lib/VM/JIT/JitHandlers.cpp:1205-1206`): 16 of them recompile it.
  `own` is not expected to recompile: after its first miss the generic
  own-property cache serves it without the helper
  (`lib/VM/JIT/x86-64/JitEmitter-property.cpp:1060-1062`, arm64
  `:1180-1181`), so it stays at version 1 and covers the generic cache
  across the class changes. The CNT prefix checks the recompile count
  that the correct build prints. A specialized site keeps its class
  alive through `usedHCs` (`lib/VM/JIT/x86-64/JitEmitter.cpp:703-763`, arm64
  `:686-735`), so the replaced class survives the collection without
  its map. Fails if anything reads the property map of the dead class,
  or if a change keeps the class (the last line prints `true false`).
  Without the DUMP check the test could pass on generic code that
  holds no class.

- [ ] **Step 5: Mutations**, each restored afterwards:
  - `endBuiltinConstruction` does not publish (objects stay
    dictionaries): Steps 1, 2 and 3 fail.
  - `addProperty`'s single-owner branch adds in place: Step 1's second
    line and Step 4's last line fail.

- [ ] **Step 6: Run** `check-hermes` on `cmake-build-asan` and on
  `cmake-build-jit2-hv32`. Expected: all pass.

- [ ] **Step 7: Commit** the four files by exact path:
  `git commit -m "Tests: property caches and collections with single-owner built-ins"`.

### Task 5: Suites and measurements (run by the controller)

Long jobs; not for a subagent.

- [ ] Configure and build two trees:

```bash
cmake -B cmake-build-malloc -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DHERMESVM_GCKIND=MALLOC
cmake -B cmake-build-malloc-san -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DHERMESVM_GCKIND=MALLOC -DHERMESVM_SANITIZE_HANDLES=ON
```

- [ ] `check-hermes` on `cmake-build-asan`, `-release`, `-release-hv32`,
  `-boxed`, `-jit2-hv32`, `-malloc`, `-malloc-san`; the lit suite on the
  three arm64 trees under qemu. On `-malloc-san` the
  `BuiltinObjectScopeTest` fixture moves the heap at every allocation.
- [ ] test262 with `cmake-build-release` before (the scratch tree at the
  base commit) and after: the sets of failing tests are equal.
- [ ] Measure as the spec's "Evidence" section did: user instructions
  per runtime from `hvm -Xrepeat`, bytes allocated at boot from
  `-gc-print-stats`, on HV64 and HV32, against the scratch tree; hidden
  classes created per runtime with a temporary counter, not committed.
- [ ] Octane and React with the gated driver, interpreter and JIT.
- [ ] Record the numbers as a comment on dz 01a26bb9-495c (stage the
  issue file by exact path), add the task to
  `doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md` as done, and
  commit both.
