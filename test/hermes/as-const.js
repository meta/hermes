/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -parse-flow -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -parse-flow -O %s | %FileCheck %s --match-full-lines
// RUN: %hermes -typed %s 2>/dev/null | %FileCheck %s --match-full-lines

print(1 as const | 2, (['a'] as const)[0]);
// CHECK: 3 a
