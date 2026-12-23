/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// Expanding A<string> finds in the cache an expansion that is still in
// progress; the cycle of unions is reported, as before completed types were
// settled.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type A<T> = B<A<T>>;
type B<T> = T | number;
type R = A<string>;
function f(r: R): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}complete-forward-settled-expansion-in-progress.js:18:15: error: ft: type contains a circular reference to itself
// CHECK-NEXT:type A<T> = B<A<T>>;
// CHECK-NEXT:              ^~~~
// CHECK-NEXT:Emitted 1 errors. exiting.
