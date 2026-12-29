/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// REQUIRES: linux, jit-arch-x86-64

// A program that embeds Hermes can put the processor in a mode in which it
// treats tiny doubles as zero. A raw integer in a union has the bits of such a
// double, so nothing may compare or test it as a double.

'use strict';

(function () {

const _malloc = $SHBuiltin.extern_c({include: 'stdlib.h'},
    function malloc(size: c_size_t): c_ptr {
      throw 0;
    });
const _free = $SHBuiltin.extern_c({include: 'stdlib.h'},
    function free(p: c_ptr): void {
    });
const _fegetenv = $SHBuiltin.extern_c({include: 'fenv.h'},
    function fegetenv(env: c_ptr): c_int {
      throw 0;
    });
const _fesetenv = $SHBuiltin.extern_c({include: 'fenv.h'},
    function fesetenv(env: c_ptr): c_int {
      throw 0;
    });
const _write_char = $SHBuiltin.extern_c({declared: true},
    function _sh_ptr_write_char(ptr: c_ptr, offset: c_int, v: c_char): void {
    });

// Set the bits "denormals are zero" and "flush to zero" of MXCSR, which is at
// offset 28 of the environment, to 0x9fc0.
function treatTinyAsZero(): void {
  const env = _malloc(64);
  _fegetenv(env);
  _write_char(env, 28, -0x40);
  _write_char(env, 29, -0x61);
  _fesetenv(env);
  _free(env);
}

function conditions(x: ?u32, y: i32 | string): void {
  'noinline';
  let v = x;
  let w = y;
  const get = (): ?u32 => v;
  print(v ? 'true' : 'false', !v, v || 7, v && 8, v ?? 9, w || 'zero');
  print(v === 1, v === x, v !== null, v == null, get() ? 'true' : 'false');
  if (w) print('if', typeof w, w);
  let count: i32 = 0;
  while (v && count < 3) {
    count++;
    v = count < 3 ? 1 : null;
  }
  w ||= 5;
  v ??= 6;
  print(count, w, v);
}
function plain(i: i32, u: u32, tiny: number): void {
  'noinline';
  print('tiny', tiny === 0, tiny * 2 === 0);
  print(i ? 'true' : 'false', i === 0, i < u, u > 0, i + 1, (tiny: i32));
}

// The C compiler must not know the values, or it computes some results itself.
const values: any = JSON.parse('[1, 2, 5e-324, 0, null, -1]');
treatTinyAsZero();
plain(values[0], values[1], values[2]);
conditions(values[0], values[0]);
conditions(values[3], values[3]);
conditions(values[4], values[5]);

})();

// The mode is set, so a tiny double is 0.
// CHECK: tiny true true
// CHECK-NEXT: true false true true 2 0

// CHECK-NEXT: true false 1 8 1 1
// CHECK-NEXT: true true true false true
// CHECK-NEXT: if number 1
// CHECK-NEXT: 3 1 6

// CHECK-NEXT: false true 7 0 0 zero
// CHECK-NEXT: false true true false false
// CHECK-NEXT: 0 5 0

// CHECK-NEXT: false true 7 null 9 -1
// CHECK-NEXT: false true false true false
// CHECK-NEXT: if number -1
// CHECK-NEXT: 0 -1 6

