/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Object.seal, Object.freeze, Object.isSealed and Object.isFrozen on a Proxy
// go through its traps and act on the target.

function logged(target) {
  var log = [];
  var handler = {};
  for (var name of [
    'preventExtensions',
    'isExtensible',
    'ownKeys',
    'getOwnPropertyDescriptor',
    'defineProperty',
  ]) {
    (function (name) {
      handler[name] = function (t, k, d) {
        var entry = name;
        if (typeof k === 'string') entry += ' ' + k;
        if (d) entry += ' ' + JSON.stringify(d);
        log.push(entry);
        return Reflect[name].apply(null, arguments);
      };
    })(name);
  }
  return {proxy: new Proxy(target, handler), log: log};
}

function desc(o, k) {
  var d = Object.getOwnPropertyDescriptor(o, k);
  return (d.writable ? 'w' : '-') + (d.configurable ? 'c' : '-');
}

var t1 = {a: 1, 0: 2};
var p1 = logged(t1);
Object.freeze(p1.proxy);
print(p1.log.join('\n'));
// CHECK: preventExtensions
// CHECK-NEXT: ownKeys
// CHECK-NEXT: getOwnPropertyDescriptor 0
// CHECK-NEXT: defineProperty 0 {"writable":false,"configurable":false}
// CHECK-NEXT: getOwnPropertyDescriptor a
// CHECK-NEXT: defineProperty a {"writable":false,"configurable":false}
print(Object.isFrozen(t1), desc(t1, 'a'), desc(t1, 0));
// CHECK-NEXT: true -- --

var t2 = {a: 1};
Object.defineProperty(t2, 'g', {get() {}, configurable: true});
var p2 = logged(t2);
Object.seal(p2.proxy);
print(p2.log.join('\n'));
// CHECK-NEXT: preventExtensions
// CHECK-NEXT: ownKeys
// CHECK-NEXT: defineProperty a {"configurable":false}
// CHECK-NEXT: defineProperty g {"configurable":false}
print(Object.isSealed(t2), Object.isFrozen(t2), desc(t2, 'a'));
// CHECK-NEXT: true false w-

// isSealed and isFrozen read the target through the traps.
p2.log.length = 0;
print(Object.isSealed(p2.proxy), Object.isFrozen(p2.proxy));
// CHECK-NEXT: true false
print(p2.log.join('\n'));
// CHECK-NEXT: isExtensible
// CHECK-NEXT: ownKeys
// CHECK-NEXT: getOwnPropertyDescriptor a
// CHECK-NEXT: getOwnPropertyDescriptor g
// CHECK-NEXT: isExtensible
// CHECK-NEXT: ownKeys
// CHECK-NEXT: getOwnPropertyDescriptor a

// Freezing an accessor only makes it non-configurable.
Object.freeze(p2.proxy);
print(Object.isFrozen(p2.proxy), Object.isFrozen(t2));
// CHECK-NEXT: true true

// Without an ownKeys trap, the target's index and symbol keys reach the other
// traps as property keys.
var sym = Symbol('s');
var t5 = {0: 1, [sym]: 2};
var types = [];
Object.freeze(
  new Proxy(t5, {
    defineProperty(t, k, d) {
      types.push(typeof k);
      return Reflect.defineProperty(t, k, d);
    },
  }),
);
print(types.join(','), Object.isFrozen(t5));
// CHECK-NEXT: string,symbol true

// A proxy over an already frozen target is frozen, and an untouched proxy
// over an extensible target is not.
print(Object.isFrozen(new Proxy(Object.freeze({x: 1}), {})));
// CHECK-NEXT: true
print(Object.isSealed(new Proxy({x: 1}, {})));
// CHECK-NEXT: false

// A defineProperty trap that claims success without making the target
// property non-configurable violates the proxy invariants, and the proxy is
// not frozen afterwards.
var t3 = {x: 1};
var p3 = new Proxy(t3, {
  defineProperty() {
    return true;
  },
});
try {
  Object.freeze(p3);
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
print(Object.isFrozen(p3), Object.isExtensible(t3), desc(t3, 'x'));
// CHECK-NEXT: false false wc

// A trap that reports failure makes the operation throw.
try {
  Object.seal(
    new Proxy(
      {x: 1},
      {
        defineProperty() {
          return false;
        },
      },
    ),
  );
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

// Exceptions from traps propagate out of isSealed and isFrozen.
var thrower = new Proxy(
  {},
  {
    isExtensible() {
      throw new Error('boom');
    },
  },
);
try {
  Object.isFrozen(thrower);
} catch (e) {
  print(e.message);
}
// CHECK-NEXT: boom
