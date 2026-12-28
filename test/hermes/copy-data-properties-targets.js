/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xhermes-internal-test-methods -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// HermesInternal.copyDataProperties() with targets and excluded items other
// than the ones that the compiler passes: a new object, and an object without a
// prototype.

"use strict";

var copy = HermesInternal.copyDataProperties;

// Print the own properties of obj, sorted by name.
function show(label, obj) {
  var names = Object.getOwnPropertyNames(obj).sort();
  print(label, names.map(name => name + ":" + obj[name]).join(" "));
}

// Print the error that a copy throws.
function fails(label, target, source) {
  try {
    copy(target, source);
    print(label, "no error");
  } catch (e) {
    print(label, e instanceof TypeError ? "TypeError" : e);
  }
}

print("START");
// CHECK-LABEL: START

// An index name of the source is an element of an array.
var arr = copy([], {"0": 7});
show("array", arr);
// CHECK-NEXT: array 0:7 length:1
print(Object.entries(Object.getOwnPropertyDescriptor(arr, 0)).join(" "));
// CHECK-NEXT: value,7 writable,true enumerable,true configurable,true
print(HermesInternal.isSparseArray(arr));
// CHECK-NEXT: false
arr = copy([1], {"2000000": 7});
show("array", arr);
// CHECK-NEXT: array 0:1 2000000:7 length:2000001
print(HermesInternal.isSparseArray(arr));
// CHECK-NEXT: true

show("array", copy([1, 2], {"1": 7, "3": 8, name: 9}));
// CHECK-NEXT: array 0:1 1:7 3:8 length:4 name:9

// In a String object it is a character, which cannot be redefined.
fails("string", new String("ab"), {"0": "x"});
// CHECK-NEXT: string TypeError

// CreateDataPropertyOrThrow() throws if the target refuses the property,
// whatever kind of object it is, and for elements and named properties.
fails("array", Object.preventExtensions([]), {"0": 7});
// CHECK-NEXT: array TypeError
fails("array, element", Object.preventExtensions([]), [7]);
// CHECK-NEXT: array, element TypeError
fails("object", Object.preventExtensions({}), {name: 7});
// CHECK-NEXT: object TypeError
fails("object, element", Object.preventExtensions({}), [7]);
// CHECK-NEXT: object, element TypeError
fails("object, accessor", Object.preventExtensions({}), {
  get name() {
    return 7;
  }
});
// CHECK-NEXT: object, accessor TypeError
fails("proxy", new Proxy({}, {defineProperty: () => false}), {name: 7});
// CHECK-NEXT: proxy TypeError

// The trap of a target runs while the properties are copied. What it does to
// the source shows in the copy.
var source = {a: 1, b: 2, c: 3};
var target = {};
copy(
  new Proxy(target, {
    defineProperty(obj, name, desc) {
      delete source.b;
      Object.defineProperty(source, "c", {get: () => 4});
      return Reflect.defineProperty(obj, name, desc);
    }
  }),
  source
);
show("proxy", target);
// CHECK-NEXT: proxy a:1 c:4

// Only the own properties of excludedItems are excluded. The prototype chain is
// not searched, so it runs no trap that could change the source.
source = {a: 1, b: 2, c: 3};
var hasCalls = 0;
var excludedItems = Object.create(
  new Proxy(
    {},
    {
      has() {
        ++hasCalls;
        delete source.c;
        return false;
      }
    }
  ),
  {a: {value: 0}}
);
show("excluded", copy({}, source, excludedItems));
// CHECK-NEXT: excluded b:2 c:3
print(hasCalls);
// CHECK-NEXT: 0

excludedItems = Object.create(
  {a: 0, "1": 0},
  {b: {value: 0}, "2": {value: 0}}
);
show("excluded", copy({}, {a: 1, b: 2, "1": 3, "2": 4}, excludedItems));
// CHECK-NEXT: excluded 1:3 a:1
show("excluded", copy({}, [1, 2, 3], excludedItems));
// CHECK-NEXT: excluded 0:1 1:2

// An element of excludedItems excludes a named property, and one of its
// prototype does not.
excludedItems = Object.setPrototypeOf([0], [0, 0]);
show("excluded", copy({}, {"0": 1, "1": 2, length: 3, a: 4}, excludedItems));
// CHECK-NEXT: excluded 1:2 a:4

// The description of a symbol is not the name of an element, but the symbol can
// be excluded.
var symbol = Symbol("0");
excludedItems = [0];
target = copy({}, {[symbol]: 1, "0": 2, "1": 3}, excludedItems);
print("excluded", target[symbol], target[0], target[1]);
// CHECK-NEXT: excluded 1 undefined 3
excludedItems[symbol] = 0;
target = copy({}, {[symbol]: 1, "0": 2, "1": 3}, excludedItems);
print("excluded", target[symbol], target[0], target[1]);
// CHECK-NEXT: excluded undefined undefined 3

// The name of a function is an own property that is created when it is needed.
show("excluded", copy({}, {name: 1, a: 2}, function f() {}));
// CHECK-NEXT: excluded a:2
