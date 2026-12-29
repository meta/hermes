/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// A constructor type needs a type to return.
let a: new (b);

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}constructor-type-no-return-error.ts:11:15: error: '=>' expected in function type
// CHECK-NEXT:let a: new (b);
// CHECK-NEXT:       ~~~~~~~^
// CHECK-NEXT:{{.*}}constructor-type-no-return-error.ts:11:15: error: 'identifier' expected in declaration
// CHECK-NEXT:let a: new (b);
// CHECK-NEXT:~~~~~~~~~~~~~~^
// CHECK-NEXT:Emitted 2 errors. exiting.
