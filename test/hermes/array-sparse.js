/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// What makes an array sparse, and what can be done with its elements.

var isSparse = HermesInternal.isSparseArray;

// The largest distance from its elements at which a dense array grows.
var MAX_GAP = 1 << 20;

// Return the attributes and the value of the own property key of obj:
// "EWC=5", or "EC,get,set" for an accessor, or "none".
function describe(obj, key) {
  var desc = Object.getOwnPropertyDescriptor(obj, key);
  if (!desc) return "none";
  var res =
    (desc.enumerable ? "E" : "") +
    (desc.writable ? "W" : "") +
    (desc.configurable ? "C" : "");
  if ("value" in desc) return res + "=" + desc.value;
  return res + (desc.get ? ",get" : "") + (desc.set ? ",set" : "");
}

// Print the representation and the length of arr, and its elements at indices.
function show(label, arr, ...indices) {
  print(
    label,
    isSparse(arr) ? "sparse" : "dense",
    "length:" + arr.length,
    ...indices.map(i => i + ":" + describe(arr, i))
  );
}

// Assign in sloppy and in strict mode. The index is not a constant, so this
// takes the fast path for numeric keys.
function put(arr, index, value) {
  arr[index] = value;
}
function strictPut(arr, index, value) {
  "use strict";
  arr[index] = value;
}

// Print what func returns, or the name of the error that it throws.
function attempt(label, func) {
  var res;
  try {
    res = func();
  } catch (e) {
    res = e.name;
  }
  print(label, res);
}

print("far write");
// CHECK-LABEL: far write

// To the right, at or above the length.
var a = [1];
a[MAX_GAP + 2] = 2;
show("right", a, 0, 1, MAX_GAP + 1, MAX_GAP + 2);
// CHECK-NEXT: right sparse length:1048579 0:EWC=1 1:none 1048577:none 1048578:EWC=2
print(a[0], a[1], a[MAX_GAP + 2], a[MAX_GAP + 3]);
// CHECK-NEXT: 1 undefined 2 undefined

a = [1];
a[MAX_GAP + 1] = 2;
show("right, near", a, 0, MAX_GAP + 1);
// CHECK-NEXT: right, near dense length:1048578 0:EWC=1 1048577:EWC=2

// To the right, below the length.
a = [1];
a.length = 5000000;
a[MAX_GAP + 2] = 2;
show("right, below the length", a, 0, MAX_GAP + 2);
// CHECK-NEXT: right, below the length sparse length:5000000 0:EWC=1 1048578:EWC=2

a = [1];
a.length = 5000000;
a[MAX_GAP + 1] = 2;
show("right, below the length, near", a, 0, MAX_GAP + 1);
// CHECK-NEXT: right, below the length, near dense length:5000000 0:EWC=1 1048577:EWC=2

// To the left. The first element can have any index.
a = [];
a[MAX_GAP + 2] = 2;
show("first", a, MAX_GAP + 2);
// CHECK-NEXT: first dense length:1048579 1048578:EWC=2
a[1] = 1;
show("left", a, 0, 1, MAX_GAP + 2);
// CHECK-NEXT: left sparse length:1048579 0:none 1:EWC=1 1048578:EWC=2
print(a[0], a[1], a[MAX_GAP + 2]);
// CHECK-NEXT: undefined 1 2

a = [];
a[MAX_GAP + 2] = 2;
a[2] = 1;
show("left, near", a, 2, MAX_GAP + 2);
// CHECK-NEXT: left, near dense length:1048579 2:EWC=1 1048578:EWC=2

// A sparse array takes every other element, in any order.
a = [1];
a[MAX_GAP + 2] = 2;
a[7] = 3;
a[4294967294] = 4;
a[5] = 5;
a[7] = 6;
show("more", a, 0, 5, 6, 7, MAX_GAP + 2, 4294967294);
// CHECK-NEXT: more sparse length:4294967295 0:EWC=1 5:EWC=5 6:none 7:EWC=6 1048578:EWC=2 4294967294:EWC=4

print("dense");
// CHECK-LABEL: dense

// Shrinking an array keeps the storage, which has room for a far element.
function createShrunk() {
  var arr = [1];
  arr[MAX_GAP] = 2;
  arr[2 * MAX_GAP] = 3;
  arr.length = 1;
  return arr;
}
a = createShrunk();
a[2 * MAX_GAP] = 4;
show("room", a, 0, MAX_GAP, 2 * MAX_GAP);
// CHECK-NEXT: room dense length:2097153 0:EWC=1 1048576:none 2097152:EWC=4
a = createShrunk();
a.length = 5000000;
a[2 * MAX_GAP] = 4;
show("room, below the length", a, 0, MAX_GAP, 2 * MAX_GAP);
// CHECK-NEXT: room, below the length dense length:5000000 0:EWC=1 1048576:none 2097152:EWC=4

// A storage without elements can begin at any index.
a = [];
a.push(1);
a.pop();
a[5000000] = 2;
show("no elements", a, 0, 5000000);
// CHECK-NEXT: no elements dense length:5000001 0:none 5000000:EWC=2
a = [];
a.push(1);
a.pop();
a.length = 6000000;
a[5000000] = 2;
show("no elements, below the length", a, 0, 5000000);
// CHECK-NEXT: no elements, below the length dense length:6000000 0:none 5000000:EWC=2

// The description of a symbol is not an index.
a = [1, 2, 3];
a[Symbol("5")] = "sym";
show("symbol", a, 5);
// CHECK-NEXT: symbol dense length:3 5:none

print("attributes");
// CHECK-LABEL: attributes

// Other attributes of an element that exists.
a = [1, 2, 3];
Object.defineProperty(a, 0, {enumerable: false});
show("change", a, 0, 1, 2);
// CHECK-NEXT: change sparse length:3 0:WC=1 1:EWC=2 2:EWC=3
print(a[0], a[1], a[2]);
// CHECK-NEXT: 1 2 3

// A new element with other attributes.
var getterCalls = 0;
var setterCalls = 0;
var stored = 40;
a = [1, , 3];
Object.defineProperty(a, 5, {
  get() {
    ++getterCalls;
    return stored;
  },
  set(value) {
    ++setterCalls;
    stored = value;
  }
});
show("new", a, 0, 1, 2, 3, 5);
// CHECK-NEXT: new sparse length:6 0:EWC=1 1:none 2:EWC=3 3:none 5:,get,set

// Reading calls the getter, and writing calls the setter.
print(a[5], getterCalls, setterCalls);
// CHECK-NEXT: 40 1 0
put(a, 5, 41);
strictPut(a, 5, 42);
print(getterCalls, setterCalls, a[5], getterCalls);
// CHECK-NEXT: 1 2 42 2

// The same with an index that is not a constant, from the array and from an
// object that inherits the accessor. `in` does not call the getter.
function get(obj, index) {
  return obj[index];
}
function has(obj, index) {
  return index in obj;
}
var inherits = Object.create(a);
getterCalls = setterCalls = 0;
print(get(a, 5), get(inherits, 5), get([], 5), getterCalls);
// CHECK-NEXT: 42 42 undefined 2
print(has(a, 5), has(inherits, 5), has(a, 1), has(a, 6), getterCalls);
// CHECK-NEXT: true true false false 2
put(inherits, 5, 43);
print(get(a, 5), setterCalls, inherits.hasOwnProperty(5));
// CHECK-NEXT: 43 1 false
Object.defineProperty(a, 6, {set() {}, configurable: true});
print(get(a, 6), has(a, 6), get(a, 0), get(a, 1), get(a, 2));
// CHECK-NEXT: undefined true 1 undefined 3
delete a[6];
print(get(a, 6), has(a, 6));
// CHECK-NEXT: undefined false
// An element of the prototype is not in the way of an accessor.
Object.setPrototypeOf(a, [, "proto", , , , "proto"]);
print(get(a, 5), get(a, 1), has(a, 1), get(a, 3));
// CHECK-NEXT: 43 proto true undefined

print("operations");
// CHECK-LABEL: operations

// An element that is not writable, and an accessor without a setter.
a = [1, 2, 3];
Object.defineProperty(a, 1, {writable: false});
Object.defineProperty(a, 2, {get: () => 30});
put(a, 1, 20);
put(a, 2, 31);
print(a[1], a[2]);
// CHECK-NEXT: 2 30
attempt("read-only", () => strictPut(a, 1, 20));
// CHECK-NEXT: read-only TypeError
try {
  strictPut(a, 1, 20);
} catch (e) {
  print(e.message);
}
// CHECK-NEXT: Cannot assign to read-only property 1
attempt("no setter", () => strictPut(a, 2, 31));
// CHECK-NEXT: no setter TypeError
strictPut(a, 0, 10);
show("put", a, 0, 1, 2);
// CHECK-NEXT: put sparse length:3 0:EWC=10 1:EC=2 2:EC,get

// The elements of a frozen array are read-only, but a setter is still called.
a = [1, 2];
stored = 0;
setterCalls = 0;
Object.defineProperty(a, 1, {
  set(value) {
    ++setterCalls;
    stored = value;
  }
});
Object.freeze(a);
put(a, 0, 10);
attempt("frozen", () => strictPut(a, 0, 10));
// CHECK-NEXT: frozen TypeError
strictPut(a, 1, 20);
print(stored, setterCalls);
// CHECK-NEXT: 20 1
show("frozen", a, 0, 1);
// CHECK-NEXT: frozen sparse length:2 0:E=1 1:E,set

// Freezing does not make an array sparse.
a = Object.freeze([1, 2]);
put(a, 0, 10);
attempt("frozen", () => strictPut(a, 0, 10));
// CHECK-NEXT: frozen TypeError
show("frozen", a, 0, 1);
// CHECK-NEXT: frozen dense length:2 0:E=1 1:E=2

// Delete elements, and add them again.
a = [1, 2, 3, 4];
Object.defineProperty(a, 1, {configurable: false});
print(delete a[0], delete a[1], delete a[2], delete a[9]);
// CHECK-NEXT: true false true true
attempt("delete", () => {
  "use strict";
  return delete a[1];
});
// CHECK-NEXT: delete TypeError
show("delete", a, 0, 1, 2, 3);
// CHECK-NEXT: delete sparse length:4 0:none 1:EW=2 2:none 3:EWC=4
a[2] = 30;
a[0] = 10;
show("add again", a, 0, 1, 2, 3);
// CHECK-NEXT: add again sparse length:4 0:EWC=10 1:EW=2 2:EWC=30 3:EWC=4
delete a[2];
Object.defineProperty(a, 2, {value: 31});
show("define again", a, 0, 1, 2, 3);
// CHECK-NEXT: define again sparse length:4 0:EWC=10 1:EW=2 2:=31 3:EWC=4

// `in` finds the elements of the array and of its prototype.
a = [1, , 3];
Object.defineProperty(a, 0, {enumerable: false});
print(0 in a, 1 in a, 2 in a, "2" in a, 3 in a, isSparse(a));
// CHECK-NEXT: true false true true false true
var child = Object.create(a);
print(0 in child, 1 in child, child[2], child.hasOwnProperty(2));
// CHECK-NEXT: true false 3 false

// JSON.stringify() calls a getter, and writes an element that is missing as
// null.
a = [1, , "x", {y: [2]}];
Object.defineProperty(a, 0, {writable: false, enumerable: false});
Object.defineProperty(a, 4, {get: () => 5});
print(JSON.stringify(a), isSparse(a));
// CHECK-NEXT: [1,null,"x",{"y":[2]},5] true

print("other definitions");
// CHECK-LABEL: other definitions

// Fields whose names are indices, in a class of arrays.
class Fields extends Array {
  1 = 10;
  "3" = 30;
  5000000 = 20;
}
a = new Fields();
show("fields", a, 0, 1, 3, 5000000);
// CHECK-NEXT: fields sparse length:5000001 0:none 1:EWC=10 3:EWC=30 5000000:EWC=20

// Reflect.set() defines the property in the receiver, here an array, if the
// target has no setter for it.
a = [1, , 3];
Object.defineProperty(a, 0, {writable: false});
print(
  Reflect.set({}, 0, 10, a),
  Reflect.set({}, 1, 20, a),
  Reflect.set({}, "2", 30, a)
);
// CHECK-NEXT: false true true
show("receiver", a, 0, 1, 2);
// CHECK-NEXT: receiver sparse length:3 0:EC=1 1:EWC=20 2:EWC=30
a = [1];
print(Reflect.set({}, 5000000, 20, a));
// CHECK-NEXT: true
show("receiver, far", a, 0, 5000000);
// CHECK-NEXT: receiver, far sparse length:5000001 0:EWC=1 5000000:EWC=20

// A reviver changes the array whose elements it is called for. What it returns
// replaces the element, unless the element is not configurable, and undefined
// deletes it.
a = JSON.parse("[1, 2, 3, 4]", function (key, value) {
  if (key === "0") {
    Object.defineProperty(this, 1, {get: () => 20});
    Object.defineProperty(this, 2, {get: () => 30, configurable: false});
  }
  return key === "3" ? undefined : value;
});
show("reviver", a, 0, 1, 2, 3);
// CHECK-NEXT: reviver sparse length:4 0:EWC=1 1:EWC=20 2:E,get 3:none
