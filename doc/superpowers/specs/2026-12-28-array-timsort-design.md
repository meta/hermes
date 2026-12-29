# Timsort for `Array.prototype.sort` / `toSorted` and Stable Merge Sort for `TypedArray.prototype.sort`

Replace the stable Introsort (`quickSort`) and virtual `SortModel` hierarchy in `xplat/static_h` with:
1. A single, non-virtual, non-templated **Timsort** operating directly on `ArrayStorageSmall`, used by `Array.prototype.sort`, `Array.prototype.toSorted`, and `BigInt64Array`/`BigUint64Array` `.sort(compareFn)`.
2. A compact, non-virtual, byte-moving **top-down stable merge sort** (`TypedArrayMerger`) in `TypedArray.cpp` for non-BigInt `TypedArray.prototype.sort(compareFn)` (keeping default `TypedArray.prototype.sort()` on C's `::qsort`).

Line numbers are at master `69667178833c`; paths are relative to `xplat/static_h`.

Decisions from design discussion (2026-12-28):
- Optimize the common case (real-world `JSArray` sorts, typically arrays of objects with a custom JS comparator, often partially sorted) with Timsort.
- Pay close attention to binary code size: zero template instantiations of Timsort, and delete the virtual `SortModel` hierarchy.
- Keep default `TypedArray.prototype.sort()` without a comparator on C's `::qsort` (`typedArraySortDirect`). Use `timSort` on `ArrayStorageSmall` for `BigInt64`/`BigUint64` `.sort(compareFn)` (BigInts are pointers, never boxed by `SmallHermesValue`), and keep non-BigInt `TypedArray.prototype.sort(compareFn)` on raw byte buffers via a compact merge sort so it introduces zero HV32 `BoxedDouble` allocations, no capacity regression, and no change to raw NaN byte payloads.

### Scope and Non-Goals

- The pre-existing `len > UINT32_MAX` `RangeError` limit in `arrayPrototypeSort` (`lib/VM/JSLib/Array.cpp:2210-2213`) is out of scope and unchanged by this design. (`arrayPrototypeToSorted` has the same `UINT32_MAX` limit at `Array.cpp:5011-5016`, which follows from ES2025 `ArrayCreate(len)`.)
- Default `TypedArray.prototype.sort()` without a comparator (`typedArraySortDirect`, `lib/VM/JSLib/TypedArray.cpp:748-766`) stays on `::qsort` unchanged; note that `::qsort` provides no portable stability guarantee across distinct equal NaN bit payloads.
- Typed-mode `FastArray` (`Array<T>`) has no sort method and is unchanged.

## Problem

1. **Introsort wastes JS `compareFn` calls on real-world inputs.** `lib/VM/JSLib/Sorting.cpp` implements a stable Introsort (`doQuickSort` `:216`, `quickSortPartition` `:169`, `heapSort` `:101`, `insertionSort` `:133`) with `INSERTION_THRESHOLD = 6` (`:161`). It does not exploit pre-existing ascending or descending runs: an already-sorted array still performs $O(n \log n)$ JS comparator calls (8,614 calls on 1,000 sorted elements), and median-of-three (`:229-262`) adds three extra comparisons per partition while disturbing sorted order.
2. **Unconditional C++ heap allocation for stability.** For every non-empty range (`begin < end`), `quickSort` (`Sorting.cpp:328-335`) allocates `std::vector<uint32_t> index(len)` on the C++ heap (outside Hermes GC accounting) and swaps/compares original indices in `_less` (`:28-39`) and `_swap` (`:43-52`) so Quicksort and Heapsort become stable.
3. **Unnecessary virtual dispatch and `SortModel` boilerplate.** `SortModel` (`include/hermes/VM/JSLib/Sorting.h:29-39`) was written when `swap` called JS `[[Put]]`/`[[Delete]]` directly on user objects (`Sorting.h:15-19`). Today every caller copies elements into private internal storage before sorting:
   - `arrayFastPathSort` (`Array.cpp:1793-1821`) and `sortGeneric` (`Array.cpp:2149-2173`) copy into a private `JSArray` (`lv.items`).
   - `arrayPrototypeToSorted` (`Array.cpp:4981-5068`) populates the fresh result `JSArray` (`lv.A`).
   - `typedArrayPrototypeSort` with `compareFn` (`TypedArray.cpp:2061-2122`) copies into a private `ArrayStorage` (for `BigInt64`/`BigUint64`) or a private `JSTypedArrayBase` (for all other kinds).
   Yet `Sorting.cpp` still dispatches every compare and swap virtually through `SortModel *` and checks `ExecutionStatus::EXCEPTION` on every `_swap`, even though movement on private storage never runs JS or allocates.
4. **Per-comparison `undefined` checks and unnecessary `JSArray` wrappers.** `DirectSortModel::compare` (`Array.cpp:1688-1693`) tests `aSmall.isUndefined()` and `bSmall.isUndefined()` on every comparison. `arrayFastPathSort`, `sortGeneric`, and `DirectSortModel::lv_.keys` (`Array.cpp:1599`, `:1639`, `:1812`, `:2158`) allocate `JSArray` wrappers solely to hold an `ArrayStorageSmall`.
5. **Minor defects in current code.**
   - `quickSort(sm, begin, end)` (`Sorting.cpp:328-335`) sizes `index` to `end - begin` but indexes it directly as `index[i]` / `index[j]` (`:37-39`, `:48-50`), which would go out of bounds if any caller passed `begin != 0`.
   - `arrayPrototypeToSorted` (`Array.cpp:5061-5064`) invokes `quickSort` even when `len32 == 1`.

## Public Interface (`include/hermes/VM/JSLib/Sorting.h`)

Delete `SortModel` and `quickSort`. Export one concrete function:

```cpp
#ifndef HERMES_VM_JSLIB_SORTING_H
#define HERMES_VM_JSLIB_SORTING_H

#include <cstdint>

#include "hermes/VM/ArrayStorage.h"
#include "hermes/VM/CallResult.h"
#include "hermes/VM/Handle.h"

namespace hermes {
namespace vm {

class Callable;
class Runtime;

/// Stable Timsort over arr[0..count).
///
/// \pre \p arr is private storage to which user JS has no reference.
/// \pre count <= arr->size().
/// \pre No element in arr[0..count) is empty (a hole) or undefined.
/// \param compareFn Optional JS comparator (null handle for default ToString
///   lexicographic sort).
/// \return ExecutionStatus::EXCEPTION immediately if compareFn, ToNumber,
///   ToString, or scratch allocation throws. On exception, arr[0..count) may
///   be partially reordered; callers must not expose it to JS.
ExecutionStatus timSort(
    Runtime &runtime,
    Handle<ArrayStorageSmall> arr,
    uint32_t count,
    Handle<Callable> compareFn);

} // namespace vm
} // namespace hermes

#endif
```

Why `Handle<ArrayStorageSmall>`:
- `arrayFastPathSort`, `sortGeneric`, and `BigInt64`/`BigUint64` `typedArrayPrototypeSort` allocate `ArrayStorageSmall` directly without a `JSArray` wrapper (note: `JSArray::create(runtime, cap, len)` uses `runtime.classJSArray` directly and co-allocates small `JSArray` + storage via `make2YoungGenUnsafe` at `lib/VM/JSArray.cpp:1053-1071`, `:1132-1136`, so removing the wrapper saves the `JSArray` cell bytes rather than a hidden-class lookup).
- `arrayPrototypeToSorted` owns the result `JSArray` `lv.A`, pins `lv.storage = lv.A->getIndexedStorageUnsafe(runtime)`, and passes `lv.storage`. Because `lv.A` is private and `timSort` never reallocates `arr`, `lv.A`'s `indexedStorage_` and `lv.storage` always refer to the same `ArrayStorageSmall` cell.

## Timsort Implementation (`lib/VM/JSLib/Sorting.cpp`)

A single non-templated private class `TimSort` holds all GC-rooted state and sorts `arr_[0..count_)` directly.

### State and Invariants

```cpp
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
  ...
};
```

Entry check in `timSort` (before constructing `TimSort`, avoiding `LocalsRAII` on trivial inputs):
- `if (count <= 1) return ExecutionStatus::RETURNED;`
- In `#ifndef NDEBUG`: assert `count <= arr->size()` and for every `i` in `[0, count)`, `!arr->at(i).isEmpty() && !arr->at(i).isUndefined()`.

### Scratch Allocation and `keys` / `tmpKeys` Invariant

**Proof that `lv_.keys` is never created during an active merge body (`mergeLo`/`mergeHi`):**
Every element in a run of length $\ge 2$ is compared during `countRunAndMakeAscending` or `binarySort` before the run is pushed onto `runs_[]`. The only possible singleton run is the final run (`lo + 1 == count_`, pushed without extension only when `count_ == 1` — already handled by early exit — or when `minRun == 1`, impossible since `minRun >= 16` for `count_ >= 32`, or as the trailing remainder of `count_` where `force = std::min(remaining, minRun)` extends `[lo, count_)` with `binarySort` only if `runLen < minRun` which for `remaining == 1` is a no-op). Even for a trailing singleton run `{base2, 1}`, its sole element `arr_[base2]` is the key of `mergeAt`'s first trim gallop (`gallop(base2, false, base1, len1, 0, false, true)`), which executes *before* `ensureTmp` / `copyToTmp`. Therefore every element ever copied into `tmp` has already been compared at least once; if any element in `arr_[0..count_)` that reaches `mergeLo`/`mergeHi` is a non-string primitive, `lv_.keys` already existed before `ensureTmp` ran.

**However, `lv_.tmp` can already be non-null (idle from an earlier all-string merge) when a later run creates `lv_.keys`.** A subsequent merge with `needed <= lv_.tmp->size()` reuses `lv_.tmp` without reallocating it, so `ensureTmp` must allocate `lv_.tmpKeys` in that reuse branch too.

**Scoped invariant:**
- Between merges (`!mergeActive_`): `lv_.tmp` may be non-null while `lv_.keys` is non-null and `lv_.tmpKeys` is still null.
- On every successful return from `ensureTmp(needed)` (and throughout `mergeLo`/`mergeHi`, while `mergeActive_` is true):
  - `lv_.tmp != nullptr && lv_.tmp->size() >= needed`
  - `(lv_.tmpKeys != nullptr) == (lv_.keys != nullptr)`
  - When `lv_.tmpKeys != nullptr`, `lv_.tmpKeys->size() == lv_.tmp->size()`.
- On any `ExecutionStatus::EXCEPTION` from `ensureTmp`, `timSort` returns immediately without reading or moving `lv_.tmp`/`lv_.tmpKeys`.

**`ensureTmp(uint32_t needed)`:**
- Uses `ArrayStorageSmall::create(runtime_, newSize, newSize)` because `ArrayStorageSmall::set()` asserts `index < size()` (`include/hermes/VM/ArrayStorage.h:173`) and GC traces `size_` slots (`lib/VM/ArrayStorage.cpp:48-49`). (Note: `ArrayStorageBase::_trimSizeCallback` is currently disabled via `nullptr` in the VTable at `ArrayStorage.cpp:25-27`; setting `size == capacity` also keeps the storage safe if trimming is ever re-enabled.)
- Staged publication avoids partial updates on allocation failure:
  ```cpp
  ExecutionStatus ensureTmp(uint32_t needed) {
    uint32_t oldSize = lv_.tmp.get() ? lv_.tmp->size() : 0;
    if (needed <= oldSize) {
      if (lv_.keys.get() && !lv_.tmpKeys.get()) {
        // Reuse existing tmp after keys was lazily created between merges.
        // Size tmpKeys to oldSize (matching tmp->size()), not needed.
        auto tkRes = ArrayStorageSmall::create(runtime_, oldSize, oldSize);
        if (LLVM_UNLIKELY(tkRes == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        lv_.tmpKeys.castAndSetHermesValue<ArrayStorageSmall>(*tkRes);
      }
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

    auto tmpRes = ArrayStorageSmall::create(runtime_, newSize, newSize);
    if (LLVM_UNLIKELY(tmpRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    stage.newTmp.castAndSetHermesValue<ArrayStorageSmall>(*tmpRes);

    if (lv_.keys.get()) {
      auto tkRes = ArrayStorageSmall::create(runtime_, newSize, newSize);
      if (LLVM_UNLIKELY(tkRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      stage.newTmpKeys.castAndSetHermesValue<ArrayStorageSmall>(*tkRes);
    }

    lv_.tmp = stage.newTmp.get();
    lv_.tmpKeys = stage.newTmpKeys.get();
    return ExecutionStatus::RETURNED;
  }
  ```
- In `knownString(uint32_t idx, bool inTmp, SmallHermesValue value)` and `convertToString(uint32_t idx, bool inTmp, PinnedValue<> &value)` (matching `Array.cpp:1616-1648`):
  - `knownString`: returns `value.getString(runtime_)` if `value.isString()`; otherwise reads `(inTmp ? lv_.tmpKeys.get() : lv_.keys.get())` (returning `nullptr` if null or if `cache->at(idx).isEmpty()`), and returns `key.getString(runtime_)`.
  - `convertToString`:
    1. Record `bool isPrimitive = !value->isObject();` **before** calling `toString_RJS`.
    2. Call `auto strRes = toString_RJS(runtime_, value);` and propagate `ExecutionStatus::EXCEPTION`.
    3. Root the converted string immediately in `value = strRes->getHermesValue();` before any allocation.
    4. If `!isPrimitive`, return `ExecutionStatus::RETURNED` without caching (objects are re-converted on every comparison per ES2025).
    5. If `!lv_.keys.get()`: `assert(!mergeActive_ && "keys cannot be created mid-merge");`, allocate `ArrayStorageSmall::create(runtime_, count_, count_)` (propagating `EXCEPTION`), and pin into `lv_.keys`. (`lv_.tmpKeys` is allocated by `ensureTmp` before the next merge.)
    6. Store `SmallHermesValue::encodeStringValue(value->getString(), runtime_)` into `(inTmp ? lv_.tmpKeys.get() : lv_.keys.get())->set(idx, ..., runtime_.getHeap())`.

### Storage Movement Primitives (Non-Allocating, `void`)

All movement runs inside `NoAllocScope` and re-fetches raw pointers from handles on entry:

1. **`copyRange(ArrayStorageSmall *dst, uint32_t dstIdx, ArrayStorageSmall *src, uint32_t srcIdx, uint32_t n)`**:
   - Outside `HERMES_SLOW_DEBUG`, when `gc.inYoungGen(dst)` is true, uses `std::memmove` directly (young-gen destinations require no write barriers in `HadesGC` at `HadesGC.h:327-329`, and `MallocGC` barriers are no-ops at `MallocGC.h:285-294`).
   - Otherwise (old-gen / large-object destinations, or `HERMES_SLOW_DEBUG` builds so pointer-validity assertions still run): when `dst == src && dstIdx > srcIdx`, calls `GCHVType::copy_backward(from, from + n, to + n, dst, gc)` (`include/hermes/VM/HermesValue-inline.h:285-295`), else `GCHVType::copy(from, from + n, to, dst, gc)` (`HermesValue-inline.h:231-241`), executing Hades snapshot and large-object card-table write barriers.
2. **`copyWithKeys(bool dstTmp, uint32_t dstIdx, bool srcTmp, uint32_t srcIdx, uint32_t n)`**:
   - Calls `copyRange` on `arr_`/`lv_.tmp`, and if `lv_.keys.get()`, calls `copyRange` on `lv_.keys`/`lv_.tmpKeys` (`assert(!dstTmp && !srcTmp || lv_.tmpKeys.get())`).
   - `copyToTmp`, `copyFromTmp`, and `moveInArr` wrap `copyWithKeys`.
3. **`reverse(uint32_t lo, uint32_t hi)`**:
   - In-place swap loop on `arr_` (and `lv_.keys` if non-null) inside one `NoAllocScope`.
4. **`insertBack(uint32_t dest, uint32_t src)`** (`dest < src`):
   - Inside one `NoAllocScope`: reads `SmallHermesValue val = arr->at(src)`, shifts `arr[dest..src)` right by 1 via `GCHVType::copy_backward`, writes `arr->set(dest, val, gc)`. Mirrors onto `lv_.keys` if non-null. No GC safepoint occurs, so `binarySort` never allocates `lv_.tmp`.

### Comparison (`compare(uint32_t a, uint32_t b, uint8_t tmpMask = 0)`)

Preserves exact ES2025 `CompareArrayElements` order (`a` before `b`):

1. Inside `NoAllocScope`:
   - `bool aTmp = (tmpMask & kAInTmp) != 0; bool bTmp = (tmpMask & kBInTmp) != 0;`
   - `aSmall = (aTmp ? lv_.tmp.get() : arr_.get())->at(a);`
   - `bSmall = (bTmp ? lv_.tmp.get() : arr_.get())->at(b);`
   - `assert(!aSmall.isEmpty() && !aSmall.isUndefined());`
   - `assert(!bSmall.isEmpty() && !bSmall.isUndefined());`
   - If `compareFn_`: unbox both into `lv_.aVal` and `lv_.bVal`.
   - Else (default sort): look up `aStr = knownString(a, aTmp, aSmall)` and `bStr = knownString(b, bTmp, bSmall)`. If both are non-null, `return aStr->compare(bStr);`. Otherwise store known string or unboxed HV into `lv_.aVal` and `lv_.bVal`.
2. Outside `NoAllocScope` (GC safepoints):
   - If `compareFn_`:
     - `Callable::executeCall2(compareFn_, runtime_, Runtime::getUndefinedValue(), lv_.aVal.get(), lv_.bVal.get())` (propagate `EXCEPTION`).
     - `lv_.callRes = std::move(*callRes);`
     - `toNumber_RJS(runtime_, lv_.callRes)` (propagate `EXCEPTION`).
     - `double res = intRes->getNumber(); return (res < 0) ? -1 : (res > 0 ? 1 : 0);` (`NaN`, `+0`, `-0` map to `0`).
   - Else:
     - If `!lv_.aVal->isString()`: `convertToString(a, aTmp, lv_.aVal)` (propagate `EXCEPTION`).
     - If `!lv_.bVal->isString()`: `convertToString(b, bTmp, lv_.bVal)` (propagate `EXCEPTION`).
     - `return lv_.aVal->getString()->compare(lv_.bVal->getString());`

### Safepoints and Failure Audit (`TimSort`)

- Every GC-managed object held across `compare` or `ensureTmp` is rooted in `arr_`, `compareFn_`, or `lv_` (`aVal`, `bVal`, `callRes`, `tmp`, `keys`, `tmpKeys`). No raw `ArrayStorageSmall *`, `StringPrimitive *`, or `PseudoHandle` crosses a safepoint.
- All `TimSort` allocations (`ArrayStorageSmall::create`) are fallible and return `ExecutionStatus::EXCEPTION` cleanly; no `longjmp` (`_sh_throw_current`) is reachable from `timSort`.
- Re-entrant `.sort()` calls (including on the same receiver) run on their own stack-local `TimSort` and `Locals`; because `arr_` and `tmp` are private to each invocation, user JS cannot mutate another active `TimSort`'s storage or run bounds.
- Note on retained scratch: `lv_.tmp` stays live at its high-water size (`<= count_ / 2`) across merges until `timSort` returns, so overwritten/unused tail slots stay GC-traced for the duration of the sort; `TimSort`'s destruction immediately releases `lv_.tmp` and `lv_.tmpKeys`.

### Timsort Algorithm Pseudocode

#### 1. `computeMinRun`, `countRunAndMakeAscending`, `binarySort`, and `sort`

```cpp
static uint32_t computeMinRun(uint32_t n) {
  uint32_t r = 0;
  while (n >= kMinMerge) {
    r |= (n & 1);
    n >>= 1;
  }
  return n + r; // in [16, 32] for n >= 32
}

CallResult<uint32_t> countRunAndMakeAscending(uint32_t lo, uint32_t hi) {
  assert(lo < hi);
  uint32_t runHi = lo + 1;
  if (runHi == hi)
    return 1u; // singleton run; caller still pushes and force-collapses it

  auto firstCmp = compare(lo, runHi);
  if (LLVM_UNLIKELY(firstCmp == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  ++runHi; // first pair already compared; start scan at lo + 2
  if (*firstCmp > 0) {
    // Strictly descending: equal elements never reversed -> preserves stability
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

ExecutionStatus binarySort(uint32_t lo, uint32_t hi, uint32_t start) {
  assert(lo < start && start <= hi);
  for (uint32_t cur = start; cur < hi; ++cur) {
    uint32_t left = lo, right = cur;
    while (left < right) {
      uint32_t mid = left + ((right - left) >> 1);
      auto cmp = compare(cur, mid);
      if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      if (*cmp < 0)
        right = mid;
      else
        left = mid + 1; // ties land to the right -> stable
    }
    if (left < cur)
      insertBack(left, cur);
  }
  return ExecutionStatus::RETURNED;
}
```

Main loop in `sort()`:
```cpp
uint32_t minRun = computeMinRun(count_);
uint32_t lo = 0, remaining = count_;
while (remaining > 0) {
  auto runLenRes = countRunAndMakeAscending(lo, count_);
  if (LLVM_UNLIKELY(runLenRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  uint32_t runLen = *runLenRes;
  if (runLen < minRun) {
    uint32_t force = std::min(remaining, minRun);
    if (LLVM_UNLIKELY(
            binarySort(lo, lo + force, lo + runLen) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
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
```

#### 2. `mergeCollapse` and `#ifndef NDEBUG` Invariant Check

```cpp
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
```

#### 3. Unified `gallop`

```cpp
/// Exponential + binary search for key (at keyIdx in keyInTmp) within
/// range[base..base+len) (in rangeInTmp), starting at hint.
/// \pre len > 0 && hint < len && base + len <= storage(rangeInTmp)->size().
/// When compare is a consistent weak ordering:
///   right == false (gallopLeft):  returns first k in [0, len] with key <= range[k].
///   right == true  (gallopRight): returns first k in [0, len] with key <  range[k].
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
  uint32_t lo, hi;
  if (*hintAdv) {
    // Search right: result is in (hint, len].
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
    // Search left: result is in [0, hint].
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
```

#### 4. `mergeAt`, `mergeLo`, and `mergeHi`

`mergeAt(uint32_t n)`:
- Reads `base1, len1 = runs_[n]`, `base2, len2 = runs_[n + 1]`; updates `runs_[n].len = len1 + len2`; if `n == runCount_ - 3`, shifts `runs_[n + 1] = runs_[n + 2]`; `--runCount_`.
- Trim 1: `k = gallop(base2, false, base1, len1, 0, false, /*right=*/true)` (propagate `EXCEPTION`). `base1 += k; len1 -= k; if (len1 == 0) return RETURNED;`
- Trim 2: `len2 = gallop(base1 + len1 - 1, false, base2, len2, len2 - 1, false, /*right=*/false)` (propagate `EXCEPTION`). `if (len2 == 0) return RETURNED;`
- Dispatch: `if (len1 <= len2) return mergeLo(base1, len1, base2, len2); else return mergeHi(base1, len1, base2, len2);`

`mergeLo(uint32_t base1, uint32_t len1, uint32_t base2, uint32_t len2)`:
```cpp
// Pre: len1 > 0 && len2 > 0 && base1 + len1 == base2.
// Loop invariant: c2 - dest == len1.
if (LLVM_UNLIKELY(ensureTmp(len1) == ExecutionStatus::EXCEPTION))
  return ExecutionStatus::EXCEPTION;
copyToTmp(0, base1, len1);

#ifndef NDEBUG
auto clearActive = llvh::make_scope_exit([&] { mergeActive_ = false; });
mergeActive_ = true;
#endif

uint32_t c1 = 0;      // cursor in tmp, len1 remaining
uint32_t c2 = base2;  // cursor in arr, len2 remaining
uint32_t dest = base1;

// Trim 1 established arr[base2] < tmp[0] for consistent comparators;
// under inconsistent comparators, len2 >= 1 and dest < c2 still hold.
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
  uint32_t count1 = 0, count2 = 0;
  // One-at-a-time phase.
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

  // Galloping phase.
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
  assert(dest == c2); // remaining run2 already in place
} else if (len1 == 1) {
  assert(len2 > 0);
  moveInArr(dest, c2, len2); // forward copy (dest < c2)
  copyFromTmp(dest + len2, c1, 1);
} else {
  assert(len2 == 0);
  copyFromTmp(dest, c1, len1);
}
return ExecutionStatus::RETURNED;
```

`mergeHi(uint32_t base1, uint32_t len1, uint32_t base2, uint32_t len2)`:
```cpp
// Pre: len1 > 0 && len2 > 0 && base1 + len1 == base2.
// Exclusive end indices eliminate unsigned underflow.
// Loop invariant: destEnd - end1 == len2.
if (LLVM_UNLIKELY(ensureTmp(len2) == ExecutionStatus::EXCEPTION))
  return ExecutionStatus::EXCEPTION;
copyToTmp(0, base2, len2);

#ifndef NDEBUG
auto clearActive = llvh::make_scope_exit([&] { mergeActive_ = false; });
mergeActive_ = true;
#endif

uint32_t end1 = base1 + len1;    // exclusive end in arr
uint32_t end2 = len2;            // exclusive end in tmp
uint32_t destEnd = base2 + len2; // exclusive end in arr

// Trim 2 established arr[end1 - 1] > tmp[end2 - 1] for consistent comparators;
// under inconsistent comparators, len1 >= 1 and destEnd > end1 still hold.
moveInArr(--destEnd, --end1, 1);
if (--len1 == 0) {
  copyFromTmp(base1, 0, len2);
  return ExecutionStatus::RETURNED;
}
if (len2 == 1) {
  destEnd -= len1;
  end1 -= len1;
  moveInArr(destEnd, end1, len1); // copy_backward (destEnd > end1)
  copyFromTmp(destEnd - 1, 0, 1);
  return ExecutionStatus::RETURNED;
}

uint32_t minGallop = minGallop_;
for (;;) {
  uint32_t count1 = 0, count2 = 0;
  // One-at-a-time phase.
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

  // Galloping phase.
  do {
    assert(len1 > 0 && len2 > 1);
    auto k1Res = gallop(end2 - 1, true, base1, len1, len1 - 1, false, /*right=*/true);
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

    auto k2Res = gallop(end1 - 1, false, 0, len2, len2 - 1, true, /*right=*/false);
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
  assert(destEnd == end1); // remaining run1 already in place
} else if (len2 == 1) {
  assert(len1 > 0);
  destEnd -= len1;
  end1 -= len1;
  moveInArr(destEnd, end1, len1); // copy_backward (destEnd > end1)
  copyFromTmp(destEnd - 1, 0, 1);
} else {
  assert(len1 == 0);
  copyFromTmp(base1, 0, len2);
}
return ExecutionStatus::RETURNED;
```

**Inconsistent-comparator safety:** Every branch checks `len1 == 0`/`len1 <= 1` and `len2 == 0`/`len2 <= 1` before forming any subsequent gallop key (`end1 - 1`, `end2 - 1`, `c1`, `c2`) or hint (`len1 - 1`, `len2 - 1`). Under an inconsistent comparator, the `len1 == 1` (`mergeLo`) and `len2 == 1` (`mergeHi`) shortcuts remain in bounds and preserve an exact permutation (`c2 - dest == 1` / `destEnd - end1 == 1`), while `len1 == 0` / `len2 == 0` exit cleanly without throwing.

## Caller Changes

### 1. `Array.prototype.sort` Fast Path (`lib/VM/JSLib/Array.cpp:1745-1858`)

Replace `arrayFastPathCountNonHoles` and `arrayFastPathCopySkipHoles` with a single count pass returning `{definedCount, undefinedCount}` and a copy pass copying `!v.isEmpty() && !v.isUndefined()` into an `ArrayStorageSmall`:

```cpp
ExecutionStatus arrayFastPathSort(
    Runtime &runtime,
    Handle<JSArray> arr,
    Handle<Callable> compareFn,
    uint32_t len) {
  struct : Locals {
    PinnedValue<ArrayStorageSmall> items;
    PinnedValue<> index;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  auto [definedCount, undefinedCount] =
      arrayFastPathCountElements(runtime, arr, len);
  uint32_t count = definedCount + undefinedCount;
  if (count == 0)
    return ExecutionStatus::RETURNED;

  if (definedCount > 0) {
    auto itemsRes =
        ArrayStorageSmall::create(runtime, definedCount, definedCount);
    if (LLVM_UNLIKELY(itemsRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    lv.items.castAndSetHermesValue<ArrayStorageSmall>(*itemsRes);
    arrayFastPathCopyDefined(runtime, lv.items, arr, len);
    if (definedCount > 1 &&
        LLVM_UNLIKELY(
            timSort(runtime, lv.items, definedCount, compareFn) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }

  // Re-check fast path (compareFn / object ToString may have mutated arr).
  if (arrayFastPathCheck(
          runtime, arr, Runtime::makeNullHandle<HiddenClass>(), len)) {
    NoAllocScope noAlloc{runtime};
    auto *dest = arr->getIndexedStorageUnsafe(runtime);
    auto &gc = runtime.getHeap();
    if (definedCount > 0) {
      auto *src = lv.items.get();
      for (uint32_t k = 0; k < definedCount; ++k)
        dest->set(k, src->at(k), gc);
    }
    for (uint32_t k = definedCount; k < count; ++k)
      dest->setNonPtr(k, SmallHermesValue::encodeUndefinedValue(), gc);
    for (uint32_t k = count; k < len; ++k)
      dest->setNonPtr(k, SmallHermesValue::encodeEmptyValue(), gc);
    return ExecutionStatus::RETURNED;
  }

  // Fallback slow write-back: rooted key & value, ThrowOnError, stop at first failure.
  for (uint32_t k = 0; k < len; ++k) {
    lv.index = HermesValue::encodeTrustedNumberValue(k);
    if (k >= count) {
      if (LLVM_UNLIKELY(
              JSObject::deleteComputed(
                  arr, runtime, lv.index, PropOpFlags().plusThrowOnError()) ==
              ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      continue;
    }
    lv.value = (k < definedCount)
        ? lv.items->at(k).unboxToHV(runtime)
        : HermesValue::encodeUndefinedValue();
    if (LLVM_UNLIKELY(
            JSObject::putComputed_RJS(
                arr,
                runtime,
                lv.index,
                lv.value,
                PropOpFlags().plusThrowOnError()) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }
  return ExecutionStatus::RETURNED;
}
```
Note: do **not** return early when `definedCount == 0 && undefinedCount > 0` — holes before `undefined` (e.g. `[, undefined, ]`) must move `undefined` to index `0` and leave holes at `[1, len)`. If `timSort` fails, write-back is skipped while prior user side effects remain; if write-back fails at index `k`, earlier writes remain in place and the exception propagates immediately.

### 2. `Array.prototype.sort` Generic Path (`lib/VM/JSLib/Array.cpp:1959-2174`)

- Change `lv.items` in `sortGeneric` (`:2155`) from `PinnedValue<JSArray>` to `PinnedValue<ArrayStorageSmall>`, initialized with initial capacity 4 (`ArrayStorageSmall::create(runtime, 4, 0)`, matching `JSArray`'s first-push capacity at `JSArray.cpp:551-568`; verify small-receiver impact in benchmarks).
- Thread `MutableHandle<ArrayStorageSmall> items` and `uint32_t &undefinedCount` through `readElements`, `readExistingIndices`, `readEveryIndex`, and `readElementAt`:
  ```cpp
  // In readElementAt (after lv.value = std::move(*valueRes)):
  if (lv.value->isUndefined()) {
    ++undefinedCount;
    return desc.flags.accessor; // still signals getter so caller recollects keys
  }
  if (LLVM_UNLIKELY(
          ArrayStorageSmall::push_back(items, runtime, lv.value) ==
          ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  return desc.flags.accessor;
  ```
- In `sortGeneric`:
  ```cpp
  uint32_t undefinedCount = 0;
  if (LLVM_UNLIKELY(
          readElements(runtime, obj, len, lv.items, undefinedCount) ==
          ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  uint32_t definedCount = lv.items->size();
  uint32_t count = definedCount + undefinedCount;
  if (definedCount > 1 &&
      LLVM_UNLIKELY(
          timSort(runtime, lv.items, definedCount, compareFn) ==
          ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  return writeBackElements(runtime, obj, lv.items, definedCount, count, len);
  ```
- In `writeBackElements`: single loop `for (uint32_t j = 0; j < count; ++j)` assigning `lv.index = HermesValue::encodeTrustedNumberValue(j);` and `lv.value = (j < definedCount) ? items->at(j).unboxToHV(runtime) : HermesValue::encodeUndefinedValue();`, calling `JSObject::putComputed_RJS(obj, runtime, lv.index, lv.value, PropOpFlags().plusThrowOnError())` with immediate `EXCEPTION` propagation, followed by the existing sparse/proxy delete loop for `[count, len)` (`Array.cpp:2122-2143`).

### 3. `Array.prototype.toSorted` (`lib/VM/JSLib/Array.cpp:4981-5068`)

Keep `JSArray::create(runtime, len32, 0)` so the common dense case preserves bulk `memcpy`!

- **Fast path (`arrayFastPathCopyForSort`, returns `definedCount`)**:
  - Encode `auto newLen = SmallHermesValue::encodeNumberValue(len32, runtime);` *before* `NoAllocScope` (matching existing `arrayFastPathCopy` at `Array.cpp:596-598`, since `encodeNumberValue` can allocate under HV32 / Handle-SAN).
  - Inside `NoAllocScope`, re-read `srcStorage = src->getIndexedStorageNullable(runtime)` and `destStorage = dest->getIndexedStorageNullable(runtime)`.
  - Pre-scan `srcStorage[0..len32)` counting `definedCount` (`!v.isEmpty() && !v.isUndefined()`):
    - **Dense common case (`definedCount == len32`)**: `destStorage->appendWithinCapacity(runtime, srcStorage)` (single `memcpy` + ranged constructor write barrier, `HermesValue-inline.h:246-268`), `dest->setElemCountUnsafe(len32)`, `JSArray::putLengthUnsafe(dest.get(), runtime, newLen)`.
    - **Mixed case (`definedCount < len32`)**: loop `k in [0, len32)` calling `destStorage->pushWithinCapacity(runtime, v)` for defined elements, then loop `k in [definedCount, len32)` calling `destStorage->pushWithinCapacity(runtime, SmallHermesValue::encodeUndefinedValue())` (each `pushWithinCapacity` publishes `size_` cleanly with a constructor write barrier and avoids a prior empty-fill pass), then `dest->setElemCountUnsafe(len32)` and `JSArray::putLengthUnsafe(dest.get(), runtime, newLen)`.
- **Slow path**:
  ```cpp
  if (LLVM_UNLIKELY(
          JSArray::setStorageEndIndex(lv.A, runtime, len32) ==
          ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  auto newLen = SmallHermesValue::encodeNumberValue(len32, runtime);
  JSArray::putLengthUnsafe(lv.A.get(), runtime, newLen);

  uint32_t definedCount = 0;
  for (uint32_t k = 0; k < len32; ++k) {
    CallResult<PseudoHandle<>> propRes = getIndexed_RJS(runtime, lv.O, k);
    if (LLVM_UNLIKELY(propRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    if ((*propRes)->isUndefined())
      continue;
    lv.val = std::move(*propRes);
    auto shv = SmallHermesValue::encodeHermesValue(*lv.val, runtime);
    JSArray::unsafeSetExistingElementAt(lv.A.get(), runtime, definedCount++, shv);
  }
  {
    NoAllocScope noAlloc{runtime};
    auto *dest = lv.A->getIndexedStorageUnsafe(runtime);
    auto &gc = runtime.getHeap();
    for (uint32_t k = definedCount; k < len32; ++k)
      dest->setNonPtr(k, SmallHermesValue::encodeUndefinedValue(), gc);
  }
  ```
- **Sort step (both paths)**:
  ```cpp
  if (definedCount > 1) {
    lv.storage = lv.A->getIndexedStorageUnsafe(runtime);
    if (LLVM_UNLIKELY(
            timSort(runtime, lv.storage, definedCount, compareFn) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }
  return lv.A.getHermesValue();
  ```

### 4. `TypedArray.prototype.sort` (`lib/VM/JSLib/TypedArray.cpp:608-709`, `:2045-2126`)

Delete `TypedArraySortModel` (`:608-709`). After `compareFn` and `validateTypedArray` validation (`:2049-2059`):
- If `len <= 1`, return `self.getHermesValue()` immediately (validation already ran; sorting `<= 1` element makes 0 `compareFn` calls and writes back the identical value to an attached TypedArray).
- **Default sort (`!compareFn`)**: unchanged `typedArraySortDirect` (`::qsort`, `:748-766`).
- **`BigInt64Array` / `BigUint64Array` with `compareFn`** → reuses `timSort` on `ArrayStorageSmall`:
  - `BigIntPrimitive *` is a pointer, so `SmallHermesValue::encodeHermesValue(*lv.value, runtime)` (`include/hermes/VM/SmallHermesValue-inline.h:131-150`) never allocates or boxes (even under Handle-SAN, which skips dummy allocations for pointer values at `:138`), compiles identically in HV32 and HV64, uses 4 bytes/element under HV32 (half of `ArrayStorage`'s 8 bytes), and has capacity at least as large as `ArrayStorage`.
  - Capture, sort, and write-back:
    ```cpp
    struct : public Locals {
      PinnedValue<ArrayStorageSmall> items;
      PinnedValue<> value;
    } lv;
    LocalsRAII lraii(runtime, &lv);

    auto itemsRes = ArrayStorageSmall::create(runtime, len, len);
    if (LLVM_UNLIKELY(itemsRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    lv.items.castAndSetHermesValue<ArrayStorageSmall>(*itemsRes);

    for (JSTypedArrayBase::size_type i = 0; i < len; ++i) {
      lv.value = JSTypedArrayBase::polyReadMayAlloc(self.get(), runtime, i);
      auto shv = SmallHermesValue::encodeHermesValue(*lv.value, runtime);
      lv.items->set(i, shv, runtime.getHeap());
    }
    if (LLVM_UNLIKELY(
            timSort(runtime, lv.items, len, compareFn) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    if (self->attached(runtime)) {
      NoAllocScope noAlloc{runtime};
      for (JSTypedArrayBase::size_type i = 0; i < len; ++i) {
        JSTypedArrayBase::polyWriteNoAlloc(
            *self, runtime, i, lv.items->at(i).unboxToHV(runtime));
      }
    }
    ```
  - *OOM behavior note*: `ArrayStorageSmall::create` and `timSort`'s `ensureTmp` return recoverable `RangeError` (`ExecutionStatus::EXCEPTION`). Pre-existing `polyReadMayAlloc` calls `hermes_fatal` if `BigIntPrimitive` creation fails (`include/hermes/VM/JSTypedArray.h:296-308`); that behavior is unchanged.
- **All other numeric `TypedArray` kinds with `compareFn`** → compact, non-virtual, bytes-only `TypedArrayMerger` in `TypedArray.cpp`:
  - Allocation and capture (allocating `lv.items` up front; `lv_.tmp` is allocated lazily inside `TypedArrayMerger` on the first merge where `*boundaryCmp > 0`, so already-sorted inputs incur zero scratch allocation or external-memory charge; note that a scratch-allocation `RangeError` can occur after earlier comparator calls, which is permitted by ES2025):
    ```cpp
    struct : public Locals {
      PinnedValue<JSTypedArrayBase> items;
    } lv;
    LocalsRAII lraii(runtime, &lv);

    auto itemsRes = self->allocate(runtime, len);
    if (LLVM_UNLIKELY(itemsRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    lv.items = std::move(*itemsRes);
    [[maybe_unused]] auto status = JSTypedArrayBase::setToCopyOfTypedArray(
        runtime, lv.items, 0, self, 0, len);
    assert(status == ExecutionStatus::RETURNED);

    TypedArrayMerger merger(runtime, lv.items, len, compareFn);
    if (LLVM_UNLIKELY(merger.sort() == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    if (self->attached(runtime)) {
      status = JSTypedArrayBase::setToCopyOfTypedArray(
          runtime, self, 0, lv.items, 0, len);
      assert(status == ExecutionStatus::RETURNED);
    }
    ```
    Both `self->allocate` (capture) and `items_->allocate(runtime_, len_ / 2)` (lazy scratch) fail with a recoverable `RangeError` via `JSArrayBuffer::createDataBlock` (`lib/VM/JSArrayBuffer.cpp:242-271`).
  - Memory comparison by element width $w$: `1.5 * N * w` bytes (when merging; `1.0 * N * w` on already-sorted inputs) vs today's `N * w + 4 * N` bytes (`newTypedArray` + `std::vector<uint32_t>`). This is smaller for 1/2/4-byte elements and equal at 8-byte `Float64`; note that the `0.5 * N * w` scratch is accounted under Hermes's `JSArrayBuffer` external-memory budget whereas the old `std::vector<uint32_t>` was uncounted.
  - Preserves exact `JSArrayBuffer` per-buffer length limits, zero HV32 `BoxedDouble` allocations, bulk byte copy in/out, and raw NaN bit patterns (never converts elements through `HermesValue` during moves).
  - Non-virtual `TypedArrayMerger` holds `Handle<JSTypedArrayBase> items_`, `Handle<Callable> compareFn_`, `uint32_t len_`, `uint8_t byteWidth_`, and `Locals` (`tmp`, `a`, `b`, `callResult`). Its `compare(bool aInTmp, uint32_t aIdx, bool bInTmp, uint32_t bIdx)` takes buffer selectors (no raw `JSTypedArrayBase *` passed across a safepoint), reads both operands inside `NoAllocScope` via `polyReadNoAlloc`, executes `Callable::executeCall2` (propagating `EXCEPTION`), stores into `lv_.callResult`, calls `toNumber_RJS` (propagating `EXCEPTION`), and returns `(res < 0) ? -1 : (res > 0 ? 1 : 0)`:
    ```cpp
    ExecutionStatus mergeSort(uint32_t lo, uint32_t hi) {
      uint32_t n = hi - lo;
      if (n <= 1)
        return ExecutionStatus::RETURNED;
      // Floor midpoint: leftHalf = n >> 1 <= len_ / 2, fitting lv_.tmp exactly.
      uint32_t mid = lo + (n >> 1);
      if (LLVM_UNLIKELY(mergeSort(lo, mid) == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      if (LLVM_UNLIKELY(mergeSort(mid, hi) == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;

      // Cheap adaptivity: skip merge when halves are already ordered (O(n) on sorted input).
      auto boundaryCmp = compare(false, mid - 1, false, mid);
      if (LLVM_UNLIKELY(boundaryCmp == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      if (*boundaryCmp <= 0)
        return ExecutionStatus::RETURNED;

      if (LLVM_UNLIKELY(!lv_.tmp.get())) {
        auto tmpRes = items_->allocate(runtime_, len_ / 2);
        if (LLVM_UNLIKELY(tmpRes == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        lv_.tmp = std::move(*tmpRes);
      }

      uint32_t leftLen = mid - lo;
      copyBytes(true, 0, false, lo, leftLen);
      uint32_t i = 0, j = mid, d = lo;
      while (i < leftLen && j < hi) {
        auto cmp = compare(true, i, false, j);
        if (LLVM_UNLIKELY(cmp == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (*cmp > 0) {
          assert(d < j); // j - d == leftLen - i > 0
          copyBytes(false, d++, false, j++, 1);
        } else {
          // Ties take left (lv_.tmp) -> stable.
          copyBytes(false, d++, true, i++, 1);
        }
      }
      if (i < leftLen)
        copyBytes(false, d, true, i, leftLen - i);
      return ExecutionStatus::RETURNED;
    }
    ```
  - Every `copyBytes(bool dstTmp, uint32_t dstIdx, bool srcTmp, uint32_t srcIdx, uint32_t count)` re-derives `data(runtime_)` from `items_`/`lv_.tmp` handles inside `NoAllocScope` and uses `std::memmove` (handling `d < j` overlap cleanly; note `data(runtime_)` already incorporates any nonzero `byteOffset`).

## Binary Code Size and Performance Plan

Rather than relying on paper estimates, verify both **linked `hermesvm` and `hermesvmlean` Release binaries** (plus object-file breakdown on `Sorting.cpp.o`, `Array.cpp.o`, `TypedArray.cpp.o`):
- **Removed**: `SortModel`, `DirectSortModel`, `TypedArraySortModel` (3 classes + 3 vtables), `quickSort`, `doQuickSort`, `quickSortPartition`, `heapSort`, `heapFixDown`, `insertionSort`, `_less`, `_swap` exception branches, and `std::vector<uint32_t>`.
- **Added**: single non-templated `TimSort` in `Sorting.cpp` (with per-slot `writeBarrierForLargeObj` in `copyRange`/`reverse`/`insertBack`), `arrayFastPathCopyForSort`, `ArrayStorageSmall::push_back` in `readElementAt`, and the ~25-line bytes-only `TypedArrayMerger` in `TypedArray.cpp`.
- **Performance measurements (Release callgrind instruction counts against base)**:
  - `JSArray.prototype.sort` (fast path and generic path) and `toSorted` (dense, holey, and mixed `undefined` inputs): already-sorted, reverse-sorted, nearly-sorted (5% perturbed), clustered/appended runs, random objects with `compareFn`, small generic receivers (capacity 4 vs 0), and default `ToString` sort (strings, numbers, mixed).
  - `TypedArray.prototype.sort(compareFn)` across widths (`Int8Array`, `Int32Array`, `Float64Array`, `BigInt64Array`), HV32 and HV64, and sorted/random run shapes (including peak memory and allocation counts).

## Testing and Verification Plan

### 1. C++ Unit Tests (`unittests/VMRuntime/JSLibTest.cpp`)

`UNIT_TEST` is only defined on test targets, not `Sorting.cpp` (`BUCK:1887`, `include/hermes/Sema/FlowRelation.h:71`), so add no `#ifdef UNIT_TEST` symbols to `Sorting.cpp`. Test `timSort(runtime, storage, count, compareFn)` directly on `ArrayStorageSmall` with `NativeFunction::create(runtime, context, fn, name, 2)` (`include/hermes/VM/Callable.h:792-797`):

- **`SmallSortTest` (ported)**:
  - String-length stability test (`10` strings) and exhaustive `7!` permutations of 7 elements — *fails if `countRunAndMakeAscending` or `binarySort` misorders or breaks stability on small inputs.*
  - **`minRun` boundary & final-singleton observables** (`0, 1, 2, 31, 32, 33, 64, 65`):
    - Use descending-pair inputs (`[1, 0, 3, 2, ...]`) with a logging comparator:
      - `N = 31`: `computeMinRun(31) == 31` (`while (n >= 32)` does not run), so a single `binarySort` covers `[0..31)` with zero merges.
      - `N = 32`: `computeMinRun(32) == 16`, so `[0..16)` (values `0..15`) and `[16..32)` (values `16..31`) form two 16-element runs; Trim 1 probes index `16` vs index `0` (values `16` vs `0`) and trims all 16 elements (`len1 == 0`, skipping merge).
      - `N = 33`: `computeMinRun(33) == 17`, splitting the `17, 16` pair so `[0..17)` holds values `0..15, 17` and `[17..33)` holds `16, 18..32`; Trim 1 probes index `17` vs index `0` (values `16` vs `0`), later compares values `16` vs `17` (distinct from `N = 32`), and merges.
    - For a trailing singleton (`N = 65` = two ascending 32-element runs `[100..131]`, `[50..81]` plus trailing singleton `[0]`): assert `0` lands at index `0` and all 65 elements are sorted (*fails if the final singleton run is dropped instead of pushed and force-collapsed*).
- **`TimSortStabilityTest` (ported `HugeSortTest`, sized to 50,000 elements for ASan speed)**:
  - Shuffled array of index-tagged objects/numbers with 10× key duplication, verifying sortedness and lower-index-first stability — *fails if `reverse`, `binarySort`, `mergeLo`, `mergeHi`, or `gallop` violates stability.*
- **`TimSortInconsistentComparatorTest` (under ASan, with explicit test timeout)**:
  - Uniquely tagged storage (`0..N-1`) with: (a) constant `-1`, constant `0`, constant `+1` comparators; (b) `RandomLess` (`-1/0/1`); (c) deterministic mid-merge flip comparators:
    - `mergeLo` variant (`N = 64`, `minRun = 16`, `[32..63]` then `[0..31]`): calls `0..62` are run discovery (`63 = N - 1`), call `63` is Trim 1 `(0, 32)` (`maxOfs = 1`, single probe), call `64` is Trim 2 `(63, 31)` (`maxOfs = 1`, single probe), and flipping sign starting at **call `65`** exercises inconsistent decisions inside `mergeLo`.
    - `mergeHi` variant (`N = 80`, `minRun = 20`, `[20..79]` (60 elems) then `[0..19]` (20 elems)): calls `0..78` are run discovery (`79 = N - 1`), call `79` is Trim 1 `(0, 20)`, call `80` is Trim 2 `(79, 19)`, `60 > 20` selects `mergeHi`, and flipping sign starting at **call `81`** exercises inconsistent decisions inside `mergeHi`.
  - Asserts `ExecutionStatus::RETURNED` and that the output is an exact permutation of `{0..N-1}` (ASan + `ArrayStorageSmall::at` asserts catch OOB; timeout catches infinite loops).
- **Public-entry `gallop` endpoint/tie/clamp probe-trace tests** (driven through `timSort`, no `UNIT_TEST` seam needed):
  - `hint == 0, advance(0) == false`: covered by `mergeLo` Trim 1 (`run2[0] < run1[0]`), asserting first trim probe compares `(run2[0], run1[0])` and returns without probing out of bounds.
  - `hint == len - 1, advance(hint) == true`: covered by `mergeHi` Trim 2 when `run1.back() > run2.back()`.
  - **`maxOfs` clamp witness (non-power-of-two run $\ge \text{minRun}$)**: `N = 40` (`computeMinRun(40) == 20`), Run 1 = `[0..19]` (`len1 = 20`), Run 2 = `[18, 20..38]` (`len2 = 20`, strict drop `19 > 18`). Trim 1 (`gallop(18, Run1, hint=0, right=true)`) probes offsets `0, 1, 3, 7, 15` (all `<= 18`), then computes `next = 31 > maxOfs = 20` and clamps `ofs = 20` without probing `>= 20`, before binary-searching `[16, 20)` to return `19`. A logging comparator asserts this exact probe sequence. (Also covered by `N = 32` descending-pair input above, where `run2[0] = 16 > 15` probes `0, 1, 3, 7, 15` and clamps `31` to `16`.)
- **Paired scratch allocation failure**:
  - Hermes has no VM fault-injection hook to fail the second of two back-to-back `ArrayStorageSmall::create` calls deterministically, and a small `GCConfig` max heap cannot control whether a `MayFail` vs fatal allocation fails first; correctness on paired-growth OOM therefore relies on the staged-publication code in `ensureTmp` (where every `ArrayStorageSmall::create` uses `MayFail::Yes` and `timSort` exits immediately on `EXCEPTION`).

### 2. JS Lit Tests (`test/hermes/array-sort-timsort.js`, `-O` and `-O0`, plus Handle-SAN and HV32)

- **Already-sorted comparison count (exact derivation)**:
  - Materialized 1,000-element dense `JSArray` (`new Array(1000)` filled `0..999`), generic array-like object (`{length: 1000, ...}` — does not pass `arrayFastPathCheck`), and `toSorted`.
  - Assert **exactly 999** `compareFn` calls on all three. *Fails on current `quickSort`, whose recurrence $C(m) = (m - 1) + 3 + C(\lfloor(m-1)/2\rfloor) + C(\lceil(m-1)/2\rceil)$ with $C(s) = s - 1$ for $s \le 6$ (`Sorting.cpp:133-157, 216-324`) yields $C(1000) = 1002 + 3799 + 3813 = \mathbf{8{,}614}$ calls; also catches any duplicate comparison of the first pair in `countRunAndMakeAscending`.*
- **Strictly descending vs. descending-with-duplicates stability**:
  - `[{k:3,id:0},{k:2,id:1},{k:2,id:2},{k:1,id:3}]` (and 40-element descending run with duplicate pairs) preserves `id:1` before `id:2`. *Fails if `countRunAndMakeAscending` reverses on `>= 0` instead of `> 0`.*
- **2015 Timsort merge-stack invariant witness (Debug builds)**:
  - 550 elements (`computeMinRun(550) == 18`, every run $\ge 40$) built from 5 ascending runs in strictly descending disjoint key bands with lengths `[240, 160, 50, 40, 60]` (homogeneous `2×` scaling of the classic `[120, 80, 25, 20, 30]` counterexample; also verify `[480, 256, 512, 160, 96, 224]`).
  - *Fails in Debug builds on the `#ifndef NDEBUG` invariant assert at the end of `mergeCollapse()` if the `runs_[n - 2]` condition is omitted (leaving `[240, 160, 90, 60]` where `240 <= 160 + 90`).*
- **Galloping in both `mergeLo` and `mergeHi` (derived budgets + tie-breaking mutation witnesses for all 6 `gallop` call sites)**:
  - **Trim 1 tie witness**: Run 1 = `[0..19, {k:20,id:1}, 50..69]` (41 elems), Run 2 = `[{k:20,id:2}, 21..49]` (30 elems, `minRun = 18`). Strict drop (`69 > 20`); Trim 1 `gallopRight({k:20,id:2}, Run1)` advances past `{k:20,id:1}` (`k = 21`). Assert `id:1` precedes `id:2` (*catches flipping Trim 1's `right` flag*).
  - **`mergeLo` fixture (`N = 320`, `minRun = 20`)**:
    - Run 1 (`120` ascending elements): `[20..48, {k:49,id:1}]`, `[{k:120,id:1}, 121..149]`, `[{k:220,id:1}, 221..249]`, `[320..348, {k:349,id:1}]`.
    - Run 2 (`200` ascending elements): `[10..19, {k:49,id:2}, 50..88]`, `[{k:120,id:2}, 150..198]`, `[{k:220,id:2}, 250..298]`, `[300..348, {k:349,id:2}]`.
    - Strict drop at boundary (`349 > 10`), both runs $\ge 20$ → discovery takes exactly `319 = N - 1` calls; Trim 1 returns `0` (`10 < 20`, 1 call); Trim 2 trims `{k:349,id:2}` (`len2 = 199`); `120 <= 199` selects `mergeLo`.
    - Tie-breaking witnesses: Trim 2 decides `{k:349,id:1}` before `{k:349,id:2}`; inner `k1` (`gallopRight` of `{k:49,id:2}` in `tmp` after `10..19` triggers galloping) decides `{k:49,id:1}` before `{k:49,id:2}`; inner `k2` (`gallopLeft` of `{k:120,id:1}` and `{k:220,id:1}` in `arr`) decides `id:1` before `id:2`. Flipping `right` on Trim 2, `k1`, or `k2` reverses the corresponding pair.
    - Budget: linear merge would take `~318` merge calls; galloping takes roughly `110–163` post-discovery calls (including trims). Assert `totalCalls - 319 < 200`.
  - **`mergeHi` fixture (`N = 320`, `minRun = 20`)**:
    - Run 1 (`200` ascending elements): `[10..58, {k:59,id:1}]` (50), `[110..158, {k:159,id:1}]` (50), `[210..258, {k:259,id:1}]` (50), `[{k:310,id:1}, 311..358, {k:359,id:1}]` (50).
    - Run 2 (`120` ascending elements): `[0..9, 60..87]` (38), `[{k:159,id:2}, 160..188]` (30), `[{k:259,id:2}, 260..280]` (22), `[281..308, {k:310,id:2}, {k:359,id:2}]` (30).
    - Strict drop at boundary (`359 > 0`), both runs $\ge 20$ → discovery takes exactly `319 = N - 1` calls; Trim 1 returns `0` (`0 < 10`, 1 call); Trim 2 trims `{k:359,id:2}` (`len2 = 119`); `200 > 119` selects `mergeHi`.
    - Tie-breaking witnesses: after 7 wins from `arr` (`358..352 > 310`), inner `k1` (`gallopRight` of `tmp[end2-1] = {k:310,id:2}` in `arr`) stops after `{k:310,id:1}`, placing `{k:310,id:2}` to its right (*catches flipping `mergeHi` `k1`'s `right` flag*); inner `k2` (`gallopLeft` of `arr[end1-1] = {k:259,id:1}` in `tmp` ending with `{k:259,id:2}, 260..308`) stops at `{k:259,id:2}`, moving `{k:259,id:2}` to the right of `{k:259,id:1}` (*catches flipping `mergeHi` `k2`'s `right` flag*); same for `{k:159}`.
    - Budget: linear merge would take `~318` merge calls; galloping takes roughly `91` post-discovery calls (including trims). Assert sortedness, `id:1` before `id:2` for `159, 259, 310, 359`, and `totalCalls - 319 < 200`.
- **Reuse-time `lv_.tmpKeys` allocation fixture (`N = 96`, `minRun = 24`)**:
  - `R1`: 32 ascending strings `"b00".."b31"`.
  - `R2`: 32 ascending strings `"a00".."a31"` (drop `"b31" > "a00"`).
  - `R3`: `""` (drop `"a31" > ""` using strings only — `keys` remains null during `R1`/`R2` discovery and first merge!) followed by 31 numbers `10..40` (ascending as strings `"10".."40"`).
  - Trace: `R1`+`R2` merge allocates 32-slot `lv_.tmp` with `keys == null`; `R3` discovery compares `""` with `10` and creates `lv_.keys`; final `mergeForceCollapse` runs `mergeHi(64, 32)` reusing `tmp` (`needed = 32 <= oldSize = 32`) and allocating `lv_.tmpKeys` of size 32. *Fails (null deref / wrong sort) if `ensureTmp`'s reuse branch omits `tmpKeys` allocation.*
- **Default sort observability**:
  - Count `toString` calls on objects (must run on every comparison, never cached) vs primitives; verify left-to-right `ToString(a)` before `ToString(b)` and short-circuiting when `ToString(a)` throws; verify `Symbol` element throws `TypeError` leaving receiver unchanged.
- **`undefined` partitioning and hole semantics across all paths**:
  - Fast-path `sort`: materialize full dense arrays then `delete` in-range slots (guaranteeing `beginIndex == 0 && elemCount == len`), covering `[, undefined, ]` and `[undefined, 2, , 1]`; verify `compareFn` never receives `undefined` and holes move to the end (`!(k in arr)`).
  - Generic `sort`: sparse object `{1: undefined, 5: 1, 3: 2, length: 7}`, getter returning `undefined` that adds a new index `6` (verifying `readElementAt` still returns `desc.flags.accessor == true` to trigger key recollection), inherited indexed accessor, and `Proxy` trap trace confirming `SKIP-HOLES`.
  - `toSorted`: fast path (dense, holey, mixed `undefined`) and slow path (sparse array-like with getters and `Proxy` confirming `READ-THROUGH-HOLES`), asserting `Object.hasOwn(res, k)` is `true` for every trailing `undefined` slot.
- **Reentry, exceptions, and GC**:
  - Guarded same-receiver re-entrant `.sort()` inside `compareFn`: outer success writes back outer's original snapshot; outer throw preserves inner sort's mutations.
  - Exceptions mid-merge (after `tmp` is live): `compareFn` throws, and `compareFn` returns `{valueOf() { throw ... }}` — receiver untouched.
  - Write-back exception: receiver with setter at index 0 (succeeds) and throwing setter at index 1 — index 0 write remains, index 2+ untouched.
  - Moving GC mid-merge & Hades large-object barrier (C++ unit test in `JSLibTest.cpp` + lit under `HERMESVM_SANITIZE_HANDLES=1`):
    - Under `HERMESVM_SANITIZE_HANDLES=1` with `-gc-sanitize-handles=1` (forcing young-gen collection on allocations), verify `runtime.getHeap().getNumGCs()` increases *while `lv_.tmp` is live* during a merge of pointer-bearing strings/objects and output remains intact.
    - For the Hades large-object write barrier (`relocationWriteBarrierForLargeObj`, `include/hermes/VM/HadesGC.h:1599-1616`, skipped under `HERMESVM_SANITIZE_HANDLES != 0` where every allocation promotes young objects):
      1. Allocate an `ArrayStorageSmall` with `count > ArrayStorageSmall::capacityForAllocationSize(GC::maxNormalAllocationSize())` (`HadesGC.h:104-107`, `:206-208`, `ArrayStorage.h:102` `CanBeLarge::Yes`), verify `!gc.inYoungGen(arr)` (large-object space).
      2. Populate run 1 (`[0..count-32)`) and run 2 (`[count-32..count)`) with ascending values (keeping run 2 small — 32 elements — so `mergeHi`'s `ensureTmp(32)` does not trigger a young-gen GC), then run a full `runtime.collect("clean")` so every card of `arr` starts clean and prior objects are promoted out of young gen.
      3. Allocate a fresh young-gen `StringPrimitive` (verified `gc.inYoungGen(str)`) whose sort key is smaller than every element in run 1, and store it at the start of run 2 (`arr[count - 32]`, leaving card 0 covering `arr[0]` clean before `timSort`).
      4. Run `timSort` so `mergeHi` writes the young-gen string into `arr[0]` (a previously clean destination card). Assert `gc.inYoungGen(arr->at(0).getString(runtime))` is **still true** immediately after `timSort` and before the minor GC.
      5. Run a **minor GC** via `runtime.getHeap().collectWithOptions("test", GCBase::GCOptions{.type = GCBase::GCType::Minor})` (`lib/VM/gcs/HadesGC.cpp:1739-1760`, `include/hermes/VM/GCBase.h:252-278`) — which evacuates young gen using only remembered-set cards — and verify `arr[0]` was forwarded and still equals the original string. (*Fails if `copyRange` moves slots without a large-object write barrier, e.g., raw `memmove` or `setNoBarrier`.*)
- **`TypedArray.prototype.sort(compareFn)`**:
  - Invalid comparator and initially detached TypedArray at `len == 0` and `len == 1` (verifies validation runs before `len <= 1` early exit).
  - Nonzero `byteOffset` view (`new Float64Array(buf, 8, n)`).
  - Both `BigInt64Array` and `BigUint64Array` with distinct values comparing equal (proving stability) under Handle-SAN.
  - Buffer detachment inside `compareFn` and inside comparator result `valueOf()`, asserting subsequent comparisons still run on the captured snapshot and write-back is skipped cleanly.
  - Comparator throwing mid-merge leaves TypedArray untouched; guarded same-receiver re-entrant `.sort()`.
  - *Hermes-specific float-byte test*: `Float16Array` / `Float32Array` / `Float64Array` with distinct NaN bit payloads (read/written via aliased `Uint16`/`Uint32`/`BigUint64` views) and a tie-group comparator, asserting exact NaN payload preservation and `-0`/`+0` ordering.

### 3. Build & Suite Gates
- ASan+Debug (`-O1`) `check-hermes` + `HermesUnitTests`.
- HV32 (`-DHERMESVM_HEAP_HV_MODE=HEAP_HV_PREFER32`) + `HERMESVM_SANITIZE_HANDLES=1` on sort unit + lit tests.
- `buck2 build fbsource//xplat/static_h:HermesUnitTestsApple` (macOS/Apple warning check).
- `test262` `Array/prototype/sort`, `Array/prototype/toSorted`, `TypedArray/prototype/sort`.
