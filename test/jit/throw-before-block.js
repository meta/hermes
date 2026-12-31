/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xjit=force -Xjit-crash-on-error -Xjit-emit-type-asserts %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=2 %s 2>&1 | %FileCheck --check-prefix=JIT %s
// REQUIRES: jit

// A throw outside of a try drops the temporary registers without storing their
// values, because nothing in the function reads them after it. The code that
// the JIT emits next is reached from elsewhere, and its values are in the frame.
// The JIT took them for not stored, and overwrote them with an unrelated
// register.

function id(x) {
  return x;
}

// The code of a finally block ends with a throw of what it caught.
function changedInFinally(a, b) {
  let v = a + 1, w = b * 2, x = 0.25, y = 3;
  if (v < y) {
  } else {
    try {
    } finally {
      try {
        w = 's';
      } finally {
      }
    }
  }
  return [a, b, v, w, x, y].join();
}
print(changedInFinally(0, 1));
// CHECK: 0,1,1,2,0.25,3
print(changedInFinally(5, 0.5));
// CHECK-NEXT: 5,0.5,6,s,0.25,3

function callInTry(a, b) {
  let v = a + 1, w = b * 2, x = 0.25, y = 3;
  if (w < v) {
  } else {
    try {
      w = id(a);
    } finally {
      w = v;
    }
  }
  return [a, b, v, w, x, y].join();
}
print(callInTry(0, 1));
// CHECK-NEXT: 0,1,1,1,0.25,3
print(callInTry(5, 0.5));
// CHECK-NEXT: 5,0.5,6,1,0.25,3

// The value is used in a catch handler.
function catchInFinally(a, o) {
  let v = a + 1;
  try {
  } finally {
    try {
      v = o.p.q;
    } catch (e) {
      v = v + 0.5;
    }
  }
  return v;
}
print(catchInFinally(3, {}), catchInFinally(3, {p: {q: 7}}));
// CHECK-NEXT: 4.5 7

function throwInLoop(a, b, o) {
  let v = a + 1;
  for (let i = 0; i < 3; ++i) {
    if (b > 5) throw v | 0;
  }
  try {
    v = v + o.p;
  } finally {
    v = o.q.z;
  }
  return v;
}
print(throwInLoop(1, 2, {p: 1, q: {z: 's'}}));
// CHECK-NEXT: s
try {
  throwInLoop(1, 6);
} catch (e) {
  print('threw', e);
}
// CHECK-NEXT: threw 2

// With -Od, the code after a throw is there too. It has no other way in, but must
// not make the JIT fail.
function deadCode(a) {
  let x = a + 1;
  throw x;
  return x + 2;
}
try {
  deadCode(1);
} catch (e) {
  print('threw', e);
}
// CHECK-NEXT: threw 2

// Check that all of this ran in the JIT.
// JIT-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'changedInFinally'
// JIT-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'callInTry'
// JIT-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'catchInFinally'
// JIT-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'throwInLoop'
// JIT-DAG: JIT successfully compiled FunctionID {{[0-9]+}}, 'deadCode'
