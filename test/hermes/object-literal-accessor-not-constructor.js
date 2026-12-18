/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s

// Object literal getters and setters are methods: they are not constructors
// and have no prototype property.

function tryNew(name, f) {
  try {
    new f();
    print(name + ': constructed');
  } catch (e) {
    print(name + ': ' + e.constructor.name);
  }
}

var k = 'computed';
var obj = {
  get a() {
    return arguments.length + (this === obj ? 10 : 0);
  },
  set a(v) {},
  get [k]() {
    return super.inherited;
  },
  __proto__: {inherited: 'from proto'},
};

var a = Object.getOwnPropertyDescriptor(obj, 'a');
var c = Object.getOwnPropertyDescriptor(obj, k);
tryNew('getter', a.get);
// CHECK: getter: TypeError
tryNew('setter', a.set);
// CHECK-NEXT: setter: TypeError
tryNew('computed getter', c.get);
// CHECK-NEXT: computed getter: TypeError
print(a.get.hasOwnProperty('prototype'), c.get.hasOwnProperty('prototype'));
// CHECK-NEXT: false false

// They still behave as before when called.
print(obj.a, obj[k], a.get.name, c.get.name);
// CHECK-NEXT: 10 from proto get a get computed
