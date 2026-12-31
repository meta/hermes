/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -transform-ts -dump-transformed-ast %s 2>&1) | %FileCheck %s --match-full-lines

class A {
  constructor(@d x: number, @e private y);
// CHECK: {{.*}}:[[@LINE-1]]:15: error: a parameter of a function without a body can't have a decorator
// CHECK: {{.*}}:[[@LINE-2]]:29: error: a parameter of a function without a body can't have a decorator
  constructor(@d x, @e private y) {}
// CHECK: {{.*}}:[[@LINE-1]]:15: error: TypeScript parameter decorators are not supported with --transform-ts
// CHECK: {{.*}}:[[@LINE-2]]:21: error: TypeScript parameter decorators are not supported with --transform-ts
}

function f(@d x: number): void;
// CHECK: {{.*}}:[[@LINE-1]]:12: error: a parameter of a function without a body can't have a decorator
function f(x: number) {}

// This isn't compiled.
declare function g(@d x: number): void;
// CHECK: Emitted 5 errors. exiting.
