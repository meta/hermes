/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -time-limit=2000 -Xjit=force -Xjit-crash-on-error %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermes -O0 -time-limit=2000 -Xjit=force -Xjit-crash-on-error %s 2>&1) | %FileCheck --match-full-lines %s
// REQUIRES: jit

// A time limit stops a recursion without loops: the AsyncBreakCheck at the
// function's entry raises the error. The recursion is at most 100 calls deep,
// but takes 2^100 calls to finish.

function rec(n) {
  return n === 0 ? 1 : rec(n - 1) + rec(n - 1);
}

print("start");
print(rec(100));

// CHECK: start
// CHECK-NEXT: Uncaught TimeoutError: Javascript execution has timed out.
// CHECK-NEXT:     at rec ({{.+}})
// CHECK-NEXT:     at rec ({{.+}})
// CHECK-NOT: {{^[0-9.e+]+$}}
