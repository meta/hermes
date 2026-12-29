/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s

const get = (x: number): (() => number) => () => x;
const nullable = (x: number): (() => number) | null => x ? () => x : null;
const union = (x: number): null | (() => number) => () => x + 1;
const choose = (c: boolean) => c ? (x: number): (() => number) => () => x : null;
print(get(1)(), nullable(2)(), nullable(0), union(2)());
// CHECK: 1 2 null 3
print(choose(true)(4)(), choose(false));
// CHECK-NEXT: 4 null
