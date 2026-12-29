/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// A function type cannot have a type as its second parameter.
let a: (this: A, b | c) => d;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}function-this-type-error.ts:11:20: error: ')' expected at end of function type parameters
// CHECK-NEXT:let a: (this: A, b | c) => d;
// CHECK-NEXT:       ~~~~~~~~~~~~^
// CHECK-NEXT:{{.*}}function-this-type-error.ts:11:20: error: 'identifier' expected in declaration
// CHECK-NEXT:let a: (this: A, b | c) => d;
// CHECK-NEXT:~~~~~~~~~~~~~~~~~~~^
// CHECK-NEXT:Emitted 2 errors. exiting.
