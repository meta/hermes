# Boot Trims, Hades Side, Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a runtime that never collects the old generation creates no
Hades background thread.

**Architecture:** `HadesGC::Executor` starts its thread on the first
task instead of in its constructor.

**Tech Stack:** C++17 (lib/VM/gcs), GTest, lit.

**Spec:** doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, section
"### Task 18: Boot trims, Hades side"; measurements in dz 01a26bb9-495c
("Candidate changes" 3, 4 and 5).

Read the spec section, dz 01a26bb9-495c and `DESIGN-PRINCIPLES.md`
before your task. Paths are relative to
`/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`, `git reset
--hard` or `git clean`; stage files by exact path; never push; never
bump `BYTECODE_VERSION`. Invoke `gc-safe-coding` before editing VM C++.

## Decisions taken here

- **The spec's JSI item (finalize host-function contexts inline when the
  finalizer executor has no thread) is not done.** Finalizers run through
  `SerialExecutor` on a thread wrapped by the embedder's configured
  `ThreadRunner` (API/hermes/hermes.cpp:255-295, :318), which React
  Native Android uses to attach the thread to the JVM so destructors can
  release JNI references. Running them inline would bypass that runner
  on whatever thread destroys the runtime, an embedder contract change;
  dz 01a26bb9-495c also notes it affects teardown only, not the React
  Native startup metric.
- **The Hades thread starts on the first task.** `Executor::add`
  (lib/VM/gcs/HadesGC.cpp:1186-1191) creates the thread under `mtx_` if
  it does not exist; `worker()` takes `mtx_` before running a task, so
  everything the creating thread did happens before the first task.
  `getThreadId()` returns `std::thread::id{}` before the thread exists,
  so `calledByBackgroundThread()` (:2448-2453) answers false on every
  thread, which is right: no background thread exists.
- **The spec's mark-bit item is not done.** The segment constructor
  already zero-fills the mark bits (`Contents` is placement-constructed,
  lib/VM/gcs/AlignedHeapSegment.cpp:47, and `BitArray`'s constructor
  zeroes every word, include/hermes/ADT/BitArray.h:114-121), so skipping
  Hades's `set()` (HadesGC.cpp:3648) would remove only a second fill of
  pages already touched: a few microseconds of memset per segment, not
  the page faults dz 01a26bb9-495c counted. Saving the faults would need
  the constructor to skip its fill, which relies on the storage provider
  returning zeroed memory for every segment, a new invariant; and the
  young generation's bits must stay all set (HadesGC.cpp:2933-2935,
  :2997). Not worth it for this gain.

## Global Constraints

- No behaviour change except which thread exists when: collections,
  finalizers, heap snapshots, sampling and debugger behave as before.
- GC lit tests also run on Release binaries (HV32 Release changes the
  collection schedule).
- Code style per CLAUDE.md: 80 columns, doc comments on every
  declaration.
- Unit tests in unittests/VMRuntime; lit via
  `/tmp/claude-1000/ibexgaps/lit.sh <build> <tests>`.

## Review Focus

1. The first old-generation collection starts the thread and the
   collection completes; later collections reuse it. Task 1 tests.
2. `calledByBackgroundThread()` and every assertion using it before the
   thread exists. Task 1 audit.
3. Runtime destruction with no thread ever started: no join of a
   non-joinable thread, no lost task. Task 1 test.
4. Incremental (non-concurrent) GC builds (`kConcurrentGC` false, e.g.
   32-bit or `HERMESVM_ALLOW_CONCURRENT_GC=0`,
   include/hermes/VM/GCConcurrency.h:25-32): the executor is null and
   nothing changes. Task 1.

---

### Task 1: Start the Hades thread on the first task

**Files:**
- Modify: `lib/VM/gcs/HadesGC.cpp` (`class HadesGC::Executor`
  :1174-1221; its construction :1450-1451; `calledByBackgroundThread`
  :2448-2453), `include/hermes/VM/HadesGC.h` if a test accessor is
  needed, a unittests/VMRuntime test.

**Interfaces:**
- `Executor` keeps its API (`add`, `getThreadId`); the constructor no
  longer starts the thread; `add` starts it if needed, under `mtx_`; the
  destructor joins only if it was started. Test-only (Debug builds, as
  the other test hooks): `bool HadesGC::hasBackgroundThreadForTests()
  const`, and three atomic counters kept by the executor, threads
  started, tasks enqueued and tasks completed, read by `HadesGC` test
  accessors without taking `gcMutex_`.

- [ ] **Step 1: Unit tests**, the thread expectations under
  `kConcurrentGC` (in a non-concurrent build the accessors report no
  thread throughout and the tests check only that collections
  complete): a fresh runtime that only allocates in the young generation
  has no background thread and 0 threads started; an asynchronous major
  collection (the API `CollectWithGCOptionsMajorAsync` uses,
  GCBasicsTest.cpp:993) starts the thread (1 thread started); the test
  then waits, bounded by a timeout and without holding `gcMutex_`, until
  the tasks-completed counter grows, and finishes the collection through
  a synchronous `collect` (which takes the lock itself, and may queue a
  task of its own); the test then waits, bounded, until tasks completed
  equals tasks enqueued (the queue is drained) and records that count as
  the baseline; a second asynchronous major collection must raise tasks
  completed above the baseline, again waiting until completed equals
  enqueued, while threads started stays 1 and the thread id is
  unchanged; a runtime destroyed with no thread ever started is
  destroyed cleanly (ASan, no hang).
- [ ] **Step 2: Run; expected: fail (the thread exists from the start;
  no accessor).**
- [ ] **Step 3: Audit** every use of `backgroundExecutor_`,
  `getThreadId()` and `calledByBackgroundThread()` (HadesGC.cpp,
  HadesGC.h:261-599, GCBase) for the state "no thread yet"; write the
  list into the report with the conclusion for each.
- [ ] **Step 4: Implement.**
- [ ] **Step 5: Tests pass; the GC lit tests (test/gc, test/hermes
  tests that depend on collection timing: the test/hermes tests named
  *gc*, *weak*, *finaliz*) on cmake-build-asan, cmake-build-release and
  cmake-build-release-hv32; the full HermesVMRuntimeTests on
  cmake-build-asan; and the new unit tests plus HermesVMRuntimeTests on a
  non-concurrent build: configure `cmake-build-noconc` (Debug,
  `-DHERMESVM_ALLOW_CONCURRENT_GC=OFF`, CMakeLists.txt:183) and build
  `HermesVMRuntimeTests` there.**
- [ ] **Step 6: Measure** boot: `perf stat -r 200 -e
  task-clock,cycles,page-faults,context-switches` on `hvm boot.hbc`
  (boot-empty.js compiled by the same build's `hermesc -O
  -Xes6-block-scoping -emit-binary`) before and after, and the thread
  count of a boot run (e.g. `strace -f -e trace=clone,clone3`): report.
- [ ] **Step 7: Mutations:** start the thread in the constructor again
  (the no-thread test fails); `add` that enqueues without starting the
  thread (the tasks-completed wait times out and the test fails); start
  a new thread on every `add` (threads started exceeds 1; observed 3,
  since the synchronous `collect` queues a task too).
- [ ] **Step 8: Commit.**

### Task 2: Gate and issues (controller)

- [ ] **Step 1: `check-hermes`** on cmake-build-asan,
  cmake-build-release, cmake-build-release-hv32, cmake-build-boxed.
- [ ] **Step 2: Boot** (base tree at the commit before Task 1): `perf
  stat -r 200 -e task-clock,cycles,page-faults,context-switches` on `hvm
  boot.hbc`, each build with its own hermesc.
- [ ] **Step 3: Octane and React** (`gate.py -r 9`) within spread.
- [ ] **Step 4: Record** on dz 01a26bb9-495c; mark roadmap Task 18 done
  with the two dropped items and why; commit.
