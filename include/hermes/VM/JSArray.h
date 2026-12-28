/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_JSARRAY_H
#define HERMES_VM_JSARRAY_H

#include "hermes/Support/sh_tryfast_fp_cvt.h"
#include "hermes/VM/IterationKind.h"
#include "hermes/VM/JSObject.h"
#include "hermes/VM/SparseArrayStorage.h"

namespace hermes {
namespace vm {

/// A common implementation of "Array-like" objects.
///
/// The elements are in one of two representations:
/// * Dense: a range of consecutive indices, which may have holes, in a
///   StorageType. Every element is a data element with all attributes set,
///   except those that sealing or freezing the array clears. An array starts
///   dense.
/// * Sparse: a hash map from an index to a value with its own attributes, in a
///   SparseArrayStorage. The class of the array says that it is sparse, for
///   code outside this class (\c ClassFlags::sparseIndexed). The dense range of
///   a sparse array is empty, so code that tests an index against the range
///   before it reads the storage needs no other test.
/// An array becomes sparse, and stays sparse, when it must store an element
/// that a dense one cannot hold: one whose index is too far away from the
/// storage range, or one with other attributes. So an element is never a named
/// property, and the class of an array never has index-like properties.
class ArrayImpl : public JSObject {
  using Super = JSObject;

 public:
  using size_type = uint32_t;
  /// StorageType is the underlying storage that JSArray uses to put the values
  /// into, when it is dense.
  using StorageType = ArrayStorageSmall;

 private:
  /// The first index contained in the storage. 0 if the array is sparse.
  uint32_t beginIndex_{0};
  /// Number of elements in the storage starting from \p beginIndex_. 0 if the
  /// array is sparse.
  uint32_t elemCount_{0};
  /// The indexed storage for this array: a StorageType, which may be null, if
  /// the array is dense, or a SparseArrayStorage if it is sparse.
  GCPointer<GCCell> indexedStorage_;

  friend void ArrayImplBuildMeta(const GCCell *cell, Metadata::Builder &mb);
  /// The x86-64 JIT emits an inline fast array element store that reads the
  /// three fields above directly; RuntimeOffsets is where their offsets are
  /// derived with offsetof().
  friend struct RuntimeOffsets;

 public:
  static bool classof(const GCCell *cell) {
    return kindInRange(
        cell->getKind(),
        CellKind::ArrayImplKind_first,
        CellKind::ArrayImplKind_last);
  }

  /// @name API for C++ users.
  /// @{

  /// Resize the internal storage. The ".length" property is not affected. It
  /// does \b NOT check for read-only properties.
  /// \pre the array is dense.
  static ExecutionStatus setStorageEndIndex(
      Handle<ArrayImpl> selfHandle,
      Runtime &runtime,
      uint32_t newLength);

  /// Set the size of the storage to be \p newLength which must >= the current
  /// size. The ".length" property is not affected. It does \b NOT check for
  /// read-only properties.
  /// \pre the array is dense.
  static ExecutionStatus increaseStorageEndIndex(
      Handle<ArrayImpl> selfHandle,
      Runtime &runtime,
      uint32_t newLength) {
    assert(
        newLength >= selfHandle->beginIndex_ + selfHandle->elemCount_ &&
        "Must be growing");
    // Check if the storage has already been initialized.
    if (LLVM_LIKELY(selfHandle->indexedStorage_)) {
      auto newElemCount = newLength - selfHandle->beginIndex_;
      auto *indexedStorage = selfHandle->getIndexedStorageUnsafe(runtime);
      // If the storage has sufficient capacity, just increase the size inline.
      if (LLVM_LIKELY(newElemCount <= indexedStorage->capacity())) {
        selfHandle->elemCount_ = newElemCount;
        StorageType::growWithinCapacity(indexedStorage, runtime, newElemCount);
        return ExecutionStatus::RETURNED;
      }
    }
    // Fall back to the general case.
    return setStorageEndIndex(selfHandle, runtime, newLength);
  }

  /// Update the element at index \p index. If necessary, the array will be
  /// resized, but if it is an \c JSArray, it's \c .length property will not
  /// be affected.
  [[nodiscard]] static ExecutionStatus setElementAt(
      Handle<ArrayImpl> selfHandle,
      Runtime &runtime,
      size_type index,
      Handle<> value) {
    return _setOwnIndexedImpl(selfHandle, runtime, index, value).getStatus();
  }

  /// Update an array element, which must exist in storage. Elements with value
  /// "empty" are assumed to exist for the purpose of this definition. This is
  /// only safe to do for arrays that were created by the caller, can be
  /// extended, are not sealed or frozen, and were never passed to user JS code.
  static void unsafeSetExistingElementAt(
      ArrayImpl *self,
      Runtime &runtime,
      size_type index,
      SmallHermesValue value) {
    // The array must be extendable (and by implication is not frozen or sealed)
    // because we don't know whether the element being set is empty or not.
    assert(
        self->getClass(runtime)->isExtensible() &&
        "this array cannot be extended");

    assert(
        index >= self->beginIndex_ && index < self->getEndIndex() &&
        "array index out of range");
    self->getIndexedStorageUnsafe(runtime)->set(
        index - self->beginIndex_, value, runtime.getHeap());
  }

  /// Convert the elements to the sparse representation, with room for
  /// \p extra more entries.
  /// If this fails, it throws a RangeError and the array stays as it was.
  /// \pre the array is dense.
  static ExecutionStatus
  convertToSparse(Handle<ArrayImpl> self, Runtime &runtime, uint32_t extra);

  /// Convert to sparse if dense, then insert or update the entry for
  /// \p index with \p flags and \p value, setting mayHaveAccessor first if
  /// \p flags.accessor. Does not consult writable: the caller validated.
  /// If this fails, it throws a RangeError and changes nothing that JS can
  /// observe.
  /// \param value the value, or the PropertyAccessor if \p flags.accessor.
  static ExecutionStatus putOwnIndexedEntry(
      Handle<ArrayImpl> self,
      Runtime &runtime,
      uint32_t index,
      PropertyFlags flags,
      Handle<> value);

  /// \return true if the array is in the sparse representation.
  bool isSparse(PointerBase &base) const {
    auto *storage = indexedStorage_.get(base);
    const bool res = storage && vmisa<SparseArrayStorage>(storage);
    assert(
        res == getClass(base)->isSparseIndexed() &&
        "the class and the storage must agree");
    assert(
        (!res || (beginIndex_ == 0 && elemCount_ == 0)) &&
        "the dense range of a sparse array must be empty");
    return res;
  }

  /// \return the first index of the array.
  size_type getBeginIndex() const {
    return beginIndex_;
  }

  /// \return the number of elements contained in the storage, starting from
  /// \p beginIndex_.
  size_type getElemCount() const {
    return elemCount_;
  }

  /// Set the elemCount_.
  /// Unsafe: caller must ensure that the number of elements in the storage are
  /// the same as the final elemCount.
  void setElemCountUnsafe(uint32_t elemCount) {
    elemCount_ = elemCount;
  }

  /// \return 1 + the index of the last element contained in the storage.
  size_type getEndIndex() const {
    return beginIndex_ + elemCount_;
  }

  /// Return the value at index \p index, or \c empty if the index is not
  /// contained in the storage.
  const SmallHermesValue at(Runtime &runtime, size_type index) const {
    // Optimized range check: index should be
    // [beginIndex_, beginIndex_+elemCount_). If we subtract beginIndex_ from
    // index, values smaller than beginIndex_ will wrap around to the top of the
    // range, so we can use a single comparison.
    index -= beginIndex_;
    return index < elemCount_ ? getIndexedStorageUnsafe(runtime)->at(index)
                              : SmallHermesValue::encodeEmptyValue();
  }

  /// \return the value of the own data element at \p index in either
  ///   representation, or \c empty if there is none or if it is an accessor.
  ///   This does not allocate.
  SmallHermesValue getOwnDataElement(PointerBase &base, uint32_t index) const {
    if (uint32_t rel = index - beginIndex_; LLVM_LIKELY(rel < elemCount_))
      return getIndexedStorageUnsafe(base)->at(rel);
    if (LLVM_UNLIKELY(isSparseByClass(base)))
      return getSparseStorageUnsafe(base)->getData(index);
    return SmallHermesValue::encodeEmptyValue();
  }

  /// Like \c getOwnDataElement(), for a number that may be too large for an
  /// array index. There is no element then.
  SmallHermesValue getOwnDataElement64(PointerBase &base, uint64_t index)
      const {
    // With 64 bits, no number that is too large gets into the range.
    if (uint64_t rel = index - beginIndex_; LLVM_LIKELY(rel < elemCount_))
      return getIndexedStorageUnsafe(base)->at(rel);
    if (LLVM_UNLIKELY(isSparseByClass(base)) && index < 0xFFFF'FFFFu)
      return getSparseStorageUnsafe(base)->getData(index);
    return SmallHermesValue::encodeEmptyValue();
  }

  /// Add an element with the default attributes to the sparse array \p self.
  /// The length does not change. If this fails, it throws a RangeError and
  /// changes nothing.
  /// \pre there is no element at \p index.
  static ExecutionStatus addSparseElement(
      Handle<ArrayImpl> self,
      Runtime &runtime,
      uint32_t index,
      Handle<> value) {
    return insertSparseEntry(
        self, runtime, index, SparseEntryFlags::defaults(), value);
  }

  /// Read an element that the inline path for a dense array has not found. This
  /// takes the index as a number, so a data element of a sparse array takes one
  /// lookup and no conversion.
  /// \pre \p selfHandle is an ArrayImpl, and \c at() is empty for \p index,
  ///   which is an array index.
  /// \param key the index as a number value.
  static CallResult<PseudoHandle<>> getNonDenseElement_RJS(
      Handle<JSObject> selfHandle,
      Runtime &runtime,
      uint32_t index,
      Handle<> key,
      Handle<> receiver) {
    auto *self = vmcast<ArrayImpl>(*selfHandle);
    assert(
        self->at(runtime, index).isEmpty() && "the element must not be dense");
    if (LLVM_UNLIKELY(self->isSparseByClass(runtime)))
      return getSparseElement_RJS(selfHandle, runtime, index, key, receiver);
    return getIndexWithoutValue_RJS(selfHandle, runtime, key, receiver);
  }

  /// Get a pointer to the indexed storage for this array, which must be dense.
  /// The returned value may be null if there is no indexed storage.
  StorageType *getIndexedStorageNullable(PointerBase &base) const {
    assert(!isSparse(base) && "the array must be dense");
    return vmcast_or_null<StorageType>(indexedStorage_.get(base));
  }
  /// Get a pointer to the indexed storage for this array, which must be dense.
  /// The indexed storage must not be null.
  StorageType *getIndexedStorageUnsafe(PointerBase &base) const {
    assert(!isSparse(base) && "the array must be dense");
    return vmcast<StorageType>(indexedStorage_.getNonNull(base));
  }
  /// Get a pointer to the storage of this array, which must be sparse.
  SparseArrayStorage *getSparseStorageUnsafe(PointerBase &base) const {
    assert(isSparse(base) && "the array must be sparse");
    return vmcast<SparseArrayStorage>(indexedStorage_.getNonNull(base));
  }

  /// Set the indexed storage of this array to be \p p: a StorageType, which is
  /// allowed to be null, if the array is dense, or a SparseArrayStorage if it
  /// is sparse.
  void setIndexedStorage(PointerBase &base, GCCell *p, GC &gc) {
    indexedStorage_.set(base, p, gc);
  }

  /// @}

 protected:
  /// Initialize the object with the supplied parameters.
  /// \param indexedStorage allocated storage for indexed properties. It can be
  ///   nullptr, which implies capacity and size of 0. We rely on this when
  ///   constructing array objects using the JavaScript Array() constructor,
  ///   since we don't know the length in advance.
  /// \tparam NeedsBarriers indicates whether write barriers are needed
  ///   for initializing writes in the constructor.  (In debug builds,
  ///   a claim that they are not necessary is checked dynamically,
  ///   which should find any incorrect specifications.)
  template <typename NeedsBarriers>
  ArrayImpl(
      Runtime &runtime,
      JSObject *parent,
      HiddenClass *clazz,
      NeedsBarriers needsBarriers)
      : JSObject(runtime, parent, clazz, needsBarriers) {
    assert(hasIndexedStorage(runtime) && "must have indexed storage");
    assert(!clazz->isSparseIndexed() && "an array must start dense");
    assert(
        hasFastIndexProperties(runtime) && "must have fast index properties");
  }

  /// Default needsBarriers to Yes.
  ArrayImpl(Runtime &runtime, JSObject *parent, HiddenClass *clazz)
      : ArrayImpl(runtime, parent, clazz, GCPointerBase::YesBarriers()) {}

#ifdef HERMES_MEMORY_INSTRUMENTATION
  /// Adds the special indexed element edges from this array to its backing
  /// storage.
  static void _snapshotAddEdgesImpl(GCCell *cell, GC &gc, HeapSnapshot &snap);
#endif

  /// Check whether property with index \p index exists in indexed storage and
  /// \return true if it does.
  static bool
  _haveOwnIndexedImpl(JSObject *selfObj, Runtime &runtime, uint32_t index);

  /// Check whether property with index \p index exists in indexed storage and
  /// extract its \c PropertyFlags (if necessary checking whether the object is
  /// frozen or sealed).
  /// \return PropertyFlags if the property exists.
  static OptValue<PropertyFlags> _getOwnIndexedPropertyFlagsImpl(
      JSObject *selfObj,
      Runtime &runtime,
      uint32_t index);

  /// \return the range of indexes (end-exclusive) of the dense storage. For a
  ///   sparse array with elements, this is the range of all indexes, see
  ///   \c ObjectVTable::getOwnIndexedRange.
  static std::pair<uint32_t, uint32_t> _getOwnIndexedRangeImpl(
      JSObject *selfObj,
      PointerBase &runtime);

  /// Obtain an element from the "indexed storage" of this object. The storage
  /// itself is implementation dependent.
  /// \return the value of the element, or "empty" if there is no such element
  ///   or if it is an accessor, which only a sparse array can have (see
  ///   \c ObjectVTable::getOwnIndexed).
  static HermesValue _getOwnIndexedImpl(
      PseudoHandle<JSObject> self,
      Runtime &runtime,
      uint32_t index);

  /// Assign to an element if it exists, see
  /// ObjectVTable::setExistingOwnIndexed.
  static CallResult<SetExistingResult> _setExistingOwnIndexedImpl(
      Handle<JSObject> selfHandle,
      Runtime &runtime,
      uint32_t index,
      Handle<> value);

  /// Set an element in the "indexed storage" of this object. Depending on the
  /// semantics of the "indexed storage" the storage capacity may need to be
  /// expanded (e.g. affecting Array.length), or the write may simply be ignored
  /// (in the case of typed arrays).
  /// \return true if the write succeeded, or false if it was ignored.
  static CallResult<bool> _setOwnIndexedImpl(
      Handle<JSObject> selfHandle,
      Runtime &runtime,
      uint32_t index,
      Handle<> value);

  /// Delete an element in the "indexed storage".
  /// \return 'true' if the element was successfully deleted, or if it was
  ///     outside of the storage range. 'false' if this storage doesn't support
  ///     "holes"/deletion (e.g. typed arrays).
  static bool _deleteOwnIndexedImpl(
      Handle<JSObject> selfHandle,
      Runtime &runtime,
      uint32_t index);

  /// Check whether all indexed properties satisfy the requirement specified by
  /// \p mode. Either whether they are all non-configurable, or whether they are
  /// all both non-configurable and non-writable.
  static bool _checkAllOwnIndexedImpl(
      JSObject *selfObj,
      Runtime &runtime,
      ObjectVTable::CheckAllOwnIndexedMode mode);

  /// Return the value at index \p index, which must be valid.
  const SmallHermesValue unsafeAt(Runtime &runtime, size_type index) const {
    return getIndexedStorageUnsafe(runtime)->at(index - beginIndex_);
  }

  /// \return the same as \c isSparse, from the class. That takes a single test,
  ///   and it does not read the storage, so this is for the paths on which a
  ///   dense array pays for the test.
  bool isSparseByClass(PointerBase &base) const {
    const bool res = getClass(base)->isSparseIndexed();
    assert(res == isSparse(base) && "the class and the storage must agree");
    return res;
  }

  /// Make every allocation that can fail for storing a new element \p index
  /// with \p flags, without changing anything that JS can observe. The storage
  /// range of a dense array then includes \p index, which is a hole. A sparse
  /// array has room for the element, and its class has mayHaveAccessor if
  /// \p flags.accessor.
  /// If this fails, it throws a RangeError, and every element stays as it was.
  /// \return true on success. False if the array is dense but the element needs
  ///   the sparse representation, because of its attributes or because its
  ///   index is too far above the storage; then nothing has changed.
  /// \pre there is no element \p index, and if the array is dense, the storage
  ///   does not begin above \p index.
  static CallResult<bool> reserveIndex(
      Handle<ArrayImpl> selfHandle,
      Runtime &runtime,
      uint32_t index,
      PropertyFlags flags);

  /// Delete the elements of the sparse array \p self with an index that is at
  /// least \p newLength, from the last one down, until one that is not
  /// configurable.
  /// \pre every element is below \p currentLength, which is greater than
  ///   \p newLength.
  /// \return \p newLength, or 1 + the index of the element that is not
  ///   configurable.
  static uint32_t truncateSparse(
      Handle<ArrayImpl> self,
      Runtime &runtime,
      uint32_t newLength,
      uint32_t currentLength);

 private:
  /// The storage of a dense array grows to take an index at most this far from
  /// its range. One further away is likely a misuse of the array (as an object,
  /// for example), and would need a very large allocation.
  static constexpr uint32_t kShiftLimit = 1 << 20;

  /// The part of \c _setOwnIndexedImpl for a sparse array, which must not be
  /// frozen.
  LLVM_ATTRIBUTE_NOINLINE static CallResult<bool> setOwnIndexedSparse(
      Handle<ArrayImpl> self,
      Runtime &runtime,
      uint32_t index,
      Handle<> value);

  /// Set the mayHaveAccessor flag of the class of \p self, if it is not set.
  /// This must be done before an accessor is stored as an element, because
  /// generic code trusts the flag to tell it that every property holds a value.
  /// The flag is pessimistic, so it does no harm if the store then fails.
  static void ensureMayHaveAccessor(Handle<ArrayImpl> self, Runtime &runtime);

  /// Make room for an element at \p index in the storage of the sparse array
  /// \p self, growing it if needed. This is out of line to keep it out of the
  /// way of the code for a dense array.
  /// If this fails, it throws a RangeError and changes nothing.
  LLVM_ATTRIBUTE_NOINLINE static ExecutionStatus
  reserveSparseEntry(Handle<ArrayImpl> self, Runtime &runtime, uint32_t index);

  /// The part of \c getNonDenseElement_RJS for a sparse array.
  static CallResult<PseudoHandle<>> getSparseElement_RJS(
      Handle<JSObject> selfHandle,
      Runtime &runtime,
      uint32_t index,
      Handle<> key,
      Handle<> receiver);

  /// Add an element at \p index to the storage of the sparse array \p self,
  /// growing it if needed.
  /// If this fails, it throws a RangeError and changes nothing.
  /// \pre there is no element at \p index.
  static ExecutionStatus insertSparseEntry(
      Handle<ArrayImpl> self,
      Runtime &runtime,
      uint32_t index,
      SparseEntryFlags flags,
      Handle<> value);
};

class Arguments final : public ArrayImpl {
  using Super = ArrayImpl;

 public:
  static const ObjectVTable vt;

  // We need one more slot for the '.length' property.
  static const PropStorage::size_type NAMED_PROPERTY_SLOTS =
      Super::NAMED_PROPERTY_SLOTS + 1;

  static constexpr CellKind getCellKind() {
    return CellKind::ArgumentsKind;
  }
  static bool classof(const GCCell *cell) {
    return cell->getKind() == CellKind::ArgumentsKind;
  }

  /// Create an instance of Arguments, with size and capacity equal to \p length
  /// and a property "length" initialized to that value.
  static CallResult<PseudoHandle<Arguments>> create(
      Runtime &runtime,
      size_type length,
      Handle<Callable> curFunction,
      bool strictMode);

  Arguments(
      Runtime &runtime,
      Handle<JSObject> parent,
      Handle<HiddenClass> clazz)
      : ArrayImpl(runtime, *parent, *clazz) {}
};

class JSArray final : public ArrayImpl {
  using Super = ArrayImpl;

  // Object needs to be able to call setLength.
  friend class JSObject;

  static constexpr SlotIndex jsArrayPropertyCount() {
    return numOverlapSlots<JSArray>() + NAMED_PROPERTY_SLOTS;
  }

  static constexpr inline SlotIndex lengthPropIndex() {
    return jsArrayPropertyCount() - 1;
  }

 public:
  static const ObjectVTable vt;

  // We need one more slot for the '.length' property.
  static const PropStorage::size_type NAMED_PROPERTY_SLOTS =
      Super::NAMED_PROPERTY_SLOTS + 1;

  /// Construct an instance of the hidden class describing the layout of JSArray
  /// instances.
  /// \param rootClazz the starting HiddenClass for the JSArray.
  static HiddenClass *createClass(
      Runtime &runtime,
      Handle<JSObject> prototypeHandle,
      Handle<HiddenClass> rootClazz);

  static constexpr CellKind getCellKind() {
    return CellKind::JSArrayKind;
  }
  static bool classof(const GCCell *cell) {
    return cell->getKind() == CellKind::JSArrayKind;
  }

  /// \return the maximum capacity JSArray for which an object and indexed
  /// storage can be allocated entirely at once in the GC young gen.
  /// This is useful because we can allocate both the object and the indexed
  /// storage easily in the JIT.
  static constexpr inline uint32_t maxYoungGenAllocationCapacity() {
    return StorageType::capacityForAllocationSize(
        GC::maxYoungGenAllocationSize() - heapAlignSize(cellSize<JSArray>()));
  }

  /// ES2025 10.4.2.4 ArraySetLength steps 3-5 for a number: convert \p number
  /// to an array length. The spec converts the value to a number twice, and
  /// throws a RangeError if ToUint32 of the first number is not equal to the
  /// second. For a primitive the two are the same number, so it is enough to
  /// check that this number is a uint32.
  /// \param[out] length the array length, on success.
  /// \return true on success, false if \p number is not an array length.
  static bool numberToArrayLength(double number, uint32_t &length) {
    return sh_tryfast_f64_to_u32(number, length);
  }

  static uint32_t getLength(const JSArray *self, PointerBase &pb) {
    return getDirectSlotValue<lengthPropIndex()>(self).getNumber(pb);
  }

  /// Create an instance of Array, with [[Prototype]] initialized with
  /// \p prototypeHandle, with capacity for \p capacity elements and actual size
  /// \p length. Sets the size of the indexed property storage array to \p
  /// length and sets the elemCount_ to \p length.
  ///
  /// Does not allocate the return object's property storage array.
  static CallResult<PseudoHandle<JSArray>> createNoAllocPropStorage(
      Runtime &runtime,
      Handle<JSObject> prototypeHandle,
      Handle<HiddenClass> classHandle,
      size_type capacity = 0,
      size_type length = 0);

  /// Create an instance of Array, with [[Prototype]] initialized with
  /// \p prototypeHandle, with capacity for \p capacity elements and actual size
  /// \p length. It also allocates the return object's property storage array
  /// to hold all properties in \p classHandle.
  static CallResult<PseudoHandle<JSArray>> createAndAllocPropStorage(
      Runtime &runtime,
      Handle<JSObject> prototypeHandle,
      Handle<HiddenClass> classHandle,
      size_type capacity = 0,
      size_type length = 0);

  static CallResult<PseudoHandle<JSArray>> create(
      Runtime &runtime,
      Handle<JSObject> prototypeHandle,
      size_type capacity,
      size_type length);
  static CallResult<PseudoHandle<JSArray>> create(
      Runtime &runtime,
      Handle<JSObject> prototypeHandle) {
    return create(runtime, prototypeHandle, 0, 0);
  }

  /// Create an instance of Array, using the standard array prototype, with
  /// capacity for \p capacity elements and actual size \p length.
  static CallResult<PseudoHandle<JSArray>>
  create(Runtime &runtime, size_type capacity, size_type length);

  /// A convenience method for setting the \c .length property of the array.
  /// It performs the necessary checks and updates the property. It could fail
  /// if the property is not writable or if there are elements which are not
  /// configurable and so cannot be deleted (see the spec for details).
  static CallResult<bool> setLengthProperty(
      Handle<JSArray> selfHandle,
      Runtime &runtime,
      uint32_t newValue,
      PropOpFlags opFlags = PropOpFlags{}) {
    // TODO: optimize this now that we know the index of the property slot.
    // A number is not a heap pointer, so a stack slot needs no rooting.
    PinnedHermesValue newValueHV{
        HermesValue::encodeTrustedNumberValue(newValue)};
    return putNamed_RJS(
        selfHandle,
        runtime,
        Predefined::getSymbolID(Predefined::length),
        Handle<>(&newValueHV),
        opFlags);
  }

  template <typename NeedsBarrier>
  JSArray(
      Runtime &runtime,
      Handle<JSObject> parent,
      Handle<HiddenClass> clazz,
      NeedsBarrier needsBarrier)
      : ArrayImpl(runtime, *parent, *clazz, needsBarrier) {}

  /// Write \p newLength directly to the length property of the array.
  /// \pre The caller has validated the update against the descriptor of
  ///   `length` as it is now, and may already have applied a requested
  ///   `writable: false`; this does not check that `length` is writable. The
  ///   end index does not need to be updated.
  static void
  putLengthUnsafe(JSArray *self, Runtime &runtime, SmallHermesValue newLength) {
    setDirectSlotValue<lengthPropIndex()>(self, newLength, runtime.getHeap());
  }

 private:
  /// ES2025 10.4.2.4 ArraySetLength steps 3-5: convert \p value to an array
  /// length. Converting an object may run JS, and it is converted twice.
  /// \pre \p value is not a number that \c numberToArrayLength accepts.
  /// \return the length, or an exception: one thrown by a conversion, or a
  ///   RangeError if \p value does not convert to an array length.
  static CallResult<uint32_t> toArrayLength(Runtime &runtime, Handle<> value);

  /// Assign \p newLength to the JavaScript '.length' property, which also
  /// resizes the array: the [[DefineOwnProperty]] step of OrdinarySet.
  /// \pre The caller has checked that `length` is writable, and no JS has run
  ///   since. If not sure, use \c putNamed().
  /// \return true on success. False if a sealed or non-configurable element
  ///   stopped a shrink, or if converting an object made the update invalid;
  ///   both are a TypeError instead if \p opFlags has ThrowOnError. An
  ///   exception if \p newLength does not convert to an array length.
  static CallResult<bool> setLength(
      Handle<JSArray> selfHandle,
      Runtime &runtime,
      Handle<> newLength,
      PropOpFlags opFlags);

  /// The slow path of \c setLength for a primitive other than a number.
  /// Converting it runs no JS.
  LLVM_ATTRIBUTE_NOINLINE static CallResult<bool> setLengthToPrimitive(
      Handle<JSArray> selfHandle,
      Runtime &runtime,
      Handle<> newLength,
      PropOpFlags opFlags);

  /// The slow path of \c setLength for an object. Converting it may run JS, so
  /// it is done first, and the update is validated against `length` as it is
  /// after the conversion.
  LLVM_ATTRIBUTE_NOINLINE static CallResult<bool> setLengthToObject(
      Handle<JSArray> selfHandle,
      Runtime &runtime,
      Handle<> newLength,
      PropOpFlags opFlags);

  /// Update the JavaScript '.length' property, which also resizes the array.
  /// \pre The caller has validated the update against the descriptor of
  ///   `length` as it is now, after any conversion of the new value, and may
  ///   already have applied a requested `writable: false`. This function does
  ///   not check that `length` is writable. If not sure, use \c putNamed().
  /// \return true on success. False if a sealed or non-configurable element
  ///   stopped a shrink, leaving `length` just above it; that is a TypeError
  ///   instead if \p opFlags has ThrowOnError.
  static CallResult<bool> setLength(
      Handle<JSArray> selfHandle,
      Runtime &runtime,
      uint32_t newLength,
      PropOpFlags opFlags);

  /// Add the element \p index, at or above the length, with \p flags and
  /// \p value, and set the length to \p index + 1. This makes a dense array
  /// sparse if its storage cannot hold the element.
  /// If this fails, it throws a RangeError and changes nothing that JS can
  /// observe.
  /// \param value the value, or the PropertyAccessor if \p flags.accessor.
  /// \return true, or an exception.
  /// \pre the array is extensible, its length is writable, and \p index is an
  ///   array index that is not below the length.
  static CallResult<bool> putNewElementAndLength(
      Handle<JSArray> self,
      Runtime &runtime,
      uint32_t index,
      PropertyFlags flags,
      Handle<> value);

  /// The part of \c setLength for a \p newLength that is less than
  /// \p currentLength, the current length. It is out of line so that setting
  /// any other length does not save the registers that this needs.
  LLVM_ATTRIBUTE_NOINLINE static CallResult<bool> shrink(
      Handle<JSArray> selfHandle,
      Runtime &runtime,
      uint32_t newLength,
      uint32_t currentLength,
      PropOpFlags opFlags);
};

/// The ArrayIterator class, which is used to iterate from 0 to the array's
/// length.
/// ES6.0 22.1.5.
class JSArrayIterator : public JSObject {
  using Super = JSObject;

  /// [[IteratedObject]]
  /// This is null if iteration has been completed.
  GCPointer<JSObject> iteratedObject_;

  /// [[ArrayIteratorNextIndex]]
  uint64_t nextIndex_{0};

  /// [[ArrayIterationKind]]
  IterationKind iterationKind_;

  friend void JSArrayIteratorBuildMeta(
      const GCCell *cell,
      Metadata::Builder &mb);

 public:
  static const ObjectVTable vt;

  static constexpr CellKind getCellKind() {
    return CellKind::JSArrayIteratorKind;
  }
  static bool classof(const GCCell *cell) {
    return cell->getKind() == CellKind::JSArrayIteratorKind;
  }

  static PseudoHandle<JSArrayIterator>
  create(Runtime &runtime, Handle<JSObject> array, IterationKind iterationKind);

  /// Make \p index the index of the next element to iterate to.
  void setNextIndex(uint64_t index) {
    nextIndex_ = index;
  }

  /// Iterate to the next element and return.
  static CallResult<HermesValue> nextElement(
      Handle<JSArrayIterator> self,
      Runtime &runtime);

 public:
  JSArrayIterator(
      Runtime &runtime,
      Handle<JSObject> parent,
      Handle<HiddenClass> clazz,
      Handle<JSObject> iteratedObject,
      IterationKind iterationKind)
      : JSObject(runtime, *parent, *clazz),
        iteratedObject_(runtime, *iteratedObject, runtime.getHeap()),
        iterationKind_(iterationKind) {}
};

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_JSARRAY_H
