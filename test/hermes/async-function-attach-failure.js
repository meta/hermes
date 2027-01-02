/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// A promise keeps its state in ordinary properties, so `await` can't attach a
// reaction to it if it is frozen, for example. That must throw an error at the
// `await`, and the function must still be resumed exactly once by each of the
// awaits that follow.

function frozen() {
  return Object.freeze(new Promise(() => {}));
}

// The reaction is attached before the error is thrown, and `resolve` runs it.
var resolve;
function throwingSetter() {
  var promise = new Promise((r) => { resolve = r; });
  var hasThrown = false;
  Object.keys(promise).forEach((key) => {
    var value = promise[key];
    Object.defineProperty(promise, key, {
      get() { return value; },
      set(newValue) {
        value = newValue;
        if (!hasThrown && newValue !== null && typeof newValue === "object") {
          hasThrown = true;
          throw new Error("setter");
        }
      },
    });
  });
  return promise;
}

function throwingPush() {
  var promise = new Promise((r) => { resolve = r; });
  // Only the third reaction is added with push().
  promise.then(() => {});
  promise.then(() => {});
  var push = Array.prototype.push;
  Array.prototype.push = function (value) {
    Array.prototype.push = push;
    this.push(value);
    throw new Error("push");
  };
  return promise;
}

async function later(value) {
  for (var i = 0; i < 10; ++i)
    await null;
  return value;
}

async function asyncFunction(makePromise) {
  try {
    try {
      print("not reached", await makePromise());
    } catch (e) {
      print("caught", e.name);
      print(await later("in catch"));
      throw "error";
    } finally {
      print(await later("in finally"));
    }
  } catch (e) {
    print("caught", e);
  }
  return await later("result");
}

async function* asyncGenerator(makePromise) {
  try {
    try {
      print("not reached", await makePromise());
    } catch (e) {
      print("caught", e.name);
      print(await later("in catch"));
      throw "error";
    } finally {
      print(await later("in finally"));
    }
  } catch (e) {
    print("caught", e);
  }
  yield await later("result");
}

async function uncaught() {
  try {
    await frozen();
  } finally {
    print(await later("in finally"));
  }
}

async function manyFailures() {
  var promise = frozen();
  var failures = 0;
  for (var i = 0; i < 20000; ++i) {
    try {
      await promise;
    } catch (e) {
      ++failures;
    }
  }
  return failures;
}

(async function () {
  for (var makePromise of [frozen, throwingSetter, throwingPush]) {
    resolve = () => {};
    print(makePromise.name);
    var result = asyncFunction(makePromise);
    resolve("stale");
    print(await result);
    result = asyncGenerator(makePromise).next();
    resolve("stale");
    print(JSON.stringify(await result));
  }
  // CHECK-LABEL: frozen
  // CHECK-NEXT: caught TypeError
  // CHECK-NEXT: in catch
  // CHECK-NEXT: in finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: result
  // CHECK-NEXT: caught TypeError
  // CHECK-NEXT: in catch
  // CHECK-NEXT: in finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: {"value":"result","done":false}
  // CHECK-LABEL: throwingSetter
  // CHECK-NEXT: caught Error
  // CHECK-NEXT: in catch
  // CHECK-NEXT: in finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: result
  // CHECK-NEXT: caught Error
  // CHECK-NEXT: in catch
  // CHECK-NEXT: in finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: {"value":"result","done":false}
  // CHECK-LABEL: throwingPush
  // CHECK-NEXT: caught Error
  // CHECK-NEXT: in catch
  // CHECK-NEXT: in finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: result
  // CHECK-NEXT: caught Error
  // CHECK-NEXT: in catch
  // CHECK-NEXT: in finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: {"value":"result","done":false}

  await uncaught().catch((e) => { print("rejected", e.name); });
  // CHECK-NEXT: in finally
  // CHECK-NEXT: rejected TypeError

  // Failures don't use up the native stack.
  print(await manyFailures());
  // CHECK-NEXT: 20000
})();
