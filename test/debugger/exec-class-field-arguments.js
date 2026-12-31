/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb -Od %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --lazy -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// `arguments` isn't allowed in class fields and static blocks, also not in code
// that is evaluated there by the debugger.
function stop() {
  debugger;
}
class C {
  f = () => {
    debugger;
  };
  static g = function() {
    debugger;
  };
  static {
    debugger;
  }
  h = stop();
  static i = stop();
}
new C().f();
C.g();
// CHECK: Break on 'debugger' statement in <C:static_block_0>: {{.*}}
// CHECK-NEXT: Exception: SyntaxError: {{.*}}invalid use of 'arguments' as an identifier
// CHECK: Exception: SyntaxError: {{.*}}invalid use of 'arguments' as an identifier
// CHECK: 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in stop: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: Exception: SyntaxError: {{.*}}invalid use of 'arguments'
// CHECK: Exception: SyntaxError: {{.*}}invalid use of 'arguments'
// CHECK: 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in stop: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: Exception: SyntaxError: {{.*}}invalid use of 'arguments'
// CHECK: Exception: SyntaxError: {{.*}}invalid use of 'arguments'
// CHECK: 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in f: {{.*}}
// CHECK-NEXT: Selected frame 0
// CHECK-NEXT: Exception: SyntaxError: {{.*}}invalid use of 'arguments'
// CHECK: Exception: SyntaxError: {{.*}}invalid use of 'arguments'
// CHECK: 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in g: {{.*}}
// CHECK-NEXT: Selected frame 0
// CHECK-NEXT: object
// CHECK-NEXT: { }
// CHECK-NEXT: 2
// CHECK-NEXT: Continuing execution
