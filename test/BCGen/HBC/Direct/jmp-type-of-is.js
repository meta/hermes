/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -target=HBC -dump-bytecode %S/../jmp-type-of-is.js | %FileCheck %s
// RUN: %hermes -Od %S/../jmp-type-of-is.js | %FileCheck --match-full-lines %S/../jmp-type-of-is.js

// The target of a backward jump is known when the jump is emitted, so it can
// have an 8-bit offset. A forward jump is patched later and has a 32-bit one.

// CHECK-LABEL: Function<nearBackward>(
// CHECK: JmpTypeOfIs {{.*}}L1,
// CHECK-LABEL: Function<farBackward>(
// CHECK: JmpTypeOfIsLong {{.*}}L1,
// CHECK-LABEL: Function<nearForward>(
// CHECK: JmpTypeOfIsLong {{.*}}L1,
// CHECK-LABEL: Function<farForward>(
// CHECK: JmpTypeOfIsLong {{.*}}L1,
