/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ir %s 2>&1 ) | %FileCheck --match-full-lines %s

"use strict";

"\001";
// CHECK: {{.*}}:[[@LINE-1]]:2: error: octal escapes, '\8' and '\9' are not allowed in strict mode
// CHECK-NEXT: "\001";
// CHECK-NEXT:  ^
x = 010;
//CHECK-NEXT: {{.*}}:[[@LINE-1]]:5: error: Octal literals must use '0o' in strict mode
//CHECK-NEXT: x = 010;
//CHECK-NEXT:     ^~~
