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

// A time limit stops an infinite loop in JIT code, as in the interpreter. The
// trace is the same too: the location in `loop` is the IP of the loop's own
// AsyncBreakCheck, and the callers are JIT code and a native function.
//
// -Xjit-crash-on-error makes the test fail on a compiler error. In a debugger
// build all functions are left to the interpreter.
//
// In a build with handle sanitization, -gc-sanitize-handles=1 makes every
// allocation move the heap, so also those for the error. With the default rate
// such a build prints a random number.
//
// The tests in this directory never end without a time limit. They are not in
// test/jit itself, because utils/jit/jit-dump.sh runs every file there.

function loop() {
  var i = 0;
  while (true) {
    ++i;
  }
}

print("start");
[1].forEach(function callback() {
  loop();
});
print("not reached");

// CHECK: start
// CHECK-NEXT: Uncaught TimeoutError: Javascript execution has timed out.
// CHECK-NEXT:     at loop ({{.+}})
// CHECK-NEXT:     at callback ({{.*}}loop.js:{{[0-9:]+}})
// CHECK-NEXT:     at forEach (native)
// CHECK-NEXT:     at global ({{.*}}loop.js:{{[0-9:]+}})
// CHECK-NOT: not reached
