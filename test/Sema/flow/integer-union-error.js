/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-sema -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// A union that the program writes cannot contain an integer type and another
// number type.

function annotations(): void {
  let x1: u32 | number;
  let x2: i32 | u32;
  let x3: u32 | -1;
  let x4: string | 0.5 | i32;
  let x5: ?(i32 | number);
  let x6: Array<number | u32>;
  let x7: {f: (x: number | i32) => void};
  let x8: c_int | i32;
}

// The type arguments and the bounds of type parameters are written too.
function bound<T: i32 | number>(x: T): void {}
bound<i32>(1);
bound<number>(1);
bound<string | u32 | 1.5>('a');

// Names are resolved before the check.
function aliases(): void {
  type NumberOrString = number | string;
  type A1 = NumberOrString | u32;
  type A2 = Later | i32;
  type Later = Later2;
  type Later2 = u32;
  type A3 = {x: ?(Later | 0.5)};
  type A4 = (NumberOrString | null) | (Later | boolean);
}

// A generic type without type parameters in its arguments is like any other.
function aliasOfGeneric(): void {
  type Opt<T> = T | string;
  type A1 = Opt<number> | u32;
  type A2 = Opt<string> | u32;
}

// The error does not depend on the type argument, and is reported once.
function inGeneric(): void {
  type A<T> = T | u32 | number;
  let x1: A<string>;
  let x2: A<boolean>;
  type B = [A<null>, A<symbol>];
}
function inGenericFunction<T>(x: T): void {
  let y: T | i32 | number;
}
inGenericFunction(1);
inGenericFunction('a');

// A part that names a type parameter is left out, also as an argument.
function typeParameters(): void {
  type Or<T> = T | u32;
  type Nested<T> = Or<T> | i32;
  type Indirect<T> = Or<T[] | T> | -1;
  let x1: Or<number>;
  let x2: Nested<string>;
  type A = [Or<i32>, Or<-1>, Nested<number>, Indirect<string>];
  function f<T: number>(x: T, y: T | u32): T | i32 {
    return x;
  }
  f(1, 2);
  f<number>(1, 2);
  class C<T> {
    x: T | u32;
    y: {z: T} | T | i32;
    constructor(x: T) {
      this.x = x;
      this.y = x;
    }
  }
  new C<number>(1);
  new C<string>('a');
}

// Unions with other types that contain numbers are possible.
function others(): void {
  let x1: any | i32;
  let x2: mixed | u32;
  let x3: c_ptr | u32;
  let x4: bigint | i32;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}integer-union-error.js:16:11: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x1: u32 | number;
// CHECK-NEXT:          ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:17:11: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x2: i32 | u32;
// CHECK-NEXT:          ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:18:11: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x3: u32 | -1;
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:19:11: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x4: string | 0.5 | i32;
// CHECK-NEXT:          ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:20:13: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x5: ?(i32 | number);
// CHECK-NEXT:            ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:21:17: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x6: Array<number | u32>;
// CHECK-NEXT:                ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:22:19: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x7: {f: (x: number | i32) => void};
// CHECK-NEXT:                  ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:23:11: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let x8: c_int | i32;
// CHECK-NEXT:          ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:27:19: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:function bound<T: i32 | number>(x: T): void {}
// CHECK-NEXT:                  ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:30:6: error: ft: type argument for type parameter 'T' is incompatible with its bound
// CHECK-NEXT:bound<string | u32 | 1.5>('a');
// CHECK-NEXT:     ^~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:30:7: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:bound<string | u32 | 1.5>('a');
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:35:13: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  type A1 = NumberOrString | u32;
// CHECK-NEXT:            ^~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:36:13: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  type A2 = Later | i32;
// CHECK-NEXT:            ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:39:19: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  type A3 = {x: ?(Later | 0.5)};
// CHECK-NEXT:                  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:40:13: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  type A4 = (NumberOrString | null) | (Later | boolean);
// CHECK-NEXT:            ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:46:13: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  type A1 = Opt<number> | u32;
// CHECK-NEXT:            ^~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:52:15: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  type A<T> = T | u32 | number;
// CHECK-NEXT:              ^~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-union-error.js:58:10: error: ft: a union cannot contain an integer type and another number type
// CHECK-NEXT:  let y: T | i32 | number;
// CHECK-NEXT:         ^~~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 18 errors. exiting.
