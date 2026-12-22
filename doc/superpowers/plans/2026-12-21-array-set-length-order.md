# ArraySetLength Order Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

> **Superseded in part:** the final code validates the update in
> `arraySetLength` and `JSArray::setLengthToObject` instead of calling
> `checkPropertyUpdate`, and the mutations are different; see "Addendum:
> performance (after review)" at the end.

**Goal:** Setting or defining an array's `length` follows ES2025
ArraySetLength: the new value is converted before anything else, and the
update is validated against the `length` descriptor as it is after the
conversion.

**Architecture:** One routine, `JSObject::arraySetLength`, implements
ArraySetLength for a descriptor with a `[[Value]]`: convert the value
(which may run JS), re-read the `length` descriptor, validate the update
with `checkPropertyUpdate` using the converted number, apply the new
flags, then set the length (shrinking deletes elements). Defining
`length` uses it (`updateOwnProperty`, which today validates the
unconverted value and applies the flags before converting), and so does
assigning an object to it (`internalSetter`, which today converts after
the writability check and never re-reads it). Converting a value that is
not an object runs no JS, so the writability every caller of
`internalSetter` checked just before still holds: for such a value it
converts and sets the length without a second lookup and validation,
which keeps the common store cheap. Applying `writable: false` before
the shrink instead of after it, as the spec orders it, cannot be
observed: no user code runs in between, and a blocked shrink leaves
`length` non-writable either way (spec step 17.b).

**Tech Stack:** C++17 (VM runtime), lit/FileCheck.

**Spec:** dz issues `01a2917d-4839`
(`dz/issues/01a2917d-4839-7cbe-9340-3db633568b2f.md`) and `01a2917d-4b76`
(`dz/issues/01a2917d-4b76-7fd4-806c-4b7302bc1abc.md`), and ES2025
10.4.2.4 ArraySetLength. Closed by this change.

## Facts the plan builds on (cce0881a20a7)

- ES2025 10.4.2.4 ArraySetLength(A, Desc): (1) no `[[Value]]`: return
  OrdinaryDefineOwnProperty(A, "length", Desc); (2-6) on a copy of
  `Desc`, `newLen` = ToUint32(value), `numberLen` = ToNumber(value),
  RangeError unless equal, and the copy's `[[Value]]` = `newLen`; (7-10)
  read `oldLenDesc` and `oldLen`; (11) if `newLen >= oldLen`, return
  OrdinaryDefineOwnProperty with the converted value; (12) if `length`
  is not writable, return false; (13-14) defer a requested
  `writable: false`; (15-16) define `length` = `newLen`, returning false
  if that fails; (17) delete elements from the top, stopping at the first
  that cannot be deleted (17.b: `length` = that index + 1, and
  `writable: false` if requested, return false); (18) apply the deferred
  `writable: false`; (19) return true. OrdinarySet on an array's writable
  `length` calls `[[DefineOwnProperty]]` with `{[[Value]]: V}`, so
  assignments take the same steps.
- `lib/VM/JSArray.cpp:693-742` `JSArray::setLength(Handle<JSArray>,
  Runtime &, Handle<> newLength, PropOpFlags)`: steps 3-5 (two
  `toNumber_RJS` calls for a non-number, non-string value), then calls
  the `uint32_t` overload. Its "ToUint32" of the first converted number
  is `_sh_tryfast_f64_to_u32_cvt` (`:711`, `:723`), which is not ES
  ToUint32 for out-of-range input (`include/hermes/Support/sh_tryfast_fp_cvt.h:484`
  x86-64, `:635` AArch64 saturates), and the comparison is against the
  second conversion. So for `valueOf` returning `2 ** 63 + 2048` and
  then `2048`, ES2025 accepts length 2048 (ToUint32 of the first is
  2048), but Hermes throws RangeError (verified on x86-64 at
  cce0881a20a7; node accepts).
  `hermes::truncateToUInt32` (`include/hermes/Support/Conversions.h:84-86`)
  is ES ToUint32. `:744-863` `JSArray::setLength(..., uint32_t
  newLength, ...)`: enlarging stores `length` with `putLengthUnsafe`
  without looking at writability (`:749-756`, doc comment: "The
  writability of the property MUST already have been checked");
  shrinking deletes elements down to the highest non-deletable one and
  fails (TypeError under ThrowOnError) if it stopped early. Both are
  private (`include/hermes/VM/JSArray.h:438-456`); `JSObject` is a
  friend (`JSArray.h:316`).
- Define path: `JSObject::defineOwnPropertyInternal`
  (`lib/VM/JSObject.cpp:2483-`) finds the property and calls
  `JSObject::updateOwnProperty` (`:3808-3866`). That calls
  `checkPropertyUpdate` (`:3870-`) with the unconverted value, applies
  the new flags with `replaceClass` / `HiddenClass::updateProperty`,
  and only then, for an `internalSetter` property, calls
  `internalSetter` (`:3846-3851`), which converts.
- Put path: `putNamedWithReceiver_RJS` (`:1765-1781`, and `:1810-1826`
  for another receiver) and `putComputedWithReceiver_RJS` (`:2121-2139`,
  `:2201-2225`) check that `length` is writable, then call
  `internalSetter` (`:4049-4064`), which calls the `Handle<>` overload of
  `JSArray::setLength`. Only JSArray `length` has the `internalSetter`
  flag (`internalSetter` is `llvm_unreachable` otherwise;
  `JSArray::createClass` sets it, `lib/VM/JSArray.cpp:537-553`).
- `checkPropertyUpdate`, `findProperty`, `replaceClass`,
  `PropertyUpdateStatus` and `internalSetter` are private members of
  `JSObject` (the `private:` section at `include/hermes/VM/JSObject.h:1456`
  holds `:1611-1675`; `replaceClass` is at `:1510`, `findProperty` at
  `:1524`). `JSObject.h` already uses `JSArray` (`getOwnPropertyKeys`,
  `:585-586`); it is declared by `HermesValueTraits.h:45`, which
  `Handle.h` includes.
- Proxy: an empty-handler Proxy forwards `[[Set]]` with the Proxy as
  receiver, which ends in the target's `[[DefineOwnProperty]]`
  (`lib/VM/JSProxy.cpp:1196`, `:729`; `lib/VM/JSObject.cpp:1854`,
  `:2208`), so `p.length = v` takes the define path.
- An array's `length` is created non-configurable (`JSArray.cpp:549-553`),
  so `checkPropertyUpdate` only lets a define change its value and turn
  `writable` from true to false.
- Reproduced at cce0881a20a7 (`bin/hermes`), against node:

| case | Hermes | node |
|---|---|---|
| `Object.defineProperty([1,2,3], "length", {value: 1.5, writable: false})` | RangeError, `length` 3, not writable | RangeError, `length` 3, writable |
| `b = [1]; b.length = {valueOf() { Object.freeze(b); return 2; }}` (sloppy) | `length` 2 | `length` 1 |
| same, strict | no error, `length` 2 | TypeError, `length` 1 |
| `Object.defineProperty(c, "length", {value: {valueOf() { Object.freeze(c); return 2; }}})`, `c = [1]` | succeeds, `length` 2 | TypeError, `length` 1 |
| same through `Reflect.defineProperty` | `true`, `length` 2 | `false`, `length` 1 |
| strict `p.length = {valueOf() { Object.freeze(tgt); return 2; }}`, `p = new Proxy(tgt = [1], {})` | no error, `length` 2 | TypeError, `length` 1 |
| `Object.defineProperty([1,2,3], "length", {value: 1.5, enumerable: true})` (and `configurable: true`) | TypeError | RangeError |
| frozen `[1,2]`, `defineProperty(.., "length", {value: {valueOf() { n++; return 2; }}})` | TypeError, `n` 0 | succeeds, `n` 2 |
| frozen `[1,2]`, `defineProperty(.., "length", {value: "2"})` | TypeError | succeeds |

  Unchanged and matching node: shrinking with `writable: false`; a
  shrink blocked by a non-configurable element with `writable: false`
  (TypeError, `length` at the blocker + 1, not writable); `valueOf`
  called twice on assignment; assigning to a frozen array's `length`;
  `{value: 1, enumerable: true}` (TypeError).

## Global Constraints

- Work only in `/data/users/tmikov/jsarray-sparse` (project dir
  `xplat/static_h`). Never `cd`; never touch other checkouts.
- The worktree holds untracked files that belong to other work
  (`doc/superpowers/specs/2026-12-19-jsarray-sparse-mode-design.md` and
  other `dz/issues/*.md`). Never `sl add`, commit, edit or delete them,
  except the two issues this plan closes.
- Build trees (ASan Debug, HV64, outside EdenFS; never build inside the
  repo): `B=/data/users/tmikov/scratch/jsarray-sparse-asan` and
  `B2=/data/users/tmikov/scratch/jsarray-sparse-asan-mi` (adds the
  debugger, memory instrumentation and JIT; `jit/x86-64/strings.js` fails
  there on master too).
- One build or test job at a time (shared devserver). Build with
  `ninja -C $B -j16`. lit:
  `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER=<regex> ninja -C $B -j16 check-hermes`.
  lit stops a test at its first failing `RUN` line, so pre-fix and
  mutation checks run each backend directly
  (`$B/bin/hermes -O FILE`, `$B/bin/shermes -exec FILE`).
- Read `xplat/static_h/.claude/skills/gc-safe-coding/SKILL.md` before
  editing `include/hermes/VM/` or `lib/VM/`. The conversion runs JS and
  can collect garbage: root what crosses it, and re-read the class and
  the `length` descriptor after it.
- 80 columns, 2-space indent, doc comment on every declaration. Comments
  state the contract, not the history of the change.
- Commit with `sl commit FILE... -m MSG` (no staging area), title
  `[SH]: ...`. Never `jf submit`, never land.

## Review Focus

1. A conversion that shrinks the array or makes an element
   non-configurable before the length is set (the shrink must see the
   state after the conversion). Pinned in Task 1's test.
2. `Reflect.defineProperty` and sloppy assignment report failure without
   throwing; strict assignment and `Object.defineProperty` throw. Pinned
   in both tasks' tests.
3. The definition itself changes nothing before the conversion
   completes: a conversion that throws leaves whatever it did, and no
   more (a requested `writable: false` is not applied). Pinned in Task
   1's test.
4. `length` set through a Proxy whose target is an array goes through
   the same routine (the define path). Pinned in Task 1's test.
5. Redefining `length` with its current value and flags on a frozen
   array succeeds (no change). Pinned in Task 1's test.

---

### Task 1: define `length` through ArraySetLength

**Files:**
- Modify: `include/hermes/VM/JSArray.h`, `lib/VM/JSArray.cpp`
  (`toArrayLength`)
- Modify: `include/hermes/VM/JSObject.h`, `lib/VM/JSObject.cpp`
  (`arraySetLength`, `updateOwnProperty`)
- Create: `test/hermes/array-set-length-order.js`

**Interfaces:**
- Produces: `static CallResult<uint32_t> JSArray::toArrayLength(Runtime &runtime, Handle<> value)`,
  private (JSObject is a friend): ArraySetLength steps 3-5: ES ToUint32
  of the first conversion, ToNumber of the second, RangeError unless
  they agree.
- Produces: `static CallResult<bool> JSObject::arraySetLength(Handle<JSArray> selfHandle, Runtime &runtime, DefinePropertyFlags dpFlags, Handle<> value, PropOpFlags opFlags)`,
  private: ArraySetLength for a descriptor whose `dpFlags.setValue` is
  set and whose value is \p value. Task 2 calls it.

- [ ] **Step 1: Write the test** `test/hermes/array-set-length-order.js`:
  copyright header,
  `// RUN: %hermes -O %s | %FileCheck --match-full-lines %s`
  and `// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s`, a
  comment saying what it checks (ES2025 ArraySetLength converts the
  value first and validates against the descriptor after the
  conversion). Helpers:

```js
function w(a) { return Object.getOwnPropertyDescriptor(a, "length").writable; }
function t(f) { try { return String(f()); } catch (e) { return e.name; } }
```

  Cases, each printing one line (expected values after the fix):

| print | expected |
|---|---|
| `"A"`, `t(() => Object.defineProperty(a, "length", {value: 1.5, writable: false}))`, `a.length`, `w(a)` for `a = [1, 2, 3]` | `A RangeError 3 true` |
| `"define-freeze"`, `t(() => Object.defineProperty(c, "length", {value: {valueOf() { Object.freeze(c); return 2; }}}) === c)`, `c.length` for `c = [1]` | `define-freeze TypeError 1` |
| `"reflect-freeze"`, `t(() => Reflect.defineProperty(c2, "length", {value: {valueOf() { Object.freeze(c2); return 2; }}}))`, `c2.length` for `c2 = [1]` | `reflect-freeze false 1` |
| `"frozen-same"`, `t(() => Object.defineProperty(d, "length", {value: {valueOf() { n++; return 2; }}}) === d)`, `n` for `d = Object.freeze([1, 2])` | `frozen-same true 2` |
| `"frozen-string"`, `t(() => Object.defineProperty(e, "length", {value: "2"}) === e)` for `e = Object.freeze([1, 2])` | `frozen-string true` |
| `"throws"`, `t(() => Object.defineProperty(g, "length", {value: {valueOf() { throw new SyntaxError(); }}, writable: false}))`, `g.length`, `w(g)` for `g = [1, 2]` | `throws SyntaxError 2 true` |
| `"value-enum"`, `t(() => Object.defineProperty(a1, "length", {value: 1.5, enumerable: true}))`, `a1.length` for `a1 = [1, 2, 3]` | `value-enum RangeError 3` |
| `"value-conf"`, the same with `configurable: true` on `a2 = [1, 2, 3]` | `value-conf RangeError 3` |
| `"proxy-freeze"`, `t(function () { "use strict"; p.length = {valueOf() { Object.freeze(tgt); return 2; }}; })`, `tgt.length` for `tgt = [1]`, `p = new Proxy(tgt, {})` | `proxy-freeze TypeError 1` |
| `"shrink-in-valueOf"`, `t(() => Object.defineProperty(h, "length", {value: {valueOf() { Object.defineProperty(h, 2, {value: 3, configurable: false}); return 1; }}}))`, `h.length`, `h[2]`, `h.hasOwnProperty(3)` for `h = [1, 2, 3, 4]` | `shrink-in-valueOf TypeError 3 3 false` |
| control `"append-in-valueOf"`: `t(() => Object.defineProperty(s, "length", {value: {valueOf() { s[1] = 2; return 1; }}}) === s)`, `s.length`, `s.hasOwnProperty(1)` for `s = [1]` | `append-in-valueOf true 1 false` |
| `"wrap"`: `t(() => Object.defineProperty(q, "length", {value: {valueOf() { return qc++ ? 2048 : 2 ** 63 + 2048; }}}) === q)`, `q.length`, `qc` for `q = [1, 2, 3]`, `qc = 0` | `wrap true 2048 2` |
| control `"mismatch"`: `t(() => Object.defineProperty(r, "length", {value: {valueOf() { return ++rc; }}}))`, `r.length`, `rc` for `r = [1, 2, 3]`, `rc = 0` | `mismatch RangeError 3 2` |
| control `"getter"`: `t(() => Object.defineProperty(g2, "length", {get() {}}))`, `g2.length` for `g2 = [1, 2, 3]` | `getter TypeError 3` |
| control `"writable-only"`: `t(() => Object.defineProperty(g3, "length", {writable: false}) === g3)`, `g3.length`, `w(g3)` for `g3 = [1, 2, 3]` | `writable-only true 3 false` |
| control `"shrink-wf"`: `Object.defineProperty(f, "length", {value: 1, writable: false}) === f`, `f.length`, `w(f)` for `f = [1, 2, 3]` | `shrink-wf true 1 false` |
| control `"blocked-wf"`: `t(...)` of `{value: 0, writable: false}` on `[1, 2, 3]` with element 1 redefined `configurable: false`, then `length`, `w` | `blocked-wf TypeError 2 false` |
| control `"enum"`: `t(...)` of `{value: 1, enumerable: true}` on `[1, 2, 3]`, then `length` | `enum TypeError 3` |

  Each `print` line gets a `// CHECK:` (first) or `// CHECK-NEXT:` line
  with its expected text. The rows marked control print the same today.
  `shrink-in-valueOf` and `append-in-valueOf` are controls today
  because the shrink already runs after the conversion; they pin that
  the new routine reads the length after the conversion (Step 7's
  third mutation).

- [ ] **Step 2: Run it on the unchanged code**, each backend directly
  (both default to sloppy mode). Expected, verified at cce0881a20a7, and
  recorded in the report: `A RangeError 3 false`, `define-freeze true 2`,
  `reflect-freeze true 2`, `frozen-same TypeError 0`,
  `frozen-string TypeError`, `throws SyntaxError 2 false` (the flags
  were applied before the conversion threw), `value-enum TypeError 3`,
  `value-conf TypeError 3`, `proxy-freeze undefined 2`,
  `wrap RangeError 3 2`; the controls
  already print their expected lines. If any row differs, stop and
  report.

- [ ] **Step 3: Move the conversion** out of
  `JSArray::setLength(Handle<JSArray>, Runtime &, Handle<>, PropOpFlags)`
  into `JSArray::toArrayLength`: two conversions for a value that is
  neither a number nor a string (one for a string, which has no side
  effects, as today), the first converted number made a `uint32_t` with
  `hermes::truncateToUInt32` instead of `_sh_tryfast_f64_to_u32_cvt`,
  RangeError "Invalid array length" unless it equals the second.
  Keep that `setLength` overload for now as `toArrayLength` then the
  `uint32_t` overload; Task 2 removes it.

- [ ] **Step 4: Implement `JSObject::arraySetLength`** in
  `lib/VM/JSObject.cpp`:
  1. `toArrayLength(runtime, value)`; return its exception. This may run
     JS.
  2. Find `length` again with `findProperty` (the class may have
     changed); it always exists.
  3. Root the new length as a number; call `checkPropertyUpdate` with
     the found flags, \p dpFlags, the current length slot value, the new
     length and \p opFlags. Return its exception; return `false` on
     `failed` (it has already thrown under ThrowOnError).
  4. If the returned flags differ from the found ones, apply them as
     `updateOwnProperty` does (`replaceClass` with
     `HiddenClass::updateProperty` at the found position).
  5. `done`: return `true`. `needSet`: return
     `JSArray::setLength(self, runtime, newLength, opFlags)` (the
     `uint32_t` overload).
  Doc comment: the contract in the Interfaces block, the safepoint
  (step 1 runs JS; everything after it is re-read), and why applying
  `writable: false` before the shrink is equivalent to the spec's order.

- [ ] **Step 5: Route the define path.** At the top of
  `JSObject::updateOwnProperty`, when `desc.flags.internalSetter` and
  `dpFlags.setValue`, assert that \p selfHandle is a `JSArray` and
  \p name is `length`, and return `arraySetLength(...)` with \p dpFlags,
  \p valueOrAccessor and \p opFlags. Nothing else in
  `updateOwnProperty` changes.

- [ ] **Step 6: Run the test.** Expected: both backends print the table's
  values; it passes through lit
  (`LIT_FILTER=array-set-length-order`).

- [ ] **Step 7: Prove it can fail**, one temporary mutation at a time,
  restoring each, and record all three (for the final code, use the list
  in the addendum):
  1. Revert only Step 5: the nine define-path bug rows (`A`,
     `define-freeze`, `reflect-freeze`, `frozen-same`, `frozen-string`,
     `throws`, `value-enum`, `value-conf`, `proxy-freeze`) print their
     Step 2 values again.
  2. In `toArrayLength`, use `_sh_tryfast_f64_to_u32_cvt` again for the
     first converted number: `wrap` prints `wrap RangeError 3 2`.
  3. Make `arraySetLength` read the current length before the
     conversion and pass that value to `checkPropertyUpdate`:
     `append-in-valueOf` prints `true 2 true`.

- [ ] **Step 8: Wider suite.** `LIT_FILTER='hermes/|VMRuntime|API'`: no
  failures; then the full `check-hermes` on `$B`.

- [ ] **Step 9: Commit** the five files:
  `[SH]: Convert an array's new length before validating its definition`.

### Task 2: assign `length` through ArraySetLength, close the issues

**Files:**
- Modify: `include/hermes/VM/JSArray.h`, `lib/VM/JSArray.cpp`
  (remove the `Handle<>` overload of `setLength`)
- Modify: `lib/VM/JSObject.cpp` (`internalSetter`)
- Modify: `test/hermes/array-set-length-order.js`
- Add and modify: `dz/issues/01a2917d-4839-7cbe-9340-3db633568b2f.md`,
  `dz/issues/01a2917d-4b76-7fd4-806c-4b7302bc1abc.md` (untracked today;
  via `dz`)

**Interfaces:**
- Consumes: Task 1's `JSObject::arraySetLength`.

- [ ] **Step 1: Add the assignment cases** to the test, after Task 1's
  lines:

| print | expected |
|---|---|
| `"put-freeze"`, `b.length` for `b = [1]`, after the separate statement `(function () { b.length = {valueOf() { Object.freeze(b); return 2; }}; })();` (sloppy) | `put-freeze 1` |
| `"put-freeze-strict"`, `t(function () { "use strict"; b2.length = {valueOf() { Object.freeze(b2); return 2; }}; })`, `b2.length` for `b2 = [1]` | `put-freeze-strict TypeError 1` |
| control `"put-twice"`: `k.length = {valueOf() { m++; return 1; }}` on `k = [1, 2, 3]`, then `k.length`, `m` | `put-twice 1 2` |
| control `"frozen-put"`: `t(function () { "use strict"; z.length = {valueOf() { zc++; return 2; }}; })`, `z.length`, `zc` for `z = Object.freeze([1, 2])`, `zc = 0` | `frozen-put TypeError 2 0` |
| `"put-readonly-shrink"`, `t(function () { "use strict"; a3.length = {valueOf() { Object.defineProperty(a3, "length", {writable: false}); return 1; }}; })`, `a3.length`, `a3[2]` for `a3 = [1, 2, 3]` | `put-readonly-shrink TypeError 3 3` |

- [ ] **Step 2: Run it on the unchanged code** (Task 1 in place), each
  backend directly. Expected, verified at cce0881a20a7: `put-freeze 2`,
  `put-freeze-strict undefined 2`; the controls match (`frozen-put`
  pins OrdinarySet's writability check before any conversion). The old
  assignment path also prints `put-readonly-shrink undefined 1
  undefined`: it deletes elements of a read-only array. Record it.

- [ ] **Step 3: Route the put path.** For an object \p value,
  `JSObject::internalSetter` calls `arraySetLength` with a
  `DefinePropertyFlags` whose only field set is `setValue`, \p value and
  \p opFlags. For any other value it takes a fast path,
  `toArrayLength` and then the `uint32_t` `setLength`: the conversion
  runs no JS, so the writability the caller checked still holds. Without
  the fast path every store to `length` costs a second lookup and a
  `checkPropertyUpdate`. State the precondition on `internalSetter`: the
  caller has checked that the property is writable. Remove
  `JSArray::setLength(Handle<JSArray>, Runtime &, Handle<>, PropOpFlags)`
  (no caller is left). Rewrite the remaining `uint32_t` overload's doc
  comment as its precondition, and `putLengthUnsafe`'s to match: the
  caller has validated the update against `length`'s descriptor as it is
  now, after any conversion, and may already have applied a requested
  `writable: false`; this sets the value without checking that `length`
  is writable (shrinking still stops at a sealed or non-configurable
  element).

- [ ] **Step 4: Run the test**: passes on both backends and through lit.

- [ ] **Step 5: Prove it can fail** (for the final code, use the list in
  the addendum). Take Step 3's fast path for every
  value, objects included (the old routing): the `put-freeze` rows and
  `put-readonly-shrink` print their Step 2 values, the `computed` row (a
  computed store on the array) prints `computed undefined 2`, and the
  `receiver` row (`Reflect.set` with another array as receiver) prints
  `receiver true 3 2`. Restore it.

- [ ] **Step 6: Wider suite.** Full `check-hermes` on `$B` and on `$B2`:
  no failures except the known `jit/x86-64/strings.js` on `$B2`.

- [ ] **Step 7: Close the issues**: `dz close 01a2917d-4839 --as fixed -m - --json`
  and `dz close 01a2917d-4b76 --as fixed -m - --json`, each with one or
  two sentences naming the fix (`arraySetLength`: convert first, then
  validate against the descriptor as it is after the conversion) and the
  test. `sl add` the two issue files.

- [ ] **Step 8: Commit** the six files:
  `[SH]: Re-check an array's length descriptor after converting an assigned length`.

## Addendum: performance (after review)

Release callgrind comparisons against master `e37b8ecfea36` found that
the design above made stores to `length`, assignments of an object to it
and definitions of it slower. The final code differs from Tasks 1 and 2
as follows.

- `internalSetter` is unchanged from master. `JSArray::setLength(
  Handle<JSArray>, Runtime &, Handle<>, PropOpFlags)` stays, and stores a
  number directly. It sends an object to `JSArray::setLengthToObject` and
  any other value to `JSArray::setLengthToPrimitive`, both out of line.
- `setLengthToObject` remembers the class of the array, converts, and
  sets the length directly if the class is the same. This is enough
  because making `length` read-only changes the class, unless the class
  is a dictionary that is no longer cacheable, which is updated in place.
  For such a class, or if the class changed, it looks `length` up again,
  and if it is not writable, it defines the converted number. That
  succeeds if the number is equal to the current length
  (`put-readonly-same`), and reports the error otherwise.
  (`HiddenClass::updatePropertyFlagsWithoutTransitions` updates a
  cacheable dictionary in place too. Only `Runtime::freezeBuiltins` uses
  it, for the methods of builtin objects and for the global object, so it
  never changes the `length` of an array.)
- `updateOwnProperty` passes the position and the descriptor that its
  caller found to `arraySetLength`. A number that is an array length runs
  no JS and does not allocate, so they are still valid. After any other
  conversion, `length` is looked up again. (JS can change it, and an
  allocation can drop the property map of a class that is not a
  dictionary, so the position is not reused even for a string.)
- `arraySetLength` validates the update itself. `length` is neither
  enumerable nor configurable, so while it is writable every update that
  does not ask for one of the two is valid, and otherwise only an update
  that changes nothing is.

Two changes to general VM code pay for the new checks. They do not change
behavior, and are commits of their own, before the one for this plan:

- `toNumber_RJS` returns the number that `toPrimitive_RJS` gives without
  another call, and `toPrimitive_RJS` looks @@toPrimitive up by name
  instead of as a computed key, except in a HostObject or a Proxy.
- `checkPropertyUpdate` compares and merges the attributes as bit masks,
  and compares the bits of the values before it calls `isSameValue`.

Instructions per operation, against the parent commit, which has those
two changes, and of the whole stack against master (`callgrind`, Release,
x86-64, 64-bit heap values; the percentage is of the benchmark loop):

| operation | parent | master |
|---|---|---|
| `a.length = n` | -13 (-3.2%) | -13 (-3.2%) |
| `new Array(n)` | -13 (-2.2%) | -13 (-2.2%) |
| `a.length = obj` | +31 (+2.1%) | -487 (-24.5%) |
| the same, if the conversion changes the class of `a` | +74 (+4.0%) | -444 (-18.7%) |
| the same, if the class of `a` is not cacheable | +76 (+5.2%) | -442 (-22.2%) |
| define `length` with a different number | -105 (-6.0%) | -113 (-6.4%) |
| the same with `writable: false` | -69 (-2.4%) | -115 (-4.0%) |
| define `length` with the number it has | +24 (+1.5%) | -13 (-0.8%) |
| define `length` with an object | -36 (-1.3%) | -562 (-17.1%) |
| define `length` with attributes only | +3 (+0.2%) | -5 (-0.3%) |
| redefine another property | up to +2 (+0.1%) | see below |

What remains against the parent is the validation after the conversion
that the fix requires: remembering the class and comparing it, and the
second lookup of `length` if that is not enough. In `updateOwnProperty`,
the test for `length` costs one or two instructions for every property.

Of the 132 benchmarks in this configuration, 127 run no more instructions
than on master. The other five redefine a property without changing it,
or fail to: a getter with another one on a property that is not
configurable (+3), a string with an equal one that is another object
(+3), a getter, or a getter and a setter, with the same ones (+2), and an
empty descriptor (+1), at most +0.19% of the loop.

The mutations that prove the tests, for the final code. (Rows that the
tables in Tasks 1 and 2 do not list were added in review; the comments in
the test describe them.) In `JSObject::arraySetLength`:

1. Do not look `length` up again after the conversion: `define-freeze`,
   `reflect-freeze` and `proxy-freeze` print their Task 1 Step 2 values.
   Look it up again only for an object: `string-wf` fails the assertion
   "propertyMap must exist in updateProperty()", but only in a build with
   `-DHERMESVM_GCKIND=MALLOC -DHERMESVM_SANITIZE_HANDLES=ON`, run with
   `-gc-sanitize-handles=1`.
2. Apply `writable: false` before the conversion: `A` and `throws` print
   `false` at the end, and `string-wf` prints `TypeError 3 false`.
3. Fail before the conversion if `length` is not writable, or if
   `enumerable` or `configurable` is asked for: `frozen-same`,
   `frozen-string`, `value-enum` and `value-conf` print their Task 1
   Step 2 values.
4. Read the current length before the conversion, and return `true` if
   the new one is equal to it: `append-in-valueOf` and `append-writable`
   print `true 2 true`.
5. Accept `enumerable: true`: `enum` prints `enum 1 1`. Accept
   `configurable: true`: `conf` prints `conf 1 1`.
6. Do not apply `writable: false`: `shrink-wf`, `blocked-wf`,
   `string-wf` and `grow-wf` print `true` at the end.
7. In the read-only case, accept `writable: true`: `frozen-writable`
   does not throw. Reject every descriptor that gives an attribute:
   `frozen-all-same` prints `TypeError`. Accept a different length:
   `define-freeze` prints `true 1`, `reflect-freeze` prints `true 1`
   instead of `false 1`, and `proxy-freeze`, `put-freeze-strict` and
   `put-readonly-shrink`, among others, do not throw.

In `lib/VM/JSArray.cpp`:

8. In `objectToArrayLength`, use `_sh_tryfast_f64_to_u32_cvt` for the
   first number: `wrap` prints `wrap RangeError 3 2`. Convert once:
   `frozen-same`, `wrap`, `mismatch`, `put-twice` and `receiver` fail.
9. In `setLengthToObject`, never look `length` up again: `put-freeze`,
   `put-freeze-strict`, `put-readonly-shrink`, `computed` and `receiver`
   print what Task 2 lists for its mutation, and
   `put-readonly-dictionary` prints `undefined 1 undefined`. Do it only
   if the class changed: `put-readonly-dictionary` alone fails.
10. There, read the current length before the conversion and return
    `true` if the new one is equal to it: `put-append` prints `2 true`.
    Throw whenever `length` is read-only: `put-readonly-same` prints
    `TypeError 3`.

Every row that fails on master fails with at least one of these. No
mutation in the list makes `shrink-in-valueOf`, `getter`,
`writable-only`, `reflect-blocked` or `frozen-put` fail; they are
controls for behavior that the change must keep.

The change to `toNumber_RJS` and `toPrimitive_RJS` has its own test,
`test/hermes/to-number-object.js`, and new cases for the hints in
`test/hermes/to-primitive-hint.js`. Both pass on master too, because the
behavior does not change. The first fails if the result of converting an
object is not converted by its type, or if an @@toPrimitive that is
`null` or not callable is not told apart from a method, and the second if
one of the three hints is wrong. HostObjects have their own tests in
`unittests/API/APITest.cpp`.
