/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JSLib/Sorting.h"

#include "hermes/Support/Compiler.h"
#include "hermes/VM/Callable.h"
#include "hermes/VM/Operations.h"
#include "hermes/VM/Runtime.h"
#include "hermes/VM/StringPrimitive.h"

#include <algorithm>
#include <cstring>

namespace hermes {
namespace vm {

namespace {

/// Non-virtual, non-templated stable Timsort over a private ArrayStorageSmall.
class TimSort {
  using GCHVType = GCHermesValueInLargeObjImpl<SmallHermesValue>;

  static constexpr uint32_t kMinMerge = 32;
  static constexpr uint32_t kMinGallop = 7;
  // With the corrected 2015 merge-stack invariant, post-collapse stack depth
  // for uint32_t counts (< 2^32) is <= 49 (+1 transient pending push); 85
  // matches CPython/V8 with margin.
  static constexpr uint32_t kMaxMergePending = 85;

  static constexpr uint8_t kAInTmp = 1 << 0;
  static constexpr uint8_t kBInTmp = 1 << 1;

  struct Run {
    uint32_t base;
    uint32_t len;
  };

#ifndef NDEBUG
  class MergeActiveScope {
    bool &flag_;

   public:
    explicit MergeActiveScope(bool &f) : flag_(f) {
      assert(!flag_ && "nested mergeActive");
      flag_ = true;
    }
    ~MergeActiveScope() {
      flag_ = false;
    }
  };
#endif

  Runtime &runtime_;
  Handle<ArrayStorageSmall> arr_;
  Handle<Callable> compareFn_;
  uint32_t count_;

  struct : Locals {
    PinnedValue<> aVal;
    PinnedValue<> bVal;
    PinnedValue<> callRes;
    /// Lazily allocated merge scratch, size <= count_ / 2.
    PinnedValue<ArrayStorageSmall> tmp;
    /// Lazily allocated default-sort primitive ToString cache, size == count_.
    /// Empty slots mark uncached primitives or objects.
    PinnedValue<ArrayStorageSmall> keys;
    /// Mirror of keys for elements in tmp during an active merge.
    PinnedValue<ArrayStorageSmall> tmpKeys;
  } lv_;
  LocalsRAII lraii_;

  Run runs_[kMaxMergePending];
  uint32_t runCount_{0};
  uint32_t minGallop_{kMinGallop};
#ifndef NDEBUG
  bool mergeActive_{false};
#endif

  static uint32_t computeMinRun(uint32_t n) {
    uint32_t r = 0;
    while (n >= kMinMerge) {
      r |= (n & 1);
      n >>= 1;
    }
    return n + r;
  }

  LLVM_ATTRIBUTE_NOINLINE
  static void copyRange(
      ArrayStorageSmall *dst,
      uint32_t dstIdx,
      ArrayStorageSmall *src,
      uint32_t srcIdx,
      uint32_t n,
      GC &gc) {
    auto *from = src->data() + srcIdx;
    auto *to = dst->data() + dstIdx;
#ifndef HERMES_SLOW_DEBUG
    // Young-gen destinations require no write barriers in HadesGC
    // (HadesGC.h:327-329), and MallocGC write barriers are no-ops
    // (MallocGC.h:285-294). Keep slow-debug builds on the barriered path so
    // pointer-validity assertions still run.
    if (LLVM_LIKELY(gc.inYoungGen(dst))) {
      std::memmove(
          reinterpret_cast<void *>(to),
          from,
          static_cast<size_t>(n) * sizeof(SmallHermesValue));
      return;
    }
#endif
    if (dst == src && dstIdx > srcIdx) {
      GCHVType::copy_backward(from, from + n, to + n, dst, gc);
    } else {
      GCHVType::copy(from, from + n, to, dst, gc);
    }
  }

  LLVM_ATTRIBUTE_NOINLINE
  void copyWithKeys(
      bool dstTmp,
      uint32_t dstIdx,
      bool srcTmp,
      uint32_t srcIdx,
      uint32_t n) {
    NoAllocScope noAlloc{runtime_};
    auto &gc = runtime_.getHeap();
    auto *dst = dstTmp ? lv_.tmp.get() : arr_.get();
    auto *src = srcTmp ? lv_.tmp.get() : arr_.get();
#ifndef HERMES_SLOW_DEBUG
    if (LLVM_LIKELY(n == 1 && gc.inYoungGen(dst))) {
      std::memmove(
          reinterpret_cast<void *>(dst->data() + dstIdx),
          src->data() + srcIdx,
          sizeof(SmallHermesValue));
      if (lv_.keys.get()) {
        auto *kDst = dstTmp ? lv_.tmpKeys.get() : lv_.keys.get();
        auto *kSrc = srcTmp ? lv_.tmpKeys.get() : lv_.keys.get();
        assert(kDst && kSrc && "tmpKeys must be allocated before merge");
        if (LLVM_LIKELY(gc.inYoungGen(kDst))) {
          std::memmove(
              reinterpret_cast<void *>(kDst->data() + dstIdx),
              kSrc->data() + srcIdx,
              sizeof(SmallHermesValue));
        } else {
          copyRange(kDst, dstIdx, kSrc, srcIdx, 1, gc);
        }
      }
      return;
    }
#endif
    copyRange(dst, dstIdx, src, srcIdx, n, gc);
    if (lv_.keys.get()) {
      auto *kDst = dstTmp ? lv_.tmpKeys.get() : lv_.keys.get();
      auto *kSrc = srcTmp ? lv_.tmpKeys.get() : lv_.keys.get();
      assert(kDst && kSrc && "tmpKeys must be allocated before merge");
      copyRange(kDst, dstIdx, kSrc, srcIdx, n, gc);
    }
  }

  void copyToTmp(uint32_t tmpDest, uint32_t arrSrc, uint32_t n) {
    copyWithKeys(true, tmpDest, false, arrSrc, n);
  }

  void copyFromTmp(uint32_t arrDest, uint32_t tmpSrc, uint32_t n) {
    copyWithKeys(false, arrDest, true, tmpSrc, n);
  }

  void moveInArr(uint32_t arrDest, uint32_t arrSrc, uint32_t n) {
    copyWithKeys(false, arrDest, false, arrSrc, n);
  }

  static void
  reverseStorage(ArrayStorageSmall *s, uint32_t lo, uint32_t hi, GC &gc) {
    if (lo >= hi)
      return;
    while (lo < hi - 1) {
      --hi;
      SmallHermesValue tmp = s->at(lo);
      s->set(lo, s->at(hi), gc);
      s->set(hi, tmp, gc);
      ++lo;
    }
  }

  LLVM_ATTRIBUTE_NOINLINE
  void reverse(uint32_t lo, uint32_t hi) {
    NoAllocScope noAlloc{runtime_};
    auto &gc = runtime_.getHeap();
    reverseStorage(arr_.get(), lo, hi, gc);
    if (lv_.keys.get())
      reverseStorage(lv_.keys.get(), lo, hi, gc);
  }

  LLVM_ATTRIBUTE_NOINLINE
  static void
  insertBackStorage(ArrayStorageSmall *s, uint32_t dest, uint32_t src, GC &gc) {
    assert(dest < src);
    SmallHermesValue val = s->at(src);
    copyRange(s, dest + 1, s, dest, src - dest, gc);
    s->set(dest, val, gc);
  }

  LLVM_ATTRIBUTE_NOINLINE
  void insertBack(uint32_t dest, uint32_t src) {
    NoAllocScope noAlloc{runtime_};
    auto &gc = runtime_.getHeap();
    insertBackStorage(arr_.get(), dest, src, gc);
    if (lv_.keys.get())
      insertBackStorage(lv_.keys.get(), dest, src, gc);
  }

  LLVM_ATTRIBUTE_NOINLINE
  ExecutionStatus createStorage(
      uint32_t size,
      PinnedValue<ArrayStorageSmall> &out) {
    auto res = ArrayStorageSmall::create(runtime_, size, size);
    if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    out.castAndSetHermesValue<ArrayStorageSmall>(*res);
    return ExecutionStatus::RETURNED;
  }

  /// Ensure merge scratch holds at least \p needed elements, and synchronize
  /// lv_.tmpKeys with lv_.keys.
  LLVM_ATTRIBUTE_NOINLINE
  ExecutionStatus ensureTmp(uint32_t needed) {
    uint32_t oldSize = lv_.tmp.get() ? lv_.tmp->size() : 0;
    if (needed <= oldSize) {
      if (lv_.keys.get() && !lv_.tmpKeys.get())
        return createStorage(oldSize, lv_.tmpKeys);
      return ExecutionStatus::RETURNED;
    }

    uint32_t maxTmp = count_ / 2;
    assert(needed <= maxTmp && "merge scratch never exceeds count/2");
    uint32_t doubled = (oldSize <= maxTmp / 2) ? (oldSize * 2) : maxTmp;
    uint32_t newSize =
        oldSize ? std::min(maxTmp, std::max(needed, doubled)) : needed;

    struct : Locals {
      PinnedValue<ArrayStorageSmall> newTmp;
      PinnedValue<ArrayStorageSmall> newTmpKeys;
    } stage;
    LocalsRAII stageRaii{runtime_, &stage};

    if (LLVM_UNLIKELY(
            createStorage(newSize, stage.newTmp) == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    if (lv_.keys.get() &&
        LLVM_UNLIKELY(
            createStorage(newSize, stage.newTmpKeys) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;

    lv_.tmp = stage.newTmp.get();
    lv_.tmpKeys = stage.newTmpKeys.get();
    return ExecutionStatus::RETURNED;
  }

  /// \return ToString of \p value at (\p idx, \p inTmp) if it is \p value
  /// itself or cached, and nullptr otherwise.
  StringPrimitive *
  knownString(uint32_t idx, bool inTmp, SmallHermesValue value) {
    if (value.isString())
      return value.getString(runtime_);
    auto *cache = inTmp ? lv_.tmpKeys.get() : lv_.keys.get();
    if (!cache)
      return nullptr;
    SmallHermesValue key = cache->at(idx);
    return key.isEmpty() ? nullptr : key.getString(runtime_);
  }

  /// Replace \p value at (\p idx, \p inTmp) with its ToString, caching only
  /// non-string primitives.
  LLVM_ATTRIBUTE_NOINLINE
  ExecutionStatus
  convertToString(uint32_t idx, bool inTmp, PinnedValue<> &value) {
    bool isPrimitive = !value->isObject();
    auto strRes = toString_RJS(runtime_, value);
    if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    value = strRes->getHermesValue();
    if (!isPrimitive)
      return ExecutionStatus::RETURNED;
    if (!lv_.keys.get()) {
      assert(!mergeActive_ && "keys cannot be created mid-merge");
      if (LLVM_UNLIKELY(
              createStorage(count_, lv_.keys) == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
    }
    auto *cache = inTmp ? lv_.tmpKeys.get() : lv_.keys.get();
    assert(cache && "tmpKeys must be allocated when tmp is active");
    cache->set(
        idx,
        SmallHermesValue::encodeStringValue(value->getString(), runtime_),
        runtime_.getHeap());
    return ExecutionStatus::RETURNED;
  }

  /// Compare element a against element b, preserving (a, b) evaluation order.
  CallResult<int> compare(uint32_t a, uint32_t b, uint8_t tmpMask = 0) {
    const bool aTmp = (tmpMask & kAInTmp) != 0;
    const bool bTmp = (tmpMask & kBInTmp) != 0;
    {
      NoAllocScope noAlloc{runtime_};
      SmallHermesValue aSmall = (aTmp ? lv_.tmp.get() : arr_.get())->at(a);
      SmallHermesValue bSmall = (bTmp ? lv_.tmp.get() : arr_.get())->at(b);
      assert(
          !aSmall.isEmpty() && !aSmall.isUndefined() &&
          "TimSort input must not contain holes or undefined");
      assert(
          !bSmall.isEmpty() && !bSmall.isUndefined() &&
          "TimSort input must not contain holes or undefined");
      if (compareFn_) {
        lv_.aVal = aSmall.unboxToHV(runtime_);
        lv_.bVal = bSmall.unboxToHV(runtime_);
      } else {
        StringPrimitive *aStr = knownString(a, aTmp, aSmall);
        StringPrimitive *bStr = knownString(b, bTmp, bSmall);
        if (aStr && bStr)
          return aStr->compare(bStr);
        lv_.aVal = aStr ? HermesValue::encodeStringValue(aStr)
                        : aSmall.unboxToHV(runtime_);
        lv_.bVal = bStr ? HermesValue::encodeStringValue(bStr)
                        : bSmall.unboxToHV(runtime_);
      }
    }

    if (compareFn_) {
      auto callRes = Callable::executeCall2(
          compareFn_,
          runtime_,
          Runtime::getUndefinedValue(),
          lv_.aVal.get(),
          lv_.bVal.get());
      if (LLVM_UNLIKELY(callRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      lv_.callRes = std::move(*callRes);
      auto intRes = toNumber_RJS(runtime_, lv_.callRes);
      if (LLVM_UNLIKELY(intRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      double res = intRes->getNumber();
      return (res < 0) ? -1 : (res > 0 ? 1 : 0);
    }

    if (!lv_.aVal->isString() &&
        LLVM_UNLIKELY(
            convertToString(a, aTmp, lv_.aVal) == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    if (!lv_.bVal->isString() &&
        LLVM_UNLIKELY(
            convertToString(b, bTmp, lv_.bVal) == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    return lv_.aVal->getString()->compare(lv_.bVal->getString());
  }

  /// Find the length of the natural run starting at \p lo in [lo, hi),
  /// reversing it if strictly descending.
  CallResult<uint32_t> countRunAndMakeAscending(uint32_t lo, uint32_t hi) {
    assert(lo < hi);
    uint32_t runHi = lo + 1;
    if (runHi == hi)
      return 1u;

    auto firstCmp = compare(lo, runHi);
    if (LLVM_UNLIKELY(firstCmp == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    ++runHi;
    if (*firstCmp > 0) {
      while (runHi < hi) {
        auto cmp = compare(runHi - 1, runHi);
        if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*cmp <= 0)
          break;
        ++runHi;
      }
      reverse(lo, runHi);
    } else {
      while (runHi < hi) {
        auto cmp = compare(runHi - 1, runHi);
        if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*cmp > 0)
          break;
        ++runHi;
      }
    }
    return runHi - lo;
  }

  /// Stable binary insertion sort over [lo, hi), assuming [lo, start) is
  /// already sorted.
  ExecutionStatus binarySort(uint32_t lo, uint32_t hi, uint32_t start) {
    assert(lo < start && start <= hi);
    for (uint32_t cur = start; cur < hi; ++cur) {
      uint32_t left = lo;
      uint32_t right = cur;
      while (left < right) {
        uint32_t mid = left + ((right - left) >> 1);
        auto cmp = compare(cur, mid);
        if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*cmp < 0)
          right = mid;
        else
          left = mid + 1;
      }
      if (left < cur)
        insertBack(left, cur);
    }
    return ExecutionStatus::RETURNED;
  }

  /// Unified exponential + binary gallop search for key (at \p keyIdx in
  /// \p keyInTmp) within [base, base + len) (in \p rangeInTmp), starting at
  /// \p hint.
  /// \pre len > 0 && hint < len.
  /// When compare is a consistent weak ordering:
  ///   right == false (gallopLeft):  first k in [0, len] with key <= range[k].
  ///   right == true  (gallopRight): first k in [0, len] with key <  range[k].
  /// Under an inconsistent comparator: terminates in O(log len) and returns a
  /// valid index in [0, len].
  CallResult<uint32_t> gallop(
      uint32_t keyIdx,
      bool keyInTmp,
      uint32_t base,
      uint32_t len,
      uint32_t hint,
      bool rangeInTmp,
      bool right) {
    assert(len > 0 && hint < len);
    const uint8_t mask = (keyInTmp ? kAInTmp : 0) | (rangeInTmp ? kBInTmp : 0);
    auto advance = [&](uint32_t pos) -> CallResult<bool> {
      auto cmp = compare(keyIdx, base + pos, mask);
      if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      return right ? (*cmp >= 0) : (*cmp > 0);
    };

    auto hintAdv = advance(hint);
    if (LLVM_UNLIKELY(hintAdv == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;

    uint32_t lastOfs = 0;
    uint32_t ofs = 1;
    uint32_t lo;
    uint32_t hi;
    if (*hintAdv) {
      const uint32_t maxOfs = len - hint;
      while (ofs < maxOfs) {
        auto adv = advance(hint + ofs);
        if (LLVM_UNLIKELY(adv == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (!*adv)
          break;
        lastOfs = ofs;
        uint32_t next = (ofs << 1) + 1;
        ofs = (next <= ofs || next > maxOfs) ? maxOfs : next;
      }
      if (ofs > maxOfs)
        ofs = maxOfs;
      lo = hint + lastOfs + 1;
      hi = hint + ofs;
    } else {
      const uint32_t maxOfs = hint + 1;
      while (ofs < maxOfs) {
        auto adv = advance(hint - ofs);
        if (LLVM_UNLIKELY(adv == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*adv)
          break;
        lastOfs = ofs;
        uint32_t next = (ofs << 1) + 1;
        ofs = (next <= ofs || next > maxOfs) ? maxOfs : next;
      }
      if (ofs > maxOfs)
        ofs = maxOfs;
      lo = (ofs <= hint) ? (hint - ofs + 1) : 0;
      hi = hint - lastOfs;
    }

    while (lo < hi) {
      uint32_t m = lo + ((hi - lo) >> 1);
      auto adv = advance(m);
      if (LLVM_UNLIKELY(adv == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      if (*adv)
        lo = m + 1;
      else
        hi = m;
    }
    return lo;
  }

  /// Merge adjacent runs [base1, base1+len1) and [base2, base2+len2) where
  /// len1 <= len2, copying the left run into tmp.
  ExecutionStatus
  mergeLo(uint32_t base1, uint32_t len1, uint32_t base2, uint32_t len2) {
    assert(len1 > 0 && len2 > 0 && base1 + len1 == base2);
    if (LLVM_UNLIKELY(ensureTmp(len1) == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    copyToTmp(0, base1, len1);

#ifndef NDEBUG
    MergeActiveScope activeScope{mergeActive_};
#endif

    uint32_t c1 = 0;
    uint32_t c2 = base2;
    uint32_t dest = base1;

    moveInArr(dest++, c2++, 1);
    if (--len2 == 0) {
      copyFromTmp(dest, c1, len1);
      return ExecutionStatus::RETURNED;
    }
    if (len1 == 1) {
      moveInArr(dest, c2, len2);
      copyFromTmp(dest + len2, c1, 1);
      return ExecutionStatus::RETURNED;
    }

    uint32_t minGallop = minGallop_;
    for (;;) {
      uint32_t count1 = 0;
      uint32_t count2 = 0;
      do {
        assert(len1 > 1 && len2 > 0);
        auto cmp = compare(c1, c2, kAInTmp);
        if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*cmp > 0) {
          moveInArr(dest++, c2++, 1);
          ++count2;
          count1 = 0;
          if (--len2 == 0)
            goto done;
        } else {
          copyFromTmp(dest++, c1++, 1);
          ++count1;
          count2 = 0;
          if (--len1 == 1)
            goto done;
        }
      } while ((count1 | count2) < minGallop);

      do {
        assert(len1 > 1 && len2 > 0);
        auto k1Res = gallop(c2, false, c1, len1, 0, true, /*right=*/true);
        if (LLVM_UNLIKELY(k1Res == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        count1 = *k1Res;
        if (count1 != 0) {
          copyFromTmp(dest, c1, count1);
          dest += count1;
          c1 += count1;
          len1 -= count1;
          if (len1 <= 1)
            goto done;
        }
        moveInArr(dest++, c2++, 1);
        if (--len2 == 0)
          goto done;

        auto k2Res = gallop(c1, true, c2, len2, 0, false, /*right=*/false);
        if (LLVM_UNLIKELY(k2Res == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        count2 = *k2Res;
        if (count2 != 0) {
          moveInArr(dest, c2, count2);
          dest += count2;
          c2 += count2;
          len2 -= count2;
          if (len2 == 0)
            goto done;
        }
        copyFromTmp(dest++, c1++, 1);
        if (--len1 == 1)
          goto done;

        if (minGallop > 1)
          --minGallop;
      } while (count1 >= kMinGallop || count2 >= kMinGallop);

      if (minGallop < UINT32_MAX - 2)
        minGallop += 2;
    }

  done:
    minGallop_ = std::max<uint32_t>(minGallop, 1);
    if (len1 == 0) {
      assert(dest == c2);
    } else if (len1 == 1) {
      assert(len2 > 0);
      moveInArr(dest, c2, len2);
      copyFromTmp(dest + len2, c1, 1);
    } else {
      assert(len2 == 0);
      copyFromTmp(dest, c1, len1);
    }
    return ExecutionStatus::RETURNED;
  }

  /// Merge adjacent runs [base1, base1+len1) and [base2, base2+len2) where
  /// len1 > len2, copying the right run into tmp.
  ExecutionStatus
  mergeHi(uint32_t base1, uint32_t len1, uint32_t base2, uint32_t len2) {
    assert(len1 > 0 && len2 > 0 && base1 + len1 == base2);
    if (LLVM_UNLIKELY(ensureTmp(len2) == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    copyToTmp(0, base2, len2);

#ifndef NDEBUG
    MergeActiveScope activeScope{mergeActive_};
#endif

    uint32_t end1 = base1 + len1;
    uint32_t end2 = len2;
    uint32_t destEnd = base2 + len2;

    moveInArr(--destEnd, --end1, 1);
    if (--len1 == 0) {
      copyFromTmp(base1, 0, len2);
      return ExecutionStatus::RETURNED;
    }
    if (len2 == 1) {
      destEnd -= len1;
      end1 -= len1;
      moveInArr(destEnd, end1, len1);
      copyFromTmp(destEnd - 1, 0, 1);
      return ExecutionStatus::RETURNED;
    }

    uint32_t minGallop = minGallop_;
    for (;;) {
      uint32_t count1 = 0;
      uint32_t count2 = 0;
      do {
        assert(len1 > 0 && len2 > 1);
        auto cmp = compare(end1 - 1, end2 - 1, kBInTmp);
        if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*cmp > 0) {
          moveInArr(--destEnd, --end1, 1);
          ++count1;
          count2 = 0;
          if (--len1 == 0)
            goto done;
        } else {
          copyFromTmp(--destEnd, --end2, 1);
          ++count2;
          count1 = 0;
          if (--len2 == 1)
            goto done;
        }
      } while ((count1 | count2) < minGallop);

      do {
        assert(len1 > 0 && len2 > 1);
        auto k1Res = gallop(
            end2 - 1, true, base1, len1, len1 - 1, false, /*right=*/true);
        if (LLVM_UNLIKELY(k1Res == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        count1 = len1 - *k1Res;
        if (count1 != 0) {
          destEnd -= count1;
          end1 -= count1;
          len1 -= count1;
          moveInArr(destEnd, end1, count1);
          if (len1 == 0)
            goto done;
        }
        copyFromTmp(--destEnd, --end2, 1);
        if (--len2 == 1)
          goto done;

        auto k2Res =
            gallop(end1 - 1, false, 0, len2, len2 - 1, true, /*right=*/false);
        if (LLVM_UNLIKELY(k2Res == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        count2 = len2 - *k2Res;
        if (count2 != 0) {
          destEnd -= count2;
          end2 -= count2;
          len2 -= count2;
          copyFromTmp(destEnd, end2, count2);
          if (len2 <= 1)
            goto done;
        }
        moveInArr(--destEnd, --end1, 1);
        if (--len1 == 0)
          goto done;

        if (minGallop > 1)
          --minGallop;
      } while (count1 >= kMinGallop || count2 >= kMinGallop);

      if (minGallop < UINT32_MAX - 2)
        minGallop += 2;
    }

  done:
    minGallop_ = std::max<uint32_t>(minGallop, 1);
    if (len2 == 0) {
      assert(destEnd == end1);
    } else if (len2 == 1) {
      assert(len1 > 0);
      destEnd -= len1;
      end1 -= len1;
      moveInArr(destEnd, end1, len1);
      copyFromTmp(destEnd - 1, 0, 1);
    } else {
      assert(len1 == 0);
      copyFromTmp(base1, 0, len2);
    }
    return ExecutionStatus::RETURNED;
  }

  /// Merge runs_[n] and runs_[n + 1].
  ExecutionStatus mergeAt(uint32_t n) {
    assert(runCount_ >= 2);
    assert(n == runCount_ - 2 || n == runCount_ - 3);
    uint32_t base1 = runs_[n].base;
    uint32_t len1 = runs_[n].len;
    uint32_t base2 = runs_[n + 1].base;
    uint32_t len2 = runs_[n + 1].len;
    assert(len1 > 0 && len2 > 0 && base1 + len1 == base2);

    runs_[n].len = len1 + len2;
    if (n == runCount_ - 3)
      runs_[n + 1] = runs_[n + 2];
    --runCount_;

    auto kRes = gallop(base2, false, base1, len1, 0, false, /*right=*/true);
    if (LLVM_UNLIKELY(kRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    uint32_t k = *kRes;
    base1 += k;
    len1 -= k;
    if (len1 == 0)
      return ExecutionStatus::RETURNED;

    auto len2Res = gallop(
        base1 + len1 - 1, false, base2, len2, len2 - 1, false, /*right=*/false);
    if (LLVM_UNLIKELY(len2Res == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    len2 = *len2Res;
    if (len2 == 0)
      return ExecutionStatus::RETURNED;

    if (len1 <= len2)
      return mergeLo(base1, len1, base2, len2);
    return mergeHi(base1, len1, base2, len2);
  }

  /// Restore the corrected 2015 Timsort merge-stack invariant.
  ExecutionStatus mergeCollapse() {
    while (runCount_ > 1) {
      uint32_t n = runCount_ - 2;
      if ((n > 0 && runs_[n - 1].len <= runs_[n].len + runs_[n + 1].len) ||
          (n > 1 && runs_[n - 2].len <= runs_[n - 1].len + runs_[n].len)) {
        if (runs_[n - 1].len < runs_[n + 1].len)
          --n;
      } else if (runs_[n].len > runs_[n + 1].len) {
        break;
      }
      if (LLVM_UNLIKELY(mergeAt(n) == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
    }
#ifndef NDEBUG
    for (uint32_t i = 1; i < runCount_; ++i) {
      assert(runs_[i - 1].len > runs_[i].len && "TimSort stack invariant 2");
      if (i >= 2) {
        assert(
            runs_[i - 2].len > runs_[i - 1].len + runs_[i].len &&
            "TimSort stack invariant 1");
      }
    }
#endif
    return ExecutionStatus::RETURNED;
  }

  ExecutionStatus mergeForceCollapse() {
    while (runCount_ > 1) {
      uint32_t n = runCount_ - 2;
      if (n > 0 && runs_[n - 1].len < runs_[n + 1].len)
        --n;
      if (LLVM_UNLIKELY(mergeAt(n) == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
    }
    return ExecutionStatus::RETURNED;
  }

 public:
  TimSort(
      Runtime &runtime,
      Handle<ArrayStorageSmall> arr,
      uint32_t count,
      Handle<Callable> compareFn)
      : runtime_(runtime),
        arr_(arr),
        compareFn_(compareFn),
        count_(count),
        lraii_(runtime_, &lv_) {}

  ExecutionStatus sort() {
    uint32_t minRun = computeMinRun(count_);
    uint32_t lo = 0;
    uint32_t remaining = count_;
    while (remaining > 0) {
      auto runLenRes = countRunAndMakeAscending(lo, count_);
      if (LLVM_UNLIKELY(runLenRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      uint32_t runLen = *runLenRes;
      if (runLen < minRun) {
        uint32_t force = std::min(remaining, minRun);
        if (LLVM_UNLIKELY(
                binarySort(lo, lo + force, lo + runLen) ==
                ExecutionStatus::EXCEPTION)) {
          return ExecutionStatus::EXCEPTION;
        }
        runLen = force;
      }
      assert(runCount_ < kMaxMergePending && "run stack overflow");
      runs_[runCount_++] = {lo, runLen};
      if (LLVM_UNLIKELY(mergeCollapse() == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      lo += runLen;
      remaining -= runLen;
    }
    return mergeForceCollapse();
  }
};

} // namespace

ExecutionStatus timSort(
    Runtime &runtime,
    Handle<ArrayStorageSmall> arr,
    uint32_t count,
    Handle<Callable> compareFn) {
#ifndef NDEBUG
  {
    NoAllocScope noAlloc{runtime};
    assert(count <= arr->size() && "count exceeds storage size");
    for (uint32_t i = 0; i < count; ++i) {
      SmallHermesValue v = arr->at(i);
      assert(
          !v.isEmpty() && !v.isUndefined() &&
          "timSort input must not contain holes or undefined");
    }
  }
#endif
  if (count <= 1)
    return ExecutionStatus::RETURNED;
  TimSort ts(runtime, arr, count, compareFn);
  return ts.sort();
}

} // namespace vm
} // namespace hermes
