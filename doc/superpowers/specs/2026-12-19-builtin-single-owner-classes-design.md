# Built-in objects without intermediate hidden classes

dz 01a26bb9-495c (runtime creation cost). Paths are relative to the
repository root; line numbers are at the commit "VM: define a native
function's name and length on first use" on ibex-gaps.

## Intent

Creating a runtime builds its built-in objects (prototypes, constructors,
namespace objects) one property at a time, and every property added
allocates a hidden class that nothing will ever use again. The source code
that fills each of these objects knows how many properties it adds. Build
each large built-in with one class, one property map and one slot storage
of the right size, and leave it with a class that the property caches
treat exactly like the class it has today. Which objects are built this
way is written in the source, object by object; nothing is decided while
the runtime is created, and every other object is built as today.

## How it works today

- A property added to an object in class mode looks for an existing
  transition and otherwise calls `HiddenClass::addPropertySlow`
  (`lib/VM/HiddenClass.cpp:514-529`). The slow path allocates a child class
  (`:572-580`), inserts it in the parent's transition map (`:583-590`) and
  moves the parent's property map to the child (`:607-610`).
- `HiddenClass::create` allocates in the old generation
  (`lib/VM/HiddenClass.cpp:252-260`, `LongLived::Yes`), and every such
  allocation takes the GC mutex
  (`include/hermes/VM/HadesGC.h:1757-1759`).
- A class whose property map was moved away rebuilds it by walking its
  ancestors (`initializeMissingPropertyMap`, `lib/VM/HiddenClass.cpp:1178`)
  or by taking it back from its parent (`stealPropertyMapFromParent`,
  `:1250`). A non-dictionary class with properties and no parent is
  therefore forbidden (`:249-251`), except for typed classes.
- Dictionary mode (`include/hermes/VM/HiddenClass.h:175-181`): a class with
  no parent that belongs to one object and is updated in place. An object
  enters it at 64 properties (`kDictionaryThreshold`, `HiddenClass.h:410`,
  `HiddenClass.cpp:545-570`) or on a delete (`:453-463`). Each mutation
  path has a dictionary branch: add (`:484-512`), property flags
  (`:643-654`), class flags (`:801-809`), object parent (`:874-878`).
- Because a dictionary gains properties without changing its class, three
  caches refuse dictionaries:
  - the prototype read cache does not record a dictionary receiver
    (`lib/VM/JSObject.cpp:1361-1378`; the JIT's
    `isEligibleByIdShape`, `lib/VM/JIT/JitHandlers.cpp:555-559`);
  - the add-property cache is refused for an object with a dictionary
    anywhere in its prototype chain (`parentsAllowEpochCaching`,
    `lib/VM/JSObject.cpp:3403-3412`);
  - the for-in cache is refused likewise (`shouldCacheForIn`,
    `include/hermes/VM/JSObject.h:2319-2323`, used by `setProtoClasses`,
    `lib/VM/JSObject.cpp:4062-4100`).
- Measured (Release HV64, frame-pointer build, `hvm -Xrepeat=3000`, user
  instructions per runtime, 1.90M total): `HiddenClass::addProperty` 735k,
  of which `HiddenClass::create` 288k (about 150k of that is the GC mutex),
  `TransitionMap::insertNew` 149k and `DictPropertyMap::grow` 37k.

## Evidence that the intermediate classes are the cost

A spike converted every object to a dictionary at its first property add
during `initGlobalObject` and left it one. Same binary, switched by an
environment variable, Release HV64:

| | normal | spike |
|---|---|---|
| user instructions per runtime | 1.847M | 1.646M |
| boot heap | 216.3 KB | 187.3 KB |
| page faults, cold process | 325 | 315 |

With the spike always on, `check-hermes` (Release) passes 4778 tests and
fails 7: six `ComputedPropertyCacheTest` cases and
`JitStringPrepTest.MethodCharCodeAt`. All seven test caches.

The spike is not shippable: with `Object.prototype` a dictionary the three
caches above stop working for every object. A loop that constructs objects
with four properties and runs a `for-in` executes 11.07G instructions
against 4.23G (3.60G with the JIT).

A second spike measured this design's construction. It opens a scope on
each of the 27 objects below except `%GeneratorPrototype%`, which was
found later (26 objects), with the counts read from the first run, and
builds them as presized dictionaries. Same binary, switched by an
environment variable; `hvm`, warm, user instructions per runtime from the
difference of `-Xrepeat=3000` and `-Xrepeat=1000`; bytes allocated at boot
from `-gc-print-stats`:

| | normal | scopes, left as dictionaries | scopes, dictionary flags cleared at the end |
|---|---|---|---|
| instructions per runtime, HV64 | 1.843M | 1.546M | 1.543M |
| instructions per runtime, HV32 | 1.979M | 1.667M | 1.663M |
| bytes allocated at boot, HV64 | 216.5 KB | 150.6 KB | 150.8 KB |
| bytes allocated at boot, HV32 | 170.5 KB | 115.8 KB | 116.0 KB |
| hidden classes created, HV64 | 942 | 443 | 451 |
| page faults, cold process, HV64 | 324 | 306 | 306 |

The third column clears the dictionary flags in place when a scope ends,
so that what runs afterwards (the cached-using-epoch marking, the internal
JS) sees ordinary classes. It is not this design's single-owner class and
is not safe to ship, but it pays one class per later change, as a
replacement does.

By size of the objects marked (HV64, third column): all 26, 1.542M; the
20 with eight or more adds, 1.562M; the 18 with twelve or more, 1.571M;
the 9 with twenty or more, 1.654M.

## Which objects

Own properties as JS sees them after boot, counted in the `hermes` shell
by a script that walks everything reachable from the global object
(Release HV64, no Intl), with `%CallSite.prototype%`, which is reachable
only from the runtime, and `%GeneratorPrototype%`, which is reachable only
from a generator function, added from their source. These numbers select the
objects; they are not the counts given to the scopes (see "The count").
A heap snapshot after boot has 125 objects with at least one property,
holding 822. The large ones:

| Object | Properties |
|---|---|
| global object | about 61 to 71 when `initGlobalObject` returns, by configuration |
| `Date.prototype` | 48 |
| `Math` | 46, one of them added by the internal JS |
| `Array.prototype` | 41 |
| `String.prototype` | 40 |
| `%TypedArray%.prototype` | 35 |
| `DataView.prototype` | 27 |
| `Object` | 26 |
| `RegExp` | 23 |
| `RegExp.prototype`, `Set.prototype` | 19 each |
| `%CallSite.prototype%` | 18 (`lib/VM/JSLib/CallSite.cpp:20-159`) |
| `Number` | 17 |
| `Symbol` | 16 |
| `Map.prototype` | 15 |
| `Reflect` | 14 |
| `HermesInternal` | 13, by configuration |
| `Object.prototype` | 12 |
| `Function.prototype` | 10 |
| `WeakMap.prototype` | 8 |
| `Number.prototype` | 7 |
| `Symbol.prototype` | 6 |
| `Error.prototype`, `BigInt.prototype`, `ArrayBuffer.prototype`, `WeakSet.prototype` | 5 each |
| `%GeneratorPrototype%` | 5 (`lib/VM/JSLib/GeneratorPrototype.cpp:22-73`) |

These 27 objects hold about 545 properties. They are the objects this
work marks. The rule: an object is marked when one scope, placed in the
code that fills that object alone, encloses at least five property adds
to it. A prototype's scope opens before the calls that fill it and
encloses all of them, the one that adds `constructor` included; a
property the prototype has from its creation (`length` of
`Array.prototype`, `lib/VM/JSArray.cpp:543-548`; `name` and `length` of
`Function.prototype`, `lib/VM/Callable.cpp:1236-1247`) is part of the
class it starts with. A constructor exists only
once `defineSystemConstructor` has returned, with `length`, `name` and
`prototype` already added, so its scope encloses only what is added
after them.

Not marked, and built exactly as today:

- The groups that share a class today, measured from a heap snapshot
  after boot. Each member has at most four properties: the typed-array
  constructors (11) and their prototypes (11), the native error
  constructors (9) and their prototypes (9), eight constructors without
  static methods (`Set`, `WeakMap`, `WeakSet`, `WeakRef`,
  `FinalizationRegistry`, `DataView`, `Boolean`, `Function`), five
  iterator prototypes, and the generator and async function constructors.
- Constructors that get fewer than five properties after `length`, `name`
  and `prototype`, which `defineSystemConstructor` adds through classes
  that all constructors share (`lib/VM/JSLib/JSLibInternal.cpp:41-47`):
  `String`, `Date`, `Array`, `Error`, `BigInt`, `%TypedArray%`,
  `Uint8Array`, `Map` (`groupBy`), `ArrayBuffer` (`isView`), `Proxy`
  (`revocable`).
- `Uint8Array.prototype`: it gets `constructor` and `BYTES_PER_ELEMENT`
  in the code that fills every typed-array prototype, through the classes
  they share (`lib/VM/JSLib/TypedArray.cpp:527-553`), and only four
  methods in code of its own (`:2844-2876`).
- The Intl objects (`lib/VM/JSLib/Intl.cpp`): the namespace and three
  prototypes, about five properties each, present only in builds with
  `HERMES_ENABLE_INTL`.
- Objects that the internal JS or an extension fills: `Promise` and its
  prototype, `Iterator`, `%IteratorPrototype%` (one native property, 13
  from `lib/InternalJavaScript/05-Iterator.js`), `TextEncoder.prototype`,
  `TextDecoder.prototype`.
- Every method. A native function stays lazy and has no properties.

The plan reads each marked object's initialization and fixes its exact
count. It also reads every other function that `initGlobalObject` calls
and lists any object the rule selects that the table lacks: the walk
cannot see objects that only the runtime refers to.

## Goals

- Runtime creation executes about 300k fewer user instructions per runtime
  (16%, HV64 and HV32) and allocates about 65 KB less at boot on HV64 and
  55 KB less on HV32 (30%), as in the second spike. These are targets, not
  gates. A result short of 270k, or of 55 KB on HV64, is reported with its
  cause; it does not change the design. The work also reports the number
  of hidden classes allocated per runtime, before and after.
- After runtime creation, a marked object with at most 64 properties has a
  class for which `isDictionary()` is false, with the same properties,
  slots, attributes and enumeration order as today. It is eligible for the
  caches listed above exactly as it is today.
- A marked object with more than 64 properties ends as a cacheable
  dictionary, as today. Only the global object can: it has about 61 to 71
  properties when `initGlobalObject` returns
  (`lib/VM/JSLib/GlobalObject.cpp`), so it may end either way, and it
  passes 64 later in any case, as today.
- An object that is not marked gets the classes it gets today. Every class
  that two built-ins share today is still shared.
- A property add to an object whose class is not single-owner executes
  the code it executes today, plus one flag test where an uncached add
  is recorded in a cache (`lib/VM/JSObject.cpp:3538`, `:3548`).
  `HiddenClass::addProperty` gains no test: the test it has for a
  dictionary (`lib/VM/HiddenClass.cpp:484`) becomes a test of two bits
  of the same word. The code that executes a cached
  add in the interpreter and the JIT is not touched.
- Octane and React: no change outside the spread, interpreter and JIT.

## Non-goals

- Static tables that describe each built-in's properties. They are the
  next piece of work; the count given to a construction scope is then
  taken from the table.
- The GC mutex on old-generation allocations.
- Objects created by the internal JS or by extensions.
- Populating built-in objects lazily.

## Anti-goals

- A second object must never get a marked object's class.
- No change to what any JS program can observe.

## Approaches

**A. Single-owner class, replaced on change (chosen by the user).** A
published class has no ancestors and never gets children. Any later
structural change allocates a fresh single-owner class and moves the
property map to it. Class identity changes on every change, which is the
only thing the caches rely on. Two objects never share such a class, so
it is used only for objects that share with nothing today.

**B. Pinned class with normal children.** Later changes create ordinary
transition children. A pinned class cannot rebuild its map, so every site
that moves a map from a parent would have to copy instead, and the rebuild
walk would have to stop at a pinned ancestor: about six sites in
`HiddenClass.cpp`, to keep transition sharing that a singleton never uses.

**C. Keep the chain and make each link cheaper.** No semantic change, but
it saves less and keeps the dead intermediate classes in the heap.

How the objects are chosen was a separate decision. Two earlier versions
chose at run time: every object built during `initGlobalObject`, which
gave each of the small objects above a class of its own and ended the
sharing among them; then every object past a property-count threshold.
Both needed a mode flag tested on every add during initialization, a
rooted list of objects under construction and a pass over it at the end.
The source already knows which objects are large and how large, so the
choice is written there instead (chosen by the user).

## Design

### The single-owner class

A new class flag, `singleOwner`, takes the last free bit of `ClassFlags`
(`unusedPadding`, `include/hermes/VM/HiddenClass.h:126`). It is exclusive
with `dictionaryMode` and `typed`.

A single-owner class:

- has no parent class and an empty transition map, and always has a
  property map. The exception at `HiddenClass.cpp:249-251` is extended to
  it, and so is the exemption in `clearPropertyMap`
  (`include/hermes/VM/HiddenClass.h:586-591`), through which MallocGC
  clears the map of every unmarked class in slow-debug builds
  (`lib/VM/gcs/MallocGC.cpp:308-313`); a single-owner class cannot rebuild
  one;
- is the class of exactly one object;
- is never mutated. A class gets the flag only when a construction scope
  ends (below), and from then on every change replaces it.

`isDictionary()` is false for it, so every cache decision in the VM, the
JIT and the native backend treats it as an ordinary class. That is correct
because an ordinary class is also never mutated in place.

Every operation that would create a transition from an ordinary class
instead *replaces* a single-owner class and then changes the replacement.

**Replacement** allocates a new class with the old one's flags (including
`singleOwner`), object parent and property count, and no parent class, and
moves the property map to it. The old class is left with no map; no object
refers to it.

The owner still refers to the old class until the caller installs the new
one, so nothing may allocate between the move and that point: a collection
there could walk an object whose class has neither a map nor a parent to
rebuild one from (a heap snapshot taken from the tripwire callback does).
Every allocation a change needs therefore comes before the move. An add
grows the map first, if it is full, while the old class still owns it
(`DictPropertyMap::reserveForAdd`), and then adds under a `NoAllocScope`.
The lookups and walks of a class assert that it is not a replaced one.

**The change** is then applied to the new class in place. The statements
are those of the corresponding dictionary branch *without* its conversion
to a non-cacheable dictionary: the dictionary branches of `updateProperty`
and `updateClassFlags` end by calling `copyToNewDictionary(noCache)`
(`lib/VM/HiddenClass.cpp:652-653`, `:807-808`), and a single-owner class
must not take that step.

| Operation on a single-owner class | The change applied to the replacement | Result |
|---|---|---|
| add a property, fewer than 64 properties | `allocatePropertySlot`, `addToPropertyMap`, count incremented, class flags recomputed with `computeFlags` (`:485-509`) | single-owner |
| add a property at 64 properties | `copyToNewDictionary`, then the dictionary add of the row above on the dictionary. Not the ordinary path's `numProperties_` as the slot (`:557-568`): a class published after a delete has a free slot below its highest one, and `numProperties_` would then name a slot in use | cacheable dictionary |
| delete a property | the existing code, unchanged, with no replacement first: `copyToNewDictionary`, the class's property count decremented, the erase (`:453-467`) | cacheable dictionary |
| change a property's flags (`updateProperty`) | nothing, and no replacement, if the flags are equal (`:662-664`); otherwise class flags recomputed with `computeFlags(flags, newFlags, false)` and the descriptor's flags set (`:647-650`) | single-owner |
| change class flags (`updateClassFlags`: seal, freeze, no-extend, cached-using-epoch) | nothing, and no replacement, if the flags are equal (`:781-784`); otherwise the flags set (`:805`), with `singleOwner` kept | single-owner |
| change the object parent | if `parentChangeCounter` is already at its maximum, `copyToNewDictionary` and the parent set on the dictionary, with no replacement, as `:889-895`; otherwise the object parent set (`:875-876`) and the counter incremented | single-owner, or cacheable dictionary once the counter was at its maximum |
| `seal`, `freeze` | one replacement; then every property's flags are changed in place (seal clears `configurable`; freeze also clears `writable` of data properties) and the class flags are set (`:969-972`, `:1043-1046`). Only the transition lookup (`:981-993`) and the transition insert (`:1048-1055`) are skipped | single-owner |
| `updatePropertyFlagsWithoutTransitions` | the existing code, unchanged: a class that is not a dictionary is converted with `copyToNewDictionary` (`:1074-1078`), then the requested flags are changed on the listed or on all descriptors and the class flags recomputed (`:1082-1103`). `Runtime::freezeBuiltins` relies on this (`lib/VM/Runtime.cpp:2048-2068`) | cacheable dictionary |

`copyToNewDictionary` copies the source's flags before it sets
`dictionaryMode` (`:277-283`). It clears `singleOwner`, so every exit to a
dictionary yields a class with the dictionary flags only.

A slot for a new property always comes from
`DictPropertyMap::allocatePropertySlot`
(`lib/VM/DictPropertyMap.cpp:233-254`), never from the property count.
With no delete it gives the slot numbers an ordinary class gives; after a
delete during construction it reuses the freed slot.

A replacement starts with an empty for-in cache, like any new class
(`include/hermes/VM/HiddenClass.h:374`); only the property map moves.

Replacements are not bounded for flag changes. Today such a change is not
bounded either: `updateProperty` looks for a transition only among the
current class's children (`:672`) and otherwise creates a child of the
current class (`:714`), so a program that toggles an attribute of one
object allocates a class per change and lengthens the chain. A replacement
allocates the same one class and keeps no chain.

### Caches

- Read caches, the prototype read cache, the for-in cache and the
  add-property epoch cache key on class identity and need no change.
- Marking a prototype as cached-using-epoch
  (`markAsCachedUsingEpoch`, `include/hermes/VM/HiddenClass.h:558-571`)
  goes through `updateClassFlags` and so replaces the class once.
- An add recorded with a single-owner start class could never be hit again,
  because the start class is dead after the add. The two recording sites
  (`lib/VM/JSObject.cpp:3538`, `:3548`) skip a single-owner start class, as
  they skip a dictionary result.

### Sharing

Code that gives a second object the class of an existing object when that
class is not a dictionary must not do so for a single-owner class. Two
sites do this today: `buildGroupsObject`
(`lib/VM/JSLib/RegExp.cpp:757-764`) and the JSON.parse class cache
(`lib/VM/JSLib/RuntimeJSONParse.cpp:476-482`). Neither can be handed a
built-in today, but both are made to treat single-owner like dictionary,
and the plan searches for others. In debug builds, creating an object with
a single-owner class asserts.

### Construction scopes

The code that fills a marked object opens a scope on it, with the number
of properties that the code inside the scope adds:

```cpp
BuiltinObjectScope arrayProtoScope{runtime, arrayPrototype, 40};
defineMethod(...);   // the existing 40 definitions, unchanged
...
```

The scope is a stack object, so that the count given at its start is the
one checked at its end and the end cannot be left out. It ends where the
enclosing block ends, which for most objects is the end of the function
that fills them. Scopes on different objects nest and overlap freely;
they share no state.

**Opening a scope** (the constructor):

1. If the object is lazy, it is materialized first
   (`JSObject::initializeLazyObject`, `lib/VM/JSObject.cpp:196`), because
   materialization replaces the class. None of the marked objects is lazy
   today; a constructor has `length`, `name` and `prototype` already
   (`lib/VM/JSLib/JSLibInternal.cpp:41-47`).
2. Let *total* be the property count of the object's current class plus
   the given count. The class's count includes the reserved slots of the
   object's cell kind, which are entries of the class like any property
   (`lib/VM/JSLib/GlobalObject.cpp:345-360`,
   `lib/VM/HiddenClass.cpp:1108-1125`), and the properties the object
   already has. The object gets a new cacheable dictionary class with the
   flags, object parent and property count of its current class, and with
   a new property map whose capacity is *total*, and at least
   `DictPropertyMap::DEFAULT_CAPACITY`: a map of capacity zero cannot
   take an add (`lib/VM/DictPropertyMap.cpp:161-181` doubles zero), and
   the code that rebuilds a map applies the same minimum
   (`lib/VM/HiddenClass.cpp:1220-1224`). The map holds the class's
   current entries with the same slots and order. The class the object
   had keeps working for the other objects that have it (the classes of
   the `length`, `name`, `prototype` chain are shared by all
   constructors).
3. If *total* exceeds the direct slots, the object's indirect slot
   storage is allocated with capacity for *total*, keeping its current
   size and contents. `allocateNewSlotStorage` then never reallocates
   (`lib/VM/JSObject.cpp:414-425`); it extends the size within the
   capacity (`:432-439`). Today the storage starts at four slots and
   doubles (`:410`, `lib/VM/ArrayStorage.cpp:89-91`).

It asserts that the class is neither a dictionary nor typed and that the
object is not a proxy or a host object.

**Inside the scope** nothing is new. The object is a dictionary, so every
add takes the existing dictionary branch
(`lib/VM/HiddenClass.cpp:484-512`): no class is allocated, no transition
is inserted, and every cache is protected by the existing dictionary
rules, whether or not any code observes the object. The map does not grow
as long as nothing is deleted inside the scope: it grows when its
descriptor array is full (`lib/VM/DictPropertyMap.cpp:161-185`), and a
deleted property keeps its place in that array (`:205-230`), so a delete
followed by an add can reallocate the map even when the final count is
the given one. That costs an allocation and nothing else. No marked
object's initialization deletes a property; the plan checks each. An
attribute change or a delete inside a scope does what it does to any
dictionary and may leave it non-cacheable
(`lib/VM/HiddenClass.cpp:652-653`, `:807-808`, `:453-467`).

**Closing a scope** (the destructor) allocates nothing. It works on the
class the object has at that time, which is not the one the scope created
if a delete or an attribute change replaced it:

- If the class's property count is at most 64 (`kDictionaryThreshold`;
  the count that `lib/VM/HiddenClass.cpp:545` tests today, reserved slots
  included), the class is *published*: the two dictionary flags are
  cleared and `singleOwner` is set, in place. A
  non-cacheable dictionary is published the same way: no cache can refer
  to it.
- Otherwise the class stays a dictionary and is made cacheable if it is
  not. Today the first 64 properties of such an object
  go through ordinary transitions and it ends cacheable.

Publishing in place is safe: a cache filled inside the scope under the
dictionary rules can only hold the class with a slot of an own property,
and that stays true for the published class.

**The count** is exact. In debug builds the destructor asserts that the
class's property count grew by exactly the given count since the scope
opened, so a property added to a marked object without updating its count
fails every test that creates a runtime. Because the count is of
properties added, it does not depend on reserved slots or on what the
object had before.

Three scopes are opened with an upper bound instead and say so; the
assertion for them is "at most", and their maps and storage may have a
few unused entries:

- the global object, whose contents depend on configuration
  (`runtime.hasES6Proxy()`, `hasMicrotaskQueue()`, the debugger,
  `enableHermesInternal`, and Intl, which adds `Intl` and three
  constructors; `lib/VM/JSLib/GlobalObject.cpp:584-1000`,
  `lib/VM/JSLib/Intl.cpp`). The plan derives the bound branch by branch;
- `HermesInternal`, likewise (`lib/VM/JSLib/HermesInternal.cpp:768`);
- `Math`, with one more than its native count, for the property the
  internal JS adds after the scope has closed
  (`lib/InternalJavaScript/20-MathPrototypeSumPrecise.js`). Without it
  that add would find the map full and double it.

A count that is too small is not a correctness problem: the map and the
storage grow as they do today.

### What happens to a marked object afterwards

- `initGlobalObject` ends by marking the holders of the intrinsic getters
  as cached-using-epoch (`lib/VM/JSLib/GlobalObject.cpp:1007-1014`). Five
  of them are marked objects whose scopes have closed
  (`%TypedArray%.prototype`, `ArrayBuffer.prototype`,
  `DataView.prototype`, `Map.prototype`, `Set.prototype`); the per-kind
  typed-array prototypes are not marked. Each takes one
  replacement, where today it takes one transition.
- The internal JS adds one property to `Math`: one replacement, where
  today it is one transition. The map and storage have room for it.
- An add to a marked object whose scope filled its map, by a polyfill
  for example, finds the map full and doubles it, once; today a map that
  reaches its capacity doubles too. A scope opened with an upper bound
  may have left room.
- The global object, if it was published, takes one replacement per
  global added until it passes 64, where today it takes one transition
  each.

## Tests

Each test states what it fails on. Tests that count cache hits use the
debug counters the existing stats tests use, wrap the code in a function
and pass built-ins as parameters, and derive the expected numbers in the
plan. Unit tests make a single-owner class by opening and closing a scope
on a fresh object.

Class operations (`unittests/VMRuntime/HiddenClassTest.cpp`):

- One test per row of the table: the result's flags, the property map
  moved to the result, the old class left without a map, the class
  identity changed, slots and enumeration order kept. Fails if an
  operation changes a single-owner class in place, takes the no-cache
  step, or leaves `singleOwner` set on a dictionary.
- The 64-property boundary with a free slot: in a scope opened for at
  most 65 properties add 65 and delete the first, close the scope, then
  add one more. The new
  property must not share a slot with the last one. Fails if the add at
  64 takes the property count as the slot.
- `updatePropertyFlagsWithoutTransitions` on a single-owner class changes
  the descriptors and yields a cacheable dictionary. After
  `Runtime::freezeBuiltins`, which freezes only the methods listed in
  `include/hermes/FrontEndDefs/Builtins.def` and their global bindings
  (`lib/VM/Runtime.cpp:2035-2066`), a listed method (`Math.abs`) is
  non-writable, non-configurable and marked a static builtin, and one that
  is not listed (`Math.random`) is unchanged.

Scopes (unit tests):

- Opening a scope on an object that already has properties (three, from a
  shared chain) keeps their slots, values, attributes and order; a second
  object with the old class still gets, sets and adds properties
  afterwards. Fails if opening leaves the shared class without a way to
  rebuild its map, or renumbers slots.
- Sizing: a scope opened on an object with three properties, with a
  count that takes it above the direct slots. Right after opening, the
  map's capacity equals *total*, the indirect storage's capacity is the
  one an allocation for *total* less the direct slots yields (the heap
  rounds the cell's size up to its alignment, and the capacity follows
  from the size: `include/hermes/VM/ArrayStorage.h:57-61`; with 32-bit
  values a request for one slot yields two), its size is what it was,
  and the three values are in place. After filling to the count, the map and the
  storage are the same cells. Fails if either is sized from anything but
  *total*, including a larger constant, or if the storage is created at
  its final size.
- An empty scope: open with count zero on an object without properties,
  close, then add a property. Fails if the map is created with capacity
  zero.
- Delete inside a scope: add the count, delete one, add another, close.
  The new property has the freed slot, the object's keys and values are
  right, and the count assertion holds. Fails if the freed slot is not
  reused or the map's reallocation loses an entry.
- Closing: at most 64 properties gives a single-owner class with no
  dictionary flag, also after an attribute change inside the scope made
  the dictionary non-cacheable; 65 properties with such a change gives a
  cacheable dictionary. Fails if closing skips a non-cacheable class.
- A lazy function: opening a scope on it materializes it first, and its
  `name` and `length` are present with their slots after the scope.
  Fails if the scope converts the lazy class.

Built-ins after runtime creation (unit tests):

- Every marked object except the global object has a single-owner class;
  the global object has a single-owner class or a cacheable dictionary.
  Fails if a scope is missing from a marked object.
- Sharing is kept: `Int8Array` and `Float64Array` have the same class, so
  do their prototypes, `TypeError.prototype` and `RangeError.prototype`,
  `TypeError` and `RangeError`, and `WeakSet` and `WeakRef`; none of them
  is single-owner. Fails if a member of a sharing group is marked.
- Counts: covered by the assertion in the scope's destructor, which every
  debug test run executes for every marked object. Its failure is checked
  once by adding a property to a marked object in a scratch build.

Collections at chosen points (unit tests; each names the collection it
forces):

- The scope tests above and runtime creation, in a MallocGC build with
  `HERMESVM_SANITIZE_HANDLES` and a sanitize rate of 1 in the runtime's
  configuration, which moves every cell at every allocation
  (`lib/VM/gcs/MallocGC.cpp:65-103`). Hades with the same option moves
  only some old-generation cells (`lib/VM/gcs/HadesGC.cpp:2015-2032`),
  and the default rate is 0.01 (`include/hermes/VM/RuntimeFlags.h:45-55`).
  Opening a scope allocates a class, a map and a storage while it copies
  from the old ones. Fails if it keeps a raw pointer to the object, a
  class, a map or a storage across one of these allocations. A collection
  forced between two adds does not show this: it need not move anything,
  and it runs after the constructor has returned.
- After a scope closes, with only the object held and no handle to its
  class, a collection is followed by a property lookup. In a MallocGC
  slow-debug build this fails if `clearPropertyMap` does not exempt
  single-owner; a test that holds the class in a handle would mask it
  (`lib/VM/gcs/MallocGC.cpp:333-339` clears maps after marking roots).
- A collection during an add that grows the map: a unit test adds to a
  single-owner class whose map is full, below 64 properties and at 64,
  and aborts under the `NoAllocScope` if the map is grown after it moved;
  in a build with memory instrumentation a test takes a heap snapshot from
  the tripwire callback during that allocation and checks the object's
  property edges.
- A replaced class that is still referred to after a collection. A read
  cache holds its class weakly (`lib/VM/CodeBlock.cpp:343-354`), so a
  collection may simply clear it; the class must be held strongly. Two
  variants: a unit test that keeps the old class in a handle, replaces
  the object's class, collects, and checks that the object's lookups and
  the old class's remaining accessors (flags, property count, for-in
  cache) work with its map gone; and a JIT test in which a compiled read
  site with a built-in receiver holds the class through `usedHCs`
  (`lib/VM/JIT/x86-64/JitEmitter.cpp:741-749`, the arm64 emitter
  likewise), the built-in is changed, a full collection runs, and the
  site returns the new value. Fails if anything reads the property map
  of the dead class.

Caches (lit tests with debug counters; the fixtures are chosen so that the
cache in question can be used at all):

- Prototype read with a built-in as the *receiver*: warm an inherited
  read such as `Math.toString`, check it is served from the prototype
  cache, then define an own `Math.toString` and check the new value is
  read. A holder may be a cacheable dictionary
  (`lib/VM/JSObject.cpp:1357-1359`), so a read through an instance would
  not show that the class was published; a dictionary receiver is refused.
  Fails if a published class is a dictionary, and if a change keeps the
  class.
- Add-property cache: a constructor adding properties to objects whose
  chain is `Object.prototype` hits the cache, before and after a property
  is added to `Object.prototype`. Fails if a published class or its
  replacement is a dictionary.
- For-in cache (a unit test that reads the class's for-in cache; no
  statistic counts its use): over an ordinary object with enough own
  properties and
  `Object.prototype` as its only prototype, so that neither indexed
  storage (`include/hermes/VM/JSObject.h:2319-2323`; `Array.prototype`
  has it) nor the prototype-count guard (`lib/VM/JSObject.cpp:4225`)
  refuses it. Fails as the previous one.

Behaviour (lit tests): after changing a marked built-in (add, delete,
redefine attributes, freeze, seal, prevent extensions, change the
prototype), own keys in order, descriptors, and lookups through
instances. Output identical to the build before the change.

Suites: the existing suite on ASan, Release, Release HV32, boxed, JIT
HV32, the three arm64 trees, a MallocGC Debug tree
(`HERMESVM_GCKIND=MALLOC`, which CI runs and which is the only
configuration that clears property maps) and a MallocGC tree with
`HERMESVM_SANITIZE_HANDLES`, and test262 before and after.

Measurements: instructions, heap and classes allocated per runtime as in
"Goals", on HV64 and HV32; Octane and React with the gated driver.

## Left to the builder

- The names of the flag, the predicate and the scope class.
- Whether opening a scope copies the current properties into the new map
  or moves the old map and replaces it, as long as the requirements in
  "Opening a scope" hold.
- Whether replacement is one helper or inlined in each path.
- The exact debug counters used by the cache tests.

## Follow-ups, not part of this work

- Static tables for built-ins: the count then comes from the table, and
  the objects with fewer than five properties can be revisited.
- The GC mutex on old-generation allocations, to be measured again after
  this.
