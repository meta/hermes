/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xhermes-internal-test-methods -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// Tests for TypedArray.prototype.toReversed, toSorted and with.

'use strict';

print("START");
// CHECK-LABEL: START

var numberCtors = [
  Int8Array,
  Uint8Array,
  Uint8ClampedArray,
  Int16Array,
  Uint16Array,
  Int32Array,
  Uint32Array,
  Float16Array,
  Float32Array,
  Float64Array,
];
var bigintCtors = [BigInt64Array, BigUint64Array];

function check(name, cond) {
  if (!cond) print("FAILED:", name);
}

function errorName(f) {
  try {
    f();
  } catch (e) {
    return e.name;
  }
  return "no error";
}

// Every element type, using a view that doesn't start at offset 0, and with
// odd, even and zero lengths.
numberCtors.concat(bigintCtors).forEach(function (C) {
  var conv = bigintCtors.includes(C) ? BigInt : Number;
  var full = new C([9, 3, 1, 2, 5, 9].map(conv));
  var ta = full.subarray(1, 5);

  var reversed = ta.toReversed();
  check(C.name + " toReversed", reversed.join() === "5,2,1,3");
  check(C.name + " toReversed odd",
    full.subarray(1, 4).toReversed().join() === "2,1,3");

  var sorted = ta.toSorted();
  check(C.name + " toSorted", sorted.join() === "1,2,3,5");
  var descending = ta.toSorted(function (a, b) { return a < b ? 1 : -1; });
  check(C.name + " toSorted comparefn", descending.join() === "5,3,2,1");

  var replaced = ta.with(-1, conv(7));
  check(C.name + " with", replaced.join() === "3,1,2,7");

  [reversed, sorted, descending, replaced].forEach(function (res) {
    check(C.name + " type", Object.getPrototypeOf(res) === C.prototype);
    check(C.name + " new buffer", res.buffer !== ta.buffer);
    check(C.name + " buffer size",
      res.byteOffset === 0 && res.buffer.byteLength === ta.byteLength);
  });
  check(C.name + " unchanged", full.join() === "9,3,1,2,5,9");

  var empty = new C(0);
  check(C.name + " empty toReversed", empty.toReversed().length === 0);
  check(C.name + " empty toSorted", empty.toSorted().length === 0);
  check(C.name + " empty toSorted comparefn",
    empty.toSorted(function () { return 0; }).length === 0);
  check(C.name + " empty with",
    errorName(function () { empty.with(0, conv(1)); }) === "RangeError");
});
print("all types done");
// CHECK-NEXT: all types done

// The default order is numeric, -0 is before +0 and NaN is last.
print(new Float64Array([10, NaN, 9, 0, -0, -Infinity]).toSorted()
  .map(function (x) { return Object.is(x, -0) ? -1 : x; }).join());
// CHECK-NEXT: -Infinity,-1,0,9,10,NaN

// The new value is converted to the element type.
print(new Uint8Array([1, 2]).with(0, 257).join());
// CHECK-NEXT: 1,2
print(new Uint8ClampedArray([1, 2]).with(0, 257).join());
// CHECK-NEXT: 255,2
print(new BigUint64Array([1n, 2n]).with(0, -1n).join());
// CHECK-NEXT: 18446744073709551615,2

// Invalid indices and values.
var u8 = new Uint8Array([1, 2, 3]);
[3, -4, Infinity, -Infinity].forEach(function (i) {
  print(errorName(function () { u8.with(i, 0); }));
});
// CHECK-NEXT: RangeError
// CHECK-NEXT: RangeError
// CHECK-NEXT: RangeError
// CHECK-NEXT: RangeError
print(errorName(function () { u8.with(0, 1n); }));
// CHECK-NEXT: TypeError
print(errorName(function () { new BigInt64Array(1).with(0, 1); }));
// CHECK-NEXT: TypeError

// Invalid comparator and invalid receivers.
print(errorName(function () { u8.toSorted(null); }));
// CHECK-NEXT: TypeError
["toReversed", "toSorted", "with"].forEach(function (name) {
  var f = Uint8Array.prototype[name];
  print(name, f.name, f.length, errorName(function () { f.call([1], 0, 0); }));
});
// CHECK-NEXT: toReversed toReversed 0 TypeError
// CHECK-NEXT: toSorted toSorted 1 TypeError
// CHECK-NEXT: with with 2 TypeError

// Errors from the comparator are propagated.
[u8, new BigInt64Array([2n, 1n])].forEach(function (ta) {
  print(errorName(function () {
    ta.toSorted(function () { throw new SyntaxError("from comparefn"); });
  }));
});
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError

// Detaching or modifying the source in the comparator doesn't affect the
// result.
[new Int16Array([3, 1, 2]), new BigInt64Array([3n, 1n, 2n])].forEach(
  function (ta) {
    print(ta.toSorted(function (a, b) {
      if (ta.length) {
        ta.fill(ta[0]);
        HermesInternal.detachArrayBuffer(ta.buffer);
      }
      return a < b ? -1 : 1;
    }).join());
  }
);
// CHECK-NEXT: 1,2,3
// CHECK-NEXT: 1,2,3

// The source can be detached while converting the arguments of with.
var detachedByIndex = new Uint8Array([1, 2]);
print(errorName(function () {
  detachedByIndex.with({
    valueOf: function () {
      HermesInternal.detachArrayBuffer(detachedByIndex.buffer);
      return 0;
    }
  }, 5);
}));
// CHECK-NEXT: RangeError
var detachedByValue = new Uint8Array([1, 2]);
print(errorName(function () {
  detachedByValue.with(0, {
    valueOf: function () {
      HermesInternal.detachArrayBuffer(detachedByValue.buffer);
      return 5;
    }
  });
}));
// CHECK-NEXT: RangeError

// All of them throw if the source is already detached.
print(errorName(function () { detachedByValue.toReversed(); }));
// CHECK-NEXT: TypeError
print(errorName(function () { detachedByValue.toSorted(); }));
// CHECK-NEXT: TypeError
print(errorName(function () { detachedByValue.with(0, 1); }));
// CHECK-NEXT: TypeError

print("DONE");
// CHECK-NEXT: DONE
