/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// An await that fails before it starts must throw at that point in an async
// generator. It used to complete the generator without running its `catch` and
// `finally` blocks.

// A promise that can't be awaited, because its `constructor` getter throws.
function broken(error) {
  var promise = Promise.resolve("not used");
  Object.defineProperty(promise, "constructor", {
    get() { throw error; },
  });
  return promise;
}

// Call each [method, argument] of `ops` on a new generator from `gen`.
async function run(gen, ...ops) {
  print(gen.name);
  var it = gen();
  for (var [method, arg] of ops) {
    try {
      print(method, JSON.stringify(await it[method](arg)));
    } catch (e) {
      print(method, "threw", e);
    }
  }
}

async function* awaitIt() {
  try {
    await broken("await error");
  } catch (e) {
    print("caught", e);
    yield 1;
  } finally {
    print("finally", await 2);
  }
}

async function* yieldIt() {
  try {
    yield broken("yield error");
  } catch (e) {
    print("caught", e);
    yield 1;
  } finally {
    print("finally", await 2);
  }
}

async function* uncaught() {
  try {
    await broken("uncaught error");
  } finally {
    print("finally", await 2);
  }
}

// The result of a method of the delegate can't be awaited.
async function* delegate() {
  try {
    yield* {
      [Symbol.asyncIterator]() { return this; },
      next() { return broken("next error"); },
    };
  } catch (e) {
    print("caught", e);
    try {
      yield* {
        [Symbol.asyncIterator]() { return this; },
        next() { return {value: "delegate", done: false}; },
        return() { return broken("return error"); },
      };
    } catch (e) {
      print("caught", e);
      yield 1;
    }
  }
}

// The same with a value from a sync iterator.
async function* syncDelegate() {
  try {
    yield* [broken("value error")];
  } catch (e) {
    print("caught", e);
    yield 1;
  }
}

async function* returnIt() {
  try {
    return broken("return error");
  } finally {
    print("finally", await 2);
  }
}

// An own `then` of a promise isn't used, as in async functions.
async function* ownThen() {
  var promise = Promise.resolve(1);
  promise.then = function () { print("not called"); };
  yield promise;
  yield await promise;
}

async function* manyFailures() {
  var failures = 0;
  for (var i = 0; i < 20000; ++i) {
    try {
      if (i % 2)
        await broken(i);
      else
        yield broken(i);
    } catch (e) {
      if (e === i)
        ++failures;
    }
  }
  yield failures;
}

async function* completed() {}

(async function () {
  var next = ["next"];
  await run(awaitIt, next, next, next);
  // CHECK-LABEL: awaitIt
  // CHECK-NEXT: caught await error
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: finally 2
  // CHECK-NEXT: next {"done":true}
  // CHECK-NEXT: next {"done":true}

  await run(yieldIt, next, next, next);
  // CHECK-LABEL: yieldIt
  // CHECK-NEXT: caught yield error
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: finally 2
  // CHECK-NEXT: next {"done":true}
  // CHECK-NEXT: next {"done":true}

  await run(uncaught, next, next);
  // CHECK-LABEL: uncaught
  // CHECK-NEXT: finally 2
  // CHECK-NEXT: next threw uncaught error
  // CHECK-NEXT: next {"done":true}

  await run(delegate, next, ["return"], next);
  // CHECK-LABEL: delegate
  // CHECK-NEXT: caught next error
  // CHECK-NEXT: next {"value":"delegate","done":false}
  // CHECK-NEXT: caught return error
  // CHECK-NEXT: return {"value":1,"done":false}
  // CHECK-NEXT: next {"done":true}

  await run(syncDelegate, next, next);
  // CHECK-LABEL: syncDelegate
  // CHECK-NEXT: caught value error
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: next {"done":true}

  await run(returnIt, next, next);
  // CHECK-LABEL: returnIt
  // CHECK-NEXT: finally 2
  // CHECK-NEXT: next threw return error
  // CHECK-NEXT: next {"done":true}

  await run(ownThen, next, next, next);
  // CHECK-LABEL: ownThen
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: next {"done":true}

  // Neither failed awaits nor failed requests use up the native stack.
  await run(manyFailures, next, next);
  // CHECK-LABEL: manyFailures
  // CHECK-NEXT: next {"value":20000,"done":false}
  // CHECK-NEXT: next {"done":true}

  var it = completed();
  // This one stays pending, so that the others are queued.
  it.return();
  var requests = [];
  for (var i = 0; i < 20000; ++i)
    requests.push(it.throw(i));
  for (var i = 0; i < 20000; ++i)
    requests.push(it.return(broken(i)));
  requests.push(it.next());
  var results = await Promise.allSettled(requests);
  print(results.filter((r, i) => r.reason === i % 20000).length);
  // CHECK-NEXT: 40000
  print(JSON.stringify(results[40000]));
  // CHECK-NEXT: {"status":"fulfilled","value":{"done":true}}
})();
