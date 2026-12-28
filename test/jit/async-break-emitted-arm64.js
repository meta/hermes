/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -emit-async-break-check -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck %s
// REQUIRES: jit, jit-arch-arm64
// A debugger build leaves functions with AsyncBreakCheck to the interpreter.
// UNSUPPORTED: debugger

// The code for AsyncBreakCheck. The fast path is a load and a branch that is
// not taken. No register is saved or loaded again because of it, so the loop
// goes on with the loop variable and the limit it already has.
// The x86-64 counterpart is test/jit/x86-64/async-break-emitted.js.

function count(n) {
  var i = 0;
  do {
    ++i;
  } while (i < n);
  return i;
}

print(count(10));

// CHECK-LABEL:count:
// The check at the function's entry.
// CHECK: // AsyncBreakCheck
// CHECK-NEXT: ldr w16, [x19, {{[0-9]+}}]
// CHECK-NEXT: cbnz w16, SLOW_[[ENTRY:[0-9]+]]
// The check in the loop, between the addition and the jump that closes the loop.
// Nothing is saved for it.
// CHECK: fadd {{.*}}
// CHECK-NEXT: // AsyncBreakCheck
// CHECK-NEXT: ldr w16, [x19, {{[0-9]+}}]
// CHECK-NEXT: cbnz w16, SLOW_[[LOOP:[0-9]+]]
// CHECK-NEXT: // j__less

// The slow paths, which save the IP and don't return.
// CHECK: // Slow path: AsyncBreakCheck
// CHECK-NEXT: SLOW_[[ENTRY]]:
// CHECK-NEXT: mov x0, x19
// CHECK: str x16, [x19, {{[0-9]+}}]
// CHECK-NEXT: // call _jit_async_break
// CHECK: // Slow path: AsyncBreakCheck
// CHECK-NEXT: SLOW_[[LOOP]]:
// CHECK: // call _jit_async_break
