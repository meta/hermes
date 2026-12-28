# Intrinsic Getter Fast Path — Design

Roadmap: doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, Task 2
(interpreter and native code) and Task 3 (JIT). Issue: dz 01a26bb9-48d9.
Each task lands as its own commit; this spec covers both.

## Problem

Reading `length`, `byteLength` or `byteOffset` of a typed array,
`byteLength` of an ArrayBuffer or DataView, `byteOffset` of a DataView,
or `size` of a Map or Set calls a native getter on a prototype every
time. The read cache is never filled for accessors
(lib/VM/JSObject.cpp:1344-1375 fills only for `!accessor`; the getter is
called at :1390-1397), so each read repeats the whole slow path:

1. `GET_BY_ID_IMPL` misses both cache compares
   (lib/VM/Interpreter.cpp:1893-1939) and calls
   `doGetByIdSlowPath_RJS` (lib/VM/Interpreter-slowpaths.cpp:1500).
2. `tryGetOwnNamedDescriptorFast` fails (:1531): the instance has no
   own named properties.
3. `JSObject::getNamed_RJS` (:1599) walks receiver, per-kind prototype
   and `%TypedArray%.prototype` (`getNamedDescriptorUnsafe`,
   JSObject.cpp:1171), finds the accessor and calls it through
   `Callable::executeCall0`.

dz 01a26bb9-48d9 measured 470 instructions per typed-array `length`
read; Ibex's j7 workload spends 79% of its realistic-variant gap there.
The JIT gets nothing either: its recorder only harvests read-cache hits
and chain walks, and `jitWalkChain` rejects accessors
(lib/VM/JIT/JitHandlers.cpp:745-747).

String `length` is cheaper (91 instructions) but also leaves the
interpreter loop: `doGetByIdSlowPath_RJS` sends non-objects to
`getByIdTransientWithReceiver_RJS` (slowpaths:1511-1521, :1635), whose
first step `tryGetPrimitiveOwnPropertyById` returns the length
(:1625-1633).

## Goals

- Interpreter and native code: a typed-array `length` read costs about
  35-60 instructions instead of 470, with identical results, exceptions
  and side effects in every case, including after any mutation of the
  prototypes or getters.
- JIT: a monomorphic typed-array `length`/`byteLength`/`byteOffset`
  site runs without a call.
- No behaviour change anywhere: same values, same exceptions, same
  getter identity observable through `Object.getOwnPropertyDescriptor`.

## Non-goals

- Subclass instances (`class X extends Uint8Array`): their parent is
  `X.prototype`, so they keep today's path. Correct, only slower.
- User-defined getters and deeper chains: roadmap Task 6.
- A JIT tier for ArrayBuffer, DataView, Map and Set: those fields are
  private without `RuntimeOffsets` friends (JSDataView.h:106,
  OrderedHashMap.h:192-195), and the JIT's miss path already reaches the
  out-of-line check (below).
- `super.length` (`doGetByIdWithReceiverSlowPath_RJS`, slowpaths:1666):
  rare, unchanged.

## Facts the design rests on

- **Getters.** All are installed by `defineAccessor(..., enumerable
  false, configurable true)` (lib/VM/JSLib/JSLibInternal.cpp:130) as
  fresh `NativeFunction`s whose function pointer is the C++ getter
  (`NativeFunction::getFunctionPtr`, include/hermes/VM/Callable.h:707):
  - `typedArrayPrototypeByteLength` (lib/VM/JSLib/TypedArray.cpp:1073),
    `typedArrayPrototypeByteOffset` (:1087), `typedArrayPrototypeLength`
    (:1827), on `typedArrayBasePrototype` (:2939, :2948, :2957);
  - `arrayBufferPrototypeByteLength` (ArrayBuffer.cpp:162, installed
    :48), `dataViewPrototypeByteLength`/`ByteOffset` (DataView.cpp:33,
    :48, installed :288, :297), `mapPrototypeSizeGetter` (Map.cpp:473,
    :110), `setPrototypeSizeGetter` (Set.cpp:476, :78).
- **Their values.**
  - Typed array `length`: `attached ? length_ : 0`; `byteLength`:
    `attached ? length_ * byteWidth : 0`; `byteOffset`:
    `attached && length_ != 0 ? offset_ : 0` (a Hermes quirk kept as
    is). None throws for a typed-array receiver.
  - `attached()` reads the buffer's `attached_` flag
    (JSTypedArray.h:126). A zero-size buffer is attached with
    `data_ == nullptr` (JSArrayBuffer.cpp:248-249); detaching nulls
    `data_`, sets `size_ = 0` and leaves the view's `length_`
    (JSArrayBuffer.cpp:210-224).
  - ArrayBuffer `byteLength`: `size_`, 0 after detach, never throws.
  - DataView `byteLength`/`byteOffset` **throw TypeError when the buffer
    is detached** (DataView.cpp:33, :48).
  - Map/Set `size`: `OrderedHashMapBase::size_`, never throws.
- **Instance classes.** Instances of each kind made by the constructor
  (or `allocate`, species-create) share one root class whose parent is
  the realm's prototype for that kind: `runtime.class<Kind>`, created by
  `CREATE_CLASS_FOR_PARENT[_FLAGS]` (lib/VM/JSLib/GlobalObject.cpp:633-641;
  TypedArray.cpp:475-479; JSTypedArray.cpp:381-384). An object's parent
  lives in its class (JSObject.h:485-490), so `obj->getClass() ==
  runtime.class<Kind>` implies: the cell kind, the intrinsic parent, and
  no own property named `length`, `byteLength`, `byteOffset` or `size`
  (the root class holds only internal reserved slots with internal
  names, GlobalObject.cpp:350, HiddenClass.cpp:1104; indexed elements of
  a typed array are not named properties, JSTypedArray.cpp:38). Adding
  an own property, `setPrototypeOf`, `preventExtensions` and friends all
  change the class
  (JSObject.cpp:266-277, :367, :3523, :3086-3247).
- **Prototypes.** `typedArrayBasePrototype` (GlobalObject.cpp:546); each
  per-kind prototype is created with it as parent (:549-553); ArrayBuffer
  :536, DataView :541, Set :557, Map :564. Runtime fields:
  include/hermes/VM/RuntimeHermesValueFields.def:39-58.
- **The parent cache epoch.** `parentCacheEpoch_` (Runtime.h:1525,
  `getFullParentCacheEpoch` :723) is bumped by `updateClass`
  (JSObject.h:1469-1470) for objects flagged `isCachedUsingEpoch` and by
  `setParent` (JSObject.cpp:367). Every class change goes through
  `updateClass` (replaceClass :266-277: delete, flag changes, accessor
  flag changes; add :3523, :3554; freeze/seal/preventExtensions). The
  flag is set by `JSObject::setCachedUsingEpoch` (JSObject.cpp:3252) and
  inherited across class transitions (HiddenClass.cpp:277, 536, 557).
- **The one hole.** Redefining an accessor in place with the same flags
  (`Object.defineProperty(P, "length", {get: g})` on a configurable,
  non-enumerable accessor) does not change the class:
  `updateOwnProperty` (JSObject.cpp:3616) replaces the class only when
  the flags differ (:3638-3644) and otherwise writes the slot
  (`setNamedSlotValueUnsafe`, :3654-3663). No epoch bump. The new
  `PropertyAccessor` is a fresh cell; the old one is not mutated
  (`checkPropertyUpdate`, :3831-3834).
- **No other way to replace an accessor without a class change:** puts
  call setters, write caches cover writable data properties only.

## Design

### Groups and their validity (Task 2)

Five groups, each a set of (holder, name, expected getter) and a set of
(object, name) that must be absent:

| group | receivers (root classes) | getters on | must not own the names |
|---|---|---|---|
| TypedArray | `class<Kind>Array`, 12 kinds | `typedArrayBasePrototype`: `length`, `byteLength`, `byteOffset` | each per-kind prototype; its parent must be `typedArrayBasePrototype` |
| ArrayBuffer | `classJSArrayBuffer` | `arrayBufferPrototype`: `byteLength` | - |
| DataView | `classJSDataView` | `dataViewPrototype`: `byteLength`, `byteOffset` | - |
| Map | `classJSMap` | `mapPrototype`: `size` | - |
| Set | `classJSSet` | `setPrototype`: `size` | - |

A group is *valid* when each holder has an own accessor property of
that name whose getter is a `NativeFunction` with the expected function
pointer, and each "must not own" object lacks the names. Comparing
function pointers needs no rooted originals and catches swapping one
intrinsic getter for another under the wrong name.

State, in `Runtime`, per group `g`:
- `intrinsicGetterValidEpoch_[g]`: the full epoch at which `g` was found
  valid, or 0.
- `intrinsicGetterCheckedEpoch_[g]`: the full epoch at which `g` was
  last checked.

Fast check for group `g`: `validEpoch[g] == getFullParentCacheEpoch()`.
On mismatch: if `checkedEpoch[g] == epoch`, `g` is invalid at this
epoch, decline; else revalidate `g`, set `checkedEpoch[g] = epoch` and
`validEpoch[g] = valid ? epoch : 0`, and use the result. The epoch only
increases (Runtime.h:723), and starts at 1, so 0 never matches.

States of a group: *unknown* (checked != epoch), *valid* (valid ==
epoch), *invalid* (checked == epoch, valid != epoch). Any epoch bump
moves every group to *unknown*. Revalidation is the only transition out
of *unknown*.

Revalidation allocates nothing: own lookups by
`HiddenClass::tryFindPropertyFast` with `findPropertyNoAlloc` as the
fallback, in the shared `HiddenClass::findOwnPropertyNoAlloc` (the JIT's
chain walk uses the same function), under `NoAllocScope`. It is not a
safepoint.

Revalidation is correct only if every change that could make a valid
group invalid bumps the epoch:
- Every holder and every per-kind typed-array prototype is marked
  cached-using-epoch at realm init, after the accessors are installed
  (`setCachedUsingEpoch` allocates a class, so it runs in
  `initGlobalObject` after the constructors, GlobalObject.cpp:771-796).
- Adding, deleting or reconfiguring a property on them, changing their
  parent, freezing: each of these calls `updateClass`, which bumps the
  epoch for a flagged object whether or not the class pointer changes
  (JSObject.h:1460-1471). That matters for dictionary-mode prototypes,
  whose additions, deletions and flag updates keep the same class
  (HiddenClass.cpp:437, :468, :626): the call still happens (through
  `replaceClass`, JSObject.cpp:266-277, and `addOwnPropertyImpl`,
  :3523). `setParent` bumps explicitly before its own `updateClass`
  (JSObject.cpp:366-384), and dictionary parent changes keep the class
  (HiddenClass.cpp:856), so the explicit bump is the one relied on.
- Redefining an accessor in place: **fixed here**. In
  `JSObject::updateOwnProperty`, the in-place accessor write
  (JSObject.cpp:3661-3663) bumps the epoch when the object is
  cached-using-epoch. Only that branch: same-flags data rewrites stay as
  they are (JIT chain entries load data slots live; add caches depend on
  flags and setters, which change the class).

Counterexamples considered:
- Shadowing on the per-kind prototype (`Uint8Array.prototype.length =
  ...` fails, it is an accessor up the chain without a setter; but
  `Object.defineProperty(Uint8Array.prototype, "length", ...)` adds an
  own property): class change on a flagged object, bump, revalidation
  finds the own name, TypedArray group invalid.
- `Object.setPrototypeOf(Uint8Array.prototype, null)`: `setParent`
  bumps; revalidation checks the parent.
- `Object.setPrototypeOf(u8, P)`: the instance's class changes, the
  class compare fails.
- `Object.defineProperty(u8, "length", ...)`: the instance's class
  changes.
- In-place getter redefinition on `typedArrayBasePrototype`: the fix
  above.
- Replacing `Map.prototype.size` with `Set.prototype`'s getter: the
  function pointer differs.
- Deleting the getter: class change, bump, lookup fails.
- A Proxy, host object or lazy object: never one of the root classes.
- Cross-realm: Hermes has one realm per `Runtime`.

### The fast path (Task 2)

`OptValue<HermesValue> tryGetIntrinsicGetter(Runtime &runtime, JSObject
*obj, SymbolID name, IntrinsicGetterHit *hit = nullptr)` (an inline
wrapper in include/hermes/VM/IntrinsicGetters-inline.h that rejects
other cell kinds with one range compare, and the body in
lib/VM/IntrinsicGetters.cpp; `hit` reports the group and kind for the
JIT). It does not allocate and is not a safepoint (revalidation
included), so `obj` is a raw pointer. Steps:
1. Classify by cell kind first: `obj->getKind()` in the typed-array
   range (`CellKind::TypedArrayBaseKind_first.._last`), or
   `JSArrayBufferKind`, `JSDataViewKind`, `JSMapKind`, `JSSetKind`;
   anything else returns false. Then compare `obj`'s class pointer with
   that kind's root class field (for typed arrays a `switch` over the
   kinds generated from TypedArrays.def, each case reading its own
   `runtime.class<Kind>Array` field). Mismatch returns false.
2. Match `name` against the group's names (`Predefined` IDs).
3. Fast check, revalidating if needed.
4. Compute the value as the getter would, without the call. DataView
   with a detached buffer: return false (the slow path throws the same
   TypeError the getter throws today).
5. `++NumGetByIdIntrinsic` (a new `HERMES_SLOW_STATISTIC`).

Callers, each only for an object receiver, after the own-data fast
path and before anything else:
- `doGetByIdSlowPath_RJS`, before the `HERMES_SLOW_DEBUG` accessor
  counting (slowpaths:1563), so `NumGetByIdAccessor` stops counting
  these reads.
- `getByIdWithReceiverCore_RJS` (lib/VM/StaticH.cpp:1127), the
  out-of-line half of `_sh_ljs_get_by_id_rjs_inline`
  (include/hermes/VM/static_h.h:816-842), only when the receiver is
  the source object (that function also serves `super.x` at :1450,
  where the getter would run on a different receiver).

The JIT's miss helper `_jit_get_by_id` forwards to
`_sh_ljs_get_by_id_rjs` (JitHandlers.cpp:1070), and demoted sites call
it directly, so JIT code gets the out-of-line path with no JIT change.

### String `length` (Task 2)

- Interpreter: in `GET_BY_ID_IMPL`, before the out-of-line call, a
  string receiver reading `length` returns the length. Only in the
  three `GetById` expansions (`tryProp` false); the two `TryGetById`
  expansions never see strings (assert at slowpaths:1513).
- Native: `generateLoadPropertyInst` (lib/BCGen/SH/SH.cpp:1511) knows
  the name (`LiteralString`). At sites named `length`, unless `smallC`,
  it emits a string test and a length load before
  `_sh_ljs_get_by_id_rjs_inline`. static_h.h has no string-length
  accessor today; add an inline `_sh_ljs_string_length` reading
  `lengthAndFlags_` through a mirror in include/hermes/VM/sh_mirror.h
  and masking off the uniqued and hash flag bits (bits 31 and 30,
  StringPrimitive.h:37; `getStringLength` masks the same way, :255).
  The runtime `static_assert`s both the offset and the mask against
  `StringPrimitive`'s own.
- Measure-or-drop: each half stays only if `string-length.js` (roadmap
  Task 0) shows a saving of at least 30 instructions per read in its
  mode (interpreter, native). A half that fails is removed before the
  commit and the numbers recorded in dz 01a26bb9-48d9.

### JIT tier (Task 3)

State, following the string tier's split between what was observed and
what was prepared (`sawString`, `stringTier`, `stringProtoId`,
include/hermes/VM/JIT/JitFunctionData.h:315-326; the new fields go after
`stringProtoCount`, before `helper`):
- observed: `uint8_t taSeen`: 0 none, kind index + 1 for one typed-array
  kind, 255 for several. Today the JIT miss helper forwards to
  `_sh_ljs_get_by_id_rjs` (JitHandlers.cpp:1063), whose hook passes no
  hit, so the helper cannot learn what served the read. Change:
  `_jit_get_by_id` itself calls `tryGetIntrinsicGetter(runtime, obj,
  name, &hit)` for an object source before forwarding (after the
  chain-refresh step); on a hit it records the observation (when the
  body is current and the site is recording: `seen` and `changed` as
  `recordByIdObservation` sets them, JitHandlers.cpp:820-866, and
  `taSeen` for the TypedArray group), counts the decline and runs
  `considerRecompile` as the forwarding path does, and returns the
  value. This is equivalent to forwarding (a root-class instance can
  hit neither cache compare nor own lookup), counts
  `NumGetByIdIntrinsic` once, and allocates nothing. Carried across
  recompiles like `sawString`; it only moves 0 → kind → 255.
- prepared: `uint8_t taTier` (0 or the kind index + 1 emitted),
  `uint16_t taClassId` (the root class's lazy JIT ID) and `uint8_t
  taFailed` (the kind whose preparation got a 0 ID). Unlike
  `stringTier`, the carry-forward in the `Compiler` constructor
  (JitCompiler.cpp:148-160) does **not** reset `taTier`: the 255 rule
  below reads the previous body's tier. Each compile's preparation
  overwrites all three.
- Progress (what lets a recompile happen: a `byIdIntrinsicCanProgress`
  next to `byIdStringCanProgress`, JitHandlers.cpp:795, called from
  `byIdSiteCanProgress`, JitCompiler.cpp:321-326, which feeds both the
  demotion pass and recompile progress, :460-461, :513-518): `taSeen`
  is a single kind, `taTier != taSeen`, and `taFailed != taSeen`, as
  chain preparation marks entries with a 0 ID `unemittable`
  (JitHandlers.cpp:656-657). So a failed preparation is not progress, and
  the site does not recompile over and over. A site at 255 makes no
  further progress.
- Which kind a compile emits: `taSeen` if it is a single kind; else, at
  255, the kind in `taTier` (if any), so a tier emitted before the site
  saw a second kind is re-emitted when another site's progress
  recompiles the function (recompilation rebuilds every site's emitted
  state, JitCompiler.cpp:124-162); a site at 255 that never had a tier
  gets none. Only recording `getById` sites get the tier (not
  `tryGetById` or `getByIdWithReceiver`).
- Lazy ID: preparation (a GC point, before any code is emitted, like
  `prepareByIdString`) calls `initHCLazyIDMayAlloc` on the root class.
  IDs start at 0 meaning unassigned (HiddenClass.h:391) and assignment
  returns 0 on exhaustion (x86-64 JitEmitter.cpp:703, arm64 :678); a 0
  ID means no tier, as the chain tiers reject 0
  (JitHandlers.cpp:656-657). Exhaustion can be forced with
  `-Xjit-hc-id-limit=0` (test/jit/getbyid-string-hcid.js). Without
  that rule an unassigned root ID of 0
  would match every other class whose ID is also 0.

Emission, both backends (`GetByIdImpl::emitFastPath`, x86-64
lib/VM/JIT/x86-64/JitEmitter-property.cpp:919-1098, arm64
lib/VM/JIT/arm64/JitEmitter-property.cpp:1030-1201), when the rule above
selects a kind and the name is `length`, `byteLength` or `byteOffset`,
after the object check and the class load (x86-64 :990-995, arm64
:1101-1106), before the poly-chain preparation (x86-64 :998, arm64
:1110):
1. Compare the class's lazy JIT ID with the non-zero `taClassId` (as
   chain entries compare IDs, x86-64 :1230-1268, arm64 :1332-1370).
   Mismatch: fall through to the existing tiers with `temp1` (the
   object) and `temp2` (its compressed class) unchanged; the tier
   writes only temps 3-4, the vector temp (reserved when the tier or
   the string Length tier is planned, x86-64 :952, arm64 :1063; one temp
   shared) and, on success only, the result register, which may alias
   the source or a temp (`a = a.length`).
2. Compare `runtime.intrinsicGetterValidEpoch_[TypedArray]` with
   `runtime.parentCacheEpoch_`. Mismatch: also fall through to the
   existing tiers (temp1/temp2 intact); a final miss reaches the helper,
   which revalidates.
3. Load `buffer_` (a compressed pointer under HV32 compressed
   pointers: decode it with the emitter's existing pointer decode, as
   the typed-array GetByVal tier does, x86-64 :1812-1820, arm64
   :1974-1978), then its
   `data_`. Null: the result is 0 for all three names (detached, or a
   zero-size buffer where `length_` is 0).
4. Else `length_`; `byteLength` multiplies by the kind's byte width (a
   compile-time constant); `byteOffset` is `length_ == 0 ? 0 : offset_`.
5. Convert the unsigned integer to a double in the vector temp, box it
   into the result register (a number is its double bits in every heap
   mode's registers), `emitIncrementCounter(NumByIdIntrinsicHits)` (a
   new entry in `JIT_COUNTERS`, include/hermes/VM/JIT/JitCounters.h),
   jump to `contLab`.

`RuntimeOffsets` (lib/VM/JIT/RuntimeOffsets.h:409-423) already has the
typed-array and buffer offsets; it gains the offset of
`intrinsicGetterValidEpoch_[TypedArray]` (next to
`runtimeParentCacheEpoch`, :505; on arm64 a `static_assert` that it is a
multiple of 8 below `kMaxInlineBaseOffset`, as at arm64
JitEmitter-property.cpp:816-824).
No native part: native code has no per-site profile; it uses the
out-of-line path.

## Safepoints and exceptions

`tryGetIntrinsicGetter` is not a safepoint and cannot throw; it returns
false where the getter would throw. The `GET_BY_ID_IMPL` string check
does not allocate. The JIT tier calls nothing. So no handle or
`LocalsRAII` is live across a new call, and nothing here can longjmp.

## Tests

- Isolation: one mutation per run. Each mutation case is its own small
  test file (`test/hermes/intrinsic-getters/*.js`), so an earlier case's
  invalid group cannot turn a later case into a test of the fallback.
  Each file first reads in a loop with the group valid (a `-stats` RUN
  line under `slow_debug` proves those reads were fast hits by the
  `NumGetByIdIntrinsic` count), then mutates, then reads again. Every
  file also runs under `%shermes -exec` and, for Task 3, under
  `-Xjit=force` in `test/jit/`. JIT cases use one kind per read site
  unless they test the several-kinds state. A JIT case that tests an
  emitted guard proves the tier ran before the mutation: it reads in
  separate calls made after the recompile that emits the tier (a
  recompiled body only runs from the next call, JitCompiler.cpp:672; the
  form of test/jit/getbyid-string-length.js:15), and a
  `-Xjit-emit-counters` RUN line checks `NumByIdIntrinsicHits` for those
  calls before the mutating call.
- Cases:
  - plain reads of every (group, name), including a view at an offset,
    a zero-length view, a zero-size buffer, `Float16Array` and the
    BigInt kinds;
  - `setPrototypeOf(u8, {get length() { return 99; }})` → 99;
  - in-place redefinition of `%TypedArray%.prototype.length` with a
    getter returning 42 → 42 (**fails without the `updateOwnProperty`
    fix**);
  - `Object.defineProperty(Uint8Array.prototype, "length", {get: () =>
    7})` → 7 for `Uint8Array`, unchanged for `Int8Array`;
  - `setPrototypeOf(Uint8Array.prototype, null)` → `undefined`;
  - deleting `Map.prototype.size` → `undefined`;
  - `Map.prototype.size`'s getter installed on `Set.prototype` as
    `size` → TypeError, as today;
  - detached buffers (`HermesInternal.detachArrayBuffer` under
    `-Xhermes-internal-test-methods`; shermes:
    `-Wx,-Xhermes-internal-test-methods`): typed array 0, ArrayBuffer
    0, DataView TypeError;
  - an own `length` on an instance; a subclass instance;
  - `({__proto__: new Uint8Array(3), f() { return super.length; }}).f()`
    throws TypeError (the getter runs on the receiver; the native hook
    requires receiver == source);
  - recovery: delete `%TypedArray%.prototype.length`, read (undefined),
    re-add the original descriptor, read again: values correct and the
    count shows fast hits resumed;
  - `Object.freeze` and `Object.seal` of each prototype: values
    unchanged, fast hits resume after revalidation;
  - every per-kind prototype (12 kinds, Float16 and BigInt included)
    gets an own `length` in turn, each in its own run;
  - prototypes forced into dictionary mode (many adds and deletes)
    before the mutation, for the in-place-class paths;
  - JIT only: a site fed typed arrays and plain objects (`{length: 5}`
    and `{}`), a result register equal to the source (`a = a.length`),
    a site fed two kinds (the 255 state); a site that emitted kind A,
    then saw kind B, then had its function recompiled by another site's
    progress, still hits for A; with lazy IDs exhausted, a typed-array
    site recompiles at most once for the tier (`NumRecompiles`); and the
    same files under
    HV32 compressed pointers and boxed doubles (the Global Constraints'
    builds).
- Counter, `REQUIRES: slow_debug`: `-stats` shows
  `NumGetByIdIntrinsic` equal to the number of fast reads (derived in
  writing) and `NumGetByIdAccessor` below the loop count. Fails before
  the change (no such statistic; accessor count is the loop count).
- JIT counter (Task 3), `REQUIRES: jit`, both backends: `-Xjit=force
  -Xjit-emit-counters` with the flags of
  test/jit/getbyid-string-length.js:11; `NumByIdIntrinsicHits: <n>`.
- String length (if kept): the existing suite; a shermes FileCheck test
  that `length` sites emit the string test and other names do not.
- Mutations (step E): drop the epoch compare; drop the
  `updateOwnProperty` bump; skip marking one per-kind prototype; compare
  only the group, not the name; the JIT's null-`data_` check; the JIT's
  zero-ID rule (with IDs exhausted by a unit test hook, or by
  `initHCLazyIDMayAlloc` forced to return 0); the native hook's
  receiver == source requirement; the string mask; each must fail one
  of the above.

## Measurement

Gate (roadmap Task 0 micros): `getter-ta-length`, `getter-ta-bytes`,
`j7-ta-sum`, `getter-arraybuffer`, `getter-dataview`,
`getter-map-size`, `getter-set-size`, `string-length`, in the
interpreter, the JIT and native code; Octane and the React benchmarks
within spread.
