/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -Xcheck-integer-overflow=0 -O0 %s | %FileCheck --match-full-lines --check-prefix=WRAP %s
// RUN: %hermes -typed -Xcheck-integer-overflow=0 -O %s | %FileCheck --match-full-lines --check-prefix=WRAP %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=0 -O0 %s | %FileCheck --match-full-lines --check-prefix=WRAP %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=0 -O %s | %FileCheck --match-full-lines --check-prefix=WRAP %s
// RUN: %hermes -typed -Xcheck-integer-overflow=1 -O0 %s | %FileCheck --match-full-lines --check-prefix=CHECK %s
// RUN: %hermes -typed -Xcheck-integer-overflow=1 -O %s | %FileCheck --match-full-lines --check-prefix=CHECK %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=1 -O0 %s | %FileCheck --match-full-lines --check-prefix=CHECK %s
// RUN: %shermes -exec -typed -Xcheck-integer-overflow=1 -O %s | %FileCheck --match-full-lines --check-prefix=CHECK %s

// The results of +, -, * and unary - on i32 and u32 that are not in the range
// of the type: they wrap, or throw a TypeError if overflow is checked.

'use strict';

(function () {

function attempt(name: string, f: () => any): void {
  try {
    print(name, f());
  } catch (e) {
    print(name, e.name, e.message);
  }
}

const MAX = 2147483647;
const MIN = -2147483648;
const UMAX = 4294967295;

function signed(i: i32, j: i32): void {
  'noinline';
  attempt('i + j', () => i + j);
  attempt('i - j', () => i - j);
  attempt('i * j', () => i * j);
  attempt('-i', () => -i);
}
signed(MAX, 1);
signed(MIN, 1);
signed(MIN, -1);
signed(MIN, MIN);
signed(MAX, MAX);
signed(46341, 46341);

function unsigned(u: u32, v: u32): void {
  'noinline';
  attempt('u + v', () => u + v);
  attempt('u - v', () => u - v);
  attempt('u * v', () => u * v);
}
unsigned(UMAX, 1);
unsigned(0, 1);
unsigned(65536, 65536);
unsigned(UMAX, UMAX);
// The product is 2^53 + 261134297, which no double represents.
unsigned(94906267, 94906267);

// Each operation in a chain is checked, not only the result.
function chain(i: i32, u: u32): void {
  'noinline';
  attempt('i + 1 - 1', () => i + 1 - 1);
  attempt('u - 1 + 1', () => u - 1 + 1);
  attempt('i * 2 * 0', () => i * 2 * 0);
  // The value of the assignment is a u32.
  let v = u;
  attempt('(v = u >>> 1) - 1', () => (v = u >>> 1) - 1);
}
chain(MAX, 0);

// The check comes before the store.
class C {
  static s: i32 = MIN;
  f: u32;
  constructor(f: u32) {
    this.f = f;
  }
}
const ints: i32[] = [MAX, MIN];
function stores(i: i32, u: u32): void {
  'noinline';
  const c: C = new C(0);
  attempt('i++', () => i++);
  print(i);
  attempt('u--', () => u--);
  print(u);
  attempt('i += i', () => i += i);
  print(i);
  attempt('u *= u', () => u *= u);
  print(u);
  attempt('C.s -= 1', () => C.s -= 1);
  print(C.s);
  attempt('--c.f', () => --c.f);
  print(c.f);
  attempt('ints[0] += 1', () => ints[0] += 1);
  print(ints[0]);
}
stores(MAX, 0);

// Arithmetic in the operand of a bit operation is never checked.
function operands(i: i32, j: i32, k: i32, u: u32): void {
  'noinline';
  attempt('(i + j) | 0', () => (i + j) | 0);
  attempt('(i * 31 + u) >>> 0', () => (i * 31 + u) >>> 0);
  attempt('((i + j) * k) | 0', () => ((i + j) * k) | 0);
  attempt('(u * u) | 0', () => (u * u) | 0);
  attempt('i * (k ? 4194305 : 1) | 0', () => (i * (k ? 4194305 : 1)) | 0);
  attempt('i * (k ? 1 : 4194305) | 0', () => (i * (k ? 1 : 4194305)) | 0);
  attempt('~-u', () => ~-u);
  attempt('(i * 0.5) | 0', () => (i * 0.5) | 0);
  i ^= i + 1;
  attempt('i ^= i + 1', () => i);
  // But the ones in a call or an assignment are.
  attempt('(j += 1) | 0', () => (j += 1) | 0);
}
operands(MAX, MAX, MAX, 94906267);

// A cast from number is checked in both modes.
function casts(i: i32, n: number): void {
  'noinline';
  attempt('cast', () => (i + n: i32));
}
casts(MAX, 1);

})();

// WRAP-LABEL: i + j -2147483648
// WRAP-NEXT: i - j 2147483646
// WRAP-NEXT: i * j 2147483647
// WRAP-NEXT: -i -2147483647
// WRAP-NEXT: i + j -2147483647
// WRAP-NEXT: i - j 2147483647
// WRAP-NEXT: i * j -2147483648
// WRAP-NEXT: -i -2147483648
// WRAP-NEXT: i + j 2147483647
// WRAP-NEXT: i - j -2147483647
// WRAP-NEXT: i * j -2147483648
// WRAP-NEXT: -i -2147483648
// WRAP-NEXT: i + j 0
// WRAP-NEXT: i - j 0
// WRAP-NEXT: i * j 0
// WRAP-NEXT: -i -2147483648
// WRAP-NEXT: i + j -2
// WRAP-NEXT: i - j 0
// WRAP-NEXT: i * j 1
// WRAP-NEXT: -i -2147483647
// WRAP-NEXT: i + j 92682
// WRAP-NEXT: i - j 0
// WRAP-NEXT: i * j -2147479015
// WRAP-NEXT: -i -46341
// WRAP-NEXT: u + v 0
// WRAP-NEXT: u - v 4294967294
// WRAP-NEXT: u * v 4294967295
// WRAP-NEXT: u + v 1
// WRAP-NEXT: u - v 4294967295
// WRAP-NEXT: u * v 0
// WRAP-NEXT: u + v 131072
// WRAP-NEXT: u - v 0
// WRAP-NEXT: u * v 0
// WRAP-NEXT: u + v 4294967294
// WRAP-NEXT: u - v 0
// WRAP-NEXT: u * v 1
// WRAP-NEXT: u + v 189812534
// WRAP-NEXT: u - v 0
// WRAP-NEXT: u * v 261134297
// WRAP-NEXT: i + 1 - 1 2147483647
// WRAP-NEXT: u - 1 + 1 0
// WRAP-NEXT: i * 2 * 0 0
// WRAP-NEXT: (v = u >>> 1) - 1 4294967295
// WRAP-NEXT: i++ 2147483647
// WRAP-NEXT: -2147483648
// WRAP-NEXT: u-- 0
// WRAP-NEXT: 4294967295
// WRAP-NEXT: i += i 0
// WRAP-NEXT: 0
// WRAP-NEXT: u *= u 1
// WRAP-NEXT: 1
// WRAP-NEXT: C.s -= 1 2147483647
// WRAP-NEXT: 2147483647
// WRAP-NEXT: --c.f 4294967295
// WRAP-NEXT: 4294967295
// WRAP-NEXT: ints[0] += 1 -2147483648
// WRAP-NEXT: -2147483648
// WRAP-NEXT: (i + j) | 0 -2
// WRAP-NEXT: (i * 31 + u) >>> 0 2242389884
// WRAP-NEXT: ((i + j) * k) | 0 0
// WRAP-NEXT: (u * u) | 0 261134296
// WRAP-NEXT: i * (k ? 4194305 : 1) | 0 2143289344
// WRAP-NEXT: i * (k ? 1 : 4194305) | 0 2147483647
// WRAP-NEXT: ~-u 94906266
// WRAP-NEXT: (i * 0.5) | 0 1073741823
// WRAP-NEXT: i ^= i + 1 -1
// WRAP-NEXT: (j += 1) | 0 -2147483648
// WRAP-NEXT: cast TypeError Checked cast failed

// CHECK-LABEL: i + j TypeError Integer overflow
// CHECK-NEXT: i - j 2147483646
// CHECK-NEXT: i * j 2147483647
// CHECK-NEXT: -i -2147483647
// CHECK-NEXT: i + j -2147483647
// CHECK-NEXT: i - j TypeError Integer overflow
// CHECK-NEXT: i * j -2147483648
// CHECK-NEXT: -i TypeError Integer overflow
// CHECK-NEXT: i + j TypeError Integer overflow
// CHECK-NEXT: i - j -2147483647
// CHECK-NEXT: i * j TypeError Integer overflow
// CHECK-NEXT: -i TypeError Integer overflow
// CHECK-NEXT: i + j TypeError Integer overflow
// CHECK-NEXT: i - j 0
// CHECK-NEXT: i * j TypeError Integer overflow
// CHECK-NEXT: -i TypeError Integer overflow
// CHECK-NEXT: i + j TypeError Integer overflow
// CHECK-NEXT: i - j 0
// CHECK-NEXT: i * j TypeError Integer overflow
// CHECK-NEXT: -i -2147483647
// CHECK-NEXT: i + j 92682
// CHECK-NEXT: i - j 0
// CHECK-NEXT: i * j TypeError Integer overflow
// CHECK-NEXT: -i -46341
// CHECK-NEXT: u + v TypeError Integer overflow
// CHECK-NEXT: u - v 4294967294
// CHECK-NEXT: u * v 4294967295
// CHECK-NEXT: u + v 1
// CHECK-NEXT: u - v TypeError Integer overflow
// CHECK-NEXT: u * v 0
// CHECK-NEXT: u + v 131072
// CHECK-NEXT: u - v 0
// CHECK-NEXT: u * v TypeError Integer overflow
// CHECK-NEXT: u + v TypeError Integer overflow
// CHECK-NEXT: u - v 0
// CHECK-NEXT: u * v TypeError Integer overflow
// CHECK-NEXT: u + v 189812534
// CHECK-NEXT: u - v 0
// CHECK-NEXT: u * v TypeError Integer overflow
// CHECK-NEXT: i + 1 - 1 TypeError Integer overflow
// CHECK-NEXT: u - 1 + 1 TypeError Integer overflow
// CHECK-NEXT: i * 2 * 0 TypeError Integer overflow
// CHECK-NEXT: (v = u >>> 1) - 1 TypeError Integer overflow
// CHECK-NEXT: i++ TypeError Integer overflow
// CHECK-NEXT: 2147483647
// CHECK-NEXT: u-- TypeError Integer overflow
// CHECK-NEXT: 0
// CHECK-NEXT: i += i TypeError Integer overflow
// CHECK-NEXT: 2147483647
// CHECK-NEXT: u *= u 0
// CHECK-NEXT: 0
// CHECK-NEXT: C.s -= 1 TypeError Integer overflow
// CHECK-NEXT: -2147483648
// CHECK-NEXT: --c.f TypeError Integer overflow
// CHECK-NEXT: 0
// CHECK-NEXT: ints[0] += 1 TypeError Integer overflow
// CHECK-NEXT: 2147483647
// CHECK-NEXT: (i + j) | 0 -2
// CHECK-NEXT: (i * 31 + u) >>> 0 2242389884
// CHECK-NEXT: ((i + j) * k) | 0 0
// CHECK-NEXT: (u * u) | 0 261134296
// CHECK-NEXT: i * (k ? 4194305 : 1) | 0 2143289344
// CHECK-NEXT: i * (k ? 1 : 4194305) | 0 2147483647
// CHECK-NEXT: ~-u 94906266
// CHECK-NEXT: (i * 0.5) | 0 1073741823
// CHECK-NEXT: i ^= i + 1 -1
// CHECK-NEXT: (j += 1) | 0 TypeError Integer overflow
// CHECK-NEXT: cast TypeError Checked cast failed

