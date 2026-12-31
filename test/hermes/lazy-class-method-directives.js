/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Od -lazy %s | %FileCheck %s --match-full-lines

// A directive in a method of a class doesn't apply to the next members.

class C {
  a() { 'show source'; return 1; }
  b() { return 2; }
  c() { 'hide source'; return 3; }
  d() { return 4; }
  e = function() { return 5; };
  static {
    print((function f() { return 6; }).toString());
  }
}
// CHECK: function f() { [bytecode] }

print(C.prototype.a.toString());
// CHECK-NEXT: a() { 'show source'; return 1; }
print(C.prototype.b.toString());
// CHECK-NEXT: function b() { [bytecode] }
print(C.prototype.c.toString());
// CHECK-NEXT: function c() { [native code] }
print(C.prototype.d.toString());
// CHECK-NEXT: function d() { [bytecode] }
print(new C().e.toString());
// CHECK-NEXT: function e() { [bytecode] }
