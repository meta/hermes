/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Verify routed `continue` through try/finally -> L_transferDispatch lands on a
// destination-side trampoline emitting exactly ONE AsyncBreakCheck before
// jumping back to the loop header (interruptible infinite loop).
//
// RUN: %hermes -Od -emit-async-break-check -dump-bytecode %s | %FileCheck %s

function* infiniteRoutedContinue() {
  while (true) {
    try {
      continue;
    } finally {
    }
  }
}

// CHECK-LABEL: Function<{{.*}}infiniteRoutedContinue{{.*}}>(3 params
// After the try/finally cleanup dispatch (`Sub` computing `tid = finKind - 3`),
// the routed continue trampoline emits AsyncBreakCheck once before Jmp back to
// the while header, and L_transferDispatch switches to that trampoline.
// CHECK: Sub
// CHECK: JmpLong L{{[0-9]+}}
// CHECK: JmpLong [[SKIP:L[0-9]+]]
// CHECK-NEXT: [[TRAMP:L[0-9]+]]:
// CHECK-NEXT: AsyncBreakCheck
// CHECK-NEXT: Jmp L{{[0-9]+}}
// CHECK-NEXT: [[SKIP]]:
// CHECK: UIntSwitchImm
// CHECK: 0 : [[TRAMP]]
