/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// The prototype of Math, which has a hidden class of its own (a single-owner
// class), is changed repeatedly. Fails if a change loses a property of Math, or
// if a property is looked up in a former prototype.

function main() {
  // Always the same read, so that it is cached for the previous prototype.
  function inherited(o) {
    return o.inherited;
  }

  const protos = [
    {inherited: "p0"},
    {inherited: "p1"},
    {other: 1, inherited: "p2"},
    {inherited: "p3"},
  ];
  for (let i = 0; i < protos.length; ++i) {
    Object.setPrototypeOf(Math, protos[i]);
    print(
        Math.abs(-1),
        inherited(Math),
        inherited(Math),
        Object.getPrototypeOf(Math) === protos[i],
        Reflect.ownKeys(Math).length);
  }
  Math.zzz = 1;
  print(Math.zzz, Math.abs(-1), inherited(Math), Reflect.ownKeys(Math).length);
}
main();

// 46 is the property count of Math, and 47 is one more. Update them together
// with the count of the BuiltinObjectScope in lib/VM/JSLib/Math.cpp.

// CHECK-LABEL: 1 p0 p0 true 46
// CHECK-NEXT: 1 p1 p1 true 46
// CHECK-NEXT: 1 p2 p2 true 46
// CHECK-NEXT: 1 p3 p3 true 46
// CHECK-NEXT: 1 1 p3 47
