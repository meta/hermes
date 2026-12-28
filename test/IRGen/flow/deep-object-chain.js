/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js && %hermesc -typed -O0 -dump-bytecode %t.js | %FileCheck --match-full-lines %s

// Generates a chain of 50000 distinct exact object types, the input of dz
// 01a2835a-3648, which overflowed the C++ stack when `FlowTypeLowering`
// lowered it by recursion. IRGen lowers `A50000` for the signature of `f`.
// The bytecode is dumped and not the IR: printing the types of `f`, or those of
// the variables, still recurses once per level, in `TypeContext::print`
// (dz 01a286fb-c895).

var n = 50000;
print('type A0 = number;');
for (var i = 1; i <= n; ++i)
  print('type A' + i + ' = {+tag: ' + i + ', +next: A' + (i - 1) + '};');
print('function f(x: A' + n + '): A' + n + ' { return x; }');
print('function g(): number { return 1; }');

// CHECK: Function<g>({{.*}}
// CHECK: {{ +}}LoadConstUInt8 {{.*}}
// CHECK-NEXT: {{ +}}Ret {{.*}}
