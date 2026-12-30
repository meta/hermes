/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -commonjs -transform-ts %s | %FileCheck --match-full-lines %s

// Exported from type-specifiers.ts.

print('dep3');
// CHECK: dep3
export type W = string;
