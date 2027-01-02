/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// The state of an async generator object is not visible, and the methods of
// %AsyncGeneratorPrototype% return a rejected promise if `this` is not an async
// generator.

async function* ag() {
  yield 1;
  yield 2;
}
var it = ag();
print(Reflect.ownKeys(it).length);
// CHECK-LABEL: 0

var AsyncGeneratorPrototype = Object.getPrototypeOf(it);
while (!Object.hasOwn(AsyncGeneratorPrototype, "next"))
  AsyncGeneratorPrototype = Object.getPrototypeOf(AsyncGeneratorPrototype);

(async function () {
  for (var method of ["next", "return", "throw"]) {
    for (var [name, thisArg] of [
      ["undefined", undefined],
      ["null", null],
      ["number", 1],
      ["symbol", Symbol()],
      ["object", {}],
      ["function", ag],
      ["sync generator", (function* () {})()],
      ["prototype", AsyncGeneratorPrototype],
      ["derived object", Object.create(it)],
      ["proxy", new Proxy(it, {})],
    ]) {
      var promise = AsyncGeneratorPrototype[method].call(thisArg, "arg");
      try {
        await promise;
        print("not rejected");
      } catch (e) {
        print(method, name, promise instanceof Promise, e.name);
      }
    }
  }
  // CHECK-NEXT: next undefined true TypeError
  // CHECK-NEXT: next null true TypeError
  // CHECK-NEXT: next number true TypeError
  // CHECK-NEXT: next symbol true TypeError
  // CHECK-NEXT: next object true TypeError
  // CHECK-NEXT: next function true TypeError
  // CHECK-NEXT: next sync generator true TypeError
  // CHECK-NEXT: next prototype true TypeError
  // CHECK-NEXT: next derived object true TypeError
  // CHECK-NEXT: next proxy true TypeError
  // CHECK-NEXT: return undefined true TypeError
  // CHECK-NEXT: return null true TypeError
  // CHECK-NEXT: return number true TypeError
  // CHECK-NEXT: return symbol true TypeError
  // CHECK-NEXT: return object true TypeError
  // CHECK-NEXT: return function true TypeError
  // CHECK-NEXT: return sync generator true TypeError
  // CHECK-NEXT: return prototype true TypeError
  // CHECK-NEXT: return derived object true TypeError
  // CHECK-NEXT: return proxy true TypeError
  // CHECK-NEXT: throw undefined true TypeError
  // CHECK-NEXT: throw null true TypeError
  // CHECK-NEXT: throw number true TypeError
  // CHECK-NEXT: throw symbol true TypeError
  // CHECK-NEXT: throw object true TypeError
  // CHECK-NEXT: throw function true TypeError
  // CHECK-NEXT: throw sync generator true TypeError
  // CHECK-NEXT: throw prototype true TypeError
  // CHECK-NEXT: throw derived object true TypeError
  // CHECK-NEXT: throw proxy true TypeError

  // The errors don't come from the global, which user code can replace.
  var OriginalTypeError = TypeError;
  globalThis.TypeError = function () { print("not called"); };
  for (var method of ["next", "return", "throw"]) {
    try {
      await AsyncGeneratorPrototype[method].call({});
    } catch (e) {
      print(method, e instanceof OriginalTypeError);
    }
  }
  // CHECK-NEXT: next true
  // CHECK-NEXT: return true
  // CHECK-NEXT: throw true
  for (var method of ["next", "return", "throw"]) {
    var delegating = (async function* () {
      yield* {
        [Symbol.asyncIterator]() { return this; },
        calls: 0,
        next() { return method != "next" && !this.calls++ ? {} : 1; },
        return() { return 1; },
        throw() { return 1; },
      };
    })();
    if (method != "next")
      await delegating.next();
    try {
      await delegating[method]();
    } catch (e) {
      print("yield*", method, e instanceof OriginalTypeError);
    }
  }
  // CHECK-NEXT: yield* next true
  // CHECK-NEXT: yield* return true
  // CHECK-NEXT: yield* throw true
  globalThis.TypeError = OriginalTypeError;

  // The internal helper that creates async generators is a global, but it can't
  // turn an existing object into one.
  var object = {};
  HermesAsyncIteratorsInternal._createAsyncGenerator(
    { next() { return { value: 1, done: true }; } }, object);
  try {
    await AsyncGeneratorPrototype.next.call(object);
    print("not rejected");
  } catch (e) {
    print("helper", e.name, Reflect.ownKeys(object).length);
  }
  // CHECK-NEXT: helper TypeError 0

  // The generator still works, also when the object is frozen.
  Object.freeze(it);
  print(JSON.stringify(await it.next()));
  // CHECK-NEXT: {"value":1,"done":false}
  print(JSON.stringify(await AsyncGeneratorPrototype.next.call(it)));
  // CHECK-NEXT: {"value":2,"done":false}

  // A request made while another one is pending is queued.
  var queued = ag();
  print(
    JSON.stringify(
      await Promise.all([queued.next(), queued.next(), queued.next()]),
    ),
  );
  // CHECK-NEXT: [{"value":1,"done":false},{"value":2,"done":false},{"done":true}]
})();
