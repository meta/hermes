# Settled Types in Flow's completeForwardType Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `DeclareScopeTypes::completeForwardType` stops re-walking types
whose completion is over, so a type graph whose levels share nested types
costs linear time instead of exponential, with identical results.

**Architecture:** The walk keeps a set of settled types. A visit returns at
once for a settled type. A visit settles its type when its own completion
deferred nothing, every visit below it did the same, and no edge below it
reached a type still on the path above it; the types below it that waited on
such an edge (members of its strongly connected region) settle with it, as
Tarjan's algorithm closes a component. Everything else is walked again, as
now.

**Tech Stack:** C++17 (Hermes conventions), llvh ADT, lit.

**Spec:** dz issue `01a28b21-2fde`,
`xplat/static_h/dz/issues/01a28b21-2fde-7d24-bd38-3c758d3b84e3.md` (no
design doc; its "Fix" paragraph and the owner's direction "settle results per
strongly connected component, keep results identical, and prove it"). Since
`[SH]: Partition Flow union arms by whether they reach a cycle` deleted
`FindLoopingTypes`, the issue is reduced to `completeForwardType` (the
issue's log says so). Model for the proof: the differential checks of
`2026-12-17-flow-forward-type-work-stack.md` and
`2026-12-19-flow-structural-type-hash.md`.

All paths below are relative to `xplat/static_h`. Line numbers are at
`8e480d948648`.

## Global Constraints

- Results must not change: for every input, stdout, stderr and exit status
  of `-typed -dump-sema`, `-typed -O0 -dump-ir` and `-typed -O -dump-ir` are
  byte-identical to the parent's (`8e480d948648`). The visits that still
  happen happen in the same order as before; only visits of settled types
  are cut short.
- A skipped visit must be one whose full walk would change nothing: no
  `Type::info`, union, specialization, alias resolution, forward
  instantiation, temporary class, error or alias-expansion counter.
- When in doubt, do not settle: a type left unsettled is walked as now and
  costs only time.
- No recursion on the C++ stack; the walk stays on `completeFrames`.
- Builds outside EdenFS: `B=$(mktemp -d /tmp/hermes-build-<purpose>-XXXXXX)`;
  clang (`-DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par`), `-DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`; ASan Debug by default
  (`-DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS=-O1
  -DCMAKE_C_FLAGS=-O1`); `ninja -j24` at most, lit with `LIT_OPTS=-j16`; one
  heavy job at a time; never `ulimit -s unlimited`.
- Commit by explicit paths; never touch the untracked
  `dz/issues/01a15744-…md` and `dz/issues/01a170fe-…md`. CLAUDE.md
  conventions (80 columns, a doc comment on every declaration, members
  `name_` where the class already uses it; `DeclareScopeTypes` members have
  no suffix, so follow it).

## The rule (what Task 1 implements)

A type settles when its whole region of the walk ran without an event and a
fresh visit of it would do nothing by itself; settled types are forgotten at
the next event.

**Events.** `DeclareScopeTypes` gets a counter `epoch`, incremented before
the write by each of these steps. They are all the steps of the walk that
write state other than its own bookkeeping (`completeFrames`,
`completeVisited`, `completeArms`, `completeGenerics`), except the first
canonicalization of a raw union that does not collapse:
- `beginForwardGeneric` when it installs a temporary class;
- `specializeForwardGeneric`, always (it expands aliases, specializes
  classes, and may run a nested `DeclareScopeTypes` whose fixup writes
  through shared `Type`s);
- `populateTypeAlias` in `GenericAliasTargetDone` and
  `GenericExpansionDone`, always;
- `syncForwardGenericClassAlias` in `AliasSourceDone`, when it changes
  `info` or `classSpecialization`;
- `canonicalizeUnionType` in `UnionArmsDone`, unless the union was raw and
  does not collapse (see "Why");
- `checkForwardTypeCycle` when it reports the error.

When `epoch` moves, `settledTypes` is cleared (lazily: it records the epoch
it holds, and a lookup or insertion in a later epoch clears it first).

**Frames.** Visits are numbered in the order they begin, from a counter
that only grows (as Tarjan's discovery index; a path position would be
reused by a sibling after its frame pops). The visit counter and `epoch`
are `uint64_t`, so they never wrap (2^64 visits take centuries even at a
billion a second; an assert guards the reserved `UINT64_MAX`, which is the
"no edge" value of `low`). A map `pathVisit` gives, for each
type on the path, the number of the frame that inserted it. Per frame of
`completeForwardType`, five new fields:
- `epochAtBegin`: `epoch` when the frame began;
- `num`: the frame's visit number;
- `low`: the smallest visit number that any visit at or below the frame
  reached through an edge to a type on the path; initially `UINT64_MAX`; a
  visit that finds its type on the path (the `!inserted` branch of
  `beginForwardType`) sets it to `pathVisit[type]`;
- `clean`: initially true; cleared by a child's report (below);
- `pendingBegin`: `pendingSettle.size()` when the frame began.

`isIdle(Type *t)`:
1. `!isUnresolved(t)`;
2. if `isForwardGenericClass(t)`, its instantiation has a
   `classSpecialization`;
3. if `getForwardGenericClassAliasSource(t)` returns a source: the source
   is not on the path and satisfies 2, `t->info == source->info`, and, if
   `t` has its own instantiation record, its `classSpecialization` equals
   the source's.

**Finish.** Before popping, the frame decides:
- it is clean if `clean` is still true, `epoch == epochAtBegin`, and
  `isIdle(f.type)`; a visit of a settled type is clean; a visit that found
  its type on the path is clean if no event happened during it (`isIdle` is
  not asked of a type still in progress; its own frame answers for it);
- if clean, `low >= num`, and it did not find its type on the path, the
  region closes: `isIdle` is asked again of every type in
  `pendingSettle[pendingBegin..]` (not of the frame's own type, asked an
  instant before with nothing in between); if all hold, they and the
  frame's type all go into `settledTypes`, else the frame counts as dirty
  from here on; in both cases `pendingSettle` is truncated to
  `pendingBegin`;
- dirty: truncate `pendingSettle` to `pendingBegin`;
- clean and `low < num`: the type waits for an enclosing region, as a
  Tarjan stack entry. `pendingSettle` holds each type once, with the lowest
  visit number its visits reached (its `pendingLow`; `pendingSettle` is a
  `MapVector`, and truncation pops its entries). If the type is not there,
  append it with `pendingLow = low`; if it is (an earlier visit left it in
  an enclosing frame's slice), lower its `pendingLow` to `low` if smaller
  and set the frame's `low` to its `pendingLow`, so the frame reports the
  earlier dependency too and no region between the two visits closes
  without it.
  A frame whose number is at most a live entry's `pendingLow` and that is
  still open is an ancestor of the visit that number names, so it receives
  that visit's own `low` through the reports before it can finish, as in
  Tarjan's algorithm;
- then it reports to its parent frame: `parent.clean &= <its final
  cleanliness>`, `parent.low = min(parent.low, low)`.

`beginForwardType` first checks `settledTypes`: a settled type goes straight
to `Finish`, before `getForwardGenericClassAliasSource`. `pendingSettle` is
empty between `completeForwardType` calls (asserted);
`settledTypes` and `epoch` live across all the calls of
`completeForwardDeclarations`.

**Why a skipped visit changes nothing.** A type T skipped at time s settled
at time c, in the same epoch.
- Event-free. T's region was walked from its root's `Begin` to its close
  without an event (the root's `epochAtBegin` check), and no event happened
  between c and s. The only writes in that time are walk bookkeeping, the
  decrement of `aliasExpansionDepth` in `GenericDone` (which pairs with an
  increment inside `specializeForwardGeneric`, an event), and first
  canonicalizations of raw unions that do not collapse. Such a
  canonicalization rewrites only its own `UnionType`, whose `Type`s were
  unresolved (raw `info`) and so neither idle nor reachable from a settled
  type (below), and it fills the `reachesCycle` caches of the types it
  classifies, which the walk does not read; it writes no alias link, record
  or class, and a union that becomes canonical only loses `Dispatch`'s
  edges to its arms. Nor does a fresh walk of settled types read
  `aliasExpansionDepth`: only `specializeForwardGeneric` does, and no
  settled type reaches it (idleness).
- Closure. A region closes only when every edge from it led to a type
  settled before it in the same epoch or to a member, and none to a type on
  the path above it, directly or through a member waiting on one. So
  everything a settled type reaches through the walk's edges (`Dispatch`'s
  nested types and union arms, alias sources, alias targets, type
  arguments) is settled, and no settled type is ever on the path.
- Idleness. Every settled type passed `isIdle` at its region's close, and
  the state it reads (its `info`, its record, its alias chain, its source's
  `info` and record) is written only by events. So at s a fresh `Begin` of T
  takes the branch it took at c, and every step of the parent's re-walk of T
  repeats a step of the event-free first walk of its region, on the same
  state, except that unions canonicalized during that first walk are now
  canonical, and `Dispatch` finishes at a canonical union instead of
  walking its arms.
- No cycle error. The re-walk reaches only settled types, so it finds only
  edges into its own path segment. A cycle of unions among them would have
  been reported, an event, during the first walk of their region: nothing
  in a region is skipped until it closes, so that walk explores every
  simple path from its entry, and reaching a cycle along a shortest path
  closes it with exactly its members on the path segment.

Within a region that has not closed, types are walked as often as now: a
cycle through shared types (for example the issue's DAG whose last level
points back to `A0`) stays exponential, as at the parent: a visit that
reaches the path above it (directly, or through a union or a deferred
generic class whose argument is on the path) keeps the types between from
settling until that region closes. An event only forgets the settled types:
the shared levels are walked once more and settle again, so the walk is
linear per epoch and a DAG with events costs about (events + 1) times its
size. A specialization that fails (e.g. an
arity mismatch) keeps no `classSpecialization`, so every path to it retries
it, an event each time, and a DAG above it stays exponential, as at the
parent. Settling inside an open region could skip path
segments that close a cycle of unions not seen before, or meet types still
in progress. The cyclic case is filed as a new dz issue in Task 1 Step 4.

## Review Focus

- A cycle through a union and a shared child, visited first from a root that
  is not on the cycle: the cycle's members must not settle before the
  cycle's entry finishes (pinned in Task 1 Step 1).
- A generic class whose argument resolves only higher up the path, reached
  again from a later root: the deferred class must stay unsettled so the
  later DFS completes it.
- A generic alias chain (`type A<X> = X; type B<Y> = A<Y>`), whose second
  pass in `GenericExpansionDone` needs its target's frame to finish first.
- An alias of a forward generic class reached from two paths (the
  `AliasSourceDone` frame does not insert into the path).
- A union of aliases sharing one raw `UnionType`, canonicalized by whichever
  alias finishes first.

---

### Task 1: Settle completed types

**Files:**
- Modify: `lib/Sema/FlowChecker-scopetypes.cpp` (`CompleteFrame` ~230,
  members ~256-268, `completeForwardType` ~904, `beginForwardType` ~1015,
  `checkForwardTypeCycle` ~1067, the deferral points listed in "The rule")
- Create: `test/Sema/flow/dag-forward-complete.js` and
  `test/Sema/flow/complete-forward-settled-*.js`
- Modify: `dz/issues/01a28b21-2fde-….md` (title and body rewritten for the
  reduced issue, then closed by the squash; Task 1 rewrites, the squash
  closes)

**Interfaces:**
- Produces: `CompleteFrame::{epochAtBegin, num, low, clean,
  pendingBegin, foundOnPath, foundSettled}`; `uint64_t epoch`, `uint64_t
  nextVisit`, `llvh::DenseMap<Type *, uint64_t> pathVisit`;
  `llvh::DenseSet<Type *> settledTypes` with the epoch it holds
  (`settledEpoch`); `llvh::MapVector<Type *, uint64_t> pendingSettle`
  (each pending type with its `pendingLow`); helpers `isSettled`, `settle`,
  `isOnPath`, `isSpecializedIfGenericClass`, `bool isIdle(Type *) const`
  (and an overload taking the alias source, which `Finish` passes from
  `Begin`: only events change it), `truncatePending`, `settleVisit`,
  `closeRegion`, `deferToRegion` (members of `DeclareScopeTypes`, with doc
  comments).
- Speed changes that keep every visit as it is: `completeVisited` is a
  `SmallVector`, with membership and visit numbers in `pathVisit`, whose
  entries stay (as `kNoVisit`) until `completeForwardType` returns, which
  avoids a tombstone per visit; `getForwardGenericClassAliasSource` follows
  its first `kUncheckedAliasLinks` (4) links without its visited set.

- [ ] **Step 1: Tests first.**
  - `dag-forward-complete.js`: the issue's `dag-alias` program
    (`type A_i = {+a: A_{i+1}, +b: A_{i+1}}`, `type U = A0 | string`) at
    n = 200, generated by its own RUN line (`RUN: %hermes %s > %t.js` as in
    `chain-of-distinct-objects.js`), through `-typed -dump-sema` with a
    `CHECK` on the last alias and on `U`. The parent takes 2^n visits.
  - `complete-forward-settled-*.js`, each a `-typed -dump-sema` dump test
    whose expected output is the parent's (generate with the parent's
    build, check it in, and say so in the test's comment), covering every
    Review Focus line: a shared child under a cycle through a union entered
    from outside the cycle; a deferred generic class `C<U>` whose `U`
    resolves above it, reachable from a later root; the alias chain
    `type A<X> = X; type B<Y> = A<Y>` used from two places; an alias of a
    forward generic class reached from two paths; two aliases of one raw
    union reached from a shared node; Codex's three traces:
    `type A<T> = B<A<T>>; type B<T> = T | number; type R = A<string>;` (a
    cache hit on an expansion in progress; the parent reports a cycle of
    unions), `class C<X> {}; type T = C<T>; class D<X> {}; type P = D<T>;
    type T2 = T; type Q = D<T2>;` (an alias copying a temporary class), and
    `class C<X> {}; type G<X> = C<X>; type T = G<number>; type U = T |
    string;` (an alias link installed by an expansion), and the
    shared-union collapse (`class C<X> {} class D<X> {} type U = T | T2;
    type V = U; type A = U; type H = [V, A]; type T = C<H>; type T2 =
    C<H>; type P = D<A>; type Q = D<V>;`), plus a variant of it in which
    `A` is still pending when the collapse installs the link, if one
    exists; a self-referential generic alias (`type A<T> = A<T>; type R =
    A<number>;`, the parent's diagnostic and exit status); a nested
    resolver's fixup rewriting an outer type (a generic class whose
    superclass annotation uses a generic alias, `type Touch<X> = Box<X>`,
    applied to a union of the `union-fixup-reclassifies.js` shape); Codex's
    pending traces `type Start = A | number; type A = [M, R, M]; type M =
    [U, R]; type R = [M]; type U = A | string;` (a type already pending
    when an inner region would close without it) and `type Start = A |
    string; type A = [B]; type B = [A];`, and the sibling-slot trace
    `type Start = A | number; type A = [B, P, X]; type B = [X, A]; type X =
    [U, P]; type P = [X]; type U = B | string;` (a pending dependency on a
    frame that popped, whose path position a sibling reuses).
  - `dag-forward-cyclic.js`: the same DAG at n = 12 with `type A_n = {+back:
    A0}`, pinning the parent's output (still exponential, by design).
  - Run them on the parent (all pass except `dag-forward-complete.js`,
    which does not finish; give it a 60 s `timeout` and record that).
- [ ] **Step 2: Implement** the rule above. Keep the existing step machine;
  the new code is the bookkeeping at `Begin`, at the dirty points and at
  `Finish`. Update `completeForwardType`'s doc comment.
- [ ] **Step 3: Mutations**, one at a time, restoring each, each failing at
  least one test of Step 1 by its own observable (output, a Debug assert,
  or `dag-forward` exceeding 60 s) or, where a mutation changes no output
  of any fixture (for example a write of `classSpecialization` that nothing
  reads before the fixup), flagged by the replay harness of Task 2 Step 1
  on a named fixture; build the harness here, in scratch, if needed. A
  guard that another guard masks on every fixture is reported with the
  masking argument instead: never settle (the DAG test); settle at
  `Finish` ignoring `low` (a cycle test); ignore `clean` (the deferred
  generic class test);
  drop each of the three `isIdle` conditions in turn, and the
  "source not on the path" part of 3; do not count each event kind in turn
  (`specializeForwardGeneric`, a collapse or a re-canonicalization in
  `UnionArmsDone`, a changing `sync`, the temporary class); do not clear
  `settledTypes` at an event; ignore `epochAtBegin` at `Finish`; skip the
  re-check at region close; report a failed re-check to the parent as
  clean; do not lower the frame's `low` to an existing entry's
  `pendingLow` (the first pending trace, through the replay harness); do
  not truncate after a successful close; do not truncate
  `pendingSettle` on a dirty frame; skip the propagation of `low` only when
  the finishing frame is an alias frame (it neither inserted its type nor
  found it on the path), keeping it for every other frame. A mutation that
  no test catches: write a test that does, or explain in the report why
  the mutation cannot change results.
- [ ] **Step 4:** full ASan `check-hermes` (0 unexpected), `HermesIRTests
  --gtest_filter='Flow*:DeepSubtype*'`, `arc lint`; rewrite dz
  `01a28b21-2fde`'s title to "Flow's completeForwardType takes exponential
  time on DAG-shaped types" and its body to the reduced issue (keep the
  `dag-alias` reproducer and the measurements, add the measurements at this
  commit); file a dz issue for the cyclic shared case (the
  `dag-forward-cyclic.js` shape at growing n, with its measurements); one
  commit `[SH]: Settle completed types in Flow's forward type walk`.

### Task 2: Equivalence and compile time (controller, scratch)

- [ ] **Step 1: White-box check.** A scratch copy of Task 1's head where a
  visit of a settled type, instead of returning, walks on as the parent
  would, with every skip in its subtree disabled, and logs a violation, and
  aborts, on the first event during that replay: a write of `Type::info`
  that changes it (`populateTypeAlias`'s loop included); a call of
  `canonicalizeUnionType`; `addSpecialization` or
  `specializeGenericWithParsedTypes`; an insertion into or a change of
  `typeAliasResolutions`, `forwardGenericInstantiations` (a
  `classSpecialization` included), `tempClasses` (its users included),
  `unresolvedAliasExpansions`, `forwardUnions`; an increment of
  `aliasExpansionDepth`; an error; a visit that finds its type on the path
  whose `pathVisit` number is below the replay root's `num` (an edge back
  into the caller's path; edges inside the replay's own segment are
  expected). Run
  it over the corpora of Step 2 except `dag-forward-complete.js` (replays
  are exponential there): 0 violations; report the number of replays and of
  visits replayed. It must flag each mutation that Task 1 Step 3 assigned to
  the replay harness, on the fixture Task 1 named for it.
- [ ] **Step 2: Corpora**, Release builds of the parent and Task 1's head:
  the typed benchmarks, the typed lit tests replayed through recording
  wrappers (except `dag-forward-complete.js`, which the parent cannot
  finish), `/tmp/fth-work/gen` (10,000), `/tmp/fth-work/g2` (10,000),
  `/tmp/fth-work/cafc/g3` (5,000), and a generator of DAG-and-cycle shapes
  of bounded size (at most 12 levels) over generic aliases, generic
  classes, aliases of generic classes and unions (2,000; kept with the
  report): stdout, stderr and status byte-identical in all three modes.
  Any difference stops the work.
- [ ] **Step 3: Scaling and compile time.** `dag-alias` at n = 16, 20, 22
  (parent and head) and n = 100, 1,000, 10,000 (head): instructions grow
  linearly at the head; the cyclic variant at n = 12, 14, 16 (parent and
  head): no worse than the parent, and memory (max RSS) no worse. Median
  `instructions:u` of 11 interleaved runs of `-typed -O -emit-binary` on
  the typed benchmarks and 5 of `-O -emit-binary` on untyped octane;
  anything over 0.5% confirmed with callgrind.
