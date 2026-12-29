/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// A generic function type needs parameters, and not a type in parentheses.
let a: <T>(b | T) => c;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}generic-function-type-error.ts:11:14: error: ')' expected at end of function type parameters
// CHECK-NEXT:let a: <T>(b | T) => c;
// CHECK-NEXT:       ~~~~~~^
// CHECK-NEXT:{{.*}}generic-function-type-error.ts:11:14: error: 'identifier' expected in declaration
// CHECK-NEXT:let a: <T>(b | T) => c;
// CHECK-NEXT:~~~~~~~~~~~~~^
// CHECK-NEXT:Emitted 2 errors. exiting.
