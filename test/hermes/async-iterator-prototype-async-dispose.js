/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s
"use strict";

// %AsyncIteratorPrototype%[Symbol.asyncDispose].

var AsyncIteratorPrototype = Object.getPrototypeOf(
  Object.getPrototypeOf(async function* () {}).prototype);
var dispose = AsyncIteratorPrototype[Symbol.asyncDispose];

print(JSON.stringify(Object.getOwnPropertyDescriptor(dispose, "name")));
// CHECK: {"value":"[Symbol.asyncDispose]","writable":false,"enumerable":false,"configurable":true}
print(JSON.stringify(Object.getOwnPropertyDescriptor(dispose, "length")));
// CHECK-NEXT: {"value":0,"writable":false,"enumerable":false,"configurable":true}
print(Object.getPrototypeOf(dispose) === Function.prototype);
// CHECK-NEXT: true

async function attempt(name, thisArg) {
  // This never throws synchronously.
  var promise = dispose.call(thisArg, 1);
  print(name, Object.getPrototypeOf(promise) === Promise.prototype);
  try {
    print("  resolved", await promise);
  } catch (e) {
    print("  rejected", e instanceof Error ? e.name : e);
  }
}

// Print how many ticks it takes until `promise` settles.
async function ticks(promise) {
  var settled = false;
  promise.then(() => { settled = true; });
  var n = 0;
  while (!settled) {
    n++;
    await undefined;
  }
  print("  ticks", n);
}

async function main() {
  await attempt("missing", {});
// CHECK-NEXT: missing true
// CHECK-NEXT:   resolved undefined
  await attempt("null", {return: null});
// CHECK-NEXT: null true
// CHECK-NEXT:   resolved undefined
  await attempt("value", {
    return() {
      print("return", arguments.length);
      return 1;
    },
  });
// CHECK-NEXT: return 0
// CHECK-NEXT: value true
// CHECK-NEXT:   resolved undefined
  await attempt("promise", {return: async () => 1});
// CHECK-NEXT: promise true
// CHECK-NEXT:   resolved undefined
  await attempt("rejected", {return: async () => { throw "async"; }});
// CHECK-NEXT: rejected true
// CHECK-NEXT:   rejected async
  await attempt("throws", {return() { throw "sync"; }});
// CHECK-NEXT: throws true
// CHECK-NEXT:   rejected sync
  await attempt("getter", {get return() { throw "getter"; }});
// CHECK-NEXT: getter true
// CHECK-NEXT:   rejected getter
  await attempt("not callable", {return: 1});
// CHECK-NEXT: not callable true
// CHECK-NEXT:   rejected TypeError
  await attempt("undefined this", undefined);
// CHECK-NEXT: undefined this true
// CHECK-NEXT:   rejected TypeError
  // Not Promise.resolve(), which always returns the same object in Hermes.
  var badConstructor = new Promise((resolve) => resolve());
  Object.defineProperty(badConstructor, "constructor", {
    get() { throw "constructor"; },
  });
  await attempt("constructor", {return: () => badConstructor});
// CHECK-NEXT: constructor true
// CHECK-NEXT:   rejected constructor

  // A missing `return` settles the promise at once, a native promise or other
  // value is awaited for one tick, and a thenable for one more.
  print("timing");
  await ticks(dispose.call({}));
  await ticks(dispose.call({return() {}}));
  await ticks(dispose.call({return: async () => {}}));
  await ticks(dispose.call({return: () => ({then(f) { f(); }})}));
// CHECK-NEXT: timing
// CHECK-NEXT:   ticks 1
// CHECK-NEXT:   ticks 2
// CHECK-NEXT:   ticks 2
// CHECK-NEXT:   ticks 3

  // It closes an async generator, after its `finally` block has run.
  async function* gen() {
    try {
      yield 1;
    } finally {
      await undefined;
      print("finally");
    }
  }
  var it = gen();
  await it.next();
  print(await it[Symbol.asyncDispose]());
  print((await it.next()).done);
// CHECK-NEXT: finally
// CHECK-NEXT: undefined
// CHECK-NEXT: true

  // It doesn't use the methods that user code can replace.
  Promise.resolve = Promise.prototype.then = Function.prototype.call =
    function () { print("replaced"); };
  var it2 = {__proto__: AsyncIteratorPrototype, async return() {}};
  print(await it2[Symbol.asyncDispose]());
// CHECK-NEXT: undefined

  // An async function can't check this one, because it wouldn't be resumed.
  var generatorPrototype = Object.getPrototypeOf(function* () {}).prototype;
  var next = generatorPrototype.next;
  generatorPrototype.next = function () { print("replaced"); };
  var it3 = {__proto__: AsyncIteratorPrototype, return() { print("return"); }};
  var promise = it3[Symbol.asyncDispose]();
  generatorPrototype.next = next;
  print(await promise);
// CHECK-NEXT: return
// CHECK-NEXT: undefined
}
main().then(() => {}, print);
