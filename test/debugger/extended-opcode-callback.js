/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// DelByVal, which has a two-byte opcode, calls a function that stops in the
// debugger. Step out of the function, first without a breakpoint on DelByVal and
// then with one that is set while DelByVal is executing.

print('extended opcode callback');
// CHECK-LABEL: extended opcode callback

var proxy = new Proxy({}, {
  deleteProperty(target, key) {
    debugger;
    return true;
  },
});

function del(key) {
  var res = delete proxy[key];
  print('deleted', key, res);
}

del('a');
del('b');
del('c');
// CHECK-NEXT: Break on 'debugger' statement in deleteProperty: {{.*}}:20:5
// CHECK-NEXT: Stepped to del: {{.*}}:26:11
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: deleted a true
// CHECK-NEXT: Break on 'debugger' statement in deleteProperty: {{.*}}:20:5
// CHECK-NEXT: Set breakpoint 1 at {{.*}}:26:13
// CHECK-NEXT: Stepped to del: {{.*}}:26:11
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: deleted b true
// CHECK-NEXT: Break on breakpoint 1 in del: {{.*}}:26:13
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in deleteProperty: {{.*}}:20:5
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: deleted c true
