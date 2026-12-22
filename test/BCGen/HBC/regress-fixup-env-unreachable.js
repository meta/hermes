/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xg3 -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -Xg3 -Xes6-block-scoping %s | %FileCheck --match-full-lines %s

// Regression test: deleting unreachable basic blocks that contain a
// CreateScopeInst must not leave a dangling pointer in Function::environments_
// for FixupEnvIDVisitor::run under full debug info (-Xg3).

var arr = [];
function* g() {
  try {
    return;
  } finally {
    for (let i = 0; i < 2; ++i) {
      arr.push(() => i);
    }
  }
}
g().next();
print(arr.map(f => f()).join(','));
// CHECK: 0,1

var arr2 = [];
function f() {
  try {
    return;
  } finally {
    for (let i = 0; i < 2; ++i) {
      arr2.push(() => i);
    }
  }
}
f();
print(arr2.map(fn => fn()).join(','));
// CHECK-NEXT: 0,1

var arr3 = [];
(0, eval)(`
  function* ge() {
    try {
      return;
    } finally {
      for (let i = 0; i < 2; ++i) {
        arr3.push(() => i);
      }
    }
  }
  ge().next();
`);
print(arr3.map(fn => fn()).join(','));
// CHECK-NEXT: 0,1

var arr4 = [];
var nf = new Function('arr4', `
  try {
    return;
  } finally {
    for (let i = 0; i < 2; ++i) {
      arr4.push(() => i);
    }
  }
`);
nf(arr4);
print(arr4.map(fn => fn()).join(','));
// CHECK-NEXT: 0,1
