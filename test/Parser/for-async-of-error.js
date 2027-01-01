/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1 ) | %FileCheck --match-full-lines %s

for (async of 1);
// CHECK: {{.*}}:10:15: error: '=>' expected in async arrow function
// CHECK-NEXT: for (async of 1);
// CHECK-NEXT:      ~~~~~~~~~^

// RUN: (! printf 'for (async\nof []);' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NEWLINE
// NEWLINE: :1:6: error: the target of a for..of loop can't be 'async'
