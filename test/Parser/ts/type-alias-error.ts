/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

type A = B C;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}type-alias-error.ts:10:12: error: ';' expected
// CHECK-NEXT:type A = B C;
// CHECK-NEXT:           ^
// CHECK-NEXT:Emitted 1 errors. exiting.
