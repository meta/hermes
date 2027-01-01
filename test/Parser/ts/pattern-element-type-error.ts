/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'let [x: T] = y;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ARRAY
// RUN: (! printf 'let [x?] = y;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ARRAY
// RUN: (! printf 'function f({a: x: T}) {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=OBJECT
// RUN: (! printf 'let {...x: T} = y;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=REST

// ARRAY: :1:7: error: ']' expected at end of array binding pattern '[...'
// OBJECT: :1:17: error: '}' expected at end of object binding pattern '{...'
// REST: :1:10: error: '}' expected at end of object binding pattern '{...'

// A pattern can have a type, but not its elements.
([x]: T) => 1;

([x: T]) => 1;
// CHECK: {{.*}}:[[@LINE-1]]:3: error: an element of a pattern can't have a type or a '?'
// CHECK-NEXT: ([x: T]) => 1;
// CHECK-NEXT:   ^~~~

({a: x: T = 1}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:6: error: an element of a pattern can't have a type or a '?'
// CHECK-NEXT: ({a: x: T = 1}) => 1;
// CHECK-NEXT:      ^~~~

[...x: T] = y;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:5: error: an element of a pattern can't have a type or a '?'
// CHECK-NEXT: [...x: T] = y;
// CHECK-NEXT:     ^~~~

async ([[x]: T]) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:9: error: an element of a pattern can't have a type or a '?'
// CHECK-NEXT: async ({{\[\[x\]}}: T]) => 1;
// CHECK-NEXT:         ^~~~~~

({...x: T} = y);
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:6: error: an element of a pattern can't have a type or a '?'
// CHECK-NEXT: ({...x: T} = y);
// CHECK-NEXT:      ^~~~
// CHECK-NEXT: Emitted 5 errors. exiting.
