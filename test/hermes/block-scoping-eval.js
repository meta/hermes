/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s
// RUN: %hermes -direct-eval=0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %hermes -direct-eval=0 -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=OFF %s

// Code that is compiled at runtime has the same block scoping.

var body = "let fs = []; for (let i = 0; i < 3; i++) fs.push(() => i);";
print(new Function(body + "return fs.map(f => f()).join();")());
print((0, eval)("(function () {" + body + "return fs; })()").map(f => f()).join());
// CHECK:0,1,2
// CHECK-NEXT:0,1,2
// OFF:3,3,3
// OFF-NEXT:3,3,3
