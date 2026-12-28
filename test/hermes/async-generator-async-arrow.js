/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s

// An `await` inside an async arrow function belongs to the arrow, even when
// the arrow is nested in an async generator. The transform must not rewrite
// it into a `yield`, which the compiler rejected with
// "'yield' not in a generator function".

async function* gen() {
  const read = async () => await 1;
  yield read;
  const readBlock = async (x) => {
    return (await x) + 1;
  };
  yield readBlock(2);
  const makeGen = () => async function* () {
    yield await 4;
  };
  for await (const v of makeGen()()) {
    yield v;
  }
}

(async function () {
  const values = [];
  for await (const v of gen()) {
    values.push(typeof v === 'function' ? await v() : v);
  }
  print(values.join(','));
})();
// CHECK: 1,3,4
