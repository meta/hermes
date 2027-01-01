/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -non-strict -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -non-strict -lazy %s | %FileCheck %s --match-full-lines
// RUN: %hermes -non-strict -lazy -Od %s | %FileCheck %s --match-full-lines

// Compiling `a` adds functions with sources, after there are already entries for
// `a`, `b` and `c`.
function a() {
  'show source';
  return {
    m() { return 1; },
    n() { 'hide source'; },
    ä() {},
  };
}
function b() { 'show source'; }
function c() { 'sensitive'; }

var o = a();
print(a);
// CHECK: function a() {
// CHECK-NEXT:   'show source';
// CHECK-NEXT:   return {
// CHECK-NEXT:     m() { return 1; },
// CHECK-NEXT:     n() { 'hide source'; },
// CHECK-NEXT:     ä() {},
// CHECK-NEXT:   };
// CHECK-NEXT: }
print(b);
// CHECK-NEXT: function b() { 'show source'; }
print(c);
// CHECK-NEXT: function c() { [native code] }
print(o.m);
// CHECK-NEXT: m() { return 1; }
print(o.n);
// CHECK-NEXT: function n() { [native code] }
print(o.ä);
// CHECK-NEXT: ä() {}
o.m();
print(o.m, b);
// CHECK-NEXT: m() { return 1; } function b() { 'show source'; }
