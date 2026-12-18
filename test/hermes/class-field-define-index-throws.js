/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// A class field whose define fails must throw TypeError, including when its
// key is an array index.

class B {
  constructor(o) {
    return o;
  }
}
class C extends B {
  ['0'] = 7;
}
class D extends B {
  5 = 1;
}
class E extends B {
  x = 1;
}

function test(name, K, o) {
  try {
    new K(o);
    print(name + ': no throw');
  } catch (e) {
    print(name + ': ' + e.constructor.name);
  }
}

test('frozen receiver, key 0', C, Object.freeze({0: 1}));
// CHECK: frozen receiver, key 0: TypeError
test('non-extensible receiver, key 5', D, Object.preventExtensions({}));
// CHECK-NEXT: non-extensible receiver, key 5: TypeError
test('non-extensible receiver, key x', E, Object.preventExtensions({}));
// CHECK-NEXT: non-extensible receiver, key x: TypeError

// A define that succeeds still takes effect.
var a = new D([]);
print(a.length, a[5]);
// CHECK-NEXT: 6 1
