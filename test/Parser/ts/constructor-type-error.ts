/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// A constructor type needs parameters, and not a type in parentheses.
let a: new (b | c) => d;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}constructor-type-error.ts:11:15: error: ')' expected at end of function type parameters
// CHECK-NEXT:let a: new (b | c) => d;
// CHECK-NEXT:       ~~~~~~~^
// CHECK-NEXT:{{.*}}constructor-type-error.ts:11:15: error: 'identifier' expected in declaration
// CHECK-NEXT:let a: new (b | c) => d;
// CHECK-NEXT:~~~~~~~~~~~~~~^
// CHECK-NEXT:Emitted 2 errors. exiting.
