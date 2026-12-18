# SH Typed Property Stores Take the Write Barrier Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A typed property store in the SH backend skips the GC write
barrier only when the field's old value is known not to be a pointer,
never because of the stored value's type.

**Architecture:** `generatePrStoreInst` picks the barrier-free helpers
(`_sh_prstore_number`, `_sh_prstore_bool`) only when `PrStoreInst`'s
`nonPointer` flag is set, and the generic barriered `_sh_prstore`
otherwise. The barrier-free direct store in `static_h.h` asserts its
precondition, so a violation aborts deterministically in any build with
asserts, independent of GC timing. In boxed-double builds an IR
non-pointer field can hold a heap-boxed number, so the boxed bool
helper keeps the barrier.

**Tech Stack:** C++17 (SH backend, VM runtime), C (`static_h.h`, used by
generated code), lit/FileCheck.

**Spec:** dz issue `01a27f63-dd95`,
`dz/issues/01a27f63-dd95-76c8-ba24-562677177860.md`. Closed by this
change.

## Facts the plan builds on (master 5de030655043)

- `lib/BCGen/SH/SH.cpp:2371-2389` `generatePrStoreInst` picks the suffix
  from `inst.getStoredValue()->getType()` only: number -> `_number`,
  boolean -> `_bool`, object -> `_object`, string -> `_string`, else
  generic. It never reads `getNonPointer()`
  (`include/hermes/IR/Instrs.h:5686`); no backend does.
- `include/hermes/VM/static_h.h:1728-1768`: without
  `HERMESVM_BOXED_DOUBLES`, `_sh_prstore_bool` and `_sh_prstore_number`
  write a direct slot raw (`directProps[propIndex] = *value`), no
  barrier. With it they call `_sh_prstore_direct_bool` /
  `_sh_prstore_direct_number`. Indirect slots
  (`propIndex >= HERMESVM_DIRECT_PROPERTY_SLOTS`, which is 6,
  `sh_config.h:14`) always go to the barriered `_sh_prstore_indirect`.
- `lib/VM/StaticH.cpp:2503-2514` `_sh_prstore_direct_bool` stores with
  `setNamedSlotValueDirectUnsafe<std::false_type>` (no barrier);
  `_number`, `_object`, `_string` (`:2516-2556`) use the default
  (barriered) form. `_object`/`_string` are therefore safe whatever the
  old value is.
- `GCHermesValueImpl::set<std::false_type>` asserts
  `!gc.needsWriteBarrier(this, hv)` (`include/hermes/VM/HermesValue-inline.h:81`).
  `HadesGC::needsWriteBarrier` (`lib/VM/gcs/HadesGC.cpp:2498-2511`) is
  true for a slot outside the young generation whose old value is a
  pointer or a symbol, or whose new value is a pointer.
- `HadesGC::writeBarrier` (`include/hermes/VM/HadesGC.h:299-315`) runs
  the snapshot barrier on the old value while marking; skipping it can
  lose a string still reachable from elsewhere.
- `nonPointer` means "the old and the new value are both non-pointers"
  (`Instrs.h:5638`), computed with `TypeContext::isNonPtr`
  (`lib/IR/TypeContext.cpp:1386-1396`: no String, BigInt, Symbol,
  Object, Empty or Uninit). Its producers:
  - exact-object field stores (`lib/IRGen/ESTreeIRGen-expr.cpp:1923`):
    field type, false for a write-only field (Flow rejects stores to
    read-only fields, `lib/Sema/FlowChecker-expr.cpp:797-816`, so this
    means invariant fields);
  - class fields (`ESTreeIRGen-expr.cpp:1817-1822`): field type;
    overrides must have an equal type (`lib/Sema/FlowChecker.cpp:722`);
  - tuple elements (`ESTreeIRGen-expr.cpp:1946-1952`): element type;
    tuples have no variance (`include/hermes/Sema/FlowContext.h:423`);
  - object-literal patch stores (`lib/BCGen/Lowering.cpp:212-217`,
    `lib/Optimizer/Scalar/ObjectMergeNewStores.cpp:164-169`): the stored
    value's type, which is right there because the old value is the
    `null` placeholder of the freshly allocated literal.
- A class instance is allocated from a literal buffer holding each
  field's default before the constructor runs; a `number | string`
  field defaults to `""` (seen in `-dump-lir` of `new C()`:
  `LIRAllocTypedObjectFromBufferInst ... "a": string, "": string`). So
  `this.a = 1` in a constructor already stores a number over a string.
- Boxed doubles: `HERMESVM_BOXED_DOUBLES` is on for `HEAP_HV_BOXED` and
  for `HEAP_HV_PREFER32` (`CMakeLists.txt:450-470`). There a double that
  `canInlineCompressibleOrNumberHV64` rejects (e.g. `0.1`) is a
  `BoxedDouble` heap cell (`SmallHermesValue-inline.h:189-201`): a
  pointer. An IR non-pointer field (`number | boolean`) can then hold a
  pointer.
- Generated C is compiled with asserts by default in a Debug shermes
  (`tools/shermes/shermes.cpp:176-185`, `tools/shermes/compile.cpp:258-260`),
  so an `assert` in a `static_h.h` inline helper runs in the Debug lit
  suite. `-enable-asserts` cannot force it in a Release build: without
  `NDEBUG` the generated C references the `_dbg` model symbol
  (`lib/config/libhermesvm-config.h.in`, `_SH_MODEL`) and assumes the
  debug `SHGCCell` layout (`include/hermes/VM/sh_mirror.h`), neither of
  which a Release VM has. Verified
  on master: adding the precondition assert below makes `shermes -typed
  -O0/-O -exec` of a number-over-string store abort.
- `gc()` is a global in shermes `-exec` (`lib/VM/JSLib/GlobalObject.cpp:263-267`,
  `runtime.collect`), callable from typed code. After it, a live object
  is in the old generation.
- `'noinline'` works in typed functions and constructors and keeps them
  as separate C functions at `-O`.

## Design decisions (settled)

- **`nonPointer` keeps its meaning; no IR change.** It is an IR-level
  fact about JS types. The C output is the same for every heap encoding,
  so the encoding-specific part belongs in the runtime helpers, which
  already branch on `HERMESVM_BOXED_DOUBLES`.
- **`_sh_prstore_direct_bool` takes the barrier.** Under boxed doubles
  `nonPointer` no longer proves the old value is not a pointer (a boxed
  number). The alternative, letting the backend choose `_bool` only for
  fields that cannot hold a number, needs the field type in the IR. The
  barrier in an already out-of-line call is a few compares.
- **Number/bool stores without `nonPointer` use the generic
  `_sh_prstore`.** It encodes and barriers in `_sh_prstore_direct`. No
  new helper. `_sh_prstore_direct` and `_sh_prstore_direct_number` encode
  (which may allocate a boxed double) before they read `*target`; this
  work keeps that order.
- **Casts from `any` are out of scope.** A checked cast from `any` to an
  object type checks only that the value is an object, so a
  `{x: number | string}` holding a string can be seen as `{x: number}`
  and a number store to it gets `nonPointer`. Such casts and everything
  that follows from them are unimplemented functionality in typed mode
  (they need the runtime type system), not bugs. In soundly typed code
  `nonPointer` implies the old value is a JS non-pointer. The static_h.h
  assert may fire for a program that relies on such a cast; that is
  accepted. No runtime old-value check is added to the helpers: the
  spec chooses from the field type.

## Global Constraints

- Work only in `/data/users/tmikov/sh-write-barrier` (project dir
  `xplat/static_h`). Never `cd`; never touch other checkouts.
- Builds outside EdenFS: `B=$(mktemp -d /tmp/hermes-build-<purpose>-XXXXXX)`,
  `cmake -S xplat/static_h -B $B -G Ninja -DCMAKE_BUILD_TYPE=Debug
  -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS=-O1
  -DCMAKE_C_FLAGS=-O1 -DCMAKE_C_COMPILER=/usr/local/bin/clang.par
  -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF
  -DLIBREADLINE_FOUND=OFF`. An HV64 tree already exists at
  `/tmp/hermes-build-wb-asan-ju31VJ`.
- One build or test job at a time (shared devserver). Build with
  `ninja -j16`. lit:
  `ASAN_OPTIONS=detect_leaks=0 LIT_OPTS=-j8 LIT_FILTER=<regex> ninja -C $B -j16 check-hermes`.
  Rerun a failure alone before suspecting the code.
- Invoke `xplat/static_h/.claude/skills/gc-safe-coding/SKILL.md` before
  editing `include/hermes/VM/` or `lib/VM/`.
- 80 columns, 2-space indent, doc comment on every declaration. Comments
  state the contract, not the history of the change.
- Typed mode does not support `-lazy`.
- Commit with `sl commit FILE... -m MSG` (no staging area), title
  `[SH] ...`. Never `jf submit`, never land.

## Review Focus

1. A field that can hold a symbol (`number | symbol`): symbols need the
   snapshot barrier too (`needsWriteBarrier`). Pinned by `numOverSym` in
   Task 1 and by the assert checking symbols.
2. An indirect slot (7th field): must stay barriered. `far` in Task 1
   pins its emission (slot 6, generic helper); at run time it is a
   control, since both helpers reach the barriered indirect store.
3. Typed object-literal patch stores keep `_sh_prstore_number` (old
   value is the `null` placeholder), so typed literals do not regress.
   Pinned by `lit` in Task 1. The untyped `ObjectMergeNewStores`
   producer is not pinned: its flag and placeholder are unchanged.
4. Constructor stores over the class field default (`""`). Pinned by
   `C` in Task 1.
5. Under boxed doubles, an old-generation slot holding a boxed number
   overwritten by a bool (old-value half), and a slot overwritten by a
   new boxed number, through the specialized and the generic helper
   (new-value half). Pinned by `boolOverNum`, `numOverBool` and
   `numOverBoolStr` in Task 2.

---

### Task 1: choose the barrier-free helpers from `nonPointer`

**Files:**
- Modify: `lib/BCGen/SH/SH.cpp` (`generatePrStoreInst`)
- Modify: `include/hermes/VM/static_h.h` (`_sh_prstore_bool`,
  `_sh_prstore_number`)
- Create: `test/shermes/typed-prstore-write-barrier.js`

**Interfaces:**
- Produces: `_sh_prstore_bool` / `_sh_prstore_number` precondition: the
  old value of the property is neither a pointer nor a symbol unless
  doubles are boxed. Task 2 relies on it.
- Produces: the test file; Task 2 appends to it.

- [ ] **Step 1: Write the test.** Copyright header, then:

```js
// RUN: %shermes -typed -O0 -emit-c -o - %s | %FileCheck --check-prefix=CHKC %s
// RUN: %shermes -typed -O -emit-c -o - %s | %FileCheck --check-prefix=CHKC %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
```

A header comment says what the file proves: the SH backend uses the
barrier-free helpers only when the field's old value cannot be a
pointer, and the exec runs abort (static_h.h assert) if a barrier-free
helper overwrites a pointer. Inside `(function main() { ... })();`
declare these functions, each starting with `'noinline';`, and call each
with an object whose field holds a pointer (or symbol) where its type
allows one. Numeric arguments are distinct non-integral numbers
(`1.5`, `2.5`, ...), so each printed value identifies its probe:

| function | store | old value | CHKC: only store helper in it |
|---|---|---|---|
| `numOverStr(o: {x: number \| string}, n: number)` | `o.x = n` | `"s"` | `_sh_prstore(shr,` |
| `num(o: {x: number}, n: number)` | `o.x = n` | `0` | `_sh_prstore_number(shr,` |
| `boolOverStr(o: {x: boolean \| string}, b: boolean)` | `o.x = b` | `"s"` | `_sh_prstore(shr,` |
| `bool(o: {x: boolean}, b: boolean)` | `o.x = b` | `false` | `_sh_prstore_bool(shr,` |
| `numOverSym(o: {x: number \| symbol}, n: number)` | `o.x = n` | `Symbol("s")` | `_sh_prstore(shr,` |
| `writeOnly(o: {-x: number}, n: number)` | `o.x = n` | `"s"` (pass a `{x: number \| string}`) | `_sh_prstore(shr,` |
| `tuple(t: [number \| string, number], n: number)` | `t[0] = n; t[1] = n` | `"s"`, `0` | `_sh_prstore(shr,` then `_sh_prstore_number(shr,` |
| `class C { a: number \| string; b: number }`, `constructor(n: number)` | `this.a = n; this.b = n` | `""` (default) | `_sh_prstore(shr,` then `_sh_prstore_number(shr,` |
| `far(o: {a..f: number, x: number \| string}, n: number)` | `o.x = n` (slot 6) | `"s"` | `_sh_prstore(shr,` |
| `str(o: {x: number \| string}, s: string)` | `o.x = s` | `0` | `_sh_prstore_string(shr,` |
| `lit(n: number): {x: number \| string, y: string}` | `return {x: n, y: "y"}` | literal placeholder | `_sh_prstore_number(shr,` slot 0 |

Each function gets a block bounded by its closing brace, matching the
slot index of every store:

```
// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_numOverStr(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}
```

`tuple` and `C` have two expected stores (slots 0 and 1) with the two
`CHKC-NOT` lines also between them; `far` expects slot 6. Order the
blocks as the C output emits the functions, and check that the order is
the same at `-O0` and `-O` (record it in the report). Call `lit` from
two sites with different arguments so `-O` cannot specialize `n` into a
constant (with a constant the whole literal goes into the buffer and no
patch store is left). Print every resulting field on one line and
`CHECK:` it.

Per-case observables: each bounded CHKC block is the observable for its
case and fails on its own under the Step 4 revert (the pointer-field
probes) or stays green (`num`, `bool`, `str`, `lit`, the second stores
of `tuple` and `C`: controls). The exec runs are the deterministic
runtime check: under the Step 4 revert they abort at the first probe,
which is all they claim. The `%hermes` run is a control (the bytecode
backend's slot store is always barriered).

- [ ] **Step 2: Run it on the unchanged code.** First check with
  `-Xdump-functions=<probe names> -dump-lir` at `-O0` and `-O` that the
  stored operand of each number or bool probe is typed exactly `number`
  or `boolean`. Then
  `LIT_FILTER=typed-prstore-write-barrier`. Expected: the CHKC runs fail,
  and the `-emit-c` output shows `_sh_prstore_number` / `_sh_prstore_bool`
  in every pointer-field probe (the bug); the exec runs pass (no assert
  yet).

- [ ] **Step 3: In `include/hermes/VM/static_h.h`**, in the
  `#ifndef HERMESVM_BOXED_DOUBLES` branch of `_sh_prstore_bool` and
  `_sh_prstore_number`, assert before the raw store that the slot's
  current value is neither `_sh_ljs_is_pointer` nor `_sh_ljs_is_symbol`,
  with a message naming the missing write barrier. Rewrite the two doc
  comments to state the precondition: \p value is a bool (number), and
  the property's old value is known to be neither a pointer nor a
  symbol (`PrStoreInst`'s `nonPointer`), which lets the direct store
  skip the barrier when doubles are not boxed. Re-run: the exec runs now
  abort in `_sh_prstore_number`.

- [ ] **Step 4: In `lib/BCGen/SH/SH.cpp` `generatePrStoreInst`**, choose
  `_number` / `_bool` only when `inst.getNonPointer()` is true; a number
  or bool stored without it uses the generic `_sh_prstore`. `_object` and
  `_string` stay as they are. Re-run: all five RUN lines pass.

- [ ] **Step 5: Prove each check can fail.** Revert only Step 4: CHKC and
  exec fail. Then also remove the Step 3 assert: the exec runs pass, so
  the assert is what makes them fail without depending on GC timing.
  Restore everything.

- [ ] **Step 6: Wider suite.** `LIT_FILTER='shermes|BCGen|Optimizer|IRGen'`
  on the HV64 tree: no new failures.

- [ ] **Step 7: Commit** the three files: `[SH] Take the write barrier
  for typed stores over pointer fields`.

### Task 2: keep the barrier for bools under boxed doubles, close the issue

**Files:**
- Modify: `lib/VM/StaticH.cpp` (`_sh_prstore_direct_bool`)
- Modify: `include/hermes/VM/static_h.h` (doc comment of the
  `_sh_prstore_direct_*` declarations)
- Modify: `test/shermes/typed-prstore-write-barrier.js`
- Modify: `dz/issues/01a27f63-dd95-76c8-ba24-562677177860.md` (via `dz`)

**Interfaces:**
- Consumes: Task 1's test file and helper precondition.

- [ ] **Step 1: Configure a boxed-double tree** with the Global
  Constraints flags plus `-DHERMESVM_HEAP_HV_MODE=HEAP_HV_PREFER32`
  (compressed pointers and boxed doubles, the Android production
  encoding), and build `shermes hermes` and the lit tools
  (`ninja -C $B check-hermes` builds them; stop it after the build or
  run with `LIT_FILTER` of the one test).

- [ ] **Step 2: Add the boxed cases to the test.** Three `'noinline'`
  probes, each with a bounded CHKC block like Task 1's:

| function | store | holder before `gc()` | CHKC |
|---|---|---|---|
| `boolOverNum(o: {x: number \| boolean}, b: boolean)` | `o.x = b` | `{x: 0.1}` | `_sh_prstore_bool(shr,` slot 0 |
| `numOverBool(o: {x: number \| boolean}, n: number)` | `o.x = n`, `n` = `0.1` | `{x: false}` | `_sh_prstore_number(shr,` slot 0 |
| `numOverBoolStr(o: {x: number \| boolean \| string}, n: number)` | `o.x = n`, `n` = `0.1` | `{x: false}` | `_sh_prstore(shr,` slot 0 |

  Allocate the three holders, call `gc()` once (it moves them to the old
  generation), then call the probes and print the fields
  (`true 0.1 0.1`). A comment says why: `0.1` is heap-boxed when doubles
  are boxed (`canInlineCompressibleOrNumberHV64` rejects it; even a
  literal argument is boxed by the store helper's encode), and in the old
  generation `needsWriteBarrier` holds for a pointer old value
  (`boolOverNum`, the bug) and for a pointer new value (`numOverBool`,
  `numOverBoolStr`: controls for the specialized and the generic boxed
  path).

- [ ] **Step 3: Run it on both trees.** HV64: passes. PREFER32: the exec
  runs abort in `set<std::false_type>`'s `!gc.needsWriteBarrier` assert,
  reached from `_sh_prstore_direct_bool` (that is the failure to see; if
  it passes, the case does not exercise the bug: fix the test, not the
  code).

- [ ] **Step 4: In `lib/VM/StaticH.cpp`,** `_sh_prstore_direct_bool`
  stores with the barriered `setNamedSlotValueDirectUnsafe` (drop
  `<std::false_type>`). Rewrite the comment on the `_sh_prstore_direct_*`
  declarations in `static_h.h`: each stores \p value, known to be of the
  named type, with the write barrier. Re-run on both trees: passes.

- [ ] **Step 5: Prove the controls can fail, on PREFER32, one at a
  time.** Make `_sh_prstore_direct_number` store with
  `<std::false_type>`: the exec runs abort at `numOverBool`. Restore it.
  Make `_sh_prstore_direct` store with `<std::false_type>`, and run a
  scratch copy of the test (outside the repo) that keeps only the
  `numOverBoolStr` holder, `gc()` and probe: it must abort at that
  store, so the abort comes from the new boxed value, not from an
  earlier store over an old pointer. Restore it. Then
  `LIT_FILTER=shermes` on the PREFER32 tree: no new failures.

- [ ] **Step 6: Close the issue** with
  `dz close 01a27f63 --as fixed -m - --json` and a two-sentence message
  naming the fix (helpers chosen from `nonPointer`; boxed bool helper
  barriered) and the test file.

- [ ] **Step 7: Commit** the four files: `[SH] Keep the write barrier
  for bool stores under boxed doubles`.

## Verification matrix (controller, after the final review)

One tree at a time:

- HV64 ASan Debug, full `check-hermes`: the only encoding with the raw
  barrier-free stores; the static_h.h assert proves the backend change.
- HEAP_HV_PREFER32 ASan Debug, full `check-hermes`: boxed doubles plus
  compressed pointers; the `needsWriteBarrier` assert proves the bool
  helper change.
- HEAP_HV_BOXED ASan Debug, the new test plus `LIT_FILTER=shermes`:
  boxed doubles without compressed pointers; the same helper code, a
  different SmallHermesValue layout.
- Debugger/JIT HV64 ASan Debug (`-DHERMES_ENABLE_DEBUGGER=ON
  -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2`), full
  `check-hermes`. `jit/x86-64/strings.js` fails on master in this
  configuration (the JIT does not compile `AsyncBreakCheck`); confirm the
  failure is that one, and that it fails the same way at the base
  commit, before ignoring it.
