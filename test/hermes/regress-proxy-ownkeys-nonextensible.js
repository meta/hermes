/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Verify Proxy ownKeys validation on non-extensible targets with both
// non-configurable and configurable String and Symbol properties.
var symNonConf = Symbol('nonconf');
var symConf = Symbol('conf');
var target = {};
Object.defineProperty(target, 'a', {value: 1, configurable: false});
Object.defineProperty(target, 'b', {value: 2, configurable: true});
Object.defineProperty(target, symNonConf, {value: 3, configurable: false});
Object.defineProperty(target, symConf, {value: 4, configurable: true});
Object.preventExtensions(target);

var p1 = new Proxy(target, {
  ownKeys() {
    return ['b', symConf, 'a', symNonConf];
  },
});
print(Reflect.ownKeys(p1).length);
//CHECK: 4

var pMissingNonConf = new Proxy(target, {
  ownKeys() {
    return ['b', symConf, 'a'];
  },
});
try {
  Reflect.ownKeys(pMissingNonConf);
  print('UNREACHABLE');
} catch (e) {
  print(e.name);
}
//CHECK-NEXT: TypeError

var pMissingConf = new Proxy(target, {
  ownKeys() {
    return ['a', symNonConf, symConf];
  },
});
try {
  Reflect.ownKeys(pMissingConf);
  print('UNREACHABLE');
} catch (e) {
  print(e.name);
}
//CHECK-NEXT: TypeError
