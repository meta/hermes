/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-sema %s 2>&1) | %FileCheck %s --match-full-lines

async function f() {
  class C {
    static {
      // This is a function of its own.
      async () => { for await (var x of []); };

      for await (var y of []);
// CHECK: {{.*}}:[[@LINE-1]]:7: error: 'for await' not in an async function
// CHECK-NEXT:       for await (var y of []);
// CHECK-NEXT:       ^~~~~~~~~~~~~~~~~~~~~~~~
    }
  }
  for await (var z of []);
}
// CHECK-NEXT: Emitted 1 errors. exiting.
