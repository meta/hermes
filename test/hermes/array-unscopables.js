/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (echo "var mode = 'keys';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=KEYS %s
// RUN: (echo "var mode = 'with';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=WITH %s
// RUN: (echo "var mode = 'forin';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=FORIN %s
// RUN: (echo "var mode = 'spread';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=SPREAD %s
// RUN: (echo "var mode = 'json';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=JSON %s
// RUN: (echo "var mode = 'replacer';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=JSON %s
// RUN: (echo "var mode = 'inherit';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=INHERIT %s
// RUN: (echo "var mode = 'define';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=DEFINE %s
// RUN: (echo "var mode = 'put';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=PUT %s
// RUN: (echo "var mode = 'delete';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=DELETE %s
// RUN: (echo "var mode = 'freeze';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=FREEZE %s
// RUN: (echo "var mode = 'proto';"; cat %s) | %hermes - | %FileCheck --match-full-lines --check-prefix=PROTO %s

// Array.prototype[Symbol.unscopables] is a lazy object, whose properties are
// created on the first access. Each mode makes a different kind of first
// access, so it needs its own runtime.

var u = Array.prototype[Symbol.unscopables];
function count() {
  return Object.keys(u).length;
}

({
  keys() {
    print(Object.keys(u).join());
    print(Object.getPrototypeOf(u), u.at, u.push);
    var d = Object.getOwnPropertyDescriptor(Array.prototype, Symbol.unscopables);
    print(d.writable, d.enumerable, d.configurable);
  },
  with() {
    var values = 'outer';
    with ([1, 2]) print(values, length, typeof push);
    print(count());
  },
  forin() {
    var n = 0;
    for (var k in u) n += u[k] === true;
    print(n);
  },
  spread() {
    print(Object.keys({...u}).length);
  },
  json() {
    print(JSON.stringify({toJSON: () => u}));
  },
  replacer() {
    print(JSON.stringify(0, (key, value) => (key === '' ? u : value)));
  },
  inherit() {
    var o = Object.create(u);
    print(o.values, 'keys' in o, o.push, count());
  },
  define() {
    Object.defineProperty(u, 'at', {enumerable: false});
    print(u.at, count());
  },
  put() {
    u.at = 1;
    u.other = 2;
    print(u.at, count());
  },
  delete() {
    print(delete u.at, u.at, count());
  },
  freeze() {
    Object.freeze(u);
    u.at = 1;
    print(u.at, Object.isFrozen(u), count());
  },
  proto() {
    Object.setPrototypeOf(u, {push: true});
    print(u.push, u.at, count());
  },
})[mode]();

// KEYS: at,copyWithin,entries,fill,find,findIndex,findLast,findLastIndex,flat,flatMap,includes,keys,toReversed,toSorted,toSpliced,values
// KEYS-NEXT: null true undefined
// KEYS-NEXT: false false true
// WITH: outer 2 function
// WITH-NEXT: 16
// FORIN: 16
// SPREAD: 16
// JSON: {"at":true,{{.*}},"values":true}
// INHERIT: true true undefined 16
// DEFINE: true 15
// PUT: 1 17
// DELETE: true undefined 15
// FREEZE: true true 16
// PROTO: true true 16
