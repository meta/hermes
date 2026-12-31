/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'new f<T>?.(x);' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NEW
// RUN: (! printf 'async<T[]>(x) => y' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ASYNC
// RUN: (! printf 'class A extends f<T><<U>() => U> {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CLASS

f<T>?.x;
// CHECK: {{.*}}instantiation-expression-error.ts:[[@LINE-1]]:5: error: a property access is not allowed after type arguments
// CHECK-NEXT: f<T>?.x;
// CHECK-NEXT:     ^~
// CHECK-NEXT: Emitted 1 errors. exiting.

// NEW: :1:9: error: Constructor calls may not contain an optional chain
// ASYNC: :1:1: error: invalid arrow function parameter list
// CLASS: :1:21: error: '{' expected in class definition
