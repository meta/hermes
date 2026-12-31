/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --Xes6-block-scoping %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// Step onto loops in generators and async functions that create a scope for each
// iteration. The scope is stored in a variable. The debugger must not read it
// before that.

function* generator(param) {
  debugger;
  while (param < 2)
    (() => param++)();
  for (; param < 4;)
    (() => param++)();
  do
    (() => param++)();
  while (param < 6);
}

async function asyncFunction(param) {
  debugger;
  while (param < 2)
    (() => param++)();
  return param;
}

generator(1).next();
asyncFunction(1);

// CHECK: Break on 'debugger' statement in generator: {{.*}}:17:3
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to generator: {{.*}}:18:10
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to generator: {{.*}}:19:6
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to anonymous: {{.*}}:19:12
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to generator: {{.*}}:19:20
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to generator: {{.*}}:20:10
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to generator: {{.*}}:21:6
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to anonymous: {{.*}}:21:12
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to generator: {{.*}}:21:20
// CHECK-NEXT: 3
// CHECK-NEXT: Stepped to generator: {{.*}}:20:10
// CHECK-NEXT: 3
// CHECK-NEXT: Stepped to generator: {{.*}}:21:6
// CHECK-NEXT: 3
// CHECK-NEXT: Stepped to anonymous: {{.*}}:21:12
// CHECK-NEXT: 3
// CHECK-NEXT: Stepped to generator: {{.*}}:21:20
// CHECK-NEXT: 4
// CHECK-NEXT: Stepped to generator: {{.*}}:20:10
// CHECK-NEXT: 4
// CHECK-NEXT: Stepped to generator: {{.*}}:22:3
// CHECK-NEXT: 4
// CHECK-NEXT: Stepped to generator: {{.*}}:23:6
// CHECK-NEXT: 4
// CHECK-NEXT: Stepped to anonymous: {{.*}}:23:12
// CHECK-NEXT: 4
// CHECK-NEXT: Stepped to generator: {{.*}}:23:20
// CHECK-NEXT: 5
// CHECK-NEXT: Stepped to generator: {{.*}}:22:3
// CHECK-NEXT: 5
// CHECK-NEXT: Stepped to generator: {{.*}}:23:6
// CHECK-NEXT: 5
// CHECK-NEXT: Stepped to anonymous: {{.*}}:23:12
// CHECK-NEXT: 5
// CHECK-NEXT: Stepped to generator: {{.*}}:23:20
// CHECK-NEXT: 6
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in ?anon_0_asyncFunction: {{.*}}:28:3
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to ?anon_0_asyncFunction: {{.*}}:29:10
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to ?anon_0_asyncFunction: {{.*}}:30:6
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to anonymous: {{.*}}:30:12
// CHECK-NEXT: 1
// CHECK-NEXT: Stepped to ?anon_0_asyncFunction: {{.*}}:30:20
// CHECK-NEXT: 2
// CHECK-NEXT: Stepped to ?anon_0_asyncFunction: {{.*}}:31:10
// CHECK-NEXT: 2
