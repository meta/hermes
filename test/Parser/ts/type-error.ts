/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// The first six are reported without ending the parse.
type A = [B | C?];
type D = [...E?];
type F = [...a?: G];
type P = import("a", {...b});
type Q = import("a", {with: {1n: "b"}});
type R = import("a", {with: ({b: "c"})});
// After `extends`, a conditional type must be in parentheses.
type H = I extends J extends K ? L : M ? N : O;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}type-error.ts:11:11: error: this type must be in parentheses before '?'
// CHECK-NEXT:type A = [B | C?];
// CHECK-NEXT:          ^~~~~
// CHECK-NEXT:{{.*}}type-error.ts:12:14: error: a rest element can't be optional
// CHECK-NEXT:type D = [...E?];
// CHECK-NEXT:             ^~
// CHECK-NEXT:{{.*}}type-error.ts:13:14: error: a rest element can't be optional
// CHECK-NEXT:type F = [...a?: G];
// CHECK-NEXT:             ^~~~~
// CHECK-NEXT:{{.*}}type-error.ts:14:22: error: import attributes like {with: {name: "value"}} expected
// CHECK-NEXT:type P = import("a", {...b});
// CHECK-NEXT:                     ^~~~~~
// CHECK-NEXT:{{.*}}type-error.ts:15:22: error: import attributes like {with: {name: "value"}} expected
// CHECK-NEXT:type Q = import("a", {with: {1n: "b"}});
// CHECK-NEXT:                     ^~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}type-error.ts:16:22: error: import attributes like {with: {name: "value"}} expected
// CHECK-NEXT:type R = import("a", {with: ({b: "c"})});
// CHECK-NEXT:                     ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}type-error.ts:18:22: error: '?' expected in conditional type
// CHECK-NEXT:type H = I extends J extends K ? L : M ? N : O;
// CHECK-NEXT:         ~~~~~~~~~~~~^
// CHECK-NEXT:Emitted 7 errors. exiting.
