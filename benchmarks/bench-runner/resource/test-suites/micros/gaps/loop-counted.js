/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// loop-counted: one iteration of `for (let i = 0; i < n; i++) s += i & k`, k = 63.
// EXPECT-LOOP-OPS: BitAnd JLess
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 2016;


function kernel(n, k) {
  "noinline";
  let s = 0;
  for (let i = 0; i < n; i++) s += i & k;
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("loop-counted: got " + got + ", expected " + expected);
}

function main() {
  const N = 90000000; // ITERATIONS
  for (let w = 0; w < 100; w++) check(P, kernel(P, 63));
  const t0 = Date.now();
  const got = kernel(N, 63);
  const t1 = Date.now();
  check(N, got);
  print("loop-counted: " + (t1 - t0));
}

main();
