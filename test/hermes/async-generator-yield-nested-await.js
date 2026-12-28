/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s

// An `await` nested anywhere inside the operand of a `yield` must be
// transformed like any other `await` in the async generator body. Previously
// the operand of `yield` (or of `yield await`) was not visited as a node, so
// the compiler reported "'await' not in an async function".

function id(x) {
  return x;
}

async function* gen() {
  yield [await 1];
  yield id(await Promise.resolve(2));
  yield 0 + await 3;
  yield {value: await 4};
  yield `${await 5}`;
  yield (await 6) + (await 7);
  yield JSON.parse(await Promise.resolve('[8]'));
  yield await id(await 9);
  yield await await 10;
  // This await belongs to the arrow, not to the generator.
  yield (async () => await 11)();
}

(async function () {
  for await (const v of gen()) {
    print(JSON.stringify(v));
  }
})();
// CHECK: [1]
// CHECK-NEXT: 2
// CHECK-NEXT: 3
// CHECK-NEXT: {"value":4}
// CHECK-NEXT: "5"
// CHECK-NEXT: 13
// CHECK-NEXT: [8]
// CHECK-NEXT: 9
// CHECK-NEXT: 10
// CHECK-NEXT: 11
