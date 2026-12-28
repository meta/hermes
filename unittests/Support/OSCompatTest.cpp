/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/OSCompat.h"

#include "gtest/gtest.h"

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstring>

namespace {

using namespace hermes;
TEST(OSCompatTest, PeakRSS) {
  const auto beginPeakRSS = oscompat::peak_rss();
  if (!beginPeakRSS) {
    // On platforms where the RSS can't be determined, skip the rest of this
    // test.
    return;
  }
  const auto pageSize = oscompat::page_size();
  {
    // Do some allocation work to raise the peak RSS.
    std::vector<std::unique_ptr<int[]>> memories;
    for (int i = 0; i < 100; i++) {
      memories.emplace_back(new int[10 * pageSize]);
    }
    // Let the memory get freed so it doesn't count towards current memory, but
    // it does affect the peak memory.
  }
  // If the OS is exact, it should be strictly greater than, but sometimes it
  // isn't tracked with fine granularity.
  EXPECT_GE(oscompat::peak_rss(), beginPeakRSS);
}

TEST(OSCompatTest, CurrentRSS) {
  const auto beginRSS = oscompat::current_rss();
  if (!beginRSS) {
    // On platforms where the RSS can't be determined, skip the rest of this
    // test.
    return;
  }
  const auto pageSize = oscompat::page_size();
  // Do some allocation work to raise the peak RSS.
  std::vector<std::unique_ptr<int[]>> memories;
  for (int i = 0; i < 100; i++) {
    memories.emplace_back(new int[10 * pageSize]);
  }
  // If the OS is exact, it should be strictly greater than, but sometimes it
  // isn't tracked with fine granularity.
  EXPECT_GE(oscompat::current_rss(), beginRSS);
}

static constexpr size_t StorageSize = 4 * 1024 * 1024;

// This operation causes segmentation fault on qemu user mode.
#ifndef QEMU_MODE
TEST(OSCompatTest, VmCommitNull) {
  // Committing a nullptr should not succeed on any platform
  auto result = oscompat::vm_commit(nullptr, StorageSize);
  EXPECT_FALSE(result);
}
#endif

TEST(OSCompatTest, VmDoubleCommit) {
  // Double committing the same memory should succeed on every platform
  auto result = oscompat::vm_reserve_aligned(StorageSize, StorageSize);
  EXPECT_TRUE(oscompat::vm_commit(*result, StorageSize));
  EXPECT_TRUE(oscompat::vm_commit(*result, StorageSize));
}

// TODO: T142209580
//
// These tests, which expect different results per platform, are documenting the
// fact that right now, Windows and Posix differ in semantics when it comes
// sending non-reserved addresses into vm_commit. Posix treats the address as a
// hint and will perform a commit; Windows will reject the request.
//
// Moreover, Posix internally uses MAP_FIXED flags, which will stomp existing
// commits of that address if they exist, which seems to open it up to race
// conditions? If possible, we may wish to explore the use of
// MAP_FIXED_NOREPLACE rather than MAP_FIXED.
#ifdef _MSC_VER
TEST(OSCompatTest, VmCommitAfterRelease) {
  auto result = oscompat::vm_reserve_aligned(StorageSize, StorageSize);
  oscompat::vm_release_aligned(*result, StorageSize);
  EXPECT_FALSE(oscompat::vm_commit(*result, StorageSize));
}
#endif

#ifdef __linux__
TEST(OSCompatTest, VmCommitAfterRelease) {
  // Committing reserved-then-released memory should not succeed on any platform
  auto result = oscompat::vm_reserve_aligned(StorageSize, StorageSize);
  oscompat::vm_release_aligned(*result, StorageSize);
  EXPECT_TRUE(oscompat::vm_commit(*result, StorageSize));
}
#endif

#ifdef __linux__
TEST(OSCompatTest, Scheduling) {
  // At least one CPU should be set.
  std::vector<bool> mask = oscompat::sched_getaffinity();
  EXPECT_GE(mask.size(), 1u);
  unsigned count = 0;
  for (auto b : mask)
    if (b)
      ++count;
  EXPECT_GE(count, 1u);

  int cpu = oscompat::sched_getcpu();
  ASSERT_GE(cpu, 0);
  ASSERT_LE(cpu, (int)mask.size());
  EXPECT_TRUE(mask[cpu]);
}

TEST(OSCompatTest, GetProtections) {
  {
    static const char k = 'k';
    auto modes = oscompat::get_vm_protect_modes(&k, 1);
    ASSERT_EQ(modes.size(), 1);
    EXPECT_EQ(modes[0][0], 'r');
    EXPECT_EQ(modes[0][1], '-');
  }
  {
    char arr[1];
    auto modes = oscompat::get_vm_protect_modes(arr, 1);
    ASSERT_EQ(modes.size(), 1);
    EXPECT_EQ(modes[0][0], 'r');
    EXPECT_EQ(modes[0][1], 'w');
  }
  {
    auto modes = oscompat::get_vm_protect_modes(nullptr, 0);
    EXPECT_EQ(modes.size(), 0);
  }
}
#endif

TEST(OSCompatTest, FillRandomOSSource) {
  // Two fills of 32 bytes from the OS source differ; a false failure has
  // probability 2^-256.
  uint8_t a[32];
  uint8_t b[32];
  memset(a, 0, sizeof(a));
  memset(b, 0, sizeof(b));
  oscompat::fill_random(a, sizeof(a));
  oscompat::fill_random(b, sizeof(b));
  EXPECT_NE(0, memcmp(a, b, sizeof(a)));
}

/// Initial pattern of a PatternBuffer and its sentinels.
static constexpr uint8_t kPattern = 0xCC;
/// Largest region a PatternBuffer holds.
static constexpr size_t kMaxRegion = 64;

/// A buffer filled with kPattern, with a region at the unaligned offset 1
/// and sentinels before and after it.
class PatternBuffer {
 public:
  /// Create a buffer whose region has \p size bytes.
  explicit PatternBuffer(size_t size) : size_(size) {
    assert(size <= kMaxRegion && "region too large");
    memset(bytes_, kPattern, sizeof(bytes_));
  }
  /// \return the region to fill.
  uint8_t *region() {
    return bytes_ + 1;
  }
  /// \return true if the sentinels before and after the region are intact.
  bool sentinelsIntact() const {
    return bytes_[0] == kPattern && bytes_[size_ + 1] == kPattern &&
        bytes_[size_ + 2] == kPattern;
  }

 private:
  /// The region and its sentinels.
  alignas(16) uint8_t bytes_[kMaxRegion + 3];
  /// Size of the region.
  size_t size_;
};

/// Number of fills in expectEveryByteWritten().
static constexpr unsigned kCoverageFills = 8;

/// Call \p fill on the region of kCoverageFills fresh PatternBuffers of
/// \p size bytes. Expect the sentinels intact after every fill, and every
/// byte position in [\p from, \p size) to differ from kPattern after at
/// least one fill. A random byte equals kPattern in all fills with
/// probability 2^-64; over at most 64 positions a false failure has
/// probability below 2^-58.
template <typename Fill>
static void expectEveryByteWritten(size_t size, size_t from, Fill fill) {
  bool written[kMaxRegion] = {};
  for (unsigned f = 0; f < kCoverageFills; ++f) {
    PatternBuffer b(size);
    fill(b.region());
    EXPECT_TRUE(b.sentinelsIntact()) << "fill " << f;
    for (size_t i = from; i < size; ++i)
      written[i] |= b.region()[i] != kPattern;
  }
  for (size_t i = from; i < size; ++i)
    EXPECT_TRUE(written[i]) << "byte " << i << " never written";
}

TEST(OSCompatTest, FillRandomFallback) {
  // An odd size: 9 words of std::random_device output and a 1-byte tail.
  expectEveryByteWritten(37, 0, [](uint8_t *region) {
    oscompat::fill_random_fallback(region, 37);
  });
}

#ifndef NDEBUG
namespace fill_random_test {

/// What the test source does on each call.
enum class Mode {
  /// Return all requested bytes.
  Full,
  /// Return at most 3 bytes per call.
  Short3,
  /// Fail once with EINTR, then return all requested bytes.
  EintrOnce,
  /// Return 5 bytes, then fail with ENOSYS.
  EnosysAfter5,
  /// Return 5 bytes, then return 0.
  ZeroAfter5,
};

/// Current mode of the test source.
static Mode mode;
/// Position in the known sequence of the next byte the source returns.
static size_t seqPos;
/// Number of calls to the source.
static unsigned numCalls;

/// The byte at position \p i of the known sequence.
static uint8_t seqByte(size_t i) {
  return (uint8_t)(i * 37 + 11);
}

/// The test source: follows the getrandom contract and returns bytes of the
/// known sequence.
static ssize_t source(void *buf, size_t size) {
  ++numCalls;
  size_t n = size;
  switch (mode) {
    case Mode::Full:
      break;
    case Mode::Short3:
      n = std::min<size_t>(n, 3);
      break;
    case Mode::EintrOnce:
      if (numCalls == 1) {
        errno = EINTR;
        return -1;
      }
      break;
    case Mode::EnosysAfter5:
    case Mode::ZeroAfter5:
      if (seqPos >= 5) {
        if (mode == Mode::ZeroAfter5)
          return 0;
        errno = ENOSYS;
        return -1;
      }
      n = std::min<size_t>(n, 5 - seqPos);
      break;
  }
  for (size_t i = 0; i < n; ++i)
    static_cast<uint8_t *>(buf)[i] = seqByte(seqPos++);
  return (ssize_t)n;
}

/// Size of the filled region: odd, so no word-sized loop covers it exactly.
static constexpr size_t kSize = 37;
/// Size of the region in the fallback tests: the 5 bytes of the source and
/// 37 bytes (odd, so 9 words and a 1-byte tail) from the fallback.
static constexpr size_t kFallbackSize = 5 + 37;

/// Install the test source in \p m and reset its state.
static void start(Mode m) {
  mode = m;
  seqPos = 0;
  numCalls = 0;
  oscompat::set_test_random_source(source);
}

/// Fill a fresh buffer in mode \p m and check that the region is the known
/// sequence and the sentinels are intact.
static void checkSequenceFill(Mode m) {
  start(m);
  PatternBuffer b(kSize);
  oscompat::fill_random(b.region(), kSize);
  oscompat::set_test_random_source(nullptr);
  for (size_t i = 0; i < kSize; ++i)
    EXPECT_EQ(seqByte(i), b.region()[i]) << "byte " << i;
  EXPECT_TRUE(b.sentinelsIntact());
}

/// Fill fresh buffers in mode \p m, where the source stops after 5 bytes,
/// and check that the first 5 bytes are the sequence and the fallback wrote
/// every byte after them.
static void checkFallbackFill(Mode m) {
  expectEveryByteWritten(kFallbackSize, 5, [m](uint8_t *region) {
    start(m);
    errno = EDOM;
    oscompat::fill_random(region, kFallbackSize);
    // The source's ENOSYS does not leak out.
    int errnoAfter = errno;
    oscompat::set_test_random_source(nullptr);
    EXPECT_EQ(EDOM, errnoAfter);
    for (size_t i = 0; i < 5; ++i)
      EXPECT_EQ(seqByte(i), region[i]) << "byte " << i;
  });
}

} // namespace fill_random_test

TEST(OSCompatTest, FillRandomFullRead) {
  fill_random_test::checkSequenceFill(fill_random_test::Mode::Full);
}

TEST(OSCompatTest, FillRandomShortReads) {
  fill_random_test::checkSequenceFill(fill_random_test::Mode::Short3);
  // 37 bytes at 3 per call.
  EXPECT_EQ(13u, fill_random_test::numCalls);
}

TEST(OSCompatTest, FillRandomEintr) {
  fill_random_test::checkSequenceFill(fill_random_test::Mode::EintrOnce);
  EXPECT_EQ(2u, fill_random_test::numCalls);
}

TEST(OSCompatTest, FillRandomEnosysFallback) {
  fill_random_test::checkFallbackFill(fill_random_test::Mode::EnosysAfter5);
}

TEST(OSCompatTest, FillRandomZeroReadFallback) {
  fill_random_test::checkFallbackFill(fill_random_test::Mode::ZeroAfter5);
}

TEST(OSCompatTest, FillRandomEmpty) {
  using namespace fill_random_test;
  start(Mode::Full);
  PatternBuffer b(kSize);
  oscompat::fill_random(b.region(), 0);
  oscompat::set_test_random_source(nullptr);
  for (size_t i = 0; i < kSize; ++i)
    EXPECT_EQ(kPattern, b.region()[i]) << "byte " << i;
  EXPECT_TRUE(b.sentinelsIntact());
  EXPECT_EQ(0u, numCalls);
}
#endif // !NDEBUG

} // namespace
