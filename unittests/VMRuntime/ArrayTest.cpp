/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/ArrayStorage.h"

#include "VMRuntimeTestHelpers.h"

#include "hermes/VM/JSArrayBuffer.h"
#include "hermes/VM/SerializedValue.h"

using namespace hermes::vm;

namespace {

using ArrayTest = RuntimeTestFixture;

/// Test only the C++ API. We use the high-level API only when it is necessary
/// in order to access some part of the C++ API.
TEST_F(ArrayTest, CppAPITest) {
  struct : Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // We allocate a lot of handles in row.
  GCScope scope(runtime, "ArrayTest.CppAPITest", 128);

  auto arrayRes = JSArray::create(runtime, 1, 0);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);

  // Make sure the beginning is at 0.
  ASSERT_EQ(0u, lv.array->getBeginIndex());
  // Make sure the length is 0.
  ASSERT_EQ(0u, lv.array->getEndIndex());

  // Call haveOwnIndexed() and getOwnIndexed() on a element not in the array.
  ComputedPropertyDescriptor desc;
  ASSERT_FALSE(*lv.array->getOwnComputedPrimitiveDescriptor(
      lv.array,
      runtime,
      runtime.makeHandle(100.0_hd),
      JSObject::IgnoreProxy::No,
      desc));
  EXPECT_CALLRESULT_UNDEFINED(lv.array->getComputed_RJS(
      lv.array, runtime, runtime.makeHandle(100.0_hd)));

// Obtain the value a couple of different ways and check its value.
#define EXPECT_INDEX_VALUE(value, array, index)                               \
  EXPECT_EQ(value, array->at(runtime, index).unboxToHV(runtime));             \
  ASSERT_TRUE(*array->getOwnComputedDescriptor(                               \
      array,                                                                  \
      runtime,                                                                \
      runtime.makeHandle(HermesValue::encodeTrustedNumberValue(index)),       \
      desc));                                                                 \
  EXPECT_CALLRESULT_VALUE(                                                    \
      value,                                                                  \
      JSArray::getComputedPropertyValue_RJS(                                  \
          array,                                                              \
          runtime,                                                            \
          array,                                                              \
          desc,                                                               \
          runtime.makeHandle(HermesValue::encodeTrustedNumberValue(index)))); \
  EXPECT_CALLRESULT_VALUE(                                                    \
      value,                                                                  \
      array->getComputed_RJS(                                                 \
          array,                                                              \
          runtime,                                                            \
          runtime.makeHandle(HermesValue::encodeTrustedNumberValue(index))));

  // array[100] = 50. This will case a reallocation.
  ASSERT_NE(
      JSArray::setElementAt(
          lv.array, runtime, 100, runtime.makeHandle(50.0_hd)),
      ExecutionStatus::EXCEPTION);
  // Length must be 101.
  ASSERT_EQ(101u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);

  // array[90] = 40. This will cause a reallocation.
  ASSERT_NE(
      JSArray::setElementAt(lv.array, runtime, 90, runtime.makeHandle(40.0_hd)),
      ExecutionStatus::EXCEPTION);
  // Length must still be 101.
  ASSERT_EQ(101u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);

  // array[105] = 60. This will case a reallocation.
  ASSERT_NE(
      JSArray::setElementAt(
          lv.array, runtime, 105, runtime.makeHandle(60.0_hd)),
      ExecutionStatus::EXCEPTION);
  ASSERT_EQ(106u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);

  // array[106] = 70. This will not case a reallocation.
  ASSERT_NE(
      JSArray::setElementAt(
          lv.array, runtime, 106, runtime.makeHandle(70.0_hd)),
      ExecutionStatus::EXCEPTION);
  ASSERT_EQ(107u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(50.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  EXPECT_INDEX_VALUE(70.0_hd, lv.array, 106);

  // array[100] = 51. We are updating an element in-place.
  ASSERT_NE(
      JSArray::setElementAt(
          lv.array, runtime, 100, runtime.makeHandle(51.0_hd)),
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
  ASSERT_FALSE(*lv.array->getOwnComputedPrimitiveDescriptor(
      lv.array,
      runtime,
      runtime.makeHandle(106.0_hd),
      JSObject::IgnoreProxy::No,
      desc));
  EXPECT_CALLRESULT_UNDEFINED(lv.array->getComputed_RJS(
      lv.array, runtime, runtime.makeHandle(106.0_hd)));

  // Increase to 107 again.
  JSArray::setStorageEndIndex(lv.array, runtime, 107);
  ASSERT_EQ(107u, lv.array->getEndIndex());
  EXPECT_INDEX_VALUE(40.0_hd, lv.array, 90);
  EXPECT_INDEX_VALUE(51.0_hd, lv.array, 100);
  EXPECT_INDEX_VALUE(60.0_hd, lv.array, 105);
  ASSERT_FALSE(*lv.array->getOwnComputedPrimitiveDescriptor(
      lv.array,
      runtime,
      runtime.makeHandle(106.0_hd),
      JSObject::IgnoreProxy::No,
      desc));
  EXPECT_CALLRESULT_UNDEFINED(lv.array->getComputed_RJS(
      lv.array, runtime, runtime.makeHandle(106.0_hd)));

  // array[106] = 70 again.
  ASSERT_NE(
      JSArray::setElementAt(
          lv.array, runtime, 106, runtime.makeHandle(70.0_hd)),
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
  ASSERT_TRUE(*JSObject::putNamed_RJS(
      lv.array, runtime, lengthID, runtime.makeHandle(5.0_hd)));
  ASSERT_EQ(5u, JSArray::getLength(lv.array.get(), runtime));
  EXPECT_CALLRESULT_DOUBLE(
      5.0, JSObject::getNamed_RJS(lv.array, runtime, lengthID));

  // Try setting it to an invalid value.
  {
    auto res = JSObject::putNamed_RJS(
        lv.array, runtime, lengthID, runtime.makeHandle(5.1_hd));
    ASSERT_TRUE(isException(res));
    runtime.clearThrownValue();
  }

  // Make sure it didn't change.
  ASSERT_EQ(5u, JSArray::getLength(lv.array.get(), runtime));
  EXPECT_CALLRESULT_DOUBLE(
      5.0, JSObject::getNamed_RJS(lv.array, runtime, lengthID));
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
    GCScopeMarkerRAII marker{runtime};
    lv.buffer = JSArrayBuffer::create(
        runtime, Handle<JSObject>::vmcast(&runtime.arrayBufferPrototype));
    ASSERT_EQ(
        ExecutionStatus::RETURNED,
        JSArrayBuffer::createDataBlock(runtime, lv.buffer, 4, true));
    auto listRes = JSArray::create(runtime, 1, 1);
    ASSERT_FALSE(isException(listRes));
    lv.list = std::move(*listRes);
    ASSERT_EQ(
        ExecutionStatus::RETURNED,
        JSArray::setElementAt(lv.list, runtime, 0, lv.buffer));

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
} // namespace
