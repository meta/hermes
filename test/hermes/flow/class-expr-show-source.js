/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O %s | %FileCheck --match-full-lines %s

// The directive in the constructor of a class expression sets the source
// visibility of the class.

const S: any = class { x: any; constructor() { 'show source'; } };
print(String(S));
// CHECK: class { x: any; constructor() { 'show source'; } }
