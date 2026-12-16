/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// REQUIRES: jit

// Strict equality of operands whose types the JIT does not know, for every
// pair of a list of values, in both operand orders: the branching forms
// (JStrictEqual, JStrictNotEqual) and the value forms (StrictEq, StrictNeq)
// against Object.is(), which is native. The emitted sequence picks its
// comparison by the type of the left operand, so each kind of value has to
// be seen on both sides.

function jeq(x, y) {
  if (x === y) return true;
  return false;
}
function jne(x, y) {
  if (x !== y) return true;
  return false;
}
// The same after a call that takes the operands. They are loaded before it,
// so after it they are only in their frame slots, and x86-64 compares
// against the right operand's frame slot. A call that does not take them
// would not do: the parameters would be loaded after it.
function nop() {}
function jeqf(x, y) {
  nop(x, y);
  if (x === y) return true;
  return false;
}
function jnef(x, y) {
  nop(x, y);
  if (x !== y) return true;
  return false;
}
function veq(x, y) {
  return x === y;
}
function vne(x, y) {
  return x !== y;
}

// The reference: Object.is(), except that the two zeroes are equal and NaN
// equals nothing. Strings and bigints compare by content, which Object.is()
// does too.
function ref(x, y) {
  if (typeof x === 'number' && typeof y === 'number') {
    if (x !== x || y !== y) return false;
    if (x === 0 && y === 0) return true;
  }
  return Object.is(x, y);
}

var zero = 0;
var obj = {};
var arr = [];
var fn = function () {};
var sym = Symbol('s');
var half = 'ab';
var values = [
  undefined,
  null,
  true,
  false,
  0,
  -0,
  1,
  -1,
  1.5,
  1.25,
  2 ** 31,
  2 ** 53,
  -(2 ** 53),
  5e-324,
  Infinity,
  -Infinity,
  NaN,
  // NaNs the machine produces: their bits differ between backends.
  zero / zero,
  Infinity - Infinity,
  Math.sqrt(-1),
  '',
  'a',
  'ab',
  // The same contents in another string.
  half + '',
  ['a', 'b'].join(''),
  'abc',
  'aሴ',
  '0',
  '1',
  'NaN',
  'undefined',
  obj,
  {},
  arr,
  [],
  fn,
  Math,
  sym,
  Symbol('s'),
  Symbol.iterator,
  0n,
  1n,
  BigInt(1),
  -1n,
  2n ** 64n,
  BigInt('18446744073709551616'),
];

var bad = 0;
var equalPairs = 0;
function check(i, j) {
  var x = values[i];
  var y = values[j];
  var want = ref(x, y);
  if (want) ++equalPairs;
  if (
    jeq(x, y) !== want ||
    jne(x, y) !== !want ||
    jeqf(x, y) !== want ||
    jnef(x, y) !== !want ||
    veq(x, y) !== want ||
    vne(x, y) !== !want
  ) {
    ++bad;
    print('mismatch', i, j, typeof x, typeof y, want);
  }
}

// Twice, so that the threshold run also executes the compiled code.
for (var pass = 0; pass < 2; ++pass)
  for (var i = 0; i < values.length; ++i)
    for (var j = 0; j < values.length; ++j) check(i, j);

print('pairs', values.length * values.length * 2, 'equal', equalPairs, 'bad', bad);
// CHECK:pairs 4232 equal 108 bad 0
