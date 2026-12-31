/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// Break on DelByVal, which has a two-byte opcode, and step over it. A
// breakpoint replaces only its first byte. The second time, DelByVal throws.

print('extended opcode');
// CHECK-LABEL: extended opcode

function del(obj, key) {
  'use strict';
  try {
    delete obj[key];
    print('deleted');
  } catch (e) {
    print('caught', e.name);
  }
}

debugger;
del({a: 1}, 'a');
del(Object.freeze({a: 1}), 'a');
// CHECK-NEXT: Break on 'debugger' statement in global: {{.*}}:27:1
// CHECK-NEXT: Set breakpoint 1 at {{.*}}:20:5
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint 1 in del: {{.*}}:20:5
// CHECK-NEXT: Stepped to del: {{.*}}:21:5
// CHECK-NEXT: deleted
// CHECK-NEXT: Stepped to del: {{.*}}:25:1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on breakpoint 1 in del: {{.*}}:20:5
// CHECK-NEXT: caught TypeError
