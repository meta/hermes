/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Object.prototype.toLocaleString and Array.prototype.toLocaleString use
// Invoke, which passes a primitive this value to the getter and the method
// without boxing it.

'use strict';

print('toLocaleString this');
// CHECK-LABEL: toLocaleString this

Object.defineProperty(Number.prototype, 'toString', {
  get: function () {
    print('getter', typeof this);
    return function () {
      return typeof this;
    };
  },
  configurable: true,
});
print(Object.prototype.toLocaleString.call(5));
// CHECK-NEXT: getter number
// CHECK-NEXT: number

Object.defineProperty(Number.prototype, 'toLocaleString', {
  get: function () {
    print('getter', typeof this);
    return function () {
      return typeof this;
    };
  },
  configurable: true,
});
print([5, null, undefined, 6].toLocaleString());
// CHECK-NEXT: getter number
// CHECK-NEXT: getter number
// CHECK-NEXT: number,,,number

// Objects are still passed as themselves.
var obj = {
  toString() {
    return this === obj;
  },
  toLocaleString() {
    return this === obj;
  },
};
print(obj.toLocaleString(), [obj].toLocaleString());
// CHECK-NEXT: true true

try {
  Object.prototype.toLocaleString.call(undefined);
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
