/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-sema -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

// Type arguments of a type that is not generic are an error, in an alias and in
// an annotation. A predeclared type has no declaration for a note.

class C {}
type Alias = number;

function aliases(): void {
  type A1 = c_int<number>;
  type A2 = Alias<string>;
  type A3 = C<string>[];
}

function annotations(): void {
  let a: c_int<number>;
  let b: Alias<string>;
  let c: C<string>;
  let d: {x: c_ptr<string> | string};
}

// The same for a type parameter.
function param<T>(x: T): void {
  let y: T<number> = x;
}
param(1);

// A program can declare its own generic type with the name of a predeclared
// one.
function shadowed(): void {
  type c_int<T> = T[];
  type Strings = c_int<string>;
  let s: Strings = ['a'];
  let n: c_int<number> = [1];
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}type-args-not-generic-error.js:17:18: error: ft: type 'c_int' is not generic
// CHECK-NEXT:  type A1 = c_int<number>;
// CHECK-NEXT:                 ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:18:18: error: ft: type 'Alias' is not generic
// CHECK-NEXT:  type A2 = Alias<string>;
// CHECK-NEXT:                 ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:14:1: note: type is defined as not generic here
// CHECK-NEXT:type Alias = number;
// CHECK-NEXT:^
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:19:14: error: ft: type 'C' is not generic
// CHECK-NEXT:  type A3 = C<string>[];
// CHECK-NEXT:             ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:13:1: note: type is defined as not generic here
// CHECK-NEXT:class C {}
// CHECK-NEXT:^
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:23:15: error: ft: type 'c_int' is not generic
// CHECK-NEXT:  let a: c_int<number>;
// CHECK-NEXT:              ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:24:15: error: ft: type 'Alias' is not generic
// CHECK-NEXT:  let b: Alias<string>;
// CHECK-NEXT:              ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:14:1: note: type is defined as not generic here
// CHECK-NEXT:type Alias = number;
// CHECK-NEXT:^
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:25:11: error: ft: type 'C' is not generic
// CHECK-NEXT:  let c: C<string>;
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:13:1: note: type is defined as not generic here
// CHECK-NEXT:class C {}
// CHECK-NEXT:^
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:26:19: error: ft: type 'c_ptr' is not generic
// CHECK-NEXT:  let d: {x: c_ptr<string> | string};
// CHECK-NEXT:                  ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:31:11: error: ft: type 'T' is not generic
// CHECK-NEXT:  let y: T<number> = x;
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}type-args-not-generic-error.js:30:16: note: type is defined as not generic here
// CHECK-NEXT:function param<T>(x: T): void {
// CHECK-NEXT:               ^
// CHECK-NEXT:Emitted 8 errors. exiting.
