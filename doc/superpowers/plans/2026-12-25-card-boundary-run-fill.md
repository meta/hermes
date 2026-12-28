# Card Boundary Table Filled in Runs, Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `CardBoundaryTable::updateBoundaries` writes the entries of a
cell that covers many cards with a few `memset` calls instead of one
loop iteration per card, and the table it produces does not change.

**Architecture:** after the first crossed card, the entries are runs of
1, 2, 4, ... equal values; the function computes how many entries
remain and fills run by run.

**Tech Stack:** C++17 (lib/VM/gcs), GTest.

**Spec:** doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, section
"### Task 22: Card boundary table filled in runs" (the measurements that
justify the change are there).

Read the spec section and `DESIGN-PRINCIPLES.md` before your task. Paths
are relative to `/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`,
`git reset --hard` or `git clean`; stage files by exact path; never
push. Invoke `gc-safe-coding` before editing VM C++.

## Global Constraints

- The table is byte-identical to today's for every `[start, end)`; the
  function's signature, preconditions and behaviour
  (include/hermes/VM/CardBoundaryTable.h:86-98) do not change. One
  postcondition's wording is corrected, see Task 1 Step 3.
- Locking does not change, and filling with `memset` adds no
  requirement: every writer and every reader of the table outside
  slow-debug checks already runs with `gcMutex_` held, so no thread sees
  a cell's entries half written, with the loop or with `memset`.
  Writers, all through `setCellHead`: old-generation allocation
  (`allocLongLived` asserts the mutex, lib/VM/gcs/HadesGC.cpp:2734;
  `OldGen::alloc` :2747-2759 carves at :2753 or calls `allocSlow`,
  which asserts at :2768, carves through `search` at :2895, and reaches
  :2782 and, through `addSegment` :3779, `addCellToFreelist` :109); evacuation into the old generation (:565,
  from `youngGenEvacuateImpl`, called at :3074 and :3076) and
  `promoteYoungGenToOldGen` (:3245 and, through `addSegment` :3251,
  :109; called at :3060), all inside `youngGenCollection`, which asserts
  the mutex at :3016; the
  sweeper (`sweepNext` asserts at :1310 and reaches :1392 and
  `addCellToFreelistFromSweep` :157), on the background thread or the
  mutator. Readers: `getFirstCellHead` in the dirty-card scan (:3330,
  :3419, called from `scanDirtyCards`, which `youngGenEvacuateImpl`
  calls at :2966). The slow-debug readers are `verifyCardTable`, which
  asserts it is inside a collection (:4077, :4119-4121), and
  `findObjectContaining` in the write-barrier assertion, which runs only
  when the GC is not concurrent (:3945-3955).
- A cell that crosses one card boundary writes one entry and makes no
  call, as today.
- Sizes in tests come from `CardBoundaryTable::kCardSize`,
  `kBoundaryArraySize` and the segment's limits, not from constants:
  `HERMESVM_LOG_HEAP_SEGMENT_SIZE` is configurable (CMakeLists.txt:179).
- Code style per CLAUDE.md: 80 columns, doc comments on every
  declaration, `clang-format` on changed lines.
- Commit messages: title <= 72 columns, code in ``` fences, trailer
  `Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>`.

## Review Focus

- A cell that ends at the end of the segment: the returned boundary's
  index is `kBoundaryArraySize`, one past the table, and nothing is
  written there. Test in Task 1 (the whole-segment range).
- A cell whose end is not on a card boundary: the card that holds its
  last bytes still gets an entry if the cell covers that card's start.
  Test in Task 1 (ranges with a tail of `HeapAlign`).
- A cell whose end is on a card boundary: the card that starts at `end`
  belongs to the next cell and must not be written. Test in Task 1 (the
  sentinel after each range).
- A cell that crosses exactly one boundary: no run is filled, and no
  `memset` of length 0 or 1 past the entry happens. Test in Task 1 (the
  one-card ranges, with the sentinel).
- Run lengths at the powers of two: a cell that covers 2^k and 2^k + 1
  cards ends a run exactly or starts the next with one entry. Test in
  Task 1 (ranges of 2, 3, 4, 5, 8, 9, 16, 17, 1024 and 1025 cards where
  the segment is large enough).

---

### Task 1: Fill the runs with memset

**Files:**
- Modify: `lib/VM/gcs/CardBoundaryTable.cpp:24-68`
- Modify: `include/hermes/VM/CardBoundaryTable.h:162` (the second
  `private:` label), `:97` (one postcondition's wording)
- Test: `unittests/VMRuntime/CardObjectBoundaryNCTest.cpp`

**Interfaces:**
- Consumes: `CardBoundaryTable::Boundary` (private constructor
  `Boundary(size_t index, const char *address)`, CardBoundaryTable.h:56;
  `CardBoundaryTable` is its friend, :40), `encodeExp`
  (CardBoundaryTable.h:220-222), `kCardSize`, `kLogCardSize`.
- Produces: no new interface. In `UNIT_TEST` builds `boundaries_` and
  `encodeExp` become accessible to tests.
- Other users of the header and the table, none affected:
  `AlignedHeapSegment.h` holds the table and wraps it (:177, :397-398,
  :804-821, :909-912); `HadesGC.cpp` uses it only through those
  wrappers; `CardTableNCTest.cpp` and `GCBasicsTest.cpp` use only
  `kCardSize` and `kLogCardSize`. Nothing in lib/VM/JIT, lib/BCGen or
  the Static Hermes runtime names the table (a search of lib, include,
  API and unittests for `CardBoundaryTable`, `boundaryTable_`,
  `setCellHead`, `getFirstCellHead` and `firstObjForCard` finds only the
  files above, plus the generated wasm2c sources under
  API/hermes_sandbox/external, which are a compiled copy of an earlier
  tree and change only when the sandbox is regenerated). Jumbo segments
  do not use the table (CardBoundaryTable.h:33-35, HadesGC.cpp:2711).

- [ ] **Step 1: Make the table readable from the unit test**

`unittests/CMakeLists.txt:16` defines `UNIT_TEST` for every test target,
and the header already opens its private section with
`#ifndef UNIT_TEST` / `private:` / `#endif` (CardBoundaryTable.h:124-126)
so that tests can call `addressToIndex` and `indexToAddress`. Delete the
second, unconditional ` private:` label (:162, before the comment
"Computing the lowLim and hiLim of the segment owning \p addr") so the
members after it (`storageStart`, `storageEnd`, `encodeExp`,
`decodeExp`, `isCardAligned`, `boundaries_`) follow the first label.
Access in non-test builds does not change.

- [ ] **Step 2: Write the test, and see it pass on the unmodified function**

The table does not change, so this test passes before and after the
change; it is the proof that the new code writes what the old loop
wrote. Step 5 shows it can fail.

Add to the fixture in `CardObjectBoundaryNCTest.cpp`:

```cpp
  /// Describe [start, end) in the table and check every entry written,
  /// the boundary returned, and that the entries just before and after
  /// the range are not written. \pre [start, end) crosses a card boundary
  /// that is not the table's first entry.
  void checkRange(const char *start, const char *end) {
    SCOPED_TRACE(
        testing::Message() << "start offset " << (start - segment.lowLim())
                           << " size " << (end - start));
    CardBoundaryTable &table = segment.cardBoundaryTable();
    CardBoundaryTable::Boundary b = table.nextBoundary(start);
    ASSERT_LT(b.address(), end);
    const size_t first = b.index();
    const char *firstAddr = b.address();
    // The cards that start in [firstAddr, end), counted by stepping card
    // by card, independently of the arithmetic in updateBoundaries.
    // nextBoundary(end) is not used: at the end of the segment its
    // address is one segment past \p end.
    size_t count = 0;
    for (const char *a = firstAddr; a < end; a += CardBoundaryTable::kCardSize)
      ++count;
    const size_t lastIndex = first + count;
    const char *lastAddr = firstAddr + count * CardBoundaryTable::kCardSize;
    // Poison the range and one entry on each side of it, so that an entry
    // that is not written, or one written outside the range, is seen.
    const int8_t kPoison = 0x55;
    const bool hasSentinel = lastIndex < CardBoundaryTable::kBoundaryArraySize;
    ASSERT_GT(first, 0u);
    for (size_t i = first - 1; i < lastIndex + (hasSentinel ? 1 : 0); ++i)
      table.boundaries_[i] = kPoison;

    table.updateBoundaries(&b, start, end);

    EXPECT_EQ(lastIndex, b.index());
    EXPECT_EQ(lastAddr, b.address());
    EXPECT_EQ((firstAddr - start) >> LogHeapAlign, table.boundaries_[first]);
    // The entry at distance d >= 1 from the first crossed card holds
    // exponent floor(log2(d)): one entry with 0, two with 1, four with 2...
    int8_t exp = 0;
    for (size_t d = 1; d < count; ++d) {
      if (d == (size_t{2} << exp))
        ++exp;
      ASSERT_EQ(CardBoundaryTable::encodeExp(exp), table.boundaries_[first + d])
          << "distance " << d;
    }
    for (size_t d = 0; d < count; ++d) {
      ASSERT_EQ(
          reinterpret_cast<const GCCell *>(start),
          table.firstObjForCard(segment.lowLim(), segment.hiLim(), first + d))
          << "distance " << d;
    }
    EXPECT_EQ(kPoison, table.boundaries_[first - 1]);
    if (hasSentinel)
      EXPECT_EQ(kPoison, table.boundaries_[lastIndex]);
  }
```

and the test:

```cpp
TEST_F(CardObjectBoundaryNCTest, ExactEntriesForRanges) {
  const size_t kCard = CardBoundaryTable::kCardSize;
  // Card-aligned address a few cards into the allocation region.
  // The smallest ranges below need eight cards of allocation region.
  ASSERT_GE(segment.hiLim() - segment.start(), ptrdiff_t(8 * kCard));
  const char *base = nextBoundary(segment.start() + 3 * kCard).address();
  const size_t maxCards = (segment.hiLim() - base) / kCard - 2;
  // A range that crosses exactly one boundary.
  checkRange(base - HeapAlign, base + HeapAlign);
  checkRange(base, base + HeapAlign);
  for (size_t startOff : {size_t{0}, size_t{HeapAlign}, kCard - HeapAlign}) {
    for (size_t numCards :
         {1u, 2u, 3u, 4u, 5u, 8u, 9u, 16u, 17u, 1000u, 1024u, 1025u}) {
      if (numCards > maxCards)
        continue;
      for (size_t tail : {size_t{0}, size_t{HeapAlign}}) {
        const char *start = base + startOff;
        checkRange(start, start + numCards * kCard + tail);
      }
    }
  }
  // To the end of the segment: the last index is one past the table.
  checkRange(segment.start(), segment.hiLim());
  checkRange(base + HeapAlign, segment.hiLim());
}
```

Note what the ranges cover: with `startOff == 0` the first crossed card
starts at `start` and its entry is 0; with `tail == 0` and
`startOff == 0` the end is on a card boundary and the sentinel is the
card that starts at `end`.

Run on the unmodified `updateBoundaries` (Step 1's header edit only):

```bash
cmake --build cmake-build-asan --target HermesVMRuntimeTests
cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests \
  --gtest_filter='CardObjectBoundaryNCTest.*'
```

Expected: all `CardObjectBoundaryNCTest` tests pass, the new one
included. If the new test fails here, the test's expectation is wrong,
not the code: fix the test.

- [ ] **Step 3: Replace the loop**

In `CardBoundaryTable::updateBoundaries`, keep the assertions and the
first-card write (`boundaries_[boundary->index()] = ...;
boundary->bump();`, CardBoundaryTable.cpp:44-46). Replace everything
after it (the comment and the `while` loop, :48-67) with:

```cpp
  // The cards after the first use a logarithmic scheme: one card gets
  // -1, two get -2, four get -3, etc., where each negative value k
  // indicates that we should go backwards by 2^(-k - 1) cards, and
  // consult the table there. Most cells are smaller than a card and end
  // here.
  if (boundary->address() >= end)
    return;
  // The number of cards that start in [boundary->address(), end).
  size_t remaining =
      (end - boundary->address() + kCardSize - 1) >> kLogCardSize;
  size_t index = boundary->index();
  *boundary =
      Boundary(index + remaining, boundary->address() + remaining * kCardSize);
  // Fill run by run: a free cell that covers most of a segment has
  // thousands of entries in about a dozen runs. 7 bits of exponent
  // handle any object size, so the int8_t cannot overflow.
  int8_t currentExp = 0;
  size_t runLength = 1;
  do {
    size_t n = std::min(runLength, remaining);
    std::memset(boundaries_ + index, encodeExp(currentExp), n);
    index += n;
    remaining -= n;
    ++currentExp;
    runLength *= 2;
  } while (remaining != 0);
```

Add `#include <cstring>`. The new boundary is computed from the old
one, as the loop did by bumping: when `end` is the end of the segment
the function leaves `{kBoundaryArraySize, end}`, while
`nextBoundary(end)` returns `{kBoundaryArraySize, end +
kSegmentUnitSize}`, because its `storageStart(level)`
(CardBoundaryTable.h:211-217, :164-167) rounds `end` down to itself.
The header's `\post *boundary == nextBoundary(end)` (:97) is therefore
false at the end of the segment, today and after the change. Replace
that line with:

```cpp
  /// \post *boundary is the first card boundary at or after \p end. This
  ///   is nextBoundary(end), unless \p end is the end of the segment,
  ///   where its index is one past the table and its address is \p end.
```

- [ ] **Step 4: Run the tests**

```bash
cmake --build cmake-build-asan --target HermesVMRuntimeTests
cmake-build-asan/unittests/VMRuntime/HermesVMRuntimeTests \
  --gtest_filter='CardObjectBoundaryNCTest.*:*CardTableNCTest.*:AlignedHeapSegmentTest.*'
```

Expected: all pass.

- [ ] **Step 5: Mutations**

Apply each mutation alone to the new code, rebuild, run
`--gtest_filter='CardObjectBoundaryNCTest.ExactEntriesForRanges'`,
record the failing assertion, and revert. Each must fail:

1. Remove `runLength *= 2;` (every run has one entry): the entry at
   distance 3 holds exponent 2, not 1.
2. Remove `+ kCardSize - 1` from `remaining`: with a tail of
   `HeapAlign`, the returned boundary's index is one short (the first
   failure, since the boundary is computed from `remaining`), and the
   last entry stays poisoned.
3. Use `remaining + 1` as the count of entries to fill (keep the
   boundary computation): the sentinel is overwritten.
4. Remove the `*boundary = Boundary(...)` assignment: the returned
   boundary's index is wrong.
5. Remove `++currentExp;`: the entry at distance 2 holds exponent 0.
6. Add `boundaries_[boundary->index() - 1] = 0;` before the first
   card's write: the entry before the range is overwritten, and only
   that check fails.

- [ ] **Step 6: check-hermes on the ASan build**

```bash
cmake --build cmake-build-asan --target check-hermes
```

Expected: no failure other than the expected ones (the controller's
last run of this tree reported 5171 passed and 6 expectedly failed).
This tree is a single-configuration Ninja build of type Debug with
`HERMES_SLOW_DEBUG` on (cmake-build-asan/CMakeCache.txt:
`CMAKE_GENERATOR:INTERNAL=Ninja`, `CMAKE_BUILD_TYPE:STRING=Debug`,
`HERMES_SLOW_DEBUG:BOOL=ON`; CMakeLists.txt:585-588 defines the macro
for Debug configurations, and its compile commands in build.ninja carry
`-DHERMES_SLOW_DEBUG`), so its checks verify every old-generation
segment's table before and after each young-generation collection
(lib/VM/gcs/HadesGC.cpp:3027-3030, :3165-3168, :4119-4121).

- [ ] **Step 7: Commit**

```bash
git add lib/VM/gcs/CardBoundaryTable.cpp \
  include/hermes/VM/CardBoundaryTable.h \
  unittests/VMRuntime/CardObjectBoundaryNCTest.cpp
git commit
```

Title: `Hades: fill the card boundary table in runs`.

### Task 2: Other builds and measurements (run by the controller)

These jobs are long or need a quiet machine, so the controller runs
them, not a subagent.

- [ ] **Step 1: check-hermes** on `cmake-build-release`,
  `cmake-build-release-hv32` and `cmake-build-boxed`; the
  `CardObjectBoundaryNCTest` tests under qemu in `cmake-build-arm64` if
  that tree builds the unit tests, else a GC-heavy script (Octane splay)
  there.
- [ ] **Step 2: Runtime creation.** `/tmp/claude-1000/ibexgaps/rt/warm.sh`
  with the `hvm` of before and after, HV64 and HV32. Expected on HV64:
  about 1.385M -> 1.249M instructions per runtime.
- [ ] **Step 3: Running programs.** Fixed-work instruction counts
  (Octane with `doDeterministic: true`) for splay and earley-boyer, and
  one React benchmark (relay-feed-long), before and after; the share of
  `updateBoundaries` in a `perf record` of splay after the change.
  Expected: instructions down by about the shares in the spec section
  (splay about 0.5%), none up.
- [ ] **Step 4: Gate.** `/tmp/claude-1000/ibexgaps/gate.py` with the
  binaries of before and after, 9 rounds with the build order rotated
  and samples gated on other-CPU load (the script does both), Octane
  and React, interpreter and JIT, spreads reported. Expected: within
  spread.
- [ ] **Step 5: Record.** Mark Task 22 done in the roadmap with the
  measured numbers, comment on dz 01a26bb9-495c, and commit both with
  the code.
