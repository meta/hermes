/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// Without the `?`, this would be a constraint, which can be on a new line.
type A = infer U
  extends B ? C : D;
// CHECK: {{.*}}infer-type-error.ts:12:3: error: 'extends' of a conditional type on a new line
// CHECK-NEXT:   extends B ? C : D;
// CHECK-NEXT:   ^~~~~~~
// CHECK-NEXT: Emitted 1 errors. exiting.
