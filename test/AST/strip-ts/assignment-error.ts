/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -transform-ts -dump-transformed-js %s 2>&1) | %FileCheck %s --match-full-lines

// Without the type arguments, these would be valid.

f<T> = 1;
// CHECK: {{.*}}assignment-error.ts:[[@LINE-1]]:1: error: invalid assignment left-hand side
// CHECK-NEXT: f<T> = 1;
// CHECK-NEXT: ^~~~

(f<T>)! = 1;
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:2: error: invalid assignment left-hand side
// CHECK-NEXT: (f<T>)! = 1;
// CHECK-NEXT:  ^~~~

[f<T>, ...f<U>] = y;
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:2: error: invalid assignment left-hand side
// CHECK-NEXT: [f<T>, ...f<U>] = y;
// CHECK-NEXT:  ^~~~
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-4]]:11: error: invalid assignment left-hand side
// CHECK-NEXT: [f<T>, ...f<U>] = y;
// CHECK-NEXT:           ^~~~

({a: f<T>, ...x} = y);
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:6: error: invalid assignment left-hand side
// CHECK-NEXT: ({a: f<T>, ...x} = y);
// CHECK-NEXT:      ^~~~

[f<T> = 1] = y;
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:2: error: invalid assignment left-hand side
// CHECK-NEXT: [f<T> = 1] = y;
// CHECK-NEXT:  ^~~~

for (f<T> in y) ;
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:6: error: invalid assignment left-hand side
// CHECK-NEXT: for (f<T> in y) ;
// CHECK-NEXT:      ^~~~

for ((f<T>) of y) ;
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:7: error: invalid assignment left-hand side
// CHECK-NEXT: for ((f<T>) of y) ;
// CHECK-NEXT:       ^~~~

++f<T>;
// CHECK-NEXT: {{.*}}assignment-error.ts:[[@LINE-1]]:3: error: invalid assignment left-hand side
// CHECK-NEXT: ++f<T>;
// CHECK-NEXT:   ^~~~

// CHECK-NEXT: Emitted 9 errors. exiting.
