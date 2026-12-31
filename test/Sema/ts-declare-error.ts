/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-sema %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: %hermesc -transform-ts -dump-bytecode %s

// The parser checks less in a `declare`, so nothing in it can be compiled.

class C {
  declare x = () => { let {a}; };
// CHECK: {{.*}}:[[@LINE-1]]:3: error: 'declare' is not supported
// CHECK-NEXT:   declare x = () => { let {a}; };
// CHECK-NEXT:   ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
}

declare function f() { let {a}; }
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:1: error: 'declare' is not supported
// CHECK-NEXT: declare function f() { let {a}; }
// CHECK-NEXT: ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT: Emitted 2 errors. exiting.
