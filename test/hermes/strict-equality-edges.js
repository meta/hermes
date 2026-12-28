/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -O -Xes6-block-scoping -dump-bytecode %s | %FileCheck --check-prefix=BC %s

// Strict equality and truthiness on the values whose decision is not the
// raw bits: NaN (never equal, even to itself in one register), +0 and -0
// (equal, and -0 falsy), strings and bigints with equal contents in
// different cells, '' and 0n (falsy), a symbol (truthy, though it shares a
// tag with the booleans), and the values next to them. The values are made
// at run time and read by index inside "noinline" functions, so that the
// compiler cannot fold any comparison. Every comparison runs through the
// value forms (StrictEq, StrictNeq), the branch forms (JStrictEqual,
// JStrictNotEqual) and their Long forms; every truthiness test through Not,
// JmpTrue, JmpFalse and their Long forms. The bytecode checks at the end
// show that the -O build emits each of these instructions.

var zero = 0;
var one = 1;
var half = 'a';
var objA = {};
var objB = {};
var sym = Symbol('s');
var values = [
  zero / zero, // 0: NaN
  -(zero / zero), // 1: NaN, its sign not guaranteed
  zero, // 2: +0
  -zero, // 3: -0
  one, // 4: 1
  half + 'b', // 5: 'ab'
  [half, 'b'].join(''), // 6: 'ab' in another cell
  '' + one, // 7: '1'
  half.slice(1), // 8: ''
  half + '', // 9: 'a'
  BigInt(one), // 10: 1n
  BigInt('1'), // 11: 1n in another cell
  BigInt(zero), // 12: 0n
  objA, // 13
  objB, // 14
  objA, // 15: the same object as 13
  sym, // 16
  undefined, // 17
  null, // 18
  !zero, // 19: true
  !one, // 20: false
];
// The truthiness of each value above.
var truthy = [
  false, false, false, false, true, true, true, true, false, true, true,
  true, false, true, true, true, true, false, false, true, false,
];

// The reference for ===: Object.is(), except that the two zeroes are equal
// and NaN equals nothing. It decides through native functions; its own
// branches test booleans, and the checks below compare booleans and small
// integers with !==, all decided by their bits.
function isZero(x) {
  return Object.is(x, 0) || Object.is(x, -0);
}
function ref(x, y) {
  if (Number.isNaN(x) || Number.isNaN(y)) return false;
  if (isZero(x) && isZero(y)) return true;
  return Object.is(x, y);
}

// Counted by the long branch bodies, so that they are not dead.
var padCount = 0;
function pad() {
  'noinline';
  ++padCount;
}

function veq(i, j) {
  'noinline';
  return values[i] === values[j];
}
function vne(i, j) {
  'noinline';
  return values[i] !== values[j];
}
function jeq(i, j) {
  'noinline';
  if (values[i] === values[j]) return true;
  return false;
}
function jne(i, j) {
  'noinline';
  if (values[i] !== values[j]) return true;
  return false;
}
// The Long forms: a then-branch longer than 255 bytes, which the jump
// skips, so -O emits JStrictNotEqualLong for jeqLong, JStrictEqualLong for
// jneLong and JmpFalseLong for ifvLong; ifNotLong's long branch gives
// JmpTrueLong.
function jeqLong(i, j) {
  'noinline';
  var r = false;
  if (values[i] === values[j]) {
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    r = true;
  }
  return r;
}
function jneLong(i, j) {
  'noinline';
  var r = false;
  if (values[i] !== values[j]) {
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    r = true;
  }
  return r;
}

function not(i) {
  'noinline';
  return !values[i];
}
function ifv(i) {
  'noinline';
  if (values[i]) return true;
  return false;
}
function ifNot(i) {
  'noinline';
  if (!values[i]) return false;
  return true;
}
function cond(i) {
  'noinline';
  return values[i] ? 1 : 0;
}
function ifvLong(i) {
  'noinline';
  var r = false;
  if (values[i]) {
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    r = true;
  }
  return r;
}
function ifNotLong(i) {
  'noinline';
  if (!values[i]) {
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad(); pad();
    return false;
  }
  return true;
}

// The results compared here are booleans and small integers, whose
// comparison is decided by their bits.
var bad = 0;
var done = 0;
function expect(what, i, j, got, want) {
  ++done;
  if (got !== want) {
    ++bad;
    print('mismatch', what, i, j, got, want);
  }
}

for (var i = 0; i < values.length; ++i) {
  for (var j = 0; j < values.length; ++j) {
    var want = ref(values[i], values[j]);
    expect('veq', i, j, veq(i, j), want);
    expect('vne', i, j, vne(i, j), !want);
    expect('jeq', i, j, jeq(i, j), want);
    expect('jne', i, j, jne(i, j), !want);
    expect('jeqLong', i, j, jeqLong(i, j), want);
    expect('jneLong', i, j, jneLong(i, j), !want);
  }
  var t = truthy[i];
  expect('not', i, -1, not(i), !t);
  expect('ifv', i, -1, ifv(i), t);
  expect('ifNot', i, -1, ifNot(i), t);
  expect('cond', i, -1, cond(i), t ? 1 : 0);
  expect('ifvLong', i, -1, ifvLong(i), t);
  expect('ifNotLong', i, -1, ifNotLong(i), t);
}

// 21 values: 21 * 21 ordered pairs, 6 comparisons each, is 2646; 21 values,
// 6 truthiness tests each, is 126; 2772 in all.
print('bad', bad, 'done', done);
// CHECK: bad 0 done 2772

// Each instruction under test, in the function that is meant to emit it.
// BC-LABEL: Function<veq>(
// BC: {{^}} StrictEq {{.*}}
// BC-LABEL: Function<vne>(
// BC: {{^}} StrictNeq {{.*}}
// BC-LABEL: Function<jeq>(
// BC: {{^}} JStrictEqual {{.*}}
// BC-LABEL: Function<jne>(
// BC: {{^}} JStrictNotEqual {{.*}}
// BC-LABEL: Function<jeqLong>(
// BC: {{^}} JStrictNotEqualLong {{.*}}
// BC-LABEL: Function<jneLong>(
// BC: {{^}} JStrictEqualLong {{.*}}
// BC-LABEL: Function<not>(
// BC: {{^}} Not {{.*}}
// BC-LABEL: Function<ifv>(
// BC: {{^}} JmpTrue {{.*}}
// BC-LABEL: Function<cond>(
// BC: {{^}} JmpFalse {{.*}}
// BC-LABEL: Function<ifvLong>(
// BC: {{^}} JmpFalseLong {{.*}}
// BC-LABEL: Function<ifNotLong>(
// BC: {{^}} JmpTrueLong {{.*}}
