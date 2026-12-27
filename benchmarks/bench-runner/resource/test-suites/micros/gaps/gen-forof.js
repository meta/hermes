/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// gen-forof: one value of a generator that yields 8 values, consumed with `for...of` (P = 8).
// EXPECT-LOOP-OPS: IteratorNext
if (typeof print === "undefined") globalThis.print = console.log;

const P = 8;
const PERIOD_SUM = 140;

function* gen(k) {
  const p = P;
  for (let m = 0; m < p; m++) yield m * k;
}


function kernel(n, k, mk) {
  "noinline";
  const p = P;
  let s = 0;
  for (let r = 0; r < n / p; r++) {
    for (const v of mk(k)) s += v;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("gen-forof: got " + got + ", expected " + expected);
}

function main() {
  const N = 3000000; // ITERATIONS
  for (let w = 0; w < 100; w++) check(P, kernel(P, 5, gen));
  const t0 = Date.now();
  const got = kernel(N, 5, gen);
  const t1 = Date.now();
  check(N, got);
  print("gen-forof: " + (t1 - t0));
}

main();
