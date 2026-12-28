# VM: a sparse mode for ArrayImpl

This describes a design against fbsource master `5d302eccaadf`, the last of the
six commits that fix the prerequisite and the shared bugs that the first
version of this design found (D140574339, D140574546, D140576277, D140576459,
D140577614, D140577721). The design is implemented, and the text names what the
code has now; but every `file:line` below is relative to `xplat/static_h` at
`5d302eccaadf`, before the change, except where a sentence says otherwise.
"History" at the end lists the review rounds.

## Problem

`ArrayImpl` (the base of `JSArray` and `Arguments`) has exactly one
representation for its elements: a dense range
`[beginIndex_, beginIndex_ + elemCount_)` in an `ArrayStorageSmall`
(`include/hermes/VM/JSArray.h:29-34`). An element that does not fit that
representation is stored as a named property whose name is the decimal
string of the index (an "index-like" property):

- A write more than `1 << 20` slots away from the current range
  (`lib/VM/JSArray.cpp:253`, `:266-291`) converts the index to a
  SymbolID and calls `JSObject::defineNewOwnProperty`.
- A new element whose attributes are not enumerable + writable +
  configurable data (`canNewPropertyBeIndexed`,
  `lib/VM/JSObject.cpp:924-929`) is added as a named property
  (`lib/VM/JSObject.cpp:2787-2823`).
- An existing element whose attributes change is cleared from indexed
  storage and re-added as a named property
  (`lib/VM/JSObject.cpp:2712-2748`).

The costs:

1. **A permanent slow path.** Adding a named property with an index-like
   name ORs `hasIndexLikeProperties` into the hidden class
   (`include/hermes/VM/HiddenClass.h:955-962`, called with
   `isIndexLike` from `lib/VM/HiddenClass.cpp:469-472`, `:534-537`,
   `:555-557`, `:750-752`). Nothing clears it. That turns off
   `hasFastIndexProperties()` (`include/hermes/VM/JSObject.h:467-470`)
   for that array forever, and with it the JIT's inline element store
   (`lib/VM/JIT/x86-64/JitEmitter-property.cpp:118-129`, mask in
   `lib/VM/JIT/RuntimeOffsets.h:393-404`), the Static Hermes put fast
   paths (`lib/VM/StaticH.cpp:963`, `:1045`), the generic numeric fast
   paths (`lib/VM/JSObject.cpp:1455-1465`, `:1994-2013`, `:2403-2413`)
   and every array builtin fast path (`arrayFastPathCheck`,
   `lib/VM/JSLib/Array.cpp:584-590`).
2. **String conversion per access.** A lookup of such an element with a
   numeric key converts the index to a string and interns it
   (`lib/VM/JSObject.cpp:1023-1027`, after the fast path at `:956-989`
   declines). (A key that is already a uniqued string can take the
   own-named shortcut at `lib/VM/JSObject.cpp:1439-1452`.)
3. **Shadowing logic.** Code that handles index keys on objects with
   indexed storage must also look at named properties:
   `lib/VM/JSObject.cpp:2650-2667` (define), `lib/VM/JSArray.cpp:876-922`
   (`setLength` walks every named property), `lib/VM/JSObject.cpp:812-870`
   (`getOwnPropertyKeys` sorts and merges index-like names), and
   `appendOwnIndexKeysFromNames` (`lib/VM/JSLib/Array.cpp:1907-1908`).

The first version of this design listed a fourth cost, a spec bug:
redefining an element of a sealed array as non-writable threw, because the
conversion deleted the element first and a sealed array refuses deletion.
Master fixed it separately (23b4ba37aeda,
`test/hermes/sealed-array-redefine.js`): for an `ArrayImpl` the conversion clears the element with
`ArrayImpl::clearElementIgnoringSeal` (`lib/VM/JSObject.cpp:2722-2725`,
`include/hermes/VM/JSArray.h:127-132`, `lib/VM/JSArray.cpp:350-360`), a
helper that exists only for it. This design removes that conversion for
`ArrayImpl` ("Define"), and the helper with it.

## Goal

`ArrayImpl` never owns an index-like named property. When an element
does not fit the dense representation, the array switches, once and
for good, to a sparse representation: a hash map from an index to its
attributes and value, in a new GC cell kind, `SparseArrayStorage`. The dense
representation and every dense fast path keep their current code and cost.

Not in scope:

- **When to switch.** The switch happens at exactly today's triggers
  (the three bullets above). Replacing the fixed `1 << 20` gap with a
  density rule is a separate change that needs measurements
  (dz 01a2917d-97c9).
- **Switching back.** Sparse is one-way, like `hasIndexLikeProperties`
  today (dz 01a2917d-9aeb).
- **Other indexed kinds.** String objects and typed arrays keep the
  named fallback for a new element with other attributes; the shadowing
  logic in `JSObject` stays for them and for plain objects (dz
  01a2917d-9e17). Only the conversion of an element that exists to a named
  property goes away for every kind ("Define").
- **Native named access to elements of a prototype.** The native APIs
  that take a property name (JSI `PropNameID`, Node-API named properties,
  the Hermes ABI) reach elements only through an object that has indexed
  storage itself ("Prerequisites"). Through an object without indexed
  storage they do a named lookup, which does not see the elements of
  arrays on its prototype chain. That is the case today for dense
  elements; it becomes the case for the elements that today are named
  properties (far elements and elements with other attributes): through
  `Object.create(array)`, a get no longer calls the getter of such an
  element, and a set creates an own property and does not call the setter.
  Seeing them would cost an index test on every native named access of an
  ordinary object, which the "Performance" rule forbids. **The owner accepts
  this limitation** (2026-12-26), although such elements are reached today and
  the lost setter call is silent: a native access by an index name through an
  object that inherits from an array should be very rare, and it does not find
  dense elements today. The issue stays open (dz 01a29ff9-55c4). JS code, and
  JSI with a `String` as the key, find all elements.
  A `Proxy` that the native code accesses had the same limitation for the
  elements of its target, but that is fixed ("Prerequisites"). A `Proxy`
  further up a prototype chain still has it, as in
  `Object.create(new Proxy(array, {}))`.
- **Bugs shared by both representations.** The three that the first
  version found are fixed in the base: `length` definitions follow
  ArraySetLength (dz 01a2917d-4839 and -4b76; D140577614,
  `JSObject::arraySetLength`, `lib/VM/JSObject.cpp:3894-3953`, and
  `JSArray::setLength(Handle<>)`, `lib/VM/JSArray.cpp:757-822`), and
  `JSON.stringify` re-checks its array fast path after user code (dz
  01a2917d-4f75; D140577721, `lib/VM/JSLib/RuntimeJSONStringify.cpp:695-850`).

## Prerequisites

**Symbols are not array indices.** Done in the base (D140574339, dz
01a29180-1011):
`IdentifierTable::symbolToArrayIndex` returns `None` for a SymbolID that is
not uniqued (`lib/VM/IdentifierTable.cpp:137-157`), so a true symbol
described `"5"` is not the array index 5. `HiddenClass::addProperty` uses it
to set `hasIndexLikeProperties` (`lib/VM/HiddenClass.cpp:469-472`,
`:534-537`, `:555-557`, `:750-752`), so without it `a[Symbol("0")] = 1`
would violate INV-3. `test/hermes/symbol-index-like-description.js` and
`ArrayTest.SymbolKeyIsNotIndexLike`
(`unittests/VMRuntime/ArrayTest.cpp:192-235`) cover it.

**Native named access with an index name.** Lands first as its own change,
because both bugs exist today for dense elements. The native entry points
send an index name on an object with indexed storage to the computed path
for get and put (`JSObject::getNamedOrIndexed`, `putNamedOrIndexed`,
`lib/VM/JSObject.cpp:1411-1431`, `:1901-1924`), but not for has and
delete:

- `hasNamedOrIndexed` (`lib/VM/JSObject.cpp:1550-1568`) answers from the
  object's own indexed storage and, for a fast array, returns `false` on a
  miss without looking at the prototype chain, so a hole whose index
  `Array.prototype` has reads as absent. It still returns `true` straight
  from `haveOwnIndexed` for an own element, with the instructions of today.
  After a miss in an array, an out-of-line function looks at the elements of
  the prototypes, for as long as they are arrays too, because only an element of
  an array can have the name (INV-3). Then it calls `hasComputed` with the index
  as a number, so native `has` agrees with `in`. For a typed array without the
  index, both are `false`, whatever its prototypes have (ES2026;
  D139984452 corrected `hasComputed`). But a canonical numeric name that is not
  an array index, such as `"-0"` or `"1.5"`, is looked up as a named property, as
  today, so for native `has` a prototype of a typed array can still have it (dz
  01a2a363).
  Callers: JSI `hasProperty(PropNameID)` (`API/hermes/hermes.cpp:2972`),
  `napi_has_named_property` (`API/napi/hermes_napi_object.cpp:246`) and
  the ABI (`API/hermes_abi/hermes_vtable.cpp:554`).
- JSI `deleteProperty(PropNameID)` (`API/hermes/hermes.cpp:3039-3049`)
  calls `deleteNamed`, which never reaches elements (dz 01a29aba-ea4d). A
  new `JSObject::deleteNamedOrIndexed`, shaped like the other three, sends
  an index name on an object with indexed storage to `deleteComputed`.
  (`napi_delete_property` already uses `deleteComputed`, and the ABI has
  no named delete.)

A name that is not an index, and every object without indexed storage, keep
today's path: `symbolToArrayIndex` runs only after the class's
`indexedStorage` test, as in get and put. Without this change, the sparse
mode would break both operations for the elements that today are named
properties.

**Native named access through a `Proxy`.** Its own change too. A `Proxy` has
no indexed storage, so the native entry points called its named operations, and
without a trap those call the named operations of the target
(`lib/VM/JSProxy.cpp:915`, `:1053`, `:1199`, `:1342`), which do not see
elements. `getNamedOrIndexed`, `hasNamedOrIndexed`, `putNamedOrIndexed` and
`deleteNamedOrIndexed` now use the computed operation for an index name on a
`Proxy` too, and those of `JSProxy` pass the index on. One mask tests for
`indexedStorage` and `proxyObject` (`JSObject::hasIndexedStorageOrIsProxy`), so
other objects pay for one test, as before. Only native code calls the four
functions. A test in `JSProxy` would also reach a `Proxy` further up a
prototype chain, but JS code that accesses a `Proxy` by name would pay for it.

## Representation

### SparseArrayStorage

A new variable-size cell, `CellKind::SparseArrayStorageKind`, declared
after `ArrayStorageSmall` in `include/hermes/VM/CellKinds.def:65-66`.
Every normal non-object kind must precede the object range (the
`static_assert`s on `AllCellsKind_last` and `SharedCellKind_first` in
`include/hermes/VM/CellKind.h`), so the later kinds move up by one. For two
groups of kinds that is not good enough, because the code that clang generates
for a range test depends on the number that the range begins with. This was
observed in Release builds with clang 21 for x86-64; it is not documented
behavior. If a range of two or four kinds begins with a multiple of its size,
the test takes one more instruction when the kind is still needed after it.

- **`ArrayImpl`.** The kinds from `Arguments` (29) and `JSArray` (30) to
  `FastArray`, which include the typed arrays, keep their numbers, because
  `JSCallSite`, which is in no range other than `Object` and `AllCells`, moves
  from just before `Arguments` to just after `FastArray`. Otherwise each test
  for `ArrayImpl` before an element is read would take one more instruction.
  Two such tests are in `Interpreter::interpretFunction`, and one each in
  `_sh_ljs_get_by_index_rjs` and `_sh_ljs_get_by_val_with_receiver_rjs`. The
  move also leaves the kind numbers in 15 JIT lit tests as they are.
- **The callables.** They must be the last kinds, so moving another kind cannot
  compensate. Three placeholder kinds before `BoundFunction`, which no cell
  ever has, move them up by four from the base instead of by one, so that each
  of their ranges begins with the same number modulo 4 as at the base. Moved up
  by one, the pair `JSClass`, `JSFunction` begins with an even number, and a
  call from Static Hermes code to a builtin, a bound function or an interpreted
  function takes one more instruction (`sp_call_builtin` +0.46%,
  `sp_call_bound` +0.29%). With a single placeholder, `NativeFunction` to
  `JSCallableProxy`, four kinds, begins with a multiple of four, and
  `isConstructor` takes one more. With three, the new numbers make no function
  longer than at the base, except two that run at startup ("Performance"). The
  static initializer of `Metadata.cpp` and the allocation of the test-only
  `LargeDummyObject` also differ on some targets, but they are shorter. All
  other functions differ only in constants. That was compared for x86-64 and
  arm64, with 64-bit and 32-bit heap values. On arm64 with 32-bit heap values,
  Android's default, the counts sometimes favor the other alignment; the
  placeholders restore the base layout, modulo 4, on every target.

`DecoratedObject`, also a pair, moves from 25 to 26, an even number. That has no
measured cost: Release builds never test for that range, because only `vmcast`
uses it. `WeakMapImplBase` begins with 50, as at the base.

`static_assert`s in `include/hermes/VM/CellKind.h` pin the sizes and the first
numbers of these ranges, except the two in the last paragraph. The comments on
`JSCallSite` and on the placeholders in `include/hermes/VM/CellKinds.def` have
the rules for a change of the kinds.

`HermesValueTraits.h` declares the cell a GC object (`HERMES_VM_GCOBJECT`), as
for every cell used in a `Handle`.

```cpp
/// The elements of an ArrayImpl in sparse mode: a hash map from the index of an
/// element, its key, to its attributes and value.
class SparseArrayStorage final : public VariableSizeRuntimeCell {
  /// Number of entries, deleted ones included. The GC scans values()[0, size_).
  AtomicIfConcurrentGC<uint32_t> size_{0};
  /// Number of entries that are not deleted.
  uint32_t numElements_{0};
  /// Number of entries the cell has room for.
  const uint32_t capacity_;
  /// Number of slots in the hash table, a power of two, minus one.
  const uint32_t tableMask_;
  /// The key of the entry at 0, if there is one.
  uint32_t firstKey_{0};
  /// keys[i] == firstKey_ + i for i < numConsecutive_. These entries are not in
  /// the hash table.
  uint32_t numConsecutive_{0};
  /// keys[0, numAscending_) is strictly increasing.
  uint32_t numAscending_{0};
  /// What the other entries have cost truncate() since it last sorted them.
  uint64_t truncateWork_{0};
  // Trailing, in this order:
  //   GCSmallHermesValueInLargeObj values[capacity_];
  //   uint32_t keys[capacity_];   // all different over [0, size_)
  //   uint32_t table[tableMask_ + 1]; // position of another entry, or kNoEntry
  //   SparseEntryFlags entryFlags[capacity_];  // one byte each
};
```

This is the layout of `DictPropertyMap`
(`include/hermes/VM/DictPropertyMap.h:21-85`), which holds the named properties
of an object in dictionary mode: entries in the order in which they were added,
and an open-addressing table that maps a key to the position of its entry.

- **Consecutive entries.** The first entries, as long as each key is the one
  before it plus one, are not in the table: the position of such an entry is its
  key minus the first key. All elements of an array that converted without holes
  are like that. So the conversion of such an array computes no hash, and a read
  of one of its elements needs none.
- **Deleted entries.** Deleting an element sets a fifth bit in its
  `SparseEntryFlags`, `deleted`, clears the other four, and stores the empty
  value. The entry keeps its key, its position and its slot in the table, so a
  search never has to step over a freed slot, it ends at the first slot that has
  no entry, there is at most one entry for a key, and adding the element again
  reuses its entry.
- **The end.** The deleted entries after the last element do go away. The slots
  were taken in the order of the positions, so no search steps over the slot of
  the last entry to find another one. It can be freed, and then that of the
  entry before it. So the last entry is never a deleted one, and an array that
  is used like a stack, or that gets a far element and loses it again, needs no
  growth.
- **The table** has at least 1.5 slots for each entry of the capacity: the
  smallest power of two for which that holds. That leaves at least one slot
  free, also for the capacities 0 (one slot) and 1 (two), so every search ends.
  The constructor sets every slot to `kNoEntry`, `0xFFFFFFFF`. The first slot
  for a key is a hash of it, the finalizer of MurmurHash3, modulo the size of the
  table; the next ones follow in order (linear probing). The hash must mix all
  bits: the keys of an array often have a fixed distance from each other, and
  with a multiplication alone some distances fill a run of neighboring slots.
- **One cell, not two.** The table could be a cell of its own, or memory outside
  of the GC heap as for `Map` (`include/hermes/VM/OrderedHashMap.h:279`). In one
  cell, converting and growing make one allocation of storage, so a failure
  leaves the array as it was; the table needs no finalizer and no accounting;
  and a lookup reads one object. The price is that the table takes part of the
  largest size that a cell can have.

- **Why parallel arrays.** The GC scans a cell through metadata:
  `addArray(name, start, &lengthField, stride)`
  (`lib/VM/ArrayStorage.cpp:45-50` is the `ArrayStorageSmall` case).
  `values` sits at a fixed offset, so its metadata is
  `mb.addArray("values", self->values(), &self->size_,
  sizeof(GCSmallHermesValue))`. The keys, the table and the flags are plain
  integers the GC never reads. An index cannot live in a value slot: in
  compressed (HV32) builds a `SmallHermesValue` carries 29 payload bits
  (`include/hermes/VM/SmallHermesValue.h:258-261`), and a double is
  stored inline only if it fits them
  (`include/hermes/VM/SmallHermesValue.h:339-353`), so indices from about
  2^18 up would allocate a `BoxedDouble`.
- **Size per entry of the capacity:** 4 + 4 + 1 = 9 bytes in HV32 builds,
  8 + 4 + 1 = 13 in HV64 builds, and 6 to 12 bytes for the table, plus alignment
  of the whole cell.
- **Large cells.** `allowLargeAlloc = true`, as for `ArrayStorageBase`
  (`lib/VM/ArrayStorage.cpp:22`); hence the `InLargeObj` value type,
  which `ArrayStorageBase` also uses
  (`include/hermes/VM/ArrayStorage.h:27-30`).
- **Capacity limit and failure.** `maxCapacity` is the largest capacity
  whose `heapAlignSize(allocationSize(capacity))` fits in `uint32_t`, the
  size type of `makeAVariable` (`include/hermes/VM/GCBase-inline.h:43-60`),
  computed with 64-bit arithmetic: about 178 million entries in HV64 builds and
  238 million in HV32 builds. `create(runtime, capacity)` rejects a
  larger request with `throwAllocationFailure`, as
  `ArrayStorageBase::checkedAllocationSize` does
  (`include/hermes/VM/ArrayStorage.h:88-95`), and allocates with
  `CanBeLarge::Yes, MayFail::Yes`, raising the same error when the GC
  returns null, as `ArrayStorageBase::create` does
  (`include/hermes/VM/ArrayStorage.h:97-109`). Hades returns null for a
  jumbo allocation it cannot place (`lib/VM/gcs/HadesGC.cpp:2574-2597`),
  so a reservation can fail recoverably well below `maxCapacity`.
- **SparseEntryFlags** (one byte): `enumerable`, `writable`, `configurable`,
  `accessor`, the four bits of `PropertyFlags` that an element can have
  (`include/hermes/VM/PropertyDescriptor.h:32-38`), and `deleted`. An accessor
  entry's value is its `PropertyAccessor` cell, as for a named accessor.

An *entry* is a position in the parallel arrays, and may be deleted. An
*element* is an entry that is not. The methods that take or return a position
address an entry by it. The position of an element stays valid until `truncate`
or until the storage is replaced.

### Operations

**Lookup** (`find(key)`, which returns the position of an element or none, and
`getData(key)`, which returns the value of a data element or `empty`). If
`key - firstKey_` is less than `numConsecutive_`, that is the position of the
entry. Otherwise the table is searched. An entry that is found may be deleted, and
then there is no such element.

**Insert** (`ArrayImpl::insertSparseEntry(Handle<ArrayImpl> self, Runtime &,
index, SparseEntryFlags, Handle<> value)`, which calls
`SparseArrayStorage::insertWithinCapacity(key, SparseEntryFlags,
SmallHermesValue, GC &)` for step 3). There must be no element with the key:

1. Reserve (below).
2. Encode the value with `SmallHermesValue::encodeHermesValue`. In HV32
   (and Handle-SAN) builds this may allocate a `BoxedDouble`
   (`include/hermes/VM/SmallHermesValue-inline.h:131-140`), so it runs
   before any `NoAllocScope`, as `lib/VM/JSArray.cpp:234-237` does.
   From here nothing allocates until the store.
3. In a `NoAllocScope`, re-read the storage from the array, and increment
   `numElements_`. If there is a deleted entry with the key, `set` its value
   (overwrite barrier) and its flags. Otherwise append: constructor write into
   slot `size_`, write the key and the flags, increment `numConsecutive_` if all
   entries are consecutive and this one is too, or else store the position in the
   first free slot of the table for this key, increment `numAscending_` if all
   keys ascend and this one does too, then release-store `size_ + 1`. One search
   (`findSlot`) finds the slot of the entry with the key, or that free slot.

No element moves within a cell, except in `truncate`.

**Erase** (`erase(pos, GC &)`): `setNonPtr` the empty value (snapshot barrier),
set the flags to `deleted`, decrement `numElements_`. Then `dropDeletedAtEnd`:
while the last entry is deleted, free its slot in the table, unless it is a
consecutive one, and decrement `size_`. If no element is left, it is faster to clear
the whole table. No allocation, and no other element moves.
Each entry goes away once, so this takes amortized constant time. A smaller
`size_` needs no other write barrier, as in `ArrayStorageBase::resizeWithinCapacity`:
the values are empty by then.

**Truncate** (`truncate(MutableHandle<SparseArrayStorage> &, Runtime &,
Handle<ArrayImpl> owner, newLength, currentLength, sealed)`), for a smaller
`length`: delete the elements from the last one down to `newLength`, or until one
that is not configurable. The time must not depend on the number of elements that
stay, because the dense storage and today's named properties do not depend on the
elements of the dense chunk either: a loop that adds a far element and cuts it off
again would otherwise take quadratic time.

1. Mark the elements as deleted. If there are entries that are not among the
   ascending ones, and at least four times as many as the indices that go away,
   look up each index. Otherwise find the greatest key among those entries that
   has to stay, delete the ascending entries from the last one down, until one
   that has to stay, and then those in no order that come after it.
2. If at most an eighth of the capacity is still in use, replace the storage with
   one that has twice as many entries as there are elements, as growth does. The
   entries that went away pay for that. A capacity up to 16 stays. If the GC has
   no room for the new cell, which must not make the assignment fail, the old one
   stays.
3. Otherwise, if there are entries that are not among the ascending ones, and they
   have cost more than 16 steps for each entry of the storage, in all calls since
   the last time (`truncateWork_`), take out all elements, and add them again in
   ascending order. It takes about that long to sort them, so the sort at most
   doubles the time, a loop that cuts off elements does not go over the same entries
   for ever, and a program that only shortens an array a few times does not pay for
   a sort. The ascending ones are merged with the others and not sorted again.
4. Otherwise, if at least as many entries at the end of the ascending ones are
   deleted as there are entries after them, take the latter out, drop the deleted
   ones, and add the others again. The entries that go away pay for that. If there
   are fewer, they stay, and the next call goes over them again, which takes no more
   time than the entries after them do.
5. Otherwise `dropDeletedAtEnd`.

So no program takes quadratic time. The worst that one can do is to add about
`sqrt(n)` elements in no order after each sort: `n` operations then take
`n * sqrt(n)` steps. The two worst programs that the reviews found take up to 2.1
times the instructions of today with 65536 elements, and one of them 1.4 times with
262144. Cutting elements off arrays that were filled in random or in descending
order takes fewer instructions than today.

Steps 3 and 4 are the only place where elements move within a cell.

**Growth** (`grow(MutableHandle<SparseArrayStorage> &, Runtime &,
Handle<ArrayImpl> owner)`), when `size_ == capacity_`. The new storage has only
the elements, so this also removes the other deleted entries:

1. Allocate a cell whose capacity is the largest of `2 * numElements_`,
   `numElements_ + 1` and `kMinGrownCapacity`, which is 4. The first one is
   `2 * (maxCapacity / 2)` if `numElements_` is more than half of
   `maxCapacity`. With `maxCapacity` elements the second one is too large, and
   `create` throws. So the capacity doubles if no entry is deleted, stays the
   same if half of them are, and shrinks if more are. At least as many entries as
   there are elements can then be added before the next growth, so the expected
   cost of an insert is amortized O(1), except close to `maxCapacity`. (Expected,
   because keys that hash to neighboring slots make a search longer.) Only growth
   has the minimum of 4: `create` makes a storage with exactly the capacity that
   it is asked for, which for a conversion is the number of elements plus the new
   one. **Safepoint.**
2. In one `NoAllocScope`: append every element to the new cell, in the order of
   the positions (`initCopyOf`; constructor barriers). Then set the caller's
   handle to the new cell, and store it into `owner->indexedStorage_` with the
   barriered setter. From the next safepoint on, the new cell is rooted (handle
   and owner field) and its elements are scannable. Positions from before are
   invalid.

**Reserve** (`reserve`, with the parameters of `grow` and the key): grow if
`size_ == capacity_`, unless there is an entry with the key. A deleted one is
used again, so adding a deleted element again needs no memory and cannot fail,
except for boxing its value. The element stores use `reserve`, through
`ArrayImpl::reserveSparseEntry`, so that every fallible allocation happens before
observable state changes ("Commit order").

Nothing else makes the storage smaller. A sparse array from which most elements
are deleted, but not the last ones, keeps its capacity, and the time to list its
keys stays proportional to the number of its entries, until an insert replaces the
storage. Today's code is the same there: a dense array keeps its storage, and lists
the holes, and the property map of deleted named properties does not shrink.

### The indexedStorage_ field

`ArrayImpl::indexedStorage_` is a `GCPointer<StorageType>`
(`include/hermes/VM/JSArray.h:34`). It becomes `GCPointer<GCCell>`, which
holds either an `ArrayStorageSmall` (dense) or a `SparseArrayStorage`
(sparse). `GCPointer<T>::get` calls `vmcast_or_null<T>`
(`include/hermes/VM/GCPointer.h:79-84`), which is `llvh::cast_or_null`
in debug builds and a `static_cast` in release
(`include/hermes/VM/Casting.h:47-56`); a same-type `llvh` cast needs no
`classof`, so `GCCell` needs no change. The field's offset does not
change, so `RuntimeOffsets::arrayImplIndexedStorage` and the JIT code
that loads it after the range test are unaffected. `ArrayImplBuildMeta`
keeps `mb.addField("elements", &self->indexedStorage_)`
(`lib/VM/JSArray.cpp:31`); `GCPointerBase` is a slot kind
(`include/hermes/VM/SlotKinds.def:10`).

Accessors:

- `getIndexedStorageNullable` / `getIndexedStorageUnsafe` keep their
  `StorageType *` return type and assert dense mode.
- `getSparseStorageUnsafe` returns `SparseArrayStorage *` and asserts
  sparse mode.
- `setIndexedStorage` takes `GCCell *`.
- `isSparse(pb)` is true iff the pointer is non-null and the cell's kind
  is `SparseArrayStorageKind`. Inside `ArrayImpl`, the paths of a dense miss
  use `isSparseByClass(pb)` instead: it tests the class flag, a single test
  that does not read the storage. Both assert that the two agree.
- `getOwnDataElement(pb, i)` returns, without allocating, the value of
  an own data element at `i`: `at(i)` in dense mode; in sparse mode the
  entry's value if it exists and is not an accessor; `empty` otherwise.
- `getBeginIndex`/`getElemCount`/`getEndIndex` stay valid in both modes
  and return 0 in sparse mode (INV-2). Outside `arrayFastPathCheck`-guarded
  code, two callers can see a sparse array. `JSArray::setLength`
  (`lib/VM/JSArray.cpp:924-931`) gets a sparse branch first. concat reads
  its own result's range (`lib/VM/JSLib/Array.cpp:1081-1126`), and that
  result can convert during the copy (INV-4); after conversion the zero
  range sends each copy to the generic definition path, which is
  correct. The other callers read dense arrays they created:
  `DirectSortModel`'s work array (`lib/VM/JSLib/Array.cpp:1801-1819`)
  and `getOwnPropertyKeys`' host-symbol list
  (`lib/VM/JSObject.cpp:636-645`).

### The class flag

`ClassFlags` had one unused bit. It is widened to 32 bits first, as a change of
its own, because another change needs a flag too (D141168291). `HiddenClass` does
not grow. A new
flag `sparseIndexed` is declared right after `frozen`: "the object is an
ArrayImpl in sparse mode; set by `ArrayImpl::convertToSparse`, never
cleared". It is the authority for code outside `ArrayImpl`, which must
not read the storage cell to decide. `noExtend`, today just before
`sealed`, moves to just after `sparseIndexed`, so `sealed`, `frozen` and
`sparseIndexed` are bits 5 to 7. `noExtend` is bit 8, and every flag after
it moves up one bit. Shrinking a dense array tests the three together, with
`HiddenClass::isSealedOrSparseIndexed`. With these positions the mask is a run
of adjacent bits, which arm64 encodes as one logical immediate, and it is in
one byte, which x86-64 tests in memory with one instruction, as it does a
single flag. (A mask over two bytes takes a load first.) Debug builds assert
both properties. Code that needs bit positions derives them from the
declaration
(`lib/VM/JIT/RuntimeOffsets.h:393-404`,
`:486-490`), so only asserted constants change.

The flag is set with `HiddenClass::updateClassFlags`
(`include/hermes/VM/HiddenClass.h:723-727`,
`lib/VM/HiddenClass.cpp:761-833`), the flags-only transition
`markAsSealed`/`markAsFrozen` use, cached in the transition table under
`InternalPropertyFlagsTransition`. Its dictionary branch today writes
the new flags into the live class and then, for a cacheable dictionary,
allocates a non-cacheable copy (`lib/VM/HiddenClass.cpp:785-793`), so
the live class carries the new flags across an allocation. That branch
changes, for every caller:

- cacheable dictionary: `copyToNewDictionary(selfHandle, runtime,
  /*noCache*/ true)` first, then write the new flags into the copy,
  keeping the copy's `dictionaryNoCacheMode` bit. The live class's flags
  are not modified, but `copyToNewDictionary` moves the property map
  from the live class to the copy (`lib/VM/HiddenClass.cpp:277-301`). The
  allocation inside `copyToNewDictionary` happens before that move, so
  the object is consistent at that safepoint; after the move nothing may
  allocate until the caller installs the copy. Every caller installs it
  immediately (`convertToSparse` below; on their non-proxy paths
  `seal`/`freeze`/`isSealed`/`isFrozen` call `updateClass` right after,
  `lib/VM/JSObject.cpp:3300-3301`, `:3330-3331`, `:3398-3399`,
  `:3438-3439`).
- non-cacheable dictionary: unchanged, flags written in place, no
  allocation. Callers that must commit the flag together with other
  state (`convertToSparse`) make this call inside their no-alloc commit.

Every later class of the object inherits the flag, because every class
operation starts from the current flags: `addProperty` and
`updateProperty` through `computeFlags`
(`include/hermes/VM/HiddenClass.h:955-962`), `copyToNewDictionary`
(`lib/VM/HiddenClass.cpp:277`), `updateObjectParentSlowPath`
(`lib/VM/HiddenClass.cpp:893`), and `updateClassFlags` itself.

## Invariants

These hold at every safepoint, not only between operations.

- **INV-1** An object's class has `sparseIndexed` iff the object is an
  `ArrayImpl` with `isSparse()`. Debug builds assert it in every
  `ArrayImpl` method that branches on the mode. Several sparse arrays
  may share a class (flags transitions are cached), which is fine. The
  flag enters a class only through `convertToSparse`, which commits the
  class and the storage together; an object only moves to a class
  derived from its own class; and every array is created with a
  runtime-owned class that lacks it (`runtime.classJSArray`,
  `runtime.regExpMatchClass`, `getHiddenClassForPrototype(...,
  classJSArray)`: `lib/VM/JSArray.cpp:674-692`,
  `lib/VM/JSLib/Array.cpp:668-670`, `lib/VM/JSLib/GlobalObject.cpp:510-524`,
  `lib/VM/JSLib/RegExp.cpp:1095-1100`). The creation helpers that take a
  class (`JSArray::createNoAllocPropStorage`,
  `createAndAllocPropStorage`, `lib/VM/JSArray.cpp:575-672`) and the
  `ArrayImpl` constructor (`include/hermes/VM/JSArray.h:198-208`) assert
  `!clazz->isSparseIndexed()`.
- **INV-2** In sparse mode, `beginIndex_ == 0` and `elemCount_ == 0`.
  Every inline range test `index - beginIndex_ < elemCount_` therefore
  fails, so every dense fast path that tests the range before it reads
  `indexedStorage_` declines without new code: the JIT load and store
  tiers (`lib/VM/JIT/x86-64/JitEmitter-property.cpp:149-151`,
  `:1574-1576`, the constant-index load tier at `:2032-2048`, and the
  arm64 equivalents), `ArrayImpl::at()`
  (`include/hermes/VM/JSArray.h:159-167`). Every caller of `at()` on a
  user-visible array treats `empty` as "use the generic lookup", because
  a shadowed element is empty today too:
  `tryFastGetComputedMayAlloc`/`NoAlloc`
  (`include/hermes/VM/JSObject-inline.h:36-46`, `:89-98`),
  `caseIteratorNext` (`lib/VM/Interpreter-slowpaths.cpp:393-401`), the
  iteration helper at `lib/VM/Operations.cpp:3883-3891`, concat
  (`lib/VM/JSLib/Array.cpp:1093-1126`), toReversed's slow path
  (`lib/VM/JSLib/Array.cpp:4932-4945`), `lib/VM/JSLib/HermesBuiltin.cpp:601-607`,
  `lib/VM/JSLib/TypedArray.cpp:78-84`, `new Set(array)`
  (`lib/VM/JSLib/Set.cpp:303`), `createListFromArrayLike_RJS`
  (`include/hermes/VM/ArrayLike.h:56`), and `tryGetFastArrayElement`
  (`lib/VM/JSLib/Array.cpp:83-87`, also behind
  `hasFastIndexProperties()`). The one exception, the transfer list, is
  fixed below.
- **INV-3** No `ArrayImpl` class has `hasIndexLikeProperties`. The three
  places in Problem's first list switch to sparse instead, two other
  writers that reach the named-property path with an index-like
  SymbolID are rerouted (below), and the prerequisite stops true symbols
  from counting as index-like. Debug builds assert in
  `JSObject::addOwnPropertyImpl` that the receiver is not an
  `ArrayImpl` when the name is an array index, which catches any other
  caller that breaks the "named accessors only for non-index names" rule
  (`include/hermes/VM/JSObject.h:259-270`).
- **INV-4** In sparse mode, no two entries have the same key, the table has the
  position of every entry, and every key is at most `0xFFFFFFFE`. For a
  `JSArray`, the key of every element is below `length` whenever JS code can
  observe the array; that of a deleted entry need not be. One builder holds an
  array that JS cannot yet observe with elements at or above a
  provisional `length`: `Array.prototype.concat` sizes its result from an
  estimate (`lib/VM/JSLib/Array.cpp:1008-1035`), grows its dense range
  to `n + len` before each spread input (`:1081-1089`), copies elements
  into the storage directly or through the generic definition path
  (`:1094-1126`), and sets the final `length` at the end (`:1164-1173`).
  It does the same with dense storage today. The pre-growth is skipped
  only when `n + len >= UINT32_MAX`; only then can a definition land more
  than `1 << 20` past the range and trigger T1. That input's loop ends
  with `n >= UINT32_MAX`, so no later input calls the dense-only
  `setStorageEndIndex` on the converted result (it asserts dense mode);
  `setElementAt` goes through `_setOwnIndexedImpl`, which handles both
  modes, and a converted result's zero range sends the rest of that loop
  to the generic path. No code checks the `length` clause at a safepoint,
  and conversion copies every dense element regardless of `length`, so
  this case needs no change.
- **INV-5** If any entry is an accessor, the class has `mayHaveAccessor`,
  as a named accessor gives it today (`computeFlags`,
  `include/hermes/VM/HiddenClass.h:961`). The `copyDataProperties` fast
  path depends on it: it is chosen by `mayHaveAccessor`
  (`lib/VM/JSLib/HermesBuiltin.cpp:373-377`) and copies `getOwnIndexed()`
  results as data (`:407-417`). The `Object.entries`/`values` and
  `JSON.stringify` object fast paths also test the flag, but they
  reject a non-empty indexed range on their own
  (`lib/VM/JSLib/Object.cpp:1211-1216`,
  `lib/VM/JSLib/RuntimeJSONStringify.cpp:920-925`).

### Other writers of index-like names

- **`copyDataProperties` fast path.** Its named callback calls
  `defineOwnPropertyInternal` with the source's SymbolID
  (`lib/VM/JSLib/HermesBuiltin.cpp:425-450`). Compiler-emitted calls
  pass a fresh ordinary object as the target, but the test method
  `HermesInternal.copyDataProperties`
  (`lib/VM/JSLib/HermesInternal.cpp:901-902`) accepts any target
  (`lib/VM/JSLib/HermesBuiltin.cpp:338-341`), so
  `copyDataProperties([], {"0": 7})` would create an index-like named
  property on an array. The fast path, which today checks only the
  source (`lib/VM/JSLib/HermesBuiltin.cpp:363-377`), additionally requires
  a target that is not a proxy, not a host object, not a lazy object and has
  no indexed storage (one mask test of the target's class flags,
  `hasOnlyNamedProperties`); other
  cases take the slow path, which defines through the computed,
  indexed-aware path
  (`:300-309`). The named callback's exclusion check changes from
  `hasNamedOrIndexed` (`:431-438`), which walks the exclusion object's
  prototype chain and can reach a proxy `has` trap, to an own-only lookup
  (`isExcluded`) as the slow path does (`:264-281`); `excludedItems` is a list
  of keys, so only its own properties matter. `isExcluded` takes every kind of
  object, and never calls a host object, so the fast path does not test
  `excludedItems`. With both changes no
  `forEachOwnPropertyWhile` callback can run JS (see "Enumeration").
  The slow path asserts that the definition
  succeeded (`:309`), which a non-extensible array or a proxy whose
  trap returns false can now reach. In both paths a definition now throws the
  `TypeError` itself if it is refused (`PropOpFlags().plusThrowOnError()`),
  which is CreateDataPropertyOrThrow's behavior, so no path compares its
  result.
- **`napi_define_properties`.** It interns `utf8name` or a string
  `name` and calls `JSObject::defineOwnProperty` with the SymbolID in
  its accessor, method and data branches
  (`API/napi/hermes_napi_object.cpp:784-840`, `:876`, `:903`, `:928`).
  When the target is an `ArrayImpl` and the name is an array index
  (`IdentifierTable::symbolToArrayIndex`, which after the prerequisite
  is false for every true symbol), it defines through
  `defineOwnComputedPrimitive` with the index as a number key and the
  same flags. Symbol keys, including `Symbol("0")`, and other kinds of
  target are unchanged.

## Predicates for generic code

Two predicates of `JSObject` replace today's one meaning of
`hasFastIndexProperties()`. (`ArrayImpl` itself does not use them. It tests the
storage or the flag, "ObjectVTable methods in sparse mode".)

- `hasFastIndexProperties()` becomes
  `indexedStorage && !hasIndexLikeProperties && !sparseIndexed`: "the
  indexed storage holds only plain data properties whose attributes the
  class determines, so a value read from it is the property value and
  a write needs only the frozen check". It remains the test for code that
  reads the dense storage itself: `lib/VM/SerializedValue.cpp:903`,
  `lib/VM/JSLib/Array.cpp:83`, the JIT store tier, and
  `include/hermes/VM/JSObject-inline.h:65`, which never sees an array.
  Today it reads two bits of the
  class flags word (`include/hermes/VM/JSObject.h:467-470`); it reads
  three in one mask test, so its callers pay nothing ("Performance").
- New `indexedStorageIsAuthoritative()` =
  `indexedStorage && !hasIndexLikeProperties`: "an array-index key is
  answered by the `ObjectVTable` indexed methods alone; no named
  property can have that name". For dense kinds it equals today's
  `hasFastIndexProperties()`, and it is a mask test of the same kind. It is
  the test for all code that looks up a key through the vtable:
  - the numeric fast paths of get, put and `in`
    (`lib/VM/JSObject.cpp:1455-1465`, `:1577`, `:1994-2013`,
    `lib/VM/StaticH.cpp:963`, `:1045`). A sparse array must not leave these:
    the code after them handles keys of any type, and takes about 300
    instructions besides the lookup of the element ("Element access").
  - `getOwnComputedPrimitiveDescriptorFastIndex`
    (`lib/VM/JSObject.cpp:965`). This one is required, not an
    optimization: without it a sparse array falls to `:981-988`, which
    returns "absent" for an object with no index-like names.
  - `deleteComputed` (`lib/VM/JSObject.cpp:2403`), whose fast path
    calls `deleteOwnIndexed`, which checks attributes itself.

The JIT store tier's mask mirrors `hasFastIndexProperties()` plus
`frozen` (`lib/VM/JIT/RuntimeOffsets.h:377-404`). It gains
`sparseIndexed`; with the new bit positions the asserted constants
become `0x10C4`/`0x1000` in both emitters (`lib/VM/JIT/x86-64/JitEmitter-property.cpp:122-125`,
`:317-320`, `lib/VM/JIT/arm64/JitEmitter-property.cpp:132-135`,
`:390-393`). INV-2 already makes the tier decline on a sparse array, so
no test can observe the extra bit (DESIGN-PRINCIPLES 6, second point);
it is there so that the documented equivalence with
`hasFastIndexProperties()` (`lib/VM/JIT/x86-64/JitEmitter.h:1948`) stays
true.

The computed property cache never records an object with indexed
storage or an indexed descriptor (`isCacheable`,
`include/hermes/VM/ComputedPropertyCache.h:176-179`;
`lib/VM/ComputedPropertyCache.cpp:105`), so the fill at
`lib/VM/JSObject.cpp:2070-2075` stays a no-op for sparse arrays. The
for-in cache never records an object with indexed storage
(`shouldCacheForIn`, `include/hermes/VM/JSObject.h:2354-2358`).

## Entering sparse mode

`static ExecutionStatus ArrayImpl::convertToSparse(Handle<ArrayImpl>
self, Runtime &runtime, uint32_t extra)`, called only in dense mode:

1. Count the non-empty slots of the dense storage (no allocation).
2. Allocate a `SparseArrayStorage` with capacity `count + extra` into a
   handle. **Safepoint.**
3. Unless the class is a non-cacheable dictionary,
   `lv.clazz = HiddenClass::updateClassFlags(self->getClass(),
   flags | sparseIndexed)`. **Safepoint** (inside it, before any state
   changes; see the dictionary branch above). For a cacheable dictionary
   the live class has now lost its property map to `lv.clazz`; step 4
   follows with no allocation in between.
4. In one `NoAllocScope`: for a non-cacheable dictionary class, call
   `updateClassFlags` here (in place, no allocation) to get `lv.clazz`;
   insert each non-empty dense slot `i` as an element
   with key `beginIndex_ + i`, the default flags (`E|W|C`) and its value,
   which appends an entry and needs no search; set
   `indexedStorage_` to the new cell, `beginIndex_ = 0`,
   `elemCount_ = 0`; `self->updateClass(runtime, *lv.clazz)`.

`JSObject::updateClass` is private (`include/hermes/VM/JSObject.h:1456`,
`:1466-1477`) and moves to protected. It bumps the parent-cache epoch if
the array is cached using the epoch; that is what invalidates the array
builtins' cached prototype check when `Array.prototype` itself goes
sparse (see "Array builtins").

Entries copied from a sealed or frozen dense array store the default
flags; the class adjustment is applied on every read (next section), as
it is for dense elements today.

Triggers, each replacing today's named fallback:

- **T1, far write** (`lib/VM/JSArray.cpp:266-291`): convert, then insert
  with default flags, inside `setOwnIndexed`, or inside
  `putNewElementAndLength` at or above `length` (see "Commit order").
- **T2, attributes of an existing element change**
  (`lib/VM/JSObject.cpp:2712-2748`): see "Define".
- **T3, new element with non-default attributes**
  (`lib/VM/JSObject.cpp:2787-2823`): see "Define".

## ObjectVTable methods in sparse mode

`ArrayImpl`'s implementations (`lib/VM/JSArray.cpp:68-379`) gain a
sparse branch. Today each reads the dense range, which INV-2 makes empty,
so without the branch `_deleteOwnIndexedImpl` would report success without
deleting and `_checkAllOwnIndexedImpl` would report "all satisfied".

Where the branch goes keeps dense hits at today's cost. Most methods start
with the range test `index - beginIndex_ < elemCount_`, which fails in
sparse mode (INV-2), so the sparse branch goes where that test fails: a
dense hit runs today's code, and only a dense miss tests the mode
(`haveOwnIndexed`, `getOwnIndexedPropertyFlags`, `getOwnIndexed`, which
inlines the range test instead of calling `at()`, and `deleteOwnIndexed`).
`getOwnIndexedRange` tests the mode only when `elemCount_` is 0.
`checkAllOwnIndexed` is never on a hot path and tests it first.
`setOwnIndexed` keeps its order: the class's `frozen` test
(`lib/VM/JSArray.cpp:195`), then the range. A store to an existing element ends
there. After a miss it calls `isSparse`, which tests the storage cell. That
adds little, because the function loads the cell next anyway, to see if there is
one. A single mask test of `frozen | sparseIndexed` at the start was tried
first. On arm64 it costs one more instruction for every store, because a test of
two bits is `tst` and `b.ne`, and a test of one bit is a single `tbnz`. On both
targets it also made a store that a frozen array refuses slower.

Effective flags of an entry: its `SparseEntryFlags`; if the class is sealed,
`configurable = 0`; if the class is frozen and the entry is not an
accessor, `writable = 0`. This extends the dense rule
(`lib/VM/JSArray.cpp:93-102`) to accessors.

| Method | Sparse behavior |
|---|---|
| `getOwnIndexedRange` | `{0, 0xFFFFFFFF}` if there is an element, else `{0, 0}`. The callers only test if it is empty ("Enumeration") |
| `haveOwnIndexed(i)` | an element with key `i` exists |
| `getOwnIndexedPropertyFlags(i)` | effective flags of the element, or `None` |
| `getOwnIndexed(i)` | the value of a data element; `empty` if there is none or it is an accessor |
| `setExistingOwnIndexed(i, v)` | new, see "Element access". No element: `Absent`. An accessor, or effective `writable` 0: `Restricted`. Else store `v`, `Done` |
| `setOwnIndexed(i, v)` | frozen class: `false` (as `lib/VM/JSArray.cpp:195`). Existing element: `false` if it is an accessor or its effective `writable` is 0, else store `v`, `true`. No element: insert `(i, E|W|C, v)`, `true` |
| `deleteOwnIndexed(i)` | absent: `true`; effective `configurable` 0: `false`; else `erase`, `true` |
| `checkAllOwnIndexed(mode)` | every element's effective flags have `configurable = 0`, and for `ReadOnly` also `accessor || writable = 0` |

An accessor element is a `PropertyAccessor` cell, which must not reach JS. So
`getOwnIndexed` does not return it, and a caller that gets `empty` looks at the
flags, or continues with a lookup that does. Two places need the cell itself: an
indexed descriptor with the `accessor` flag (`getComputedSlotValue`,
`getComputedSlotValueUnsafe`, `include/hermes/VM/JSObject.h:2136-2145`) and
`defineOwnComputedPrimitive`, which passes it to `checkPropertyUpdate`
(`lib/VM/JSObject.cpp:2674`). They have the flags already, and call a new
function, `getOwnIndexedAccessor`.

Deleting an element that is not configurable now says "Cannot delete
property" in the `TypeError`, as for a sealed dense array. The named property
that it was before said "Property is not configurable".

`setOwnIndexed` returning `false` for an accessor entry is not a
silent drop: callers reach it only after a descriptor lookup has found
a writable data property (`lib/VM/JSObject.cpp:2056-2066`,
`:2172-2195`), on a missing property (`:2268-2279`), or through
`setElementAt`, whose callers only pass arrays they created.

## Element access

Reading or writing an element of a sparse array by number is a lookup of an
integer in a hash table, and should cost little more than that. The first
version of this design kept sparse arrays out of all numeric fast paths. An
access then took the generic code for a key of any type, which searched the
storage twice, for the flags and for the value: about 380 instructions for a
read, of which one lookup takes 50. Three changes remove that. Dense arrays take
the same paths, and get faster too, because an array that did not have the
element was also searched twice.

**The element exists.** The numeric fast paths test
`indexedStorageIsAuthoritative()`, so a sparse array gets to the vtable, which
does one lookup for a data element. (Reading an accessor takes three: this one,
one for the flags and one for the `PropertyAccessor`. That is still less work than
today. Returning the accessor from the first one would add a test to every read of
a data element.) The inline paths of `GetByVal` in the interpreter, and of
`_sh_ljs_get_by_val_with_receiver_rjs` for Static Hermes and the JIT, read the
dense storage of an array directly. If that fails, they no longer start over with
the generic code, but call `ArrayImpl::getNonDenseElement_RJS` with the index as
an integer. It looks in the sparse storage if there is one
(`getSparseElement_RJS`).

A write used two calls through the vtable, `haveOwnIndexed` and `setOwnIndexed`,
because `setOwnIndexed` adds an element that does not exist. A new entry does
both:

```cpp
/// What ObjectVTable::setExistingOwnIndexed() did.
enum class SetExistingResult : uint8_t { Absent, ReadOnly, Restricted, Done };

CallResult<SetExistingResult> (*setExistingOwnIndexed)(
    Handle<JSObject> self, Runtime &runtime, uint32_t index, Handle<> value);
```

It is the last member of `ObjectVTable` and has a default that makes the two
calls, so only `ArrayImpl` and the typed arrays mention it. `ReadOnly` means that
no element can be written, as in a frozen array; the caller fails at once, as
today. `Restricted` is for an element of a sparse array with its own flags; the
caller continues with the generic code, which calls a setter or fails with a
message that names the property.

**The element does not exist.** If the indexed storage of such an object does not
have the element, the object has no property with that index, because no named
property can have it. The generic code would search the object again. So a read, a
write and `in` continue with the prototype, in out-of-line functions
(`getIndexWithoutValue_RJS`, `putAbsentElement_RJS`, `prototypeHasIndex`). They
share the search of the prototype chain with the generic code
(`getComputedFromChain_RJS`, `putComputedFromChain_RJS`, `hasComputedInChain`),
with an argument that says to skip the object itself. The receiver stays the
same. This is not a call of the public function for the prototype, whose fast
path would give a typed array in the chain another meaning (dz 01a2a5fd). It
relies on `getOwnIndexed`, `haveOwnIndexed` and `getOwnIndexedPropertyFlags`
agreeing on which elements exist. They do, with two exceptions. `getOwnIndexed`
of a typed array returns `undefined`, not `empty`, for an index out of range; the
fast path returns that directly, as today. And it returns `empty` for an
accessor, so a read looks in the array again if its class has `mayHaveAccessor`.

`putAbsentElement_RJS` also knows that the object is the receiver and that the
key is an index, so it adds the element (`putNewElement`) without testing that
again. A sparse array then adds an entry without looking for the element again
(`addSparseElement`), and the insert searches the table once, for the entry or
the free slot (`findSlot`). Only if the storage is full, `reserve` also searches
for a deleted entry with the key.

## Define

`defineOwnComputedPrimitive` (`lib/VM/JSObject.cpp:2586-2821`) gains two
`ArrayImpl` branches. Both end in one `ArrayImpl` primitive:

```cpp
/// Convert to sparse if dense, then insert or update the entry for
/// \p index with \p flags and \p value, setting mayHaveAccessor first if
/// \p flags.accessor. Does not consult writable: the caller validated.
static ExecutionStatus ArrayImpl::putOwnIndexedEntry(
    Handle<ArrayImpl> self, Runtime &runtime, uint32_t index,
    PropertyFlags flags, Handle<> value);
```

`PropertyUpdateStatus` stays private to `JSObject`
(`include/hermes/VM/JSObject.h:1649-1657`); `JSObject.cpp` chooses the
value.

Both branches assert that `opFlags` has no `InternalForce`. That flag
makes `checkPropertyUpdate` return `needSet` with the current flags before
it validates a change of kind or merges an accessor (`:4003-4008`); its
only user defines a named internal property of an `ArrayBuffer`
(`lib/VM/JSArrayBuffer.cpp:288`), never an element.

**Existing element** (after `checkPropertyUpdate`,
`lib/VM/JSObject.cpp:2676-2686`), for an `ArrayImpl` receiver. The
choice mirrors `JSObject::updateOwnProperty`
(`lib/VM/JSObject.cpp:3846-3868`):

- Flags unchanged: today's path (`:2691-2710`). `done` returns `true`
  and stores nothing; otherwise `setOwnIndexed` stores the value. In
  sparse mode `setOwnIndexed` refuses two legal redefinitions that keep
  the flags: a value for a configurable, non-writable entry
  (`{value: 5}`), and a new getter or setter for a configurable accessor
  entry. So when it returns `false` and the array is sparse,
  `putOwnIndexedEntry` stores the supplied value, or the supplied
  accessor, which `checkPropertyUpdate` has merged with the current one
  (`:4106-4111`), with the same flags. A dense array keeps today's
  `TypeError` there. The mode is tested only after `setOwnIndexed`
  failed, so a dense redefinition pays nothing for it.
- Flags changed: `putOwnIndexedEntry` with the new flags (on a dense
  array this is T2), and the supplied value if `dpFlags.setValue`, the
  supplied (merged) accessor if `dpFlags.isAccessor()`, the current
  value or accessor if the status is `done`, else `undefined` (a
  conversion from accessor to data without a value). `done` with
  changed flags comes only from a descriptor that has neither a value
  nor an accessor (`:4113-4123`), whose payload is `undefined`; the
  current value is the one to keep.

Both calls go through `putSparseElement`, an out-of-line function of
`JSObject.cpp`. This replaces the conversion to a named property
(`:2712-2748`), and `ArrayImpl::clearElementIgnoringSeal` with it. Nothing
is deleted, so the sealed-array redefinition that 23b4ba37aeda fixed
needs no special case. The conversion is gone for the other kinds of objects
too: it began with a delete, which typed arrays, String objects and the others
always refused, so they fail as before.

**New element.** For an `ArrayImpl` receiver the branch at
`lib/VM/JSObject.cpp:2760-2824` follows "Commit order" below, instead of
`addOwnProperty` at `:2819-2823`. The flags come from `dpFlags` by the
conversion `addOwnProperty` performs (`lib/VM/JSObject.cpp:3486-3500`),
without `internalSetter` (`newElementFlags`). Below `length`, or on an
`Arguments` object, it
stores with `setOwnIndexed` for default attributes and with
`putSparseElement` for any others; at or above a `JSArray`'s `length` it
calls `JSArray::putNewElementAndLength`. For the other kinds, a new element
with other attributes is still a named property.

The branch at `lib/VM/JSObject.cpp:2650-2667` (look for a named property
first) is never taken for an `ArrayImpl` (INV-3) and stays for the other
kinds.

## Commit order

A new element below `length`, or any new element of an `Arguments`
object, changes only the element, and the store alone is the commit.
`setOwnIndexed` and `putOwnIndexedEntry` order their work so that every
fallible allocation comes before any change JS can observe:

1. A T1 or T3 conversion, `convertToSparse(1)`, which leaves room for the
   new entry. A failure leaves the array dense and unchanged.
2. `mayHaveAccessor`, if the entry is an accessor and the class lacks it
   (`updateClassFlags`, then `updateClass`). The flag is pessimistic, so
   it may stay set if a later step fails.
3. Growth of a full sparse storage (dense: the resize or shift of today's
   `_setOwnIndexedImpl`, `lib/VM/JSArray.cpp:214-319`). A failure leaves
   every element as it was.
4. The value encoding: a `BoxedDouble` at most (two under Handle-SAN with
   boxed values, `include/hermes/VM/SmallHermesValue-inline.h:131-145`),
   which cannot fail recoverably. Then the no-alloc store.

A failure therefore leaves the elements, `length` and every descriptor
unchanged; only the representation, spare capacity and `mayHaveAccessor`
may differ, and JS cannot observe them.

A new element at or above a `JSArray`'s `length` changes two things, the
element and `length`. Today `putComputed` updates `length` through
`putNamed_RJS` and then calls `setOwnIndexed`
(`lib/VM/JSObject.cpp:2251-2279`), so an allocation failure in the store
leaves a longer array; and `JSArray::setLength` encodes the new length
with `SmallHermesValue::encodeNumberValue`, which may allocate in HV32
builds (`lib/VM/JSArray.cpp:831-835`, `include/hermes/VM/JSArray.h:442-450`),
so encoding it after a sparse insert would leave a key at or above
`length` across a safepoint (INV-4). Both paths that add such an element
(`putComputed`'s new-index path and the define branch above) check that
`length` is writable, the way define already does
(`lib/VM/JSObject.cpp:2766-2781`), failing as each path fails today with
its current message, and then make one call:

```cpp
/// Add the element \p index, at or above the length, with \p flags and
/// \p value, and set the length to index + 1.
/// \pre the array is extensible, its length is writable, and
///   index >= length.
/// \return true, or an exception if there is no memory for the element.
static CallResult<bool> JSArray::putNewElementAndLength(
    Handle<JSArray> self, Runtime &runtime, uint32_t index,
    PropertyFlags flags, Handle<> value);
```

The result is a `CallResult<bool>` like that of `setOwnIndexed`, so that both
callers share the code that handles the result of the two; anything else adds
instructions to their numeric fast paths.

Steps 1 to 3 above are `ArrayImpl::reserveIndex`. It makes room for the
element, and returns false, with nothing changed, if the array is dense and
needs the sparse mode for the element. Then `putNewElementAndLength` calls
`convertToSparse(1)` and `reserveIndex` again. The remaining steps are:

4. Encodes the new length and stores it (`setLength`'s enlarging path,
   `lib/VM/JSArray.cpp:831-835`). The encoding may allocate a
   `BoxedDouble` (in HV32 most lengths above about 2^18 box, and every
   number boxes under Handle-SAN), which cannot fail recoverably. Once
   stored, the length is rooted by the array.
5. Encodes the value, before any `NoAllocScope`; then, in one
   `NoAllocScope`, re-reads the storage from the array and stores the
   element, the sequence of today's dense store
   (`lib/VM/JSArray.cpp:233-238`). Only this encoding is pending at the
   store, so no encoded value is held across an allocation. In
   sparse mode the key is above that of every element, but there may be a
   deleted entry with it, which is used again.

Debug builds assert that nothing after step 3 throws: that an exception is
pending at the end only if one was before step 4. (The debugger evaluates code
while one is pending.) Between steps 4 and
5 the array has the new length and no element at `index`, which keeps
INV-4 and which no JS can see. For an array JS can observe,
every key stays below `length` at every safepoint (INV-4), and a thrown
exception leaves the array unchanged apart from the unobservable state
above. Dense arrays get the same fix for the failed-store case. (An
`Arguments` object's `length` is an ordinary property that adding an
element does not touch, `lib/VM/JSArray.cpp:458-464`.)

The call resolves the mode and the range once. A dense append through
`putComputed` replaces `putNamed_RJS` (a named lookup of `length`, the
internal setter and `setLength`) and `setOwnIndexed` with the `length`
lookup and this call. A dense append through define replaces
`setOwnIndexed` and `setLength` with this call, which skips the frozen
test (the array is extensible, so not frozen) and `setLength`'s
comparison with the current length.

## Enumeration

Three loops walk `getOwnIndexedRange()` one index at a time, which for
a sparse array spans up to 2^32 indices:

- `getOwnPropertyKeys` (`lib/VM/JSObject.cpp:650-668`), whose capacity
  estimate also uses the range width (`:608-611`);
- `forEachOwnPropertyWhile` (`include/hermes/VM/JSObject.h:1856-1870`);
- `JSArray::setLength`'s sealed scan (`lib/VM/JSArray.cpp:863-873`),
  handled under `setLength` below.

The other callers of `getOwnIndexedRange` only test the range for
emptiness (`lib/VM/JSLib/RuntimeJSONStringify.cpp:920-922`,
`lib/VM/JSLib/Object.cpp:513-515`, `:1211-1216`,
`lib/VM/JSObject.cpp:566-567`), which the sparse range answers
correctly.

A free function declared in `JSObject.h` and defined in `JSArray.cpp`
(`JSObject.h` cannot see `ArrayImpl`):

```cpp
/// \pre self is an ArrayImpl in sparse mode.
/// \return the indices of its elements, in ascending order.
/// If onlyEnumerable, those of the enumerable elements.
std::vector<uint32_t> sparseArrayIndices(
    JSObject *self, PointerBase &pb, bool onlyEnumerable);
```

It copies the keys of the elements to native memory, 4 bytes for each, and sorts
them, except the `numAscending_` first ones, which it merges with the others. Each of
the two functions tests `isSparseIndexed()` once and runs one of two loops. The
dense loop is today's. The sparse loop is out of line
(`JSObject::appendSparseArrayIndices` for the first one,
`JSObject::forEachSparseElementWhile` for the second one) and goes over the
vector. Each step re-reads the object through its handle, so a GC in the loop
body (`setElementAt` allocates in `getOwnPropertyKeys`) is harmless. No loop
body runs JS or changes the array: `getOwnPropertyKeys`' body only appends keys to
its result; `forEachOwnPropertyWhile`'s callers are `appendOwnIndexKeys`
(`lib/VM/JSLib/Array.cpp:1909-1920`, pushes to a vector) and the
`copyDataProperties` fast path, whose target is now an ordinary non-proxy
object, on which a definition runs no JS, and is never the source. The capacity
estimate uses the number of elements in sparse mode.

## JSArray::setLength

`JSArray::setLength(..., uint32_t newLength, ...)`
(`lib/VM/JSArray.cpp:824-942`), when shrinking a sparse array
(`ArrayImpl::truncateSparse`), does ArraySetLength's "delete from the top, stop
at the first element that cannot be deleted", with `adjustedLength` as its index
plus one, or `newLength`. Then it writes `length` and reports failure if
`adjustedLength != newLength` (`:930-939`). `SparseArrayStorage::truncate`
("Operations") finds and deletes the elements. So `pop` and `--a.length` take
constant time, as expected for a hash lookup, and any other length takes time for
the elements that go away and, until `truncate` has sorted them, for those that were
not added in ascending order.

This relies on every element being below the current `length` (INV-4). The
sparse branch comes before the dense range code at `:924-929`, which
would otherwise read the zero range. The dense shrink tests the class's
`sealed` bit first (`:848`); that test becomes one mask test of
`sealed | frozen | sparseIndexed`, a run of adjacent bits, whose branch
tells sealed from sparse. (`frozen` is set only together with `sealed`,
`include/hermes/VM/HiddenClass.h:85-87`, so including it changes
nothing.) The
index-like branch (`:876-922`) is dead by INV-3 and is replaced by an
assert, so the dense shrink loses one test. The enlarging path
(`:829-836`) does what it does today, but shrinking moves to an out-of-line
function, `JSArray::shrink`, so that setting any other length does not save the
registers that only shrinking needs.

## Array builtins

Every `JSLib/Array.cpp` access to `ArrayImpl` storage on an array the
builtin did not create is behind `arrayFastPathCheck`: join
(`:1246-1259`), push (`:1555-1559`), slice (`:2672-2697`), splice
(`:2965-2975`), pop (`:3366-3369`), indexOf (`:3660-3678`), reverse
(`:4519-4526`), includes (`:4733-4748`). Reads through `at()` with a
generic fallback are covered by INV-2. The remaining storage accesses
work on arrays the builtin just created (concat's result `:1031-1036`,
sort's `DirectSortModel` input, toReversed, toSorted).
`arrayFastPathCheck` compares every class flag against a template
(`:538-590`):

- `setArrayFastPathClassFlags` (`:461-479`) sets `res.sparseIndexed = 0`,
  so a sparse array fails the comparison.
- `checkAndCacheProtoForFastPath` (`:489-535`) also bails when
  `Array.prototype`'s class has `sparseIndexed`. Without it, a sparse
  `Array.prototype` (for example after
  `Object.defineProperty(Array.prototype, 1, {get() {...}})`) would pass:
  `arrParent->getElemCount()` (`:610`) is 0 in sparse mode, and holes in
  an array would skip the getter. When `Array.prototype` goes sparse,
  `updateClass` bumps the epoch, so a cached "pass" is re-checked.
  (`checkAndCacheProtoForFastPath` marks `Array.prototype` as cached using
  the epoch, `:489`, so every later class change of it bumps the epoch.)
- `JSON.stringify`'s array loop repeats the end of `arrayFastPathCheck`
  inline at each hole (`holesAreNotInherited`,
  `lib/VM/JSLib/RuntimeJSONStringify.cpp:695-715`):
  `Array.prototype`'s `getElemCount()` is 0 and the epoch matches. A
  sparse `Array.prototype` also has an element count of 0, so this check,
  like `:610`, relies on the epoch bump above and on
  `checkAndCacheProtoForFastPath`'s new test; it needs no change.

`tryGetFastArrayElement` (`:83`) uses `hasFastIndexProperties()`, false
in sparse mode. The splice fast path is behind `arrayFastPathCheck`
(`:2965-2975`) and asserts `hasFastIndexProperties()` (`:2761-2763`).

## Other users of ArrayImpl internals

| Site | Array | Change |
|---|---|---|
| `RuntimeJSONStringify.cpp:769-850` (`operationJA`) | behind `arrayFastPathCheck`; after user code the loop re-checks that the class is `classJSArray` and the range is `[0, len)` (`:819-824`), which a sparse array fails because conversion changes the class; holes go through `holesAreNotInherited` (see "Array builtins") | none |
| `API/hermes/hermes.cpp:3286-3298` (JSI push) | behind `arrayFastPathCheck` | none |
| `SerializedValue.cpp:1976-1999` (`prepareTransferListForSerialization`; the list comes from JSI `serializeWithTransfer`, `API/hermes/hermes.cpp:1806-1812`) | caller-supplied | read with `getOwnDataElement` instead of `at()`: a sparse list's own data elements are accepted as a dense list's are; a hole, a missing entry or an accessor gives "Transfer list contains non-transferable value", as a hole does today. No allocation, so it stays inside the existing `NoAllocScope`. |
| `JSObject.cpp:593`, `:822-866`; `StaticH.cpp:2124-2176`; `Interpreter-slowpaths.cpp:2137-2160`; `JSCallableProxy.cpp:164-168`; `SerializedValue.cpp:2268-2296`; `HermesBuiltin.cpp:545-550`; `HermesInternal.cpp:66-81`; `RegExp.cpp:882-917`; `String.cpp:2625-2652`; `JSRegExp.cpp:266`; `RuntimeJSONParse.cpp:514-524`; `ConsoleHost.cpp:419-432`; `Interpreter.cpp:193`, `:2277-2290`; `API/hermes_abi/hermes_vtable.cpp:660-682`, `:1182-1185`; `API/hermes/hermes.cpp:3127-3146`; `HermesBuiltin.cpp:739-740`, `:855-856` | created by the caller, dense | none; the dense-only accessors assert |
| `Interpreter.cpp:2769`, `:2785`; `StaticH.cpp:2595`, `:2614`; `JSLib/Object.cpp:1093-1132` | `FastArray`, not an `ArrayImpl` | none |
| `Runtime.cpp:1025-1035` (array census) | any `JSArray` | count sparse arrays separately |
| `JSArray.cpp:35-65` (snapshot edges) | any | emit one `Element` edge per element, named by its key |

## Input classes

Each operation on a dense `ArrayImpl`, by the index it touches:

| Index | get | put | define, default attributes | define, other attributes | delete |
|---|---|---|---|---|---|
| present in range | fast paths | fast paths | `setOwnIndexed` | **T2** | dense delete |
| hole in range, or within capacity past the end | slow path, prototype chain | dense store | dense store | **T3** | no-op |
| beyond the range, gap `<= 1 << 20` | slow path | dense grow (`JSArray.cpp:292-319`) | dense grow | **T3** | no-op |
| beyond the range, gap `> 1 << 20` | slow path | **T1** | **T1** | **T3** | no-op |
| `0xFFFFFFFF` or not an index | named | named | named | named | named |

The gap is measured from `endIndex` to the right and from `beginIndex_`
to the left, exactly as today (`lib/VM/JSArray.cpp:266-268`). An array
with no storage takes any first index without converting
(`lib/VM/JSArray.cpp:215-229`), as today. In sparse mode every row
goes through the vtable methods in the table above; nothing converts.

Freeze, seal and preventExtensions change only the class
(`lib/VM/JSObject.cpp:3137-3146`, `:3278-3334`), in both modes; effective
flags pick
the change up. `isSealed`/`isFrozen` on a non-extensible class that is
not yet marked call `checkAllOwnIndexed`
(`lib/VM/JSObject.cpp:3391-3396`, `:3433-3436`), whose sparse branch
checks entries.

## Safepoints and reentry

- `convertToSparse`: two allocations (steps 2 and 3), then a no-alloc
  commit of the entries, the storage pointer and the class. INV-1 holds
  at both safepoints: neither the storage nor the live class's flags
  change before the commit, and the only other change (the property map
  moving to the new dictionary class) happens after the last
  allocation.
- Growth: one allocation, then a no-alloc copy that publishes the new
  cell's size, handle and owner field before the next safepoint.
- `insert`: growth, then the value encoding (may allocate a
  `BoxedDouble`; the value is held in a handle), then a no-alloc store
  that re-reads the storage from the owner.
- `setOwnIndexed`, `putOwnIndexedEntry` and `putNewElementAndLength`: at
  most `convertToSparse`, `updateClassFlags` for `mayHaveAccessor`,
  growth and the encodings, in the order of "Commit order", each followed
  by re-reading through handles.
- `putNewElementAndLength` encodes the new length before its no-alloc
  commit, so INV-4 holds across every safepoint.
- No sparse operation calls JS. Accessor entries are invoked by the
  generic code after a descriptor lookup, as named accessors are. No
  enumeration loop body runs JS ("Enumeration").
- No raw pointer to a `SparseArrayStorage` is held across a call that
  can allocate.

## Tests

The representation is observable through a new test-only method,
`HermesInternal.isSparseArray(a)`, registered with
`defineInternMethodAndSymbol` next to `isProxy`/`isLazy` under
`enableHermesInternalTestMethods`
(`lib/VM/JSLib/HermesInternal.cpp:897-907`). The lit tests run with
`-Xhermes-internal-test-methods`, as
`test/hermes/hermes-internal-test-methods.js` does. Representation
assertions are separate checks from behavior; each behavior check below
names what it fails on.

1. **Sealed redefinition** (`test/hermes/array-sparse-define.js`):
   `Object.defineProperty(Object.seal([1, 2]), 0, {writable: false})`
   gives the descriptor `{value: 1, writable: false, enumerable: true,
   configurable: false}`, and the array is sparse. The behavior already
   passes in the base (`test/hermes/sealed-array-redefine.js`); the
   representation check is what fails before the change. Negative
   controls on an element of a frozen sparse array: `{value: 3}` and
   `{writable: true}` both fail (TypeError in strict mode). Fails if
   effective flags ignore the class.
2. **Triggers**: T1 (`a[0] = 1; a[(1 << 20) + 2] = 2`, and the same to
   the left), T2 (`defineProperty(a, 0, {enumerable: false})` on a dense
   array), T3 (`defineProperty(a, 5, {get() {...}})`). Each checks
   `isSparseArray`, the values, `length` and
   `Object.getOwnPropertyDescriptor`. Fails if a trigger still takes the
   named fallback (the representation check) or loses a value.
3. **Operations in sparse mode**, each with its own expected output:
   get through a getter, with a constant index and with a variable one, from
   the array and from an object that inherits it (calls counted; fails if
   `getOwnIndexed` returns the accessor cell, or if a read skips the array
   although the element is an accessor), put through a setter, put to
   a non-writable element (sloppy: ignored; strict: TypeError; fails if
   the descriptor lookup ignores entry flags, because that refuses the put
   first; `SparseArrayTest.SetOwnIndexedRefuses` is what fails if
   `setOwnIndexed` ignores them), on a frozen sparse array a put
   to a data element fails the same way and a put to an accessor element
   calls its setter (counted), and on a frozen dense array a put to an
   existing element through the numeric fast path fails (fails if
   `setOwnIndexed` does not test for a frozen class), delete of a
   non-configurable
   element (fails if `deleteOwnIndexed` ignores entry flags), `in`,
   `Object.keys`/`getOwnPropertyNames` order (indices ascending, then
   `length`; fails if enumeration walks the dense range), `for-in`,
   `JSON.stringify`, `sort` with holes, `slice`, `splice`, `indexOf`,
   `length` truncation that stops at a non-configurable element (the
   resulting `length` and, in strict mode, the TypeError), redefinition
   `{get: sameGetter}` of an accessor element with a setter keeps the
   setter (fails if `done` stores the supplied payload), with unchanged
   attributes `{value: 5}` on a configurable, non-writable element and
   `{get: newGetter}` on a configurable accessor element that has a setter
   both succeed, the second keeping the setter (fail if a refused
   `setOwnIndexed` is not followed by `putOwnIndexedEntry`),
   `{writable: true}` on a configurable accessor element turns it into a
   data element whose value is `undefined` (the `needSet` without a
   payload), `{enumerable: false}` on an accessor element keeps both its
   getter and its setter (`done` with changed flags stores the current
   accessor),
   `preventExtensions` + redefining every element as non-configurable,
   then `Object.isSealed` is false while one element is still
   configurable and true after it is redefined too (the false case
   fails if `checkAllOwnIndexed` reads the dense range, which is empty
   and passes vacuously).
4. **INV-5**: on an array with no named accessor, define element 0 as
   an enumerable accessor (`{get() { n++; return 7 }, enumerable: true}`;
   `defineProperty` defaults `enumerable` to false, and the fast path
   skips non-enumerable elements), then
   `HermesInternal.copyDataProperties({}, a)`; expects
   `typeof target[0] === "number"`, `target[0] === 7` and `n === 1`.
   Fails if `mayHaveAccessor` is not set: the fast path copies the
   `PropertyAccessor` cell.
5. **Index-like writers**: `HermesInternal.copyDataProperties([],
   {"0": 7})` gives an array with element 0 and `length` 1, and
   copying into a non-extensible array throws TypeError (fails before
   the target guard: a named property, `length` 0; or the slow path's
   assert). An `excludedItems` object whose prototype is a proxy with a
   `has` trap that deletes source properties: the trap is not called
   (fails if the named callback still walks the prototype chain). A
   Node-API addon test in `test/napi` (built like `text_encoder_addon`,
   with an `add_library` block in `unittests/napi/CMakeLists.txt` and an
   entry in the addon dependency list of `CMakeLists.txt:786-792`; run
   with `%hermes -Xhermes-internal-test-methods` as
   `test/napi/text-encoder-napi.js` is, since only the `hermes` console
   loads native modules, and only in the CMake build, which is the only
   one with Node-API) calls `napi_define_properties`
   on an empty array and on an `Arguments` object that has no own `"0"`,
   with `utf8name = "0"` and `napi_default` attributes (non-default, so
   T3), and with a `Symbol("0")` name. It checks
   `HermesInternal.isSparseArray`, the element and its descriptor, that
   the array's `length` is 1 and the `Arguments` object's `length` is
   unchanged, and that the symbol property is a symbol property and
   leaves the array dense. Before the change the named definition asserts
   on an index name in builds with slow debug checks, and elsewhere leaves
   the array's `length` at 0.
6. **Symbols with numeric descriptions** (the prerequisite): already
   covered in the base by `test/hermes/symbol-index-like-description.js`
   and `ArrayTest.SymbolKeyIsNotIndexLike`. The new lit test only adds
   that `a[Symbol("5")] = "sym"` leaves a dense array dense
   (`isSparseArray` false).
7. **Sparse Array.prototype**: warm the cached prototype check with
   `[0, , 2].join()`; then
   `Object.defineProperty(Array.prototype, 1, {value: 42, writable: false,
   configurable: true})`, a data element with other attributes, so that
   conversion is the only class change (an accessor would also set
   `mayHaveAccessor`, a second class change that bumps the epoch on its
   own); expect `"0,42,2"` from `[0, , 2].join()`, `1` from
   `.indexOf(42)`, and `slice()` with an own element 1 equal to `42`;
   then `delete Array.prototype[1]` and expect `"0,,2"`. Fails if
   `checkAndCacheProtoForFastPath` ignores the flag, and separately if
   the class commit skips the epoch bump (the warmed cache would pass).
   Then the same inside one `JSON.stringify([obj, , 2])` call, where
   `obj.toJSON` converts `Array.prototype` the same way: the hole prints
   `42`. This case is a separate lit file, so that it starts with a dense
   `Array.prototype` and `JSON.stringify` enters its fast path (after the
   first case, `Array.prototype` stays sparse). Fails if
   `holesAreNotInherited` passes on the stale epoch.
8. **Arguments**: `defineProperty(arguments, 0, {writable: false})` and
   a far write on `arguments`.
9. **Native named access** (`unittests/API`). With the prerequisite, on
   dense arrays only: on `[ , 20]` with `Array.prototype[0] = 10`, JSI
   `hasProperty(PropNameID "0")` is true (fails before:
   `hasNamedOrIndexed` returns false on the fast array's miss);
   `deleteProperty(PropNameID "1")` removes element 1 (fails before:
   `deleteNamed` leaves it); the same calls with a name that is not an
   index are unchanged. With the sparse mode, on a sparse array:
   `hasProperty(PropNameID "5")` for an own entry 5 is true, then
   `deleteProperty(PropNameID "5")` removes it and `hasProperty` is false
   (fail if the sparse branch of `haveOwnIndexed` or of `deleteOwnIndexed` is
   missing).
10. **Transfer list**: with test methods enabled, build `[buffer]`,
   define a configurable non-default element at index 1 (the array goes
   sparse), set `length = 1`, then serialize with that transfer list
   through the JSI unit tests (`HermesSerializationTest` in
   `unittests/API/APITest.cpp`, compiled only with `JSI_UNSTABLE`, so in
   a CMake build with `-DJSI_UNSTABLE=ON` or BUCK's
   `HermesUnitTests_JSIUnstable`); the buffer transfers.
   Fails with "non-transferable value" if the read uses `at()`.
11. **Unit tests** (`unittests/VMRuntime/ArrayTest.cpp`): after T1, T2
   and T3 through the `JSObject` API, `isSparse()` holds and
   `getClass()->getHasIndexLikeProperties()` is false. Fails before the
   change: the flag is true.
12. **GC** (`unittests/VMRuntime/SparseArrayStorageTest.cpp`, modeled on
    `ArrayStorageTest.cpp`):
    - fill a sparse array to capacity with entries whose values are
      young objects reachable only through the storage, then insert a
      non-inlinable double (`0.1`) so growth is followed by a boxing
      allocation, in an HV32 build with Handle-SAN, with the fixture's
      sanitize rate set to 1.0 (the runtime flag `-gc-sanitize-handles`,
      `include/hermes/VM/RuntimeFlags.h:44-56`, which unit tests set with
      `GCSanitizeConfig::Builder().withSanitizeRate`; the default under
      Handle-SAN is 0.01, and `lib/VM/GCBase.cpp:987-990` samples it) so
      that every allocation runs a young collection
      (`include/hermes/VM/HadesGC.h:1717-1726`); check every value and
      the new one. Fails if the grown cell is not published before the
      boxing allocation, or the value is encoded inside the scope.
    - in the same configuration, through `putComputed`, add an element at
      index `1 << 20` with the value `0.1` to a dense array and to a
      sparse array, both with a young object element: the new length and
      the value both box, so both of `putNewElementAndLength`'s encodings
      allocate after its reservation. Check the length, the new value and the
      young object. Fails if an encoded value is held across the other
      encoding's allocation.
    - erase entries, add some of the keys again, and grow, which drops the
      others, with collections in between; check values. Fails if a deleted
      entry keeps its value alive or loses the new one.
    - grow a sparse storage past the normal maximum cell size (a jumbo
      cell) with young referents, force a young collection, check
      values.
    Concurrent-marking races are not deterministically testable; the
    design relies on using each barrier as `ArrayStorageBase` does.
    The map itself, in the same file: random inserts, deletes, re-inserts and
    lookups agree with a `std::map`, for keys at several fixed distances (fails if
    a search stops at a deleted entry or misses a key after growth, or if the keys
    are not sorted when they have to be); every full storage with a capacity up to
    24 ends a search for a missing key; after all elements were deleted, the same
    keys can be added again in another order (fails if a slot of the table is not
    freed); an element
    keeps its position when others are deleted, and gets it back when it is added
    again; growth doubles, keeps or shrinks the capacity by the number of elements,
    down to 4; `truncate` agrees with the `std::map` too, for elements in and out
    of order, sealed arrays and elements that are not configurable, drops the
    deleted entries, sorts the others after a few calls, replaces the storage when few elements are left, and keeps it
    if the heap has no room for the new one; and in a
    full storage that cannot grow, a deleted element can be added again, by
    definition, assignment and at the `length`. A weak reference shows that a
    deleted entry does not keep its value alive. The largest capacity is checked
    by a `static_assert` with 64-bit arithmetic.
13. **JIT**: `test/jit/array-sparse-convert.js` (`REQUIRES: jit`) has a
    function with a variable-index load, a constant-index load and a
    variable-index store, warmed on a dense array; then the same array
    converts (T1, and separately T2), and the function runs again. Its
    RUN lines diff interpreter and JIT output, as
    `test/jit/putbyval-inline-emitted-arm64.js:8-9` does. Emission is
    checked in backend-specific companions
    (`test/jit/array-sparse-convert-emitted-arm64.js`,
    `test/jit/x86-64/array-sparse-convert-emitted.js`) with
    `-Xdump-jitcode=3` FileCheck, `REQUIRES: jit-arch-*` and
    `UNSUPPORTED: handle_san || gc_malloc`. The store tier is emitted only
    with Hades (`HERMES_JIT_INLINE_SAFE_STORE`,
    `include/hermes/VM/JIT/Config.h:82-86`), which is why the existing
    x86-64 store-emission test excludes `gc_malloc`
    (`test/jit/x86-64/putbyval-inline-emitted.js:12-17`). The store mask
    bit is not separately testable (INV-2 masks it).
14. **Failed reservation**: a VM unit test with a fixed heap budget
    (`TestGCConfigFixedSize`, as `unittests/VMRuntime/GCBasicsTest.cpp:732-737`
    and `:788-809` use to make a jumbo allocation fail), with the
    fixture's sanitize rate set to 0: under Handle-SAN
    `TestGCConfigFixedSize` inherits a nonzero rate
    (`unittests/VMRuntime/VMRuntimeTestHelpers.h:42-55`, `:186-196`) and
    Hades then ignores the heap limit (`lib/VM/gcs/HadesGC.cpp:3607-3618`).
    The elements are booleans, because Handle-SAN boxes every number, and those
    would not fit in the heap.
    Each case makes the needed cell not fit and expects `RangeError`,
    with `length`, every existing element and its descriptor unchanged:
    through `putComputed`, an element at or above the current `length` of
    a large dense array, far enough to need T1, and an element at or
    above the `length` of a full large sparse array (growth); through
    define, an element with other attributes below the `length` of a
    large dense array (T3); and a far write to a large `Arguments`
    object (T1). The first two fail if `length` is written before the
    reservation; the last two if the store changes anything before its
    allocations. Every case also checks that the requested index is still
    absent and that a failed T1 or T3 conversion left the array dense
    (`isSparse()` false). `RedefineEnumerable` does the same for other attributes
    of an existing element (T2), see "Risks".
15. **Tests to update**: `HeapSnapshotRuntimeTest.ArrayElementsCaptureNumeric`,
    `ArrayElementsNoNumeric` and `GetSnapshotIDThenCaptureNumeric`
    (`unittests/VMRuntime/HeapSnapshotTest.cpp:1318-1547`) build
    `a[10] = {}; a[15] = 222; a[(1 << 20) + 1000] = 333`, which is now a
    sparse array: `array->at(runtime, 10)` (`:1334`, `:1426`) and
    `array->at(runtime, 15)` (`:1520`) return empty and become reads of
    the own element, and the expected edge list (`:1345-1392`), where the
    far element already is an `Element` edge (from the named property,
    `lib/VM/JSObject.cpp:3029-3043`), gets the three `Element` edges in
    key order. These tests are built only with
    `HERMES_MEMORY_INSTRUMENTATION`.

16. **Native named access through a `Proxy`** (`unittests/API`,
    `ProxyPropNameID*`): get, has, set and delete of a dense element, and of an
    accessor element of a sparse array through two proxies (calls counted, with
    the `Proxy` as the receiver). They fail without the part of the change that
    they cover, except that a set of a dense data element worked before. A
    third test checks that every trap gets the index as a string (fails if the
    computed operation passes the number on).

17. **Elements that an object does not have**
    (`test/hermes/array-absent-index.js`): reads, `in` and assignments in both
    modes, for a hole, an index past the end, an empty and a sparse array, and
    for arguments, String objects and typed arrays: with a null prototype, with a
    value, a read-only value, a getter, a setter, a `Proxy` and a lazy function in
    the prototype chain (receivers and the calls of the traps checked), and for
    arrays that are not extensible or have a read-only `length`. The expected
    output is that of the base. It fails if a search skips the prototype, passes
    the prototype as the receiver, tests `extensible` before it calls a setter, or
    adds an element that a prototype forbids. Assignments to elements that exist
    cover the results of `setExistingOwnIndexed` and the conversions of the typed
    arrays, `test/hermes/typedarray-detached.js` a detached buffer, and
    `BoxValueOfExistingElement` a box that moves the storage.
18. **Copying a whole array** (`test/hermes/array-sparse-copy.js`): `concat`,
    `apply`, spread, `for-of`, `Array.from` and typed arrays print the same for a
    dense and for a sparse array, as in node: with holes, a getter as an element, a
    value, a getter or a `Proxy` in the prototypes, and a getter that changes the
    array during the copy (fails if a hole does not get to the prototypes, or if
    `concat` treats an accessor of a sparse array as a hole). An arguments object with
    a `length` above 2^32 (`array-sparse-arguments.js`) fails if a number that is not
    an index finds the element with its lower 32 bits.

One part has no effect of its own that JS can see. `sparseIndexed` in the
template of `arrayFastPathCheck` changes nothing alone: the empty dense range
rejects every sparse array that has a length, and for an empty one the callers
compare the class as well or return early. It is there for the asserts and for
safety.

Verification runs lit and the unit tests in a Debug ASan build, in a
Release build with `-DHERMES_ENABLE_DEBUGGER=ON
-DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2 -DJSI_UNSTABLE=ON`,
and in an HV32 Handle-SAN build with the Hades GC
(`-DHERMESVM_HEAP_HV_MODE=HEAP_HV_PREFER32
-DHERMESVM_SANITIZE_HANDLES=ON`), plus test262 `built-ins/Array` and
`built-ins/Object/defineProperty`. The JIT emission tests check only their
`SPEC*` lines. The arm64 ones, and the rest of the lit and unit tests, run on
arm64 Linux with BUCK, with 32-bit heap values.

## Performance

Dense arrays are the common case, and they must not get slower. Each
change is measured before it is squashed: a Release build, callgrind
instruction totals, against `5d302eccaadf`, or `b012aa11b51d` after the stack was
rebased, on the array and object
microbenchmarks used for the base's ArraySetLength work plus at least one
benchmark per row of the table below, covering present elements, absent
elements and empty arrays where the row distinguishes them, and appends
both within the storage's capacity and past it. A benchmark that gets
slower is fixed or brought to the owner with its numbers. The guards that
the table calls "one mask test" are also checked in the generated code,
for x86-64 and for arm64 (where a mask must be a run of adjacent bits to
fit one instruction, "The class flag"). For arm64, with 32-bit heap values, the
stores, the misses, the appends and the object rest benchmark were also
measured, as the number of instructions that `qemu-aarch64` executes.

Every place the design touches a dense path:

| Dense path | Added cost | How |
|---|---|---|
| `hasFastIndexProperties()` and its callers, such as `tryGetFastArrayElement` | none | one more bit in the same mask test of the class flags |
| JIT load and store tiers | none | the range test is unchanged (INV-2); the store tier's mask is a different immediate, already built in a register on arm64 |
| `arrayFastPathCheck`: array builtins, `JSON.stringify`, JSI push | none | one more bit in the template |
| `haveOwnIndexed`, `getOwnIndexedPropertyFlags`, `getOwnIndexed`, `deleteOwnIndexed` on a present element | none | the sparse branch is on the miss path ("ObjectVTable methods in sparse mode") |
| a read of an absent element (a hole or an index outside the range) with a number as the key; `in` | less work: -16% to -19%; -6% | one test for each array that does not have it, but the array itself is searched once and not twice ("Element access") |
| a store to an element that exists, by number, outside of the inline code of the JIT | less work: -5% to -14%, typed arrays -13% to -20% | one call through the vtable, not two ("Element access") |
| a store of a `BigInt` in a typed array; of anything in a `String` | less work: -34% and -7%, forced JIT -43% and -48%, by the instructions of a loop | typed arrays store a `BigInt` without a conversion, and a `String` says at once that its characters are read-only |
| a store of a boolean in a `Uint8ClampedArray` or a `Float16Array` | 8 instructions in the interpreter (3%); forced JIT -1% | the conversion is out of line |
| a read of a character of a `String` with a forced JIT; `Reflect.ownKeys([])`; `Object.assign({}, [])`; `in` on a `Proxy` without the element | 1 instruction (0.7%); 5 (0.5%); 1 (0.1%); 6 (0.3%) | the tests for a sparse array and for a `Proxy`, and other code from the compiler |
| an assignment to an element that a prototype has, as a value or a setter | less work: -17% to -24% | the array is searched once and not twice |
| `getOwnPropertyDescriptor` of an absent element, a read of one with a string as the key, `forEach` over an array with a hole | one test for each array that does not have it; +0.6%, +0.5% and +0.01% | the miss path then reports absence |
| `setOwnIndexed`, a store to an element that exists, or that a frozen array refuses | none | the `frozen` and range tests come first, as today |
| `setOwnIndexed`, a store of a new element (an array that a builtin fills) | none: about one instruction less | one test of the kind of the storage cell. The function no longer has two locals to initialize, which were for a named property |
| define of an existing element with unchanged attributes | none | the mode is tested only after `setOwnIndexed` fails ("Define") |
| new element at or above `length` through `putComputed` | less work: -16% to -26% | the array is searched once, and the `length` lookup and one `putNewElementAndLength` replace `putNamed_RJS` and `setOwnIndexed` ("Commit order") |
| new element at or above `length` through define | less work: -1.5% to -2.1% | one `putNewElementAndLength` replaces `setOwnIndexed` and `setLength`, without the frozen test and the length comparison |
| `JSArray::setLength` with a number that is not an array length | three instructions, before the `RangeError`; +0.02% | the enlarging path is inlined into the function that converts the value |
| `JSArray::setLength`, shrinking | one test fewer; about -2% | `sealed | frozen | sparseIndexed` is one mask test of adjacent bits; the index-like branch becomes an assert |
| `getOwnIndexedRange` | three instructions per call when the range is not empty, and one more test when it is | the test of `elemCount_`, then the test of the mode: the dense range is empty then, and a sparse array's range is not |
| `getOwnPropertyKeys`, `forEachOwnPropertyWhile` | one test per call, none per element. The keys and names of an empty array are 0.6% faster | the mode selects one of two loops ("Enumeration") |
| `copyDataProperties` fast path (object spread and rest) | one class-flags test per call; spread is 0.3% faster and rest 6.7% | the target guard. Its exclusion test becomes an own-only lookup, cheaper than today's prototype walk on a miss. Each definition's result is tested for an exception, as today |
| native access by name (`getNamedOrIndexed` and the other three) to an object that is not a `Proxy` | none on x86-64; one instruction on arm64 | `indexedStorage | proxyObject` is one mask test ("Prerequisites"). On arm64, a test of two bits is `tst` and `b.ne`, where one bit takes a single `tbnz` |
| the same to a `Proxy` | the test for an index name: about 50 instructions for `hasNamedOrIndexed` with a name that is not an index (464 to 514 for a JSI `hasProperty`). The other three are not measured | the flags do not say if the target has elements |
| `hasNamedOrIndexed` with the index of a hole | 139 to 440 instructions for a JSI `hasProperty` on a dense array | the prototype chain has to be searched. Today it is not, which is the bug that "Prerequisites" fixes |

These are the only additions. The percentages are callgrind instruction totals
of whole benchmarks against the base, on x86-64. The arm64 numbers agree, in the
interpreter with 32-bit heap values: -13% to -16% for a read of an absent element,
-4% to -5% for `in`, -9% to -14% for stores to elements that exist, -20% for typed
arrays, -20% for appends by assignment, -2.6% by definition, -5.9% for object rest,
+0.7% for `getOwnPropertyDescriptor` of an absent element, +0.8% for a read of one
with a string as the key, and at most +0.02% for calls and reads of elements that
exist. The last two rows, and the cost of native access by name on arm64, are the
price of fixing bugs.

Calls cost the same as at the base, also from Static Hermes code
(`sp_call_builtin`, `sp_call_bound`), because the placeholder kinds keep the
range tests of the callables as they were ("SparseArrayStorage"). The
three placeholders together cost about 1500 instructions at startup, in
`buildMetadataTable` and in `JSObject::numOverlapSlotsForCellKind`, which only
startup calls. The interpreter with an empty program still executes about 2200
instructions fewer than at the base, of 7.5 million.

Compared with today's named fallback:

- **Sparse arrays:** an access is a hash lookup of a number, instead of a string
  conversion, interning and a hash lookup. It needs no hash if the element is as
  many entries after the first one as its index is after the first key
  ("Operations"), as every element of an array that converted without holes is,
  also after others are deleted. An insert and a delete take amortized constant
  time, as expected for a hash table. Listing the keys in order copies them to
  native memory, and sorts them unless they were added in ascending order.

  Instructions for one operation, x86-64, interpreter, for arrays of 1000 elements,
  without the loop around it, today and now:

  | operation | today | now |
  |---|---:|---:|
  | read a far element | 832 | 111 |
  | read an element that does not exist | 987 | 338 |
  | write a far element | 865 | 206 |
  | add a far element | 2451 | 743 |
  | read an element that was dense when the array converted | 12 | 85 |
  | write such an element | 812 | 179 |

  Release builds, wall time in ns for one operation on arrays whose elements are
  all far from each other, by the number of elements, today and now:

  | operation | 1000 | 100000 | 1000000 |
  |---|---:|---:|---:|
  | add an element | 393, 117 | 667, 153 | 828, 235 |
  | read, in the order of insertion | 130, 23 | 173, 41 | 381, 105 |
  | read, in random order | 133, 24 | 308, 54 | 848, 189 |
  | read an element that does not exist | 160, 65 | 212, 79 | 386, 158 |
  | `in` | 122, 28 | 274, 51 | 652, 165 |
  | write | 140, 37 | 302, 70 | 677, 297 |

  Today, the elements of a dense chunk stay dense when others are added far from
  it, and only the far ones are named properties. Now the array is one hash table.
  So reads were faster if nearly all elements are in the chunk. Wall time in ns to
  read each of 10000 elements, with the loop, by the part of them that is far:

  | far elements | one | 5% | 10% | 20% | 50% | 75% | all |
  |---|---:|---:|---:|---:|---:|---:|---:|
  | today | 15 | 24 | 29 | 43 | 82 | 108 | 140 |
  | now | 28 | 26 | 26 | 27 | 30 | 35 | 36 |
  | today, forced JIT | 11 | 17 | 23 | 36 | 75 | 102 | 141 |
  | now, forced JIT | 22 | 23 | 24 | 24 | 26 | 30 | 31 |

  Other operations on arrays that converted because one element got other
  attributes, in ms for 100000 elements in arrays of 1000, today and now, without
  the time to make the arrays and to convert them:
  `delete` in ascending order 10, 3; `pop` of all elements 22, 12; 10 passes of
  writes 122, 29; 10 passes of reads 10, 18, and with a forced JIT 6, 17. The
  conversion takes 20 ms for 1000000 elements, and nearly nothing today.

  Operations on a whole array of 10000 elements that converted because one element
  got other attributes, in instructions, interpreter:

  | operation | today | now | |
  |---|---:|---:|---:|
  | `concat` | 465000 | 724000 | +56% |
  | `f.apply(null, a)` | 264000 | 544000 | +106% |
  | `includes` | 755000 | 1124000 | +49% |
  | `for-of` | 1216000 | 1755000 | +44%, forced JIT +67% |
  | `[...a]` | 1501000 | 2071000 | +38% |
  | `new Int32Array(a)` | 2637000 | 3347000 | +27% |
  | `new Set(a)` | 3712000 | 4444000 | +20% |
  | `join` | 4475000 | 4786000 | +7% |
  | `Object.keys` | 3864000 | 3734000 | -3% |
  | `sort` | 62472000 | 47840000 | -23% |
  | `map` | 10294000 | 5054000 | -51% |
  | `slice` | 8238000 | 2998000 | -64% |
  | `JSON.stringify` | 10682000 | 3699000 | -65% |
  | `indexOf` | 7898000 | 2656000 | -66% |

  Those that are slower read the dense chunk without a call today. Setting the
  `length` of such an array to half of it takes about 5 ns for each element that goes
  away, because each one is cleared in the hash map, and nearly nothing today.
- **Memory of a sparse array:** 15 to 21 bytes for each entry of the capacity in
  HV32 builds and 19 to 25 in HV64 builds, against a named property's
  property-map entry plus a slot today.

## Risks

- A caller outside the audited list that reads `ArrayImpl` internals
  on a user-visible array without `arrayFastPathCheck`,
  `hasFastIndexProperties()` or an `empty` fallback. The dense-only
  accessors assert in debug builds.
- A writer outside the audited list that adds an index-like named
  property to an `ArrayImpl`. The `addOwnPropertyImpl` assert catches it
  in debug builds.
- Slower reads of an array that converted although less than about 10% of its
  elements are far or have other attributes. They take a hash lookup, where today
  they are inline. The numbers are under
  "Performance". None of 36 benchmark programs in `benchmarks/` that were run,
  among them Octane, creates a sparse array.
- One defineProperty with non-default attributes on a large dense array
  converts every element. Rare in practice; the same call today makes
  every later write to that array slow.
- Every conversion allocates the whole sparse storage, 15 to 25 bytes for each
  element, while the dense one is still alive. So whatever converts a huge array (a
  write far from its elements, a changed attribute, or a new element with other
  attributes) can throw a `RangeError`, and leave the array as it was, where today
  it succeeds: today's code adds one named property. For example, an array of 1.2
  million elements in a heap of 32 MB cannot convert, and in one of 64 MB it can.
  The tests `RedefineEnumerable` and `FarAssign` ("Tests", 14) expect the error.
  **The owner accepts this** (2026-12-26).
- The hash is not seeded, and it can be inverted, so indices can be chosen that
  all start at the same slot. Adding `n` of them takes quadratic time (16000 take
  3.4 billion instructions, today 0.1 billion). That needs intent, not bad luck:
  multiples, coordinates and timestamps do not collide. The hash tables for
  strings, `Map` and `Set` in this VM are not seeded either.

## Files

- `include/hermes/VM/CellKinds.def`, `include/hermes/VM/CellKind.h`,
  `include/hermes/VM/GCBase.h`, `lib/VM/gcs/FillerCell.cpp` (the placeholder
  kinds, their assertions and metadata),
  `include/hermes/VM/HermesValueTraits.h`,
  new `include/hermes/VM/SparseArrayStorage.h`, new
  `lib/VM/SparseArrayStorage.cpp`, `lib/VM/CMakeLists.txt` (BUCK globs
  `lib/VM`).
- `include/hermes/VM/HiddenClass.h`, `lib/VM/HiddenClass.cpp`:
  `sparseIndexed` after `frozen`, `noExtend` after `sparseIndexed`,
  `isSparseIndexed()`, the `updateClassFlags`
  dictionary branch.
- Prerequisite, its own change: `include/hermes/VM/JSObject.h`,
  `lib/VM/JSObject.cpp` (`hasNamedOrIndexed`, new
  `deleteNamedOrIndexed`), `API/hermes/hermes.cpp`
  (`deleteProperty(PropNameID)`), `unittests/API`, dz 01a29aba closed.
- Its own change too: the same two files (the test for a `Proxy` in
  `getNamedOrIndexed` and the other three), `unittests/API`.
- `include/hermes/VM/JSArray.h`, `lib/VM/JSArray.cpp`: field type,
  accessors, `isSparse`, `getOwnDataElement`, `convertToSparse`,
  `putNewElementAndLength`, `putOwnIndexedEntry`, `sparseArrayIndices`,
  vtable branches, T1, `setLength`, snapshot edges, creation asserts;
  `clearElementIgnoringSeal` and `deleteElementAt` removed.
- `include/hermes/VM/JSObject.h`, `lib/VM/JSObject.cpp`: predicates,
  `updateClass` access, define branches, commit order, enumeration
  loops, `addOwnPropertyImpl` assert, the search for an absent index.
- `include/hermes/VM/JSTypedArray.h`, `lib/VM/JSTypedArray.cpp`,
  `include/hermes/VM/PrimitiveBox.h`, `lib/VM/PrimitiveBox.cpp`:
  `setExistingOwnIndexed` of typed arrays and of `String` objects.
- `lib/VM/JSLib/Array.cpp`: class-flag template, proto check, `concat`,
  `toReversed`.
- `lib/VM/Operations.cpp`, `lib/VM/Interpreter-slowpaths.cpp`: `for-of`.
- `lib/VM/JSLib/HermesBuiltin.cpp`: `copyDataProperties` target guard
  and failure handling, array spread.
- `API/napi/hermes_napi_object.cpp`: index names on `ArrayImpl` targets.
- `lib/VM/SerializedValue.cpp`: transfer-list read.
- `lib/VM/JIT/RuntimeOffsets.h`, both `JitEmitter-property.cpp`: mask
  and asserted constants; `doc/JIT.md`; the JIT emission tests that spell them
  out.
- `lib/VM/Runtime.cpp`: census.
- `lib/VM/JSLib/HermesInternal.cpp`, `include/hermes/VM/NativeFunctions.def`:
  `isSparseArray`.
- Tests listed above, with the helpers that they need in
  `unittests/VMRuntime/VMRuntimeTestHelpers.{h,cpp}`; the Node-API addon
  `test/napi/define_properties_addon/define_properties.c`; and
  `unittests/VMRuntime/CMakeLists.txt`, `unittests/napi/CMakeLists.txt` and
  `CMakeLists.txt`, which build them.

## History

- Round 1 (Codex): 15 findings. Accepted 13: encoding inside the
  no-alloc scope, growth publication, `copyDataProperties` (named
  writes and JS in the callback), the transfer list, failed insertion
  after the length update, the dictionary-class window, private access,
  growth near the capacity limit, test isolation, `GCCell::classof`
  (dropped), audit wording, and two cost claims. Two (the
  ArraySetLength ordering bugs and the JSON.stringify prototype getter)
  are shared by today's dense arrays, reproduced on a 2026-11-26 build
  against node, and moved to "Not in scope".
- Round 2 (Codex): the resolutions above, refined for the transfer list
  (own data elements, no `Get`), the HV32 length encoding (commit order),
  the `done` case of accessor redefinition, the `copyDataProperties` slow
  path's assert, JIT tier emission checks and a GC test at the boxing
  allocation. Codex also found the `napi_define_properties` writer.
- Round 3 (Codex): T3 conversion and accessor-class preparation moved
  into `reserveForNewElement`, and the length steps limited to `JSArray`;
  the `copyDataProperties` exclusion lookup made own-only; the
  symbol/string confusion in `symbolToArrayIndex` (a pre-existing bug,
  dz 01a29180-1011) made a prerequisite; the key and flags writes added
  to insert; the dictionary-class wording corrected; tests tightened
  (`isSealed` both ways, Node-API representation and symbol cases,
  Handle-SAN rate, JIT emission gating). The out-of-scope items are filed
  as dz issues, referenced in "Not in scope".
- Round 4 (Codex): ACCEPT WITH CHANGES. Applied: INV-4's `length` clause
  restated for `concat`'s provisional length; allocation failure made
  recoverable (`MayFail::Yes`) and tested with a fixed heap budget
  instead of being called unreachable; value-encoding allocations
  described exactly; the MallocGC gate for the JIT emission tests.
- Round 5 (Codex): ACCEPT WITH CHANGES. Applied: the commit-order
  sentence and the range-reader list qualified for `concat`; the
  failed-reservation test's sanitize rate and index pinned.
- Refresh (2026-12-22): moved to the base `5d302eccaadf`, where the
  prerequisite and the three shared bugs are fixed, and master has fixed
  the sealed redefinition separately (23b4ba37aeda), whose helper goes away
  with the conversion; every `file:line` re-verified. New "Performance"
  section, because dense arrays must not get slower: the sparse branches
  of the `ArrayImpl` methods moved off dense hits, the `frozen` and
  `sealed` tests shared with `sparseIndexed`, the define of an existing
  element with unchanged attributes kept on `setOwnIndexed` with the sparse
  case on its failure path, and the commit order limited to elements at or
  above `length`. `JSON.stringify`'s hole check added to the checks that
  rely on the epoch.
- Refresh round 1 (Codex): REWORK, 10 findings, all accepted. Native named
  access by an index name: has and delete fixed first as a prerequisite,
  and named access through an object without indexed storage recorded as
  out of scope (dz 01a29ff9-55c4). Performance: dense misses and empty
  ranges counted, the enumeration loops split, `sparseIndexed` placed
  after `frozen` so its masks fit arm64 immediates, and the three reserve,
  length and store steps merged into `putNewElementAndLength`. Below
  `length` the store order is specified and tested for failure.
  `InternalForce` excluded by assert. The concat T1 case explained. Tests
  fixed: a data descriptor for the prototype epoch, a same-call
  `JSON.stringify` case, frozen accessor and dense cases, the Node-API
  baseline, the heap-snapshot tests, test facilities and builds.
- Refresh round 2 (Codex): REWORK. New: the merged append held an encoded
  value across the other encoding's allocation; it now stores the length
  before it encodes the value, with an HV32 Handle-SAN test. The
  failed-store tests also check that the index stays absent and a failed
  conversion leaves the array dense; the same-call `JSON.stringify` case
  moved to its own file; the native named access tests split into
  prerequisite and sparse parts.
- Refresh round 3 (Codex): ACCEPT WITH CHANGES. Applied: the value is
  encoded before the store's `NoAllocScope`; the sparse native-access test
  checks an own entry with `hasProperty` before and after the delete.
- After round 3, from plan research: the new kind renumbers later kinds,
  which 15 JIT lit tests spell out; `HermesValueTraits.h` added; two
  citations corrected.
- During the implementation, from measurements: the kinds from `Arguments` to
  `FastArray` keep their numbers, and so do the 15 JIT lit tests;
  `noExtend` moved, so that `sealed`, `frozen` and `sparseIndexed` share a
  byte; the "Performance" table corrected for `setOwnIndexed`,
  `getOwnIndexedRange` and an invalid `length`.
- After the final review of the implementation: the text follows the code in
  the names, in what `putNewElementAndLength` returns, in how the conversion of
  an element that exists goes away for every kind, in how `copyDataProperties`
  reports a refused definition and why it does not test `excludedItems`, and in
  what the tests of a refused put and of two flags cover. Native named access
  through a `Proxy` fixed, as its own change, in the functions that only native
  code calls; prototype chains stay out of scope. A lookup tries the position of
  a key without a hole before it, before it searches. "Performance" has the
  calls from Static Hermes and measured numbers, and "Risks" the slow deletes,
  sorts and reads of large sparse arrays, for the owner to decide.
- Code review (Codex) of the whole change: native `has` of an own element
  returns directly again. The tests of a failed reservation run under Handle-SAN
  too. "Performance" has the costs of native access to a `Proxy` and to a hole,
  and "Risks" the `RangeError` when converting a huge array, for the owner to
  decide, as the prototype limitation in "Not in scope". The owner accepted both
  later.
- Placeholder kinds: three before the callables, so that a call from Static
  Hermes code costs the same as at the base again. One placeholder was measured
  too: it moves the extra instruction to `isConstructor`. The row for those
  calls is gone from "Performance", which has the cost at startup instead. After
  the reviews (Codex: ACCEPT WITH CHANGES), assertions on the sizes of the
  ranges added, and the text says that the effect was observed with one compiler
  and one target.
- arm64 tested and measured, with BUCK and `qemu-aarch64`. `setOwnIndexed` tests
  for a sparse array only after an index misses the range, and not together with
  `frozen` at the start. That removes one instruction per store on arm64, and
  the cost of a store that a frozen array refuses, on both targets.
- Hash map instead of a sorted array (owner). The sorted array was the first
  idea, and was never compared. Its inserts and deletes moved the entries after
  them, so filling, emptying or sorting an array with 100000 elements took
  seconds. A read or `in` of an absent index no longer searches the array twice,
  which makes it faster than at the base, and not slower. The reviews of the design
  and of the code (Codex and a second reviewer) made `reserve` depend on the key,
  so that adding a deleted element again cannot fail, and added tests, among them
  for the greatest of several elements that are not configurable.
- Element access with one lookup (owner). Reads of truly sparse arrays were only
  about twice as fast as today, because an access went through the generic
  code and searched the storage twice. "Element access" is new. What also makes
  dense arrays faster is a commit of its own, before the sparse mode. The reviews (Codex
  and a second reviewer, with 1.7 million results compared with the version
  before) found no change of behavior. They led to one walk of the prototype chain
  for an assignment instead of up to three, and to tests for five mistakes that no
  test would have caught.
- Shrinking (new reviews of the finished stack, by Codex, Gemini and Paladin, asked
  for by the owner). Deleted entries used to stay until the storage grew. So cutting
  off one far element again and again took quadratic time, and an array that was
  emptied kept its storage. Now the deleted entries at the end go away, `truncate`
  is new, and an array that converted without holes needs no hash table. Two more
  rounds found programs that still took quadratic time, or sorted all entries too
  often, with elements that were added in no order; step 3 of `truncate` is the
  result. The operations that copy a whole array (`concat`, `apply`, spread,
  `for-of`) now read sparse elements directly, and typed arrays and `String` objects
  have a `setExistingOwnIndexed` of their own that does not convert twice.
- Rebased onto e57bc2ef66a4 (2026-12-26). `ClassFlags` widened to 32 bits (owner),
  because D141168291 needs the last of the 16 too. D139984452 has landed, so `in`
  and native `has` agree for typed arrays, and `in` tests for one before it goes on
  to the prototype.
