/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -lazy %s | %FileCheck --match-full-lines %s

// If functions in a block have the same name, the last one wins. These are not
// visible outside of the block, because of the `let`.
(function () {
  {
    let x = 0;
    {
      print(x());
      function x() {
        return 1;
      }
      print(x());
      function x() {
        return 2;
      }
    }
    switch (1) {
      case 1:
        function x() {
          return 3;
        }
      default:
        function x() {
          return 4;
        }
        print(x());
    }
    print(x);
  }
  print(typeof x);
})();
// CHECK: 2
// CHECK-NEXT: 2
// CHECK-NEXT: 4
// CHECK-NEXT: 0
// CHECK-NEXT: undefined

// The same with a simple catch parameter in between, and a function with the same
// name that is visible outside of its block.
(function () {
  {
    let y;
    try {
      throw 1;
    } catch (y) {
      {
        function y() {
          return 1;
        }
        function y() {
          return 2;
        }
        print(y());
      }
      print(y);
    }
  }
  print(typeof y);
  {
    function y() {
      return 3;
    }
    function y() {
      return 4;
    }
  }
  print(y());
})();
// CHECK-NEXT: 2
// CHECK-NEXT: 1
// CHECK-NEXT: undefined
// CHECK-NEXT: 4
