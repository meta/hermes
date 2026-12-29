/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s

// Regression test for dz issue 01a2a5a8-d486-7bc7-9cea-a4bd2a01efde
// (see also test/BCGen/HBC/Direct/array-iterator-proto-mutation.js for -Od).
//
// for-of, array destructuring, array spread and the Set constructor iterate
// arrays by index, without creating an iterator. Check that they still use
// %ArrayIteratorPrototype%.next and %ArrayIteratorPrototype%.return if user code
// defines them.

var ArrayIterProto = Object.getPrototypeOf([][Symbol.iterator]());
var origNext = ArrayIterProto.next;

// 1. Mid-loop %ArrayIteratorPrototype%.return mutation on for-of break.
(function testForOfBreakReturn() {
  var closed = 0;
  for (var x of [1, 2]) {
    ArrayIterProto.return = function() {
      closed++;
      return { value: undefined, done: true };
    };
    break;
  }
  delete ArrayIterProto.return;
  print("for-of break return:", closed);
})();
// CHECK: for-of break return: 1

// 2. Unfinished ArrayPattern destructuring close after .return mutation.
(function testArrayPatternReturn() {
  var closed = 0;
  ArrayIterProto.return = function() {
    closed++;
    return { value: undefined, done: true };
  };
  var [a] = [10, 20];
  delete ArrayIterProto.return;
  print("array-pattern return:", a, closed);
})();
// CHECK-NEXT: array-pattern return: 10 1

// 3. Generator suspended inside for-of over array, then .return installed.
(function testGeneratorForOfReturn() {
  var closed = 0;
  function* g() {
    for (var x of [1, 2]) {
      yield x;
    }
  }
  var it = g();
  var first = it.next().value;
  ArrayIterProto.return = function() {
    closed++;
    return { value: undefined, done: true };
  };
  it.return();
  delete ArrayIterProto.return;
  print("generator for-of return:", first, closed);
})();
// CHECK-NEXT: generator for-of return: 1 1

// 4. %ArrayIteratorPrototype%.next override before for-of.
(function testPatchedNext() {
  var steps = 0;
  ArrayIterProto.next = function() {
    steps++;
    return steps === 1 ? { value: 99, done: false } : { value: undefined, done: true };
  };
  var out = [];
  for (var x of [1, 2]) {
    out.push(x);
  }
  ArrayIterProto.next = origNext;
  print("patched next:", out.join(","), steps);
})();
// CHECK-NEXT: patched next: 99 2

// 5. %ArrayIteratorPrototype%.next override before array spread and the
// Set constructor, which iterate arrays by index (dz issue
// 01a2b088-d4b3-75ae-b5cf-eae76656b9a5).
(function testPatchedNextSpreadAndSet() {
  ArrayIterProto.next = function() {
    return { value: undefined, done: true };
  };
  function count() {
    return arguments.length;
  }
  print(
    "patched next spread/set:",
    [...[1, 2]].length,
    count(...[1, 2]),
    new Set([1, 2]).size);
  ArrayIterProto.next = origNext;
  print(
    "restored next spread/set:",
    [...[1, 2]].length,
    count(...[1, 2]),
    new Set([1, 2]).size);
})();
// CHECK-NEXT: patched next spread/set: 0 0 0
// CHECK-NEXT: restored next spread/set: 2 2 2
