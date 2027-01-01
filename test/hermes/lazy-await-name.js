/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -lazy -non-strict -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy -non-strict -Od %s | %FileCheck %s --match-full-lines

// `await` can't be a name in the parameters of an arrow function in async code.
// If the arrow function is lazy, the error is reported when it is called.
var await = 1;

function test(f) {
  try {
    var result = f();
    if (result instanceof Promise)
      result.then(x => print('no error', x), e => print(e.name));
    else
      print('no error', result);
  } catch (e) {
    print(e.name);
  }
}

test(async (x = ((y = await) => { return y; })()) => x);
test(async (x = ((await) => { return 1; })()) => x);
test(async function () {
  return ((x = {await}) => { return x.await; })();
});
test(() => {
  class C {
    static { this.x = ((x = {await}) => { return x.await; })(); }
  }
  return C.x;
});
// The body of the arrow function and other functions can use it.
test(async function () {
  return (() => { return {await}.await; })();
});
test(() => ((x = await) => { return x + 1; })());
test(async function () {
  return (function (x = await) { return x + 2; })();
});
// CHECK: SyntaxError
// CHECK-NEXT: no error 2
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: no error 1
// CHECK-NEXT: no error 3
