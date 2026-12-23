/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// A generic alias that expands to itself is reported as a circular reference,
// with the same diagnostic and exit status as before.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type A<T> = A<T>;
type R = A<number>;
function f(r: R): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}complete-forward-settled-self-alias.js:17:13: error: ft: type contains a circular reference to itself
// CHECK-NEXT:type A<T> = A<T>;
// CHECK-NEXT:            ^
// CHECK-NEXT:Emitted 1 errors. exiting.
