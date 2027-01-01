/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// These are allowed in the target of an assignment, but not in the parameters
// of an arrow function.
([a!, b as T] = y);

([a!] = y) => 1;
// CHECK: {{.*}}:[[@LINE-1]]:3: error: identifier or pattern expected
// CHECK-NEXT: ([a!] = y) => 1;
// CHECK-NEXT:   ^~

([a as T] = y) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:3: error: identifier or pattern expected
// CHECK-NEXT: ([a as T] = y) => 1;
// CHECK-NEXT:   ^~~~~~

async <T>(...await) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:14: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT: async <T>(...await) => 1;
// CHECK-NEXT:              ^~~~~

async (...[x, {await}]): T => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:16: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT: async (...[x, {await}]): T => 1;
// CHECK-NEXT:                ^~~~~

// Types of the rest property are only allowed in Flow.
({...x: T}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:6: error: an element of a pattern can't have a type or a '?'
// CHECK-NEXT: ({...x: T}) => 1;
// CHECK-NEXT:      ^~~~
// CHECK-NEXT: Emitted 5 errors. exiting.
