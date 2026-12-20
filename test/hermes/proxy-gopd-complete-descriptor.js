/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Fields a getOwnPropertyDescriptor trap result omits take their defaults
// before the result is validated against the target.

function check(name, target, result) {
  var p = new Proxy(target, {
    getOwnPropertyDescriptor: function () {
      return result;
    },
  });
  try {
    print(name, JSON.stringify(Object.getOwnPropertyDescriptor(p, 'x')));
  } catch (e) {
    print(name, e.constructor.name);
  }
}

function target(desc) {
  var o = {};
  Object.defineProperty(o, 'x', desc);
  return o;
}

check(
  'omitted writable',
  target({value: 1, writable: true, enumerable: false, configurable: false}),
  {value: 1, configurable: false},
);
// CHECK: omitted writable TypeError

check(
  'omitted enumerable',
  target({value: 1, writable: true, enumerable: true, configurable: false}),
  {value: 1, writable: true, configurable: false},
);
// CHECK-NEXT: omitted enumerable TypeError

check(
  'omitted value',
  target({value: 1, writable: false, enumerable: false, configurable: false}),
  {writable: false, configurable: false},
);
// CHECK-NEXT: omitted value TypeError

check(
  'generic for accessor',
  target({get: function () {}, enumerable: false, configurable: false}),
  {configurable: false},
);
// CHECK-NEXT: generic for accessor TypeError

check(
  'complete',
  target({value: 1, writable: true, enumerable: true, configurable: false}),
  {value: 1, writable: true, enumerable: true, configurable: false},
);
// CHECK-NEXT: complete {"value":1,"writable":true,"enumerable":true,"configurable":false}

check(
  'defaults match',
  target({value: undefined, writable: false, enumerable: false, configurable: false}),
  {configurable: false},
);
// CHECK-NEXT: defaults match {"writable":false,"enumerable":false,"configurable":false}

function g() {}
function s(v) {}

check(
  'omitted getter',
  target({get: g, set: s, configurable: false}),
  {set: s, configurable: false},
);
// CHECK-NEXT: omitted getter TypeError

check(
  'omitted setter',
  target({get: g, set: s, configurable: false}),
  {get: g, configurable: false},
);
// CHECK-NEXT: omitted setter TypeError

check(
  'undefined setter',
  target({get: g, set: s, configurable: false}),
  {get: g, set: undefined, configurable: false},
);
// CHECK-NEXT: undefined setter TypeError

check(
  'accessor defaults match',
  target({get: g, configurable: false}),
  {get: g, configurable: false},
);
// CHECK-NEXT: accessor defaults match {"enumerable":false,"configurable":false}

var lyingDefine = new Proxy(target({get: g, set: s, configurable: false}), {
  defineProperty: function () {
    return true;
  },
});
try {
  Object.defineProperty(lyingDefine, 'x', {set: undefined});
  print('defineProperty no error');
} catch (e) {
  print('defineProperty', e.constructor.name);
}
// CHECK-NEXT: defineProperty TypeError

var frozenView = new Proxy(
  Object.preventExtensions(
    target({value: 1, writable: true, enumerable: true, configurable: false}),
  ),
  {
    getOwnPropertyDescriptor: function () {
      return {value: 1, enumerable: true, configurable: false};
    },
  },
);
try {
  print('isFrozen', Object.isFrozen(frozenView));
} catch (e) {
  print('isFrozen', e.constructor.name);
}
// CHECK-NEXT: isFrozen TypeError
