/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -commonjs -transform-ts %s | %FileCheck --match-full-lines %s

// Imported by type-specifiers.ts.

print('dep2');
// CHECK: dep2
export type U = string;
