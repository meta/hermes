/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -lazy -Xasync-generators %s | %FileCheck --match-full-lines %s

// In loose mode, a plain function in a block is also visible outside of it.
// Generators and async functions are not.

{
  function plain() {}
  function* gen() {}
  async function asyncFunc() {}
  async function* asyncGen() {}
  print(typeof plain, typeof gen, typeof asyncFunc, typeof asyncGen);
}
print(typeof plain, typeof gen, typeof asyncFunc, typeof asyncGen);
// CHECK: function function function function
// CHECK-NEXT: function undefined undefined undefined

(function () {
  switch (1) {
    case 1:
      function plain2() {}
      function* gen2() {}
      async function asyncFunc2() {}
      async function* asyncGen2() {}
  }
  print(typeof plain2, typeof gen2, typeof asyncFunc2, typeof asyncGen2);
})();
// CHECK-NEXT: function undefined undefined undefined

// They don't change the variable of a promoted function.
(function () {
  {
    function f() {
      return 1;
    }
  }
  {
    function* f() {}
    f = 2;
  }
  {
    async function f() {}
  }
  print(f());
})();
// CHECK-NEXT: 1

// Like a let, they prevent the promotion of functions in nested blocks.
(function () {
  {
    function* g() {}
    {
      function g() {
        return 1;
      }
      function g() {
        return 2;
      }
      print(g());
    }
  }
  print(typeof g);
  {
    async function* k() {}
    {
      function k() {}
    }
  }
  print(typeof k);
})();
// CHECK-NEXT: 2
// CHECK-NEXT: undefined
// CHECK-NEXT: undefined

// At the top of a function, they are like a var.
(function () {
  function* h() {}
  {
    function h() {
      return 1;
    }
  }
  print(h());
})();
// CHECK-NEXT: 1
