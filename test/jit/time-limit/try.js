/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -Xjit=off -gc-sanitize-handles=1 -time-limit=2000 %s > %t.int 2>&1)
// RUN: (! %hermes -gc-sanitize-handles=1 -time-limit=2000 -Xjit=force -Xjit-crash-on-error %s > %t.jit 2>&1) && diff %t.int %t.jit
// RUN: %FileCheck --match-full-lines %s < %t.jit
// RUN: (! %hermes -O0 -gc-sanitize-handles=1 -time-limit=2000 -Xjit=force -Xjit-crash-on-error %s 2>&1) | %FileCheck --match-full-lines %s
// REQUIRES: jit

// JavaScript can't catch the timeout error, as in the interpreter. It skips
// the handlers of the function that times out and of its callers.
//
// See loop.js for -gc-sanitize-handles=1.

function loop() {
  try {
    try {
      while (true) {}
    } catch (e) {
      print("caught in loop", e);
    }
  } finally {
    print("finally in loop");
  }
}

function caller() {
  try {
    loop();
  } catch (e) {
    print("caught in caller", e);
  } finally {
    print("finally in caller");
  }
}

print("start");
try {
  caller();
} catch (e) {
  print("caught in global", e);
}
print("not reached");

// CHECK: start
// CHECK-NEXT: Uncaught TimeoutError: Javascript execution has timed out.
// CHECK-NEXT:     at loop ({{.*}}try.js:{{[0-9:]+}})
// CHECK-NOT: {{caught|finally|not reached}}{{.*}}
