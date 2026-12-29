/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -Od -lazy %s | %FileCheck --match-full-lines %s

// Every execution of a `with` in a loop has its own object, and its own
// variables declared in the body.

(function () {
  var fns = [];
  for (let i = 0; i < 2; ++i) {
    with ({x: i}) {
      let n = 10 * i;
      fns.push(function () {
        return [i, x, n++];
      });
    }
  }
  fns[0]();
  print(JSON.stringify(fns.map(f => f())));
})();
// CHECK: {{\[\[}}0,0,1],[1,1,10{{\]\]}}
