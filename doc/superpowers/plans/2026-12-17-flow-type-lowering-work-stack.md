# FlowTypeLowering on an Explicit Work Stack Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `FlowTypeLowering::lower` lowers a Flow type of any nesting depth
without growing the C++ stack, and produces exactly the IR types, ids and
cache contents it produces today.

**Architecture:** The recursion of `lower` becomes a loop over an explicit
stack of frames, one per Flow type whose parts are being lowered, plus a stack
of the parts' lowered IR types. Each frame holds what a recursive call held
in its locals. The loop makes the same calls on the `TypeContext` and on the
caches as the recursion, in the same order, so the results cannot differ; a
scratch differential build checks this on every top-level call.

**Tech Stack:** C++17 (Hermes conventions), llvh ADT, gtest, lit.

**Spec:** dz issue `01a2835a-3648`,
`xplat/static_h/dz/issues/01a2835a-3648-7247-8a4a-dd1cb2fc3c08.md` (no design
doc). Models: `FlowRelation::Query` (`lib/Sema/FlowRelation.cpp`),
`EqualityQuery`/`OrderQuery` (`lib/Sema/FlowContext.cpp:535`, `:978`),
`SubtypeQuery` (`lib/IR/TypeContextSubtype.cpp`).

All paths below are relative to `xplat/static_h`. Line numbers are at
`5de030655043`.

## Global Constraints

- Results must not change: for every input, every IR type, every id, the
  order of every `TypeContext` call, and the contents of `loweredClassTypes_`,
  `loweringInProgress_`, `loweredStructuralTypes_`, `loweredUnionTypes_` and
  `loweredUnionTypesByPointer_` (including the "resolved" caching rule) are
  identical to the recursive code's.
- Keep the reserve-and-fill handling of recursive types
  (`beginStructuralLowering`/`finishStructuralLowering`/
  `recordStructuralLowering`, `lib/IRGen/FlowTypeLowering.cpp:77-112`)
  unchanged.
- No recursion remains in `lower`: every kind that lowers parts (typed
  function, `Array<T>`, tuple, exact object, union, class, class
  constructor) is on the work stack. Nothing reports an error past a depth
  bound. The walk itself does amortized O(1) work per part: each frame's cursor only
  advances, and each lowered part is read once. The work it calls (cache
  probes, `TypeInfo::equals`, union normalization) is the recursion's and
  stays as it is.
- Only `FlowTypeLowering` changes among the compiler sources. dz
  `01a2832c-c807` (Sema `completeForwardType`/`isTypeLooping`) and the
  recursive `TypeContext::print` (`lib/IR/TypeContext.cpp:1119-1215`) are
  not fixed here.
- Builds: outside EdenFS, `B=$(mktemp -d /tmp/hermes-build-<purpose>-XXXXXX)`;
  clang (`-DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par`); default config ASan
  Debug: `-G Ninja -DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_ADDRESS_SANITIZER=ON
  -DCMAKE_CXX_FLAGS=-O1 -DCMAKE_C_FLAGS=-O1 -DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`. `ninja -j16`, lit with `LIT_OPTS=-j8`; one build
  or test job at a time. Rerun a `Resource temporarily unavailable` failure
  alone before suspecting the code.
- Code style: `xplat/static_h/CLAUDE.md` (80 columns, doc comment on every
  declaration, members `name_`). Comments describe the code, not the change.
- Never paste sanitizer or crash output into a Codex prompt.

## Review Focus

- A class whose superclass's lowering lowers the class itself (a superclass
  field of the subclass's type): the class frame must return the entry found
  after the superclass, without reserving or filling another. Covered by the
  existing class lit tests (`test/IRGen/flow/class-*.js`; in
  `class-reserved-superclass.js`, `D2` is re-entered by its superclass and
  has no data fields) and Task 3.
- A recursive type reached again while its frame is on the stack (the
  reserve path) at depth: Task 1's chains are acyclic, so the existing
  recursive-type tests and Task 3 carry this.
- A union lowered while an arm's entry is unfilled (`resolved` false) must
  stay uncached: `FlowLoweringTest.StaleUnionIsNotCached` and Task 3.
- A typed function with `callWrapsReturnType()` (async/generator) has no
  return-type part; with a rest parameter, the rest type is the last rest
  param's lowering: the existing function lit tests and Task 3.
- The `'this' parameter lowered to NoType` assertion keeps its text and
  its position, before any parameter is lowered:
  `FlowLoweringDeathTest.EmptyThisAsserts` and the case Task 1 adds.

## Facts the plan builds on

- The recursion: `lower(TypeInfo*)` (`FlowTypeLowering.cpp:257-353`) calls
  `lowerTypedFunction` (`:114`), `lowerArrayClassType` (`:156`),
  `lowerTupleType` (`:174`), `lowerExactObjectType` (`:191`),
  `lowerUnionType` (`:223`), and lowers a class's superclass and data fields
  (`:293-337`) and a class constructor's class (`:338-342`) by calling
  `lower` again.
- ASan Debug `hermesc` at `5de030655043`, the issue's generator: n = 16000
  type-checks (`-dump-sema` exit 0) and `-typed -O0 -dump-ir` exits 1 with a
  stack overflow in the `lowerExactObjectType` recursion; n = 50000 and
  100000 pass `-typed -dump-transformed-ast` in 2.2 s and 4.2 s, so the
  chain does not reach dz `01a2832c-c807`. A chain of 50000 classes
  `class C<i> { next: C<i+1>; constructor(n: C<i+1>) { this.next = n; } }`
  overflows the stack in the class case of `lower` (under
  `reserveClassInstance`); at 16000 it compiles, in 18.8 s.
- `-dump-ir` prints a function's signature types in full through the
  recursive `TypeContext::printType` (`TypeContext.cpp:1163`), so after this
  fix the issue's `-dump-ir` repro can still overflow, in the printer.
- `FlowTypeBuilder::array` (`unittests/IR/FlowTypeBuilder.h:365-380`) scans
  every earlier specialization and walks each element type, so a chain of n
  arrays built with it costs at least n^2; `initClass` (`:402-416`) gives a
  class no fields. `ClassType::init` copies the superclass's field map
  (`lib/Sema/FlowContext.cpp:1512-1532`), so a superclass chain stays linear
  only while that map stays bounded (here: no fields).
- The structural caches hash a type by its own node and its parts' own
  nodes (`FlowTypeLowering.cpp:37-64`), and `DenseMap` calls `isEqual` on
  every probed bucket. A chain whose levels hash alike probes O(n) buckets
  per lookup, so each level of a deep test chain carries a distinct number
  literal among its parts (`NumberLiteralType::_hashImpl` hashes the value,
  `lib/Sema/FlowContext.cpp:1422`). `isEqual` also runs on probed buckets
  whose hash differs, and `TypeInfo::equals` compares parts in order (a
  function: `this`, then parameters, then return,
  `lib/Sema/FlowContext.cpp:461-484`), so the literal must come before the
  deep part in that order, or two levels compare down the shorter chain.
- The in-tree `llvh::SmallVector` has no `truncate`, and `resize(N)` needs
  a default constructor (`external/llvh/include/llvh/ADT/SmallVector.h:355`).
- `hermesc` needs an output mode (`-emit-binary` or a `-dump-*`); with
  `-emit-binary` and no `-out` it writes the bytecode to stdout.
- With `shermes` disabled, lit deletes every RUN line that names `%shermes`
  (`test/lit.cfg:228-238`); `%hermesc` is always built.
- The wide-union input is the owner's compile-time input from the deep
  subtyping work, a 200-arm union of exact objects used in 100 typed
  functions, copied to `/tmp/flowlower-work/wide-union-200x100.js`.
- lit runs a generator with `%hermes %s > %t.js`
  (`test/hermes/array-literal-large.js:9`), sets pipefail, and
  `-Xdump-functions=<f>` limits `-dump-ir` to one function
  (`test/IRGen/flow/shared-type-print.js`).

---

### Task 1: Lower on a work stack, with deep-chain unit tests

**Files:**
- Modify: `include/hermes/IRGen/FlowTypeLowering.h`
- Modify: `lib/IRGen/FlowTypeLowering.cpp`
- Modify: `unittests/IR/FlowTypeBuilder.h`
- Test: `unittests/IR/FlowLoweringTest.cpp`

**Interfaces:**
- Consumes: nothing new.
- Produces: `FlowTypeLowering::lower(flow::TypeInfo *)` and
  `lower(flow::Type *)`, signatures unchanged; private nested
  `class FlowTypeLowering::Walk` (declared in the header, defined in the
  `.cpp`); `FlowTypeBuilder::newArray(flow::Type *elem)` and
  `FlowTypeBuilder::clsWithFields(Identifier name,
  llvh::ArrayRef<std::pair<Identifier, flow::Type *>> fields)`.

The loop's operations follow the recursion one for one. Per kind:

| Type reached | On reaching it (`visit`) | Parts, in order (`nextPart`) | When its parts are lowered (`finish`) |
|---|---|---|---|
| Void ... BigInt, Any, Mixed, Empty, NativeFunction | the IR type of `:259-285` | - | - |
| UntypedFunction | `createUntypedFunction` (`:288-292`) | - | - |
| Union | the two cache lookups of `:224-231`, else push | `getTypes()` | `unionOf` and caching, `:236-250` |
| TypedFunction | `beginStructuralLowering(ft, reserveFunction)`, else push | return type unless `callWrapsReturnType()` (then `Object` is used and the annotation is never visited, FC2); `this` if any, and when the frame resumes after it, the `'this'` assertion of `:131`, before any parameter is taken; each param in order | `:133-153`: each rest param overwrites the rest type, only the others are appended, with their optional flags |
| Class, `Array<T>` | `beginStructuralLowering(cls, reserveArray)`, else push | `getArrayElementType` | `:166-171` |
| Class, other | `loweredClassTypes_` hit, else push | superclass if any. Then a phase of its own, run once whether or not the class has data fields: on resuming after the superclass, re-find (`:313-315`) and on a hit finish with it, reserving and filling nothing; otherwise (and at once when there is no superclass) reserve and insert (`:321-324`). Then each non-method field | on a miss, `fillClassInstance` exactly once, also with no fields; on a hit, the found type |
| ClassConstructor | push | `getClassType()` | `createClassConstructor` |
| Tuple | `beginStructuralLowering(tt, reserveTuple)`, else push | `getTypes()` | `:183-188` |
| ExactObject | indexer: `Object` (D7); `beginStructuralLowering(ot, reserveExactObject)`, else push | each field | `:209-220` (DS6) |
| Generic, InferencePlaceholder(Array) | `hermes_fatal("invalid typekind")` | | |

The `Walk` loop, as first planned, before the fast path below (keep its
shape; `parts_` holds the lowered parts of every frame, each frame's after
its `base`):

```cpp
Type FlowTypeLowering::Walk::run(flow::TypeInfo *t) {
  if (llvh::Optional<Type> known = visit(t))
    return *known;
  for (;;) {
    if (flow::Type *part = nextPart(frames_.back())) {
      if (llvh::Optional<Type> known = visit(part->info))
        parts_.push_back(*known);
      continue;
    }
    Frame f = frames_.pop_back_val();
    Type result = finish(f, llvh::makeArrayRef(parts_).drop_front(f.base));
    parts_.erase(parts_.begin() + f.base, parts_.end());
    if (frames_.empty())
      return result;
    parts_.push_back(result);
  }
}
```

Revised after the compile-time measurement (Task 4): `lower` makes the
shallow step itself (`Walk::reach`) and constructs a `Walk`
(`Walk::lowerParts` -> `run(FrameKind, TypeInfo *)`, which starts by pushing
that frame) only for a type that needs a frame.

`Frame` holds a `FrameKind` (Function, Array, Tuple, ExactObject, Union,
Class, ClassConstructor), the `flow::TypeInfo *`, a `uint32_t step` (parts
taken), a `uint32_t base` (`parts_.size()` at the push) and, for a class,
its `Type` (initialized explicitly: `Type` has no default constructor) and
whether this frame reserved it. Suspension contract, stated in `Walk`'s
comment: a frame keeps only values (Flow pointers, indices, IR ids); no
`Frame &`, iterator, `parts_` view or `TypeContext` side-array view is held
across a `visit`, which can push a frame or create IR types; `finish`
consumes its view of `parts_` before the loop erases or appends. Before the
fast path, `lower(TypeInfo *)` was `return Walk(*this).run(flowType);`. The
bodies of the five `lower*` members move into `visit`/`nextPart`/`finish`
with their comments (FC2, D7, DS6, the class comments); remove their declarations. Document `Walk`,
`Frame` and each member; say in `Walk`'s comment that the depth of a type
costs heap memory, not C++ stack, and that the calls on the `TypeContext`
and the caches are the recursion's, in its order.

Each deep test builds a chain of `kDeepChain = 100000` levels (twice the
50000 at which Release overflowed on the issue's generator) with one helper,
lowers its top, and peels the IR type level by level:

```cpp
/// Lower the chain made by applying \p wrap kDeepChain times to \p leaf
/// (with i = 1..kDeepChain), and expect kDeepChain levels that \p unwrap
/// peels, ending at the lowering of \p leaf.
void expectDeepChain(
    llvh::function_ref<flow::Type *(FlowTypeBuilder &, double i, flow::Type *)> wrap,
    llvh::function_ref<flow::Type *(FlowTypeBuilder &)> leaf,
    llvh::function_ref<Type(const TypeContext &, Type)> unwrap);
```

- [ ] **Step 1: Add the builder methods.** `newArray(elem)`: a new
  `Array<elem>` specialization without the search of `array()`; precondition
  in its comment: no specialization Flow-equal to `elem` exists.
  `clsWithFields(name, fields)`: a root class with those data fields
  (`ClassType::Field(name, type, slot, /*isPrivate*/ false)`, slots 0..n-1,
  `numLayoutSlots` = n) and its class constructor; extend `initClass` with a
  fields parameter rather than copying it.

- [ ] **Step 2: Write the ten deep tests** in `FlowLoweringTest.cpp`, one
  `TEST` each, `lit(i)` = `b.numLit(i)`:

  | TEST | wrap(i, x) | leaf | unwrap |
  |---|---|---|---|
  | `DeepObjectChain` | `{+tag: lit(i), +next: x}` | number | field `next` |
  | `DeepFunctionReturnChain` | `(p: lit(i)) => x` | number | `getFunctionReturn` |
  | `DeepFunctionThisChain` | `(this: [lit(i), x], p: lit(i)) => void` | number | `getFunctionThis`, then tuple element 1 |
  | `DeepFunctionParamChain` | `(p: lit(i), q: x) => void` | number | `getFunctionParamType(t, 1)` |
  | `DeepTupleChain` | `[lit(i), x]` | number | element 1 |
  | `DeepArrayChain` | `newArray(x)` | number | `getArrayElementType` |
  | `DeepUnionChain` | `lit(i) \| {+tag: lit(i), +next: x}` | number | assert two arms; the arm of kind ExactObject, field `next` |
  | `DeepClassFieldChain` | `clsWithFields("C", {{"next", x}})` | number | class field 0 |
  | `DeepSuperclassChain` | `cls("C", x)` | `cls("R", nullptr)` | `getClassSuperType` |
  | `DeepClassConstructorChain` | `ctor(clsWithFields("C", {{"f", x}}))` | number | field 0 of `getClassConstructorInstance` |

  The top comment of the group names dz `01a2835a-3648` and says each test
  overflows the stack of recursive lowering. Also add
  `FlowLoweringDeathTest.EmptyThisAssertsBeforeParams`: `fn(void,
  {param(placeholder)}, empty)` where `placeholder` is a type whose info is
  `fc.createInferencePlaceholderArray(b.number())` (lowering it is
  `hermes_fatal("invalid typekind")`), expecting the `'this'` assertion: it
  fails if the assertion runs after the parameters. It goes in the
  existing `#ifndef NDEBUG` block with `EmptyThisAsserts`.

- [ ] **Step 3: Show each test fails on the recursion, in both builds.**
  Copy the two test files onto `/tmp/sh-parent-src` (an `sl archive` of
  `5de030655043`, `xplat/static_h`, `jsi`, `hermes_common`) and build
  `HermesIRTests` there twice: ASan Debug, and Release (`-DCMAKE_BUILD_TYPE=Release`,
  clang, the two `LIBTINFO`/`LIBREADLINE` flags; Task 4 reuses its
  `hermesc`). Under `ulimit -s 8192`, run each `Deep*` test alone in each
  build: each crashes, and the crash is a stack overflow whose top frames
  are in `FlowTypeLowering` (ASan report; in Release, run the filtered
  test under `gdb -batch -ex run -ex bt --args ...`). Record per test and build. A chain that does
  not crash in Release gets a larger `kDeepChain` for all, rerun.

- [ ] **Step 4: Implement `Walk`** per the table and loop above, in the
  checkout (the ASan Debug build of the checkout is the new code).

- [ ] **Step 5: Run the tests.** `HermesIRTests` all pass, in ASan Debug
  and in a Release build of the checkout (record the time of the `Deep*`
  group; report any test over 2 s), and
  `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER='IRGen|Sema|Optimizer'
  ninja -j16 -C $B check-hermes` passes.

- [ ] **Step 6: Mutation per kind.** For each `FrameKind` K, make the loop
  lower the parts of K frames with a nested `Walk(lowering_).run(part->info)`
  instead of `visit`; the deep test(s) of K crash with a stack overflow
  (Function: the three function tests; Class: field and superclass;
  Union: the union test; and so on). Also move the `'this'` assertion into
  `finish`: `EmptyThisAssertsBeforeParams` fails. Revert each.

- [ ] **Step 7: Commit** the four files:
  `[SH]: Lower Flow types on an explicit work stack`.

### Task 2: Integration test and the printer issue

**Files:**
- Create: `test/IRGen/flow/deep-object-chain.js`
- Create (if Step 1 confirms it): a dz issue for `TypeContext::print`

**Interfaces:**
- Consumes: Task 1's lowering.
- Produces: nothing used later.

- [ ] **Step 1: Check the printer.** With the Task 1 build, run the issue's
  generator at n = 50000, plus `function g(): number { return 1; }`,
  through `hermesc -typed -O0 -Xdump-functions=g -dump-ir` (lowering only)
  and `hermesc -typed -O0 -dump-ir`. If it
  overflows in `TypeContext::printType`, file a bug with `dz add` (component
  `compiler`, author `DZ_AUTHOR="Tzvetan Mikov <tmikov@gmail.com>"`) titled
  `TypeContext::print overflows the stack on deeply nested types`, with the
  generator, the exit codes of `-dump-transformed-ast`, of
  `-Xdump-functions=g -dump-ir` and of `-dump-ir`, and the recursion
  (`printType`, `printLeaf`, `printStructuralPayload`). Do not fix it.

- [ ] **Step 2: Write the lit test.** The file is a generator run by
  `%hermes`: it prints `type A0 = number;`, `type A<i> = {+tag: <i>, +next:
  A<i-1>};` for i = 1..50000, `function f(x: A50000): A50000 { return x; }`
  and `function g(): number { return 1; }`.
  `RUN: %hermes %s > %t.js && %hermesc -typed -O0 -Xdump-functions=g
  -dump-ir %t.js | %FileCheck --match-full-lines %s`, checking g's
  signature line and its return. The comment says why only `g` is dumped
  (the printer recursion, with its dz id if filed) and that IRGen lowers
  `A50000` for `f`.

- [ ] **Step 3: Show it fails on the recursion.** Run the test's two
  commands by hand with the `hermes` and `hermesc` of the parent ASan Debug
  and Release builds of Task 1 Step 3 (build those targets there): the
  compiler exits non-zero with a stack overflow in `FlowTypeLowering`
  (record the compiler's status, not only lit's). Record the test's time
  under lit with the fix; if over 10 s in ASan Debug, lower n to the
  smallest value that still fails in the parent Release build and say so.

- [ ] **Step 4: Commit** the test (and the issue file):
  `[SH]: Test lowering of a deep Flow object chain`.

### Task 3: Differential check of old and new lowering (scratch, not committed)

**Files:** none in the checkout. Scratch source tree:
`sl archive -r <Task 2 head> -I xplat/static_h -I xplat/jsi -I xplat/hermes_common /tmp/flowlower-diff-src`.

- [ ] **Step 1: Keep the old lowering.** Add to the scratch tree
  `OldFlowTypeLowering` (`include/hermes/IRGen/OldFlowTypeLowering.h`,
  `lib/IRGen/OldFlowTypeLowering.cpp`, listed in `lib/CMakeLists.txt`'s
  IRGen sources): the `5de030655043` header and source, class renamed,
  using the one `FlowTypeStructuralInfo` of the new header. It is
  constructed on a copied `TypeContext` and seeded with copies of the new
  lowering's five caches through a scratch-only interface (the lowerer has
  reference members, so it is not copied).
- [ ] **Step 2: Compare on every top-level call.** In the scratch
  `FlowTypeLowering::lower(flow::TypeInfo *)`: copy the `TypeContext` and the
  five caches; run the new walk on the real state and the old lowering on
  the copies. Both lowerings append every call they make on the
  `TypeContext` to a trace (operation, arguments as raw ids, field names
  and flags, result id, and `unionOf`'s `resolved`). Then require, or
  `hermes_fatal` with the kind, both results and the first differing trace
  entry: equal results; equal traces; equal `TypeContext` state (every
  member of `TypeContext.h:1550-1632`, counters included, each `TypeEntry`
  by its active payload fields, compared by a scratch
  `TypeContext::sameState`); equal caches, as sets of (exact key pointer,
  raw id); `loweringInProgress_` empty. Every call takes the full
  comparison, cache hits included. Mismatch diagnostics print raw ids,
  never types (the printer recurses). At exit, append to
  `/tmp/flowlower-diff/<pid>.txt` the counts: compared calls, full
  comparisons, and trace entries compared.
- [ ] **Step 3: Run it** in a plain Debug build (asserts on, no ASan) with
  `ulimit -s unlimited` (the old code overflows on the deep tests). First a
  pilot on one typed lit test, the 16000 chain and the 16000 class chain,
  to time the copies; an
  input that would take over 10 minutes is shrunk (say so), the check is
  not weakened:
  `check-hermes` (every lit and unit test); `HermesIRTests` again with
  `DeepSubtypeDifferentialTest.RandomPairs` at 200 seeds and depth 4 (a
  scratch edit); the typed benchmarks (`benchmarks/nbody/fully-typed/nbody.js`,
  `benchmarks/octane/richards-typed/richards-typed.js`,
  `benchmarks/raytracer/typed/raytracer.js`) and the wide-union input
  through `hermesc -typed -O -emit-binary > /dev/null`; the issue's
  generator at 16000 and 50000, plus the shallow `g` of Task 2, and the
  class chain of the facts at 16000 plus `g`, through `-typed -O0
  -Xdump-functions=g -dump-ir`.
- [ ] **Step 4: Prove the check bites.** Two mutations in the new walk,
  each caught by a mismatch: take a function's `this` part after its
  parameters (witnesses: a cold signature whose `this` and first parameter
  create fresh entries, caught by ids; a warm one whose parts' IR types
  were already created by lowering other Flow types, while the signature's
  own Flow parts are not yet in the lowering caches, caught only by the
  trace); cache a union whatever `resolved`
  says (witness: `FlowLoweringTest.StaleUnionIsNotCached`).
- [ ] **Step 5: Report** compared calls, processes, mismatches (expected 0),
  per input group, in the task report. Keep the scratch tree.

### Task 4: Compile time (Release)

- [ ] **Step 1: Two Release `hermesc`** (clang, `-DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`): the parent's from Task 1 Step 3, and the
  Task 2 head's.
- [ ] **Step 2: Same bytecode.** For each input below, run both with
  `-emit-binary -out <file>`, check both exit 0, and `cmp` the outputs.
- [ ] **Step 3: Measure** median `instructions:u`, and elapsed time with
  its spread, of 11 interleaved rounds, `perf stat -e
  task-clock,instructions:u hermesc <-O | -typed -O> -emit-binary FILE >
  /dev/null`, over `benchmarks/octane/*.js` (`-O`), the three typed
  benchmarks and the wide-union input (`-typed -O`).
- [ ] **Step 4: Confirm** any |instructions difference| over 0.5% with
  callgrind (`valgrind --tool=callgrind`; no `callgrind_annotate` here:
  read the `summary:`/`totals:` `Ir` line of the output file), and report
  the table.

### Task 5: Close the issue, full verification

**Files:** Modify: `dz/issues/01a2835a-3648-7247-8a4a-dd1cb2fc3c08.md` (via
`dz`).

- [ ] **Step 1: Close** with `DZ_AUTHOR="Tzvetan Mikov <tmikov@gmail.com>"
  dz close 01a2835a-3648 --as fixed -m -`: fixed by `[SH]: Lower Flow types
  on an explicit work stack`; what the walk does; the generator now passes
  `-typed -O0 -Xdump-functions=g -dump-ir` at 50000 (and the plain `-dump-ir`
  result, naming the printer issue if filed); the tests. Commit.
- [ ] **Step 2: ASan Debug** `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8
  ninja -j16 -C $B check-hermes`: 0 unexpected failures.
- [ ] **Step 3: Debugger/JIT config** (`-DHERMES_ENABLE_DEBUGGER=ON
  -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2` on the ASan
  Debug options): `check-hermes`. The only allowed failure is
  `jit/x86-64/strings.js`, and only if a parent build in the same config
  (from `/tmp/sh-parent-src`) fails the same RUN line with the same
  diagnostic.
- [ ] **Step 4: `arc lint`** on the changed files: no new issues.
