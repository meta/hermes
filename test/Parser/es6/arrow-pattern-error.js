/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! %hermesc -parse-flow -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// These are allowed in the target of an assignment, but not in the parameters
// of an arrow function.
([(a), b.c] = y);
({a: (b), ...(c)} = y);

([(a)] = y) => 1;
// CHECK: {{.*}}:[[@LINE-1]]:4: error: identifier or pattern expected
// CHECK-NEXT: ([(a)] = y) => 1;
// CHECK-NEXT:    ^

([a, b.c] = y) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:6: error: identifier or pattern expected
// CHECK-NEXT: ([a, b.c] = y) => 1;
// CHECK-NEXT:      ^~~

({x: [{y: (a) = 1}]} = y) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:12: error: identifier or pattern expected
// CHECK-NEXT: ({x: [{y: (a) = 1}]} = y) => 1;
// CHECK-NEXT:            ^

(x, [, ...[(a)]] = y) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:13: error: identifier or pattern expected
// CHECK-NEXT: (x, [, ...[(a)]] = y) => 1;
// CHECK-NEXT:             ^

({...(a)}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:7: error: identifier expected in parameter list
// CHECK-NEXT: ({...(a)}) => 1;
// CHECK-NEXT:       ^

({...a.b} = y) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:6: error: identifier or pattern expected
// CHECK-NEXT: ({...a.b} = y) => 1;
// CHECK-NEXT:      ^~~

({x: (y = 1)} = z) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:7: error: identifier or pattern expected
// CHECK-NEXT: ({x: (y = 1)} = z) => 1;
// CHECK-NEXT:       ^~~~~

({x: (y = 1)}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:7: error: identifier or pattern expected
// CHECK-NEXT: ({x: (y = 1)}) => 1;
// CHECK-NEXT:       ^~~~~

async ([await] = y) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:9: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT: async ([await] = y) => 1;
// CHECK-NEXT:         ^~~~~

async ({...await}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:12: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT: async ({...await}) => 1;
// CHECK-NEXT:            ^~~~~

// These are reported when they are parsed, and not again after the `=>`.
async function f() { (...await) => 1; }
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:26: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT: async function f() { (...await) => 1; }
// CHECK-NEXT:                          ^~~~~

async function f() { ({await} = y) => 1; }
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:24: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT: async function f() { ({await} = y) => 1; }
// CHECK-NEXT:                        ^~~~~
// CHECK-NEXT: Emitted 12 errors. exiting.
