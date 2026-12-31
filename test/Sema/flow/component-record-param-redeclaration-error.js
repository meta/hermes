/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-flow -Xparse-component-syntax -Xparse-flow-records -Xcompile=false -dump-sema %s 2>&1) | %FileCheck %s --match-full-lines

component A(x: string, 'y' as x: string) {}
// CHECK: {{.*}}:[[@LINE-1]]:31: error: cannot declare two parameters with the same name 'x'
// CHECK-NEXT: component A(x: string, 'y' as x: string) {}
// CHECK-NEXT:                               ^~~~~~~~~

component B(x: string, 'x' as y: string) {}

record R {
  a(x: string, x: string) {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:16: error: cannot declare two parameters with the same name 'x'
// CHECK-NEXT:   a(x: string, x: string) {}
// CHECK-NEXT:                ^~~~~~~~~

  // A method can use `super`.
  b() {
    return super.toString();
  }
}

hook useC(x: string, x: string) {}
// CHECK-NEXT: Emitted 2 errors. exiting.
