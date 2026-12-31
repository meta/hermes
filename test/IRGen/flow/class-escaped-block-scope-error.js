/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Werror -typed -dump-ir %s 2>&1 ) | %FileCheck --match-full-lines %s

// The body of a loop that contains a function or a class is a scope, so a class
// in it is out of reach for the rest of the function.

function f(): void {
  function make<T>(K: T): any {
    return new K();
  }
  function getStatic<T>(K: T): any {
    return K.s;
  }
  function callFinal<T>(x: T): any {
    return x.fin();
  }
  function getAccessor<T>(x: T): any {
    return x.acc;
  }
  for (let i: number = 0; i < 2; ++i) {
    class Q {
      static s: number = i;
      x: any = (): any => i;
      @Hermes.final
      fin(): number { return i; }
      @Hermes.final
      get acc(): number { return i; }
    }
    make(Q);
    getStatic(Q);
    callFinal(new Q());
    getAccessor(new Q());
  }
}
f();

// CHECK:{{.*}}class-escaped-block-scope-error.js:15:16: error: Cannot construct class outside of the scope that defines it.
// CHECK-NEXT:    return new K();
// CHECK-NEXT:               ^
// CHECK-NEXT:{{.*}}class-escaped-block-scope-error.js:18:12: error: Cannot access member 's' of a class outside of the scope that defines it.
// CHECK-NEXT:    return K.s;
// CHECK-NEXT:           ^~~
// CHECK-NEXT:{{.*}}class-escaped-block-scope-error.js:21:12: error: Cannot access member 'fin' of a class outside of the scope that defines it.
// CHECK-NEXT:    return x.fin();
// CHECK-NEXT:           ^~~~~
// CHECK-NEXT:{{.*}}class-escaped-block-scope-error.js:24:12: error: Cannot access member 'acc' of a class outside of the scope that defines it.
// CHECK-NEXT:    return x.acc;
// CHECK-NEXT:           ^~~~~
// CHECK-NEXT:Emitted 4 errors. exiting.
