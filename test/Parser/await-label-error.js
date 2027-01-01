/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// With an escape, `await` is no keyword, but it is reserved.
async function f() {
  aw\u0061it: ;
// CHECK: {{.*}}:[[@LINE-1]]:3: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT:   aw\u0061it: ;
// CHECK-NEXT:   ^~~~~~~~~~

  // These are not in the async function.
  function g() {
    aw\u0061it: ;
  }
  () => {
    aw\u0061it: ;
  };
}

class C {
  static {
    aw\u0061it: ;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:5: error: Unexpected usage of 'await' as an identifier
// CHECK-NEXT:     aw\u0061it: ;
// CHECK-NEXT:     ^~~~~~~~~~
  }
}
// CHECK-NEXT: Emitted 2 errors. exiting.
