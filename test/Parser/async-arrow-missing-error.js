/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'async x\n=> 1' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NEWLINE

// RUN: (! printf '(async)(x) => 1' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=PARENS
// RUN: (! printf 'async\n(x) => 1' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=PARENS

// PARENS: :1:1: error: invalid arrow function parameter list

// `async` and a name in the same line must start an arrow function.
async x => x;
async
x;
async x + 1;
// CHECK: {{.*}}:[[@LINE-1]]:12: error: '=>' expected in async arrow function
// CHECK-NEXT: async x + 1;
// CHECK-NEXT: ~~~~~~~~~~~^
// CHECK-NEXT: Emitted 1 errors. exiting.

// NEWLINE: :2:1: error: '=>' expected in async arrow function
