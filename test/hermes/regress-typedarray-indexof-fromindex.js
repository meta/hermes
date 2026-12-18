/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// indexOf and lastIndexOf convert fromIndex even when searchElement cannot
// match, so its side effects and exceptions are observable.

var ta = new Uint8Array([1, 2, 3]);
var fromIndex = {
  valueOf() {
    print('valueOf');
    return 0;
  },
};

print(ta.indexOf('1', fromIndex));
// CHECK: valueOf
// CHECK-NEXT: -1
print(ta.lastIndexOf(undefined, fromIndex));
// CHECK-NEXT: valueOf
// CHECK-NEXT: -1
print(ta.includes('1', fromIndex));
// CHECK-NEXT: valueOf
// CHECK-NEXT: false

try {
  ta.indexOf({}, Symbol());
} catch (e) {
  print(e.constructor.name);
}
// CHECK-NEXT: TypeError

// An empty array returns before converting fromIndex.
print(new Uint8Array(0).indexOf('1', fromIndex));
// CHECK-NEXT: -1
