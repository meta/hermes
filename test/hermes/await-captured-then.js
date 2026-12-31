/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xmicrotask-queue %s | %FileCheck --match-full-lines %s

// Await uses PerformPromiseThen, which does not look up `then`, so a patched
// Promise.prototype.then must not be called. The `then` of a thenable that
// is not a promise is still called.

var originalThen = Promise.prototype.then;
var patchedCalls = 0;
Promise.prototype.then = function (onFulfilled, onRejected) {
  patchedCalls++;
  return originalThen.call(this, onFulfilled, onRejected);
};

var thenableCalls = 0;
var thenable = {
  then: function (resolve) {
    thenableCalls++;
    resolve(3);
  },
};

(async function () {
  var a = await Promise.resolve(1);
  var b = await 2;
  var c = await thenable;
  print(a, b, c);
  print('patched then calls:', patchedCalls);
  print('thenable then calls:', thenableCalls);
})();
// CHECK: 1 2 3
// CHECK-NEXT: patched then calls: 0
// CHECK-NEXT: thenable then calls: 1
