/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=sameSig,paramType,paramCount,paramOrder,optional,rest,thisParam -typed -dump-ir -O0 %s | %FileCheck --match-full-lines %s

// Every part of a function signature is lowered into its IR function type.
// Each case below takes two function types that differ in one part of the
// signature as two parameters, so each prints its full signature; dropping a
// part of the signature in the lowering makes the two print the same. (A
// union of the two would not show it for every part: it keeps only the
// supertype of two related types, and (x?: number) => string is a subtype of
// Base, and Base, which has no `this`, of (this: number, x: number) => string,
// by DS5.) Parameter names are not part of the type: the union in sameSig
// has one arm.

(function () {

type Base = (x: number) => string;

function sameSig(u: Base | ((y: number) => string)): void {}
// CHECK-LABEL: function sameSig(u: function((number) => string)): undefined [typed]

function paramType(u: Base, v: (x: string) => string): void {}
// CHECK-LABEL: function paramType(u: function((number) => string), v: function((string) => string)): undefined [typed]

function paramCount(u: Base, v: (x: number, y: number) => string): void {}
// CHECK-LABEL: function paramCount(u: function((number) => string), v: function((number, number) => string)): undefined [typed]

function paramOrder(
  u: (x: number, y: string) => string,
  v: (x: string, y: number) => string,
): void {}
// CHECK-LABEL: function paramOrder(u: function((number, string) => string), v: function((string, number) => string)): undefined [typed]

function optional(u: Base, v: (x?: number) => string): void {}
// CHECK-LABEL: function optional(u: function((number) => string), v: function((number=) => string)): undefined [typed]

function rest(u: Base, v: (x: number, ...xs: number[]) => string): void {}
// CHECK-LABEL: function rest(u: function((number) => string), v: function((number, ...array(number)) => string)): undefined [typed]

function thisParam(u: Base, v: (this: number, x: number) => string): void {}
// CHECK-LABEL: function thisParam(u: function((number) => string), v: function((this: number, number) => string)): undefined [typed]

})();
