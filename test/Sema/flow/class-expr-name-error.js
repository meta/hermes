/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -typed -dump-sema %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// The name of a class expression is a type only in the class.
const K = class Name {
  wrong(): Name { return 1; }
};
let x: Name;

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}class-expr-name-error.js:14:19: error: ft: return value incompatible with return type: cannot return 1 as class Name
// CHECK-NEXT:  wrong(): Name { return 1; }
// CHECK-NEXT:                  ^~~~~~~~~
// CHECK-NEXT:{{.*}}class-expr-name-error.js:16:8: error: ft: undefined type Name
// CHECK-NEXT:let x: Name;
// CHECK-NEXT:       ^~~~
// CHECK-NEXT:Emitted 2 errors. exiting.
