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
// RUN: %shermes -Xasync-generators -exec %s -Wx,-Xasync-generators | %FileCheck --match-full-lines %s

// Async generators are transformed wherever they appear: in the parameters of
// other functions, in arrow functions, and in the operands of await and yield.
// Arrow functions inside them keep their own await.

function param(a = async function* () { yield 1; await 2; yield 3; }) {
  return a;
}
var arrowParam = (a = async function* () { yield await 4; }) => a;
class A {
  async *m(a = async function* () { yield 5; }) {
    yield* a();
  }
}
async function asyncParam(a = async function* () { yield 6; }) {
  return a;
}
function* syncGen() {
  yield async function* () { yield 7; };
}

// Arrow functions in an async generator.
async function* arrows() {
  var asyncArrow = async () => { await 1; return "async arrow"; };
  yield await asyncArrow();
  var asyncExpression = async () => await "async expression";
  yield asyncExpression();
  var plain = () => this + arguments[0];
  yield plain();
  var asyncDefault = async (x = async () => await "default") => await x();
  yield await asyncDefault();
  // The await after the arrow functions belongs to the generator again.
  yield (await "after") + "!";
  var nested = () => async function* () { yield await "nested"; };
  yield* nested()();
}

// Functions and awaits in operands.
async function* operands() {
  yield await (async () => await "in await")();
  await (async function* () { yield await 1; })().next();
  yield (await "a") + (await "b");
  yield await Promise.resolve(await "await in await");
  yield* await (async function* () { yield await "delegate"; })();
  yield [await "c", yield await "d"].length;
}
async function asyncOperand() {
  return (await (async function* () { yield await "async"; })().next()).value;
}

async function collect(iterable) {
  var values = [];
  for await (var value of iterable) values.push(value);
  return values.join(", ");
}

// An arrow function's parameters can't use the generator's await or yield.
for (var source of [
  "(a = await 1) => a",
  "async (a = await 1) => a",
  "(a = yield) => a",
]) {
  try {
    (0, eval)("(async function* () { " + source + " })");
    print("no error");
  } catch (e) {
    print(e.name);
  }
}
// CHECK: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError

(async function () {
  print(await collect(param()()));
// CHECK-NEXT: 1, 3
  print(await collect(arrowParam()()));
// CHECK-NEXT: 4
  print(await collect(new A().m()));
// CHECK-NEXT: 5
  print(await collect((await asyncParam())()));
// CHECK-NEXT: 6
  print(await collect(syncGen().next().value()));
// CHECK-NEXT: 7
  print(await collect(arrows.call("this", " args")));
// CHECK-NEXT: async arrow, async expression, this args, default, after!, nested
  print(await collect(operands()));
// CHECK-NEXT: in await, ab, await in await, delegate, d, 2
  print(await asyncOperand());
// CHECK-NEXT: async
})().catch((e) => print("FAILED", e));
