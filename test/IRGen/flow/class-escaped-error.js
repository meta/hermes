/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Werror -typed -dump-ir %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// Type inference can carry the type of a class out of the function that defines
// it. Typed code cannot construct or extend the class there, because the
// variables with its constructor and home object are out of reach.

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
  const k = (): void => {
    class H extends Q {}
  };
  const l = (): void => {
    new Q();
  };
}

const Q = call(() => {
  class P {}
  // This function and those nested in it can reach the class.
  const m = (): void => {
    new P();
    class R extends P {}
  };
  return P;
});
new Q();

// A generic function that constructs a class passed to it.
function make<T>(K: T): any {
  return new K();
}
function n(): void {
  class S {}
  make(S);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}class-escaped-error.js:21:20: error: Cannot construct class before its definition.
// CHECK-NEXT:const b: any = new B();
// CHECK-NEXT:                   ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:22:30: error: Cannot extend class before its definition.
// CHECK-NEXT:const D: any = class extends B {
// CHECK-NEXT:                             ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:56:5: error: Cannot construct class before its definition.
// CHECK-NEXT:new Q();
// CHECK-NEXT:    ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:26:19: error: Cannot extend class before its definition.
// CHECK-NEXT:  class E extends B {}
// CHECK-NEXT:                  ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:60:14: error: Cannot construct class outside of the scope that defines it.
// CHECK-NEXT:  return new K();
// CHECK-NEXT:             ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:31:9: error: Cannot construct class outside of the scope that defines it.
// CHECK-NEXT:    new B();
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:34:21: error: Cannot extend class outside of the scope that defines it.
// CHECK-NEXT:    class F extends B {}
// CHECK-NEXT:                    ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:37:34: error: Cannot extend class outside of the scope that defines it.
// CHECK-NEXT:    const G: any = class extends Q {};
// CHECK-NEXT:                                 ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:40:21: error: Cannot extend class outside of the scope that defines it.
// CHECK-NEXT:    class H extends Q {}
// CHECK-NEXT:                    ^
// CHECK-NEXT:{{.*}}class-escaped-error.js:43:9: error: Cannot construct class outside of the scope that defines it.
// CHECK-NEXT:    new Q();
// CHECK-NEXT:        ^
// CHECK-NEXT:Emitted 10 errors. exiting.
