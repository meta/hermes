/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// A type in parentheses is no parameter, because it has no name.
let a: ((b)) => c;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}parenthesized-type-error.ts:11:14: error: ';' expected
// CHECK-NEXT:let a: ((b)) => c;
// CHECK-NEXT:             ^
// CHECK-NEXT:Emitted 1 errors. exiting.
