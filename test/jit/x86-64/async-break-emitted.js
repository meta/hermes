/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -emit-async-break-check -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck %s
// REQUIRES: jit
// A debugger build leaves functions with AsyncBreakCheck to the interpreter.
// UNSUPPORTED: debugger

// The code for AsyncBreakCheck. The fast path is a compare and a branch that
// is not taken. No register is saved or loaded again because of it, so the
// loop goes on with the loop variable and the limit it already has.
// The arm64 counterpart is test/jit/async-break-emitted-arm64.js.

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
// CHECK-NEXT: cmp dword ptr [r15+{{[0-9]+}}], 0
// CHECK-NEXT: jne SLOW_[[ENTRY:[0-9]+]]
// The check in the loop, between the addition and the jump that closes the loop.
// Nothing is saved for it.
// CHECK: vaddsd {{.*}}
// CHECK-NEXT: // AsyncBreakCheck
// CHECK-NEXT: cmp dword ptr [r15+{{[0-9]+}}], 0
// CHECK-NEXT: jne SLOW_[[LOOP:[0-9]+]]
// CHECK-NEXT: // j__less

// The slow paths, which save the IP and don't return.
// CHECK: // Slow path: AsyncBreakCheck
// CHECK-NEXT: SLOW_[[ENTRY]]:
// CHECK-NEXT: mov rdi, r15
// CHECK-NEXT: mov r11, {{.*}}
// CHECK-NEXT: mov qword ptr [r15+{{[0-9]+}}], r11
// CHECK-NEXT: // call _jit_async_break
// CHECK: // Slow path: AsyncBreakCheck
// CHECK-NEXT: SLOW_[[LOOP]]:
// CHECK: // call _jit_async_break
