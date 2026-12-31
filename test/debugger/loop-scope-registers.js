/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --Xes6-block-scoping %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// The debugger needs the scope around a loop also if the program doesn't use it
// any more. In functions with more than 250 instructions, the register
// allocator must not reuse its register in the loop.

var g = 0;

function forIn(p) {
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  debugger;
  for (const i in {a: 1}) {
    for (let j = 0; j < 2; j++) {
      (() => j)();
    }
  }
  g = 2;
}

function withObject(p) {
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  g = g + p + p + p + p + p + p + p + p + p + p + p + p + p;
  debugger;
  with ({b: 5}) {
    for (let i = 0; i < 2; i++) {
      (() => i)();
    }
  }
  g = 2;
}

forIn(1);
withObject(2);

// CHECK: Break on 'debugger' statement in forIn: {{.*}}:29:3
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:30:3
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:31:5
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:31:16
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:32:8
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to anonymous: {{.*}}:32:14
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:31:29
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:31:28
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:32:8
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to anonymous: {{.*}}:32:14
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:31:29
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:31:28
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:30:3
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:30:3
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to forIn: {{.*}}:35:5
// CHECK-NEXT: 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in withObject: {{.*}}:49:3
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:50:9
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:51:5
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:51:16
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:52:8
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to anonymous: {{.*}}:52:14
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:51:29
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:51:28
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:52:8
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to anonymous: {{.*}}:52:14
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:51:29
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:51:28
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to withObject: {{.*}}:55:5
// CHECK-NEXT: 2
