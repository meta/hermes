/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -Xes6-proxy -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Xes6-proxy -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Xes6-proxy -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Xes6-proxy -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Xes6-proxy -Od -lazy %s | %FileCheck --match-full-lines %s

// The transformation of async generators adds references to an internal global
// to the body of the function. A `with` in the body must not intercept them.
var env = new Proxy({v: 1}, {
  has(target, key) {
    return key !== 'print';
  },
  get(target, key) {
    return target[key];
  },
});

async function* gen() {
  with (env) {
    await v;
    yield v;
    yield* [v, v];
  }
}

// The body of an async generator method gets `super` from the function around
// it, and the object of the `with` from a scope.
var method = {
  __proto__: {
    m() {
      return this.n;
    },
  },
  n: 2,
  async *g(env) {
    with (env) {
      yield super.m() + (await v);
    }
  },
};

// The object that was found is kept while the function is suspended. V8 resolves
// `x` after the `await`, and assigns to the variable.
async function suspended() {
  var o = {x: 1, y: 1};
  var x = 'outer', y = 'outer';
  with (o) {
    x = await (delete o.x, 2);
    for await (y of [3, 4]);
    var arrow = async () => [x, await y];
  }
  print(JSON.stringify(o), x, y, (await arrow()).join());
}

(async function () {
  for await (var x of gen()) print(x);
  for await (var x of method.g({v: 1})) print(x);
  await suspended();
})();

// CHECK: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 3
// CHECK-NEXT: {"y":4,"x":2} outer outer 2,4
