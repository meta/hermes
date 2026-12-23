/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// A cycle of unions X -> Y -> X below an object P whose fields share X,
// reached from Start: the cycle error is reported once, as before completed
// types were settled.
//
// The expected output is that of the compiler before completed types were
// settled, whose walk visits every type once per path; it was generated with
// that compiler when this test was written.

type P = {+a: X, +b: X, +s: S};
type S = {+v: number};
type X = Y | S;
type Y = X | P;
type Start = P | string;
function f(a: Start, x: X): void {}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}complete-forward-settled-union-cycle-error.js:21:1: error: ft: type contains a circular reference to itself
// CHECK-NEXT:type Y = X | P;
// CHECK-NEXT:^~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 1 errors. exiting.
