/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping=false -exec %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %shermes -Xes6-block-scoping=false -Wx,--,-Xes6-block-scoping -exec %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %shermes -Xes6-block-scoping=false -Wx,-Xes6-block-scoping -exec %s | %FileCheck --match-full-lines --check-prefix=MIXED %s

// Code that is compiled when the program runs has the same block scoping as the
// program, unless the arguments for the runtime say otherwise.

var functions = [];
for (let i = 0; i < 3; i++) functions.push(() => i);
print("program", functions[0]());
print("Function", Function(`
  var functions = [];
  for (let i = 0; i < 3; i++) functions.push(() => i);
  return functions[0]();
`)());
// CHECK: program 0
// CHECK-NEXT: Function 0
// OFF: program 3
// OFF-NEXT: Function 3
// MIXED: program 3
// MIXED-NEXT: Function 0
