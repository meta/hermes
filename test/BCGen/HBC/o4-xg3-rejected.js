/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Verify full debug info (-Xg3) is rejected under default -O, explicit -O, and
// -O4 even when HERMES_ENABLE_DIRECT_BCGEN is OFF.
// RUN: (! %hermes -Xg3 %s > %t.def.err 2>&1) && %FileCheck %s < %t.def.err
// RUN: (! %hermes -O -Xg3 %s > %t.o.err 2>&1) && %FileCheck %s < %t.o.err
// RUN: (! %hermes -O4 -Xg3 %s > %t.o4.err 2>&1) && %FileCheck %s < %t.o4.err

print(1);
// CHECK: Error! Full debug info is not compatible with full optimization
