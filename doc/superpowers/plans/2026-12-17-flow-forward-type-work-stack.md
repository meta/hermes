# Flow Forward-Type Walks on a Work Stack Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `FlowChecker::FindLoopingTypes` and
`DeclareScopeTypes::completeForwardType` walk Flow types on an explicit
work stack, so a chain or cycle of 100,000 type aliases no longer
overflows the C++ stack, and both compute exactly what they compute today
for every input.

**Architecture:** Each walk becomes a loop over a stack of frames, one
frame per call of today's recursion, that resumes where the call would
have resumed after a nested call returns. The order of every visit and
every side effect stays the same, so the results are the same by
construction. A scratch differential build (not committed) checks that
claim: it runs the old recursive code and the new code on the same state
and compares their traces and results over `check-hermes` and generated
type graphs.

**Tech Stack:** C++17 (Hermes Sema, `lib/Sema/FlowChecker-scopetypes.cpp`),
lit/FileCheck, cmake/ninja with clang, Python 3 for the scratch generator.

**Spec:** dz issue `01a2832c-c807`
(`dz/issues/01a2832c-c807-7203-ad7b-7d7b078246e4.md`). It names the two
walks, gives the two generators (n = 100,000) and the fix: "walk these on
an explicit work stack, as `FlowRelation::Query` and the Flow type
equality now do". The owner's added requirement: the forward-type
completion and the looping-arm classification are identical to today's
for every input, with evidence, and depth tests at the issue's sizes.

## Global Constraints

- Project root `xplat/static_h` in the EdenFS checkout
  `/data/repos/fbsource` (`S=/data/repos/fbsource/xplat/static_h`).
  Never `cd`; use absolute paths or `( cd dir; cmd; )`.
- Only `lib/Sema/FlowChecker-scopetypes.cpp` changes in C++. No change
  to `FlowChecker.h`, `FlowChecker.cpp`, `FlowContext.*`, IRGen, or any
  other walk. `FlowChecker::findLoopingTypes(Type *)` keeps its signature.
- The visit order, the `visited`/path contents at every visit, and the
  order of every side effect (`isLooping` writes, `info` writes,
  `populateTypeAlias`, `canonicalizeUnionType`, `typeAliasResolutions`,
  specializations, `aliasExpansionDepth`, diagnostics) are those of the
  recursion at parent `fdfc1d1e7182`. No memoization, no reordering, no
  new early exits, no new error.
- Build dirs live outside EdenFS: `B=$(mktemp -d /tmp/hermes-build-<purpose>-XXXXXX)`.
  Configure with clang:
  `-DCMAKE_C_COMPILER=/usr/local/bin/clang.par -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`.
  Default config: ASan Debug,
  `-G Ninja -DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS=-O1 -DCMAKE_C_FLAGS=-O1`.
  The existing ASan build of the parent is `/tmp/hermes-build-asan-VB7DiN`
  (incremental rebuilds are fine), the Release one
  `/tmp/hermes-build-rel-tluaq1`. Parent binaries are saved in
  `/tmp/old-bin/hermesc-asan` and `/tmp/old-bin/hermesc-rel`.
- lit: `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j32 ninja -C $B check-hermes`,
  `LIT_FILTER=<regex>` to narrow. If `shermes -exec` tests fail with
  `Resource temporarily unavailable`, use `-j16` and rerun failures alone.
- 80 columns, 2-space indent, a doc comment on every new declaration,
  member names in the local style of `DeclareScopeTypes` (no trailing
  underscore). Comments say what the code is, not what it was.
- Commit with `sl commit <files> -m ...`; the pre-commit hook formats.
  Never `sl amend` an earlier task's commit; never `git`.
- No Codex prompt ever contains sanitizer or crash output.

## Facts the tasks rely on (parent `fdfc1d1e7182`)

`FlowChecker-scopetypes.cpp`:

- `FindLoopingTypes` (`:84-232`): `visited` is the DFS path
  (`SmallSetVector`, pushed on entry `:100`, popped on exit `:109`).
  Revisiting a type on the path (`:101-107`) or entering a type with
  `isLooping` set (`:111-121`, after the insert, so the type itself is
  on the path) marks every type on the path looping. Children, in
  order: union arms (`:170`), tuple elements (`:182`), object fields
  then indexer key then value (`:194-204`), typed function return,
  `this` if present, params (`:210-216`), native function return then
  params (`:222-225`). Every other kind visits nothing (`:134-166`,
  `:229`); `GenericType` is `hermes_fatal` after the insert and the
  looping check (`:139`). The `bool` results are only OR-ed into the
  parent's result, and the root's result is discarded (`:95`): the
  `isLooping` writes are the only effect.
- `completeForwardType(type, visited)` (`:927-1046`) is mutually
  recursive with `completeForwardUnion` (`:1054-1083`),
  `checkResolvedGenericAliasCycle` (`:1141-1153`) and
  `completeForwardGeneric` (`:1160-1381`). Its only callers are the two
  root loops of `completeForwardDeclarations` (`:820-834`), each with a
  fresh `llvh::SetVector<Type *> visited`.
- State a call holds across a nested call: `source` (`:933-936`), the
  union arm copy (`:1067-1071`, `:1149-1152`), the
  `GenericTypeInstantiation` copy `generic` with `isGenericClass` and
  `argsResolved` (`:1163-1202`), the `aliasExpansionDepth` increment and
  its `scope_exit` (`:1259-1261`, live until `completeForwardGeneric`
  returns, i.e. after `completeForwardType(resolved)` `:1334` and the
  arm loop `:1341`), and the `popOnExit` of `visited` (`:987-991`).
  The binding-table scope switch, `ScopeRAII` and
  `genericClassDepth_` saves end before any nested call (`:1266-1312`,
  `:1354` has no nested call after it).
- `GenericTypeInstantiation` fields are written only at construction in
  `resolveTypeAnnotation` (`:633-648`, `:698-701`), except
  `classSpecialization` (`:1366`, `:908`, `:1522`), which the copy never
  reads.
- `TupleType`, `ExactObjectType`, `TypedFunctionType` and
  `NativeFunctionType` are immutable after construction
  (`include/hermes/Sema/FlowContext.h:423-445`, `:529-610`, `:646-706`,
  `:708-750`); `UnionType::setCanonicalTypes` mutates a union in place,
  which is why the arm loops copy the arms.
- Nothing reachable from a walk re-enters the same `DeclareScopeTypes`
  object: `outer.*` calls may build a new `DeclareScopeTypes`
  (`resolveGenericTypeAlias`, `:342-369`), which has its own state.
- A scope declares its types before it parses the annotations of its
  declarations (`FlowChecker::resolveScopeTypesAndAnnotate`,
  `FlowChecker.cpp:2612-2614`), so a cycle that `completeForwardType`
  walked is already marked looping when an inline union reaches it, and
  `FindLoopingTypes` stops at the marked type (`:111`).

Parent behavior on the issue's generators: Release `hermesc` exits 139;
ASan Debug reports a stack overflow in `completeForwardType` and in
`isTypeLooping`. The ASan Debug parent passes the same shape at
n = 20,000 in 0.25 s, so the depth tests at n = 100,000 cost about a
second.

Out of scope, recorded in the report, not fixed here:
- Neither walk keeps a memo across paths, so a DAG of objects with two
  fields pointing to the next level takes time exponential in the depth
  (parent: 0.11 s at depth 22 for `FindLoopingTypes`, doubling per
  level). The new code keeps this behavior.
- `-dump-sema` and `-emit-binary` take cubic time on an acyclic chain of
  n structurally distinct aliased objects (parent: 73 s at n = 1000):
  `TypeInfo::hash` is shallow, so every object collides and each
  collision runs a deep `equals`. The depth tests use cycles, which the
  dumper collapses to one type.
- IRGen's `FlowTypeLowering` depth (dz `01a2835a-3648`) is another
  agent's fix. The depth tests stop at Sema (`-dump-sema`).

## Review Focus

1. Deep chains through every nested kind (tuple element, typed function
   param, return and `this`, object indexer, nullable/union arms):
   expected to complete without overflow and to classify the cycle as
   looping. Each kind is the only edge out of its alias, so skipping one
   leaves the cycle open and flips the classification. Tests:
   `deep-alias-cycle-inline-kinds.js` (Task 1, `FindLoopingTypes` only)
   and `deep-alias-cycle-kinds.js` (Task 2, `completeForwardType` only).
2. Generic alias expansions in sequence: `aliasExpansionDepth` must come
   back to its value after each expansion, including the error exits.
   Test: `generic-alias-sibling-expansions.js` (Task 2), 101 uncached
   expansions in one resolver; Task 3 compares `aliasExpansionDepth`
   after each root, over a corpus with recursive generic aliases
   (`type R<X> = [R<[X]>]`) and failing bounds.
3. A union canonicalized (mutated in place) by a nested frame while an
   outer frame walks its arms: the outer frame must walk the arms it
   copied. Test: Task 3's ordered event comparison over cyclic unions of
   unions.
4. A cycle closed through an alias of a forward generic class (the
   `source` path, which does not enter the path set): expected to stop
   exactly where the recursion stopped. Test: existing
   `test/Sema/flow/*generic*` lit tests plus Task 3's corpus.
5. A type reached twice in one root without a cycle: its frame must
   leave the path before the second visit. Test:
   `forward-type-shared-child.js` (Task 2).

---

### Task 1: `FindLoopingTypes` on a work stack

**Files:**
- Modify: `lib/Sema/FlowChecker-scopetypes.cpp` (`FindLoopingTypes`,
  `:84-232`, and two new file-local helpers above it)
- Create: `test/Sema/flow/deep-alias-cycle-inline-union.js`,
  `test/Sema/flow/deep-alias-cycle-inline-kinds.js`

**Interfaces:**
- Produces (file-local, `static`, above `class FindLoopingTypes`, used
  by Task 2 too):
  - `static size_t numNestedTypes(const TypeInfo *info);` the number of
    nested types of a union (arms), tuple (elements), exact object
    (fields, then 2 if it has an indexer), typed function (1 for the
    return type, 1 if it has `this`, then the params) and native
    function (1 + params); 0 for every other kind.
  - `static Type *nestedType(const TypeInfo *info, size_t i);` nested
    type `i` in the order of the Facts section, `i < numNestedTypes`.
    It returns the stored pointer as is: a null return type would be
    pushed and dereferenced exactly as the recursion dereferenced it.
- `FlowChecker::findLoopingTypes(Type *)` and `FindLoopingTypes(Type *)`
  keep their signatures.

The depth tests of this task declare no union in any alias: a union
alias would make `completeForwardType` walk and mark the cycle first,
and `FindLoopingTypes` would stop at the marked `A0` (`:111`).
`deep-alias-cycle-inline-union.js` uses n = 100,000 (the issue's size);
the kinds test uses n = 100,002, a multiple of its period 6, so the
cycle's aliases fall into 6 structural classes and the dumper collapses
them (an n that is not a multiple makes all n types distinct, and the
dumper's shallow hash then costs cubic time).

- [ ] **Step 1: Write the depth tests**

Each test file is itself the generator, run by `%hermes`; its output is
the typed program. `test/Sema/flow/deep-alias-cycle-inline-union.js`:

```js
// (license header as in other test files)

// RUN: %hermes %s > %t.js
// RUN: %hermesc -typed -dump-sema %t.js | %FileCheck %s

// A cycle of 100,000 aliases A_i = {+next: A_(i+1)} reaches
// FindLoopingTypes through the inline union of f's parameter
// (dz 01a2832c-c807). The walk used to recurse once per alias and
// overflowed the C++ stack. B sorts after A0 by field name, so B listed
// first shows that A0 is a looping arm. The dumper collapses the cycle
// to one type.

// CHECK: %function.{{[0-9]+}} = function(x: %union.[[U:[0-9]+]]): void
// CHECK: %union.[[U]] = union(%object.[[B:[0-9]+]] | %object.[[A:[0-9]+]])
// CHECK: %object.[[B]] = object({
// CHECK-NEXT:   +z: number
// CHECK-NEXT: })
// CHECK: %object.[[A]] = object({
// CHECK-NEXT:   +next: %object.[[A]]
// CHECK-NEXT: })

var n = 100000;
var lines = [];
for (var i = 0; i < n; ++i)
  lines.push('type A' + i + ' = {+next: A' + ((i + 1) % n) + '};');
lines.push('type B = {+z: number};');
lines.push('function f(x: A0 | B): void {}');
print(lines.join('\n'));
```

The order of the type lines in the dump follows type ids; adjust the
CHECK order (not the content) to the real dump, and keep `CHECK-NEXT`
inside each object.

`test/Sema/flow/deep-alias-cycle-inline-kinds.js`: same form,
n = 100,002, alias `A_i`'s right-hand side by `i % 6`, with `N` for
`A_((i+1) % n)`: `0: {+next: N}`, `1: [N, number]`,
`2: (this: N) => void`, `3: (x: N) => void`, `4: () => N`,
`5: {+[k: string]: N}`; then `type B = {+z: number};` and
`function f(x: A0 | B): void {}`. A test comment states that each alias
has one edge to the next, so a nested kind the walk skipped would leave
the cycle open and A0 non-looping, sorted before B. CHECK lines, written
from the real dump: f's parameter union lists the B object first and
the A0 object second, and the A0 object's field is the tuple type.

- [ ] **Step 2: Run them on the parent build and see them fail**

Run: `ASAN_OPTIONS=detect_leaks=0 LIT_FILTER=deep-alias-cycle-inline ninja -C /tmp/hermes-build-asan-VB7DiN check-hermes`
(before rebuilding with the change). Expected: both FAIL, hermesc dies
(stack overflow in `isTypeLooping`). Record the failure mode in one
line; do not paste the sanitizer report anywhere else.

- [ ] **Step 3: Rewrite `FindLoopingTypes`**

Replace the recursive `isTypeLooping`/`isLooping` overloads with:
- members `llvh::SmallSetVector<Type *, 4> visited{}` (the path, as
  today) and `llvh::SmallVector<uint32_t, 4> next{}` (for each type on
  the path, the index of its next nested type);
- `bool enter(Type *type)`: insert into `visited`; if not inserted, mark
  the path and return false; if `type->isLooping`, mark the path, pop
  and return false; if `type->info` is a `GenericType`,
  `hermes_fatal("GenericType must be instantiated before checking for loops")`;
  if `numNestedTypes(type->info) == 0`, pop and return false; else push
  0 on `next` and return true;
- `void markPathLooping()`: `isLooping = true` on every type in
  `visited`;
- the constructor: `enter(root)`, then loop while `next` is non-empty:
  if `next.back() < numNestedTypes(visited.back()->info)`, take
  `nestedType(visited.back()->info, next.back()++)` and `enter` it;
  else pop both stacks.

Update the class comment: the path and the order are the recursion's,
and the walk is iterative so depth is bounded only by memory.

- [ ] **Step 4: Build and run the new tests and the Flow tests**

Run: `ninja -C /tmp/hermes-build-asan-VB7DiN hermesc hermes shermes`, then
`ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j32 LIT_FILTER='Sema/flow|deep-alias' ninja -C /tmp/hermes-build-asan-VB7DiN check-hermes`.
Expected: all pass. Report each new test's time.

- [ ] **Step 5: Show the tests can fail**

Mutations, one at a time, rebuild, run, restore:
(a) in `enter`, drop `markPathLooping()` on the revisit branch → both
new tests FAIL on the union order; (b) make `numNestedTypes` and
`nestedType` both treat a typed function as having no `this` →
`deep-alias-cycle-inline-kinds.js` FAILS. Each failure must be the
CHECK on the union order after hermesc exits 0, not a crash. Record
each.

- [ ] **Step 6: Commit**

`sl commit lib/Sema/FlowChecker-scopetypes.cpp test/Sema/flow/deep-alias-cycle-inline-union.js test/Sema/flow/deep-alias-cycle-inline-kinds.js -m "[SH]: Find looping Flow types on a work stack"`

---

### Task 2: `completeForwardType` on a work stack

**Files:**
- Modify: `lib/Sema/FlowChecker-scopetypes.cpp` (`DeclareScopeTypes`:
  `completeForwardDeclarations` root loops `:820-834`,
  `completeForwardType`, `completeForwardUnion`,
  `checkResolvedGenericAliasCycle`, `completeForwardGeneric`)
- Create: `test/Sema/flow/deep-alias-cycle-union.js`,
  `test/Sema/flow/deep-alias-cycle-kinds.js`,
  `test/Sema/flow/forward-type-shared-child.js`,
  `test/Sema/flow/generic-alias-sibling-expansions.js`

**Interfaces:**
- Consumes: `numNestedTypes`, `nestedType` (Task 1).
- Produces: `void completeForwardType(Type *root)` (no `visited`
  parameter); the two root loops call it instead of building a
  `SetVector`. `completeForwardUnion`, `checkResolvedGenericAliasCycle`
  and `completeForwardGeneric` disappear as recursive functions. New
  private helpers, each taking the top frame and setting its `step` on
  every path (or pushing a child after setting it):
  `void beginForwardGeneric(CompleteFrame &f)` (`:1163-1188`),
  `void completeForwardGenericArgs(CompleteFrame &f)` (`:1204-1381`),
  `void startResolvedAliasArms(CompleteFrame &f, CompleteStep after)`
  (`:1141-1153`), and `void checkForwardTypeCycle(Type *type)`
  (`:953-983`, no step: its caller sets `Finish`).

**The algorithm.** One frame per call of today's `completeForwardType`.
New `DeclareScopeTypes` members, each with a doc comment:

```cpp
enum class CompleteStep : uint8_t {
  Begin,                   // :928-1013, up to the first nested call
  AliasSourceDone,         // after completeForwardType(source)  :935
  GenericAliasTargetDone,  // after completeForwardType(alias)   :999-1000
  GenericArgs,             // the argument loop                 :1190-1202
  GenericExpansionDone,    // after completeForwardType(resolved) :1339-1341
  GenericDone,             // completeForwardGeneric returns
  Dispatch,                // :1022-1041, on the current type->info
  Arms,                    // a loop over copied union arms
  UnionArmsDone,           // :1079-1082
  Nested,                  // tuple/object/function children
  Finish,                  // popOnExit, then the frame is gone
};
struct CompleteFrame {
  Type *type;                     // the call's argument
  Type *source = nullptr;         // AliasSourceDone
  TypeInfo *info = nullptr;       // Nested: type->info read at Dispatch
  uint32_t armsBegin = 0;         // Arms: start in completeArms
  uint32_t next = 0;              // next arm, argument or child
  CompleteStep step = CompleteStep::Begin;
  CompleteStep afterArms = CompleteStep::Finish;
  bool inVisited = false;         // inserted into completeVisited
  bool isGenericClass = false;    // generic steps
  bool argsResolved = true;       // GenericArgs
  bool expanding = false;         // incremented aliasExpansionDepth
};
llvh::SmallVector<CompleteFrame, 8> completeFrames{};
llvh::SetVector<Type *> completeVisited{};   // today's `visited`
llvh::SmallVector<Type *, 8> completeArms{};  // arm copies, LIFO
llvh::SmallVector<GenericTypeInstantiation, 2> completeGenerics{};
    // today's `generic` copies, one per frame in a generic step, LIFO
```

`completeForwardType(root)` asserts all four stacks are empty, pushes a
`Begin` frame for `root` and runs `while (!completeFrames.empty())` with
`CompleteFrame &f = completeFrames.back()` and a `switch (f.step)`.
Pushing a frame (`completeFrames.push_back({t})`) invalidates `f`: set
every field of `f` first, push, then end the step. No step returns from
`completeForwardType` before the stack is empty. Steps, each a
transcription of the cited lines:

- `Begin`: if `getForwardGenericClassAliasSource(type)` gives `source`:
  `f.source = source`, `f.step = AliasSourceDone`, push `source`. Else
  insert into `completeVisited` and mark looping as `:940-944`. Not
  inserted: `checkForwardTypeCycle(type)`, then `f.step = Finish` (with
  `inVisited` false). `checkForwardTypeCycle` is `:949-983`: its two
  `return`s return from the helper, the error branch prints no
  "Completed cyclic forward type" line, the other branch does.
  Inserted: `f.inVisited = true`; an alias of a `GenericType`
  (`:995-997`): `f.step = GenericAliasTargetDone`, push
  `aliasIt->second`; a forward generic (`:1005-1007`, with its assert):
  `beginForwardGeneric(f)`; else `f.step = Dispatch`.
- `beginForwardGeneric(f)`: the early return of `:1168-1172` →
  `f.step = Dispatch`. Else push a copy of
  `forwardGenericInstantiations.at(type)` on `completeGenerics`, set
  `f.isGenericClass` from its `typeDecl`, install the temporary class of
  `:1174-1186`, `f.argsResolved = true`, `f.next = 0`,
  `f.step = GenericArgs`.
- `GenericArgs` (`generic = completeGenerics.back()`): if `f.next > 0`
  and `isUnresolved(generic.typeArgTypes[f.next - 1])`: a generic class
  → `f.step = GenericDone` and the step ends there (`:1197-1198`
  returns); else `f.argsResolved = false`. Then if
  `f.next < generic.typeArgTypes.size()`, push
  `generic.typeArgTypes[f.next++]`; else
  `completeForwardGenericArgs(f)`.
- `completeForwardGenericArgs(f)`: `:1204-1381` with `generic` =
  `completeGenerics.back()` (nothing it calls touches that vector), its
  `typeDecl` from that copy and `f.isGenericClass` for
  `isGenericClass`. Its exits: the cached case (`:1233-1242`) ends with
  `startResolvedAliasArms(f, GenericDone)`; the increment `:1259` sets
  `f.expanding = true` instead of a `scope_exit`; the expansion case
  ends `typeAliasResolutions[type] = resolved; populateTypeAlias(type);`
  then `f.step = GenericExpansionDone` and pushes `resolved`; every
  other `return` and the end of the class path (`:1376-1380`, which
  falls off the end today) set `f.step = GenericDone`.
- `GenericExpansionDone`: `:1339-1340`, then
  `startResolvedAliasArms(f, GenericDone)`.
- `GenericDone`: if `f.expanding`, `--aliasExpansionDepth` and clear it;
  pop `completeGenerics`; `f.step = Dispatch`.
- `GenericAliasTargetDone`: `populateTypeAlias(type)`, then
  `startResolvedAliasArms(f, Finish)`.
- `startResolvedAliasArms(f, after)` (today's
  `checkResolvedGenericAliasCycle`): if `type->info` is a union, copy
  its arms to `completeArms`, `f.armsBegin = ` the old size,
  `f.next = 0`, `f.afterArms = after`, `f.step = Arms`; else
  `f.step = after`.
- `Dispatch`: a union already canonical (`:1060`) → `Finish`; another
  union → copy its arms as above with `afterArms = UnionArmsDone`; a
  tuple, exact object or typed function → `f.info = type->info`,
  `f.next = 0`, `f.step = Nested`; anything else → `Finish`.
- `Arms`: if `f.armsBegin + f.next < completeArms.size()`, push
  `completeArms[f.armsBegin + f.next++]`; else truncate `completeArms`
  to `f.armsBegin` and `f.step = f.afterArms`.
- `UnionArmsDone`: `:1079-1082` verbatim, then `Finish`.
- `Nested`: if `f.next < numNestedTypes(f.info)`, push
  `nestedType(f.info, f.next++)`; else `Finish`.
- `AliasSourceDone`: `syncForwardGenericClassAlias(type, f.source)`,
  `Finish`.
- `Finish`: if `f.inVisited`, `completeVisited.pop_back()`; pop the
  frame. Keep the `LLVM_DEBUG` lines at the matching points.

The doc comment of `completeForwardType` says it is the recursion of
the parent run on a work stack: one frame per call, resuming at the
step after the nested call, with the path in `completeVisited`.

- [ ] **Step 1: Write the tests**

`test/Sema/flow/deep-alias-cycle-union.js`, generator form as in Task 1:
the issue's first program with `B` in place of `number`, n = 100,000:

```js
// RUN: %hermes %s > %t.js
// RUN: %hermesc -typed -dump-sema %t.js | %FileCheck %s

// CHECK: %function.{{[0-9]+}} = function(x: %union.[[U:[0-9]+]]): %union.[[U]]
// CHECK: %union.[[U]] = union(%object.[[B:[0-9]+]] | %object.[[A:[0-9]+]])
// (then the two objects exactly as in Task 1)

var n = 100000;
var lines = [];
for (var i = 0; i < n; ++i)
  lines.push('type A' + i + ' = {+next: A' + ((i + 1) % n) + '};');
lines.push('type B = {+z: number};');
lines.push('type U = A0 | B;');
lines.push('function f(x: U): U { return x; }');
print(lines.join('\n'));
```

with a comment saying the union alias reaches `completeForwardType`,
which recursed per alias (dz 01a2832c-c807), and that `x: U` parses no
union annotation, so only `completeForwardType` classifies A0.

`test/Sema/flow/deep-alias-cycle-kinds.js`: n = 100,002, period 7: the
six kinds of `deep-alias-cycle-inline-kinds.js` plus `6: ?N`; then
`type B = {+z: number};`, `type U = A0 | B;` and
`function f(x: U): void {}` (no inline union, so only
`completeForwardType` classifies). It goes through `Nested` (tuple,
function `this`, param and return, indexer) and `Arms` (the nullable
unions) at depth. CHECK lines from the real dump: U lists the B object
first and the A0 object second. The test comment derives why.

`test/Sema/flow/forward-type-shared-child.js` (small, inline program):
`type E = {+x: number}; type D = {+a: E, +b: E};`
`type W = {+w: D | {+y: string}};` and `function f(w: W): void {}`.
The union inside W is the only forward union, so there is one root (an
alias whose right-hand side is the union itself would add a second root,
and the empty-stack assert there would mask the mutation). E is reached
twice under that root, with no cycle; D is non-looping and sorts before
`{+y: string}`. CHECK: the union lists the D object first. If D were
marked looping it would be listed last; `{+y: string}` shares no type
with D, so a stale path cannot mark it looping too.

`test/Sema/flow/generic-alias-sibling-expansions.js` (small, generated
inline in the file by hand or by a short loop in a generator file):
`type G<T> = {+v: T};` and one alias whose right-hand side is a union of
101 distinct uncached instantiations, `G<0> | G<1> | ... | G<100>`,
used by a function parameter. Each instantiation misses the
specialization cache and expands once (`:1223-1259`). CHECK: no
"too deeply nested generic type alias expansion" diagnostic (lit fails
on a non-zero exit; add `-Werror` if the test style allows), and the
union has 101 object arms (check the first and last). If number literal
type arguments are not accepted, use 101 distinct object types
`{+k0: number}` ... `{+k100: number}`.

- [ ] **Step 2: See them fail on the parent build**

As Task 1 Step 2, filter
`deep-alias-cycle-union|deep-alias-cycle-kinds|forward-type-shared-child|generic-alias-sibling`.
Expected: the two deep tests FAIL (stack overflow); the two small tests
PASS on the parent (they pin behavior the change must keep).

- [ ] **Step 3: Implement the algorithm above**

- [ ] **Step 4: Build and run**

`ninja -C /tmp/hermes-build-asan-VB7DiN hermesc hermes shermes`, then
`ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j32 LIT_FILTER='Sema|deep-alias|forward-type|generic-alias' ninja -C /tmp/hermes-build-asan-VB7DiN check-hermes`.
Expected: all pass. Report each new test's time.

- [ ] **Step 5: Show the tests can fail**

Mutations, one at a time, each must fail the named test, then restore:
(a) `Finish` skips `completeVisited.pop_back()` →
`forward-type-shared-child.js` fails on the union order after hermesc
exits 0 (one root, so the empty-stack assert is not what catches it);
(b) `GenericDone` skips `--aliasExpansionDepth` →
`generic-alias-sibling-expansions.js` fails with the depth diagnostic;
(c) `Dispatch` returns `Finish` for tuples →
`deep-alias-cycle-kinds.js` fails on the union order;
(d) `Arms` skips the last arm → `deep-alias-cycle-kinds.js` fails.

- [ ] **Step 6: Commit**

`sl commit lib/Sema/FlowChecker-scopetypes.cpp test/Sema/flow/deep-alias-cycle-union.js test/Sema/flow/deep-alias-cycle-kinds.js test/Sema/flow/forward-type-shared-child.js test/Sema/flow/generic-alias-sibling-expansions.js -m "[SH]: Complete forward Flow types on a work stack"`

---

### Task 3: Differential equivalence check (scratch, not committed)

Deliverable: an evidence file `<sdd workspace>/equivalence.md` with the
counts and commands below, and the scratch sources kept under
`/tmp/flow-equiv/` (never in the repo).

**Files (all outside the repo):**
- `/tmp/flow-equiv/src/`: `rsync -a $S/ /tmp/flow-equiv/src/` of the
  tree at Task 2's commit, with the harness patched in.
- `/tmp/flow-equiv/gen.py`: the type-graph generator.
- `/tmp/flow-equiv/harness.patch`: `diff -ru` of the scratch tree
  against the commit, saved for the record.

- [ ] **Step 1: Stable ids.** Add a scratch `uint32_t equivSeq` to
  `Type`, `TypeInfo` and `ESTree::Node`, set from global counters in
  their constructors. Ids of objects created before a `fork()` are equal
  on both sides; ids of objects created after it are equal only if both
  sides allocate in the same order, which the event comparison checks
  (each event carries the ids it touches).

- [ ] **Step 2: Old code side by side.** Paste the parent's
  `FindLoopingTypes` as `OldFindLoopingTypes` and the parent's
  `completeForwardType`, `completeForwardUnion`,
  `checkResolvedGenericAliasCycle` and `completeForwardGeneric` as
  `old*` members of `DeclareScopeTypes`, verbatim (`sl cat -r
  fdfc1d1e7182`), except for the hooks below. A process-global engine
  flag (`old` or `new`) selects which walk every entry point runs,
  including the walks of `DeclareScopeTypes` objects created inside a
  walk (`resolveGenericTypeAlias`, `:342-369`) and `findLoopingTypes`
  calls made inside one.

- [ ] **Step 3: Ordered events.** A scoped recorder (a stack; nested
  comparisons never share one). Events, each with the ids it touches:
  walk-call entry (type, info, info kind, `isLooping`, path size before
  the insert) and exit (type, info, `isLooping`, path size after the
  pop); path insert and remove; every `isLooping` write that changes
  the flag; calls of the shared helpers `populateTypeAlias` (type, info
  after), `canonicalizeUnionType` (type, info after, numNonLooping,
  arms), `syncForwardGenericClassAlias`, `finalizeTempClass`, writes to
  `typeAliasResolutions`, `unresolvedAliasExpansions` and
  `classSpecialization`, `addSpecialization` (generic node, arg info
  ids, value id), `aliasExpansionDepth` changes, `tempClasses` inserts
  and `users` pushes, pushes to `deferredParseGenerics`,
  `deferredGenericBoundChecks` and `outer.typecheckQueue_`; every direct
  `->info =` assignment in the file (old code, new code and helpers, via
  a scratch logging macro: type id, old info id, new info id); and
  every diagnostic (kind, location offset, text), recorded where
  `SourceErrorManager` generates it, before any buffering, not in the
  print handler.

- [ ] **Step 4: Compare `FindLoopingTypes` in process.** At an
  outermost `findLoopingTypes` call in a process whose engine is `new`
  and that is not a fork child: run the old walk with its own recorder,
  reset the flags it changed, run the new walk with another, compare
  the two (visits and flag changes, in order). Inside a fork child, and
  nested in a compared walk, run only the selected engine. A mismatch
  writes both records to `/tmp/flow-equiv/mismatch-<pid>.txt` (a fixed
  path: lit filters the environment) and calls `abort()`. Append the
  query count per process to `/tmp/flow-equiv/counts-flt.txt` at exit.

- [ ] **Step 5: Compare `completeForwardType` across `fork()`.** At each
  root call of an outermost `completeForwardDeclarations` (not nested in
  another walk, not in a fork child): `fork()`. The child sets the
  engine to `old`, redirects fds 1 and 2 to `/dev/null` after
  installing the diag capture, runs the old walk, writes its event list
  and the digest to a pipe as a length-framed message with checked
  writes, and `_exit(0)`s. The parent runs the new walk, builds the
  same, reads the child's with checked reads, `waitpid`s and compares.
  Digest after the root, serialized in a fixed order (unordered maps
  sorted by key id): for every `Type` created so far, by id: `info` id
  and `isLooping`; for every `TypeInfo`: its kind, for a union
  `numNonLoopingTypes` and the arm ids, for a `ClassType` its
  initialized flag and, only when it is initialized (temporary classes
  from `:1174-1186` stay uninitialized, and `getFields()` and
  `getSuperClass()` assert on them), its superclass id, constructor,
  home-object and static-object type ids, field names with type ids,
  and the ids of its accessors and overloads; tuples, objects,
  functions and literals are immutable; `typeAliasResolutions` in
  order; `forwardGenericInstantiations` in order (key id,
  `classSpecialization` node id); `forwardUnions` ids;
  `unresolvedAliasExpansions` entries (alias node id, arg ids → value
  id); `tempClasses` (key id → `finalClass` id, users); the sizes of
  the deferred queues; `aliasExpansionDepth`; `aliasExpansionLimitHit`;
  the id counters. A child that dies, a short read or a non-zero wait
  status counts as "old crashed" with the root's program noted. Count
  completed comparisons to `/tmp/flow-equiv/counts-cft.txt`. A directed
  fixture must show a nested walk inside a compared root. Superclass type
  arguments (`extends Base<G<T>>`) and field annotations are parsed
  after the walk (deferred `parseClassType`), so the generic alias must
  sit in the superclass expression itself, which specialization visits
  during the walk: e.g. `type G<X> = {+v: X} | null;`,
  `class Base {}`, `class C<T> extends (Base: G<T>) {}` and
  `type U = C<number> | null;` (invalid is fine if the inner walk runs
  before the diagnostic). Its event list must show the inner
  `DeclareScopeTypes` walk's entry and exit events between the outer
  root's entry and exit; if this shape does not nest, find one that
  does (instrument the nesting depth over check-hermes and the corpus)
  and document it, or document that no input nests.

- [ ] **Step 6: Prove the harness catches a difference.** In the scratch
  tree, (a) swap the indexer key and value order in `nestedType`; (b)
  make `Finish` skip the `completeVisited` pop; (c) move the
  `populateTypeAlias(type)` of `GenericAliasTargetDone` after the arms.
  Each must produce a mismatch on `check-hermes`'s `Sema/flow` tests or
  on a corpus program named in the evidence; restore.

- [ ] **Step 7: Generator.** `gen.py --seed S --count N --out DIR`
  writes N programs. Each has 1-30 aliases at the top level and 0-2
  functions with local aliases; right-hand sides drawn from:
  primitives, literals (`'a'`, `1`, `true`), alias references (forward,
  backward, self), exact objects with variance and optional indexers,
  tuples, unions of 2-4 arms, `?T`, typed functions with `this`,
  optional and rest params (`...r: T[]`), `T[]`, generic aliases
  (`type G<X> = ...`, including `type R<X> = [R<[X]>]` and bounded
  params), generic classes `class C<X> { f: X; }` and `C<T>` (some
  whose field types use generic aliases, to start nested
  `DeclareScopeTypes` walks), plain classes; plus functions whose
  parameter and return annotations are inline unions and nullables of
  those types. Invalid programs are fine: their diagnostics are part of
  the comparison.

- [ ] **Step 8: Run.** Build the scratch tree (ASan Debug, its own build
  dir). Run (a) its `check-hermes` in full except the deep tests, which Step 9
  covers (the old recursion in process would overflow on them): the
  bundled lit has no `LIT_FILTER_OUT`, so use
  `LIT_FILTER='^(?!.*deep-alias-cycle)'` and confirm from lit's
  execution results (e.g. its JSON output; `--show-tests` lists before
  filtering) that they did not run; (b) the generator corpus,
  seeds 1-5 × 2,000 programs, each through `hermesc -typed -dump-sema`.
  Report per run: processes, completed `FindLoopingTypes` comparisons,
  completed `completeForwardType` comparisons, programs that reached
  neither walk, old-crashed children, timeouts (60 s per program),
  harness mismatches. Expected: 0 mismatches, 0 crashes, 0 timeouts.

- [ ] **Step 9: Deep inputs, across processes.** Forking per root is too
  slow at depth (the kinds test has about 30,000 roots), so add a mode
  to the scratch binary, read from `FLOW_EQUIV_MODE=old|new` and
  `FLOW_EQUIV_OUT=<file>` (not under lit): no fork and no in-process
  comparison; every walk uses the named engine and streams its events
  (Step 3) to the file. Each `DeclareScopeTypes` writes its resolver
  summary (the resolver part of the Step 5 digest) in its destructor,
  while its maps are alive; the type digest is written from the
  `FlowContext` destructor, before the context's types are freed; the
  completion marker follows a successful serialization. Run the programs of the four new deep tests and 20 generated
  deep programs
  (chains and cycles of 20,000-100,000 aliases, each kind, acyclic ones
  through `-typed -dump-transformed-js > /dev/null` to avoid the
  dumper's cubic cost) once with `old` under `ulimit -s unlimited` and
  once with `new`, and `cmp` the two files only after checking that
  both processes exited 0 and both files end with the marker. First run
  `new` twice on one program to confirm the stream is deterministic.
  Expected: identical streams; report sizes and event counts.

- [ ] **Step 10: End to end.** Over the corpus of Step 8(b), compare
  stdout, stderr and exit code of `/tmp/old-bin/hermesc-rel` with a
  Release build of Task 2's commit, both with `-typed -dump-sema`.
  First confirm the parent is deterministic: two runs of it on the
  corpus agree. Expected: identical.

---

### Task 4: Full verification and compile time

Deliverable: `<sdd workspace>/verification.md`.

- [ ] **Step 1:** ASan Debug `check-hermes` in full on Task 2's commit:
  expected 0 unexpected failures; record the summary line.
- [ ] **Step 2:** Debugger/JIT config, fresh build dir: ASan Debug plus
  `-DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2`;
  `check-hermes` in full; the only allowed failure is
  `jit/x86-64/strings.js` (fails on master).
- [ ] **Step 3:** `update-lit` on the ASan build changes nothing
  (`sl status` clean); `arc lint` on the changed files is clean.
- [ ] **Step 4: BUCK lit.** Try the BUCK lit runner on the new test
  files (`buck2 test` on the `xplat/static_h` lit target with a filter,
  if the runner supports one). The generator line runs under `%hermes`,
  which the BUCK runner also substitutes, with `-Xjit=force` added
  when `jit_enabled == 2`. If BUCK cannot run here within 30 minutes, record that
  and why.
- [ ] **Step 5: Compile time.** Release builds of the parent
  (`/tmp/old-bin/hermesc-rel`) and of Task 2's commit (new build dir,
  the same cmake options). Inputs:
  `benchmarks/raytracer/typed/raytracer.js`,
  `benchmarks/nbody/fully-typed/nbody.js`,
  `benchmarks/octane/richards-typed/richards-typed.js`,
  `benchmarks/widgets/simple-classes/widgets.js`; two synthetic inputs:
  `walks-alias.js` (2,000 groups `type Pk = {+a: Qk | null, +b: number};`
  `type Qk = [Pk, string] | Pk;` and `function fk(x: Qk): void {}`:
  `completeForwardType` over fresh unions) and `walks-inline.js` (2,000
  groups `type Pk = {+a: Qk, +b: number}; type Qk = [Pk, string];` with
  no union alias, and `function gk(x: Pk | number): void {}`:
  `FindLoopingTypes` over fresh cycles); and
  `benchmarks/octane/richards.js` untyped as a control. Confirm with
  the Task 3 harness counters that each synthetic input runs the walk it
  names (counts of roots, frames or visits). Command:
  `hermesc -typed -O -emit-binary IN > /dev/null` (stdout redirect;
  `-out=/dev/null` fails; every sample must exit 0), and for the two
  synthetic inputs also `hermesc -typed -dump-transformed-js IN >
  /dev/null` (Sema without IRGen). Median `instructions:u` (`perf stat
  -x, -e instructions:u,task-clock`) of 11 interleaved rounds, old vs
  new, as a table of percentages with the task-clock medians beside
  them. Confirm any instruction difference over 0.5% with `valgrind
  --tool=callgrind` (parse `summary:`/`totals:` from the output file;
  there is no `callgrind_annotate`), and report both numbers.

---

### Task 5 (controller): close the issue, squash, message

Done by the controller at the squash: `dz close` the issue with
resolution fixed and a log line naming the fix (`dz help agents` for
the exact command), fold it into the single commit, write the message
with the `tightening-commit-messages` skill: what overflowed, the
work-stack design, why the results are unchanged, the test plan with
each test's failure mode, the equivalence counts and the compile-time
table.

## Outcome

Departures from the plan text above:

- `FindLoopingTypes::enter` returns `void` (its result was unused).
- The plan's `completeForwardGenericArgs` is named `specializeForwardGeneric`;
  four more step helpers exist: `beginForwardType`, `dispatchForwardType`,
  `finishDispatch`, `startArms`.
- Kind 3 of both kinds tests is `(this: number, x: N) => void`, to cover the
  parameter index after `this`.
- `-typed -dump-transformed-js` aborts on the typed inputs tested (parent
  too), so the deep cross-process runs and the Sema-only timings used
  `-dump-transformed-ast` / `-dump-sema`.
- Generic-alias chains in the generated deep corpus ran at 300 aliases (cubic
  time outside the walks).
- Native function types cannot be written as annotations, so
  `FindLoopingTypes`' native-function edges are unreachable from
  `parseUnionTypeAnnotation` / `parseNullableTypeAnnotation`.
- No input in check-hermes or the generated corpus reached the generic-class
  exit taken when `findDeclType` returns null for the specialization (a cached
  specialization whose class type is not recorded yet); the new code is a
  plain transcription of the parent's exit.
- Not fixed, out of scope: the exponential DAG behavior and the cubic
  dumper/lowering hash collisions listed above, and three pre-existing
  assertion failures the generator reached in both old and new code (missing
  forward generic instantiation in `completeForwardType`, an uninitialized
  class in a bound check, recursive unions in `OrderQuery`).
