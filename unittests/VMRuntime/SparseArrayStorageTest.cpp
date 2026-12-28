/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/SparseArrayStorage.h"

#include "VMRuntimeTestHelpers.h"

#include "hermes/VM/AlignedHeapSegment.h"
#include "hermes/VM/JSArray.h"
#include "hermes/VM/JSObject.h"
#include "hermes/VM/PrimitiveBox.h"
#include "hermes/VM/sh_mirror.h"

#include <algorithm>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <vector>

using namespace hermes::vm;

namespace {

/// The usual test heap.
using SparseArrayStorageTest = RuntimeTestFixture;

/// A heap with room for storages of several segments.
using SparseArrayStorageBigHeapTest = ExtremeLargeHeapRuntimeTestFixture;

/// The configuration of the usual test heap, with the Handle-SAN sanitize rate
/// \p rate instead of one in a hundred.
GCConfig::Builder configWithSanitizeRate(double rate) {
  return GCConfig::Builder(kTestGCConfigBuilder)
      .withSanitizeConfig(
          GCSanitizeConfig::Builder().withSanitizeRate(rate).build());
}

/// A heap that the Handle-SAN builds move on every allocation.
class SparseArrayStorageMovingHeapTest : public RuntimeTestFixtureBase {
 public:
  /// Create the runtime with a sanitize rate of 1.
  SparseArrayStorageMovingHeapTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder()
                .withGCConfig(configWithSanitizeRate(1.0).build())
                .build()) {}
};

/// A heap of 32MB that cannot grow. The sanitize rate is 0, because Hades
/// ignores the size limit of a heap that Handle-SAN moves.
class SparseArrayStorageFixedHeapTest : public RuntimeTestFixtureBase {
 public:
  /// The size of the heap in bytes.
  static constexpr uint32_t kHeapSize = 32 << 20;

  /// Create the runtime with the fixed heap.
  SparseArrayStorageFixedHeapTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder()
                .withGCConfig(TestGCConfigFixedSize(
                    kHeapSize,
                    configWithSanitizeRate(0.0)))
                .build()) {}
};

/// \return the largest capacity of a storage whose cell has at most \p bytes
/// bytes. An entry takes a value, a key and the flags, and the hash table has a
/// power of two slots, at least 1.5 for each entry.
constexpr uint32_t capacityForSize(uint32_t bytes) {
  constexpr uint32_t kEntrySize =
      sizeof(SmallHermesValue) + sizeof(uint32_t) + sizeof(SparseEntryFlags);
  const uint32_t space = bytes - sizeof(SparseArrayStorage);
  uint32_t res = 0;
  for (uint32_t slots = 1; slots * sizeof(uint32_t) < space; slots *= 2) {
    res = std::max<uint32_t>(
        res,
        std::min<uint32_t>(
            slots * 2 / 3, (space - slots * sizeof(uint32_t)) / kEntrySize));
  }
  return res;
}

/// The key, the flags and the value of an element, as contents() reads them.
using Entry = std::tuple<uint32_t, std::string, double>;

/// \return the flags whose letters are in \p letters: E(numerable),
/// W(ritable), C(onfigurable), A(ccessor).
SparseEntryFlags makeFlags(const std::string &letters) {
  auto has = [&letters](char c) {
    return letters.find(c) != std::string::npos;
  };
  SparseEntryFlags f{};
  f.enumerable = has('E');
  f.writable = has('W');
  f.configurable = has('C');
  f.accessor = has('A');
  return f;
}

/// \return the letters of the flags that are set in \p f, in the order EWCA.
std::string flagLetters(SparseEntryFlags f) {
  return std::string(f.enumerable ? "E" : "") + (f.writable ? "W" : "") +
      (f.configurable ? "C" : "") + (f.accessor ? "A" : "");
}

/// \return the number that \p value is, or that the JSNumber it points to
/// holds.
double numberOf(Runtime &runtime, SmallHermesValue value) {
  if (value.isNumber())
    return value.getNumber(runtime);
  return vmcast<JSNumber>(value.getObject(runtime))->getPrimitiveNumber();
}

/// \return the elements of \p st, in the order of their positions. Every value
/// must be a number or a JSNumber. Expect that numElements() is their number.
std::vector<Entry> contents(Runtime &runtime, const SparseArrayStorage *st) {
  std::vector<Entry> res;
  for (uint32_t pos = 0; pos < st->size(); ++pos) {
    if (st->isDeleted(pos)) {
      EXPECT_TRUE(st->value(pos).isEmpty());
      EXPECT_EQ("", flagLetters(st->flags(pos)));
      continue;
    }
    res.emplace_back(
        st->key(pos),
        flagLetters(st->flags(pos)),
        numberOf(runtime, st->value(pos)));
  }
  EXPECT_EQ(res.size(), st->numElements());
  return res;
}

/// Delete the element with the key \p key, which must exist.
void eraseKey(Runtime &runtime, Handle<SparseArrayStorage> st, uint32_t key) {
  auto pos = st->find(key);
  ASSERT_TRUE(pos.hasValue()) << key;
  st->erase(*pos, runtime.getHeap());
}

/// Write a new empty storage with capacity \p capacity to \p out.
void createStorage(
    Runtime &runtime,
    uint32_t capacity,
    MutableHandle<SparseArrayStorage> out) {
  auto res = SparseArrayStorage::create(runtime, capacity);
  ASSERT_NE(ExecutionStatus::EXCEPTION, res.getStatus());
  out.set(res->get());
}

/// Insert an element whose value is the number \p value.
void insertNumber(
    Runtime &runtime,
    Handle<SparseArrayStorage> st,
    uint32_t key,
    const std::string &flags,
    double value) {
  // The encoding may allocate, so it comes before the first use of *st.
  auto shv = SmallHermesValue::encodeNumberValue(value, runtime);
  st->insertWithinCapacity(key, makeFlags(flags), shv, runtime.getHeap());
}

/// Insert an element whose value is a new JSNumber that holds \p value and that
/// only the storage refers to.
void insertObject(
    Runtime &runtime,
    Handle<SparseArrayStorage> st,
    uint32_t key,
    const std::string &flags,
    double value) {
  PseudoHandle<JSNumber> obj = JSNumber::create(runtime, value);
  st->insertWithinCapacity(
      key,
      makeFlags(flags),
      SmallHermesValue::encodeObjectValue(obj.get(), runtime),
      runtime.getHeap());
}

/// Insert an element whose value is undefined, without allocating.
void insertUndefined(
    Runtime &runtime,
    Handle<SparseArrayStorage> st,
    uint32_t key) {
  st->insertWithinCapacity(
      key,
      SparseEntryFlags::defaults(),
      SmallHermesValue::encodeUndefinedValue(),
      runtime.getHeap());
}

/// Write to \p out a sparse array without elements, whose storage has room for
/// \p capacity entries.
void createSparseArray(
    Runtime &runtime,
    uint32_t capacity,
    MutableHandle<JSArray> out) {
  auto res = JSArray::create(runtime, 0, 0);
  ASSERT_NE(ExecutionStatus::EXCEPTION, res.getStatus());
  out.set(res->get());
  ASSERT_EQ(
      ExecutionStatus::RETURNED,
      ArrayImpl::convertToSparse(out, runtime, capacity));
  ASSERT_EQ(capacity, out->getSparseStorageUnsafe(runtime)->capacity());
}

/// Expect that \p status is EXCEPTION, that the exception is a RangeError, and
/// clear it.
void expectRangeError(Runtime &runtime, ExecutionStatus status) {
  ASSERT_EQ(ExecutionStatus::EXCEPTION, status);
  EXPECT_EQ(
      *runtime.RangeErrorPrototype,
      vmcast<JSObject>(runtime.getThrownValue())->getParent(runtime));
  runtime.clearThrownValue();
}

/// Expect that SparseArrayStorage::create(runtime, \p capacity) throws a
/// RangeError.
void expectCreateThrowsRangeError(Runtime &runtime, uint32_t capacity) {
  expectRangeError(
      runtime, SparseArrayStorage::create(runtime, capacity).getStatus());
}

/// The conversions between SparseEntryFlags and PropertyFlags.
TEST(SparseEntryFlagsTest, ConvertPropertyFlags) {
  EXPECT_EQ("", flagLetters(SparseEntryFlags{}));
  EXPECT_EQ("EWC", flagLetters(SparseEntryFlags::defaults()));

  // Each flag maps to its own.
  PropertyFlags pf{};
  pf.enumerable = 1;
  EXPECT_EQ("E", flagLetters(SparseEntryFlags::fromPropertyFlags(pf)));
  EXPECT_EQ(pf, makeFlags("E").toPropertyFlags());
  pf.clear();
  pf.writable = 1;
  EXPECT_EQ("W", flagLetters(SparseEntryFlags::fromPropertyFlags(pf)));
  EXPECT_EQ(pf, makeFlags("W").toPropertyFlags());
  pf.clear();
  pf.configurable = 1;
  EXPECT_EQ("C", flagLetters(SparseEntryFlags::fromPropertyFlags(pf)));
  EXPECT_EQ(pf, makeFlags("C").toPropertyFlags());
  pf.clear();
  pf.accessor = 1;
  EXPECT_EQ("A", flagLetters(SparseEntryFlags::fromPropertyFlags(pf)));
  EXPECT_EQ(pf, makeFlags("A").toPropertyFlags());

  // A flag without a counterpart is dropped.
  pf.indexed = 1;
  EXPECT_EQ("A", flagLetters(SparseEntryFlags::fromPropertyFlags(pf)));
}

/// A new storage is empty and has the requested capacity.
TEST_F(SparseArrayStorageTest, Create) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  for (uint32_t capacity : {0u, 1u, 7u, 1000u}) {
    createStorage(runtime, capacity, lv.st);
    EXPECT_EQ(0u, lv.st->size());
    EXPECT_EQ(0u, lv.st->numElements());
    EXPECT_EQ(capacity, lv.st->capacity());
    EXPECT_FALSE(lv.st->find(0).hasValue());
    EXPECT_TRUE(lv.st->sortedKeys(false).empty());
  }
}

/// Fill a storage. The elements stay in the order in which they were added.
TEST_F(SparseArrayStorageTest, Insert) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 5, lv.st);

  insertNumber(runtime, lv.st, 10, "EWC", 1);
  insertNumber(runtime, lv.st, 30, "E", 3);
  EXPECT_EQ((std::vector<uint32_t>{10, 30}), lv.st->sortedKeys(false));
  insertNumber(runtime, lv.st, 0, "W", 0.5);
  EXPECT_EQ((std::vector<uint32_t>{0, 10, 30}), lv.st->sortedKeys(false));
  // The largest array index.
  insertNumber(runtime, lv.st, 0xFFFFFFFE, "WC", 4);
  insertNumber(runtime, lv.st, 20, "CA", 2);
  EXPECT_EQ(
      (std::vector<Entry>{
          {10, "EWC", 1},
          {30, "E", 3},
          {0, "W", 0.5},
          {0xFFFFFFFE, "WC", 4},
          {20, "CA", 2}}),
      contents(runtime, *lv.st));
  EXPECT_EQ(5u, lv.st->size());
  EXPECT_EQ(5u, lv.st->capacity());
  EXPECT_EQ(
      (std::vector<uint32_t>{0, 10, 20, 30, 0xFFFFFFFE}),
      lv.st->sortedKeys(false));
  EXPECT_EQ((std::vector<uint32_t>{10, 30}), lv.st->sortedKeys(true));
}

/// Look up every key of a full storage and keys that it does not have, for
/// every capacity up to 24. A search for a missing key only ends at a free slot
/// of the hash table, and the smallest tables have only one or two.
TEST_F(SparseArrayStorageTest, FindInFullStorage) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (uint32_t capacity = 0; capacity <= 24; ++capacity) {
    SCOPED_TRACE(capacity);
    createStorage(runtime, capacity, lv.st);
    // Descending, so that no key is where it would be without holes.
    for (uint32_t pos = 0; pos < capacity; ++pos)
      insertUndefined(runtime, lv.st, 3 * (capacity - pos));
    for (uint32_t key = 0; key <= 3 * capacity + 100; ++key) {
      auto found = lv.st->find(key);
      ASSERT_EQ(
          key % 3 == 0 && key != 0 && key <= 3 * capacity, found.hasValue())
          << key;
      if (found)
        EXPECT_EQ(capacity - key / 3, *found);
    }
  }
}

/// Deleting elements does not move the others, and a deleted element is not
/// found. Only the entries after the last element go away. The keys are
/// consecutive, so their positions follow from them.
TEST_F(SparseArrayStorageTest, Erase) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 5, lv.st);
  for (uint32_t key = 5; key < 10; ++key)
    insertNumber(runtime, lv.st, key, "EWC", key);

  std::vector<uint32_t> keys{5, 6, 7, 8, 9};
  // The middle, the first, the last, and what is left.
  uint32_t expectedSize = 5;
  for (uint32_t erased : {7, 5, 9, 6, 8}) {
    eraseKey(runtime, lv.st, erased);
    if (erased == 9)
      expectedSize = 4;
    if (erased == 8)
      expectedSize = 0;
    keys.erase(std::find(keys.begin(), keys.end(), erased));
    EXPECT_EQ(keys, lv.st->sortedKeys(false));
    EXPECT_EQ(keys.size(), contents(runtime, *lv.st).size());
    EXPECT_EQ(expectedSize, lv.st->size());
    for (uint32_t key = 4; key < 11; ++key) {
      SCOPED_TRACE(
          "key " + std::to_string(key) + " after " + std::to_string(erased));
      auto found = lv.st->find(key);
      ASSERT_EQ(
          std::find(keys.begin(), keys.end(), key) != keys.end(),
          found.hasValue());
      if (found)
        EXPECT_EQ(key - 5, *found);
    }
  }
}

/// The slot of the last entry in the hash table is free again when it is
/// deleted. So the storage takes any number of other elements in its place, and
/// a search still ends.
TEST_F(SparseArrayStorageTest, EraseLast) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (uint32_t capacity = 1; capacity <= 24; ++capacity) {
    for (uint32_t numConsecutive : {0u, 1u, capacity / 2, capacity}) {
      SCOPED_TRACE(
          std::to_string(capacity) + ", " + std::to_string(numConsecutive));
      createStorage(runtime, capacity, lv.st);
      std::vector<uint32_t> keys;
      uint32_t nextKey = 7;
      auto add = [&](uint32_t key) {
        insertUndefined(runtime, lv.st, key);
        keys.push_back(key);
      };
      for (uint32_t i = 0; i < numConsecutive; ++i)
        add(nextKey++);
      // Leave the storage with each number of entries, and fill it again.
      for (uint32_t left = capacity; left-- > 0;) {
        while (keys.size() < capacity)
          add(nextKey += 3);
        while (keys.size() > left) {
          eraseKey(runtime, lv.st, keys.back());
          keys.pop_back();
          ASSERT_EQ(keys.size(), lv.st->size());
        }
        for (uint32_t key = 0; key < nextKey + 10; ++key) {
          const auto it = std::find(keys.begin(), keys.end(), key);
          const auto pos = lv.st->find(key);
          ASSERT_EQ(it != keys.end(), pos.hasValue()) << key;
          if (pos)
            ASSERT_EQ(it - keys.begin(), *pos);
        }
      }
    }
  }
}

/// Deleted entries before the last element go away with it.
TEST_F(SparseArrayStorageTest, EraseDropsDeletedEntries) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 6, lv.st);
  // Two consecutive ones, one in order, and three in no order.
  for (uint32_t key : {10, 11, 30, 5, 20, 1})
    insertNumber(runtime, lv.st, key, "EWC", key);
  for (uint32_t key : {20, 11, 5, 30})
    eraseKey(runtime, lv.st, key);
  EXPECT_EQ(6u, lv.st->size());
  eraseKey(runtime, lv.st, 1);
  EXPECT_EQ(1u, lv.st->size());
  EXPECT_EQ((std::vector<Entry>{{10, "EWC", 10}}), contents(runtime, *lv.st));
  // 11 follows 10 again, and the others are in order now.
  for (uint32_t key : {11, 20, 30, 40, 50})
    insertNumber(runtime, lv.st, key, "E", key);
  EXPECT_EQ(6u, lv.st->size());
  EXPECT_EQ(
      (std::vector<uint32_t>{10, 11, 20, 30, 40, 50}),
      lv.st->sortedKeys(false));
  for (uint32_t key : {0, 1, 5, 9, 12, 31})
    EXPECT_FALSE(lv.st->find(key).hasValue()) << key;
}

/// When the last element goes away, so do all entries, and every slot of the
/// hash table is free again.
TEST_F(SparseArrayStorageTest, EraseAll) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // Many sets of keys, so that some have one in the last slot.
  for (uint32_t seed = 1; seed <= 50; ++seed) {
    SCOPED_TRACE(seed);
    constexpr uint32_t kSize = 10;
    createStorage(runtime, kSize, lv.st);
    std::vector<Entry> expected;
    for (uint32_t i = 0; i < kSize; ++i) {
      const uint32_t key = (kSize - i) * seed * 3;
      insertNumber(runtime, lv.st, key, "EWC", i);
      expected.insert(expected.begin(), Entry{key, "EWC", i});
    }
    // The last one goes last, so all entries are there until then.
    for (uint32_t pos = 0; pos < kSize; ++pos) {
      ASSERT_EQ(kSize, lv.st->size());
      lv.st->erase(pos, runtime.getHeap());
    }
    ASSERT_EQ(0u, lv.st->size());

    // The same keys get other positions.
    for (const auto &[key, flags, value] : expected) {
      ASSERT_FALSE(lv.st->find(key).hasValue());
      insertNumber(runtime, lv.st, key, "EWC", value);
    }
    EXPECT_EQ(expected, contents(runtime, *lv.st));
    for (uint32_t pos = 0; pos < kSize; ++pos)
      EXPECT_EQ(pos, *lv.st->find(std::get<0>(expected[pos])));
  }
}

/// Adding a deleted element again reuses its entry, also in a full storage. The
/// position of a consecutive one follows from its key, and the others are in
/// the hash table.
TEST_F(SparseArrayStorageTest, InsertErasedKey) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (const std::vector<uint32_t> &keys :
       std::vector<std::vector<uint32_t>>{{10, 11, 12}, {30, 20, 10}}) {
    SCOPED_TRACE(keys[0]);
    createStorage(runtime, 3, lv.st);
    insertNumber(runtime, lv.st, keys[0], "E", 1);
    insertNumber(runtime, lv.st, keys[1], "W", 2);
    insertNumber(runtime, lv.st, keys[2], "C", 3);

    // The last one, whose entry goes away, and another.
    for (uint32_t pos : {2, 1}) {
      const uint32_t key = lv.st->key(pos);
      lv.st->erase(pos, runtime.getHeap());
      EXPECT_FALSE(lv.st->find(key).hasValue());
      insertNumber(runtime, lv.st, key, "EWC", 4 + pos);
      auto found = lv.st->find(key);
      ASSERT_TRUE(found.hasValue());
      EXPECT_EQ(pos, *found);
      EXPECT_EQ(3u, lv.st->size());
    }
    EXPECT_EQ(
        (std::vector<Entry>{
            {keys[0], "E", 1}, {keys[1], "EWC", 5}, {keys[2], "EWC", 6}}),
        contents(runtime, *lv.st));
    std::vector<uint32_t> sorted = keys;
    std::sort(sorted.begin(), sorted.end());
    EXPECT_EQ(sorted, lv.st->sortedKeys(false));
  }
}

/// Change the value and the flags of an element between two others.
TEST_F(SparseArrayStorageTest, SetValueAndFlags) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 3, lv.st);
  insertNumber(runtime, lv.st, 10, "E", 1);
  insertNumber(runtime, lv.st, 20, "W", 2);
  insertNumber(runtime, lv.st, 30, "C", 3);

  auto shv = SmallHermesValue::encodeNumberValue(0.1, runtime);
  lv.st->setValue(1, shv, runtime.getHeap());
  EXPECT_EQ(
      (std::vector<Entry>{{10, "E", 1}, {20, "W", 0.1}, {30, "C", 3}}),
      contents(runtime, *lv.st));

  lv.st->setFlags(1, makeFlags("CA"));
  EXPECT_EQ(
      (std::vector<Entry>{{10, "E", 1}, {20, "CA", 0.1}, {30, "C", 3}}),
      contents(runtime, *lv.st));
}

/// Copy a storage into another one, which then takes more elements. A copy has
/// no deleted entries.
TEST_F(SparseArrayStorageTest, InitCopyOf) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> src;
    PinnedValue<SparseArrayStorage> dst;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 4, lv.src);
  createStorage(runtime, 4, lv.dst);

  // Copying an empty storage.
  lv.dst->initCopyOf(*lv.src, runtime.getHeap());
  EXPECT_EQ(0u, lv.dst->size());

  insertNumber(runtime, lv.src, 40, "", 4);
  insertNumber(runtime, lv.src, 10, "E", 1);
  insertNumber(runtime, lv.src, 20, "WA", 2);
  insertNumber(runtime, lv.src, 30, "C", 0.1);
  eraseKey(runtime, lv.src, 40);
  const std::vector<Entry> srcElements{
      {10, "E", 1}, {20, "WA", 2}, {30, "C", 0.1}};
  EXPECT_EQ(srcElements, contents(runtime, *lv.src));

  lv.dst->initCopyOf(*lv.src, runtime.getHeap());
  EXPECT_EQ(srcElements, contents(runtime, *lv.dst));
  EXPECT_EQ(3u, lv.dst->size());
  EXPECT_FALSE(lv.dst->find(40).hasValue());

  insertNumber(runtime, lv.dst, 15, "EWC", 5);
  EXPECT_EQ(
      (std::vector<Entry>{
          {10, "E", 1}, {20, "WA", 2}, {30, "C", 0.1}, {15, "EWC", 5}}),
      contents(runtime, *lv.dst));
  EXPECT_EQ((std::vector<uint32_t>{10, 15, 20, 30}), lv.dst->sortedKeys(false));
  EXPECT_EQ(srcElements, contents(runtime, *lv.src));
}

/// Random changes and lookups in an array give the same as in a std::map. The
/// keys are chosen from a small set, so that most of them have been added and
/// deleted before.
TEST_F(SparseArrayStorageTest, RandomChanges) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  std::mt19937 gen{42};
  auto random = [&gen](uint32_t end) { return gen() % end; };

  // The distance between two keys. Some are powers of two, and one makes a
  // multiplicative hash put the keys next to each other.
  for (uint32_t stride : {1u, 3u, 1u << 16, 1u << 25, 75025u}) {
    // The part of the changes that are deletions, in percent.
    for (uint32_t deletions : {10u, 50u, 90u}) {
      SCOPED_TRACE(
          "stride " + std::to_string(stride) + ", deletions " +
          std::to_string(deletions));
      createSparseArray(runtime, 0, lv.array);
      std::map<uint32_t, Entry> expected;
      const auto isConfigurable = [](const Entry &entry) {
        return std::get<1>(entry) != "E";
      };
      for (uint32_t step = 0; step < 1000; ++step) {
        // At first, add elements in order.
        const uint32_t key = (step < 60 ? 20 + step : random(100)) * stride;
        if (step >= 60 && random(8) == 0) {
          // Delete the elements from some key on.
          uint32_t end = 100 * stride;
          if (random(2))
            end = expected.empty() ? 1 : expected.rbegin()->first + 1;
          const uint32_t newLength =
              random(2) ? random(end) : end - 1 - random(std::min(end, 4u));
          const bool sealed = random(8) == 0;
          uint32_t expectedLength = newLength;
          while (!expected.empty() && expected.rbegin()->first >= newLength) {
            if (sealed || !isConfigurable(expected.rbegin()->second)) {
              expectedLength = expected.rbegin()->first + 1;
              break;
            }
            expected.erase(expected.rbegin()->first);
          }
          lv.st = lv.array->getSparseStorageUnsafe(runtime);
          MutableHandle<SparseArrayStorage> st{lv.st};
          ASSERT_EQ(
              expectedLength,
              SparseArrayStorage::truncate(
                  st, runtime, lv.array, newLength, end, sealed));
          ASSERT_EQ(*st, lv.array->getSparseStorageUnsafe(runtime));
          ASSERT_TRUE(
              st->capacity() <= 16 || st->numElements() > st->capacity() / 8);
        } else if (random(100) < deletions && step >= 60) {
          const auto it = expected.find(key);
          const bool canDelete =
              it == expected.end() || isConfigurable(it->second);
          EXPECT_EQ(
              canDelete, JSObject::deleteOwnIndexed(lv.array, runtime, key));
          if (canDelete)
            expected.erase(key);
        } else {
          const std::string flags = random(50) == 0 ? "E"
              : random(2)                           ? "EC"
                                                    : "WC";
          lv.value = HermesValue::encodeTrustedNumberValue(step);
          ASSERT_RETURNED(
              ArrayImpl::putOwnIndexedEntry(
                  lv.array,
                  runtime,
                  key,
                  makeFlags(flags).toPropertyFlags(),
                  lv.value));
          expected[key] = Entry{key, flags, step};
        }

        const auto *st = lv.array->getSparseStorageUnsafe(runtime);
        ASSERT_EQ(expected.size(), st->numElements());
        ASSERT_TRUE(st->size() == 0 || !st->isDeleted(st->size() - 1));
        std::vector<uint32_t> keys;
        std::vector<uint32_t> enumerable;
        for (const auto &element : expected) {
          keys.push_back(element.first);
          if (std::get<1>(element.second)[0] == 'E')
            enumerable.push_back(element.first);
        }
        ASSERT_EQ(keys, st->sortedKeys(false));
        ASSERT_EQ(enumerable, st->sortedKeys(true));
        for (uint32_t i = 0; i < 128; ++i) {
          const uint32_t other = i * stride;
          const auto it = expected.find(other);
          const auto pos = st->find(other);
          ASSERT_EQ(it != expected.end(), pos.hasValue()) << other;
          if (pos) {
            const Entry actual{
                st->key(*pos),
                flagLetters(st->flags(*pos)),
                numberOf(runtime, st->value(*pos))};
            ASSERT_EQ(it->second, actual);
          }
        }
      }
    }
  }
}

/// Capacities whose cell size does not fit in 32 bits.
TEST_F(SparseArrayStorageTest, CreateAboveMaxCapacityThrows) {
  expectCreateThrowsRangeError(runtime, SparseArrayStorage::maxCapacity() + 1);
  expectCreateThrowsRangeError(runtime, std::numeric_limits<uint32_t>::max());
}

/// A cell that the GC cannot place.
TEST_F(SparseArrayStorageFixedHeapTest, CreateWithoutRoomThrows) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // One storage of 20MB fits in the heap, and two do not.
  constexpr uint32_t kCapacity = capacityForSize(20 << 20);
  createStorage(runtime, kCapacity, lv.st);
  EXPECT_EQ(kCapacity, lv.st->capacity());
  expectCreateThrowsRangeError(runtime, kCapacity);
}

/// reserve() replaces a full storage, and puts the new cell into the array and
/// the handle.
TEST_F(SparseArrayStorageTest, Reserve) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<SparseArrayStorage> old;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparseArray(runtime, 0, lv.array);
  lv.st = lv.array->getSparseStorageUnsafe(runtime);
  MutableHandle<SparseArrayStorage> st{lv.st};

  // Call reserve(), and expect that it replaces the storage if \p replaces, and
  // that the elements stay as they are.
  auto reserve = [&](uint32_t key, bool replaces) {
    lv.old = *st;
    ASSERT_EQ(
        ExecutionStatus::RETURNED,
        SparseArrayStorage::reserve(st, runtime, lv.array, key));
    EXPECT_EQ(replaces, *st != *lv.old);
    EXPECT_EQ(*st, lv.array->getSparseStorageUnsafe(runtime));
    EXPECT_EQ(contents(runtime, *lv.old), contents(runtime, *st));
    // The new one has no deleted entries.
    if (replaces)
      EXPECT_EQ(st->numElements(), st->size());
  };

  // Without deleted entries, the capacity doubles.
  uint32_t expectedCapacity = 0;
  for (uint32_t i = 0; i < 16; ++i) {
    SCOPED_TRACE(i);
    const bool full = i == expectedCapacity;
    if (full)
      expectedCapacity = i == 0 ? 4 : 2 * i;
    reserve(i * 3, full);
    EXPECT_EQ(expectedCapacity, st->capacity());
    insertNumber(runtime, st, i * 3, "EC", i);
  }
  ASSERT_EQ(16u, st->size());

  // Adding a deleted element again needs no new entry.
  eraseKey(runtime, st, 0);
  reserve(0, false);
  // With half of the 16 entries deleted, the capacity stays the same.
  for (uint32_t i = 1; i < 8; ++i)
    eraseKey(runtime, st, i * 3);
  reserve(1, true);
  EXPECT_EQ(16u, st->capacity());
  EXPECT_EQ(8u, st->size());
  // The element that was at the position 8.
  auto pos = st->find(24);
  ASSERT_TRUE(pos.hasValue());
  EXPECT_EQ(0u, *pos);

  // With more of them deleted, it shrinks.
  for (uint32_t i = 0; i < 8; ++i)
    insertNumber(runtime, st, 100 + i, "E", i);
  for (uint32_t i = 8; i < 16; ++i)
    eraseKey(runtime, st, i * 3);
  for (uint32_t i = 0; i < 5; ++i)
    eraseKey(runtime, st, 100 + i);
  reserve(1, true);
  EXPECT_EQ(6u, st->capacity());
  EXPECT_EQ((std::vector<uint32_t>{105, 106, 107}), lv.st->sortedKeys(false));

  // And to the smallest capacity, if almost nothing is left.
  for (uint32_t i = 0; i < 3; ++i)
    insertNumber(runtime, st, 200 + i, "E", i);
  for (uint32_t key : {105, 106, 107, 200, 201})
    eraseKey(runtime, st, key);
  reserve(105, false);
  reserve(1, true);
  EXPECT_EQ(4u, st->capacity());
  EXPECT_EQ(1u, st->size());
  EXPECT_FALSE(st->find(105).hasValue());
}

/// truncate() deletes the elements in and out of order. If it deletes enough of
/// the ascending ones, it adds those that follow them again, in order, so that
/// no deleted entries are left.
TEST_F(SparseArrayStorageTest, TruncateOutOfOrder) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createSparseArray(runtime, 11, lv.array);
  lv.st = lv.array->getSparseStorageUnsafe(runtime);
  MutableHandle<SparseArrayStorage> st{lv.st};
  // Seven ascending ones, and four that follow them.
  for (uint32_t key : {10, 11, 12, 20, 30, 40, 50, 5, 25, 3, 60})
    insertNumber(runtime, st, key, "EWC", key);

  // This deletes three of the ascending ones, which is not enough.
  EXPECT_EQ(
      22u,
      SparseArrayStorage::truncate(st, runtime, lv.array, 22, 1000, false));
  EXPECT_EQ(
      (std::vector<Entry>{
          {10, "EWC", 10},
          {11, "EWC", 11},
          {12, "EWC", 12},
          {20, "EWC", 20},
          {5, "EWC", 5},
          {3, "EWC", 3}}),
      contents(runtime, *st));
  EXPECT_EQ(10u, st->size());

  EXPECT_EQ(
      15u,
      SparseArrayStorage::truncate(st, runtime, lv.array, 15, 1000, false));
  EXPECT_EQ(
      (std::vector<Entry>{
          {10, "EWC", 10},
          {11, "EWC", 11},
          {12, "EWC", 12},
          {3, "EWC", 3},
          {5, "EWC", 5}}),
      contents(runtime, *st));
  EXPECT_EQ(5u, st->size());
  EXPECT_EQ(11u, st->capacity());
  // Any number of other elements fits in the place of those.
  for (uint32_t i = 0; i < 100; ++i) {
    insertNumber(runtime, st, 1000 * i + 100, "EWC", i);
    EXPECT_EQ(
        15u,
        SparseArrayStorage::truncate(
            st, runtime, lv.array, 15, 1000 * i + 101, false));
    ASSERT_EQ(5u, st->size());
  }
  EXPECT_EQ(
      (std::vector<uint32_t>{3, 5, 10, 11, 12}), lv.st->sortedKeys(false));
}

/// Elements that were added in descending order cost truncate() time for each
/// of them, until it sorts them. Then the time does not depend on them any
/// more. Looking up a few indices costs less, so it sorts later.
TEST_F(SparseArrayStorageTest, TruncateSorts) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr uint32_t kSize = 50;
  uint32_t prevCalls = 1;
  // Cut off one element again and again. A small number of indices is looked
  // up, and a larger one makes truncate() go over the entries.
  for (uint32_t gap : {1000u, 10u}) {
    SCOPED_TRACE(gap);
    createSparseArray(runtime, kSize + 1, lv.array);
    lv.st = lv.array->getSparseStorageUnsafe(runtime);
    MutableHandle<SparseArrayStorage> st{lv.st};
    std::vector<Entry> expected;
    for (uint32_t i = 0; i < kSize; ++i) {
      insertObject(runtime, st, 2 * (kSize - i), "EC", i + 0.5);
      expected.insert(expected.begin(), Entry{2 * (kSize - i), "EC", i + 0.5});
    }
    const uint32_t length = 2 * kSize + 1;
    uint32_t calls = 0;
    constexpr uint32_t kMaxCalls = 1000;
    for (; calls < kMaxCalls && st->key(0) != 2; ++calls) {
      ASSERT_EQ(2 * kSize, st->key(0));
      insertNumber(runtime, st, length + gap - 1, "EC", calls);
      ASSERT_EQ(
          length,
          SparseArrayStorage::truncate(
              st, runtime, lv.array, length, length + gap, false));
      ASSERT_EQ(kSize, st->size());
    }
    // Not in the first call, which should not pay for it.
    EXPECT_GT(calls, prevCalls);
    EXPECT_LT(calls, kMaxCalls);
    prevCalls = calls;
    EXPECT_EQ(expected, contents(runtime, *st));
    for (const Entry &entry : expected)
      EXPECT_TRUE(st->find(std::get<0>(entry)).hasValue());

    // The next element in no order does not make it sort again at once.
    insertNumber(runtime, st, 1, "EC", 1);
    SparseArrayStorage::truncate(
        st, runtime, lv.array, length, length + gap, false);
    EXPECT_EQ(2u, st->key(0));
    EXPECT_EQ(1u, st->key(kSize));
  }
}

/// truncate() replaces a storage that has few elements left with a smaller one.
TEST_F(SparseArrayStorageTest, TruncateShrinks) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  struct {
    uint32_t capacity, newLength, expectedCapacity;
  } cases[] = {
      {16, 0, 16},
      {17, 0, 4},
      {17, 2, 4},
      {17, 3, 17},
      {800, 101, 800},
      {800, 100, 200},
      {800, 1, 4},
  };
  for (const auto &c : cases) {
    SCOPED_TRACE(
        std::to_string(c.capacity) + " to " + std::to_string(c.newLength));
    createSparseArray(runtime, c.capacity, lv.array);
    lv.st = lv.array->getSparseStorageUnsafe(runtime);
    MutableHandle<SparseArrayStorage> st{lv.st};
    for (uint32_t key = 0; key < c.capacity; ++key)
      insertObject(runtime, st, key, key == 0 ? "E" : "EWC", key + 0.5);
    // The first element is not configurable.
    EXPECT_EQ(
        std::max(c.newLength, 1u),
        SparseArrayStorage::truncate(
            st, runtime, lv.array, c.newLength, c.capacity, false));
    EXPECT_EQ(c.expectedCapacity, st->capacity());
    EXPECT_EQ(*st, lv.array->getSparseStorageUnsafe(runtime));
    std::vector<Entry> expected;
    for (uint32_t key = 0; key < std::max(c.newLength, 1u); ++key)
      expected.emplace_back(key, key == 0 ? "E" : "EWC", key + 0.5);
    EXPECT_EQ(expected, contents(runtime, *st));
    EXPECT_EQ(expected.size(), st->size());
  }
}

/// If the GC has no room for the smaller storage, the old one stays, without
/// the deleted elements.
TEST_F(SparseArrayStorageFixedHeapTest, TruncateWithoutRoom) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<SparseArrayStorage> other;
    PinnedValue<SparseArrayStorage> old;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // The smaller one would have a quarter of the size.
  constexpr uint32_t kCapacity = capacityForSize(20 << 20);
  createSparseArray(runtime, kCapacity, lv.array);
  lv.st = lv.array->getSparseStorageUnsafe(runtime);
  lv.old = *lv.st;
  MutableHandle<SparseArrayStorage> st{lv.st};
  for (uint32_t key = 0; key < kCapacity; ++key)
    insertUndefined(runtime, st, key);
  // MallocGC has room for another 10MB, and then not for the smaller storage.
  // Hades has no room for either of them.
  auto otherRes =
      SparseArrayStorage::create(runtime, capacityForSize(10 << 20));
  if (otherRes == ExecutionStatus::EXCEPTION)
    runtime.clearThrownValue();
  else
    lv.other = std::move(*otherRes);

  const uint32_t newLength = kCapacity / 8;
  EXPECT_EQ(
      newLength,
      SparseArrayStorage::truncate(
          st, runtime, lv.array, newLength, kCapacity, false));
  EXPECT_TRUE(runtime.getThrownValue().isEmpty());
  EXPECT_EQ(*lv.old, *st);
  EXPECT_EQ(*lv.old, lv.array->getSparseStorageUnsafe(runtime));
  EXPECT_EQ(newLength, st->numElements());
  EXPECT_EQ(newLength, st->size());
  // There is room for one that is much smaller.
  EXPECT_EQ(
      1000u,
      SparseArrayStorage::truncate(
          st, runtime, lv.array, 1000, newLength, false));
  EXPECT_NE(*lv.old, *st);
  EXPECT_EQ(2000u, st->capacity());
  EXPECT_EQ(1000u, st->size());
}

/// A growth that the GC has no room for leaves the array as it was.
TEST_F(SparseArrayStorageFixedHeapTest, GrowWithoutRoomThrows) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<> key;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // A storage of at most 14MB fits in the heap, and another one with twice the
  // capacity does not.
  constexpr uint32_t kCapacity = capacityForSize(14 << 20);
  createSparseArray(runtime, kCapacity, lv.array);
  lv.st = lv.array->getSparseStorageUnsafe(runtime);
  for (uint32_t pos = 0; pos < kCapacity; ++pos)
    insertUndefined(runtime, lv.st, pos);

  lv.value = Runtime::getUndefinedValue();
  expectRangeError(
      runtime,
      ArrayImpl::putOwnIndexedEntry(
          lv.array,
          runtime,
          kCapacity,
          makeFlags("E").toPropertyFlags(),
          lv.value));
  EXPECT_EQ(*lv.st, lv.array->getSparseStorageUnsafe(runtime));
  EXPECT_EQ(kCapacity, lv.st->size());
  EXPECT_FALSE(JSObject::haveOwnIndexed(lv.array, runtime, kCapacity));
  // Changing an element needs no room.
  EXPECT_EQ(
      ExecutionStatus::RETURNED,
      ArrayImpl::putOwnIndexedEntry(
          lv.array, runtime, 5, makeFlags("E").toPropertyFlags(), lv.value));
  EXPECT_EQ("E", flagLetters(lv.st->flags(5)));
  // Neither does adding a deleted element again, by definition or assignment.
  lv.st->erase(7, runtime.getHeap());
  EXPECT_EQ(
      ExecutionStatus::RETURNED,
      ArrayImpl::putOwnIndexedEntry(
          lv.array, runtime, 7, makeFlags("W").toPropertyFlags(), lv.value));
  EXPECT_EQ("W", flagLetters(lv.st->flags(7)));
  lv.st->erase(8, runtime.getHeap());
  EXPECT_CALLRESULT_BOOL_RAW(
      TRUE, JSObject::setOwnIndexed(lv.array, runtime, 8, lv.value));
  EXPECT_EQ("EWC", flagLetters(lv.st->flags(8)));
  // The same at or above the length.
  EXPECT_TRUE(*JSArray::setLengthProperty(lv.array, runtime, kCapacity));
  EXPECT_TRUE(*JSArray::setLengthProperty(lv.array, runtime, kCapacity - 1));
  lv.key = HermesValue::encodeTrustedNumberValue(kCapacity - 1);
  EXPECT_CALLRESULT_BOOL_RAW(
      TRUE, JSObject::putComputed_RJS(lv.array, runtime, lv.key, lv.value));
  EXPECT_EQ(kCapacity, JSArray::getLength(*lv.array, runtime));
  EXPECT_EQ(*lv.st, lv.array->getSparseStorageUnsafe(runtime));
  EXPECT_EQ(kCapacity, lv.st->numElements());
}

/// A conversion that the GC has no room for leaves the array dense.
TEST_F(SparseArrayStorageFixedHeapTest, ConvertWithoutRoomThrows) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<HiddenClass> clazz;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // As in CreateWithoutRoomThrows.
  constexpr uint32_t kCapacity = capacityForSize(20 << 20);
  createStorage(runtime, kCapacity, lv.st);
  auto arrayRes = JSArray::create(runtime, 1, 1);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);
  lv.value = HermesValue::encodeTrustedNumberValue(5);
  ASSERT_RETURNED(JSArray::setElementAt(lv.array, runtime, 0, lv.value));
  lv.clazz = lv.array->getClass(runtime);

  expectRangeError(
      runtime, ArrayImpl::convertToSparse(lv.array, runtime, kCapacity));
  EXPECT_FALSE(lv.array->isSparse(runtime));
  EXPECT_EQ(*lv.clazz, lv.array->getClass(runtime));
  EXPECT_EQ(1u, lv.array->getElemCount());
  EXPECT_EQ(5, lv.array->at(runtime, 0).getNumber(runtime));
}

/// Add elements at or above the length of an array with a full storage, which
/// the GC has no room to grow. Each test has an array of its own, so that it
/// does not see what another way to add an element has changed.
class ArrayFailedAppendTest : public SparseArrayStorageFixedHeapTest {
 protected:
  /// The size in bytes that the storage is created with. Hades rounds it up to
  /// a segment of 12MB, which the storage fills. Growing it asks for 24MB. The
  /// empty heap of 32MB has room for that, but not next to the storage and the
  /// young generation, which takes 4MB. (MallocGC does not round, so there the
  /// two are 11MB and 22MB.)
  static constexpr uint32_t kStorageSize = 11 << 20;

  /// \return the value that the element \p index has. The elements are
  /// booleans, because Handle-SAN boxes every number, and those would not fit
  /// in the heap. The multiplier makes the pattern irregular, so that it shows
  /// if elements have moved.
  static bool elementAt(uint32_t index) {
    return (index * 0x9E3779B9u) >> 31;
  }

  /// A way to add an element.
  enum class Op {
    /// Assign to it.
    Assign,
    /// Define it with the attributes that an assignment gives it.
    Define,
    /// Define it with only the enumerable attribute.
    DefineEnumerable,
  };

  /// Give the dense array \p array, whose storage has room for them, the first
  /// \p count elements that elementAt() says.
  void fillDense(Handle<ArrayImpl> array, uint32_t count) {
    ASSERT_RETURNED(ArrayImpl::setStorageEndIndex(array, runtime, count));
    for (uint32_t i = 0; i < count; ++i) {
      ArrayImpl::unsafeSetExistingElementAt(
          *array, runtime, i, SmallHermesValue::encodeBoolValue(elementAt(i)));
    }
  }

  /// Write to \p out a dense array with the elements that elementAt() says and
  /// a full storage.
  /// \return its length, which is the capacity of the storage.
  uint32_t createFullDense(MutableHandle<JSArray> out) {
    constexpr uint32_t kCreated =
        ArrayImpl::StorageType::capacityForAllocationSize(kStorageSize);
    auto arrayRes = JSArray::create(runtime, kCreated, kCreated);
    EXPECT_FALSE(isException(arrayRes));
    out.set(arrayRes->get());
    const uint32_t capacity = out->getIndexedStorageUnsafe(runtime)->capacity();
    fillDense(out, capacity);
    EXPECT_TRUE(*JSArray::setLengthProperty(out, runtime, capacity));
    return capacity;
  }

  /// The same for a sparse array. The attributes of its elements are the
  /// default ones.
  uint32_t createFullSparse(MutableHandle<JSArray> out) {
    struct : public Locals {
      PinnedValue<SparseArrayStorage> st;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    constexpr uint32_t kCapacity = capacityForSize(kStorageSize);
    createSparseArray(runtime, kCapacity, out);
    EXPECT_TRUE(*JSArray::setLengthProperty(out, runtime, kCapacity));
    lv.st = out->getSparseStorageUnsafe(runtime);
    for (uint32_t i = 0; i < kCapacity; ++i) {
      lv.st->insertWithinCapacity(
          i,
          SparseEntryFlags::defaults(),
          SmallHermesValue::encodeBoolValue(elementAt(i)),
          runtime.getHeap());
    }
    return kCapacity;
  }

  /// \return the storage of \p array, whatever its representation is.
  HermesValue storageOf(Handle<ArrayImpl> array) {
    GCCell *storage = array->isSparse(runtime)
        ? static_cast<GCCell *>(array->getSparseStorageUnsafe(runtime))
        : array->getIndexedStorageUnsafe(runtime);
    return HermesValue::encodeObjectValue(storage);
  }

  /// Expect that \p array has the representation that \p sparse says, the
  /// storage \p storage, and \p count elements, which are as fillDense() or
  /// createFullSparse() made them.
  void expectUnchanged(
      Handle<ArrayImpl> array,
      bool sparse,
      Handle<> storage,
      uint32_t count) {
    ASSERT_EQ(sparse, array->isSparse(runtime));
    EXPECT_EQ(storage->getPointer(), storageOf(array).getPointer());
    EXPECT_EQ(sparse, array->getClass(runtime)->isSparseIndexed());
    EXPECT_FALSE(array->getClass(runtime)->getHasIndexLikeProperties());
    const auto *st = sparse ? array->getSparseStorageUnsafe(runtime) : nullptr;
    ASSERT_EQ(count, sparse ? st->numElements() : array->getEndIndex());
    const auto defaults = PropertyFlags::defaultNewNamedPropertyFlags();
    for (uint32_t i = 0; i < count; ++i) {
      if (sparse) {
        ASSERT_EQ(i, st->key(i));
        ASSERT_EQ(defaults, st->flags(i).toPropertyFlags()) << i;
      }
      SmallHermesValue elem = sparse ? st->value(i) : array->at(runtime, i);
      ASSERT_TRUE(elem.isBool()) << i;
      ASSERT_EQ(elementAt(i), elem.getBool()) << i;
    }
  }

  /// Add the element \p index to \p array with \p op.
  CallResult<bool> add(Handle<ArrayImpl> array, uint32_t index, Op op) {
    struct : public Locals {
      PinnedValue<> key;
      PinnedValue<> value;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    lv.value = HermesValue::encodeTrustedNumberValue(5);
    if (op == Op::Assign)
      return JSObject::putComputed_RJS(array, runtime, lv.key, lv.value);
    auto dpFlags = DefinePropertyFlags::getDefaultNewPropertyFlags();
    if (op == Op::DefineEnumerable) {
      dpFlags.writable = 0;
      dpFlags.configurable = 0;
    }
    return JSObject::defineOwnComputedPrimitive(
        array, runtime, lv.key, dpFlags, lv.value);
  }

  /// Expect that the thrown value is the RangeError for a storage with
  /// \p capacity elements, and clear it. This tells which allocation failed.
  void expectAllocationError(uint32_t capacity) {
    EXPECT_EQ(
        *runtime.RangeErrorPrototype,
        vmcast<JSObject>(runtime.getThrownValue())->getParent(runtime));
    EXPECT_EQ(
        "Requested an array size that fails to allocate: "
        "Requested elements = " +
            std::to_string(capacity),
        takeThrownMessage(runtime));
  }

  /// Expect that \p op cannot add an element at the length of a full array or
  /// above it, because the GC has no room for a storage with twice the
  /// capacity, and that this changes nothing.
  void expectAddThrows(bool sparse, Op op) {
    struct : public Locals {
      PinnedValue<JSArray> array;
      PinnedValue<> storage;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    const uint32_t length =
        sparse ? createFullSparse(lv.array) : createFullDense(lv.array);
    lv.storage = storageOf(lv.array);
    // The last index is the largest that a dense storage grows to take.
    for (uint32_t index : {length, length + 1000, length + (1 << 20)}) {
      SCOPED_TRACE(index);
      ASSERT_EQ(
          ExecutionStatus::EXCEPTION, add(lv.array, index, op).getStatus());
      expectAllocationError(2 * length);
      ASSERT_EQ(length, JSArray::getLength(*lv.array, runtime));
      expectUnchanged(lv.array, sparse, lv.storage, length);
      EXPECT_FALSE(JSObject::haveOwnIndexed(lv.array, runtime, index));
    }
  }
};

/// Assign to a dense array.
TEST_F(ArrayFailedAppendTest, DenseAssign) {
  expectAddThrows(/* sparse */ false, Op::Assign);
}

/// Define an element of a dense array. One with other attributes would not need
/// a larger storage.
TEST_F(ArrayFailedAppendTest, DenseDefine) {
  expectAddThrows(/* sparse */ false, Op::Define);
}

/// Assign to a sparse array.
TEST_F(ArrayFailedAppendTest, SparseAssign) {
  expectAddThrows(/* sparse */ true, Op::Assign);
}

/// Define an element of a sparse array.
TEST_F(ArrayFailedAppendTest, SparseDefine) {
  expectAddThrows(/* sparse */ true, Op::Define);
}

/// Define an element of a sparse array with other than the default attributes.
TEST_F(ArrayFailedAppendTest, SparseDefineEnumerable) {
  expectAddThrows(/* sparse */ true, Op::DefineEnumerable);
}

/// Store an element that makes a large dense array sparse. The heap has room
/// for the sparse storage that this needs, but not next to the dense one.
class ArrayFailedConversionTest : public ArrayFailedAppendTest {
 protected:
  /// The number of elements of the array. The sparse storage takes 23MB, or
  /// 20MB in HV32 builds, and the dense one 9.7MB or 5.4MB. Together they do
  /// not fit in the heap of 32MB: Hades rounds them up to 24MB, 12MB and 8MB,
  /// and needs another 4MB for the young generation. (MallocGC does not round,
  /// but it does not support HV32.)
  static constexpr uint32_t kCount = capacityForSize(23 << 20) - 1;

  /// An index that is too far away from the elements for a dense array.
  static constexpr uint32_t kFar = kCount + (1 << 20) + 1;

  /// Write to \p out a dense array with kCount elements and that length.
  void createDense(MutableHandle<JSArray> out) {
    auto arrayRes = JSArray::create(runtime, kCount, kCount);
    ASSERT_FALSE(isException(arrayRes));
    out.set(arrayRes->get());
    fillDense(out, kCount);
  }

  /// Expect that \p op cannot store the element \p index of \p array, which has
  /// kCount elements, because there is no room for the sparse storage, and that
  /// this changes nothing.
  void expectStoreThrows(Handle<ArrayImpl> array, uint32_t index, Op op) {
    struct : public Locals {
      PinnedValue<HiddenClass> clazz;
      PinnedValue<> storage;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.clazz = array->getClass(runtime);
    lv.storage = storageOf(array);
    ASSERT_EQ(ExecutionStatus::EXCEPTION, add(array, index, op).getStatus());
    expectAllocationError(kCount + 1);
    EXPECT_EQ(*lv.clazz, array->getClass(runtime));
    expectUnchanged(array, /* sparse */ false, lv.storage, kCount);
    EXPECT_EQ(index < kCount, JSObject::haveOwnIndexed(array, runtime, index));
  }
};

/// Assign to an element above the length that is too far away.
TEST_F(ArrayFailedConversionTest, FarAssign) {
  struct : public Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  expectStoreThrows(lv.array, kFar, Op::Assign);
  EXPECT_EQ(kCount, JSArray::getLength(*lv.array, runtime));

  // The sparse storage itself is not too large for the heap.
  lv.array = nullptr;
  runtime.collect("test");
  EXPECT_FALSE(isException(SparseArrayStorage::create(runtime, kCount + 1)));
}

/// The same below the length.
TEST_F(ArrayFailedConversionTest, FarAssignBelowLength) {
  struct : public Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  EXPECT_TRUE(*JSArray::setLengthProperty(lv.array, runtime, kFar + 10));
  expectStoreThrows(lv.array, kFar, Op::Assign);
  EXPECT_EQ(kFar + 10, JSArray::getLength(*lv.array, runtime));
}

/// The same for an Arguments object.
TEST_F(ArrayFailedConversionTest, FarAssignArguments) {
  struct : public Locals {
    PinnedValue<Arguments> args;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  auto argsRes = Arguments::create(
      runtime,
      kCount,
      Runtime::makeNullHandle<Callable>(),
      /* strictMode */ true);
  ASSERT_FALSE(isException(argsRes));
  lv.args = std::move(*argsRes);
  fillDense(lv.args, kCount);
  expectStoreThrows(lv.args, kFar, Op::Assign);
  EXPECT_CALLRESULT_DOUBLE(
      kCount,
      JSObject::getNamed_RJS(
          lv.args, runtime, Predefined::getSymbolID(Predefined::length)));
}

/// Define an element with other than the default attributes, at the length.
TEST_F(ArrayFailedConversionTest, DefineEnumerable) {
  struct : public Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  expectStoreThrows(lv.array, kCount, Op::DefineEnumerable);
  EXPECT_EQ(kCount, JSArray::getLength(*lv.array, runtime));
}

/// The same below the length.
TEST_F(ArrayFailedConversionTest, DefineEnumerableBelowLength) {
  struct : public Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  EXPECT_TRUE(*JSArray::setLengthProperty(lv.array, runtime, kCount + 10));
  expectStoreThrows(lv.array, kCount + 5, Op::DefineEnumerable);
  EXPECT_EQ(kCount + 10, JSArray::getLength(*lv.array, runtime));
}

/// Change the value and the attributes of an element that exists.
TEST_F(ArrayFailedConversionTest, RedefineEnumerable) {
  struct : public Locals {
    PinnedValue<JSArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createDense(lv.array);
  expectStoreThrows(lv.array, 7, Op::DefineEnumerable);
  EXPECT_EQ(kCount, JSArray::getLength(*lv.array, runtime));
}

/// Objects that only the storage refers to survive collections after each kind
/// of change, and those that it does not refer to any more do not.
TEST_F(SparseArrayStorageTest, ObjectsSurviveCollection) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<SparseArrayStorage> copy;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 5, lv.st);

  insertObject(runtime, lv.st, 10, "E", 1);
  insertObject(runtime, lv.st, 30, "W", 3);
  insertObject(runtime, lv.st, 20, "C", 2);
  insertObject(runtime, lv.st, 5, "EWC", 0.5);
  runtime.collect("test");
  EXPECT_EQ(
      (std::vector<Entry>{
          {10, "E", 1}, {30, "W", 3}, {20, "C", 2}, {5, "EWC", 0.5}}),
      contents(runtime, *lv.st));

  // A deleted entry does not keep its value alive.
  WeakRef<JSObject> erased{
      runtime,
      runtime.getHeap(),
      vmcast<JSObject>(lv.st->value(1).getObject(runtime))};
  runtime.collect("test");
  EXPECT_TRUE(erased.isValid());
  eraseKey(runtime, lv.st, 30);
  runtime.collect("test");
  EXPECT_FALSE(erased.isValid());
  erased.releaseSlot();
  EXPECT_EQ(
      (std::vector<Entry>{{10, "E", 1}, {20, "C", 2}, {5, "EWC", 0.5}}),
      contents(runtime, *lv.st));

  // Into the deleted entry, and into the last free one.
  insertObject(runtime, lv.st, 30, "EW", 4);
  insertObject(runtime, lv.st, 8, "EC", 5);
  runtime.collect("test");
  EXPECT_EQ(
      (std::vector<Entry>{
          {10, "E", 1},
          {30, "EW", 4},
          {20, "C", 2},
          {5, "EWC", 0.5},
          {8, "EC", 5}}),
      contents(runtime, *lv.st));

  eraseKey(runtime, lv.st, 10);
  createStorage(runtime, 8, lv.copy);
  lv.copy->initCopyOf(*lv.st, runtime.getHeap());
  lv.st = nullptr;
  runtime.collect("test");
  EXPECT_EQ(
      (std::vector<Entry>{
          {30, "EW", 4}, {20, "C", 2}, {5, "EWC", 0.5}, {8, "EC", 5}}),
      contents(runtime, *lv.copy));
}

/// The same with an allocation after each change, which moves the heap in the
/// Handle-SAN builds.
TEST_F(SparseArrayStorageMovingHeapTest, ObjectsSurviveAllocation) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<SparseArrayStorage> copy;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 3, lv.st);

  // Allocate, then expect the elements of \p st to be \p expected.
  auto expectAfterAlloc = [this](
                              Handle<SparseArrayStorage> st,
                              const std::vector<Entry> &expected) {
    (void)JSObject::create(runtime);
    EXPECT_EQ(expected, contents(runtime, *st));
  };

  insertObject(runtime, lv.st, 10, "E", 1);
  expectAfterAlloc(lv.st, {{10, "E", 1}});
  insertObject(runtime, lv.st, 30, "W", 3);
  expectAfterAlloc(lv.st, {{10, "E", 1}, {30, "W", 3}});
  insertObject(runtime, lv.st, 20, "C", 2);
  expectAfterAlloc(lv.st, {{10, "E", 1}, {30, "W", 3}, {20, "C", 2}});

  eraseKey(runtime, lv.st, 30);
  expectAfterAlloc(lv.st, {{10, "E", 1}, {20, "C", 2}});
  insertObject(runtime, lv.st, 30, "EW", 4);
  expectAfterAlloc(lv.st, {{10, "E", 1}, {30, "EW", 4}, {20, "C", 2}});

  PseudoHandle<JSNumber> obj = JSNumber::create(runtime, 6);
  lv.st->setValue(
      0,
      SmallHermesValue::encodeObjectValue(obj.get(), runtime),
      runtime.getHeap());
  expectAfterAlloc(lv.st, {{10, "E", 6}, {30, "EW", 4}, {20, "C", 2}});

  createStorage(runtime, 8, lv.copy);
  lv.copy->initCopyOf(*lv.st, runtime.getHeap());
  expectAfterAlloc(lv.copy, {{10, "E", 6}, {30, "EW", 4}, {20, "C", 2}});
  // Boxed in HV32 builds.
  insertNumber(runtime, lv.copy, 6, "E", 0.1);
  expectAfterAlloc(
      lv.copy, {{10, "E", 6}, {30, "EW", 4}, {20, "C", 2}, {6, "E", 0.1}});
}

/// Convert a dense array to sparse. The allocation of the new class comes after
/// the one of the new storage.
TEST_F(SparseArrayStorageMovingHeapTest, ConvertToSparse) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSNumber> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  auto arrayRes = JSArray::create(runtime, 4, 4);
  ASSERT_FALSE(isException(arrayRes));
  lv.array = std::move(*arrayRes);
  for (uint32_t index : {0, 1, 3}) {
    lv.value = JSNumber::create(runtime, index + 10);
    ASSERT_RETURNED(JSArray::setElementAt(lv.array, runtime, index, lv.value));
  }
  lv.value = nullptr;

  ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 1));
  (void)JSObject::create(runtime);
  EXPECT_EQ(
      (std::vector<Entry>{{0, "EWC", 10}, {1, "EWC", 11}, {3, "EWC", 13}}),
      contents(runtime, lv.array->getSparseStorageUnsafe(runtime)));
}

/// Add an element, whose value is boxed in HV32 builds, to a full storage. The
/// growth is one allocation and the encoding of the value is another. A deleted
/// entry makes the positions of the elements change when the storage grows.
TEST_F(SparseArrayStorageMovingHeapTest, GrowThenBoxValue) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<SparseArrayStorage> st;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (bool assign : {false, true}) {
    SCOPED_TRACE(assign ? "setOwnIndexed" : "putOwnIndexedEntry");
    createSparseArray(runtime, 4, lv.array);
    lv.st = lv.array->getSparseStorageUnsafe(runtime);
    for (uint32_t i = 0; i < 4; ++i)
      insertObject(runtime, lv.st, i * 10, "EWC", i);
    eraseKey(runtime, lv.st, 0);
    // Only the array refers to the storage, and only the storage to the values.
    lv.st = nullptr;

    lv.value = HermesValue::encodeTrustedNumberValue(0.1);
    if (assign) {
      EXPECT_CALLRESULT_BOOL_RAW(
          TRUE, JSObject::setOwnIndexed(lv.array, runtime, 15, lv.value));
    } else {
      ASSERT_RETURNED(
          ArrayImpl::putOwnIndexedEntry(
              lv.array,
              runtime,
              15,
              PropertyFlags::defaultNewNamedPropertyFlags(),
              lv.value));
    }
    (void)JSObject::create(runtime);
    EXPECT_EQ(
        (std::vector<Entry>{
            {10, "EWC", 1}, {20, "EWC", 2}, {30, "EWC", 3}, {15, "EWC", 0.1}}),
        contents(runtime, lv.array->getSparseStorageUnsafe(runtime)));
  }
}

/// Change the value of an element to one that is boxed in HV32 builds, while
/// the storage is young, so that the allocation of the box moves the storage.
TEST_F(SparseArrayStorageMovingHeapTest, BoxValueOfExistingElement) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // This makes the class of the sparse arrays, so that the storage is the only
  // allocation of the conversions below.
  createSparseArray(runtime, 0, lv.array);
  // Write to \p lv.array a dense array with two elements.
  auto createDense = [&] {
    auto arrayRes = JSArray::create(runtime, 2, 2);
    ASSERT_FALSE(isException(arrayRes));
    lv.array = std::move(*arrayRes);
    for (uint32_t index : {0, 1}) {
      lv.value = JSNumber::create(runtime, index + 10).getHermesValue();
      ASSERT_RETURNED(
          JSArray::setElementAt(lv.array, runtime, index, lv.value));
    }
  };

  enum class Way { Define, SetOwnIndexed, Assign };
  for (Way way : {Way::Define, Way::SetOwnIndexed, Way::Assign}) {
    SCOPED_TRACE((int)way);
    createDense();
    lv.key = HermesValue::encodeTrustedNumberValue(1);
    lv.value = HermesValue::encodeTrustedNumberValue(0.1);
    if (way == Way::Define) {
      ASSERT_RETURNED(
          ArrayImpl::putOwnIndexedEntry(
              lv.array,
              runtime,
              1,
              makeFlags("E").toPropertyFlags(),
              lv.value));
    } else {
      ASSERT_RETURNED(ArrayImpl::convertToSparse(lv.array, runtime, 0));
      EXPECT_CALLRESULT_BOOL_RAW(
          TRUE,
          way == Way::Assign
              ? JSObject::putComputed_RJS(lv.array, runtime, lv.key, lv.value)
              : JSObject::setOwnIndexed(lv.array, runtime, 1, lv.value));
    }
    (void)JSObject::create(runtime);
    EXPECT_EQ(
        (std::vector<Entry>{
            {0, "EWC", 10}, {1, way == Way::Define ? "E" : "EWC", 0.1}}),
        contents(runtime, lv.array->getSparseStorageUnsafe(runtime)));
  }

  // The same assignment to an element of a dense array. The box moves the array
  // and its storage.
  createDense();
  lv.key = HermesValue::encodeTrustedNumberValue(1);
  lv.value = HermesValue::encodeTrustedNumberValue(0.1);
  EXPECT_CALLRESULT_BOOL_RAW(
      TRUE, JSObject::putComputed_RJS(lv.array, runtime, lv.key, lv.value));
  (void)JSObject::create(runtime);
  EXPECT_EQ(10, numberOf(runtime, lv.array->at(runtime, 0)));
  EXPECT_EQ(0.1, numberOf(runtime, lv.array->at(runtime, 1)));
}

/// Assign to an element at the length, where both the new length and the value
/// are boxed in HV32 builds. Each box is an allocation, which moves the storage
/// if it has just been allocated, the young objects in it and the other box.
TEST_F(SparseArrayStorageMovingHeapTest, AppendBoxesLengthAndValue) {
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<> key;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr uint32_t kIndex = 1 << 20;

  // Assign to the element \p index.
  auto put = [&](uint32_t index, HermesValue value) {
    lv.value = value;
    lv.key = HermesValue::encodeTrustedNumberValue(index);
    EXPECT_CALLRESULT_BOOL_RAW(
        TRUE, JSObject::putComputed_RJS(lv.array, runtime, lv.key, lv.value));
    lv.value = HermesValue::encodeUndefinedValue();
  };

  for (bool sparse : {false, true}) {
    // The number of elements below the new one.
    for (uint32_t count : {0u, 1u, 4u}) {
      SCOPED_TRACE(
          std::string(sparse ? "sparse, " : "dense, ") + std::to_string(count));
      auto arrayRes = JSArray::create(runtime, 0, 0);
      ASSERT_FALSE(isException(arrayRes));
      lv.array = std::move(*arrayRes);
      // Only the array refers to these objects.
      for (uint32_t i = 0; i < count; ++i) {
        put(kIndex - count + i,
            JSNumber::create(runtime, i + 10).getHermesValue());
      }
      // The storage of a dense array begins at the first element and has room
      // for four. A sparse one has to grow in the same cases.
      const bool full = count != 1;
      if (sparse) {
        ASSERT_RETURNED(
            ArrayImpl::convertToSparse(lv.array, runtime, full ? 0 : 1));
      } else {
        const auto *storage = lv.array->getIndexedStorageNullable(runtime);
        ASSERT_EQ(full, count == (storage ? storage->capacity() : 0));
      }

      put(kIndex, HermesValue::encodeTrustedNumberValue(0.1));
      (void)JSObject::create(runtime);
      EXPECT_EQ(sparse, lv.array->isSparse(runtime));
      EXPECT_EQ(kIndex + 1, JSArray::getLength(*lv.array, runtime));
      EXPECT_EQ(
          0.1, lv.array->getOwnDataElement(runtime, kIndex).getNumber(runtime));
      for (uint32_t i = 0; i < count; ++i) {
        EXPECT_EQ(
            i + 10,
            numberOf(
                runtime,
                lv.array->getOwnDataElement(runtime, kIndex - count + i)));
      }
    }
  }
}

/// Stores of young objects into a storage in the old generation. A young
/// collection finds them only through the cards that the write barriers dirty.
class SparseArrayStorageOldTest : public RuntimeTestFixture {
 protected:
  /// The number of entries that initOldStorage() inserts. Their values take
  /// several 512-byte cards, so that no other store dirties the card that a
  /// test is about.
  static constexpr uint32_t kSize = 3 * (512 / sizeof(SmallHermesValue) + 2);
  /// The key of the first of them.
  static constexpr uint32_t kFirstKey = 1000;

  /// Write a storage with kSize entries with undefined values to \p out, and
  /// move it to the old generation with no dirty cards. The entry in the middle
  /// is deleted if \p eraseMiddle.
  void initOldStorage(
      MutableHandle<SparseArrayStorage> out,
      bool eraseMiddle = false) {
    createStorage(runtime, 2 * kSize, out);
    for (uint32_t pos = 0; pos < kSize; ++pos)
      insertUndefined(runtime, out, kFirstKey + pos);
    if (eraseMiddle)
      out->erase(kSize / 2, runtime.getHeap());
    runtime.collect("test");
  }

  /// Collect, then expect \p st to have \p key at \p pos, with a JSNumber that
  /// holds \p value.
  void expectObjectAfterCollection(
      Handle<SparseArrayStorage> st,
      uint32_t pos,
      uint32_t key,
      double value) {
    runtime.collect("test");
    EXPECT_EQ(key, st->key(pos));
    EXPECT_EQ(value, numberOf(runtime, st->value(pos)));
  }
};

/// Add an element.
TEST_F(SparseArrayStorageOldTest, Insert) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  initOldStorage(lv.st);
  insertObject(runtime, lv.st, 10, "EWC", 1);
  expectObjectAfterCollection(lv.st, kSize, 10, 1);
}

/// Add a deleted element again.
TEST_F(SparseArrayStorageOldTest, InsertErasedKey) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  initOldStorage(lv.st, /* eraseMiddle */ true);
  insertObject(runtime, lv.st, kFirstKey + kSize / 2, "EWC", 2);
  EXPECT_EQ(kSize, lv.st->size());
  expectObjectAfterCollection(lv.st, kSize / 2, kFirstKey + kSize / 2, 2);
}

/// Change the value of an element.
TEST_F(SparseArrayStorageOldTest, SetValue) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  initOldStorage(lv.st);
  PseudoHandle<JSNumber> obj = JSNumber::create(runtime, 3);
  lv.st->setValue(
      kSize / 2,
      SmallHermesValue::encodeObjectValue(obj.get(), runtime),
      runtime.getHeap());
  expectObjectAfterCollection(lv.st, kSize / 2, kFirstKey + kSize / 2, 3);
}

/// Copy young objects into an empty storage in the old generation.
TEST_F(SparseArrayStorageOldTest, InitCopyOf) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> src;
    PinnedValue<SparseArrayStorage> dst;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  createStorage(runtime, 4, lv.dst);
  runtime.collect("test");

  createStorage(runtime, 2, lv.src);
  insertObject(runtime, lv.src, 10, "E", 1);
  insertObject(runtime, lv.src, 20, "W", 2);
  lv.dst->initCopyOf(*lv.src, runtime.getHeap());
  runtime.collect("test");
  EXPECT_EQ(
      (std::vector<Entry>{{10, "E", 1}, {20, "W", 2}}),
      contents(runtime, *lv.dst));
}

/// A storage larger than a normal heap segment, with young objects at both
/// ends of the values.
TEST_F(SparseArrayStorageBigHeapTest, LargeStorage) {
  struct : public Locals {
    PinnedValue<SparseArrayStorage> st;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  // The values alone need more than 4MB in HV32 builds and 8MB in HV64 builds.
  constexpr uint32_t kSize = (1 << 20) + 1000;
  createStorage(runtime, kSize, lv.st);
  EXPECT_EQ(kSize, lv.st->capacity());

  insertObject(runtime, lv.st, 0, "E", 1);
  for (uint32_t pos = 1; pos < kSize - 1; ++pos)
    insertUndefined(runtime, lv.st, pos * 2);
  insertObject(runtime, lv.st, 0xFFFFFFFE, "W", 2);
  runtime.collect("test");

  EXPECT_EQ(kSize, lv.st->size());
  EXPECT_EQ(1, numberOf(runtime, lv.st->value(0)));
  EXPECT_EQ(2, numberOf(runtime, lv.st->value(kSize - 1)));
  EXPECT_EQ("W", flagLetters(lv.st->flags(kSize - 1)));
  EXPECT_EQ(kSize - 1, *lv.st->find(0xFFFFFFFE));
  EXPECT_EQ(12345u, *lv.st->find(24690));
  EXPECT_FALSE(lv.st->find(24691).hasValue());

  // A young object in the entry of an element that was deleted.
  eraseKey(runtime, lv.st, 24690);
  runtime.collect("test");
  insertObject(runtime, lv.st, 24690, "C", 3);
  runtime.collect("test");
  EXPECT_EQ(12345u, *lv.st->find(24690));
  EXPECT_EQ(3, numberOf(runtime, lv.st->value(12345)));
}

/// The growth of a storage across a maximum cell size.
class SparseArrayStorageGrowLargeTest : public SparseArrayStorageBigHeapTest {
 protected:
  /// Grow the storage of an array from the largest one that needs at most
  /// \p cellSize bytes, with young objects at both ends of the values. The size
  /// of its cell, which the GC may round up, must become larger than \p limit.
  void growFrom(uint32_t cellSize, uint32_t limit) {
    struct : public Locals {
      PinnedValue<JSArray> array;
      PinnedValue<SparseArrayStorage> st;
      PinnedValue<JSNumber> value;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    const uint32_t capacity = capacityForSize(cellSize);
    createSparseArray(runtime, capacity, lv.array);
    lv.st = lv.array->getSparseStorageUnsafe(runtime);
    EXPECT_GE(limit, lv.st->getAllocatedSizeSlow());
    for (uint32_t pos = 0; pos < capacity; ++pos)
      insertUndefined(runtime, lv.st, pos * 2);
    // The new storage has no entry for this one, so the others move.
    lv.st->erase(0, runtime.getHeap());
    for (uint32_t pos : {1u, capacity - 1}) {
      PseudoHandle<JSNumber> obj = JSNumber::create(runtime, pos);
      lv.st->setValue(
          pos,
          SmallHermesValue::encodeObjectValue(obj.get(), runtime),
          runtime.getHeap());
    }
    lv.st = nullptr;

    lv.value = JSNumber::create(runtime, 0.5);
    ASSERT_RETURNED(
        ArrayImpl::putOwnIndexedEntry(
            lv.array,
            runtime,
            0xFFFFFFFE,
            makeFlags("W").toPropertyFlags(),
            lv.value));
    lv.value = nullptr;
    runtime.collect("test");

    auto *st = lv.array->getSparseStorageUnsafe(runtime);
    EXPECT_LT(limit, st->getAllocatedSizeSlow());
    EXPECT_EQ(capacity, st->size());
    EXPECT_EQ(2 * (capacity - 1), st->capacity());
    EXPECT_FALSE(st->find(0).hasValue());
    EXPECT_EQ(1, numberOf(runtime, st->value(0)));
    EXPECT_EQ(capacity - 1, numberOf(runtime, st->value(capacity - 2)));
    EXPECT_EQ(0.5, numberOf(runtime, st->value(capacity - 1)));
    EXPECT_EQ("W", flagLetters(st->flags(capacity - 1)));
    EXPECT_EQ(12344u, *st->find(24690));
  }
};

/// From a cell in a normal heap segment to one with its own segment.
TEST_F(SparseArrayStorageGrowLargeTest, FromNormalSegment) {
  growFrom(FixedSizeHeapSegment::maxSize(), FixedSizeHeapSegment::maxSize());
}

// A header with 32 bits for the size holds every size. Only 64-bit platforms
// without compressed pointers have it.
#if SH_KINDANDSIZE_NUM_SIZE_BITS < 32
/// From a cell whose header holds its size to one whose header does not.
TEST_F(SparseArrayStorageGrowLargeTest, FromInlineSize) {
  constexpr uint32_t kMaxInlineSize = GCCell::maxNormalSize();
  // The GC rounds the size of a large cell up to a multiple of the segment
  // size.
  growFrom(
      kMaxInlineSize - FixedSizeHeapSegment::storageSize(), kMaxInlineSize);
}
#endif // SH_KINDANDSIZE_NUM_SIZE_BITS < 32

} // namespace
