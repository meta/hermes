/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -direct-eval=0 %s | %FileCheck --match-full-lines %s

print("before");
try {
  eval("new super({}, {})");
} catch (e) {
  print(String(e));
}
print("after");

// CHECK: before
// CHECK-NEXT: SyntaxError: 1:5:Invalid expression encountered
// CHECK-NEXT: after
