/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-sema %s 2>&1) | %FileCheck %s --match-full-lines

// The parameters of methods must be unique, also in loose mode.
({
  a(x, y, x) {},
// CHECK: {{.*}}:[[@LINE-1]]:11: error: cannot declare two parameters with the same name 'x'
// CHECK-NEXT:   a(x, y, x) {},
// CHECK-NEXT:           ^

  *[b](x, x) {},
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:11: error: cannot declare two parameters with the same name 'x'
// CHECK-NEXT:   *[b](x, x) {},
// CHECK-NEXT:           ^

  async c(x, x) {},
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:14: error: cannot declare two parameters with the same name 'x'
// CHECK-NEXT:   async c(x, x) {},
// CHECK-NEXT:              ^

  // These are not methods.
  d: function(x, x) {},
  e() {
    function f(x, x) {}
  },
});
// CHECK-NEXT: Emitted 3 errors. exiting.
