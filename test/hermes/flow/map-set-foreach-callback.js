/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s

// `Map.forEach` and `Set.forEach` pass every callback argument, so a callback
// may require them; one with fewer parameters is accepted too.

'use strict';

const m = new Map<number, string>();
m.set(1, 'a');
m.set(2, 'b');

m.forEach((v, k) => {
  print('m1', k, v);
});
// CHECK: m1 1 a
// CHECK-NEXT: m1 2 b

m.forEach((v: string, k: number) => {
  print('m2', k + 10, v);
});
// CHECK-NEXT: m2 11 a
// CHECK-NEXT: m2 12 b

m.forEach((v, k, map) => {
  print('m3', map.size);
});
// CHECK-NEXT: m3 2
// CHECK-NEXT: m3 2

m.forEach(v => {
  print('m4', v);
});
// CHECK-NEXT: m4 a
// CHECK-NEXT: m4 b

const s = new Set<number>();
s.add(3);
s.add(4);

s.forEach((v, k) => {
  print('s1', v, k);
});
// CHECK-NEXT: s1 3 3
// CHECK-NEXT: s1 4 4

s.forEach((v: number, k: number) => {
  print('s2', v + k);
});
// CHECK-NEXT: s2 6
// CHECK-NEXT: s2 8

s.forEach((v, k, set) => {
  print('s3', set.size);
});
// CHECK-NEXT: s3 2
// CHECK-NEXT: s3 2

s.forEach(v => {
  print('s4', v);
});
// CHECK-NEXT: s4 3
// CHECK-NEXT: s4 4
