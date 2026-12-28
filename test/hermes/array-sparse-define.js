/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// Object.defineProperty(), Object.seal(), Object.freeze() and `length` on
// arrays that are sparse, or that become sparse.

var isSparse = HermesInternal.isSparseArray;
var define = Object.defineProperty;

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

print("sealed and frozen");
// CHECK-LABEL: sealed and frozen

// An element of a sealed array can become read-only.
var a = Object.seal([1, 2]);
define(a, 0, {writable: false});
show("sealed", a, 0, 1);
// CHECK-NEXT: sealed sparse length:2 0:E=1 1:EW=2
attempt("enumerable", () => define(a, 1, {enumerable: false}));
// CHECK-NEXT: enumerable TypeError
attempt("configurable", () => define(a, 1, {configurable: true}));
// CHECK-NEXT: configurable TypeError

// An element of a frozen array cannot change. The first one is read-only only
// because the array is frozen.
a = [1, 2];
define(a, 1, {writable: false});
Object.freeze(a);
attempt("value", () => define(a, 0, {value: 3}));
// CHECK-NEXT: value TypeError
attempt("writable", () => define(a, 0, {writable: true}));
// CHECK-NEXT: writable TypeError
print(
  Reflect.defineProperty(a, 0, {value: 3}),
  Reflect.defineProperty(a, 0, {writable: true}),
  Reflect.defineProperty(a, 0, {value: 1, writable: false})
);
// CHECK-NEXT: false false true
show("frozen", a, 0, 1);
// CHECK-NEXT: frozen sparse length:2 0:E=1 1:E=2

// Sealing and freezing an array that is already sparse.
for (var op of ["seal", "freeze"]) {
  a = [1, 2, 3];
  define(a, 2, {get: () => 30});
  print(op, isSparse(a), Object.isSealed(a), Object.isFrozen(a));
  Object[op](a);
  print(Object.isSealed(a), Object.isFrozen(a), Object.isExtensible(a));
  show(op, a, 0, 1, 2);
  attempt("push", () => a.push(4));
  attempt("length", () => {
    "use strict";
    return (a.length = 1);
  });
  print(Reflect.set(a, "length", 1), Reflect.set(a, 0, 10));
  print(delete a[0], (a[5] = 6), a.length, 5 in a, a[0]);
}
// CHECK-NEXT: seal true false false
// CHECK-NEXT: true false false
// CHECK-NEXT: seal sparse length:3 0:EW=1 1:EW=2 2:E,get
// CHECK-NEXT: push TypeError
// CHECK-NEXT: length TypeError
// CHECK-NEXT: false true
// CHECK-NEXT: false 6 3 false 10
// CHECK-NEXT: freeze true false false
// CHECK-NEXT: true true false
// CHECK-NEXT: freeze sparse length:3 0:E=1 1:E=2 2:E,get
// CHECK-NEXT: push TypeError
// CHECK-NEXT: length TypeError
// CHECK-NEXT: false false
// CHECK-NEXT: false 6 3 false 1

// The elements themselves say if an array is sealed or frozen, if it is not
// extensible.
a = [1, 2];
Object.preventExtensions(a);
define(a, 0, {configurable: false});
print(isSparse(a), Object.isSealed(a), Object.isFrozen(a));
// CHECK-NEXT: true false false
define(a, 1, {configurable: false, writable: false});
print(Object.isSealed(a), Object.isFrozen(a));
// CHECK-NEXT: true false
define(a, 0, {writable: false});
define(a, "length", {writable: false});
print(Object.isSealed(a), Object.isFrozen(a));
// CHECK-NEXT: true true

print("new elements");
// CHECK-LABEL: new elements

// Attributes that the descriptor does not give are false.
var getter = () => 7;
var setter = value => {};
a = [1];
define(a, 2, {value: 3});
show("value", a, 0, 1, 2);
// CHECK-NEXT: value sparse length:3 0:EWC=1 1:none 2:=3
a = [1, , 3];
define(a, 1, {value: 2, enumerable: true, writable: true});
show("hole", a, 0, 1, 2);
// CHECK-NEXT: hole sparse length:3 0:EWC=1 1:EW=2 2:EWC=3
a = [];
define(a, 0, {});
show("nothing", a, 0);
// CHECK-NEXT: nothing sparse length:1 0:=undefined
a = [1];
a.length = 10;
define(a, 5, {get: getter, set: setter, configurable: true});
show("accessor", a, 0, 5);
// CHECK-NEXT: accessor sparse length:10 0:EWC=1 5:C,get,set
print(a[5]);
// CHECK-NEXT: 7

// With the attributes of an assignment, the array becomes sparse only if the
// element is far away.
var all = {enumerable: true, writable: true, configurable: true};
a = [1];
define(a, 3, {value: 2, ...all});
show("all", a, 0, 1, 3);
// CHECK-NEXT: all dense length:4 0:EWC=1 1:none 3:EWC=2
define(a, 5, {...all});
show("all, no value", a, 5);
// CHECK-NEXT: all, no value dense length:6 5:EWC=undefined
define(a, 5000000, {value: 2, ...all});
show("all, far", a, 0, 3, 5, 5000000);
// CHECK-NEXT: all, far sparse length:5000001 0:EWC=1 3:EWC=2 5:EWC=undefined 5000000:EWC=2
a = [1];
a.length = 6000000;
define(a, 5000000, {value: 2, ...all});
show("all, far, below the length", a, 0, 5000000);
// CHECK-NEXT: all, far, below the length sparse length:6000000 0:EWC=1 5000000:EWC=2

// An array that is not extensible, or that has a read-only length, refuses a
// new element and stays as it was.
a = Object.preventExtensions([1]);
attempt("not extensible", () => define(a, 1, {value: 2}));
// CHECK-NEXT: not extensible TypeError
show("not extensible", a, 0, 1);
// CHECK-NEXT: not extensible dense length:1 0:EWC=1 1:none
a = [1];
define(a, "length", {writable: false});
attempt("read-only length", () => define(a, 1, {value: 2}));
// CHECK-NEXT: read-only length TypeError
show("read-only length", a, 0, 1);
// CHECK-NEXT: read-only length dense length:1 0:EWC=1 1:none

print("redefinition");
// CHECK-LABEL: redefinition

// A value alone, or attributes that it already has, leave an array dense.
a = [1, 2];
define(a, 0, {value: 10});
define(a, 1, {enumerable: true});
show("same attributes", a, 0, 1);
// CHECK-NEXT: same attributes dense length:2 0:EWC=10 1:EWC=2

// Each change of an attribute keeps the value, and a value can come with it.
a = [1, 2, 3, 4];
define(a, 0, {enumerable: false});
define(a, 1, {writable: false});
define(a, 2, {configurable: false});
define(a, 3, {value: 40, writable: false});
show("attributes", a, 0, 1, 2, 3);
// CHECK-NEXT: attributes sparse length:4 0:WC=1 1:EC=2 2:EW=3 3:EC=40

// The value of an element that is configurable but not writable.
define(a, 1, {value: 5});
show("read-only", a, 1);
// CHECK-NEXT: read-only sparse length:4 1:EC=5

// A data element becomes an accessor.
var log = [];
function makeGetter(name) {
  return function () {
    log.push("get " + name);
    return name;
  };
}
function setX(value) {
  log.push("set " + value);
}
var getX = makeGetter("x");
a = [1, 2];
define(a, 0, {get: getX, set: setX});
show("accessor", a, 0, 1);
// CHECK-NEXT: accessor sparse length:2 0:EC,get,set 1:EWC=2

// The other function stays if the descriptor gives only one, also if it is the
// one that the element already has.
function showFunctions(label) {
  var desc = Object.getOwnPropertyDescriptor(a, 0);
  print(label, desc.get === getX, desc.set === setX, describe(a, 0));
}
define(a, 0, {get: getX});
showFunctions("same getter");
// CHECK-NEXT: same getter true true EC,get,set
define(a, 0, {enumerable: false});
showFunctions("attribute");
// CHECK-NEXT: attribute true true C,get,set
define(a, 0, {get: makeGetter("y")});
showFunctions("new getter");
// CHECK-NEXT: new getter false true C,get,set
a[0] = 5;
print(a[0], log.join());
// CHECK-NEXT: y set 5,get y

// An accessor becomes a data element, with a value and without one.
define(a, 0, {writable: true});
show("data", a, 0);
// CHECK-NEXT: data sparse length:2 0:WC=undefined
define(a, 0, {get: getX});
define(a, 0, {value: 6});
show("data", a, 0);
// CHECK-NEXT: data sparse length:2 0:C=6

// The elements of a typed array always have the same attributes.
a = new Uint8Array([1, 2]);
attempt("typed array", () => define(a, 0, {enumerable: false}));
// CHECK-NEXT: typed array TypeError
print(Reflect.defineProperty(a, 0, {value: 5, writable: false}), a[0]);
// CHECK-NEXT: false 1

print("length");
// CHECK-LABEL: length

// Shrinking an array stops above an element that is not configurable.
function createStop() {
  var arr = [0, 1, 2, 3, 4, 5];
  define(arr, 2, {configurable: false});
  return arr;
}
a = createStop();
a.length = 4;
show("shrink", a, 0, 2, 3, 4);
// CHECK-NEXT: shrink sparse length:4 0:EWC=0 2:EW=2 3:EWC=3 4:none
a.length = 1;
show("sloppy", a, 0, 1, 2, 3);
// CHECK-NEXT: sloppy sparse length:3 0:EWC=0 1:EWC=1 2:EW=2 3:none
a = createStop();
attempt("strict", () => {
  "use strict";
  return (a.length = 1);
});
// CHECK-NEXT: strict TypeError
show("strict", a, 0, 1, 2, 3);
// CHECK-NEXT: strict sparse length:3 0:EWC=0 1:EWC=1 2:EW=2 3:none
a.length = 5000000;
show("enlarge", a, 2, 3);
// CHECK-NEXT: enlarge sparse length:5000000 2:EW=2 3:none
a = createStop();
print(Reflect.defineProperty(a, "length", {value: 0, writable: false}));
// CHECK-NEXT: false
print(describe(a, "length"), describe(a, 2), describe(a, 3));
// CHECK-NEXT: =3 EW=2 none

print("copyDataProperties");
// CHECK-LABEL: copyDataProperties

// The array has an accessor only as an element. Copying its properties must
// call the getter.
var calls = 0;
a = [];
define(a, 0, {
  get() {
    ++calls;
    return 7;
  },
  enumerable: true
});
var target = HermesInternal.copyDataProperties({}, a);
print(typeof target[0], target[0], calls, isSparse(a));
// CHECK-NEXT: number 7 1 true
// The same if the accessor replaces a data element.
calls = 0;
a = [1];
define(a, 0, {
  get() {
    ++calls;
    return 8;
  }
});
target = {...a};
print(typeof target[0], target[0], calls, isSparse(a));
// CHECK-NEXT: number 8 1 true
