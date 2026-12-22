/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// JSON.stringify reads the elements of a simple array straight from its
// storage. Serializing an element can run user code which changes the array or
// its prototype chain; the elements after it must then be read as the spec
// says, with a [[Get]] per index.
//
// All cases share one process, and some changes leave the fast path disabled
// for the rest of it, which would let every later case pass without testing
// anything. So each case undoes its changes before the next one, and
// `proto-accessor`, after which the fast path stays disabled, is last.
// `moved-values-again` lets a build without the re-check show that the cases
// before it left the fast path enabled.

// Control `plain`: nothing changes, and a hole prints null.
var arr = [{toJSON() { return 0; }}, 1, , 3];
print(JSON.stringify(arr));
// CHECK: [0,1,null,3]

// `moved-values`: the storage moves to index 2, keeping 6 elements.
var arr = [{toJSON() {
  arr.length = 0;
  for (var i = 2; i < 8; ++i)
    arr[i] = i;
  return 0;
}}, 'a', 'b', 'c', 'd', 'e'];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,2,3,4,5]

// `moved`: the storage moves past the original length.
var arr = [{toJSON() { arr.length = 0; arr[5] = 'x'; return 0; }}, 1, 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,null]

// `moved-freed`: the storage moves and is then freed.
var arr = [{toJSON() {
  arr.length = 0;
  arr[5] = 'x';
  arr.length = 3;
  return 0;
}}, 1, 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,null]

// `proto-data`: an element is added to Array.prototype.
var arr = [{toJSON() { Array.prototype[1] = 42; return 0; }}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]
delete Array.prototype[1];
Array.prototype.length = 0;

// `proto-parent`: Array.prototype gets a parent with an element.
var arr = [{toJSON() {
  Object.setPrototypeOf(Array.prototype, {1: 42});
  return 0;
}}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]
Object.setPrototypeOf(Array.prototype, Object.prototype);

// `nested-gap`: the change happens in a nested array, so the outer array sees
// it after the recursion. An array replacer keeps the fast path. Spaces are
// shown as underscores, and the result is quoted to show the newlines.
var x = {toJSON() { Array.prototype[1] = 42; return 0; }};
print(JSON.stringify(
    JSON.stringify([[x], , 2], [], 2).replace(/ /g, "_")));
// CHECK-NEXT: "[\n__[\n____0\n__],\n__42,\n__2\n]"
delete Array.prototype[1];
Array.prototype.length = 0;

// `bigint`: serializing a BigInt element can run user code too.
BigInt.prototype.toJSON = function () { Array.prototype[1] = 42; return 0; };
print(JSON.stringify([1n, , 2]));
// CHECK-NEXT: [0,42,2]
delete BigInt.prototype.toJSON;
delete Array.prototype[1];
Array.prototype.length = 0;

// `bigint-moved`: a BigInt element moves the storage, as in `moved-values`.
var arr = [1n, 'a', 'b', 'c', 'd', 'e'];
BigInt.prototype.toJSON = function () {
  arr.length = 0;
  for (var i = 2; i < 8; ++i)
    arr[i] = i;
  return 0;
};
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,2,3,4,5]
delete BigInt.prototype.toJSON;

// `proto-data-late`: a later element makes the change, after an earlier
// re-check has passed.
var arr = [{toJSON() { return 0; }}, ,
           {toJSON() { Array.prototype[3] = 42; return 1; }}, , 4];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,1,42,4]
delete Array.prototype[3];
Array.prototype.length = 0;

// `proto-data-own`: an element added to Array.prototype shows only through the
// hole at its index; the array's own elements and its other hole do not change.
var arr = [{toJSON() { Array.prototype[2] = 42; return 0; }}, 1, , 3, , 5];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,1,42,3,null,5]
delete Array.prototype[2];
Array.prototype.length = 0;

// `own-parent`: the array itself gets a parent with an element. Its storage and
// the usual prototype chain do not change.
var arr = [{toJSON() { Object.setPrototypeOf(arr, {1: 42}); return 0; }}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]

// `own-accessor`: an element getter is defined on the array itself. Its storage
// and the prototype chain do not change.
var arr = [{toJSON() {
  Object.defineProperty(arr, 1, {get() { return 42; }, configurable: true});
  return 0;
}}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]

// `hole-throws`: a getter that a hole now finds in the prototype chain throws,
// and the exception ends the serialization.
var arr = [{toJSON() {
  Object.setPrototypeOf(Array.prototype,
                        {get 1() { throw new Error("hole"); }});
  return 0;
}}, , 2];
try {
  print(JSON.stringify(arr));
} catch (e) {
  print("caught", e.message);
}
// CHECK-NEXT: caught hole
Object.setPrototypeOf(Array.prototype, Object.prototype);

// `hole-last`: the hole that finds an element in Array.prototype is the last
// element.
var arr = [{toJSON() { Array.prototype[1] = 42; return 0; }}, ,];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42]
delete Array.prototype[1];
Array.prototype.length = 0;

// `hole-getter`: a getter that a hole now finds in the parent of
// Array.prototype gets the array as its receiver. It returns 42 and changes the
// next element, which must be read after it. It runs once.
var calls = 0;
var arr = [{toJSON() {
  Object.setPrototypeOf(Array.prototype, {get 1() {
    ++calls;
    if (this === arr)
      arr[2] = 9;
    return 42;
  }});
  return 0;
}}, , 2];
print(JSON.stringify(arr), calls);
// CHECK-NEXT: [0,42,9] 1
Object.setPrototypeOf(Array.prototype, Object.prototype);

// Control `long-length`: fewer elements in storage than the length, so the
// fast path is not taken at all.
var e = [1];
e.length = 3;
print(JSON.stringify(e));
// CHECK-NEXT: [1,null,null]

// `moved-values-again`: as `moved-values`. Without the re-check it fails only
// if the cases above left the fast path enabled.
var arr = [{toJSON() {
  arr.length = 0;
  for (var i = 2; i < 8; ++i)
    arr[i] = i;
  return 0;
}}, 'a', 'b', 'c', 'd', 'e'];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,2,3,4,5]

// `proto-accessor`: an element getter is defined on Array.prototype. Last,
// because it disables the fast path for the rest of the process.
var arr = [{toJSON() {
  Object.defineProperty(Array.prototype, 1,
                        {get() { return 42; }, configurable: true});
  return 0;
}}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]
delete Array.prototype[1];
Array.prototype.length = 0;
