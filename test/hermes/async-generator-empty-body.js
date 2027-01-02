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

// An async generator with an empty body must return an async generator, like
// any other. It used to skip the wrapper and return a sync generator, whose
// next() returns a plain object.

async function* decl() {}
var expr = async function* () {};
var obj = {async *method() {}};
class C {
  async *method() {}
  static async *staticMethod() {}
}
async function* withParam(a = print("param initializer")) {}

(async function () {
  print("start");
  // CHECK-LABEL: start
  for (var f of [
    decl,
    expr,
    obj.method,
    C.prototype.method,
    C.staticMethod,
    withParam,
  ]) {
    var it = f();
    var p = it.next();
    print(
      p instanceof Promise,
      Symbol.iterator in it,
      typeof it[Symbol.asyncIterator],
      JSON.stringify(await p),
    );
    for await (var x of f()) print("unreachable");
  }
  // CHECK-NEXT: true false function {"done":true}
  // CHECK-NEXT: true false function {"done":true}
  // CHECK-NEXT: true false function {"done":true}
  // CHECK-NEXT: true false function {"done":true}
  // CHECK-NEXT: true false function {"done":true}
  // CHECK-NEXT: param initializer
  // CHECK-NEXT: true false function {"done":true}
  // CHECK-NEXT: param initializer

  print(JSON.stringify(await decl().return(1)));
  // CHECK-NEXT: {"value":1,"done":true}
  try {
    await decl().throw("thrown");
  } catch (e) {
    print("caught", e);
  }
  // CHECK-NEXT: caught thrown
})();
