/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheck --match-full-lines %s

'use strict';

// A literal and an any are cast to the integer type of the 'this' of a function
// in f.call(x) and $SHBuiltin.call(f, x). An i32 needs no cast.

function f(this: i32): i32 {
  return this;
}
let a: any = 1.5;
let i: i32 = 1;

// CHECK: Id 'i' [D:E:{{.*}}]
f.call(a);
// CHECK: Id 'call'
// CHECK-NEXT: ImplicitCheckedCast : i32
// CHECK-NEXT: Id 'a' [D:E:{{.*}}] : any
f.call(-0);
// CHECK: Id 'call'
// CHECK-NEXT: ImplicitCheckedCast : i32
// CHECK-NEXT: NumericLiteral : 0
$SHBuiltin.call(f, a);
// CHECK: Id 'f' {{.*}}
// CHECK-NEXT: ImplicitCheckedCast : i32
// CHECK-NEXT: Id 'a' [D:E:{{.*}}] : any
$SHBuiltin.call(f, -0);
// CHECK: Id 'f' {{.*}}
// CHECK-NEXT: ImplicitCheckedCast : i32
// CHECK-NEXT: NumericLiteral : 0
f.call(i);
// CHECK: Id 'call'
// CHECK-NEXT: Id 'i' [D:E:{{.*}}] : i32
