/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// A generator that calls its own methods gets a TypeError each time, and
// continues.

function resume(method) {
  try {
    print(method, JSON.stringify(it[method](1)));
  } catch (e) {
    print(method, e.name);
  }
}

var it = (function* () {
  resume('next');
  resume('next');
  resume('return');
  resume('throw');
  yield 1;
  resume('next');
  resume('next');
  yield 2;
})();
print(JSON.stringify(it.next()));
// CHECK: next TypeError
// CHECK-NEXT: next TypeError
// CHECK-NEXT: return TypeError
// CHECK-NEXT: throw TypeError
// CHECK-NEXT: {"value":1,"done":false}
print(JSON.stringify(it.next()));
// CHECK-NEXT: next TypeError
// CHECK-NEXT: next TypeError
// CHECK-NEXT: {"value":2,"done":false}
print(JSON.stringify(it.next()));
// CHECK-NEXT: {"done":true}
