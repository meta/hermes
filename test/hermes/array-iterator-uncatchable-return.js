/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -O %s 2>&1 ) | %FileCheck %s

// Exceptions thrown by `return` are ignored when a loop over an array is left
// by an exception, but not if they are uncatchable.

Object.getPrototypeOf([][Symbol.iterator]()).return = function () {
  print('return');
  quit();
};

try {
  for (var x of [1, 2]) throw new Error('body');
} catch (e) {
  print('Caught:', e);
} finally {
  print('Finally');
}

// CHECK: return
// CHECK-NOT: Caught:
// CHECK-NOT: Finally
// CHECK: Uncaught QuitError: Quit
