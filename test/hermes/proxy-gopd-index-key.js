/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// The getOwnPropertyDescriptor trap receives property keys: index keys and
// other primitives as strings, an object key converted exactly once.

var keys = [];
function logging(target) {
  return new Proxy(target, {
    getOwnPropertyDescriptor: function (t, k) {
      keys.push(typeof k + ' ' + String(k));
      return Reflect.getOwnPropertyDescriptor(t, k);
    },
  });
}

keys = [];
for (var k in logging([10, 20])) {
}
print(keys.join(', '));
// CHECK: string 0, string 1, string length

keys = [];
Object.keys(
  new Proxy(logging([10]), {
    ownKeys: function (t) {
      return Reflect.ownKeys(t);
    },
  }),
);
print(keys.join(', '));
// CHECK-NEXT: string 0, string length, string 0, string length

keys = [];
var p = logging({});
[true, null, undefined, 1n, -0, 1.5].forEach(function (key) {
  Object.getOwnPropertyDescriptor(p, key);
});
print(keys.join(', '));
// CHECK-NEXT: string true, string null, string undefined, string 1, string 0, string 1.5

var calls = 0;
var objKey = {
  toString: function () {
    return ++calls === 1 ? 'a' : 'b';
  },
};
var hiding = new Proxy(Object.defineProperty({}, 'a', {value: 1}), {
  getOwnPropertyDescriptor: function (t, k) {
    print('trap', k);
    return undefined;
  },
});
try {
  Object.getOwnPropertyDescriptor(hiding, objKey);
  print('no error');
} catch (e) {
  print(e.constructor.name, 'calls', calls);
}
// CHECK-NEXT: trap a
// CHECK-NEXT: TypeError calls 1
