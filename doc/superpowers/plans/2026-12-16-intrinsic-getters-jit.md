# Intrinsic Getter JIT Tier Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A JIT GetById site that has seen one typed-array kind read
`length`, `byteLength` or `byteOffset` runs without a call, on x86-64
and arm64, with identical results.

**Architecture:** The JIT miss helper learns which typed-array kind the
intrinsic getter served (`tryGetIntrinsicGetter`'s `IntrinsicGetterHit`)
and records it in the site record; a recompile prepares a lazy class ID
for that kind's root class and emits a tier that compares the class ID
and the TypedArray group's valid epoch, then loads the field.

**Tech Stack:** C++17, the x86-64 (asmjit) and arm64 baseline JITs
(lib/VM/JIT), lit.

**Spec:** doc/superpowers/specs/2026-12-16-intrinsic-getters-design.md,
section "JIT tier (Task 3)" and the Tests section's JIT items. Roadmap
Task 3. Roadmap Task 2 is done: read include/hermes/VM/IntrinsicGetters.h,
include/hermes/VM/IntrinsicGetters-inline.h and lib/VM/IntrinsicGetters.cpp
first (`tryGetIntrinsicGetter` returns `OptValue<HermesValue>`;
`IntrinsicGetterHit{group, kind}`).

Read the spec section in full and `DESIGN-PRINCIPLES.md` before your
task. Invoke the `gc-safe-coding` skill before editing VM C++. Paths are
relative to `/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`, `git
reset --hard` or `git clean`; stage files by exact path.

## Global Constraints

- Both backends in the same task; no backend-only commit.
- No behaviour change: values, exceptions, and existing tests'
  expectations (re-run test/jit and test/hermes/intrinsic-getters after
  each task). Counters: only `NumByIdIntrinsicHits` is new; a site that
  reads typed-array getters may now recompile once more (its progress),
  which changes `NumRecompiles` only for such sites; no existing test
  may change.
- Builds: x86-64 `cmake-build-asan` (Debug ASan, JIT 2) and
  `cmake-build-boxed` (Release boxed, JIT 2) for the x86-64 JIT;
  arm64 `cmake-build-arm64`, `cmake-build-arm64-hv32`,
  `cmake-build-arm64-boxed` cross-built with `cmake-build-host`
  (aarch64/README.md; the controller configures them), tested under qemu
  with `LIT_FILTER="jit/" cmake --build <dir> --target check-hermes`
  (or lit.sh with test/jit) and `aarch64/qemu-sanity.sh <dir>`.
- Every hermes command line in new tests passes `-Xes6-block-scoping`.
- Single lit tests: `/tmp/claude-1000/ibexgaps/lit.sh <build> <tests>`.
- Code style per CLAUDE.md; doc comments on new declarations.

## Review Focus

1. A site emitted for kind A then fed a plain object, another kind, a
   subclass instance or a typed array whose prototype changed: correct
   value, no hit. Task 2's tests.
2. Lazy ID 0 (exhausted IDs): no tier, and no endless recompiles. Task
   2's `-Xjit-hc-id-limit=0` test.
3. A detached or zero-size buffer: 0 from the tier. Task 2.
4. The result register equal to the source (`a = a.length`). Task 2.
5. An epoch change after emission (in-place getter redefinition): the
   tier falls through and the read sees the new getter. Task 2.

---

### Task 1: Observation, state and progress

**Files:**
- Modify: `include/hermes/VM/JIT/JitFunctionData.h` (after
  `stringProtoCount`, :326, before `helper`): `uint8_t taSeen = 0;`
  `uint8_t taTier = 0;` `uint8_t taFailed = 0;` `uint16_t taClassId =
  0;` with doc comments (observed vs prepared, values 0 / kind index + 1
  / 255).
- Modify: `lib/VM/JIT/JitHandlers.cpp` (`_jit_get_by_id` :1035-1091: the
  intrinsic call before forwarding; a `recordByIdIntrinsic`;
  `byIdIntrinsicCanProgress` next to `byIdStringCanProgress` :795),
  `lib/VM/JIT/JitHandlers.h` (declarations near :345),
  `lib/VM/JIT/JitCompiler.cpp` (`byIdSiteCanProgress` :321-326 calls the
  new predicate; the carry-forward :148-160 must not reset `taTier`; a
  DUMP line next to "JIT ById string sites" :757-768).
- Modify: `lib/VM/JIT/x86-64/JitEmitter-property.cpp` and
  `lib/VM/JIT/arm64/JitEmitter-property.cpp` (`GetByIdImpl::run`, next
  to the `prepareByIdString` call, x86-64 :803-813, arm64 :910-920):
  call `prepareByIdIntrinsic` for recording `getById` sites; in Task 1
  it is the stub below, so no code is emitted yet.
- Modify: `lib/VM/JIT/JitCompiler.cpp`: extract the carry-forward
  resets of the `Compiler` constructor (:146-160) into an externally
  linked `void carryForwardByIdSite(JitByIdSiteRecord &rec)` declared
  in JitHandlers.h and defined in JitCompiler.cpp (not `static`),
  called from the constructor, so the unit test exercises production
  code.
- Create: `unittests/VMRuntime/JitIntrinsicPrepTest.cpp`, added to the
  explicit source list in `unittests/VMRuntime/CMakeLists.txt`
  (:47-48), using the record-construction fixture of
  unittests/VMRuntime/JitStringPrepTest.cpp:78-89 (it builds under
  `HERMESVM_JIT` on both arches).

**Interfaces:**
- Produces: `void recordByIdIntrinsic(JitByIdSiteRecord &site,
  const IntrinsicGetterHit &hit)`: for the TypedArray group sets
  `seen`, `changed` on a transition, and moves `taSeen` 0 → kind index
  + 1 → 255 (kind index = `hit.kind - CellKind::TypedArrayBaseKind_first`);
  other groups set only `seen`/`changed` as `recordByIdObservation`
  does for a first call. `bool byIdIntrinsicCanProgress(const
  JitByIdSiteRecord &site)`: `taSeen` single kind (1..12), `taTier !=
  taSeen`, `taFailed != taSeen`.
- In `_jit_get_by_id`: after the chain-refresh step, for an object
  source, `tryGetIntrinsicGetter(runtime, obj, name, &hit)`; on a hit,
  if the body is current and the site's helper is `_jit_get_by_id`,
  `recordByIdIntrinsic`; then the decline count and `considerRecompile`
  exactly as the forwarding path does; return the value. No rooting is
  needed for a number.

- [ ] **Step 1: Unit test the record transitions** (0 → A → A stays →
  B gives 255 → stays 255; `changed` set on each transition and not on
  a repeat; `byIdIntrinsicCanProgress` true for A with tier 0, false
  with tier A, false with failed A, false at 255;
  `carryForwardByIdSite` keeps `taSeen`, `taTier`, `taClassId`,
  `taFailed` and resets `stringTier`). And a lit test
  `test/jit/getbyid-typed-array-stub.js` (Task 1 only; Task 2 replaces
  its expectations): a single-kind site under `-Xjit=force
  -Xjit-recompile-threshold=16 -Xdump-jitcode=3` shows, in the new
  "JIT ById intrinsic sites" DUMP line, `taSeen` set and `taFailed`
  equal to it after the recompile, and `NumRecompiles` is exactly one
  more than without typed-array reads (derived in writing), proving the
  stub is wired and progress is finite.
- [ ] **Step 2: Run; expected: compile failure.**
- [ ] **Step 3: Implement.** No emission yet: a single-kind site makes
  progress, recompiles, and emits nothing new. The stub `void
  prepareByIdIntrinsic(Runtime &, JitByIdSiteRecord &site, SymbolID,
  llvh::function_ref<uint16_t(HiddenClass *)>)` sets `taFailed` to the
  selected kind and clears `taTier`/`taClassId`, so progress is finite;
  Task 2 replaces its body.
- [ ] **Step 4: Unit tests pass; test/jit and
  test/hermes/intrinsic-getters pass on cmake-build-asan (the
  `-stats-jit` counts must not change: the hit is counted once).**
- [ ] **Step 5: Mutations:** count the hit twice (call the forward
  after the intrinsic hit) → a `-stats-jit` file fails; reset `taTier`
  on carry → the unit test fails.
- [ ] **Step 6: Commit.**

### Task 2: Preparation and emission on both backends

**Files:**
- Modify: `lib/VM/JIT/JitHandlers.cpp`/`.h` (`prepareByIdIntrinsic`,
  replacing Task 1's stub), `lib/VM/JIT/RuntimeOffsets.h` (the
  TypedArray element offset of `intrinsicGetterValidEpoch_`, next to
  `runtimeParentCacheEpoch` :505),
  `lib/VM/JIT/x86-64/JitEmitter-property.cpp` (`GetByIdImpl::run`
  :786-917, `emitFastPath` :919-1098, a new `emitIntrinsicBlock`),
  `lib/VM/JIT/arm64/JitEmitter-property.cpp` (`run` :893-1003,
  `emitFastPath` :1030-1201, the same block; the offset
  `static_assert` as at :816-824),
  `include/hermes/VM/JIT/JitCounters.h` (`X(NumByIdIntrinsicHits)` after
  `NumByIdStringHits` :46).
- Create: `test/jit/getbyid-typed-array-length.js`,
  `test/jit/getbyid-typed-array-hcid.js`.

**Interfaces:**
- Consumes: Task 1's fields and predicate.
- Produces: the body of `void prepareByIdIntrinsic(Runtime &runtime,
  JitByIdSiteRecord &site, SymbolID name,
  llvh::function_ref<uint16_t(HiddenClass *)> lazyId)` (the callable
  type `prepareByIdString` takes, JitHandlers.h:332-337): reads the
  previous `taTier` first, then picks the kind (`taSeen` if single,
  else at 255 the previous `taTier`, else none; none also when the name
  is not one of the three); with no kind it clears `taTier`,
  `taClassId` and `taFailed`; else gets the root class
  (`runtime.class<Kind>Array` via a switch generated from
  TypedArrays.def), `id = lazyId(cls)`; `id == 0` → `taTier = 0,
  taClassId = 0, taFailed = kind`; else `taTier = kind, taClassId = id,
  taFailed = 0`.
  Called from `GetByIdImpl::run` before any code, next to the
  `prepareByIdString` call (x86-64 :803-813, arm64 :910-920), only for
  recording `getById` sites.
- Emission per the spec's steps 1-5 (class ID compare → fall through;
  epoch compare → fall through; buffer decode, `data_` null → 0;
  length / length << log2(width) / byteOffset with the length-0 rule;
  convert, count, `contLab`), placed after the class load (x86-64 :993,
  arm64 :1104) and before the poly-chain preparation; the vector temp
  planned when the string Length tier or this tier exists (one shared).

- [ ] **Step 1: Write `test/jit/getbyid-typed-array-length.js`** in the
  form of test/jit/getbyid-string-length.js (RUN lines with `-fno-inline
  -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16
  -Xjit-max-recompiles=8 -Xes6-block-scoping`: plain,
  `-gc-sanitize-handles=1`, DUMP `-Xdump-jitcode=3`, CNT
  `-Xjit-emit-counters`, and BC `-dump-bytecode` proving the aliasing
  case's GetById uses one register for source and result, as
  getbyid-string-length.js:12, :128-129 does), each function driven 16
  times to force the recompile, then separate calls that run the new
  body. Cases: `length`, `byteLength`, `byteOffset` of a view at an
  offset for Uint8, Float16, Float64, BigInt64 and BigUint64 (one kind
  per function); a zero-length view at a non-zero offset in a non-empty
  buffer (byteOffset 0, the length-0 rule), a zero-size buffer, a
  detached non-empty view (`-Xhermes-internal-test-methods`); the
  aliasing case; a site fed the kind, then `{length: 5}`, `{}`, a
  subclass instance and another kind (the 255 state: values right, the
  emitted tier kept); a site whose function is recompiled by another
  site's progress after seeing a second kind (still hits for the first);
  CNT checks `NumByIdIntrinsicHits: <n>` and `NumRecompiles: <n>`
  derived in writing; DUMP checks the "JIT ById intrinsic sites" line.
- [ ] **Step 1b: Write `test/jit/getbyid-typed-array-mixed.js`:** one
  site fed a typed array, a string, two object shapes and an object
  whose `length` is a data property two prototypes up (a `Chain` entry:
  depth >= 2, JitHandlers.cpp:726-733; a direct-prototype property makes
  a `Proto` entry, which has no counter), each warmed so the recompiled
  body has the intrinsic tier, the string Length tier and a poly chain
  with that chain entry; then reads of each kind in separate calls. CNT
  checks `NumByIdIntrinsicHits`, `NumByIdStringHits` and a non-zero
  `NumByIdChainHits`, all at their derived values: proves the tiers
  coexist and that the intrinsic tier's failed class guard leaves
  `temp1`/`temp2` intact for the chain entry (the slow helper reloads
  the frame source, so only an inline chain hit after the failed guard
  proves preservation).
- [ ] **Step 1b': Write `test/jit/getbyid-typed-array-epoch-fallthrough.js`:**
  a Uint8 site with the tier emitted (hits counted), then
  `Object.defineProperty(Object.getPrototypeOf(Uint8Array.prototype),
  "length", {value: 7})` (accessor to data: the group goes invalid),
  then enough reads that the site records a `Chain` entry for the
  root class at depth 2 and recompiles (its `taTier` is kept, so the
  intrinsic tier is still emitted and fails its epoch guard), then reads
  in separate calls: value 7, CNT `NumByIdChainHits` equal to those
  reads (derived): an inline chain hit after the failed epoch guard
  proves the epoch path also preserves `temp1`/`temp2`.
- [ ] **Step 1c: Write the guard-mutation files** in
  `test/jit/intrinsic-getters/`, one mutation per file, each: warm and
  recompile, N separate-call reads that hit (counted), the mutation,
  then M reads with the expected values; CNT checks
  `NumByIdIntrinsicHits` per the counting rule below, derived in
  writing: `setprototypeof-instance.js`,
  `own-length-instance.js`, `redefine-in-place.js` (getter returning
  42), `recovery.js` (delete then re-add: hits resume),
  `freeze-seal.js` (hits resume), `dict-replace.js` (the prototype in
  dictionary mode, then an in-place replacement), `proto-null.js`
  (`Object.setPrototypeOf(Uint8Array.prototype, null)`: undefined), and
  `shadow-<Kind>.js` for all twelve kinds (own `length` on that kind's
  prototype only, a fresh run each). Counting rule: after an
  epoch-changing mutation or restoration, the first read at the site
  misses the emitted epoch guard and revalidates out of line; only the
  following reads hit inline. So a file with N reads before and M after
  a mutation that leaves the group valid (recovery, freeze/seal) expects
  `N + M - 1` hits; derive each file's count in writing with that
  rule.
- [ ] **Step 2: Write `test/jit/getbyid-typed-array-hcid.js`:** with
  `-Xjit-hc-id-limit=0`, values right, `NumByIdIntrinsicHits: 0`,
  `NumRecompiles` bounded (derive: the failed preparation is not
  progress), as test/jit/getbyid-string-hcid.js does.
- [ ] **Step 3: Run both on cmake-build-asan; expected: values pass,
  CNT/DUMP fail.**
- [ ] **Step 4: Implement preparation, the offset, the counter and the
  x86-64 block; tests pass on cmake-build-asan and cmake-build-boxed.**
- [ ] **Step 5: Implement the arm64 block; the controller's arm64
  trees (three heap modes) pass test/jit and the two new tests under
  qemu.**
- [ ] **Step 6: Mutations (each must fail a named RUN line):** drop the
  ID compare's zero rule (emit with `taClassId == 0`) under the hcid
  test; skip the epoch compare (redefine-in-place); treat `data_ ==
  null` as a load (detached case); `byteOffset` without the length-0
  rule (zero-length view case); clobber `temp2` in the tier's class
  mismatch path (mixed test) and in its epoch mismatch path
  (epoch-fallthrough test); on arm64 too where the code differs. (The result
  register may alias the live temps, x86-64 :964-966, arm64 :1075-1077,
  so the tier writes it only on success; a premature write is a
  preservation failure, which the temp-clobber mutations cover.)
- [ ] **Step 7: Commit.**

### Task 3: Gate and issue (controller)

- [ ] **Step 1:** `check-hermes` on cmake-build-asan, -release,
  -release-hv32, -boxed; test/jit on the three arm64 trees under qemu.
- [ ] **Step 2:** Measure with `python3
  benchmarks/bench-runner/resource/test-suites/micros/gaps/run.py
  --build <before> --build cmake-build-release --mode jit --rounds 5`
  on `getter-ta-length.js`, `getter-ta-bytes.js`, `j7-ta-sum.js` (gain),
  and `read-poly1.js`, `read-poly2.js`, `string-length.js` (no
  regression); `<before>` is a Release tree at this plan's base. Octane
  and the React benchmarks in the JIT within spread
  (/tmp/claude-1000/ibexgaps/gate.py --modes jit).
- [ ] **Step 3:** Comment the numbers on dz 01a26bb9-48d9; commit.
