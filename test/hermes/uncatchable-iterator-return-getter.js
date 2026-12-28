/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -O %s 2>&1 ) | %FileCheck %s

// An uncatchable exception thrown by getting `return` of an iterator is not
// replaced by the exception because of which the iterator is closed.

var iterable = {
  [Symbol.iterator]() {
    return {
      next() { return {value: 1, done: false}; },
      get return() {
        print('get return');
        quit();
      },
    };
  },
};

try {
  Array.from(iterable, function () { throw new Error('map'); });
} catch (e) {
  print('Caught:', e);
} finally {
  print('Finally');
}

// CHECK: get return
// CHECK-NOT: Caught:
// CHECK-NOT: Finally
// CHECK: Uncaught QuitError: Quit
