# JSON.stringify Array Fast Path Revalidation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

> **Superseded in part:** the final code does not re-run the full `arrayFastPathCheck` after each object; see "Addendum: performance (after review)" at the end.

**Goal:** `JSON.stringify` of an array gives the spec result even when
serializing one element runs code that changes the array or its
prototype chain.

**Architecture:** `JSONStringifyer::operationJA` reads elements straight
from indexed storage after one `arrayFastPathCheck`. Serializing an
element can run user code (`toJSON`, getters, `valueOf`/`toString` of
wrapper objects, nested serialization), and the loop then re-checks only
the receiver's class and end index. Instead, after serializing an
element that can run user code (an object or a BigInt; no replacer
function is allowed on this path), re-run the full `arrayFastPathCheck`
before reading the next element; if it fails, finish with the existing
slow path, which does a `[[Get]]` per index. Non-BigInt primitives and holes run
no JS, so their elements skip the full re-check (the loop only classifies
each element and tests a flag).

**Tech Stack:** C++17 (VM runtime), lit/FileCheck.

**Spec:** dz issue `01a2917d-4f75`
(`dz/issues/01a2917d-4f75-757c-8791-3c1c646480c2.md`) and ES2025
25.5.2.6 SerializeJSONArray (it snapshots `LengthOfArrayLike(value)`
and, for each index, calls SerializeJSONProperty with the index string
and the array as holder, which does `Get(holder, key)` first).
Closed by this change. The issue names only the prototype half; the
audit below found that the receiver half is also unchecked, which this
change fixes too and records on the issue.

## Facts the plan builds on (a3563afabe18)

- `lib/VM/JSLib/RuntimeJSONStringify.cpp:695-790` `operationJA`:
  `:731-740` takes the fast path when the receiver is a `JSArray`, the
  length is in (0, 2^32), there is no replacer function, and
  `arrayFastPathCheck(runtime_, arr, runtime_.classJSArray, len)`
  passes. `:745-747` breaks to the slow path only if the class changed
  or `index >= getEndIndex()`. `:757` reads
  `getIndexedStorageUnsafe(runtime_)->at(index)` (no `beginIndex`
  adjustment, no null check), `:760-763` prints `null` for an empty
  slot. `:777-790` is the slow path (`operationStr`, a full `[[Get]]`).
- User code inside the loop: `toJSON` lookup and call (`:376`, `:397`),
  only for an object or BigInt value (SerializeJSONProperty step 2;
  `:360`), `valueOf`/`toString` of `Number`/`String` objects (`:439`,
  `:447`), and anything nested serialization runs. A primitive that is
  not a BigInt, or a hole, runs no JS: the callable replacer is excluded
  from the fast path (`:733`).
- `lib/VM/JSLib/Array.cpp:534-617` `arrayFastPathCheck` establishes:
  class (when one is passed) and class flags, `beginIndex == 0`,
  `elemCount == len`, the parent is `Array.prototype`, `Array.prototype`
  has no elements (checked on every call, `:610-611`), and the
  parent-cache epoch matches (`:614-615`); when the epoch moved it calls
  `checkAndCacheProtoForFastPath` (`:488-531`), which walks the chain and
  may change classes (`setCachedUsingEpoch`), so it can allocate.
  `include/hermes/VM/JSLib.h:107-111` declares it.
- An element added to `Array.prototype`'s indexed storage changes no
  class and does not bump the epoch; only the `getElemCount()` check
  sees it. An accessor on `Array.prototype`, or a named index-like
  property added to another epoch-tracked prototype, bumps the epoch
  (through the class change, or `updateClass` for a dictionary class);
  deeper objects with indexed storage were rejected when the chain was
  certified (`Array.cpp:520-523`).
- The receiver's storage: `arr.length = 0; arr[5] = 'x'` moves
  `beginIndex` to 5 without changing the class (`JSArray.cpp:162`,
  `:214`); `getEndIndex()` still exceeds the next index. Growing the
  storage (`push`) makes `elemCount != len` and drops to the slow path,
  which is correct; assigning a larger `length` alone leaves the storage
  count unchanged and keeps the fast path.
- Audit of every `arrayFastPathCheck` caller
  (`/data/users/tmikov/scratch/jsarray-sparse-review/json-fastpath/audit.md`):
  only `operationJA` reads directly from the receiver's indexed storage
  after user code without repeating the check (`join` drops its storage
  reference before an object conversion and continues with generic
  lookups, `Array.cpp:1334`). Reproduced with a 2026-11-26 Debug build
  against node 16 (the Release outcomes are inferred from the code; the
  runs observed Debug assertions):

| repro (toJSON of element 0 does, returns 0) | node | Hermes |
|---|---|---|
| `Object.defineProperty(Array.prototype, 1, {get() { return 42; }, configurable: true})`, on `[x, , 2]` | `[0,42,2]` | `[0,null,2]` |
| `Array.prototype[1] = 42` | `[0,42,2]` | `[0,null,2]` |
| `Object.prototype[1] = 42` | `[0,42,2]` | `[0,null,2]` |
| `Object.setPrototypeOf(Array.prototype, {1: 42})` | `[0,42,2]` | `[0,null,2]` |
| `arr.length = 0; for (i = 2; i < 8; ++i) arr[i] = i`, on `[x, 'a', 'b', 'c', 'd', 'e']` (begin index 2, count 6 = len) | `[0,null,2,3,4,5]` | `[0,3,4,5,6,7]` |
| `JSON.stringify([[x], , 2], [], 2)` where `x.toJSON` does `Array.prototype[1] = 42` | `[[0],42,2]` (indented) | `null` for the hole |
| `arr.length = 0; arr[5] = 'x'`, on `[x, 1, 2]` | `[0,null,null]` | assertion `index < size()` (Release: out-of-bounds read) |
| `arr.length = 0; arr[5] = 'x'; arr.length = 3`, on `[x, 1, 2]` | `[0,null,null]` | assertion `Pointer must be non-null` (Release: null dereference) |

- Some cases leave the fast path disabled for the rest of the process:
  `Array.prototype` keeps `hasIndexLikeProperties` after an accessor
  index is deleted, and so does `Object.prototype` after an index is
  added and deleted (`HiddenClass.h:955`, `HiddenClass.cpp:437`). A data
  element deleted from `Array.prototype` leaves its `elemCount` until
  `Array.prototype.length = 0` (`JSArray.cpp:327`, `:832`), which
  restores the fast path. After a disabling case, later cases in the
  same process take the slow path and pass without testing anything.
  The audit measured this; so did a one-process run of rows 1, 2, 5,
  6, 7, 8 below (Step 2).

## Global Constraints

- Work only in `/data/users/tmikov/jsarray-sparse` (project dir
  `xplat/static_h`). Never `cd`; never touch other checkouts.
- Untracked files of other work (`doc/superpowers/specs/2026-12-19-jsarray-sparse-mode-design.md`,
  other `dz/issues/*.md`): never `sl add`, commit, edit or delete them,
  except the issue this plan closes.
- Build trees (ASan Debug, HV64, outside EdenFS):
  `B=/data/users/tmikov/scratch/jsarray-sparse-asan`,
  `B2=/data/users/tmikov/scratch/jsarray-sparse-asan-mi` (debugger,
  memory instrumentation, JIT; `jit/x86-64/strings.js` fails there on
  master too). One build or test job at a time; `ninja -C $B -j16`;
  lit: `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER=<regex> ninja -C $B -j16 check-hermes`.
  lit stops at the first failing `RUN` line, so pre-fix and mutation
  checks run each backend directly (`$B/bin/hermes -O FILE`,
  `$B/bin/shermes -exec FILE`); a Debug abort hides the rest of the
  output, so run each case of a file separately when one aborts.
- Read `xplat/static_h/.claude/skills/gc-safe-coding/SKILL.md` before
  editing `lib/VM/`. `arrayFastPathCheck` can allocate: no raw heap
  pointer or storage pointer may be held across it.
- 80 columns, 2-space indent, doc comments state contracts.
- Commit with `sl commit FILE... -m MSG`, title `[SH]: ...`. Never
  `jf submit`, never land.

## Review Focus

1. Every element read on the fast path follows a passing
   `arrayFastPathCheck` with no user code in between.
2. Test isolation: each case that disables the fast path for the
   process is the last case of its file, and every bug case is shown to
   fail before the fix (so it ran on the fast path in that build; the
   fix does not change what disables the fast path).
3. Holes that are holes in the whole chain still print `null`, and
   non-BigInt primitives never trigger the re-check.

---

### Task 1: re-check the fast path before every element read

**Files:**
- Modify: `lib/VM/JSLib/RuntimeJSONStringify.cpp`
- Create: `test/hermes/json-stringify-array-fast-path.js`,
  `test/hermes/json-stringify-array-fast-path-objproto.js`
- Add and modify: `dz/issues/01a2917d-4f75-757c-8791-3c1c646480c2.md`
  (untracked today; via `dz`)

- [ ] **Step 1: Write the tests.** Each file: copyright header,
  `// RUN: %hermes -O %s | %FileCheck --match-full-lines %s`,
  `// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s`, a
  comment saying what it checks and why the cases are ordered (cases
  that disable the fast path for the process come last). Each case is a
  separate `print(JSON.stringify(arr))` whose `arr` element 0 is
  `{toJSON() { ...; return 0; }}`, followed by cleanup, with its
  expected line in `// CHECK:` / `// CHECK-NEXT:`.

  `json-stringify-array-fast-path.js`, in this order:

| # | case | toJSON does | array | cleanup | expected |
|---|---|---|---|---|---|
| 1 | control `plain` | nothing (`toJSON` returns 0) | `[x, 1, , 3]` | — | `[0,1,null,3]` |
| 2 | `moved-values` | `arr.length = 0; for (var i = 2; i < 8; ++i) arr[i] = i;` | `[x, 'a', 'b', 'c', 'd', 'e']` | — | `[0,null,2,3,4,5]` |
| 3 | `moved` | `arr.length = 0; arr[5] = 'x';` | `[x, 1, 2]` | — | `[0,null,null]` |
| 4 | `moved-freed` | `arr.length = 0; arr[5] = 'x'; arr.length = 3;` | `[x, 1, 2]` | — | `[0,null,null]` |
| 5 | `proto-data` | `Array.prototype[1] = 42;` | `[x, , 2]` | `delete Array.prototype[1]; Array.prototype.length = 0;` | `[0,42,2]` |
| 6 | `proto-parent` | `Object.setPrototypeOf(Array.prototype, {1: 42});` | `[x, , 2]` | `Object.setPrototypeOf(Array.prototype, Object.prototype);` | `[0,42,2]` |
| 6a | `nested-gap`: `print(JSON.stringify(JSON.stringify([[x], , 2], [], 2).replace(/ /g, "_")))` (spaces become `_` and the outer `JSON.stringify` escapes the newlines, so FileCheck's whitespace folding cannot hide an indentation error) with `x = {toJSON() { Array.prototype[1] = 42; return 0; }}` (the outer loop revalidates after recursion; an array replacer keeps the fast path; separators and indentation at the hand-off) | see below | — | `delete Array.prototype[1]; Array.prototype.length = 0;` | `"[\n__[\n____0\n__],\n__42,\n__2\n]"` |
| 6c | `bigint`: `BigInt.prototype.toJSON = function () { Array.prototype[1] = 42; return 0; }`, then `print(JSON.stringify([1n, , 2]))` (a BigInt element can run JS too) | see case | `[1n, , 2]` | `delete BigInt.prototype.toJSON; delete Array.prototype[1]; Array.prototype.length = 0;` | `[0,42,2]` |
| 6b | control `long-length`: `e = [1]; e.length = 3;` (storage count below the length: slow path from the start) | — | `e` | — | `[1,null,null]` |
| 7 | `moved-values-again` (its pre-fix failure shows rows 5-6b left the fast path on) | as row 2 | as row 2 | — | `[0,null,2,3,4,5]` |
| 8 | `proto-accessor` (last: disables the fast path) | `Object.defineProperty(Array.prototype, 1, {get() { return 42; }, configurable: true});` | `[x, , 2]` | `delete Array.prototype[1]; Array.prototype.length = 0;` | `[0,42,2]` |

  `json-stringify-array-fast-path-objproto.js`: one case,
  `objproto-data`: `Object.prototype[1] = 42;` on `[x, , 2]`, cleanup
  `delete Object.prototype[1];`, expected `[0,42,2]`.

  Derive each expected line from SerializeJSONArray before writing it
  (for `moved-values`: after element 0, `length` is 8 but the loop
  bound is the original 6, element 1 is a hole, 2..5 are 2..5; the
  storage now starts at index 2 with 6 elements, so only the
  `beginIndex` check rejects it).

- [ ] **Step 2: Run them on the unchanged code**, each backend directly;
  rows 3 and 4 abort a Debug build, so also run the file with them
  removed to see the rest. Expected: rows 2-8 and the objproto case
  print what the Facts table's Hermes column shows (row 6a prints
  `null` for the hole inside the escaped string; row 6c prints
  `[0,null,2]`; row 7 as row 2: `[0,3,4,5,6,7]`), or abort
  with that assertion; rows 1 and 6b pass. If a bug row passes, the
  fast path was not taken: stop and report.
  (Verified in one process with a 2026-11-26 Debug build: rows 1, 2,
  5, 6, 7, 8 in order give `[0,1,null,3]`, `[0,3,4,5,6,7]` (with
  `i < 12`; `i < 8` also gives `[0,3,4,5,6,7]`), `[0,null,2]`,
  `[0,null,2]`, `[0,3,4,5,6,7]`, `[0,null,2]`, and a `moved-values`
  case after row 8 gives the correct `[0,null,2,3,4,5]`: row 8 disables
  the fast path. Rows 6a, 6b and 6c, then row 7, were verified the
  same way.)

- [ ] **Step 3: Fix `operationJA`.** (The re-check described here was
  replaced: see the performance addendum.) Keep the entry check's existing
  cast. Inside the fast-path branch body (the condition already checked
  `<= UINT32_MAX`), declare `uint32_t len = static_cast<uint32_t>(*lenRes)`
  for the loop's re-check. In the fast loop, keep a
  `bool mayHaveRunJS`, false before the first element. Before reading
  element `index`: if `mayHaveRunJS` and
  `!arrayFastPathCheck(runtime_, Handle<JSArray>::vmcast(&lv.jsArray), runtime_.classJSArray, len)`,
  `break` to the slow path. Before calling `operationStrValue`, set
  `mayHaveRunJS = elem.isObject() || elem.isBigInt()` (decide from
  `elem` before the call, which can overwrite the value slot); after a
  successful re-check, clear the flag, so a hole that follows leaves it
  false. This replaces the class/end-index check; remove
  `lv.initClazz` if nothing else uses it. Safepoint contract (comment
  it): the receiver stays in the pinned `lv.jsArray`; the check can
  allocate when the epoch moved (`setCachedUsingEpoch` in the chain
  walk); the storage is re-read through `lv.jsArray` after the check;
  `indent()` and the separator run no JS. Update the comments: the loop
  re-establishes the full fast-path condition after anything that can
  run user code. The hole comment (`:760`) becomes: an empty slot is a
  hole in the whole prototype chain, which the check guarantees.

- [ ] **Step 4: Run the tests**: both backends print every expected
  line; both pass through lit (`LIT_FILTER=json-stringify-array-fast-path`).

- [ ] **Step 5: Prove it can fail**, one temporary mutation at a time,
  restoring each, and record all. (Rewritten for the final code; the
  original recipe mutated `mayHaveRunJS`, which is gone, and
  `arrayFastPathCheck`, which the loop now calls only if the inline
  checks at a hole fail.) Use a Release build: in a Debug build
  `holesAreNotInherited` asserts that the inline checks agree with
  `arrayFastPathCheck`, so some mutations abort instead of printing.
  Cases that the table in Step 1 does not list were added in review; the
  comments in the test describe them.
  In `operationJA`, after an object or a BigInt:
  (a) Drop only the class test: `own-parent` and `own-accessor` print
  `[0,null,2]`.
  (b) Drop only the `getBeginIndex() != 0` test: `moved-values`,
  `bigint-moved` and `moved-values-again` print `[0,3,4,5,6,7]`.
  (c) Drop only the `getElemCount() != len` test: the existing "toJSON
  shrinks array" case in `test/hermes/json-stringify.js` prints
  `["shrunk",1,2,3,4,5,6,7,8,9]`.
  (d) Test `isObject()` instead of `isBigIntOrObject()`: `bigint-moved`
  prints `[0,3,4,5,6,7]`.
  At a hole:
  (e) In `holesAreNotInherited`, drop only the test of the elements of
  `Array.prototype`: `proto-data`, `nested-gap`, `bigint`,
  `proto-data-late`, `proto-data-own` and `hole-last` print `null` for
  the hole.
  (f) Drop only the parent epoch test: `proto-parent`, `hole-throws`,
  `hole-getter`, `proto-accessor` and `objproto-data` print
  `[0,null,2]`.
  (g) Never call `holesAreNotInherited`: every row of (e) and (f)
  prints `null` for the hole.
  (h) Do not advance `index` after the `[[Get]]` of the hole: the rows
  of (e) and (f), except `hole-throws`, print the 42 twice.
  (i) Ignore an exception from that `[[Get]]`: `hole-throws` prints
  `[0,,2]`.
  `moved` and `moved-freed` fail both the begin index test and the count
  test, so no single mutation here makes them fail. They reproduce the
  original crashes (Step 2).

- [ ] **Step 6: Wider suite.** Full `check-hermes` on `$B` and `$B2`: no
  failures except the known `jit/x86-64/strings.js` on `$B2`.

- [ ] **Step 7: Record and close the issue**:
  `dz comment 01a2917d-4f75 -m - --json` noting the receiver half found
  while planning (storage moved by `toJSON` read at the wrong index or
  out of bounds) and the `Object.prototype` / new-parent variants; then
  `dz close 01a2917d-4f75 --as fixed -m - --json` naming the fix and the
  tests. `sl add` the issue file.

- [ ] **Step 8: Commit** the four files:
  `[SH]: Re-check the array fast path after each element in JSON.stringify`.

## Addendum: performance (after review)

A Release callgrind comparison against master `e37b8ecfea36` found that
re-running the full `arrayFastPathCheck` after every object element made
an object element 32 instructions slower. The final `operationJA`
repeats only the part of the check that the next read depends on,
inline:

- After an object or a BigInt (`isBigIntOrObject`, one comparison, for
  the two adjacent tags): the array itself. Its class must still be
  `classJSArray`, a fixed class that is not a dictionary, so its flags
  and parent are unchanged, and its storage must still hold the elements
  from 0 to the length. An element that is not a hole is then an own data
  property, whatever happened to the prototype chain.
- At a hole: the prototype chain. `Array.prototype` must have no
  elements and the parent epoch must match; otherwise the full
  `arrayFastPathCheck` decides. If it fails, the hole is read with a
  `[[Get]]` and the slow path does the rest.

This replaces Review Focus 1: an element read from storage follows a
passing check of the array, and a hole printed as `null` follows a
passing check of the array and of the chain, with no user code in
between. It also changes which case pins the BigInt half of the
predicate (Step 5 (c2)): the change that `bigint` makes to the prototype
is seen at the hole in any case, so `bigint-moved`, where a BigInt moves
the storage, was added.

Against master, an object element now costs 1 instruction less (the same
when there is a gap), a number or a string 10 less (9 with a gap), and a
hole 1 less. No `JSON.stringify` benchmark is slower than master.
