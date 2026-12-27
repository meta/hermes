# Lazy function classes without a transition lookup per creation

dz 01a26bb9-4912. Paths are relative to the repository root, at static_h
06df7c8c1.

## Intent

Since 86cdffc84 "Copy parent to HiddenClass" (2026-10-23) every function
object creation does a hash lookup in a parent-transition map. Restore the
pre-86cdffc84 cost of picking a function's initial class, without changing
which class a function gets.

## How it works today

- Every JSFunction, JSClass, NativeJSFunction and NativeJSClass starts
  "lazy": its class is a child of `lazyObjectClass_` until its own
  properties are materialized (`lib/VM/Callable.cpp:1005`, `:1104`,
  `:1398`, `:1548`, each asserting the result is lazy).
- `Runtime::getLazyHiddenClassForPrototype(proto)`
  (`include/hermes/VM/Runtime-inline.h:60-70`) returns `lazyObjectClass_`
  for a null `proto`, otherwise
  `HiddenClass::updateObjectParent(lazyObjectClass_, proto)` stored in the
  `clazzForPrototypeTmp` PHV field.
- `lazyObjectClass_` is created with a null object parent
  (`lib/VM/Runtime.cpp:1752-1758`). Functions always have a parent, so the
  fast path of `updateObjectParent` (`include/hermes/VM/HiddenClass-inline.h:39-48`,
  return when the parent already matches) never fires.
  `updateObjectParentSlowPath` (`lib/VM/HiddenClass.cpp:842-905`) then
  looks the parent up in `parentTransitionMap_` (`:882-890`), a
  `WeakValueObjectMap` that hashes the object through `gcStableHashJSObject`.
  The map holds its classes weakly (`lib/VM/WeakValueObjectMap.cpp:87`), but
  while any function with that lazy class is alive the lookup hits, so in
  steady state the work is pure overhead.
- The parent of a function created through `createWithInferredParent` is
  chosen by its kind (`lib/VM/Callable.cpp:117-127`):
  `runtime.functionPrototype` (Normal), `runtime.generatorFunctionPrototype`
  (Generator) or `runtime.asyncFunctionPrototype` (Async). The interpreter,
  the JIT (`lib/VM/JIT/JitHandlers.cpp:49`) and SH all create closures this
  way. Explicit-parent creations (for example a `class B extends A`
  constructor, whose parent is `A`) pass other prototypes.
- Measured cost (Ibex comparison, dz 01a26bb9-48ff): the CreateClosure
  handler is 279 instructions per closure, about 133 of them in
  `WeakValueObjectMapImpl::lookup`, `updateObjectParentSlowPath` and the
  hashing (gdb stepi trace, Release HV64).

## Goals

- A function whose parent is one of the three realm function prototypes
  gets its lazy class without calling `updateObjectParentSlowPath`.
- Every function gets the same `HiddenClass` object it would get today (the
  child stored in `lazyObjectClass_`'s `parentTransitionMap_`), so property
  caches and the JIT see no difference. The three classes now stay alive for
  the runtime's lifetime, so they and their map entries also appear in every
  heap snapshot; that added metadata lifetime is accepted.

## Non-goals

- The materialization path for generator and async functions
  (`lib/VM/Callable.cpp:140-144`, `getHiddenClassForPrototype(parent,
  classJSFunction)` where `classJSFunction`'s parent is
  `Function.prototype`, `lib/VM/JSLib/GlobalObject.cpp:455`) still takes the
  slow path once per materialized generator or async function. It runs only
  when such a function's own properties are touched.
- Other `getHiddenClassForPrototype` callers with arbitrary prototypes (for
  example `new Foo()` with a user prototype). The map lookup is the designed
  mechanism there.
- Inlining `makeA<JSFunction>` or other CreateClosure trimming.

## Anti-goals

- Retaining an object that would otherwise be collectable.
- A different class for any function than today.

## Approaches

1. **Three fixed lazy classes (chosen).** At realm initialization, as soon
   as each of the three function prototypes exists, compute its lazy class
   with `updateObjectParent(lazyObjectClass_, proto)` and keep it in a
   Runtime root. `getLazyHiddenClassForPrototype` returns the matching root
   when `proto` is one of the three, Normal first. One or two compares per
   creation; the classes are the transition map's own entries; the roots
   keep alive three small classes and the realm prototypes, which are roots
   already.
2. A one-entry (prototype, class) cache of the last lookup. Generic, but
   code that interleaves normal and generator functions thrashes it, and as
   a strong root it keeps the last prototype alive (for example a user
   superclass constructor).
3. Pass the function kind into the creation calls and index a table by
   kind. More churn across the four `create` signatures and their callers,
   no gain over 1.

## Design

- Three new `RUNTIME_HV_FIELD(..., HiddenClass)` entries in
  `include/hermes/VM/RuntimeHermesValueFields.def`, next to
  `lazyObjectClass_` (`:84`), one per function prototype. Being Runtime HV
  fields they are marked as strong roots like `lazyObjectClass_`.
- Each is set in `initGlobalObject` (`lib/VM/JSLib/GlobalObject.cpp`)
  right after its prototype is created: `functionPrototype` at `:429-439`,
  `generatorFunctionPrototype` and `asyncFunctionPrototype` at `:599-605`.
  Until a field is set it is empty and is never returned.
- `getLazyHiddenClassForPrototype(proto)`: for a non-null `proto`, compare
  it with each set field's prototype, in the order Normal, Generator, Async,
  and on a match store that class into `clazzForPrototypeTmp` and return
  the handle to `clazzForPrototypeTmp`, exactly as the slow path does today;
  otherwise keep today's `updateObjectParent` call. The store matters:
  `clazzForPrototypeTmp` is a strong root (`lib/VM/Runtime.cpp:645`), every
  `getHiddenClassForPrototype` call leaves its class there
  (`include/hermes/VM/Runtime-inline.h:55`), and that class keeps its object
  parent alive (`lib/VM/HiddenClass.cpp:135`). Returning the cached field
  without the store would leave a user prototype from an earlier
  `JSObject::create(runtime, parent)` (`lib/VM/JSObject.cpp:126`) retained
  while only functions are created. The compare and the store run before any
  allocation in the function, so the raw `proto` and the field values are
  read with no GC point in between.
- Invariant the cache relies on: a non-dictionary class's object parent
  never changes. `objectParent_` is written only at construction, for a
  class that is already a dictionary (`lib/VM/HiddenClass.cpp:859`), and for
  a new dictionary copy (`:878`). The children made at `:897-906` are not
  dictionaries. `Object.setPrototypeOf` on a lazy function gives the object
  a different class (`lib/VM/JSObject.cpp:379`) and leaves the cached
  class as it is.
- The fields hold the same objects as the transition map entries. The map
  is weak; the roots now pin these three entries, so they count as live when
  the map rehashes (`lib/VM/WeakValueObjectMap.cpp:103`) and a later
  slow-path lookup for the same parent returns the same class.

## Tests

Each test says what it fails on.

- **Slow path not taken (lit, `REQUIRES: slow_debug`).** It counts
  `NumHCObjectParentChanges`, a `HERMES_SLOW_STATISTIC`
  (`lib/VM/HiddenClass.cpp:31-33`) incremented on every slow-path entry
  (`:846`) and printed by `hermes -print-stats` in debug builds
  (`lib/CompilerDriver/CompilerDriver.cpp:2345-2346`). The same source runs
  twice, once with the measured loop's trip count set to 0 and once to a
  large N, and the two counter values must be equal. The loop creates
  normal functions, arrow functions, generator functions, async functions
  and base classes (`class C {}`, whose parent is `Function.prototype`),
  and stores each into an array so the optimizer cannot delete the creation
  (function creation has no side effects in the IR,
  `include/hermes/IR/Instrs.h:1059`, and DCE removes unused ones,
  `lib/Optimizer/Scalar/DCE.cpp:43`). It reads none of their properties,
  because materializing a generator or async function takes the slow path
  (`lib/VM/Callable.cpp:140`), and it creates no derived classes, whose
  parent is the superclass. Expected delta: 0. Before the fix every created
  function adds one, so the second run is larger by 5 * N.
- **No retention (lit, all builds).** It fails if a cache hit returns
  without overwriting `clazzForPrototypeTmp`; the builder proves that by
  omitting the store and watching it fail. Order matters, because many
  operations overwrite the temporary themselves (`new WeakRef` through
  `lib/VM/JSWeakRef.cpp:80`, `setTimeout`'s bound function through
  `lib/VM/Callable.cpp:694`, array and object creation), and because a
  `WeakRef` target stays alive until the host's checkpoint
  (`lib/VM/JSLib/WeakRef.cpp:110`, `include/hermes/ConsoleHost/ConsoleHost.h:110`).
  In the first task:
  1. Create the user prototype `P`, `new WeakRef(P)`, the array that will
     hold the closures (preallocated), and schedule the check with
     `setTimeout`.
  2. Seed the temporary: `Object.create(P)`, result discarded, so
     `JSObject::create` leaves `P`'s class there
     (`lib/VM/JSObject.cpp:126`).
  3. Drop every reference to `P` except the `WeakRef`.
  4. Create functions into the preallocated array, and nothing else that
     creates objects.

  The task ends and the host checkpoint clears the kept objects. The
  scheduled check then calls `gc()` first and checks that `deref()` returns
  `undefined`, with no object or function creation before the collection.
- **Class identity (VM unit test, unittests/VMRuntime).** For each of the
  three prototypes, compare `getLazyHiddenClassForPrototype(proto)` with
  `HiddenClass::updateObjectParent(lazyObjectClass_, proto)` by pointer,
  before and after a collection, holding every value in rooted locals. It
  fails if initialization builds a separate class hierarchy instead of
  taking the transition map's entries.
- **Behaviour (lit, all builds).** The prototypes of each kind of created
  function (`Object.getPrototypeOf`), a lazy function whose prototype is
  changed before materialization, and materialization after creation
  (`name`, `length`, `prototype`), with fixed expected output. This guards
  against wrong classes; it is not expected to fail before the fix.

## Left to the builder

- Field names, and whether the compare reads the prototype from the cached
  class (`getObjectParent`) or from the Runtime prototype fields.
- Whether the JIT test configuration adds a `-Xjit=force` RUN line.
- Measuring m-alloc-closure before and after (Release HV64, instructions
  per iteration); expected about 130 fewer instructions per closure.
