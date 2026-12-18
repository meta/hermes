/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Object destructuring of undefined or null throws TypeError before it
// evaluates any computed key or assignment target.

var log = [];
function key() {
  log.push('key');
  return 'k';
}
function obj() {
  log.push('target');
  return {};
}

function test(name, f) {
  log = [];
  try {
    f();
    print(name + ': no throw', log.join(','));
  } catch (e) {
    print(name + ': ' + e.constructor.name, log.join(','));
  }
}

test('declaration, computed key', () => {
  var {[key()]: a} = null;
});
// CHECK: declaration, computed key: TypeError
test('assignment, computed key', () => {
  var a;
  ({[key()]: a} = undefined);
});
// CHECK-NEXT: assignment, computed key: TypeError
test('assignment, member target', () => {
  ({x: obj().p} = null);
});
// CHECK-NEXT: assignment, member target: TypeError
test('assignment, member target with default', () => {
  ({x: obj().p = 1} = null);
});
// CHECK-NEXT: assignment, member target with default: TypeError
test('parameter, computed key', () => {
  (function ({[key()]: a}) {})(null);
});
// CHECK-NEXT: parameter, computed key: TypeError

// With a real object, the key, the target and the property load still
// happen in order.
var target = {};
function targetObj() {
  log.push('target');
  return target;
}
test('object', () => {
  var source = {
    get k() {
      log.push('get');
      return 1;
    },
  };
  ({[key()]: targetObj().p} = source);
  log.push(String(target.p));
});
// CHECK-NEXT: object: no throw key,target,get,1
