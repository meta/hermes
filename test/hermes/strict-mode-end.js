/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -O %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Od -lazy %s | %FileCheck %s --match-full-lines

// The token after a class or a strict function isn't strict.

var static, interface, yield;

class A {
  // The next member is strict again.
  method() {}
  static property = 1;
}
static = 1;
print(static);
// CHECK: 1

function f() {
  'use strict';
}
interface = 2;
print(interface, f());
// CHECK-NEXT: 2 undefined

var g = () => {
  'use strict';
}
yield = 3;
print(yield, g());
// CHECK-NEXT: 3 undefined

class B {} print(A.property, 010);
// CHECK-NEXT: 1 8

class C {} 010;

// The number is also valid when a lazy function is parsed again.
function k() { 'use strict'; return 'k'; } 010;
print(k());
// CHECK-NEXT: k

(function() {
  'use strict';
  class D {}
  function h() {}
  print((function() { return this; })());
})();
// CHECK-NEXT: undefined
