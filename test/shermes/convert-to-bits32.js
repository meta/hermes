/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Os -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xbits32-webs=all -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xbits32-webs=none -exec %s | %FileCheck --match-full-lines %s

// Operations on numbers that the optimizer can compute on raw 32-bit integers
// give the same results as before, at the limits of what it can do. The
// compiler does not know the arguments.

(function () {

// Print what f returns for each argument, or each pair of arguments.
function test(f, args) {
  'noinline';
  print(f.name, args.map(a => {
    var res = Array.isArray(a) ? f(a[0], a[1]) : f(a, 0);
    return Object.is(res, -0) ? '-0' : String(res);
  }).join(' '));
}

var special = [
  0, -0, NaN, Infinity, -Infinity, 0.5, -0.5, 1.9, -1.9,
  2147483647, 2147483648, -2147483648, -2147483649, 2147483647.5,
  4294967295, 4294967296, 4294967297, -4294967295, -4294967296,
  9007199254740991, 9007199254740992, -9007199254740992, 1e300, -1e300, 5e-324,
];

//
// Conversions of every kind of number.
//
function toSigned(x) { return (+x ^ 1) ^ 1; }
test(toSigned, special);
// CHECK: toSigned 0 0 0 0 0 0 0 1 -1 2147483647 -2147483648 -2147483648 2147483647 2147483647 -1 0 1 1 0 -1 0 0 0 0 0
function toUnsigned(x) { return (+x ^ 1) >>> 0; }
test(toUnsigned, special);
// CHECK-NEXT: toUnsigned 1 1 1 1 1 1 1 0 4294967294 2147483646 2147483649 2147483649 2147483646 2147483646 4294967294 1 0 0 1 4294967294 1 1 1 1 1

//
// Shift counts are taken modulo 32.
//
var counts = [-1, -33, 0.9, 31, 32, 33, 4294967295, 4294967296, NaN];
function shiftLeft(x, y) { return ((x ^ 0) << +y) ^ 0; }
test(shiftLeft, counts.map(c => [-5, c]));
// CHECK-NEXT: shiftLeft -2147483648 -2147483648 -5 -2147483648 -5 -10 -2147483648 -5 -5
function shiftRight(x, y) { return ((x ^ 0) >> +y) ^ 0; }
test(shiftRight, counts.map(c => [-5, c]));
// CHECK-NEXT: shiftRight -1 -1 -5 -1 -5 -3 -1 -5 -5
function shiftRightUnsigned(x, y) { return (x ^ 0) >>> +y; }
test(shiftRightUnsigned, counts.map(c => [-5, c]));
// CHECK-NEXT: shiftRightUnsigned 1 1 4294967291 1 4294967291 2147483645 1 4294967291 4294967291

//
// Arithmetic wraps if only the low bits are used.
//
var limits = [
  [2147483647, 1], [2147483647, 2147483647], [-2147483648, -1],
  [-2147483648, -2147483648], [0, 0], [-1, 1], [65537, 65537],
];
function addLow(x, y) { return ((x | 0) + (y | 0)) | 0; }
test(addLow, limits);
// CHECK-NEXT: addLow -2147483648 -2 2147483647 0 0 0 131074
function subtractLow(x, y) { return ((x | 0) - (y | 0)) | 0; }
test(subtractLow, limits);
// CHECK-NEXT: subtractLow 2147483646 0 -2147483647 0 0 -2 0
function hash(x, y) { return ((x | 0) * 31 + (y | 0)) >>> 0; }
test(hash, limits);
// CHECK-NEXT: hash 2147483618 4294967264 2147483647 0 0 4294967266 2097184
function negateLow(x) { return -(x | 0) | 0; }
test(negateLow, [0, 1, -1, -2147483648, 2147483647]);
// CHECK-NEXT: negateLow 0 -1 1 -2147483648 -2147483647
// The product needs more bits than a number has, so it is rounded.
function multiplyLow(x, y) { return ((x | 0) * (y | 0)) | 0; }
test(multiplyLow, [
  [2147483647, 2147483647], [123456789, 987654321], [-2147483648, 2147483647],
]);
// CHECK-NEXT: multiplyLow 0 -67153024 -2147483648
function imulLow(x, y) { return Math.imul(x | 0, y | 0) ^ 0; }
test(imulLow, [
  [2147483647, 2147483647], [123456789, 987654321], [-2147483648, 2147483647],
]);
// CHECK-NEXT: imulLow 1 -67153019 -2147483648

//
// Up to 2^53, a number is exact. For x = -2^31, the product is 2^53, and with 1
// more it is still 2^53.
//
function productAtLimit(x) { return ((x | 0) * -4194304) | 0; }
test(productAtLimit, [-2147483648, -2147483647, 2147483647]);
// CHECK-NEXT: productAtLimit 0 -4194304 4194304
function sumAboveLimit(x) { return ((x | 0) * -4194304 + 1) | 0; }
test(sumAboveLimit, [-2147483648, -2147483647, 2147483647]);
// CHECK-NEXT: sumAboveLimit 0 -4194303 4194305
function incrementAboveLimit(x) {
  var y = (x | 0) * -4194304;
  y++;
  return y | 0;
}
test(incrementAboveLimit, [-2147483648, -2147483647]);
// CHECK-NEXT: incrementAboveLimit 0 -4194303
// A product with 0 is NaN if the other number is infinite.
function productWithZero(x) { return ((+x * 0) + 1) | 0; }
test(productWithZero, [5, -5, NaN, Infinity]);
// CHECK-NEXT: productWithZero 1 1 0 0
// 2^53 + 1 is rounded.
function anyNumberPlusOne(x) { return (+x + 1) | 0; }
test(anyNumberPlusOne, [9007199254740992, 9007199254740991, 0.5, 2147483647]);
// CHECK-NEXT: anyNumberPlusOne 0 0 1 -2147483648

//
// If a sum is used as a number too, all of it is needed.
//
var seen;
function see(x) { 'noinline'; seen = x; }
function sumUsedTwice(x, y) {
  var t = (x | 0) + (y | 0);
  see(t);
  return ((t + 1) | 0) + ' of ' + seen;
}
test(sumUsedTwice, [[2147483647, 2147483647], [-2147483648, -1]]);
// CHECK-NEXT: sumUsedTwice -1 of 4294967294 -2147483648 of -2147483649
function sumCompared(x, y) {
  var t = (x | 0) + (y | 0);
  return ((t | 0) < 0) + ' ' + (t < 0);
}
test(sumCompared, [[2147483647, 1], [-2147483648, -1], [-1, -1]]);
// CHECK-NEXT: sumCompared true false false true true true
// The other operand of | can be an object, so the sum stays a number.
function sumOrObject(x, y) { return ((x | 0) + 1) | y; }
test(sumOrObject, [
  [2147483647, {valueOf() { return 5; }}], [-2, '6'], [6, undefined],
]);
// CHECK-NEXT: sumOrObject -2147483643 -1 7

//
// The remainder of an unsigned integer.
//
var unsigned = [0, 1, 6, 7, 2147483648, 4294967294, 4294967295];
function moduloSeven(x) { return (x >>> 0) % 7; }
test(moduloSeven, unsigned);
// CHECK-NEXT: moduloSeven 0 1 6 0 2 2 3
function moduloMinusSeven(x) { return (x >>> 0) % -7; }
test(moduloMinusSeven, unsigned);
// CHECK-NEXT: moduloMinusSeven 0 1 6 0 2 2 3
function moduloLargest(x) { return (x >>> 0) % 4294967295; }
test(moduloLargest, unsigned);
// CHECK-NEXT: moduloLargest 0 1 6 7 2147483648 4294967294 0
function moduloMinusLargest(x) { return (x >>> 0) % -4294967295; }
test(moduloMinusLargest, unsigned);
// CHECK-NEXT: moduloMinusLargest 0 1 6 7 2147483648 4294967294 0
function moduloTooLarge(x) { return (x >>> 0) % 4294967296; }
test(moduloTooLarge, unsigned);
// CHECK-NEXT: moduloTooLarge 0 1 6 7 2147483648 4294967294 4294967295
function moduloZero(x) { return (x >>> 0) % 0; }
test(moduloZero, unsigned);
// CHECK-NEXT: moduloZero NaN NaN NaN NaN NaN NaN NaN
// The remainder of a negative number can be -0.
function moduloSigned(x) { return (x | 0) % 2; }
test(moduloSigned, [-4, -3, 4, 3, -2147483648]);
// CHECK-NEXT: moduloSigned -0 -1 0 1 -0

//
// Comparisons. -1 and 4294967295 have the same bits.
//
var pairs = [
  [-1, -1], [-1, 1], [1, -1], [2147483647, -2147483648],
  [-2147483648, 2147483647],
];
function compareSigned(x, y) {
  var a = x ^ 0, b = y ^ 0;
  return [a < b, a <= b, a > b, a >= b, a === b, a !== b, a == b, a != b]
      .map(Number).join('');
}
test(compareSigned, pairs);
// CHECK-NEXT: compareSigned 01011010 11000101 00110101 00110101 11000101
function compareUnsigned(x, y) {
  var a = x >>> 0, b = y >>> 0;
  return [a < b, a <= b, a > b, a >= b, a === b, a !== b, a == b, a != b]
      .map(Number).join('');
}
test(compareUnsigned, pairs);
// CHECK-NEXT: compareUnsigned 01011010 00110101 11000101 11000101 00110101
function compareMixed(x, y) {
  var a = x ^ 0, b = y >>> 0;
  return [a < b, a <= b, a > b, a >= b, a === b, a !== b, a == b, a != b]
      .map(Number).join('');
}
test(compareMixed, pairs);
// CHECK-NEXT: compareMixed 11000101 11000101 11000101 11000101 11000101

//
// The same bits as two different numbers.
//
function sameBits(x) {
  var a = (x ^ 1) >>> 0;
  return a + ' ' + (a | 0);
}
test(sameBits, [-1, 5]);
// CHECK-NEXT: sameBits 4294967294 -2 4 4

//
// Phis.
//
function signedOrUnsigned(x, y) {
  var a = x ? y | 0 : y >>> 0;
  return a + 1;
}
test(signedOrUnsigned, [[0, -1], [1, -1]]);
// CHECK-NEXT: signedOrUnsigned 4294967296 0
function integerOrUndefined(x, y) {
  var a;
  if (x) a = y ^ 1;
  return a;
}
test(integerOrUndefined, [[0, 5], [1, 5]]);
// CHECK-NEXT: integerOrUndefined undefined 4
function fibonacci(n) {
  var a = 0, b = 1;
  for (var i = 0; i < n; ++i) {
    var next = (a + b) | 0;
    a = b;
    b = next;
  }
  return a;
}
test(fibonacci, [0, 1, 10, 46, 47, 100]);
// CHECK-NEXT: fibonacci 0 1 55 1836311903 -1323752223 -980107325
function greatestDivisor(x, y) {
  var a = x >>> 0, b = y >>> 0;
  while (b) {
    var rest = a;
    while (rest >= b) rest = (rest - b) >>> 0;
    a = b;
    b = rest;
  }
  return a;
}
test(greatestDivisor, [[12, 18], [4294967290, 2147483645], [7, 0]]);
// CHECK-NEXT: greatestDivisor 6 2147483645 7

//
// Loops.
//
function xorShift(n, x) {
  x = x | 0;
  for (var i = 0; i < n; ++i) {
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
  }
  return x;
}
test(xorShift, [[0, 1], [1, 1], [100, 12345]]);
// CHECK-NEXT: xorShift 1 270369 591210863
function fnv(n, h) {
  h = h | 0;
  for (var i = 0; i < n; ++i) h = Math.imul(h ^ i, 16777619);
  return h;
}
test(fnv, [[0, 1], [1, 1], [100, 12345]]);
// CHECK-NEXT: fnv 1 16777619 1579816709
function polynomial(n, h) {
  h = h | 0;
  for (var i = 0; i < n; i = (i + 1) | 0) h = (h * 31 + i) | 0;
  return h;
}
test(polynomial, [[0, 1], [1, 1], [100, 12345]]);
// CHECK-NEXT: polynomial 1 31 -181459989
function sumOfRemainders(n, s) {
  s = s | 0;
  for (var i = 0; i < n; ++i) s = (s + (i >>> 0) % 7) | 0;
  return s;
}
test(sumOfRemainders, [[0, 1], [10, 1], [100, 2147483647]]);
// CHECK-NEXT: sumOfRemainders 1 25 -2147483354
// The same number is an operand in the loop, and the input of a phi at its end.
function previousValue(values, n) {
  var last = 1, s = 0;
  for (var i = 0; i < n; ++i) {
    var x = values[i] | 0;
    s ^= last ^ x;
    last = x;
  }
  return s ^ last;
}
test(previousValue, [[[5], 1], [[5, 77, -3, 1e10], 4]]);
// CHECK-NEXT: previousValue 1 1
// The counter is not an integer in the last iterations.
function longLoop(start) {
  var sum = 0;
  for (var i = +start, end = i + 6; i < end; i += 2) sum = (sum + (i & 7)) | 0;
  return sum;
}
test(longLoop, [0, 0.5, 4294967295, 9007199254740992]);
// CHECK-NEXT: longLoop 6 6 11 6

//
// Raw integers in a function with a try are kept when something is thrown, and
// objects next to them.
//
function maybeThrow(x) { 'noinline'; if (x) throw {value: x}; }
function inTry(x, y) {
  var h = x | 0, last = {value: 'none'};
  for (var i = 0; i < 4; ++i) {
    try {
      h = (h * 31 + 7) | 0;
      maybeThrow((h ^ y) & 1);
      h = (h ^ (h >>> 3)) | 0;
    } catch (e) {
      last = e;
      h = (h + 1) | 0;
    }
  }
  return h + ' ' + last.value;
}
test(inTry, [[1, 0], [1, 1], [-2147483648, 0]]);
// CHECK-NEXT: inTry 1020838 1 1169793 1 -2147237376 1

//
// A generator keeps them over a yield.
//
function* generate(x, n) {
  var h = x | 0;
  for (var i = 0; i < n; ++i) {
    h = (h * 31 + i) | 0;
    var u = h >>> 1;
    yield h;
    h = (h ^ u) | 0;
  }
  return h;
}
function generated(x, n) {
  var it = generate(x, n), s = '', r;
  while (!(r = it.next()).done) s += r.value + ',';
  return s + r.value;
}
test(generated, [[-1, 3], [2147483647, 2]]);
// CHECK-NEXT: generated -31,-2147483120,1073766378,1610641439 2147483617,-1073741296,-1610611944

})();
