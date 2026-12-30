/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s

const id = <T>(x: T): T => x;
const second = <T, U>(x: T, y: U): U => y;
print(id<number>(1), second<number, string>(1, 'a'));
// CHECK: 1 a

const later = async (x: number): Promise<number> => x;
later(2).then((x: number) => print(x));
// CHECK-NEXT: 2
