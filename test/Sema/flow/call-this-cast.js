/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema -fno-std-globals %s | %FileCheck --match-full-lines %s

'use strict';

// The type of the 'this' that a function declares is the expected type of the
// explicit 'this' of a call. It gets a checked cast if it needs one.

function number(this: number): void {}
function object(this: {x: ?number}): void {}
function none(): void {}
let a: any = 1;

// CHECK: Id 'number' [D:E:{{.*}}] : %function.{{[0-9]+}}
number.call(a);
// CHECK: Id 'call'
// CHECK-NEXT: ImplicitCheckedCast : number
// CHECK-NEXT: Id 'a' [D:E:{{.*}}] : any
$SHBuiltin.call(number, a);
// CHECK: ImplicitCheckedCast : number
// CHECK-NEXT: Id 'a' [D:E:{{.*}}] : any

// These need none.
number.call(1);
// CHECK: Id 'call'
// CHECK-NEXT: NumericLiteral : 1
none.call(a);
// CHECK: Id 'call'
// CHECK-NEXT: Id 'a' [D:E:{{.*}}] : any

// The type of the object comes from the function.
object.call({x: 1});
// CHECK: Id 'call'
// CHECK-NEXT: ObjectExpression : %object.{{[0-9]+}}
$SHBuiltin.call(object, {x: 1});
// CHECK: ObjectExpression : %object.{{[0-9]+}}
