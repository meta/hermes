/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -typed -parse-ts -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -typed -parse-ts %s | %FileCheck --match-full-lines %s

// The input uses TypeScript, but Array.at comes from the Flow prelude.
const values: number[] = [21, 42];
const last: unknown = values.at(-1);
print(last);
// CHECK: 42
