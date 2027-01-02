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

// A return statement of an async generator awaits its operand before it leaves
// the enclosing `try` statements. The argument of return() is awaited where the
// generator is suspended.

// A thenable that prints when it's awaited.
function thenable(value) {
  return {
    then(resolve) {
      print("await", value);
      resolve(value);
    },
  };
}

// A promise that can't be awaited, because its `constructor` getter throws.
function broken(error) {
  return Object.defineProperty(Promise.resolve("not used"), "constructor", {
    get() { throw error; },
  });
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

async function* fulfilled() {
  try {
    return thenable(1);
  } finally {
    print("finally");
  }
}

async function* rejected() {
  try {
    try {
      return Promise.reject("error");
    } finally {
      print("inner finally");
    }
  } catch (e) {
    print("caught", e);
    return Promise.resolve("from catch");
  } finally {
    print("outer finally");
  }
}

async function* rejectedConstructor() {
  try {
    return broken("error");
  } catch (e) {
    print("caught", e);
    yield 1;
  }
}

async function* overridden() {
  for (var i = 0; i < 2; ++i) {
    try {
      return thenable(i);
    } finally {
      if (i == 0)
        continue;
      return thenable("override");
    }
  }
}

async function* operands() {
  switch (yield) {
    case 0: return yield thenable("yield");
    case 1: return await thenable("await");
    case 2: return yield* fulfilled();
    case 3: return (yield 1, await 2) + await 3;
  }
}

// Only the return statements of the async generator itself await.
async function* nested(
  a = () => { return Promise.resolve("a"); },
  b = function () { return Promise.resolve("b"); },
) {
  function declaration() { return Promise.resolve(); }
  var functions = [
    a,
    b,
    declaration,
    () => { return Promise.resolve(); },
    () => Promise.resolve(),
    { method() { return Promise.resolve(); } }.method,
    { get getter() { return () => Promise.resolve(); } }.getter,
    class { static method() { return Promise.resolve(); } }.method,
    async () => { return Promise.resolve(); },
    async function () { return Promise.resolve(); },
  ];
  function* generator() { return Promise.resolve(); }
  return functions.every((f) => { return f() instanceof Promise; }) &&
      generator().next().value instanceof Promise;
}

async function* suspended() {
  try {
    yield 1;
  } catch (e) {
    print("caught", e);
    yield 2;
  } finally {
    print("finally");
  }
}

// A yield* delegate that doesn't have the methods return() and throw().
async function* delegate() {
  try {
    yield* {
      [Symbol.asyncIterator]() { return this; },
      next() { return {value: 1, done: false}; },
    };
  } finally {
    print("finally");
  }
}

// If the argument of return() is rejected, the delegate gets a throw().
async function* delegateThrow() {
  return yield* {
    [Symbol.asyncIterator]() { return this; },
    next() { return {value: 1, done: false}; },
    return() { print("not called"); },
    throw(e) { print("throw", e); return {value: 2, done: true}; },
  };
}

(async function () {
  var next = ["next"];
  await run(fulfilled, next, next);
  // CHECK-LABEL: fulfilled
  // CHECK-NEXT: await 1
  // CHECK-NEXT: finally
  // CHECK-NEXT: next {"value":1,"done":true}
  // CHECK-NEXT: next {"done":true}

  await run(rejected, next, next);
  // CHECK-LABEL: rejected
  // CHECK-NEXT: inner finally
  // CHECK-NEXT: caught error
  // CHECK-NEXT: outer finally
  // CHECK-NEXT: next {"value":"from catch","done":true}
  // CHECK-NEXT: next {"done":true}

  await run(rejectedConstructor, next, next);
  // CHECK-LABEL: rejectedConstructor
  // CHECK-NEXT: caught error
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: next {"done":true}

  await run(overridden, next, next);
  // CHECK-LABEL: overridden
  // CHECK-NEXT: await 0
  // CHECK-NEXT: await 1
  // CHECK-NEXT: await override
  // CHECK-NEXT: next {"value":"override","done":true}
  // CHECK-NEXT: next {"done":true}

  await run(operands, next, ["next", 0], ["next", thenable("argument")]);
  // CHECK-LABEL: operands
  // CHECK-NEXT: next {"done":false}
  // CHECK-NEXT: await yield
  // CHECK-NEXT: next {"value":"yield","done":false}
  // CHECK-NEXT: await argument
  // CHECK-NEXT: next {"value":"argument","done":true}
  await run(operands, next, ["next", 1]);
  // CHECK-LABEL: operands
  // CHECK-NEXT: next {"done":false}
  // CHECK-NEXT: await await
  // CHECK-NEXT: next {"value":"await","done":true}
  await run(operands, next, ["next", 2]);
  // CHECK-LABEL: operands
  // CHECK-NEXT: next {"done":false}
  // CHECK-NEXT: await 1
  // CHECK-NEXT: finally
  // CHECK-NEXT: next {"value":1,"done":true}
  await run(operands, next, ["next", 3], next);
  // CHECK-LABEL: operands
  // CHECK-NEXT: next {"done":false}
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: next {"value":5,"done":true}

  await run(nested, next);
  // CHECK-LABEL: nested
  // CHECK-NEXT: next {"value":true,"done":true}

  // Not started.
  await run(suspended, ["return", thenable(3)], next);
  // CHECK-LABEL: suspended
  // CHECK-NEXT: await 3
  // CHECK-NEXT: return {"value":3,"done":true}
  // CHECK-NEXT: next {"done":true}
  await run(suspended, ["return", Promise.reject("error")], next);
  // CHECK-LABEL: suspended
  // CHECK-NEXT: return threw error
  // CHECK-NEXT: next {"done":true}

  // Suspended at `yield`.
  await run(suspended, next, ["return", thenable(3)], next);
  // CHECK-LABEL: suspended
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: await 3
  // CHECK-NEXT: finally
  // CHECK-NEXT: return {"value":3,"done":true}
  // CHECK-NEXT: next {"done":true}
  for (var argument of [Promise.reject("error"), broken("error")]) {
    await run(suspended, next, ["return", argument], next);
    // CHECK-LABEL: suspended
    // CHECK-NEXT: next {"value":1,"done":false}
    // CHECK-NEXT: caught error
    // CHECK-NEXT: return {"value":2,"done":false}
    // CHECK-NEXT: finally
    // CHECK-NEXT: next {"done":true}
    // CHECK-LABEL: suspended
    // CHECK-NEXT: next {"value":1,"done":false}
    // CHECK-NEXT: caught error
    // CHECK-NEXT: return {"value":2,"done":false}
    // CHECK-NEXT: finally
    // CHECK-NEXT: next {"done":true}
  }

  // Completed.
  await run(fulfilled, next, ["return", thenable(3)],
      ["return", Promise.reject("error")], ["return", broken("broken")], next);
  // CHECK-LABEL: fulfilled
  // CHECK-NEXT: await 1
  // CHECK-NEXT: finally
  // CHECK-NEXT: next {"value":1,"done":true}
  // CHECK-NEXT: await 3
  // CHECK-NEXT: return {"value":3,"done":true}
  // CHECK-NEXT: return threw error
  // CHECK-NEXT: return threw broken
  // CHECK-NEXT: next {"done":true}

  // Suspended at `yield*`. The specification awaits the argument twice if there
  // is no method to pass it to.
  await run(delegate, next, ["return", thenable(3)], next);
  // CHECK-LABEL: delegate
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: await 3
  // CHECK-NEXT: finally
  // CHECK-NEXT: return {"value":3,"done":true}
  // CHECK-NEXT: next {"done":true}
  await run(delegateThrow, next, ["return", Promise.reject("error")], next);
  // CHECK-LABEL: delegateThrow
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: throw error
  // CHECK-NEXT: return {"value":2,"done":true}
  // CHECK-NEXT: next {"done":true}

  // Requests that are made at the same time.
  print("queue");
  var it = suspended();
  var results = await Promise.allSettled([
    it.next(),
    it.return(thenable(3)),
    it.return(thenable(4)),
    it.next(),
    it.return(broken("broken")),
    it.throw("error"),
    it.return(5),
  ]);
  for (var result of results)
    print(JSON.stringify(result.value), result.reason);
  // CHECK-LABEL: queue
  // CHECK-NEXT: await 3
  // CHECK-NEXT: finally
  // CHECK-NEXT: await 4
  // CHECK-NEXT: {"value":1,"done":false} undefined
  // CHECK-NEXT: {"value":3,"done":true} undefined
  // CHECK-NEXT: {"value":4,"done":true} undefined
  // CHECK-NEXT: {"done":true} undefined
  // CHECK-NEXT: undefined broken
  // CHECK-NEXT: undefined error
  // CHECK-NEXT: {"value":5,"done":true} undefined
})();
