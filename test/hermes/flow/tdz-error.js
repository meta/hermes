/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -typed -Xenable-tdz %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %shermes -typed -Xenable-tdz -exec %s 2>&1) | %FileCheck --match-full-lines --check-prefix=SH %s
// RUN: %hermes -typed -Xenable-tdz=false %s | %FileCheck --match-full-lines --check-prefix=RESULT %s
// RUN: %shermes -typed -Xenable-tdz=false -exec %s | %FileCheck --match-full-lines --check-prefix=RESULT %s
// RUN: %shermes -typed -test262 -exec %s | %FileCheck --match-full-lines --check-prefix=RESULT %s

// Typed mode has no temporal dead zone. In shermes, -test262 enables it, but not
// in typed mode.

const early = (): number => n;
print(early());
let n: number = 1;
// CHECK:-Xenable-tdz does not work with -typed
// SH:error: -Xenable-tdz is incompatible with typed mode
// RESULT:0
