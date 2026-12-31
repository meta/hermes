/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'for (let of []) ;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=OF
// RUN: (! printf '"use strict"; for (let in {}) ;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=STRICT

for (let.x of []) ;
// CHECK: {{.*}}:[[@LINE-1]]:6: error: the target of a for..of loop can't start with 'let'
// CHECK-NEXT: for (let.x of []) ;
// CHECK-NEXT:      ^~~~~

async function f() {
  for await (let().x of []) ;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:14: error: the target of a for..of loop can't start with 'let'
// CHECK-NEXT:   for await (let().x of []) ;
// CHECK-NEXT:              ^~~~~~~
}
// CHECK-NEXT: Emitted 2 errors. exiting.

// This declares `of`.
// OF: :1:13: error: ';' or 'in' expected inside 'for'
// STRICT: :1:24: error: 'identifier' expected in declaration
