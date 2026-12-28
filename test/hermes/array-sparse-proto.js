/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// A sparse array as a prototype, first of all Array.prototype. The builtins
// read the storage of an array directly only after checking that its prototype
// chain has no elements, and they remember that check. When Array.prototype
// becomes sparse, they must check again, and must find its elements, although
// its dense storage is empty.

var isSparse = HermesInternal.isSparseArray;
var define = Object.defineProperty;

// Return the own elements of arr as a string, with "-" for a hole.
function str(arr) {
  var res = "";
  for (var i = 0; i < arr.length; ++i)
    res += (i ? " " : "") + (arr.hasOwnProperty(i) ? arr[i] : "-");
  return "[" + res + "]";
}

// Return the own elements of arr after calling func, and what it returns, or
// the name of the error that it throws.
function change(arr, func) {
  var res;
  try {
    res = func(arr);
  } catch (e) {
    res = e.name;
  }
  return str(arr) + " " + (Array.isArray(res) ? str(res) : res);
}

// Remember that the prototype chain has no elements.
print([0, , 2].join(), [0, , 2].indexOf(42), isSparse(Array.prototype));
// CHECK: 0,,2 -1 false

// A data element, because an accessor would change the hidden class of
// Array.prototype twice. With this one, becoming sparse is the only change that
// can invalidate the remembered check.
define(Array.prototype, 1, {value: 42, writable: false, configurable: true});
print([0, , 2].join());
// CHECK-NEXT: 0,42,2
print(isSparse(Array.prototype), Array.prototype.length, isSparse([0, , 2]));
// CHECK-NEXT: true 2 false

print("data element");
// CHECK-LABEL: data element

print([0, , 2].indexOf(42), [0, , 2].lastIndexOf(42));
// CHECK-NEXT: 1 1
print([0, , 2].includes(42), [0, , 2].includes(undefined));
// CHECK-NEXT: true false
print(str([0, , 2]), str([0, , 2].slice()));
// CHECK-NEXT: [0 - 2] [0 42 2]
print(str([0, , 2].concat([3, , 5])), str([0, , 2].toReversed()));
// CHECK-NEXT: [0 42 2 3 42 5] [2 42 0]
print(str([0, , 2].toSorted((x, y) => y - x)));
// CHECK-NEXT: [42 2 0]
print(str([0, , 2].map(x => x + 1)), str([0, , 2].filter(x => x)));
// CHECK-NEXT: [1 43 3] [42 2]
print(str([...[0, , 2]]), str(Array.from([0, , 2])));
// CHECK-NEXT: [0 42 2] [0 42 2]
print(new Float64Array([0, , 2]).join(), JSON.stringify([0, , 2]));
// CHECK-NEXT: 0,42,2 [0,42,2]
print(change([0, , 2], arr => arr.splice(0, 2)));
// CHECK-NEXT: [2] [0 42]
print(change([0, ,], arr => arr.pop()));
// CHECK-NEXT: [0] 42

// The element of the prototype is read-only, so an assignment does not add one
// to the array. Defining an element does.
print(change([0], arr => arr.push(1)));
// CHECK-NEXT: [0] TypeError
print(change([0, ,], arr => arr.reverse()));
// CHECK-NEXT: [42 -] TypeError
print(change([2, , 0], arr => arr.sort()));
// CHECK-NEXT: [0 - 0] TypeError
print(change([0], arr => (arr[1] = 1)));
// CHECK-NEXT: [0] 1
print(change([0], arr => define(arr, 1, {value: 1}).length));
// CHECK-NEXT: [0 1] 2

print("accessor");
// CHECK-LABEL: accessor

// Now the array inherits an accessor. It must be called with the array.
var log = "";
define(Array.prototype, 1, {
  get() {
    log += " get " + this.length;
    return 43;
  },
  set(value) {
    log += " set " + this.length + " " + value;
  }
});
// Print the result, and the calls of the accessor.
function show(res) {
  print(res + ":" + log);
  log = "";
}
show([0, , 2].join());
// CHECK-NEXT: 0,43,2: get 3
show([0, , 2].indexOf(43));
// CHECK-NEXT: 1: get 3
show(str([0, , 2].slice()));
// CHECK-NEXT: [0 43 2]: get 3
show(JSON.stringify([0, , 2]));
// CHECK-NEXT: [0,43,2]: get 3
show(change([0], arr => arr.push(1, 2)));
// CHECK-NEXT: [0 - 2] 3: set 1 1
show(change([0, ,], arr => arr.pop()));
// CHECK-NEXT: [0] 43: get 2
show(change([0, ,], arr => arr.reverse() === arr));
// CHECK-NEXT: [43 -] true: get 2 set 2 0
show(change([2, , 0], arr => arr.sort() === arr));
// CHECK-NEXT: [0 - 43] true: get 3 set 3 2
show(change([0], arr => (arr[1] = 1)));
// CHECK-NEXT: [0] 1: set 1 1

print("no element");
// CHECK-LABEL: no element

// Array.prototype stays sparse without the element.
delete Array.prototype[1];
print([0, , 2].join(), [0, , 2].indexOf(43), isSparse(Array.prototype));
// CHECK-NEXT: 0,,2 -1 true
print(str([0, , 2].slice()), str([0, , 2].toReversed()));
// CHECK-NEXT: [0 - 2] [2 undefined 0]
print(change([0], arr => arr.push(1)), change([0, ,], arr => arr.pop()));
// CHECK-NEXT: [0 1] 2 [0] undefined

// Another array as the prototype. This one inherits a far element, and an
// accessor that must be called with the array.
var parent = [10, 11];
parent[5000000] = 12;
define(parent, 1, {
  get() {
    return this.name;
  }
});
var child = [0, , 2];
child.name = "child";
Object.setPrototypeOf(child, parent);
print(isSparse(parent), isSparse(child), child[1], child[5000000]);
// CHECK-NEXT: true false child 12
print(Array.prototype.join.call(child), 1 in child, 3 in child);
// CHECK-NEXT: 0,child,2 true false
child[1] = 5;
print(str(child));
// CHECK-NEXT: [0 - 2]
child[5000000] = 6;
print(isSparse(child), child[5000000], parent[5000000], child.length);
// CHECK-NEXT: true 6 12 5000001
delete child[5000000];
print(child[5000000]);
// CHECK-NEXT: 12
