/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/OSCompat.h"
#include "hermes/Support/SlowAssert.h"

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <random>

namespace hermes {
namespace oscompat {

std::pair<const void *, size_t> thread_stack_bounds(unsigned gap) {
  // Avoid calling into the platform-specific code if we can cache the result
  // on a per-thread basis.

  // The cached result of thread_stack_bounds().
  static thread_local std::pair<const void *, size_t> cachedBounds{nullptr, 0};

  std::pair<const void *, size_t> bounds = cachedBounds;

  if (LLVM_UNLIKELY(!bounds.first)) {
    cachedBounds = bounds = detail::thread_stack_bounds_impl();
  }

  // Check that the cached bounds don't change. This is useful for catching
  // potential bugs in thread_stack_bounds_impl.
  HERMES_SLOW_ASSERT(bounds == detail::thread_stack_bounds_impl());

  // Adjust for the gap here to allow caching with multiple gaps.
  auto [high, size] = bounds;
  return {high, gap < size ? size - gap : 0};
}

#ifndef NDEBUG
/// The source that replaces the OS source in fill_random(), or null.
static ssize_t (*testRandomSource)(void *, size_t) = nullptr;

void set_test_random_source(ssize_t (*read)(void *, size_t)) {
  testRandomSource = read;
}
#endif // !NDEBUG

void fill_random(void *buf, size_t size) {
  // A failed read (EAGAIN, ENOSYS) is handled here; do not leak its errno.
  int savedErrno = errno;
  auto *bytes = static_cast<uint8_t *>(buf);
  size_t done = 0;
  while (done < size) {
#ifndef NDEBUG
    ssize_t n = testRandomSource
        ? testRandomSource(bytes + done, size - done)
        : detail::random_read(bytes + done, size - done);
#else
    ssize_t n = detail::random_read(bytes + done, size - done);
#endif
    if (n > 0) {
      assert((size_t)n <= size - done && "random source overran the buffer");
      done += (size_t)n;
    } else if (n < 0 && errno == EINTR) {
      continue;
    } else {
      // An error (ENOSYS on a kernel without getrandom, or any other) or a
      // read of 0 bytes: the fallback fills the rest.
      break;
    }
  }
  if (done < size)
    fill_random_fallback(bytes + done, size - done);
  errno = savedErrno;
}

void fill_random_fallback(void *buf, size_t size) {
  if (!size)
    return;
  auto *bytes = static_cast<uint8_t *>(buf);
  std::random_device rd;
  while (size) {
    std::random_device::result_type v = rd();
    size_t n = std::min(size, sizeof(v));
    memcpy(bytes, &v, n);
    bytes += n;
    size -= n;
  }
}

} // namespace oscompat
} // namespace hermes
