/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -emit-c -o - %s | %FileCheck --check-prefix=CHKC %s
// RUN: %shermes -typed -O -emit-c -o - %s | %FileCheck --check-prefix=CHKC %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s

// The SH backend stores a number or bool property without the GC write
// barrier only when the property's old value cannot be a pointer. Most probes
// below store over a field that may hold a pointer (or a symbol), and the
// emitted C is checked to use the barriered helper there and the barrier-free
// one only where the old value is a non-pointer (a number, a bool, or the
// fresh literal's `null` placeholder). In a Debug build without boxed doubles
// the -exec runs abort if such a helper overwrites a pointer or a symbol: its
// direct store, which skips the barrier, asserts that. The bytecode run is a
// control: its slot store is always barriered.

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_numOverStr(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_num(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_number(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_boolOverStr(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_bool(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_bool(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_numOverSym(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_writeOnly(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_tuple(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_number(shr, &{{[^,]*}}, 1, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_far(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 6, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_str(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_string(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_lit(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_number(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// Under boxed doubles (HERMESVM_BOXED_DOUBLES, e.g. HEAP_HV_PREFER32) a double
// such as 0.1, which canInlineCompressibleOrNumberHV64 rejects, is a heap
// BoxedDouble cell (even a literal argument is boxed by the store helper's
// encode), so a `number | boolean` field, which is a non-pointer at the IR
// level, can hold a pointer. In the old generation needsWriteBarrier holds for
// a pointer old value (boolOverNum) and for a pointer new value (numOverBool
// and numOverBoolStr: controls for the specialized and the generic boxed
// path). In a HEAP_HV_64 build these probes check only the emission and the
// values, since the barrier they test is reached only under boxed doubles: run
// the file in a HEAP_HV_PREFER32 or HEAP_HV_BOXED Debug build for them to bite
// (the check is the VM's needsWriteBarrier assert in GCHermesValueImpl::set).

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_boolOverNum(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_bool(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_numOverBool(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_number(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_numOverBoolStr(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

// CHKC-LABEL: static SHLegacyValue _{{[0-9]+}}_C(SHRuntime *shr) {
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore(shr, &{{[^,]*}}, 0, &
// CHKC-NOT: _sh_prstore
// CHKC-NOT: {{^}}}{{$}}
// CHKC: _sh_prstore_number(shr, &{{[^,]*}}, 1, &
// CHKC-NOT: _sh_prstore
// CHKC: {{^}}}{{$}}

(function main() {
  function numOverStr(o: {x: number | string}, n: number): void {
    'noinline';
    o.x = n;
  }
  function num(o: {x: number}, n: number): void {
    'noinline';
    o.x = n;
  }
  function boolOverStr(o: {x: boolean | string}, b: boolean): void {
    'noinline';
    o.x = b;
  }
  function bool(o: {x: boolean}, b: boolean): void {
    'noinline';
    o.x = b;
  }
  function numOverSym(o: {x: number | symbol}, n: number): void {
    'noinline';
    o.x = n;
  }
  function writeOnly(o: {-x: number}, n: number): void {
    'noinline';
    o.x = n;
  }
  function tuple(t: [number | string, number], n: number): void {
    'noinline';
    t[0] = n;
    t[1] = n;
  }
  class C {
    a: number | string;
    b: number;
    constructor(n: number) {
      'noinline';
      this.a = n;
      this.b = n;
    }
  }
  function far(
    o: {a: number, b: number, c: number, d: number, e: number, f: number,
        x: number | string},
    n: number): void {
    'noinline';
    o.x = n;
  }
  function str(o: {x: number | string}, s: string): void {
    'noinline';
    o.x = s;
  }
  function lit(n: number): {x: number | string, y: string} {
    'noinline';
    return {x: n, y: 'y'};
  }
  function boolOverNum(o: {x: number | boolean}, b: boolean): void {
    'noinline';
    o.x = b;
  }
  function numOverBool(o: {x: number | boolean}, n: number): void {
    'noinline';
    o.x = n;
  }
  function numOverBoolStr(
    o: {x: number | boolean | string}, n: number): void {
    'noinline';
    o.x = n;
  }

  var a: {x: number | string} = {x: 's'};
  numOverStr(a, 1.5);
  var n: {x: number} = {x: 0};
  num(n, 2.5);
  var b1: {x: boolean | string} = {x: 's'};
  boolOverStr(b1, true);
  var b2: {x: boolean} = {x: false};
  bool(b2, true);
  var sy: {x: number | symbol} = {x: Symbol('s')};
  numOverSym(sy, 3.5);
  var w: {x: number | string} = {x: 's'};
  writeOnly(w, 4.5);
  var t: [number | string, number] = ['s', 0];
  tuple(t, 5.5);
  var c = new C(6.5);
  var f: {a: number, b: number, c: number, d: number, e: number, f: number,
          x: number | string} = {a: 0, b: 0, c: 0, d: 0, e: 0, f: 0, x: 's'};
  far(f, 7.5);
  var s: {x: number | string} = {x: 0};
  str(s, 'str');
  var l1 = lit(8.5);
  var l2 = lit(9.5);
  var bn: {x: number | boolean} = {x: 0.1};
  var nb: {x: number | boolean} = {x: false};
  var nbs: {x: number | boolean | string} = {x: false};
  gc();
  boolOverNum(bn, true);
  numOverBool(nb, 0.1);
  numOverBoolStr(nbs, 0.1);
  print(a.x, n.x, b1.x, b2.x, typeof sy.x, w.x, t[0], t[1], c.a, c.b, f.x,
        s.x, l1.x, l1.y, l2.x, l2.y);
  print(bn.x, nb.x, nbs.x);
})();
// CHECK: 1.5 2.5 true true number 4.5 5.5 5.5 6.5 6.5 7.5 str 8.5 y 9.5 y
// CHECK-NEXT: true 0.1 0.1
