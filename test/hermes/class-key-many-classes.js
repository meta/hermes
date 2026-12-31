/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s

// Compile a class while many classes in one of its keys are added to the data
// structures of the compiler.

print("start");
// CHECK: start

let source = `return class {
  ["a"] = 1;
  [(${"class { [1] = 1; }, ".repeat(200)} "b")]() {}
  ["c"] = 1;
  static ["d"] = 1;
}`;
let Class = Function(source)();
print(Object.keys(new Class()), Object.keys(Class), typeof Class.prototype.b);
// CHECK-NEXT: a,c d function
