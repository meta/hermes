/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -transform-ts -dump-transformed-ast %s 2>&1) | %FileCheck %s --match-full-lines

abstract class A {
  accessor x = 1;
// CHECK: {{.*}}:[[@LINE-1]]:3: error: accessor properties are not supported with --transform-ts
  static accessor #y;
// CHECK: {{.*}}:[[@LINE-1]]:19: error: accessor properties are not supported with --transform-ts
  // These are only types. The type checker of TypeScript rejects the second one.
  abstract accessor z: number;
  declare accessor w: number;
}
// CHECK: Emitted 2 errors. exiting.
