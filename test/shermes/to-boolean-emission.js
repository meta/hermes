/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xes6-block-scoping -O -emit-c -o - %s | %FileCheck %s
// RUN: %shermes -Xes6-block-scoping -O -Xsmall-c -emit-c -o - %s | %FileCheck --check-prefix=CHECK-SMALLC %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --check-prefix=CHECK-EXEC --match-full-lines %s

// Untyped conditions and untyped `!` call _sh_ljs_to_boolean out of line
// in both modes (an inline variant did not pay off). `!` of a boolean-typed
// value reads the bool bit in both modes.

'use strict';

function condUntyped(v) {
  'noinline';
  if (v) return 1;
  return 0;
}

function bangUntyped(v) {
  'noinline';
  return !v;
}

function bangBool(a, b) {
  'noinline';
  return !(a === b);
}

// The values are built at run time and read by index, so the compiler
// cannot fold the tests.
var values = [
  undefined,
  null,
  true,
  false,
  0,
  -0,
  1,
  NaN,
  -Infinity,
  '',
  'a',
  0n,
  1n,
  {},
  [],
  Symbol('s'),
  Symbol(''),
];

function run() {
  'noinline';
  for (var i = 0; i < values.length; ++i) {
    var v = values[i];
    print(i, condUntyped(v), bangUntyped(v));
  }
  print(bangBool(1, 1), bangBool(1, 2));
}
run();

// CHECK-LABEL: static SHLegacyValue _1_condUntyped(SHRuntime *shr) {
// CHECK: if(_sh_ljs_to_boolean(locals.t0)) goto
// CHECK-LABEL: static SHLegacyValue _2_bangUntyped(SHRuntime *shr) {
// CHECK: np0 = _sh_ljs_bool(!_sh_ljs_to_boolean(locals.t0));
// CHECK-LABEL: static SHLegacyValue _3_bangBool(SHRuntime *shr) {
// CHECK: np0 = _sh_ljs_bool(_sh_ljs_strict_equal_inline(locals.t0, locals.t1));
// CHECK-NEXT: np0 = _sh_ljs_bool(!_sh_ljs_get_bool(np0));
// CHECK-NOT: _sh_ljs_to_boolean
// CHECK: return np0;

// CHECK-SMALLC-LABEL: static SHLegacyValue _1_condUntyped(SHRuntime *shr) {
// CHECK-SMALLC: if(_sh_ljs_to_boolean(locals.t0)) goto
// CHECK-SMALLC-LABEL: static SHLegacyValue _2_bangUntyped(SHRuntime *shr) {
// CHECK-SMALLC: np0 = _sh_ljs_bool(!_sh_ljs_to_boolean(locals.t0));
// CHECK-SMALLC-LABEL: static SHLegacyValue _3_bangBool(SHRuntime *shr) {
// CHECK-SMALLC: np0 = _sh_ljs_bool(_sh_ljs_strict_equal(locals.t0, locals.t1));
// CHECK-SMALLC-NEXT: np0 = _sh_ljs_bool(!_sh_ljs_get_bool(np0));
// CHECK-SMALLC-NOT: _sh_ljs_to_boolean
// CHECK-SMALLC: return np0;

// CHECK-EXEC: 0 0 true
// CHECK-EXEC-NEXT: 1 0 true
// CHECK-EXEC-NEXT: 2 1 false
// CHECK-EXEC-NEXT: 3 0 true
// CHECK-EXEC-NEXT: 4 0 true
// CHECK-EXEC-NEXT: 5 0 true
// CHECK-EXEC-NEXT: 6 1 false
// CHECK-EXEC-NEXT: 7 0 true
// CHECK-EXEC-NEXT: 8 1 false
// CHECK-EXEC-NEXT: 9 0 true
// CHECK-EXEC-NEXT: 10 1 false
// CHECK-EXEC-NEXT: 11 0 true
// CHECK-EXEC-NEXT: 12 1 false
// CHECK-EXEC-NEXT: 13 1 false
// CHECK-EXEC-NEXT: 14 1 false
// CHECK-EXEC-NEXT: 15 1 false
// CHECK-EXEC-NEXT: 16 1 false
// CHECK-EXEC-NEXT: false true
