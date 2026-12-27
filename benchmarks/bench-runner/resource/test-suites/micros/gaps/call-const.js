/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// call-const: one call `f(j)` of a captured const closure `f = makeAdder(k)`.
// EXPECT-LOOP-OPS: Call2 LoadFromEnvironment
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 2208;

function makeAdder(k) {
  "noinline";
  return function (x) {
    "noinline";
    return x + k;
  };
}



function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("call-const: got " + got + ", expected " + expected);
}

function main() {
  const N = 15000000; // ITERATIONS
  const f = makeAdder(3);
  function kernel(n) {
    "noinline";
    const p = P;
    let s = 0;
    for (let i = 0; i < n; i++) {
      const j = i % p;
      s += f(j);
    }
    return s;
  }
  for (let w = 0; w < 100; w++) check(P, kernel(P));
  const t0 = Date.now();
  const got = kernel(N);
  const t1 = Date.now();
  check(N, got);
  print("call-const: " + (t1 - t0));
}

main();
