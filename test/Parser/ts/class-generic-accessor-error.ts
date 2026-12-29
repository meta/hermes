/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -pretty-json %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

class A {
  get x<T>() { return 1; }
  set x<T>(value) {}
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}class-generic-accessor-error.ts:11:3: error: accessor method may not have type parameters
// CHECK-NEXT:  get x<T>() { return 1; }
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}class-generic-accessor-error.ts:12:3: error: accessor method may not have type parameters
// CHECK-NEXT:  set x<T>(value) {}
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 2 errors. exiting.
