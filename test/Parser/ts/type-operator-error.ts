/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// The operators need an operand, even if there is a type with that name, and the
// operands of `readonly` and `unique` are restricted.
type keyof = A;
let a: readonly A[];
let b: readonly A;
let c: readonly (A[]);
let d: unique A;
let e: unique (symbol);
let f: keyof;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}type-operator-error.ts:14:17: error: 'readonly' is only allowed for array and tuple types
// CHECK-NEXT:let b: readonly A;
// CHECK-NEXT:                ^
// CHECK-NEXT:{{.*}}type-operator-error.ts:15:18: error: 'readonly' is only allowed for array and tuple types
// CHECK-NEXT:let c: readonly (A[]);
// CHECK-NEXT:                 ^~~
// CHECK-NEXT:{{.*}}type-operator-error.ts:16:15: error: 'symbol' expected after 'unique'
// CHECK-NEXT:let d: unique A;
// CHECK-NEXT:              ^
// CHECK-NEXT:{{.*}}type-operator-error.ts:17:16: error: 'symbol' expected after 'unique'
// CHECK-NEXT:let e: unique (symbol);
// CHECK-NEXT:               ^~~~~~
// CHECK-NEXT:{{.*}}type-operator-error.ts:18:13: error: unexpected token in type annotation
// CHECK-NEXT:let f: keyof;
// CHECK-NEXT:            ^
// CHECK-NEXT:{{.*}}type-operator-error.ts:18:13: error: 'identifier' expected in declaration
// CHECK-NEXT:let f: keyof;
// CHECK-NEXT:~~~~~~~~~~~~^
// CHECK-NEXT:Emitted 6 errors. exiting.
