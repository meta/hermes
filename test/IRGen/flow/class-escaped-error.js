/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Werror -typed -dump-ir %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// Type inference can carry the type of a class out of the function that defines
// it. Typed code cannot construct or extend a class expression there, and a
// class expression cannot extend the class, because the variables with its
// constructor and home object are out of reach.

function call<T>(f: () => T): T {
  return f();
}

const B = call(() => class {
  x: any = 5;
});
const b: any = new B();
const D: any = class extends B {
  y: any = 1;
};
function f(): void {
  class E extends B {}
}
// Compiled after the classes, unlike the code above.
function g(): void {
  const h = (): void => {
    new B();
  };
  const i = (): void => {
    class F extends B {}
  };
  const j = (): void => {
    const G: any = class extends Q {};
  };
}

const Q = call(() => {
  class P {}
  return P;
});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}class-escaped-error.js:22:20: error: Cannot construct class before its definition.
// CHECK-NEXT:const b: any = new B();
// CHECK-NEXT:                   ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:23:30: error: Cannot extend class before its definition.
// CHECK-NEXT:const D: any = class extends B {
// CHECK-NEXT:                             ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:27:19: error: Cannot extend class before its definition.
// CHECK-NEXT:  class E extends B {}
// CHECK-NEXT:                  ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:32:9: error: Cannot construct class outside of the function that defines it.
// CHECK-NEXT:    new B();
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:35:21: error: Cannot extend class outside of the function that defines it.
// CHECK-NEXT:    class F extends B {}
// CHECK-NEXT:                    ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:38:34: error: Cannot extend class outside of the function that defines it.
// CHECK-NEXT:    const G: any = class extends Q {};
// CHECK-NEXT:                                 ^
// CHECK-NEXT:Emitted 6 errors. exiting.
