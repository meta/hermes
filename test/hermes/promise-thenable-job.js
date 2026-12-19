/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xmicrotask-queue %s | %FileCheck --match-full-lines %s

// Resolving a promise with a thenable that is not a native promise calls its
// `then` from a later job, not synchronously.

var log = [];
var thenable = {
  then(resolve) {
    log.push('then');
    resolve(1);
  },
};
Promise.resolve(thenable).then(v => log.push('resolve:' + v));
log.push('after Promise.resolve');
new Promise(resolve => resolve(thenable)).then(v => log.push('ctor:' + v));
log.push('after new Promise');
print(log.join(','));
// CHECK: after Promise.resolve,after new Promise

// `then` is looked up synchronously.
var getterRan = false;
Promise.resolve({
  get then() {
    getterRan = true;
  },
});
print(getterRan);
// CHECK-NEXT: true

// The promise exists by the time `then` runs, so resolving it with itself is
// detected.
var P;
P = Promise.resolve({
  then(resolve) {
    resolve(P);
  },
});
P.then(
  v => print('fulfilled', v),
  e => print('rejected', e.name),
);

// The same through a resolve function.
var Q = new Promise(resolve =>
  resolve({
    then(res) {
      res(Q);
    },
  }),
);
Q.then(
  v => print('fulfilled', v),
  e => print('rejected', e.name),
);

// A `then` that throws rejects the promise from the job.
Promise.resolve({
  then() {
    throw new Error('then threw');
  },
}).catch(e => print('caught', e.message));

// An async function that returns a thenable.
(async function () {
  return {
    then(resolve) {
      resolve('returned');
    },
  };
})().then(v => print('async', v));

// A deep chain of thenables unwinds one job per level instead of recursing.
function chain(n) {
  return {
    then(resolve) {
      resolve(n === 0 ? 'end' : chain(n - 1));
    },
  };
}
(async function () {
  print('await', await chain(20000));
})();

setTimeout(() => print(log.join(',')), 0);
// CHECK-NEXT: rejected TypeError
// CHECK-NEXT: rejected TypeError
// CHECK-NEXT: caught then threw
// CHECK-NEXT: async returned
// CHECK-NEXT: await end
// CHECK-NEXT: after Promise.resolve,after new Promise,then,then,resolve:1,ctor:1
