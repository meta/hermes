/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s

// In strict mode, super.x = v throws TypeError when the assignment fails on
// the receiver; in sloppy mode it fails silently.

function test(name, f) {
  try {
    f();
    print(name + ': ok');
  } catch (e) {
    print(name + ': ' + e.constructor.name);
  }
}

var strict = {
  __proto__: {},
  named() {
    'use strict';
    super.x = 1;
  },
  computed(k) {
    'use strict';
    super[k] = 1;
  },
};
var sloppy = {
  __proto__: {},
  named() {
    super.x = 1;
  },
  computed(k) {
    super[k] = 1;
  },
};

function accessorReceiver() {
  return Object.defineProperty({}, 'x', {get() {}, configurable: true});
}
function readOnlyReceiver() {
  return Object.defineProperty({}, 'x', {value: 0, configurable: true});
}

test('strict named accessor', () => strict.named.call(accessorReceiver()));
// CHECK: strict named accessor: TypeError
test('strict named read-only', () => strict.named.call(readOnlyReceiver()));
// CHECK-NEXT: strict named read-only: TypeError
test('strict named primitive', () => strict.named.call(1));
// CHECK-NEXT: strict named primitive: TypeError
test('strict computed accessor', () =>
  strict.computed.call(accessorReceiver(), 'x'));
// CHECK-NEXT: strict computed accessor: TypeError
test('strict computed read-only', () =>
  strict.computed.call(readOnlyReceiver(), 'x'));
// CHECK-NEXT: strict computed read-only: TypeError
test('strict computed primitive', () => strict.computed.call(1, 'x'));
// CHECK-NEXT: strict computed primitive: TypeError

test('sloppy named accessor', () => sloppy.named.call(accessorReceiver()));
// CHECK-NEXT: sloppy named accessor: ok
test('sloppy named read-only', () => sloppy.named.call(readOnlyReceiver()));
// CHECK-NEXT: sloppy named read-only: ok
test('sloppy computed primitive', () => sloppy.computed.call(1, 'x'));
// CHECK-NEXT: sloppy computed primitive: ok

// A successful store still creates the property on the receiver.
var r = {};
strict.named.call(r);
strict.computed.call(r, 'y');
print(r.x, r.y);
// CHECK-NEXT: 1 1

// Reflect.set reports failure without throwing.
print(Reflect.set({}, 'x', 1, accessorReceiver()));
// CHECK-NEXT: false

// A Proxy without a set trap is its own receiver: if it reports an accessor
// for the key, the store fails without calling defineProperty.
var defines = 0;
var p = new Proxy(
  {},
  {
    getOwnPropertyDescriptor() {
      return {get() {}, configurable: true};
    },
    defineProperty() {
      ++defines;
      return true;
    },
  },
);
var key = 'x';
test('strict proxy dot', function () {
  'use strict';
  p.x = 1;
});
// CHECK-NEXT: strict proxy dot: TypeError
test('strict proxy computed', function () {
  'use strict';
  p[key] = 1;
});
// CHECK-NEXT: strict proxy computed: TypeError
test('sloppy proxy dot', function () {
  p.x = 1;
});
// CHECK-NEXT: sloppy proxy dot: ok
print('defines:', defines);
// CHECK-NEXT: defines: 0
