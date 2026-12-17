/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -ferror-limit=0 -typed -dump-sema -fno-std-globals %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// `x` is required, but callers through `g`'s type may leave it out.
function f(x: number): number {
  return x;
}
const g: (x?: number) => number = f;

// `void` flows into `h`'s parameter type but not into `f1`'s, `number`.
function f1(x?: number): number {
  return 0;
}
const h: (x: number | void) => number = f1;

// `y` is dropped and not omittable.
const d: () => void = (x: number | void, y: number): void => {};

class A {
  m(): void {}
}
// `y` is dropped and not omittable.
class B extends A {
  m(x: number | void, y: number): void {}
}
// The destructuring parameter is dropped and not omittable.
class C extends A {
  m(x: number = 1, {v}: {v: number}): void {}
}

// `b`'s `x` is optional, so `a`'s must be omittable too, although a call
// through `b`'s type must pass `x` to reach the second argument.
function b(x: number = 1, {v}: {v: number}): void {}
function a(x: number, {v}: {v: number}): void {}
let gb = b;
gb = a;

// `f1`'s parameter type is `number`, which `void` does not flow into.
f1(void 0);

// An annotated callback parameter stays required, so the callback does not
// flow into `run`'s parameter type, whose `x` callers may leave out.
function run(cb: (x?: number) => void): void {
  cb();
}
run((x: number) => {});

// Calls through `D` may leave out `x`; `E`'s override requires it.
class D {
  m(x?: number): void {}
}
class E extends D {
  m(x: number): void {}
}

// An unannotated destructuring parameter stays required: destructuring a
// left-out argument would throw.
function runObj(cb: (x?: {v: number}) => void): void {
  cb();
}
runObj(({v}) => {});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}optional-param-flow-error.js:14:7: error: ft: incompatible initialization type: cannot assign function to function
// CHECK-NEXT:const g: (x?: number) => number = f;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:20:7: error: ft: incompatible initialization type: cannot assign function to function
// CHECK-NEXT:const h: (x: number | void) => number = f1;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:23:7: error: ft: incompatible initialization type: cannot assign function to function
// CHECK-NEXT:const d: () => void = (x: number | void, y: number): void => {};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:30:3: error: ft: incompatible method type for override
// CHECK-NEXT:  m(x: number | void, y: number): void {}
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:34:3: error: ft: incompatible method type for override
// CHECK-NEXT:  m(x: number = 1, {v}: {v: number}): void {}
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:42:1: error: ft: incompatible assignment type: cannot implicitly cast from function to function
// CHECK-NEXT:gb = a;
// CHECK-NEXT:^~~~~~
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:45:4: error: ft: function parameter 'x' type mismatch: cannot assign void to number
// CHECK-NEXT:f1(void 0);
// CHECK-NEXT:   ^~~~~~
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:52:5: error: ft: function parameter 'cb' type mismatch: cannot assign function to function
// CHECK-NEXT:run((x: number) => {});
// CHECK-NEXT:    ^~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:59:3: error: ft: incompatible method type for override
// CHECK-NEXT:  m(x: number): void {}
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}optional-param-flow-error.js:67:8: error: ft: function parameter 'cb' type mismatch: cannot assign function to function
// CHECK-NEXT:runObj(({v}) => {});
// CHECK-NEXT:       ^~~~~~~~~~~
// CHECK-NEXT:Emitted 10 errors. exiting.
