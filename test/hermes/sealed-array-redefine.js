/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// Making an element of a sealed array read-only is a valid redefinition.

function show(name, obj, key) {
  var d = Object.getOwnPropertyDescriptor(obj, key);
  print(
    name,
    d.value,
    'w=' + d.writable,
    'e=' + d.enumerable,
    'c=' + d.configurable,
  );
}

var a = [1, 2, 3];
Object.seal(a);
Object.defineProperty(a, '1', {writable: false});
show('a[1]', a, 1);
// CHECK: a[1] 2 w=false e=true c=false
show('a[0]', a, 0);
// CHECK-NEXT: a[0] 1 w=true e=true c=false
a[1] = 20;
a[0] = 10;
print('a', a, a.length);
// CHECK-NEXT: a 10,2,3 3
print('isSealed', Object.isSealed(a), 'isFrozen', Object.isFrozen(a));
// CHECK-NEXT: isSealed true isFrozen false
print('delete', Reflect.deleteProperty(a, '1'), 1 in a, a[1]);
// CHECK-NEXT: delete false true 2
try {
  (function () {
    'use strict';
    delete a[1];
  })();
} catch (e) {
  print('strict delete', e.constructor.name);
}
// CHECK-NEXT: strict delete TypeError

// An element left in indexed storage still cannot be deleted.
var s = [1, 2];
Object.seal(s);
print('delete', Reflect.deleteProperty(s, 0), s[0]);
// CHECK-NEXT: delete false 1

// A new value may come with the redefinition.
var b = [1, 2];
Object.seal(b);
Object.defineProperty(b, 0, {value: 5, writable: false});
show('b[0]', b, 0);
// CHECK-NEXT: b[0] 5 w=false e=true c=false

// Redefining every element and length one by one freezes the array.
var c = [];
c[250] = c;
Object.seal(c);
Object.defineProperty(c, 250, {writable: false});
Object.defineProperty(c, 'length', {writable: false});
print('isFrozen', Object.isFrozen(c));
// CHECK-NEXT: isFrozen true

// The same for an arguments object.
var args = (function () {
  return arguments;
})(1, 2);
Object.seal(args);
Object.defineProperty(args, 0, {writable: false});
show('args[0]', args, 0);
// CHECK-NEXT: args[0] 1 w=false e=true c=false

// Changes a sealed element still cannot make.
try {
  Object.defineProperty(a, 2, {enumerable: false});
} catch (e) {
  print('enumerable', e.constructor.name);
}
// CHECK-NEXT: enumerable TypeError
try {
  Object.defineProperty(a, 2, {get: function () {}});
} catch (e) {
  print('accessor', e.constructor.name);
}
// CHECK-NEXT: accessor TypeError
