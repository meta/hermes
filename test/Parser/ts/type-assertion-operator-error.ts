/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// The assertion must be in parentheses here.
(<number>2) ** 3;
++(<any>x);

<number>2 ** 3;
// CHECK: {{.*}}type-assertion-operator-error.ts:[[@LINE-1]]:1: error: Type assertion before ** must use parens to disambiguate
// CHECK-NEXT: <number>2 ** 3;
// CHECK-NEXT: ^~~~~~~~~~~~

++<any>x;
// CHECK-NEXT: {{.*}}type-assertion-operator-error.ts:[[@LINE-1]]:3: error: invalid operand in update operation
// CHECK-NEXT: ++<any>x;
// CHECK-NEXT:   ^~~~~~

--<any>x;
// CHECK-NEXT: {{.*}}type-assertion-operator-error.ts:[[@LINE-1]]:3: error: invalid operand in update operation
// CHECK-NEXT: --<any>x;
// CHECK-NEXT:   ^~~~~~
// CHECK-NEXT: Emitted 3 errors. exiting.
