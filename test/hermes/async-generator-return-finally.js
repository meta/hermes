/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// return() must run the whole `finally` block, also after an `await` or a
// `yield*` in it. It used to resume the generator with another return() when
// the awaited value was ready, which abandoned the block at that point.

async function* inner() {
  try {
    yield "inner 1";
  } finally {
    print("inner finally");
    await 0;
    print("inner end");
  }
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

async function* awaitInFinally() {
  try {
    try {
      yield 1;
    } finally {
      print(await "a");
      print(await "b");
    }
  } finally {
    print(await "outer");
  }
}

async function* rejectedAwait() {
  try {
    yield 1;
  } finally {
    try {
      await Promise.reject("rejected");
    } catch (e) {
      print("caught", e);
    }
    yield 2;
    print("end");
  }
}

async function* returnOverride() {
  try {
    yield 1;
  } finally {
    await 0;
    return "override";
  }
}

async function* forAwait() {
  try {
    yield 1;
  } finally {
    for await (var x of ["x", "y"]) print(x);
    print("end");
  }
}

// yield* as the first thing in `finally`, with a delegate that is done at once.
async function* emptyDelegateInFinally() {
  try {
    yield 1;
  } finally {
    yield* [];
    print("after yield*");
  }
}

async function* delegateInFinally() {
  try {
    yield 1;
  } finally {
    yield* inner();
    print("after yield*");
  }
}

// return() forwarded to the delegate still completes the outer generator.
async function* delegate() {
  try {
    yield* inner();
    print("unreachable");
  } finally {
    await 0;
    print("outer end");
  }
}

(async function () {
  var next = ["next"];
  var ret = ["return", 7];
  await run(awaitInFinally, next, ret, next);
  // CHECK-LABEL: awaitInFinally
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: a
  // CHECK-NEXT: b
  // CHECK-NEXT: outer
  // CHECK-NEXT: return {"value":7,"done":true}
  // CHECK-NEXT: next {"done":true}

  await run(rejectedAwait, next, ret, next, next);
  // CHECK-LABEL: rejectedAwait
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: caught rejected
  // CHECK-NEXT: return {"value":2,"done":false}
  // CHECK-NEXT: end
  // CHECK-NEXT: next {"value":7,"done":true}
  // CHECK-NEXT: next {"done":true}

  await run(returnOverride, next, ret);
  // CHECK-LABEL: returnOverride
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: return {"value":"override","done":true}

  await run(forAwait, next, ret);
  // CHECK-LABEL: forAwait
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: x
  // CHECK-NEXT: y
  // CHECK-NEXT: end
  // CHECK-NEXT: return {"value":7,"done":true}

  await run(emptyDelegateInFinally, next, ret);
  // CHECK-LABEL: emptyDelegateInFinally
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: after yield*
  // CHECK-NEXT: return {"value":7,"done":true}

  await run(delegateInFinally, next, ret, next);
  // CHECK-LABEL: delegateInFinally
  // CHECK-NEXT: next {"value":1,"done":false}
  // CHECK-NEXT: return {"value":"inner 1","done":false}
  // CHECK-NEXT: inner finally
  // CHECK-NEXT: inner end
  // CHECK-NEXT: after yield*
  // CHECK-NEXT: next {"value":7,"done":true}

  await run(delegate, next, ret, next);
  // CHECK-LABEL: delegate
  // CHECK-NEXT: next {"value":"inner 1","done":false}
  // CHECK-NEXT: inner finally
  // CHECK-NEXT: inner end
  // CHECK-NEXT: outer end
  // CHECK-NEXT: return {"value":7,"done":true}
  // CHECK-NEXT: next {"done":true}

  await run(delegate, next, ["throw", "error"], next);
  // CHECK-LABEL: delegate
  // CHECK-NEXT: next {"value":"inner 1","done":false}
  // CHECK-NEXT: inner finally
  // CHECK-NEXT: inner end
  // CHECK-NEXT: outer end
  // CHECK-NEXT: throw threw error
  // CHECK-NEXT: next {"done":true}
})();
