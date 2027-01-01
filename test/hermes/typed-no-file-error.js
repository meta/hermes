/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! echo 'let x: number = 1;' | %hermes -typed 2>&1) | %FileCheck %s
// RUN: echo 'let x: number = 1; print(x);' | %hermes -typed - | %FileCheck %s --check-prefix=STDIN

// CHECK: error: -typed needs a file, or - for the standard input
// STDIN: 1
