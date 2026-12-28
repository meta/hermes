# Direct property adds for built-in objects under construction

dz 01a26bb9-495c (runtime creation cost). Paths are relative to the
repository root; line numbers are at the commit "VM: build the large
built-in objects with one hidden class" on ibex-gaps.

## Intent

Since Task 20 of the roadmap, each large built-in object is a dictionary
with a property map and slot storage of the right size while its
properties are defined. Each property is still defined through the
general `defineOwnProperty` path, which costs about 580 instructions to
do what amounts to one append to a map with room and one store to a slot
with room. The code that fills such an object knows all of that: the
object is in its scope, the name is new, the room is there. Give that
code a function that does the append and the store and nothing else, and
call it from inside the scopes. It decides nothing at run time. If the room
is not there, it aborts, in every build: the code runs every time a
runtime is created, so a wrong count shows at once.

## How it works today

- `defineMethod` (`lib/VM/JSLib/JSLibInternal.cpp:67-92`) creates the
  `NativeFunction` (`:81`) and calls `JSObject::defineOwnProperty`
  (`:84`). `defineAccessor` (`:130-212`, define at `:206`),
  `defineProperty` (`:214-226`, define at `:220`) and the global property
  in `defineSystemConstructor` (`:22-65`, define at `:55`) end the same
  way.
- `JSObject::defineOwnProperty` (`include/hermes/VM/JSObject.h:1154`)
  calls `defineOwnPropertyInternal` (`lib/VM/JSObject.cpp:2501-2568`),
  which looks the name up (`:2529`), updates the property if it exists
  (`:2531`), handles lazy objects and proxies (`:2542-2564`) and otherwise
  calls `addOwnProperty` (`:2566`).
- `addOwnProperty` (`lib/VM/JSObject.cpp:3343-3393`) checks that the
  object is extensible (`:3354`), converts the `DefinePropertyFlags` to
  `PropertyFlags` (`:3362-3377`) and calls `addOwnPropertyImpl`
  (`:3560-3626`), which calls `HiddenClass::addProperty` (`:3587`),
  updates the object's class (`:3597`) and stores the value with
  `allocateNewSlotStorage` (`:3600`, defined at `:451-509`).
  `JSObject::updateClass` increments the parent cache epoch when the class
  is marked `isCachedUsingEpoch`, even if the class is the same one
  (`include/hermes/VM/JSObject.h:1474-1485`); a dictionary can carry that
  mark (`include/hermes/VM/HiddenClass.h:576-584`), and the typed array,
  `ArrayBuffer`, `DataView`, `Map` and `Set` prototypes get it
  (`lib/VM/JSLib/GlobalObject.cpp:1015-1022`).
- For a dictionary, `HiddenClass::addProperty`
  (`lib/VM/HiddenClass.cpp:668`) calls `addPropertyInPlace` (`:596-629`):
  it computes the class flags from the name and the property flags
  (`:602-605`, `computeFlags`, `include/hermes/VM/HiddenClass.h:1079-1088`),
  takes a slot index with `DictPropertyMap::allocatePropertySlot`
  (`:613`, defined at `lib/VM/DictPropertyMap.cpp:277-299`), adds the name
  to the map with `addToPropertyMap` (`:617`, defined at `:1390-1414`)
  and increments the property count (`:626`).
- `addToPropertyMap` calls `DictPropertyMap::add`
  (`include/hermes/VM/DictPropertyMap.h:641-653`), which calls `findOrAdd`
  (`lib/VM/DictPropertyMap.cpp:206-248`). `findOrAdd` probes the hash
  table once with `lookupEntryFor`
  (`include/hermes/VM/DictPropertyMap.h:589-625`); the probe returns the
  entry of the name if it is present and the entry to insert at if it is
  not. The map grows only when the descriptor array is full (`:224`).
  `findOrAdd` writes the name into the new pair and then publishes the
  descriptor count (`:244-245`); the concurrent marker scans the names of
  the published pairs (`lib/VM/DictPropertyMap.cpp:35-41`).
  `DictPropertyMap::add` assigns the pair's flags and slot after
  `findOrAdd` returns (`include/hermes/VM/DictPropertyMap.h:650-651`).
- An object inside a `BuiltinObjectScope` has a dictionary class whose
  map has room for the stated count and an indirect slot storage with the
  capacity for it (`JSObject::beginBuiltinConstruction`,
  `lib/VM/JSObject.cpp:279-325`). Both keep that room until the scope
  closes:
  - the collector does not trim the storage. `ArrayStorage` has no trim
    callback (`lib/VM/ArrayStorage.cpp:24-26`), so
    `VTable::getTrimmedSize` returns the original size
    (`include/hermes/VM/VTable.h:210-212`); the comment at
    `lib/VM/JSObject.cpp:502-503` that says otherwise is stale.
    `DictPropertyMap` has no trim callback either;
  - a change of a property's attributes replaces a cacheable dictionary
    with a new one (`HiddenClass::updateProperty`,
    `lib/VM/HiddenClass.cpp:813-824`), and the new class takes the same
    map object (`copyToNewDictionary`, `:299-301`).
- `defineSystemConstructor` is called only by the `create*Constructor`
  functions in `lib/VM/JSLib` and by `defineIntlCollator`,
  `defineIntlDateTimeFormat` and `defineIntlNumberFormat`
  (`lib/VM/JSLib/Intl.cpp:665-677`, `:919-931`, `:1245-1257`, reached
  from `createIntlObject`, called at
  `lib/VM/JSLib/GlobalObject.cpp:994-1005`). All run under
  `initGlobalObject`
  (`lib/VM/JSLib/GlobalObject.cpp:285-1030`, called once, from
  `lib/VM/Runtime.cpp:471`), where the scope of the global object is open
  from `:300` to the end.
- Extensible, lazy, proxy and host object are all flags of the class
  (`ClassFlags`, `include/hermes/VM/HiddenClass.h:28-135`;
  `JSObject::isExtensible` and `isLazy`,
  `include/hermes/VM/JSObject.h:437-444`).

## Measurements

Release HV64, frame-pointer build, `hvm` on boot-empty, user
instructions.

- Per runtime: 1.61M (`-Xrepeat` difference). `defineMethod` 290k
  inclusive in 388 calls; `JSObject::defineOwnPropertyInternal` 512k
  inclusive in 714 calls (sampled profile, 200003-instruction period,
  20000 runtimes).
- One `defineMethod` call on an object inside a scope, traced instruction
  by instruction with gdb: 679 instructions.

  | function | instructions |
  |---|---|
  | `defineMethod` | 42 |
  | `NativeFunction::create` | 59 |
  | `JSObject::defineOwnPropertyInternal` | 54 |
  | `JSObject::addOwnProperty` | 46 |
  | `JSObject::addOwnPropertyImpl` | 77 |
  | `HiddenClass::addProperty` | 31 |
  | `HiddenClass::addPropertyInPlace` | 66 |
  | `IdentifierTable::symbolToArrayIndex` | 33 |
  | `DictPropertyMap::allocatePropertySlot` | 10 |
  | `HiddenClass::addToPropertyMap` | 69 |
  | `DictPropertyMap::findOrAdd` | 71 |
  | `JSObject::allocateNewSlotStorage` | 65 |
  | `ArrayStorageBase::resizeWithinCapacity` | 32 |
  | `ArrayStorageBase::set` | 24 |

  The cost is spread evenly over the layers; no single one is slow. The
  part that is not creating the function is 578 instructions.
- In-place adds to a dictionary per runtime, by the function that made
  them (gdb breakpoint on `HiddenClass::addPropertyInPlace`, 552 in
  total): `defineMethod` 352, `defineAccessor` 43,
  `defineSystemConstructor` 41, `Callable::defineNameLengthAndPrototype`
  17, and about 100 from the `create*Constructor` functions and
  `initGlobalObject`, a mix of inlined `defineProperty` calls and direct
  `JSObject::defineOwnProperty` calls.
- Properties redefined during runtime creation (gdb breakpoint on
  `JSObject::updateOwnProperty`): 7 from the library's own code, in
  `initGlobalObject` (3) and the constructors of `WeakMap`, `WeakSet`,
  `GeneratorFunction` and `AsyncFunction` (1 each). The four in the
  constructors are `defineProperty` calls that define `constructor` after
  `Callable::defineNameLengthAndPrototype` already did
  (`lib/VM/Callable.cpp:307`): `WeakMap` and `WeakSet` reach it through
  `defineSystemConstructor` (`lib/VM/JSLib/WeakMap.cpp:88-101`),
  `GeneratorFunction` and `AsyncFunction` call it themselves
  (`lib/VM/JSLib/GeneratorFunction.cpp:26-56`,
  `lib/VM/JSLib/AsyncFunction.cpp:47-71`). A call that redefines a
  property cannot use a function that requires the name to be new.

Estimate, not a measurement: a direct add costs about 110 instructions
(one probe, one descriptor, one slot store, the class flags and the two
checks for room), which saves about 470 on each of 436 to 510 adds: 205k
to 240k instructions per runtime, 13 to 15%.

## Goals

- Cut the instructions per runtime by at least 160k (10%) on Release
  HV64 and by a similar share on HV32.
- Every built-in object is observably what it is today: the same
  properties in the same order with the same attributes and values, and
  the same class kind after its scope closes.
- The general path is untouched. The change adds new functions and
  changes call sites in `lib/VM/JSLib`. Two existing functions may be
  edited only to share code with the new ones,
  `DictPropertyMap::findOrAdd` and `JSObject::addOwnProperty`, and the
  Release code generated for each must be the same before and after,
  shown by comparing the disassembly. If sharing changes the code of
  either, the new function carries its own copy of those lines, with a
  comment in both places naming the other.

## Non-goals

- Static tables of the built-ins' properties, and filling a built-in on
  first use. Both were considered and set aside (see Approaches).
- A faster dictionary add for programs.
- Objects outside a scope: the small built-ins are defined as today.
- `Callable::defineNameLengthAndPrototype`, the sites that call
  `JSObject::defineOwnProperty` directly, the name strings of accessor
  functions, and the cost of the first old-generation segment
  (`CardBoundaryTable::updateBoundaries`, 138k per runtime). Each is a
  separate change.

## Anti-goals

- A decision at run time about something the source states: whether the
  object is under construction, whether the name is new.
- Memory written past the map or the storage in any build.

## Approaches

1. **A direct add called from inside the scopes (chosen).** The helpers
   get overloads that take the scope; the calls inside a scope use them.
   The direct add asserts what the source guarantees and aborts if there
   is no room.
2. **The existing helpers try a direct add and fall back.** No call site
   changes: the helper tests whether the object is a dictionary, whether
   the name is absent and whether there is room, and otherwise runs the
   general path. This was the first version of this document. Rejected:
   it decides at run time what the source knows, and it needs a protocol
   for declining, statistics by outcome and tests of both.
3. **Static tables plus the direct add.** Each object's properties become
   rows of name, function, parameter count and flags, installed by a loop.
   The speed is the same as approach 1, because the cost is inside the
   define and not at the call site. It rewrites about 600 sites in about
   40 files that are not uniform (accessors, constants, symbol keys,
   aliases, conditional entries, results kept in `Runtime` fields), and
   function pointers in static data need load-time relocations. Rejected:
   a large diff for no speed.
4. **Tables plus filling an object on first use.** Rejected: the objects
   that cost the most (`Object`, `Array`, `String`, `Function`, `Symbol`,
   `Promise`) are used by the internal JavaScript and by any program at
   once, so the cost moves by a millisecond instead of disappearing, and
   the gain shrinks once filling is cheap.

## Design

### The direct add

One function in `JSObject`: add a property to an object that is under
construction in a `BuiltinObjectScope`. It takes handles to the object
and the value, the name and the `PropertyFlags`. It first encodes the
value as a `SmallHermesValue`, which allocates for a number that has to
be boxed; after that it allocates nothing.

What it requires, asserted in debug builds and not tested otherwise:

- the class is a dictionary and is extensible, not lazy, not a proxy and
  not a host object. This is the state of an object under construction;
  that a scope is open is the caller's to guarantee, and the overloads
  below guarantee it by taking the scope;
- the name is not a property of the object;
- the name is not index-like. `addPropertyInPlace` computes that for
  every add (`symbolToArrayIndex`, 33 instructions); built-in property
  names are not index-like;
- the storage is not trimmed by the collector: `PropStorage::vt` has no
  trim callback (`lib/VM/ArrayStorage.cpp:19-27`). The interpreter
  asserts the same of `JSArray::vt` for a similar reason
  (`lib/VM/Interpreter.cpp:2280`).

What it checks in every build, with `hermes_fatal` if it fails:

- the map has a free descriptor;
- the new slot is a direct slot or lies within the capacity of the
  indirect storage.

Both hold when the scope's count is right and nothing was deleted from
the object inside the scope, so a failure means a wrong count, and the
message says so. A delete does not give its descriptor back
(`DictPropertyMap::erase`, `lib/VM/DictPropertyMap.cpp:250-274`;
`allocatePropertySlot` reuses the slot only, `:277-298`), so after one a
direct add can find the map full with a right count. No built-in is
deleted from while it is filled; the scope's documentation states that a
scope whose object is filled with the direct add and deleted from must
leave room for the descriptors of the deleted properties, with
`Count::AtMost` (a unit test does that to reach the reuse of a freed
slot).

These two checks do not enforce the count. The map's capacity has a
minimum of 2 (`lib/VM/HiddenClass.cpp:348-354`) and a general-path add
inside the scope can grow the map or the storage, so an add beyond the
count can find room. The assertion at the scope's close still checks the
count in debug builds.

What it does is what the general path does for such an add. Nothing
allocates, so only one order matters, the one inside the map:

- the slot index, from `DictPropertyMap::allocatePropertySlot`;
- in the map, what `findOrAdd` does after its growth check
  (`lib/VM/DictPropertyMap.cpp:236-247`): the name is written before the
  descriptor count is published to a concurrent marker; then the pair's
  flags and slot are assigned, as `DictPropertyMap::add` does;
- in the class, what `addPropertyInPlace` does: the class flags from
  `computeFlags` with index-like false, and the property count;
- in the object, the store of the value, extending the size of the
  indirect storage within its capacity as `allocateNewSlotStorage` does
  (`lib/VM/JSObject.cpp:492-507`), with the same write barriers;
- the increment of the parent cache epoch if the class is marked
  `isCachedUsingEpoch`, as `updateClass` does. This is a test of a flag,
  but it is what the add means for such a class, not a check of the
  caller.

Each class contributes the part that touches its own fields
(`DictPropertyMap`, `HiddenClass`, `JSObject`).

### The callers

- `BuiltinObjectScope` exposes its runtime and its object.
- `defineMethod`, `defineAccessor` and `defineProperty` each get
  overloads that take a `BuiltinObjectScope &` in place of the runtime
  and the object handle, with the other parameters and the return value
  unchanged. An overload converts the `DefinePropertyFlags` to
  `PropertyFlags`, creates the function or accessor if there is one, and
  calls the direct add. A call cannot name a scope that is not open.
- Every helper call inside a scope whose object is the scope's object
  becomes a call of the overload. That is about 440 calls per runtime in
  the 27 scopes; the change at each site is the first two arguments.
- A call that defines a property the object already has keeps the
  general helper. There are seven per runtime (see Measurements); the
  assertion on the name finds any that is converted by mistake.
- `defineSystemConstructor` defines the global property with the direct
  add on the global object. Its callers all run while the scope of the
  global object is open (see above); that becomes its documented
  precondition. Nothing checks it: the assertions see the state of the
  class, and a dictionary whose scope has closed looks the same
  (`lib/VM/JSObject.cpp:327-337`). The checks for room still hold there.
- Helper calls on objects outside a scope are unchanged.
- The bound of the global object's scope is exact for the build: the
  count with every runtime option on, plus what the debugger and Intl
  add when they are compiled in. A bound that is the maximum over all
  builds leaves slack in a build without Intl, and a global added
  without raising it would then show only where Intl is built, which
  this machine cannot test. With an exact bound, the assertion at the
  scope's close fails in any debug run with every runtime option on.
  A Release build does not catch every bound that is too small: it
  aborts only when a direct add finds no room, and the global
  properties defined through `JSObject::defineOwnProperty` grow the
  object instead.

The conversion of the flags is the one in `addOwnProperty`
(`lib/VM/JSObject.cpp:3362-3377`). Calling one inline function from both
places moved an instruction in the Release code of `addOwnProperty`, so
by the goal above `JSObject::newPropertyFlags` is a copy, and a unit
test compares the two for every combination of the flags the conversion
reads, so the two cannot drift unnoticed.

### Why the result is the same

For an object under construction in a scope and a new name that is not
index-like:

| general path | direct add |
|---|---|
| lookup finds nothing (`JSObject.cpp:2529`) | asserted |
| extensible check (`:3354`) | asserted |
| flag conversion (`:3362-3377`) | a copy of it, compared by a test |
| class flags (`HiddenClass.cpp:602-605`) | `computeFlags`, index-like false |
| slot index (`HiddenClass.cpp:613`) | the same call |
| map add; grows if full (`DictPropertyMap.cpp:224-247`) | the same add; aborts if full |
| property count (`HiddenClass.cpp:626`) | the same |
| class unchanged, written back (`JSObject.cpp:3597`) | not written |
| epoch incremented if the class is marked (`JSObject.h:1483-1484`) | the same |
| value stored; storage grows if full (`JSObject.cpp:456-507`) | the same stores; aborts if full |
| no add cache, the helpers pass none (`:3607-3623`) | none |

The only difference in behavior is that an add that finds no room aborts
where today it reallocates.

### Safepoints

The direct add's only allocation is the encoding of a number that has
to be boxed, and it comes first; the object, class, map and storage
pointers are read from the handle after it, under a `NoAllocScope`. The
overloads hold handles only.

## Tests

Each test states what it fails on; the plan checks each failure by
breaking the code.

- **Same result as the general path** (`unittests/VMRuntime`): an object
  filled through the direct add has the same property names, order,
  flags, values and class flags as one filled through
  `JSObject::defineOwnProperty`, across the boundary between direct and
  indirect slots, with a data property, an accessor and a non-writable
  property. Fails if a store, a flag or the count is wrong.
- **A boxed number**: a direct add of a number that has to be boxed, in
  a build that boxes numbers and moves the heap at every allocation.
  Fails if a pointer is read before the value is encoded.
- **The flag conversion**: for every combination of the flags the
  conversion reads, a property defined through
  `JSObject::defineOwnProperty` has the flags that
  `JSObject::newPropertyFlags` returns. Fails if the two copies differ.
- The unit tests cannot reach the overloads (`JSLibInternal.h` is
  private to JSLib); those are covered by every existing test, since
  every built-in is defined through them, and by the comparison of the
  built-ins below.
- **Epoch**: a direct add to a dictionary marked `isCachedUsingEpoch`
  increments the parent cache epoch, and one to an unmarked dictionary
  does not. Fails if the increment is dropped.
- **No room aborts**, as death tests that run in every build: one with
  the map full and room in the storage, one with the storage full and
  room in the map, built with the test accessors for the two capacities.
  Each fails if its check is removed.
- **The assertions**, as death tests in debug builds: a name the object
  already has; an object whose class is not a dictionary; an index-like
  name.
- **The built-ins are unchanged**: a script that walks every object
  reachable from the global object gives the same output from the binary
  before and after, in Release HV64, HV32 and boxed-doubles builds. It
  numbers the objects in the order it first reaches them and prints, for
  each own property in order, the key, the attributes and the value: a
  primitive as itself, an object as its number, an accessor as the
  numbers of its getter and setter. That shows values, aliases (two
  properties holding the same function) and accessor identities. This is
  a verification step of the plan, not a committed test.
- **Every call was converted**: after the change, the in-place adds that
  still reach `HiddenClass::addPropertyInPlace` during runtime creation
  are counted by caller as in Measurements. None may come from
  `defineMethod`, `defineAccessor` or `defineSystemConstructor`; the
  rest are listed with the reason each stays. A verification step of the
  plan.
- The existing suites: `check-hermes` on the trees Task 20 used, and
  test262. The assertion on each scope's count at its close stays.

## Gate

Instructions per runtime, Release HV64 and HV32, before and after; the
goal is at least 160k fewer on HV64. Octane and React unchanged within
noise.

## Left to the builder

- Names and signatures of the direct add, its parts in each class and
  the flag conversion.
- Whether the overloads and the general helpers share code for creating
  the function or accessor.
