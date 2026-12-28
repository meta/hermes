/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// A call outside of the block that declares a builtin finds it too. If the block
// did not run, the builtin has no value, which is an error after the receiver was
// evaluated.

'use strict';

(function () {
  function receiver(): number {
    print('receiver');
    return 2;
  }
  function test(enabled: boolean): void {
    if (enabled) {
      function probe(this: number): number {
        'builtin';
        return 7;
      }
      print((1).probe());
    }
    try {
      print(receiver().probe());
    } catch (e) {
      print(e.name, e.message);
    }
  }
  test(true);
// CHECK:7
// CHECK-NEXT:receiver
// CHECK-NEXT:7
  test(false);
// CHECK-NEXT:receiver
// CHECK-NEXT:ReferenceError accessing an uninitialized variable
})();
