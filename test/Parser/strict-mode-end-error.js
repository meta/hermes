/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'function f() { "use strict"; class A {} static; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CLASS
// RUN: (! printf 'function f() { "use strict"; function g() {} static; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=FUNCTION
// RUN: (! printf 'class A { [class {}] static static; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NESTED

// CLASS: :1:41: error: invalid expression
// FUNCTION: :1:46: error: invalid expression
// NESTED: :1:22: error: ';' expected after class property

// Code after a class in strict code is still strict.
'use strict';
class A {}
static = 1;
// CHECK: {{.*}}:[[@LINE-1]]:1: error: invalid expression
// CHECK-NEXT: static = 1;
// CHECK-NEXT: ^
// CHECK-NEXT: Emitted 1 errors. exiting.
