/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -transform-ts -dump-transformed-js %s 2>&1) | %FileCheck %s --match-full-lines

// These are valid.
(x as any) = 1;
[x as any] = y;
x! = 1;

x as any = 1;
// CHECK: {{.*}}as-assignment-error.ts:[[@LINE-1]]:1: error: invalid assignment left-hand side
// CHECK-NEXT: x as any = 1;
// CHECK-NEXT: ^~~~~~~~

<any>x = 1;
// CHECK-NEXT: {{.*}}as-assignment-error.ts:[[@LINE-1]]:1: error: invalid assignment left-hand side
// CHECK-NEXT: <any>x = 1;
// CHECK-NEXT: ^~~~~~

[x as any = 1] = y;
// CHECK-NEXT: {{.*}}as-assignment-error.ts:[[@LINE-1]]:2: error: invalid assignment left-hand side
// CHECK-NEXT: [x as any = 1] = y;
// CHECK-NEXT:  ^~~~~~~~

x satisfies any = 1;
// CHECK-NEXT: {{.*}}as-assignment-error.ts:[[@LINE-1]]:1: error: invalid assignment left-hand side
// CHECK-NEXT: x satisfies any = 1;
// CHECK-NEXT: ^~~~~~~~~~~~~~~

// CHECK-NEXT: Emitted 4 errors. exiting.
