/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -Xdump-functions=main -dump-ir %s | %FileCheck --match-full-lines %s

// In an IR signature a parameter is optional iff it is omittable: declared
// optional, or of a type that includes undefined (void-union, nullable, any,
// mixed). The parameter type stays as written.

function main(): void {
  function f(x: number | void): void {}
  function g(x?: number): void {}
  function h(x: any): void {}
  function k(x: ?number): void {}
  function m(x: mixed, y: number): void {}
}
main();

// CHECK-LABEL: function main(): undefined [typed]
// CHECK: {{.*}} = CreateFunctionInst {{.*}}, %f(): functionCode((undefined|number=) => undefined)
// CHECK: {{.*}} = CreateFunctionInst {{.*}}, %g(): functionCode((number=) => undefined)
// CHECK: {{.*}} = CreateFunctionInst {{.*}}, %h(): functionCode((any=) => undefined)
// CHECK: {{.*}} = CreateFunctionInst {{.*}}, %k(): functionCode((undefined|null|number=) => undefined)
// CHECK: {{.*}} = CreateFunctionInst {{.*}}, %m(): functionCode((any=, number) => undefined)
