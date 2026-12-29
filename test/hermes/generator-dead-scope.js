/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xes6-block-scoping %s | %FileCheck --match-full-lines %s

// The scope of the loop body is only created in dead code. The code after the
// `yield` or `await` is reachable for the compiler, and still uses the variables
// of the scope. They used to be deleted together with it, and the compiler
// crashed.

function* gen(items) {
  yield 1;
  if (false) {
    for (let item of items) {
      print(() => item);
      yield 2;
      print(item);
      break;
    }
  }
  yield 3;
}

function* storeOnly(items) {
  yield 1;
  if (false) {
    for (let item of items) {
      print(() => item);
      yield 2;
      item = 7;
      break;
    }
  }
  yield 3;
}

async function asyncFunc(items) {
  await 1;
  if (false) {
    for (let item of items) {
      print(() => item);
      await 2;
      print(item);
      break;
    }
  }
  return 4;
}

print([...gen([])].join());
// CHECK: 1,3
print([...storeOnly([])].join());
// CHECK-NEXT: 1,3
asyncFunc([]).then(print);
// CHECK-NEXT: 4
