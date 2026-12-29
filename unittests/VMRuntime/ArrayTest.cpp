/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/ArrayStorage.h"

#include "VMRuntimeTestHelpers.h"

#include "hermes/VM/JSArrayBuffer.h"
#include "hermes/VM/PropertyAccessor.h"
#include "hermes/VM/SerializedValue.h"
#include "hermes/VM/SparseArrayStorage.h"

#include "llvh/Support/raw_ostream.h"

#include <algorithm>
#include <regex>
#include <string>
#include <utility>
#include <vector>

using namespace hermes::vm;

namespace {

using ArrayTest = RuntimeTestFixture;

/// Test only the C++ API. We use the high-level API only when it is necessary
/// in order to access some part of the C++ API.
TEST_F(ArrayTest, CppAPITest) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  auto arrayRes = JSArray::create(runtime, 1, 0);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);

  // Make sure the beginning is at 0.
  ASSERT_EQ(0u, lv.array->getBeginIndex());
  // Make sure the length is 0.
  ASSERT_EQ(0u, lv.array->getEndIndex());

  // Call haveOwnIndexed() and getOwnIndexed() on a element not in the array.
  ComputedPropertyDescriptor desc;
  lv.val = 100.0_hd;
  ASSERT_FALSE(*lv.array->getOwnComputedPrimitiveDescriptor(
      lv.array, runtime, lv.val, JSObject::IgnoreProxy::No, desc));
  lv.val = 100.0_hd;
  EXPECT_CALLRESULT_UNDEFINED(
      lv.array->getComputed_RJS(lv.array, runtime, lv.val));

// Obtain the value a couple of different ways and check its value.
#define EXPECT_INDEX_VALUE(value, array, index)                           \
  {                                                                       \
    struct : Locals {                                                     \
      PinnedValue<> idx;                                                  \
    } mlv;                                                                \
    LocalsRAII mlraii{runtime, &mlv};                                     \
    mlv.idx = HermesValue::encodeTrustedNumberValue(index);               \
    EXPECT_EQ(value, array->at(runtime, index).unboxToHV(runtime));       \
    ASSERT_TRUE(                                                          \
        *array->getOwnComputedDescriptor(array, runtime, mlv.idx, desc)); \
    EXPECT_CALLRESULT_VALUE(                                              \
        value,                                                            \
        JSArray::getComputedPropertyValue_RJS(                            \
            array, runtime, array, desc, mlv.idx));                       \
    EXPECT_CALLRESULT_VALUE(                                              \
        value, array->getComputed_RJS(array, runtime, mlv.idx));          \
  }

  // array[100] = 50. This will case a reallocation.
  lv.val = 50.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 100, lv.val),
      ExecutionStatus::EXCEPTION);
  // Length must be 101.
  ASSERT_EQ(101u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);

  // array[90] = 40. This will cause a reallocation.
  lv.val = 40.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 90, lv.val),
      ExecutionStatus::EXCEPTION);
  // Length must still be 101.
  ASSERT_EQ(101u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);

  // array[105] = 60. This will case a reallocation.
  lv.val = 60.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 105, lv.val),
      ExecutionStatus::EXCEPTION);
  ASSERT_EQ(106u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);

  // array[106] = 70. This will not case a reallocation.
  lv.val = 70.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 106, lv.val),
      ExecutionStatus::EXCEPTION);
  ASSERT_EQ(107u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  EXPECT_INDEX_VALUE(70.0_hd, lv.array, 106);

  // array[100] = 51. We are updating an element in-place.
  lv.val = 51.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 100, lv.val),
      ExecutionStatus::EXCEPTION);
  ASSERT_EQ(107u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(51.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  EXPECT_INDEX_VALUE(70.0_hd, lv.array, 106);

  // Shrink the array to 106 elements.
  JSArray::setStorageEndIndex(lv.array, runtime, 106);
  ASSERT_EQ(106u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(51.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  lv.val = 106.0_hd;
  ASSERT_FALSE(*lv.array->getOwnComputedPrimitiveDescriptor(
      lv.array, runtime, lv.val, JSObject::IgnoreProxy::No, desc));
  lv.val = 106.0_hd;
  EXPECT_CALLRESULT_UNDEFINED(
      lv.array->getComputed_RJS(lv.array, runtime, lv.val));

  // Increase to 107 again.
  JSArray::setStorageEndIndex(lv.array, runtime, 107);
  ASSERT_EQ(107u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(51.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  lv.val = 106.0_hd;
  ASSERT_FALSE(*lv.array->getOwnComputedPrimitiveDescriptor(
      lv.array, runtime, lv.val, JSObject::IgnoreProxy::No, desc));
  lv.val = 106.0_hd;
  EXPECT_CALLRESULT_UNDEFINED(
      lv.array->getComputed_RJS(lv.array, runtime, lv.val));

  // array[106] = 70 again.
  lv.val = 70.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 106, lv.val),
      ExecutionStatus::EXCEPTION);
  ASSERT_EQ(107u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(51.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  EXPECT_INDEX_VALUE(70.0_hd, lv.array, 106);

#undef EXPECT_INDEX_VALUE
}

TEST_F(ArrayTest, TestLength) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  auto lengthID = Predefined::getSymbolID(Predefined::length);
  auto arrayRes = JSArray::create(runtime, 10, 10);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);

  // Make sure the length is 10.
  ASSERT_EQ(10u, JSArray::getLength(lv.array.get(), runtime));
  EXPECT_CALLRESULT_DOUBLE(
      10.0, JSObject::getNamed_RJS(lv.array, runtime, lengthID));

  // Change it to 5.0.
  lv.val = 5.0_hd;
  ASSERT_TRUE(*JSObject::putNamed_RJS(lv.array, runtime, lengthID, lv.val));
  ASSERT_EQ(5u, JSArray::getLength(lv.array.get(), runtime));
  EXPECT_CALLRESULT_DOUBLE(
      5.0, JSObject::getNamed_RJS(lv.array, runtime, lengthID));

  // Try setting it to an invalid value.
  {
    lv.val = 5.1_hd;
    auto res = JSObject::putNamed_RJS(lv.array, runtime, lengthID, lv.val);
    ASSERT_TRUE(isException(res));
    runtime.clearThrownValue();
  }

  // Make sure it didn't change.
  ASSERT_EQ(5u, JSArray::getLength(lv.array.get(), runtime));
  EXPECT_CALLRESULT_DOUBLE(
      5.0, JSObject::getNamed_RJS(lv.array, runtime, lengthID));
}

/// A Symbol whose description is an index is an ordinary named property of an
/// array.
TEST_F(ArrayTest, SymbolKeyIsNotIndexLike) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<StringPrimitive> desc;
    PinnedValue<SymbolID> sym;
    PinnedValue<> key;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  auto arrayRes = JSArray::create(runtime, 2, 2);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);
  lv.val = 10.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 0, lv.val),
      ExecutionStatus::EXCEPTION);
  lv.val = 20.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 1, lv.val),
      ExecutionStatus::EXCEPTION);

  auto descRes = StringPrimitive::create(runtime, createASCIIRef("0"));
  ASSERT_FALSE(isException(descRes));
  lv.desc.castAndSetHermesValue<StringPrimitive>(*descRes);
  auto symRes =
      runtime.getIdentifierTable().createNotUniquedSymbol(runtime, lv.desc);
  ASSERT_FALSE(isException(symRes));
  lv.sym = *symRes;

  lv.key = HermesValue::encodeSymbolValue(*lv.sym);
  lv.val = 99.0_hd;
  auto putRes = JSObject::putComputed_RJS(lv.array, runtime, lv.key, lv.val);
  ASSERT_FALSE(isException(putRes));
  ASSERT_TRUE(*putRes);

  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());
  EXPECT_TRUE(lv.array->hasFastIndexProperties(runtime));
  EXPECT_CALLRESULT_DOUBLE(
      99.0, lv.array->getComputed_RJS(lv.array, runtime, lv.key));
  EXPECT_EQ(10.0_hd, lv.array->at(runtime, 0).unboxToHV(runtime));
}

/// Arrays in sparse mode. Most tests make an array sparse with
/// convertToSparse(), to test one operation at a time.
class SparseArrayTest : public RuntimeTestFixtureBase {
 public:
  /// The configuration of the usual test heap, which records GC statistics for
  /// the array census, with the test methods of HermesInternal.
  SparseArrayTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder()
                .withGCConfig(
                    GCConfig::Builder(kTestGCConfigBuilder)
                        .withShouldRecordStats(true)
                        .build())
                .withEnableHermesInternalTestMethods(true)
                .build()) {}

 protected:
  /// Write to \p out an array with the length 1001, the elements 10 at 0 and 20
  /// at 1000, and holes between them.
  void createDense(MutableHandle<JSArray> out) {
    struct : Locals {
      PinnedValue<> val;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    auto arrayRes = JSArray::create(runtime, 1001, 1001);
    ASSERT_FALSE(isException(arrayRes));
    out.set(arrayRes->get());
    lv.val = 10.0_hd;
    ASSERT_RETURNED(JSArray::setElementAt(out, runtime, 0, lv.val));
    lv.val = 20.0_hd;
    ASSERT_RETURNED(JSArray::setElementAt(out, runtime, 1000, lv.val));
  }

  /// Write to \p out the array of createDense(), converted to sparse with room
  /// for no other entry.
  void createSparse(MutableHandle<JSArray> out) {
    createDense(out);
    ASSERT_RETURNED(ArrayImpl::convertToSparse(out, runtime, 0));
  }

  /// \return the flags whose letters are in \p letters: E(numerable),
  /// W(ritable), C(onfigurable), A(ccessor).
  static PropertyFlags makeFlags(const std::string &letters) {
    auto has = [&letters](char c) {
      return letters.find(c) != std::string::npos;
    };
    PropertyFlags pf{};
    pf.enumerable = has('E');
    pf.writable = has('W');
    pf.configurable = has('C');
    pf.accessor = has('A');
    return pf;
  }

  /// Store the element \p index, a number, with putOwnIndexedEntry().
  void putEntry(
      Handle<ArrayImpl> array,
      uint32_t index,
      const std::string &flags,
      double value) {
    struct : Locals {
      PinnedValue<> val;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.val = HermesValue::encodeTrustedNumberValue(value);
    ASSERT_RETURNED(
        ArrayImpl::putOwnIndexedEntry(
            array, runtime, index, makeFlags(flags), lv.val));
  }

  /// Write to \p out a new function, which returns \p *calls after it adds 1 to
  /// it.
  void createCounter(MutableHandle<Callable> out, int *calls) {
    out.set(
        NativeFunction::create(
            runtime,
            calls,
            [](void *context, Runtime &) -> CallResult<HermesValue> {
              return HermesValue::encodeTrustedNumberValue(
                  ++*static_cast<int *>(context));
            },
            Predefined::getSymbolID(Predefined::emptyString),
            0)
            .get());
  }

  /// Store an accessor element \p index with putOwnIndexedEntry(). It has a
  /// getter only, the function of createCounter() for \p calls.
  void putGetter(
      Handle<ArrayImpl> array,
      uint32_t index,
      const std::string &flags,
      int *calls) {
    struct : Locals {
      PinnedValue<Callable> getter;
      PinnedValue<PropertyAccessor> accessor;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    createCounter(lv.getter, calls);
    lv.accessor = PropertyAccessor::create(
        runtime, lv.getter, Runtime::makeNullHandle<Callable>());
    ASSERT_RETURNED(
        ArrayImpl::putOwnIndexedEntry(
            array, runtime, index, makeFlags(flags + "A"), lv.accessor));
  }

  /// \return the attributes and the value of the own property \p index of
  /// \p obj, "EWC 10" for example, or "none" if there is no such property. The
  /// value is a number or "undefined". An accessor is not called, and has no
  /// value: "EA".
  std::string describe(Handle<JSObject> obj, uint32_t index) {
    struct : Locals {
      PinnedValue<> key;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    ComputedPropertyDescriptor desc;
    auto found = JSObject::getOwnComputedPrimitiveDescriptor(
        obj, runtime, lv.key, JSObject::IgnoreProxy::No, desc);
    EXPECT_EQ(ExecutionStatus::RETURNED, found.getStatus());
    if (!*found)
      return "none";
    EXPECT_TRUE(desc.flags.indexed);
    EXPECT_EQ(index, desc.slot);
    std::string res = std::string(desc.flags.enumerable ? "E" : "") +
        (desc.flags.writable ? "W" : "") + (desc.flags.configurable ? "C" : "");
    if (desc.flags.accessor)
      return res + "A";
    auto value = JSObject::getComputed_RJS(obj, runtime, lv.key);
    EXPECT_EQ(ExecutionStatus::RETURNED, value.getStatus());
    if ((*value)->isUndefined())
      return res + " undefined";
    return res + " " + std::to_string((int)(*value)->getNumber());
  }

  /// \return true if the element \p index of \p array is an accessor with
  /// exactly the functions \p getter and \p setter. Either can be null.
  bool hasAccessor(
      Handle<ArrayImpl> array,
      uint32_t index,
      Handle<Callable> getter,
      Handle<Callable> setter) {
    if (!array->isSparse(runtime))
      return false;
    const auto *storage = array->getSparseStorageUnsafe(runtime);
    auto pos = storage->find(index);
    if (!pos || !storage->flags(*pos).accessor)
      return false;
    // This does not return the accessor, because it must not reach JS.
    EXPECT_TRUE(
        JSObject::getOwnIndexed(
            createPseudoHandle<JSObject>(*array), runtime, index)
            .isEmpty());
    auto *accessor =
        vmcast<PropertyAccessor>(getOwnIndexedAccessor(*array, runtime, index));
    return accessor->getter.get(runtime) == *getter &&
        accessor->setter.get(runtime) == *setter;
  }

  /// Define the own property \p index of \p obj as Reflect.defineProperty()
  /// does.
  /// \param attributes the attributes that the descriptor gives, as letters:
  ///   E(numerable), W(ritable) and C(onfigurable), in upper case for true and
  ///   in lower case for false.
  /// \param dpFlags says if the descriptor gives a value, a getter or a setter.
  /// \param valueOrAccessor the value, a PropertyAccessor or undefined.
  /// \return the result of the definition.
  bool defineImpl(
      Handle<JSObject> obj,
      uint32_t index,
      const std::string &attributes,
      DefinePropertyFlags dpFlags,
      Handle<> valueOrAccessor) {
    struct : Locals {
      PinnedValue<> key;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    auto has = [&attributes](char c) {
      return attributes.find(c) != std::string::npos;
    };
    dpFlags.enumerable = has('E');
    dpFlags.setEnumerable = has('E') || has('e');
    dpFlags.writable = has('W');
    dpFlags.setWritable = has('W') || has('w');
    dpFlags.configurable = has('C');
    dpFlags.setConfigurable = has('C') || has('c');
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    auto res = JSObject::defineOwnComputedPrimitive(
        obj, runtime, lv.key, dpFlags, valueOrAccessor);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return *res;
  }

  /// Call defineImpl() with a descriptor that gives nothing but \p attributes.
  bool
  define(Handle<JSObject> obj, uint32_t index, const std::string &attributes) {
    return defineImpl(
        obj,
        index,
        attributes,
        DefinePropertyFlags{},
        Runtime::getUndefinedValue());
  }

  /// Call defineImpl() with a descriptor that gives the number \p value.
  bool defineValue(
      Handle<JSObject> obj,
      uint32_t index,
      const std::string &attributes,
      double value) {
    struct : Locals {
      PinnedValue<> val;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.val = HermesValue::encodeTrustedNumberValue(value);
    DefinePropertyFlags dpFlags{};
    dpFlags.setValue = 1;
    return defineImpl(obj, index, attributes, dpFlags, lv.val);
  }

  /// Call defineImpl() with a descriptor that gives \p getter and \p setter,
  /// except one that is null.
  bool defineAccessor(
      Handle<JSObject> obj,
      uint32_t index,
      const std::string &attributes,
      Handle<Callable> getter,
      Handle<Callable> setter) {
    struct : Locals {
      PinnedValue<PropertyAccessor> accessor;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.accessor = PropertyAccessor::create(runtime, getter, setter);
    DefinePropertyFlags dpFlags{};
    dpFlags.setGetter = (bool)getter;
    dpFlags.setSetter = (bool)setter;
    return defineImpl(obj, index, attributes, dpFlags, lv.accessor);
  }

  /// Assign \p value to the element \p index as JS code in sloppy mode does.
  /// \return the result of the assignment.
  bool put(Handle<JSObject> obj, uint32_t index, double value) {
    struct : Locals {
      PinnedValue<> key;
      PinnedValue<> val;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    lv.val = HermesValue::encodeTrustedNumberValue(value);
    auto res = JSObject::putComputed_RJS(obj, runtime, lv.key, lv.val);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return *res;
  }

  /// Call JSObject::setOwnIndexed() with the number \p value.
  /// \return its result.
  bool setOwnIndexed(Handle<JSObject> obj, uint32_t index, double value) {
    struct : Locals {
      PinnedValue<> val;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.val = HermesValue::encodeTrustedNumberValue(value);
    auto res = JSObject::setOwnIndexed(obj, runtime, index, lv.val);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return *res;
  }

  /// Delete the element \p index as JS code in sloppy mode does.
  /// \return the result of the deletion.
  bool del(Handle<JSObject> obj, uint32_t index) {
    struct : Locals {
      PinnedValue<> key;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    auto res = JSObject::deleteComputed(obj, runtime, lv.key);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return *res;
  }

  /// Assign \p length to the `length` of \p array as JS code in sloppy mode
  /// does.
  /// \return the result of the assignment.
  bool setLength(Handle<JSArray> array, uint32_t length) {
    auto res = JSArray::setLengthProperty(array, runtime, length);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return *res;
  }

  /// \return the own property names of \p obj that are indices, in the order
  /// in which JSObject::getOwnPropertyKeys() lists them, then "length".
  /// Any other name is an error.
  std::vector<std::string> ownKeys(Handle<JSObject> obj) {
    struct : Locals {
      PinnedValue<JSArray> keys;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    std::vector<std::string> res;
    auto keysRes = JSObject::getOwnPropertyKeys(
        obj,
        runtime,
        OwnKeysFlags()
            .plusIncludeNonSymbols()
            .plusIncludeNonEnumerable()
            .plusKeepSymbols());
    EXPECT_EQ(ExecutionStatus::RETURNED, keysRes.getStatus());
    lv.keys = std::move(*keysRes);
    for (uint32_t i = 0, e = JSArray::getLength(*lv.keys, runtime); i < e;
         ++i) {
      SmallHermesValue key = lv.keys->at(runtime, i);
      if (key.isNumber()) {
        res.push_back(std::to_string((uint32_t)key.getNumber(runtime)));
        continue;
      }
      EXPECT_EQ(
          Predefined::getSymbolID(Predefined::length).unsafeGetRaw(),
          key.getSymbol().unsafeGetRaw());
      res.push_back("length");
    }
    return res;
  }

  /// \return the indices that JSObject::forEachOwnPropertyWhile() visits.
  std::vector<uint32_t> visitedIndices(Handle<JSObject> obj) {
    std::vector<uint32_t> res;
    EXPECT_TRUE(
        JSObject::forEachOwnPropertyWhile(
            obj,
            runtime,
            [&res](Runtime &, uint32_t index, ComputedPropertyDescriptor desc) {
              EXPECT_TRUE(desc.flags.indexed);
              EXPECT_EQ(index, desc.slot);
              res.push_back(index);
              return true;
            },
            [](Runtime &, SymbolID, NamedPropertyDescriptor) { return true; }));
    return res;
  }

  /// Write to \p out a new array without elements and without a storage.
  void createEmpty(MutableHandle<JSArray> out) {
    auto arrayRes = JSArray::create(runtime, 0, 0);
    ASSERT_FALSE(isException(arrayRes));
    out.set(arrayRes->get());
  }

  /// Expect that \p array is sparse, has elements at \p indices and no others,
  /// and has no element that is a named property.
  void expectSparse(
      Handle<ArrayImpl> array,
      const std::vector<uint32_t> &indices) {
    EXPECT_TRUE(array->isSparse(runtime));
    EXPECT_TRUE(array->getClass(runtime)->isSparseIndexed());
    EXPECT_FALSE(array->getClass(runtime)->getHasIndexLikeProperties());
    EXPECT_EQ(indices, visitedIndices(array));
  }
};

/// Storing an element that is too far away from the others makes an array
/// sparse.
TEST_F(SparseArrayTest, FarWriteConverts) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr uint32_t kFar = 4000000;

  // At or above the length, by assignment and by define.
  createDense(lv.array);
  EXPECT_TRUE(put(lv.array, kFar, 30));
  expectSparse(lv.array, {0, 1000, kFar});
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));
  EXPECT_EQ("EWC 30", describe(lv.array, kFar));
  EXPECT_EQ(kFar + 1, JSArray::getLength(*lv.array, runtime));

  createDense(lv.array);
  EXPECT_TRUE(defineValue(lv.array, kFar, "EWC", 30));
  expectSparse(lv.array, {0, 1000, kFar});
  EXPECT_EQ("EWC 30", describe(lv.array, kFar));
  EXPECT_EQ(kFar + 1, JSArray::getLength(*lv.array, runtime));

  // Below the length.
  createDense(lv.array);
  EXPECT_TRUE(setLength(lv.array, kFar + 100));
  EXPECT_TRUE(put(lv.array, kFar, 30));
  expectSparse(lv.array, {0, 1000, kFar});
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));
  EXPECT_EQ("EWC 30", describe(lv.array, kFar));
  EXPECT_EQ(kFar + 100, JSArray::getLength(*lv.array, runtime));

  createDense(lv.array);
  EXPECT_TRUE(setLength(lv.array, kFar + 100));
  EXPECT_TRUE(defineValue(lv.array, kFar, "EWC", 30));
  expectSparse(lv.array, {0, 1000, kFar});
  EXPECT_EQ("EWC 30", describe(lv.array, kFar));
  EXPECT_EQ(kFar + 100, JSArray::getLength(*lv.array, runtime));

  // To the left. The storage begins at the first element.
  createEmpty(lv.array);
  EXPECT_TRUE(put(lv.array, kFar, 30));
  EXPECT_TRUE(put(lv.array, kFar + 1, 40));
  EXPECT_FALSE(lv.array->isSparse(runtime));
  EXPECT_TRUE(put(lv.array, 5, 1));
  expectSparse(lv.array, {5, kFar, kFar + 1});
  EXPECT_EQ("EWC 1", describe(lv.array, 5));
  EXPECT_EQ("EWC 30", describe(lv.array, kFar));
  EXPECT_EQ("EWC 40", describe(lv.array, kFar + 1));
  EXPECT_EQ(kFar + 2, JSArray::getLength(*lv.array, runtime));
}

/// Changing the attributes of an element makes an array sparse. Its value stays
/// if the descriptor gives none.
TEST_F(SparseArrayTest, ChangedAttributesConvert) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto none = Runtime::makeNullHandle<Callable>();
  int calls = 0;
  createCounter(lv.getter, &calls);

  createDense(lv.array);
  EXPECT_TRUE(define(lv.array, 0, "w"));
  expectSparse(lv.array, {0, 1000});
  EXPECT_EQ("EC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));
  EXPECT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());

  createDense(lv.array);
  EXPECT_TRUE(defineValue(lv.array, 1000, "e", 21));
  expectSparse(lv.array, {0, 1000});
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("WC 21", describe(lv.array, 1000));

  createDense(lv.array);
  EXPECT_TRUE(defineAccessor(lv.array, 0, "", lv.getter, none));
  expectSparse(lv.array, {0, 1000});
  EXPECT_EQ("ECA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.getter, none));
  EXPECT_TRUE(lv.array->getClass(runtime)->getMayHaveAccessor());

  EXPECT_EQ(0, calls);
  EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));

  // A definition that changes no attribute, and one that fails, leave the array
  // dense.
  createDense(lv.array);
  EXPECT_TRUE(defineValue(lv.array, 0, "", 11));
  EXPECT_TRUE(define(lv.array, 0, "EWC"));
  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_FALSE(define(lv.array, 0, "e"));
  EXPECT_EQ("EW 11", describe(lv.array, 0));
  EXPECT_FALSE(lv.array->isSparse(runtime));
  // The element of a sealed array can become read-only.
  EXPECT_TRUE(define(lv.array, 0, "w"));
  expectSparse(lv.array, {0, 1000});
  EXPECT_EQ("E 11", describe(lv.array, 0));
  EXPECT_EQ("EW 20", describe(lv.array, 1000));
}

/// Defining a new element with other than the default attributes makes an array
/// sparse, wherever the element is.
TEST_F(SparseArrayTest, NewAttributesConvert) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto none = Runtime::makeNullHandle<Callable>();
  int calls = 0;
  createCounter(lv.getter, &calls);

  // In a hole, at the length and above it.
  for (uint32_t index : {5u, 1001u, 2000u}) {
    SCOPED_TRACE(index);
    std::vector<uint32_t> indices{0, 1000};
    indices.insert(index < 1000 ? indices.begin() + 1 : indices.end(), index);
    const uint32_t length = std::max(1001u, index + 1);

    createDense(lv.array);
    EXPECT_TRUE(defineValue(lv.array, index, "EW", 30));
    expectSparse(lv.array, indices);
    EXPECT_EQ("EWC 10", describe(lv.array, 0));
    EXPECT_EQ("EWC 20", describe(lv.array, 1000));
    EXPECT_EQ("EW 30", describe(lv.array, index));
    EXPECT_EQ(length, JSArray::getLength(*lv.array, runtime));
    EXPECT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());

    createDense(lv.array);
    EXPECT_TRUE(defineAccessor(lv.array, index, "EC", lv.getter, none));
    expectSparse(lv.array, indices);
    EXPECT_EQ("ECA", describe(lv.array, index));
    EXPECT_TRUE(hasAccessor(lv.array, index, lv.getter, none));
    EXPECT_EQ(length, JSArray::getLength(*lv.array, runtime));
    EXPECT_TRUE(lv.array->getClass(runtime)->getMayHaveAccessor());
  }
  EXPECT_EQ(0, calls);

  // Without a storage.
  createEmpty(lv.array);
  EXPECT_TRUE(define(lv.array, 3, "C"));
  expectSparse(lv.array, {3});
  EXPECT_EQ("C undefined", describe(lv.array, 3));
  EXPECT_EQ(4u, JSArray::getLength(*lv.array, runtime));

  // An element that the array refuses does not make it sparse.
  createDense(lv.array);
  ASSERT_RETURNED(JSObject::preventExtensions(lv.array, runtime));
  EXPECT_FALSE(defineValue(lv.array, 5, "E", 30));
  EXPECT_FALSE(lv.array->isSparse(runtime));
}

/// The same operations on an Arguments object, whose `length` they do not
/// change.
TEST_F(SparseArrayTest, ArgumentsConvert) {
  struct : Locals {
    PinnedValue<Arguments> args;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr uint32_t kFar = 4000000;

  // Create an object with the length 2 and the element 0.
  auto create = [&] {
    auto argsRes = Arguments::create(
        runtime,
        2,
        Runtime::makeNullHandle<Callable>(),
        /* strictMode */ true);
    ASSERT_FALSE(isException(argsRes));
    lv.args = std::move(*argsRes);
    EXPECT_TRUE(put(lv.args, 0, 10));
    EXPECT_FALSE(lv.args->isSparse(runtime));
  };
  auto expectLength = [&] {
    EXPECT_CALLRESULT_DOUBLE(
        2.0,
        JSObject::getNamed_RJS(
            lv.args, runtime, Predefined::getSymbolID(Predefined::length)));
  };

  create();
  EXPECT_TRUE(put(lv.args, kFar, 30));
  expectSparse(lv.args, {0, kFar});
  EXPECT_EQ("EWC 10", describe(lv.args, 0));
  EXPECT_EQ("EWC 30", describe(lv.args, kFar));
  expectLength();

  create();
  EXPECT_TRUE(define(lv.args, 0, "w"));
  expectSparse(lv.args, {0});
  EXPECT_EQ("EC 10", describe(lv.args, 0));
  expectLength();

  for (uint32_t index : {1, 5}) {
    SCOPED_TRACE(index);
    create();
    EXPECT_TRUE(defineValue(lv.args, index, "E", 30));
    expectSparse(lv.args, {0, index});
    EXPECT_EQ("EWC 10", describe(lv.args, 0));
    EXPECT_EQ("E 30", describe(lv.args, index));
    expectLength();
  }
}

#ifndef NDEBUG
/// An array never has a named property whose name is an index.
TEST_F(SparseArrayTest, AddIndexNameDies) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSObject> obj;
    PinnedValue<> index;
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  lv.obj = JSObject::create(runtime);
  lv.index = 5.0_hd;
  ASSERT_RETURNED(valueToSymbolID(runtime, lv.index, lv.name));
  // Add the property \c lv.name to \p obj.
  auto add = [&](Handle<JSObject> obj) {
    return JSObject::defineNewOwnProperty(
        obj,
        runtime,
        *lv.name,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.index);
  };
  EXPECT_DEATH_IF_SUPPORTED(
      (void)add(lv.array), "an element must not be a named property");
  ASSERT_RETURNED(add(lv.obj));
}
#endif

/// The result of convertToSparse().
TEST_F(SparseArrayTest, Convert) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  EXPECT_FALSE(lv.array->isSparse(runtime));
  EXPECT_FALSE(lv.array->getClass(runtime)->isSparseIndexed());

  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 3));
  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_TRUE(lv.array->getClass(runtime)->isSparseIndexed());
  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());
  EXPECT_FALSE(lv.array->hasFastIndexProperties(runtime));
  EXPECT_EQ(0u, lv.array->getBeginIndex());
  EXPECT_EQ(0u, lv.array->getElemCount());
  EXPECT_EQ(0u, lv.array->getEndIndex());
  EXPECT_TRUE(lv.array->at(runtime, 0).isEmpty());

  // The holes are not entries.
  auto *storage = lv.array->getSparseStorageUnsafe(runtime);
  EXPECT_EQ(2u, storage->size());
  EXPECT_EQ(5u, storage->capacity());

  EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));

  // The class without the flag, which other arrays use, is not modified.
  EXPECT_FALSE(runtime.classJSArray->isSparseIndexed());
}

/// Convert arrays without storage, and with storage that does not start at 0.
TEST_F(SparseArrayTest, ConvertOtherRanges) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  auto arrayRes = JSArray::create(runtime, 0, 0);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);
  ASSERT_EQ(nullptr, lv.array->getIndexedStorageNullable(runtime));
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_EQ(
      (std::pair<uint32_t, uint32_t>{0, 0}),
      JSObject::getOwnIndexedRange(*lv.array, runtime));
  EXPECT_EQ((std::vector<std::string>{"length"}), ownKeys(lv.array));
  EXPECT_TRUE(put(lv.array, 7, 70));
  EXPECT_EQ("EWC 70", describe(lv.array, 7));

  arrayRes = JSArray::create(runtime, 0, 0);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);
  EXPECT_TRUE(put(lv.array, 100, 1));
  EXPECT_TRUE(put(lv.array, 103, 2));
  ASSERT_EQ(100u, lv.array->getBeginIndex());
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
  EXPECT_EQ(
      (std::vector<std::string>{"100", "103", "length"}), ownKeys(lv.array));
  EXPECT_EQ("EWC 1", describe(lv.array, 100));
  EXPECT_EQ("EWC 2", describe(lv.array, 103));
}

/// Convert arrays whose class is a dictionary. The conversion of a cacheable
/// one moves the property map to a new class.
TEST_F(SparseArrayTest, ConvertDictionary) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<HiddenClass> oldClass;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto name = Predefined::getSymbolID(Predefined::name);
  const auto message = Predefined::getSymbolID(Predefined::message);
  const auto value = Predefined::getSymbolID(Predefined::value);

  for (bool cacheable : {true, false}) {
    SCOPED_TRACE(cacheable ? "cacheable" : "not cacheable");
    createDense(lv.array);
    for (SymbolID id : {name, message, value}) {
      lv.val = 5.0_hd;
      EXPECT_CALLRESULT_BOOL_RAW(
          TRUE, JSObject::putNamed_RJS(lv.array, runtime, id, lv.val));
    }
    // The first deletion makes a dictionary, and the second one makes it non
    // cacheable.
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE, JSObject::deleteNamed(lv.array, runtime, name));
    if (!cacheable) {
      EXPECT_CALLRESULT_BOOL_RAW(
          TRUE, JSObject::deleteNamed(lv.array, runtime, message));
    }
    lv.oldClass = lv.array->getClass(runtime);
    ASSERT_TRUE(lv.oldClass->isDictionary());
    ASSERT_EQ(!cacheable, lv.oldClass->isDictionaryNoCache());

    ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
    EXPECT_TRUE(lv.array->isSparse(runtime));
    EXPECT_TRUE(lv.array->getClass(runtime)->isSparseIndexed());
    EXPECT_TRUE(lv.array->getClass(runtime)->isDictionaryNoCache());
    // The old class of a cacheable dictionary is not modified, because it is
    // still the class of the array when the new one is allocated.
    EXPECT_EQ(!cacheable, lv.array->getClass(runtime) == *lv.oldClass);
    EXPECT_EQ(!cacheable, lv.oldClass->isSparseIndexed());

    EXPECT_EQ("EWC 10", describe(lv.array, 0));
    EXPECT_EQ("EWC 20", describe(lv.array, 1000));
    EXPECT_CALLRESULT_UNDEFINED(
        JSObject::getNamed_RJS(lv.array, runtime, name));
    if (cacheable) {
      EXPECT_CALLRESULT_DOUBLE(
          5.0, JSObject::getNamed_RJS(lv.array, runtime, message));
    }
    EXPECT_CALLRESULT_DOUBLE(
        5.0, JSObject::getNamed_RJS(lv.array, runtime, value));
    lv.val = 6.0_hd;
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE, JSObject::putNamed_RJS(lv.array, runtime, name, lv.val));
    EXPECT_CALLRESULT_DOUBLE(
        6.0, JSObject::getNamed_RJS(lv.array, runtime, name));
  }
}

/// A conversion is a change of class for the caches that depend on the objects
/// of a prototype chain.
TEST_F(SparseArrayTest, ConvertIncrementsParentCacheEpoch) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  JSObject::setCachedUsingEpoch(lv.array, runtime);
  const uint64_t epoch = runtime.getFullParentCacheEpoch();
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
  EXPECT_LT(epoch, runtime.getFullParentCacheEpoch());
}

/// Read elements that exist and elements that do not.
TEST_F(SparseArrayTest, Get) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);

  for (auto [index, value] : {std::pair<uint32_t, double>{0, 10}, {1000, 20}}) {
    SCOPED_TRACE(index);
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    EXPECT_CALLRESULT_DOUBLE(
        value, JSObject::getComputed_RJS(lv.array, runtime, lv.key));
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE, JSObject::hasComputed(lv.array, runtime, lv.key));
    EXPECT_TRUE(JSObject::haveOwnIndexed(lv.array, runtime, index));
    EXPECT_EQ(
        value,
        JSObject::getOwnIndexed(
            createPseudoHandle<JSObject>(*lv.array), runtime, index)
            .getNumber());
  }
  // A hole before the conversion, and indices around the entries.
  for (uint32_t index : {1u, 500u, 999u, 1001u, 0xFFFFFFFEu}) {
    SCOPED_TRACE(index);
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    EXPECT_CALLRESULT_UNDEFINED(
        JSObject::getComputed_RJS(lv.array, runtime, lv.key));
    EXPECT_CALLRESULT_BOOL_RAW(
        FALSE, JSObject::hasComputed(lv.array, runtime, lv.key));
    EXPECT_FALSE(JSObject::haveOwnIndexed(lv.array, runtime, index));
    EXPECT_TRUE(
        JSObject::getOwnIndexed(
            createPseudoHandle<JSObject>(*lv.array), runtime, index)
            .isEmpty());
    EXPECT_EQ("none", describe(lv.array, index));
  }
}

/// getOwnDataElement() in both modes.
TEST_F(SparseArrayTest, GetOwnDataElement) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  for (bool sparse : {false, true}) {
    SCOPED_TRACE(sparse ? "sparse" : "dense");
    if (sparse) {
      ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
    }
    EXPECT_EQ(10, lv.array->getOwnDataElement(runtime, 0).getNumber(runtime));
    EXPECT_EQ(
        20, lv.array->getOwnDataElement(runtime, 1000).getNumber(runtime));
    EXPECT_TRUE(lv.array->getOwnDataElement(runtime, 1).isEmpty());
    EXPECT_TRUE(lv.array->getOwnDataElement(runtime, 1001).isEmpty());
  }
  int calls = 0;
  putGetter(lv.array, 5, "EC", &calls);
  EXPECT_TRUE(lv.array->getOwnDataElement(runtime, 5).isEmpty());
}

/// Assign to elements that exist, and add elements between them, before them
/// and after them.
TEST_F(SparseArrayTest, Put) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);

  EXPECT_TRUE(put(lv.array, 1000, 21));
  EXPECT_EQ("EWC 21", describe(lv.array, 1000));
  EXPECT_EQ(2u, lv.array->getSparseStorageUnsafe(runtime)->size());

  EXPECT_TRUE(put(lv.array, 500, 15));
  EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));
  // At the length and far above it, which extends the length.
  EXPECT_TRUE(put(lv.array, 1001, 30));
  EXPECT_EQ(1002u, JSArray::getLength(*lv.array, runtime));
  EXPECT_TRUE(put(lv.array, 5000000, 40));
  EXPECT_EQ(5000001u, JSArray::getLength(*lv.array, runtime));

  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 15", describe(lv.array, 500));
  EXPECT_EQ("EWC 21", describe(lv.array, 1000));
  EXPECT_EQ("EWC 30", describe(lv.array, 1001));
  EXPECT_EQ("EWC 40", describe(lv.array, 5000000));
}

/// Delete elements, and add one again.
TEST_F(SparseArrayTest, Delete) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);
  putEntry(lv.array, 7, "EW", 70);

  EXPECT_TRUE(del(lv.array, 0));
  EXPECT_EQ("none", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));
  // An element that does not exist.
  EXPECT_TRUE(del(lv.array, 0));
  EXPECT_TRUE(del(lv.array, 500));
  // An element that is not configurable.
  EXPECT_FALSE(del(lv.array, 7));
  EXPECT_EQ("EW 70", describe(lv.array, 7));

  EXPECT_TRUE(put(lv.array, 0, 11));
  EXPECT_EQ("EWC 11", describe(lv.array, 0));
  EXPECT_EQ(
      (std::vector<std::string>{"0", "7", "1000", "length"}),
      ownKeys(lv.array));

  // Sealing makes every element non-configurable.
  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_FALSE(del(lv.array, 0));
  EXPECT_EQ("EW 11", describe(lv.array, 0));
  EXPECT_TRUE(del(lv.array, 500));
}

/// The attributes of the elements of a sealed and of a frozen array.
TEST_F(SparseArrayTest, SealedAndFrozenFlags) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  int calls = 0;
  createSparse(lv.array);
  putEntry(lv.array, 1, "C", 1);
  putGetter(lv.array, 2, "EC", &calls);

  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_EQ("EW 10", describe(lv.array, 0));
  EXPECT_EQ(" 1", describe(lv.array, 1));
  EXPECT_EQ("EA", describe(lv.array, 2));
  EXPECT_EQ("EW 20", describe(lv.array, 1000));
  EXPECT_TRUE(put(lv.array, 0, 11));
  EXPECT_EQ("EW 11", describe(lv.array, 0));

  ASSERT_RETURNED(JSObject::freeze(lv.array, runtime));
  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_EQ("E 11", describe(lv.array, 0));
  EXPECT_EQ(" 1", describe(lv.array, 1));
  EXPECT_EQ("EA", describe(lv.array, 2));
  EXPECT_EQ("E 20", describe(lv.array, 1000));
  EXPECT_FALSE(put(lv.array, 0, 12));
  EXPECT_FALSE(put(lv.array, 3, 12));
  EXPECT_EQ("E 11", describe(lv.array, 0));
  EXPECT_EQ("none", describe(lv.array, 3));
}

/// setOwnIndexed() refuses the elements that an assignment cannot change. JS
/// assignments do not reach it for them, because they look at the attributes
/// first.
TEST_F(SparseArrayTest, SetOwnIndexedRefuses) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  int calls = 0;
  createSparse(lv.array);
  putEntry(lv.array, 1, "EC", 1);
  putGetter(lv.array, 2, "EC", &calls);

  EXPECT_FALSE(setOwnIndexed(lv.array, 1, 5));
  EXPECT_EQ("EC 1", describe(lv.array, 1));
  EXPECT_FALSE(setOwnIndexed(lv.array, 2, 5));
  EXPECT_EQ("ECA", describe(lv.array, 2));
  EXPECT_TRUE(setOwnIndexed(lv.array, 0, 5));
  EXPECT_EQ("EWC 5", describe(lv.array, 0));
  EXPECT_TRUE(setOwnIndexed(lv.array, 3, 6));
  EXPECT_EQ("EWC 6", describe(lv.array, 3));

  ASSERT_RETURNED(JSObject::freeze(lv.array, runtime));
  EXPECT_FALSE(setOwnIndexed(lv.array, 0, 7));
  EXPECT_FALSE(setOwnIndexed(lv.array, 4, 7));
  EXPECT_EQ("E 5", describe(lv.array, 0));
  EXPECT_EQ("none", describe(lv.array, 4));

  // A frozen dense array.
  createDense(lv.array);
  ASSERT_RETURNED(JSObject::freeze(lv.array, runtime));
  EXPECT_FALSE(setOwnIndexed(lv.array, 0, 7));
  EXPECT_FALSE(setOwnIndexed(lv.array, 1, 7));
  EXPECT_EQ("E 10", describe(lv.array, 0));
  EXPECT_EQ("none", describe(lv.array, 1));
}

/// putOwnIndexedEntry() with a dense array, a new element and an element that
/// exists.
TEST_F(SparseArrayTest, PutOwnIndexedEntry) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  // A new element of a dense array.
  createDense(lv.array);
  putEntry(lv.array, 500, "E", 15);
  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("E 15", describe(lv.array, 500));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));

  // An element that exists, whether it is writable or not.
  putEntry(lv.array, 500, "WC", 16);
  EXPECT_EQ("WC 16", describe(lv.array, 500));
  putEntry(lv.array, 0, "C", 11);
  EXPECT_EQ("C 11", describe(lv.array, 0));
  putEntry(lv.array, 0, "E", 12);
  EXPECT_EQ("E 12", describe(lv.array, 0));

  // An element that exists in a dense array.
  createDense(lv.array);
  putEntry(lv.array, 1000, "W", 21);
  EXPECT_TRUE(lv.array->isSparse(runtime));
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("W 21", describe(lv.array, 1000));
  EXPECT_EQ(2u, lv.array->getSparseStorageUnsafe(runtime)->size());
}

/// The first accessor element marks the class, and reading the element calls
/// the getter.
TEST_F(SparseArrayTest, AccessorElement) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  int calls = 0;

  for (bool sparse : {false, true}) {
    SCOPED_TRACE(sparse ? "sparse" : "dense");
    calls = 0;
    createDense(lv.array);
    if (sparse) {
      ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
    }
    ASSERT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());
    putGetter(lv.array, 5, "EC", &calls);
    EXPECT_TRUE(lv.array->isSparse(runtime));
    EXPECT_TRUE(lv.array->getClass(runtime)->getMayHaveAccessor());
    EXPECT_EQ("ECA", describe(lv.array, 5));
    EXPECT_EQ(0, calls);
    lv.key = 5.0_hd;
    EXPECT_CALLRESULT_DOUBLE(
        1.0, JSObject::getComputed_RJS(lv.array, runtime, lv.key));
    EXPECT_EQ(1, calls);

    // Turn an accessor into a value, and a value into an accessor.
    putEntry(lv.array, 5, "EWC", 50);
    EXPECT_EQ("EWC 50", describe(lv.array, 5));
    putGetter(lv.array, 0, "", &calls);
    EXPECT_EQ("A", describe(lv.array, 0));
    lv.key = 0.0_hd;
    EXPECT_CALLRESULT_DOUBLE(
        2.0, JSObject::getComputed_RJS(lv.array, runtime, lv.key));
  }
}

/// checkAllOwnIndexed() in both of its modes.
TEST_F(SparseArrayTest, CheckAllOwnIndexed) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  int calls = 0;
  auto nonConfigurable = [&] {
    return JSObject::checkAllOwnIndexed(
        *lv.array,
        runtime,
        ObjectVTable::CheckAllOwnIndexedMode::NonConfigurable);
  };
  auto readOnly = [&] {
    return JSObject::checkAllOwnIndexed(
        *lv.array, runtime, ObjectVTable::CheckAllOwnIndexedMode::ReadOnly);
  };

  createSparse(lv.array);
  EXPECT_FALSE(nonConfigurable());
  EXPECT_FALSE(readOnly());
  // One configurable element is left.
  putEntry(lv.array, 0, "E", 1);
  EXPECT_FALSE(nonConfigurable());
  EXPECT_FALSE(readOnly());
  // None is left, but one is writable.
  putEntry(lv.array, 1000, "EW", 2);
  EXPECT_TRUE(nonConfigurable());
  EXPECT_FALSE(readOnly());
  putEntry(lv.array, 1000, "E", 2);
  EXPECT_TRUE(nonConfigurable());
  EXPECT_TRUE(readOnly());
  // An accessor only has to be non-configurable.
  putGetter(lv.array, 5, "E", &calls);
  EXPECT_TRUE(nonConfigurable());
  EXPECT_TRUE(readOnly());
  putGetter(lv.array, 6, "EC", &calls);
  EXPECT_FALSE(nonConfigurable());
  EXPECT_FALSE(readOnly());

  // The class of a sealed or frozen array changes the attributes.
  createSparse(lv.array);
  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_TRUE(nonConfigurable());
  EXPECT_FALSE(readOnly());
  ASSERT_RETURNED(JSObject::freeze(lv.array, runtime));
  EXPECT_TRUE(nonConfigurable());
  EXPECT_TRUE(readOnly());
}

/// Redefine data elements: their attributes, their value, or both.
TEST_F(SparseArrayTest, RedefineData) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);

  // Only a value.
  EXPECT_TRUE(defineValue(lv.array, 1000, "", 21));
  EXPECT_EQ("EWC 21", describe(lv.array, 1000));
  // Only attributes, which keeps the value.
  EXPECT_TRUE(define(lv.array, 0, "e"));
  EXPECT_EQ("WC 10", describe(lv.array, 0));
  // Both.
  EXPECT_TRUE(defineValue(lv.array, 0, "w", 11));
  EXPECT_EQ("C 11", describe(lv.array, 0));
  // Only a value, of an element that is configurable but not writable.
  // Assigning to it would fail.
  EXPECT_TRUE(defineValue(lv.array, 0, "", 12));
  EXPECT_EQ("C 12", describe(lv.array, 0));

  // An element that is neither configurable nor writable cannot change.
  EXPECT_TRUE(define(lv.array, 0, "c"));
  EXPECT_EQ(" 12", describe(lv.array, 0));
  EXPECT_FALSE(defineValue(lv.array, 0, "", 13));
  EXPECT_FALSE(define(lv.array, 0, "W"));
  EXPECT_FALSE(define(lv.array, 0, "E"));
  EXPECT_TRUE(defineValue(lv.array, 0, "ewc", 12));
  EXPECT_EQ(" 12", describe(lv.array, 0));

  EXPECT_EQ(2u, lv.array->getSparseStorageUnsafe(runtime)->size());
  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());
  EXPECT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());
}

/// Redefine accessor elements, and turn them into data elements and back. A
/// getter or a setter that the descriptor does not give stays.
TEST_F(SparseArrayTest, RedefineAccessor) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<Callable> getter;
    PinnedValue<Callable> otherGetter;
    PinnedValue<Callable> setter;
    PinnedValue<Callable> otherSetter;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto none = Runtime::makeNullHandle<Callable>();
  int calls = 0;
  createCounter(lv.getter, &calls);
  createCounter(lv.otherGetter, &calls);
  createCounter(lv.setter, &calls);
  createCounter(lv.otherSetter, &calls);
  createSparse(lv.array);

  // A data element becomes an accessor.
  ASSERT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());
  EXPECT_TRUE(defineAccessor(lv.array, 0, "", lv.getter, lv.setter));
  EXPECT_EQ("ECA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.getter, lv.setter));
  EXPECT_TRUE(lv.array->getClass(runtime)->getMayHaveAccessor());

  // The getter that it has. Nothing changes.
  EXPECT_TRUE(defineAccessor(lv.array, 0, "", lv.getter, none));
  EXPECT_EQ("ECA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.getter, lv.setter));
  // Another getter, with the same attributes.
  EXPECT_TRUE(defineAccessor(lv.array, 0, "", lv.otherGetter, none));
  EXPECT_EQ("ECA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.otherGetter, lv.setter));
  // Only attributes.
  EXPECT_TRUE(define(lv.array, 0, "e"));
  EXPECT_EQ("CA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.otherGetter, lv.setter));
  // Another setter and attributes.
  EXPECT_TRUE(defineAccessor(lv.array, 0, "E", none, lv.otherSetter));
  EXPECT_EQ("ECA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.otherGetter, lv.otherSetter));

  // The accessor becomes a data element, with a value and without one.
  EXPECT_TRUE(defineValue(lv.array, 0, "", 7));
  EXPECT_EQ("EC 7", describe(lv.array, 0));
  EXPECT_TRUE(defineAccessor(lv.array, 0, "", lv.getter, lv.setter));
  EXPECT_TRUE(define(lv.array, 0, "W"));
  EXPECT_EQ("EWC undefined", describe(lv.array, 0));
  // An accessor is not writable, but {writable: false} still changes it.
  EXPECT_TRUE(defineAccessor(lv.array, 0, "", lv.getter, lv.setter));
  EXPECT_TRUE(define(lv.array, 0, "w"));
  EXPECT_EQ("EC undefined", describe(lv.array, 0));

  // An accessor that is not configurable cannot change.
  EXPECT_TRUE(defineAccessor(lv.array, 0, "c", lv.getter, lv.setter));
  EXPECT_EQ("EA", describe(lv.array, 0));
  EXPECT_FALSE(defineAccessor(lv.array, 0, "", lv.otherGetter, none));
  EXPECT_FALSE(defineValue(lv.array, 0, "", 8));
  EXPECT_EQ("EA", describe(lv.array, 0));
  EXPECT_TRUE(hasAccessor(lv.array, 0, lv.getter, lv.setter));

  EXPECT_EQ(0, calls);
  EXPECT_EQ(2u, lv.array->getSparseStorageUnsafe(runtime)->size());
  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());
}

/// The elements of a sealed array can become read-only, and those of a frozen
/// one cannot change.
TEST_F(SparseArrayTest, RedefineSealedAndFrozen) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);

  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_TRUE(defineValue(lv.array, 0, "", 11));
  EXPECT_EQ("EW 11", describe(lv.array, 0));
  EXPECT_FALSE(define(lv.array, 0, "e"));
  EXPECT_FALSE(define(lv.array, 0, "C"));
  EXPECT_TRUE(define(lv.array, 0, "w"));
  EXPECT_EQ("E 11", describe(lv.array, 0));
  EXPECT_FALSE(defineValue(lv.array, 0, "", 12));

  ASSERT_RETURNED(JSObject::freeze(lv.array, runtime));
  EXPECT_FALSE(defineValue(lv.array, 1000, "", 21));
  EXPECT_FALSE(define(lv.array, 1000, "W"));
  EXPECT_TRUE(defineValue(lv.array, 1000, "Ewc", 20));
  EXPECT_EQ("E 20", describe(lv.array, 1000));
}

/// Define new elements. An attribute that the descriptor does not give is
/// false.
TEST_F(SparseArrayTest, DefineNew) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto none = Runtime::makeNullHandle<Callable>();
  int calls = 0;
  createCounter(lv.getter, &calls);
  createSparse(lv.array);

  EXPECT_TRUE(defineValue(lv.array, 1, "", 1));
  EXPECT_EQ(" 1", describe(lv.array, 1));
  EXPECT_TRUE(defineValue(lv.array, 2, "EW", 2));
  EXPECT_EQ("EW 2", describe(lv.array, 2));
  EXPECT_TRUE(defineValue(lv.array, 3, "eWc", 3));
  EXPECT_EQ("W 3", describe(lv.array, 3));
  EXPECT_TRUE(define(lv.array, 4, "C"));
  EXPECT_EQ("C undefined", describe(lv.array, 4));
  // The attributes of an element that was added by an assignment.
  EXPECT_TRUE(defineValue(lv.array, 5, "EWC", 5));
  EXPECT_EQ("EWC 5", describe(lv.array, 5));
  EXPECT_TRUE(define(lv.array, 6, "EWC"));
  EXPECT_EQ("EWC undefined", describe(lv.array, 6));
  // An accessor.
  EXPECT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());
  EXPECT_TRUE(defineAccessor(lv.array, 7, "C", lv.getter, none));
  EXPECT_EQ("CA", describe(lv.array, 7));
  EXPECT_TRUE(hasAccessor(lv.array, 7, lv.getter, none));
  EXPECT_TRUE(lv.array->getClass(runtime)->getMayHaveAccessor());

  // Every index is below the length, so that does not change.
  EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));
  EXPECT_EQ(
      (std::vector<std::string>{
          "0", "1", "2", "3", "4", "5", "6", "7", "1000", "length"}),
      ownKeys(lv.array));

  // At the length.
  EXPECT_TRUE(defineValue(lv.array, 1001, "E", 30));
  EXPECT_EQ("E 30", describe(lv.array, 1001));
  EXPECT_EQ(1002u, JSArray::getLength(*lv.array, runtime));
  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());

  // An array that is not extensible takes no new element, but the elements that
  // it has can still change.
  ASSERT_RETURNED(JSObject::preventExtensions(lv.array, runtime));
  EXPECT_FALSE(defineValue(lv.array, 8, "E", 8));
  EXPECT_EQ("none", describe(lv.array, 8));
  EXPECT_TRUE(define(lv.array, 0, "w"));
  EXPECT_EQ("EC 10", describe(lv.array, 0));
}

/// Define new elements at the length and above it. They come after all others,
/// with the attributes of the descriptor, and extend the length.
TEST_F(SparseArrayTest, DefineNewAtOrAboveLength) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto none = Runtime::makeNullHandle<Callable>();
  int calls = 0;
  createCounter(lv.getter, &calls);
  createSparse(lv.array);

  EXPECT_TRUE(defineValue(lv.array, 1001, "E", 1));
  EXPECT_EQ("E 1", describe(lv.array, 1001));
  EXPECT_EQ(1002u, JSArray::getLength(*lv.array, runtime));
  EXPECT_TRUE(defineValue(lv.array, 5000, "WC", 2));
  EXPECT_EQ("WC 2", describe(lv.array, 5000));
  EXPECT_EQ(5001u, JSArray::getLength(*lv.array, runtime));
  EXPECT_TRUE(define(lv.array, 5001, ""));
  EXPECT_EQ(" undefined", describe(lv.array, 5001));
  EXPECT_EQ(5002u, JSArray::getLength(*lv.array, runtime));
  EXPECT_TRUE(defineValue(lv.array, 1 << 24, "EWC", 3));
  EXPECT_EQ("EWC 3", describe(lv.array, 1 << 24));
  EXPECT_EQ((1u << 24) + 1, JSArray::getLength(*lv.array, runtime));

  // The first accessor marks the class.
  EXPECT_FALSE(lv.array->getClass(runtime)->getMayHaveAccessor());
  EXPECT_TRUE(defineAccessor(lv.array, (1 << 24) + 1, "C", lv.getter, none));
  EXPECT_TRUE(lv.array->getClass(runtime)->getMayHaveAccessor());
  EXPECT_EQ("CA", describe(lv.array, (1 << 24) + 1));
  EXPECT_TRUE(hasAccessor(lv.array, (1 << 24) + 1, lv.getter, none));
  EXPECT_EQ((1u << 24) + 2, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ(0, calls);

  // The last index.
  EXPECT_TRUE(defineValue(lv.array, 0xFFFFFFFE, "W", 4));
  EXPECT_EQ("W 4", describe(lv.array, 0xFFFFFFFE));
  EXPECT_EQ(0xFFFFFFFFu, JSArray::getLength(*lv.array, runtime));

  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 20", describe(lv.array, 1000));
  EXPECT_EQ(
      (std::vector<uint32_t>{
          0, 1000, 1001, 5000, 5001, 1 << 24, (1 << 24) + 1, 0xFFFFFFFE}),
      visitedIndices(lv.array));
  EXPECT_FALSE(lv.array->getClass(runtime)->getHasIndexLikeProperties());
}

/// An array whose `length` is read-only takes new elements only below it.
TEST_F(SparseArrayTest, ReadOnlyLength) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto strict = PropOpFlags().plusThrowOnError();
  for (bool sparse : {false, true}) {
    SCOPED_TRACE(sparse ? "sparse" : "dense");
    createDense(lv.array);
    if (sparse) {
      ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
    }
    DefinePropertyFlags readOnly{};
    readOnly.setWritable = 1;
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE,
        JSObject::defineOwnProperty(
            lv.array,
            runtime,
            Predefined::getSymbolID(Predefined::length),
            readOnly,
            Runtime::getUndefinedValue()));

    for (uint32_t index : {1001u, 2000u}) {
      SCOPED_TRACE(index);
      EXPECT_FALSE(put(lv.array, index, 5));
      EXPECT_FALSE(defineValue(lv.array, index, "EWC", 5));
      EXPECT_FALSE(defineValue(lv.array, index, "E", 5));

      lv.key = HermesValue::encodeTrustedNumberValue(index);
      lv.val = 5.0_hd;
      ASSERT_EQ(
          ExecutionStatus::EXCEPTION,
          JSObject::putComputed_RJS(lv.array, runtime, lv.key, lv.val, strict)
              .getStatus());
      EXPECT_EQ(
          "Cannot assign to read-only property 'length'",
          takeThrownMessage(runtime));
      ASSERT_EQ(
          ExecutionStatus::EXCEPTION,
          JSObject::defineOwnComputedPrimitive(
              lv.array,
              runtime,
              lv.key,
              DefinePropertyFlags::getDefaultNewPropertyFlags(),
              lv.val,
              strict)
              .getStatus());
      EXPECT_EQ(
          "Cannot assign to read-only 'length' property of array",
          takeThrownMessage(runtime));

      EXPECT_EQ("none", describe(lv.array, index));
      EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));
    }
    EXPECT_TRUE(put(lv.array, 1, 11));
    EXPECT_EQ("EWC 11", describe(lv.array, 1));
    EXPECT_TRUE(defineValue(lv.array, 2, "EWC", 12));
    EXPECT_EQ("EWC 12", describe(lv.array, 2));
  }
}

/// Assign through an object that is not the receiver, as Reflect.set() does.
/// The receiver, an array, gets the element.
TEST_F(SparseArrayTest, PutWithReceiverAtOrAboveLength) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSObject> obj;
    PinnedValue<> key;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.obj = JSObject::create(runtime);
  lv.val = 30.0_hd;
  for (bool sparse : {false, true}) {
    SCOPED_TRACE(sparse ? "sparse" : "dense");
    createDense(lv.array);
    if (sparse) {
      ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
    }
    lv.key = 1002.0_hd;
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE,
        JSObject::putComputedWithReceiver_RJS(
            lv.obj, runtime, lv.key, lv.val, lv.array));
    EXPECT_EQ("EWC 30", describe(lv.array, 1002));
    EXPECT_EQ("none", describe(lv.array, 1001));
    EXPECT_EQ(1003u, JSArray::getLength(*lv.array, runtime));
    EXPECT_EQ(sparse, lv.array->isSparse(runtime));
    EXPECT_CALLRESULT_BOOL_RAW(
        FALSE, JSObject::hasComputed(lv.obj, runtime, lv.key));
  }
}

/// Define elements of an Arguments object. Its `length` is an ordinary
/// property, so a new element does not change it.
TEST_F(SparseArrayTest, DefineArguments) {
  struct : Locals {
    PinnedValue<Arguments> args;
    PinnedValue<Callable> getter;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const auto none = Runtime::makeNullHandle<Callable>();
  int calls = 0;
  createCounter(lv.getter, &calls);
  auto argsRes = Arguments::create(runtime, 2, none, /* strictMode */ true);
  ASSERT_FALSE(isException(argsRes));
  lv.args = std::move(*argsRes);
  lv.val = 10.0_hd;
  ASSERT_RETURNED(ArrayImpl::setElementAt(lv.args, runtime, 0, lv.val));
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.args, runtime, 0));

  // An element that exists.
  EXPECT_TRUE(define(lv.args, 0, "w"));
  EXPECT_EQ("EC 10", describe(lv.args, 0));
  EXPECT_TRUE(defineValue(lv.args, 0, "", 11));
  EXPECT_EQ("EC 11", describe(lv.args, 0));

  // New elements, below the length and above it.
  EXPECT_TRUE(defineValue(lv.args, 1, "E", 12));
  EXPECT_EQ("E 12", describe(lv.args, 1));
  EXPECT_TRUE(defineValue(lv.args, 5, "WC", 13));
  EXPECT_EQ("WC 13", describe(lv.args, 5));
  EXPECT_TRUE(defineValue(lv.args, 6, "EWC", 14));
  EXPECT_EQ("EWC 14", describe(lv.args, 6));
  EXPECT_TRUE(defineAccessor(lv.args, 7, "E", lv.getter, none));
  EXPECT_EQ("EA", describe(lv.args, 7));
  EXPECT_TRUE(hasAccessor(lv.args, 7, lv.getter, none));

  EXPECT_CALLRESULT_DOUBLE(
      2.0,
      JSObject::getNamed_RJS(
          lv.args, runtime, Predefined::getSymbolID(Predefined::length)));
  EXPECT_EQ(5u, lv.args->getSparseStorageUnsafe(runtime)->size());
  EXPECT_FALSE(lv.args->getClass(runtime)->getHasIndexLikeProperties());
}

#ifndef NDEBUG
/// An element is not an internal property, so it is never defined with
/// InternalForce, which skips the validation.
TEST_F(SparseArrayTest, DefineInternalForceDies) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
    PinnedValue<> val;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);
  lv.val = 5.0_hd;
  // An element that exists, and a new one.
  for (uint32_t index : {0u, 1u}) {
    SCOPED_TRACE(index);
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    EXPECT_DEATH_IF_SUPPORTED(
        (void)JSObject::defineOwnComputedPrimitive(
            lv.array,
            runtime,
            lv.key,
            DefinePropertyFlags::getDefaultNewPropertyFlags(),
            lv.val,
            PropOpFlags().plusInternalForce()),
        "an element is not an internal property");
  }
}
#endif

/// Shrinking an array deletes elements from the top, until one that is not
/// configurable. The storage has few entries here.
TEST_F(SparseArrayTest, SetLength) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);
  putEntry(lv.array, 100, "EWC", 1);
  putEntry(lv.array, 200, "EW", 2);
  putEntry(lv.array, 300, "EWC", 3);

  // To a length between two elements, and to a length that is an index.
  EXPECT_TRUE(setLength(lv.array, 999));
  EXPECT_EQ(999u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ(
      (std::vector<std::string>{"0", "100", "200", "300", "length"}),
      ownKeys(lv.array));
  EXPECT_TRUE(setLength(lv.array, 301));
  EXPECT_EQ("EWC 3", describe(lv.array, 300));
  EXPECT_TRUE(setLength(lv.array, 300));
  EXPECT_EQ("none", describe(lv.array, 300));
  EXPECT_EQ(300u, JSArray::getLength(*lv.array, runtime));

  // Enlarge the array, and add an element to delete.
  EXPECT_TRUE(setLength(lv.array, 400));
  EXPECT_EQ(400u, JSArray::getLength(*lv.array, runtime));
  EXPECT_TRUE(put(lv.array, 350, 4));

  // The element 200 stops it, and the elements below stay.
  EXPECT_FALSE(setLength(lv.array, 50));
  EXPECT_EQ(201u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ(
      (std::vector<std::string>{"0", "100", "200", "length"}),
      ownKeys(lv.array));
  // The same in strict mode.
  auto res = JSArray::setLengthProperty(
      lv.array, runtime, 50, PropOpFlags().plusThrowOnError());
  EXPECT_EQ(ExecutionStatus::EXCEPTION, res.getStatus());
  EXPECT_EQ(
      *runtime.TypeErrorPrototype,
      vmcast<JSObject>(runtime.getThrownValue())->getParent(runtime));
  runtime.clearThrownValue();
  EXPECT_EQ(201u, JSArray::getLength(*lv.array, runtime));

  // An element below the new length does not stop it.
  createSparse(lv.array);
  putEntry(lv.array, 100, "E", 1);
  EXPECT_TRUE(setLength(lv.array, 101));
  EXPECT_EQ(101u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ("E 1", describe(lv.array, 100));

  // Every element of a sealed array is not configurable.
  createSparse(lv.array);
  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_FALSE(setLength(lv.array, 500));
  EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ("EW 20", describe(lv.array, 1000));

  createSparse(lv.array);
  EXPECT_TRUE(setLength(lv.array, 0));
  EXPECT_EQ(0u, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ((std::vector<std::string>{"length"}), ownKeys(lv.array));
  EXPECT_TRUE(lv.array->isSparse(runtime));

  // The same test of the class finds a sealed dense array.
  createDense(lv.array);
  ASSERT_RETURNED(JSObject::seal(lv.array, runtime));
  EXPECT_TRUE(put(lv.array, 0, 11));
  EXPECT_FALSE(setLength(lv.array, 500));
  EXPECT_EQ(1001u, JSArray::getLength(*lv.array, runtime));
}

/// Shrinking an array whose elements were not added in order, and of which some
/// are not configurable or deleted.
class SparseArrayShrinkTest : public SparseArrayTest {
 protected:
  /// The number of calls of the getter in the array.
  int calls_ = 0;

  /// Write to \p out a sparse array with the length 100 and the elements 0 to
  /// 99 except 60 and 98. 40, 45 and 50, an accessor, are not configurable. The
  /// first and the last of them that was added is not the greatest.
  void createUnordered(MutableHandle<JSArray> out) {
    createEmpty(out);
    ASSERT_RETURNED(ArrayImpl::convertToSparse(out, runtime, 0));
    EXPECT_TRUE(put(out, 99, 99));
    putEntry(out, 40, "EW", 40);
    putGetter(out, 50, "E", &calls_);
    putEntry(out, 45, "EW", 45);
    for (uint32_t i = 99; i-- > 0;) {
      if (i != 40 && i != 45 && i != 50)
        EXPECT_TRUE(put(out, i, i));
    }
    for (uint32_t i : {60, 98, 99})
      EXPECT_TRUE(del(out, i));
    // Again, into the entry that it had.
    EXPECT_TRUE(put(out, 99, 1));
    EXPECT_EQ(100u, JSArray::getLength(*out, runtime));
    EXPECT_EQ(100u, out->getSparseStorageUnsafe(runtime)->size());
  }

  /// Expect that \p array has the length \p length and the elements that
  /// createUnordered() made below it.
  void expectShrunkTo(Handle<JSArray> array, uint32_t length) {
    EXPECT_EQ(length, JSArray::getLength(*array, runtime));
    std::vector<uint32_t> expected;
    for (uint32_t i = 0; i < length; ++i) {
      if (i != 60 && i != 98)
        expected.push_back(i);
    }
    expectSparse(array, expected);
  }
};

/// If no more indices go away than there are entries in no order, each is
/// looked up.
TEST_F(SparseArrayShrinkTest, FewIndices) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createUnordered(lv.array);
  for (uint32_t length : {99, 98, 97, 55}) {
    EXPECT_TRUE(setLength(lv.array, length));
    expectShrunkTo(lv.array, length);
  }
  EXPECT_FALSE(setLength(lv.array, 10));
  expectShrunkTo(lv.array, 51);
  EXPECT_EQ(0, calls_);
}

/// Otherwise the entries are searched.
TEST_F(SparseArrayShrinkTest, ManyIndices) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createUnordered(lv.array);
  EXPECT_TRUE(setLength(lv.array, 1000));
  EXPECT_TRUE(setLength(lv.array, 55));
  expectShrunkTo(lv.array, 55);
  EXPECT_TRUE(setLength(lv.array, 1000));
  EXPECT_FALSE(setLength(lv.array, 0));
  expectShrunkTo(lv.array, 51);
  EXPECT_EQ(0, calls_);
}

/// Down to 0, one at a time and at once. The entries go away.
TEST_F(SparseArrayShrinkTest, ToZero) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (bool atOnce : {false, true}) {
    SCOPED_TRACE(atOnce);
    createEmpty(lv.array);
    ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
    for (uint32_t i = 0; i < 10; ++i)
      EXPECT_TRUE(put(lv.array, i, i));
    for (uint32_t length = atOnce ? 1 : 10; length-- > 0;)
      EXPECT_TRUE(setLength(lv.array, length));
    EXPECT_EQ(0u, JSArray::getLength(*lv.array, runtime));
    expectSparse(lv.array, {});
    EXPECT_EQ(0u, lv.array->getSparseStorageUnsafe(runtime)->size());
    EXPECT_TRUE(put(lv.array, 5, 1));
    expectSparse(lv.array, {5});
    EXPECT_EQ(6u, JSArray::getLength(*lv.array, runtime));
    EXPECT_EQ(1u, lv.array->getSparseStorageUnsafe(runtime)->size());
  }
}

/// The keys of a sparse array are its indices, in ascending order, and then
/// `length`.
TEST_F(SparseArrayTest, OwnPropertyKeys) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSArray> keys;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);
  EXPECT_TRUE(put(lv.array, 500, 1));
  EXPECT_TRUE(put(lv.array, 7, 2));
  putEntry(lv.array, 9, "WC", 3);
  EXPECT_EQ(
      (std::vector<std::string>{"0", "7", "9", "500", "1000", "length"}),
      ownKeys(lv.array));
  EXPECT_EQ(
      (std::vector<uint32_t>{0, 7, 9, 500, 1000}), visitedIndices(lv.array));

  // The element 9 and the length are not enumerable.
  auto keysRes = JSObject::getOwnPropertyNames(lv.array, runtime, true);
  ASSERT_FALSE(isException(keysRes));
  lv.keys = std::move(*keysRes);
  ASSERT_EQ(4u, JSArray::getLength(*lv.keys, runtime));
  EXPECT_EQ(7, lv.keys->at(runtime, 1).getNumber(runtime));
  EXPECT_EQ(500, lv.keys->at(runtime, 2).getNumber(runtime));

  // A callback that returns false stops the enumeration.
  uint32_t count = 0;
  EXPECT_FALSE(
      JSObject::forEachOwnPropertyWhile(
          lv.array,
          runtime,
          [&count](Runtime &, uint32_t index, ComputedPropertyDescriptor) {
            ++count;
            return index != 7;
          },
          [](Runtime &, SymbolID, NamedPropertyDescriptor) { return true; }));
  EXPECT_EQ(2u, count);
}

/// The storage for the keys is sized by the number of elements, not by the
/// distance between them.
TEST_F(SparseArrayTest, OwnPropertyKeysCapacity) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSArray> keys;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparse(lv.array);
  EXPECT_TRUE(del(lv.array, 1000));
  EXPECT_TRUE(put(lv.array, 1 << 24, 1));

  auto keysRes = JSObject::getOwnPropertyNames(lv.array, runtime, false);
  ASSERT_FALSE(isException(keysRes));
  lv.keys = std::move(*keysRes);
  EXPECT_EQ(3u, JSArray::getLength(*lv.keys, runtime));
  EXPECT_GE(8u, lv.keys->getIndexedStorageUnsafe(runtime)->capacity());
}

/// Enumerate an array with elements at both ends of the index range. A loop
/// over the range would take hours.
class SparseArrayWholeRangeTest : public SparseArrayTest {
 protected:
  /// Write to \p out a sparse array with the elements 0 and 4294967294.
  void createWholeRange(MutableHandle<JSArray> out) {
    createSparse(out);
    EXPECT_TRUE(del(out, 1000));
    EXPECT_TRUE(put(out, 0xFFFFFFFE, 1));
    EXPECT_EQ(0xFFFFFFFFu, JSArray::getLength(*out, runtime));
    EXPECT_EQ(
        (std::pair<uint32_t, uint32_t>{0, 0xFFFFFFFF}),
        JSObject::getOwnIndexedRange(*out, runtime));
  }
};

/// The elements themselves, and shrinking to 0.
TEST_F(SparseArrayWholeRangeTest, SetLength) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createWholeRange(lv.array);
  EXPECT_EQ("EWC 10", describe(lv.array, 0));
  EXPECT_EQ("EWC 1", describe(lv.array, 0xFFFFFFFE));
  EXPECT_EQ("none", describe(lv.array, 0xFFFFFFFD));
  EXPECT_TRUE(setLength(lv.array, 0));
  EXPECT_EQ("none", describe(lv.array, 0));
  EXPECT_EQ("none", describe(lv.array, 0xFFFFFFFE));

  // The last element there can be is not configurable.
  createWholeRange(lv.array);
  putEntry(lv.array, 0xFFFFFFFE, "EW", 2);
  for (uint32_t length : {0u, 0xFFFFFFFEu}) {
    EXPECT_FALSE(setLength(lv.array, length));
    EXPECT_EQ(0xFFFFFFFFu, JSArray::getLength(*lv.array, runtime));
    expectSparse(lv.array, {0, 0xFFFFFFFE});
  }
}

/// getOwnPropertyKeys().
TEST_F(SparseArrayWholeRangeTest, OwnPropertyKeys) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createWholeRange(lv.array);
  EXPECT_EQ(
      (std::vector<std::string>{"0", "4294967294", "length"}),
      ownKeys(lv.array));
}

/// forEachOwnPropertyWhile().
TEST_F(SparseArrayWholeRangeTest, ForEachOwnPropertyWhile) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createWholeRange(lv.array);
  EXPECT_EQ((std::vector<uint32_t>{0, 0xFFFFFFFE}), visitedIndices(lv.array));
}

/// The indexed range is that of all indices if there is an element, and empty
/// otherwise.
TEST_F(SparseArrayTest, GetOwnIndexedRange) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  using Range = std::pair<uint32_t, uint32_t>;
  createSparse(lv.array);
  EXPECT_TRUE(del(lv.array, 0));
  EXPECT_EQ(
      (Range{0, 0xFFFFFFFF}), JSObject::getOwnIndexedRange(*lv.array, runtime));
  EXPECT_TRUE(del(lv.array, 1000));
  EXPECT_EQ((Range{0, 0}), JSObject::getOwnIndexedRange(*lv.array, runtime));
  EXPECT_EQ((std::vector<std::string>{"length"}), ownKeys(lv.array));
}

/// A sparse transfer list. Its elements are transferred as the ones of a dense
/// list are. One that is missing, or is an accessor, is an error, and the
/// getter is not called.
TEST_F(SparseArrayTest, TransferList) {
  struct : Locals {
    PinnedValue<JSArrayBuffer> buffer;
    PinnedValue<JSArray> list;
    PinnedValue<JSArray> result;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.buffer = JSArrayBuffer::create(runtime);
  ASSERT_RETURNED(JSArrayBuffer::createDataBlock(runtime, lv.buffer, 4, true));
  lv.buffer->getDataBlock()[3] = 42;

  auto listRes = JSArray::create(runtime, 1, 1);
  ASSERT_FALSE(isException(listRes));
  lv.list = std::move(*listRes);
  ASSERT_RETURNED(JSArray::setElementAt(lv.list, runtime, 0, lv.buffer));
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.list, runtime, 0));

  // Check that serializing with the list as it is fails.
  auto expectError = [&] {
    auto res = serializeWithTransfer_RJS(
        runtime, Runtime::getUndefinedValue(), lv.list);
    ASSERT_EQ(ExecutionStatus::EXCEPTION, res.getStatus());
    EXPECT_EQ(
        "Transfer list contains non-transferable value",
        takeThrownMessage(runtime));
    EXPECT_TRUE(lv.buffer->attached());
  };
  EXPECT_TRUE(defineValue(lv.list, 1, "EC", 5));
  expectError();
  EXPECT_TRUE(del(lv.list, 1));
  EXPECT_EQ(2u, JSArray::getLength(*lv.list, runtime));
  expectError();
  int calls = 0;
  putGetter(lv.list, 1, "EC", &calls);
  expectError();
  EXPECT_EQ(0, calls);

  EXPECT_TRUE(setLength(lv.list, 1));
  EXPECT_TRUE(lv.list->isSparse(runtime));
  auto serialized =
      serializeWithTransfer_RJS(runtime, Runtime::getUndefinedValue(), lv.list);
  ASSERT_FALSE(isException(serialized));
  EXPECT_FALSE(lv.buffer->attached());

  auto result = deserializeWithTransfer(runtime, *serialized);
  ASSERT_FALSE(isException(result));
  lv.result = std::move(*result);
  // The serialized value and then the transferred ones.
  ASSERT_EQ(2u, JSArray::getLength(*lv.result, runtime));
  EXPECT_TRUE(lv.result->at(runtime, 0).isUndefined());
  auto *transferred =
      dyn_vmcast<JSArrayBuffer>(lv.result->at(runtime, 1).unboxToHV(runtime));
  ASSERT_TRUE(transferred);
  ASSERT_EQ(4u, transferred->size());
  EXPECT_EQ(42, transferred->getDataBlock()[3]);
}

/// The fixture of the tests that need a moving heap more often than the usual
/// one in a hundred allocations, in a build with handle sanitization. Not on
/// every one, because Hades only moves what was allocated since the last time.
class ArrayMovingHeapTest : public RuntimeTestFixtureBase {
 public:
  ArrayMovingHeapTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder()
                .withGCConfig(
                    GCConfig::Builder(kTestGCConfigBuilder)
                        .withSanitizeConfig(
                            GCSanitizeConfig::Builder()
                                .withSanitizeRate(0.1)
                                .withRandomSeed(1)
                                .build())
                        .build())
                .build()) {}
};

/// The deserialized value is stored in the array that deserializeWithTransfer()
/// returns. If it is a number, boxing it can move that array.
TEST_F(ArrayMovingHeapTest, DeserializeNumberWithTransfer) {
  struct : Locals {
    PinnedValue<> number;
    PinnedValue<JSArrayBuffer> buffer;
    PinnedValue<JSArray> list;
    PinnedValue<JSArray> result;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.number = HermesValue::encodeTrustedNumberValue(1.1);
  for (int i = 0; i < 100; ++i) {
    lv.buffer = JSArrayBuffer::create(runtime);
    ASSERT_RETURNED(
        JSArrayBuffer::createDataBlock(runtime, lv.buffer, 4, true));
    auto listRes = JSArray::create(runtime, 1, 1);
    ASSERT_FALSE(isException(listRes));
    lv.list = std::move(*listRes);
    ASSERT_RETURNED(JSArray::setElementAt(lv.list, runtime, 0, lv.buffer));

    auto serialized = serializeWithTransfer_RJS(runtime, lv.number, lv.list);
    ASSERT_FALSE(isException(serialized));
    auto result = deserializeWithTransfer(runtime, *serialized);
    ASSERT_FALSE(isException(result));
    lv.result = std::move(*result);

    ASSERT_EQ(2u, JSArray::getLength(*lv.result, runtime));
    ASSERT_EQ(1.1, lv.result->at(runtime, 0).getNumber(runtime));
    ASSERT_TRUE(
        vmisa<JSArrayBuffer>(lv.result->at(runtime, 1).unboxToHV(runtime)));
  }
}

/// The test method HermesInternal.isSparseArray().
TEST_F(SparseArrayTest, IsSparseArrayTestMethod) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSObject> internal;
    PinnedValue<StringPrimitive> name;
    PinnedValue<Callable> func;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};
  GET_GLOBAL(HermesInternal);
  lv.internal.castAndSetHermesValue<JSObject>(propRes->getHermesValue());
  auto nameRes =
      StringPrimitive::create(runtime, createASCIIRef("isSparseArray"));
  ASSERT_FALSE(isException(nameRes));
  lv.name.castAndSetHermesValue<StringPrimitive>(*nameRes);
  propRes = JSObject::getComputed_RJS(lv.internal, runtime, lv.name);
  ASSERT_FALSE(isException(propRes));
  ASSERT_TRUE(vmisa<Callable>(propRes->getHermesValue()));
  lv.func.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // \return the result of a call with \p arg.
  auto call = [&](HermesValue arg) {
    auto res = Callable::executeCall1(
        lv.func, runtime, Runtime::getUndefinedValue(), arg);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return (*res)->getBool();
  };
  createDense(lv.array);
  EXPECT_FALSE(call(lv.array.getHermesValue()));
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
  EXPECT_TRUE(call(lv.array.getHermesValue()));
  EXPECT_FALSE(call(lv.internal.getHermesValue()));
  EXPECT_FALSE(call(5.0_hd));
}

#ifndef NDEBUG
/// The array census lists a sparse array apart from the dense ones.
TEST_F(SparseArrayTest, Census) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSArray> other;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);

  // \return the census of the sparse arrays.
  auto sparseCensus = [this] {
    std::string census;
    llvh::raw_string_ostream os{census};
    runtime.printArrayCensus(os);
    os.flush();
    const auto pos = census.find("Array Census for sparse JSArray:\n");
    EXPECT_NE(std::string::npos, pos);
    return census.substr(pos);
  };
  EXPECT_NE(std::string::npos, sparseCensus().find("\tNo sparse JSArrays\n"));

  // One array, with the capacity 2 + 7.
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 7));
  const std::string sizeOfArray =
      std::to_string(lv.array->getAllocatedSizeSlow());
  EXPECT_TRUE(
      std::regex_search(
          sparseCensus(), std::regex("\n *9 +" + sizeOfArray + " +1 ")));

  // Another one with the capacity 2 + 5, of which 7 entries are wasted, because
  // both elements are deleted. The first one has 7 wasted entries too.
  createDense(lv.other);
  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.other, runtime, 5));
  EXPECT_TRUE(del(lv.other, 0));
  EXPECT_TRUE(del(lv.other, 1000));
  // The last two columns: the part of all wasted entries, and the sum so far.
  EXPECT_TRUE(
      std::regex_search(
          sparseCensus(),
          std::regex("\n *7 .* 50\\.00%? +50\\.00%?\n *9 .* 50\\.00%? ")))
      << sparseCensus();
}
#endif

/// New elements at or above the length of a dense array, on a heap with room
/// for storages of several megabytes.
class ArrayAppendTest : public ExtremeLargeHeapRuntimeTestFixture {
 protected:
  /// The largest distance from the end of the storage at which it grows to take
  /// an element.
  static constexpr uint32_t kMaxGap = 1 << 20;

  /// The storage range and the length of an array: {begin, end, length}.
  using Range = std::vector<uint32_t>;

  /// Write to \p out a new array.
  void create(uint32_t capacity, uint32_t length, MutableHandle<JSArray> out) {
    auto res = JSArray::create(runtime, capacity, length);
    ASSERT_FALSE(isException(res));
    out.set(res->get());
  }

  /// Assign \p index to the element \p index of \p array, which must be at or
  /// above its length, and expect that it has that value, and that the index
  /// before it, if that was not below the length, has no element.
  /// \return the resulting range.
  Range append(Handle<JSArray> array, uint32_t index) {
    struct : Locals {
      PinnedValue<> key;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    const uint32_t oldLength = JSArray::getLength(*array, runtime);
    EXPECT_LE(oldLength, index);
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    auto putRes = JSObject::putComputed_RJS(array, runtime, lv.key, lv.key);
    EXPECT_EQ(ExecutionStatus::RETURNED, putRes.getStatus());
    EXPECT_TRUE(*putRes);
    expectElement(array, index);
    if (index > oldLength) {
      EXPECT_FALSE(JSObject::haveOwnIndexed(array, runtime, index - 1));
    }
    return {
        array->getBeginIndex(),
        array->getEndIndex(),
        JSArray::getLength(*array, runtime)};
  }

  /// Expect that the element \p index of \p array has the value \p index.
  void expectElement(Handle<JSArray> array, uint32_t index) {
    struct : Locals {
      PinnedValue<> key;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    EXPECT_CALLRESULT_DOUBLE(
        index, JSObject::getComputed_RJS(array, runtime, lv.key));
  }
};

/// An array without storage, or with an empty one, starts at any index.
TEST_F(ArrayAppendTest, FirstElement) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  create(0, 0, lv.array);
  EXPECT_EQ(
      (Range{0xFFFFFFFE, 0xFFFFFFFF, 0xFFFFFFFF}),
      append(lv.array, 0xFFFFFFFE));

  // The last index that the storage has room for.
  create(4, 0, lv.array);
  const uint32_t capacity =
      lv.array->getIndexedStorageUnsafe(runtime)->capacity();
  EXPECT_EQ((Range{0, capacity, capacity}), append(lv.array, capacity - 1));

  // An index that it has no room for.
  create(4, 0, lv.array);
  EXPECT_EQ((Range{5000000, 5000001, 5000001}), append(lv.array, 5000000));
  // The storage did not have to grow.
  EXPECT_GE(5u, lv.array->getIndexedStorageUnsafe(runtime)->capacity());
}

/// The storage takes an element that it has room for, and grows for others.
TEST_F(ArrayAppendTest, Grow) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // The storage of the first element has room for four.
  create(0, 0, lv.array);
  EXPECT_EQ((Range{100, 101, 101}), append(lv.array, 100));
  EXPECT_EQ((Range{100, 102, 102}), append(lv.array, 101));
  EXPECT_EQ((Range{100, 104, 104}), append(lv.array, 103));
  EXPECT_EQ((Range{100, 201, 201}), append(lv.array, 200));
  for (uint32_t index : {100, 101, 103, 200})
    expectElement(lv.array, index);
  EXPECT_TRUE(lv.array->at(runtime, 102).isEmpty());

  // A storage that already has the index, because it ends above the length.
  create(8, 3, lv.array);
  ASSERT_RETURNED(JSArray::setStorageEndIndex(lv.array, runtime, 8));
  EXPECT_EQ((Range{0, 8, 6}), append(lv.array, 5));
  EXPECT_EQ((Range{0, 8, 8}), append(lv.array, 7));
}

/// The largest distance at which the storage grows. It takes an element further
/// away only if it already has room.
TEST_F(ArrayAppendTest, FarElement) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // The last index that the storage has room for.
  create(kMaxGap + 10, 1, lv.array);
  uint32_t capacity = lv.array->getIndexedStorageUnsafe(runtime)->capacity();
  EXPECT_EQ((Range{0, capacity, capacity}), append(lv.array, capacity - 1));

  // The same in a storage that does not begin at 0. Shrinking the array keeps
  // the storage that two steps have grown.
  create(0, 0, lv.array);
  append(lv.array, 100);
  append(lv.array, 100 + kMaxGap);
  append(lv.array, 100 + 2 * kMaxGap);
  EXPECT_CALLRESULT_BOOL_RAW(
      TRUE, JSArray::setLengthProperty(lv.array, runtime, 101));
  capacity = lv.array->getIndexedStorageUnsafe(runtime)->capacity();
  EXPECT_LT(2 * kMaxGap, capacity);
  EXPECT_EQ(
      (Range{100, 100 + capacity, 100 + capacity}),
      append(lv.array, 100 + capacity - 1));

  create(1, 1, lv.array);
  EXPECT_EQ(
      (Range{0, kMaxGap + 2, kMaxGap + 2}), append(lv.array, 1 + kMaxGap));
  EXPECT_FALSE(lv.array->isSparse(runtime));

  create(1, 1, lv.array);
  EXPECT_EQ((Range{0, 0, kMaxGap + 3}), append(lv.array, 2 + kMaxGap));
  EXPECT_TRUE(lv.array->isSparse(runtime));
}

/// The storage does not take an element with other than the default attributes,
/// not even if it has room. That makes the array sparse.
TEST_F(ArrayAppendTest, OtherAttributes) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (uint32_t index : {1u, 3u}) {
    SCOPED_TRACE(index);
    create(4, 1, lv.array);
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    DefinePropertyFlags dpFlags{};
    dpFlags.setValue = 1;
    dpFlags.setEnumerable = 1;
    dpFlags.enumerable = 1;
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE,
        JSObject::defineOwnComputedPrimitive(
            lv.array, runtime, lv.key, dpFlags, lv.key));
    expectElement(lv.array, index);
    EXPECT_EQ(index + 1, JSArray::getLength(*lv.array, runtime));
    EXPECT_TRUE(lv.array->isSparse(runtime));
    ComputedPropertyDescriptor desc;
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE,
        JSObject::getOwnComputedPrimitiveDescriptor(
            lv.array, runtime, lv.key, JSObject::IgnoreProxy::No, desc));
    EXPECT_TRUE(desc.flags.enumerable);
    EXPECT_FALSE(desc.flags.writable);
    EXPECT_FALSE(desc.flags.configurable);
  }
}

#if HERMESVM_GCKIND == _HERMESVM_GCVALUE_HADES
using ArrayLargeHeapTest = LargeHeapRuntimeTestFixture;

/// An array with capacity maxYoungGenAllocationCapacity() is allocated
/// together with its storage in a single young gen allocation.
TEST_F(ArrayLargeHeapTest, CreateWithMaxYoungGenAllocationCapacity) {
  struct : Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  constexpr uint32_t capacity = JSArray::maxYoungGenAllocationCapacity();
  // The array and its storage exactly fill the maximum young gen allocation.
  EXPECT_EQ(
      heapAlignSize(cellSize<JSArray>()) +
          heapAlignSize(JSArray::StorageType::allocationSize(capacity)),
      GC::maxYoungGenAllocationSize());

  auto arrayRes = JSArray::create(runtime, capacity, capacity);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);
  EXPECT_EQ(capacity, JSArray::getLength(lv.array.get(), runtime));

  // Write the last element, then make sure it survives a collection.
  lv.value = 1.0_hd;
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, capacity - 1, lv.value),
      ExecutionStatus::EXCEPTION);
  runtime.collect("test");
  EXPECT_EQ(capacity, JSArray::getLength(lv.array.get(), runtime));
  EXPECT_EQ(1.0_hd, lv.array->at(runtime, capacity - 1).unboxToHV(runtime));
}
#endif

} // namespace
