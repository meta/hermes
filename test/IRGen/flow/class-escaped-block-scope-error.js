/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Werror -typed -dump-bytecode -O0 %s > /dev/null
// RUN: (! %hermesc -Werror -typed -Xes6-block-scoping -dump-ir %s 2>&1 ) | %FileCheck --match-full-lines %s

// With block scoping, the body of a loop that contains a function or a class is
// a scope, so a class in it is out of reach for the rest of the function.

function f(): void {
  function make<T>(K: T): any {
    return new K();
  }
  for (let i: number = 0; i < 2; ++i) {
    class Q {
      x: any = (): any => i;
    }
    make(Q);
  }
}
f();

// CHECK:{{.*}}class-escaped-block-scope-error.js:16:16: error: Cannot construct class outside of the scope that defines it.
// CHECK-NEXT:    return new K();
// CHECK-NEXT:               ^
// CHECK-NEXT:Emitted 1 errors. exiting.
