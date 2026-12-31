/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// `(b): c => (d)` is followed by a `:`, so it is an arrow function. Reading
// `(b)` as the end of the first function would work, but TypeScript doesn't.
x ? (a): T[] => (b) : c => (d): U[] => d;
// CHECK: {{.*}}arrow-function-in-conditional-error.ts:[[@LINE-1]]:35: error: invalid expression
// CHECK-NEXT: x ? (a): T[] => (b) : c => (d): U[] => d;
// CHECK-NEXT:                                   ^
// CHECK-NEXT: Emitted 1 errors. exiting.
