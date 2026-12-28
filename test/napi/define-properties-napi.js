/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: napi
// UNSUPPORTED: windows

// RUN: sed 's|ADDON_PATH|%napi_addon_dir/napi_define_properties_addon.node|' %s > %t.js && %hermes -Xhermes-internal-test-methods %t.js | %FileCheck --match-full-lines %s

// napi_define_properties() with a name that is an array index, on an array and
// on an arguments object, which hold it as an element.

"use strict";

var addon = loadNativeModule("ADDON_PATH");

// Print the representation and the length of obj, and the descriptor of its own
// property key.
function show(label, obj, key) {
  var desc = Object.getOwnPropertyDescriptor(obj, key);
  var fields = ["none"];
  if (desc) {
    fields = Object.entries(desc).map(([name, value]) =>
      name + ":" + (typeof value === "function" ? "function" : value)
    );
  }
  var kind = HermesInternal.isSparseArray(obj) ? "sparse" : "dense";
  print(label, kind, "length:" + obj.length, ...fields);
}

print("START");
// CHECK-LABEL: START

var array = [];
addon.defineValue(array);
show("value", array, 0);
// CHECK-NEXT: value sparse length:1 value:7 writable:false enumerable:false configurable:false
print(array[0], Object.getOwnPropertyNames(array).join(" "));
// CHECK-NEXT: 7 0 length

array = [];
addon.defineMethod(array);
show("method", array, 0);
// CHECK-NEXT: method sparse length:1 value:function writable:false enumerable:false configurable:false
print(array[0]());
// CHECK-NEXT: 8

array = [];
addon.defineGetter(array);
show("getter", array, 0);
// CHECK-NEXT: getter sparse length:1 get:function set:undefined enumerable:false configurable:false
print(array[0]);
// CHECK-NEXT: 9

// An element that exists is redefined.
array = [1, 2];
addon.defineValue(array);
show("redefine", array, 0);
// CHECK-NEXT: redefine sparse length:2 value:7 writable:false enumerable:false configurable:false
print(array.join(" "));
// CHECK-NEXT: 7 2

// The name can also be a string value.
array = [];
addon.defineName(array, "2");
show("name", array, 2);
// CHECK-NEXT: name sparse length:3 value:7 writable:false enumerable:false configurable:false

// The last index, and the first integer that is not an index.
addon.defineName(array, "4294967294");
show("name", array, "4294967294");
// CHECK-NEXT: name sparse length:4294967295 value:7 writable:false enumerable:false configurable:false
array = [];
addon.defineName(array, "4294967295");
show("name", array, "4294967295");
// CHECK-NEXT: name dense length:0 value:7 writable:false enumerable:false configurable:false

// The array refuses a new element and a new named property.
for (var name of ["0", "foo"]) {
  try {
    addon.defineName(Object.preventExtensions([]), name);
    print("no error");
  } catch (e) {
    print(e.name);
  }
}
// CHECK-NEXT: TypeError
// CHECK-NEXT: TypeError

// Adding an element to an arguments object does not change its length.
var args = (function () {
  return arguments;
})();
addon.defineValue(args);
show("arguments", args, 0);
// CHECK-NEXT: arguments sparse length:0 value:7 writable:false enumerable:false configurable:false
print(args[0]);
// CHECK-NEXT: 7

// The description of a symbol is not an index.
array = [];
var symbol = Symbol("0");
addon.defineName(array, symbol);
show("symbol", array, symbol);
// CHECK-NEXT: symbol dense length:0 value:7 writable:false enumerable:false configurable:false
show("symbol", array, 0);
// CHECK-NEXT: symbol dense length:0 none
print(Object.getOwnPropertySymbols(array)[0] === symbol, array[symbol]);
// CHECK-NEXT: true 7
print(Object.getOwnPropertyNames(array).join(" "));
// CHECK-NEXT: length
