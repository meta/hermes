/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s

// An async generator is converted to a regular generator, which is run by a
// driver (04-AsyncIterator.js). Check that this takes as many microtask ticks
// as the specification says.

async function* empty() {}
async function* returnNothing() { return; }
async function* returnUndefined() { return undefined; }
async function* returnValue() { return 1; }
async function* returnPromise() { return Promise.resolve(1); }
async function* returnAwait() { return await 1; }
async function* yieldValue() { yield 1; }
async function* yieldStar() {
  // The delegate has no return().
  yield* {
    [Symbol.asyncIterator]() { return this; },
    next() { return {value: 1, done: false}; },
  };
}
async function* yieldStarReturn() {
  yield* {
    [Symbol.asyncIterator]() { return this; },
    next() { return {value: 1, done: false}; },
    return(value) { return {value, done: true}; },
  };
}
async function* yieldStarSync() {
  // The delegate has no return().
  yield* {
    [Symbol.iterator]() { return this; },
    next() { return {value: 1, done: false}; },
  };
}

async function* yieldStarNextThrows() {
  yield* {
    [Symbol.asyncIterator]() { return this; },
    next() { throw 1; },
  };
}
async function* yieldStarReturnThrows() {
  yield* {
    [Symbol.asyncIterator]() { return this; },
    next() { return {value: 1, done: false}; },
    get return() { throw 1; },
  };
}
async function* yieldStarSyncNextThrows() {
  yield* {
    [Symbol.iterator]() { return this; },
    next() { throw 1; },
  };
}

// Call `methods` of a new generator from `gen` at once, and print the ticks
// after which the results are available.
async function run(gen, ...methods) {
  var it = gen();
  var tick = 0;
  var ticks = [];
  methods.forEach((method) => {
    it[method](1).then(
      () => { ticks.push(method + " " + tick); },
      () => { ticks.push(method + " throws " + tick); });
  });
  for (; tick < 10; ++tick)
    await null;
  print(gen.name + ":", ticks.join(", "));
}

(async function () {
  // There is no await.
  await run(empty, "next", "next");
  // CHECK: empty: next 0, next 0
  await run(returnNothing, "next", "next");
  // CHECK-NEXT: returnNothing: next 0, next 0

  // The operand is awaited.
  await run(returnUndefined, "next", "next");
  // CHECK-NEXT: returnUndefined: next 1, next 1
  await run(returnValue, "next", "next");
  // CHECK-NEXT: returnValue: next 1, next 1
  await run(returnPromise, "next", "next");
  // CHECK-NEXT: returnPromise: next 1, next 1
  await run(returnAwait, "next", "next");
  // CHECK-NEXT: returnAwait: next 2, next 2
  await run(yieldValue, "next", "next");
  // CHECK-NEXT: yieldValue: next 1, next 1

  // The argument of return() is awaited once, whether or not the generator has
  // started or is completed.
  await run(yieldValue, "return", "next");
  // CHECK-NEXT: yieldValue: return 1, next 1
  await run(yieldValue, "next", "return", "return");
  // CHECK-NEXT: yieldValue: next 1, return 2, return 3

  // Then the result of the delegate is awaited, or the argument again if there
  // is no return().
  await run(yieldStar, "next", "return");
  // CHECK-NEXT: yieldStar: next 1, return 3
  await run(yieldStarReturn, "next", "return");
  // CHECK-NEXT: yieldStarReturn: next 1, return 3
  await run(yieldStarSync, "next", "return");
  // CHECK-NEXT: yieldStarSync: next 2, return 4

  // An error from calling an async delegate isn't awaited. A sync delegate is
  // wrapped in an async iterator, which rejects a promise instead.
  await run(yieldStarNextThrows, "next");
  // CHECK-NEXT: yieldStarNextThrows: next throws 0
  await run(yieldStar, "next", "throw");
  // CHECK-NEXT: yieldStar: next 1, throw throws 1
  await run(yieldStarReturnThrows, "next", "return");
  // CHECK-NEXT: yieldStarReturnThrows: next 1, return throws 2
  await run(yieldStarSyncNextThrows, "next");
  // CHECK-NEXT: yieldStarSyncNextThrows: next throws 1

  // A for-await loop.
  var log = [];
  Promise.resolve()
    .then(() => { log.push("tick 1"); })
    .then(() => { log.push("tick 2"); })
    .then(() => { log.push("tick 3"); })
    .then(() => { log.push("tick 4"); });
  for await (var x of yieldValue())
    log.push("got " + x);
  log.push("end");
  print(log.join(", "));
  // CHECK-NEXT: tick 1, tick 2, got 1, tick 3, end
})();
