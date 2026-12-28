/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// A native function has no value before its declaration, so a call is an error,
// and does not jump to a null pointer.

'use strict';

(function () {
  function call(): number {
    return _abs(-1);
  }
  try {
    print(call());
  } catch (e) {
    print(e.name);
  }
// CHECK:ReferenceError
  const _abs = $SHBuiltin.extern_c({include: "stdlib.h"},
      function abs(x: c_int): c_int {
        throw 0;
      });
  print(call());
// CHECK-NEXT:1

  // Neither type of the union has a default value.
  class Box {}
  function read(): mixed {
    return value;
  }
  try {
    print(read());
  } catch (e) {
    print(e.name);
  }
// CHECK-NEXT:ReferenceError
  let value = call() > 0 ? _abs : new Box();
  print(typeof read());
// CHECK-NEXT:number
})();
