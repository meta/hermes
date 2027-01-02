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

// An error in a trap of a yielded proxy must not leave the request pending.
// (The specification doesn't call this trap at all, but the check whether the
// value is a promise does.)

var proxy = new Proxy({}, {
  getPrototypeOf() { throw "trap"; },
});

async function* first() {
  yield proxy;
}

async function* later() {
  await 0;
  try {
    yield proxy;
  } catch (e) {
    print("caught", e);
  }
  yield null;
  yield undefined;
}

async function* delegate() {
  yield* later();
}

(async function () {
  for (var gen of [first, later, delegate]) {
    print(gen.name);
    var it = gen();
    for (var i = 0; i < 3; ++i) {
      try {
        print(JSON.stringify(await it.next()));
      } catch (e) {
        print("threw", e);
      }
    }
  }
})();

// CHECK: first
// CHECK-NEXT: threw trap
// CHECK-NEXT: {"done":true}
// CHECK-NEXT: {"done":true}
// CHECK-NEXT: later
// CHECK-NEXT: caught trap
// CHECK-NEXT: {"value":null,"done":false}
// CHECK-NEXT: {"done":false}
// CHECK-NEXT: {"done":true}
// CHECK-NEXT: delegate
// CHECK-NEXT: caught trap
// CHECK-NEXT: {"value":null,"done":false}
// CHECK-NEXT: {"done":false}
// CHECK-NEXT: {"done":true}
