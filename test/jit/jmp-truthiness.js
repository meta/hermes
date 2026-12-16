/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// REQUIRES: jit

// JmpTrue and JmpFalse on a value of unknown type convert it to a boolean
// inline for objects, undefined, null, booleans, symbols and numbers, and
// call the helper for strings and bigints. Every kind of value goes through
// both instructions, taken and not taken.

function ifTrue(x) {
  // JmpFalse over the then-branch.
  if (x)
    return 't';
  return 'f';
}

function ifFalse(x) {
  // JmpTrue over the then-branch.
  if (!x)
    return 'f';
  return 't';
}

function loopWhile(x) {
  // A backwards conditional jump.
  var n = 0;
  while (x) {
    ++n;
    x = n < 3 ? x : null;
  }
  return n;
}

var values = [
  ['object', {}],
  ['array', []],
  ['function', function () {}],
  ['undefined', undefined],
  ['null', null],
  ['true', true],
  ['false', false],
  ['symbol', Symbol('s')],
  ['0', 0],
  ['-0', -0],
  ['1', 1],
  ['-1', -1],
  ['0.5', 0.5],
  ['-1e300', -1e300],
  ['NaN', NaN],
  ['-NaN', -NaN],
  ['Infinity', Infinity],
  ['-Infinity', -Infinity],
  ['2**31', 2147483648],
  ['empty string', ''],
  ['string', 'a'],
  ['long string', 'a'.repeat(100)],
  ['0n', 0n],
  ['1n', 1n],
  ['-1n', -1n],
];

for (var i = 0; i < values.length; ++i) {
  var name = values[i][0];
  var v = values[i][1];
  print(name, ifTrue(v), ifFalse(v), loopWhile(v));
}

// CHECK:object t t 3
// CHECK-NEXT:array t t 3
// CHECK-NEXT:function t t 3
// CHECK-NEXT:undefined f f 0
// CHECK-NEXT:null f f 0
// CHECK-NEXT:true t t 3
// CHECK-NEXT:false f f 0
// CHECK-NEXT:symbol t t 3
// CHECK-NEXT:0 f f 0
// CHECK-NEXT:-0 f f 0
// CHECK-NEXT:1 t t 3
// CHECK-NEXT:-1 t t 3
// CHECK-NEXT:0.5 t t 3
// CHECK-NEXT:-1e300 t t 3
// CHECK-NEXT:NaN f f 0
// CHECK-NEXT:-NaN f f 0
// CHECK-NEXT:Infinity t t 3
// CHECK-NEXT:-Infinity t t 3
// CHECK-NEXT:2**31 t t 3
// CHECK-NEXT:empty string f f 0
// CHECK-NEXT:string t t 3
// CHECK-NEXT:long string t t 3
// CHECK-NEXT:0n f f 0
// CHECK-NEXT:1n t t 3
// CHECK-NEXT:-1n t t 3
