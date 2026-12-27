/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// branch-bool: one `if (vals[j])` over booleans, numbers, objects and strings.
// EXPECT-LOOP-OPS: GetByVal JmpFalse
if (typeof print === "undefined") globalThis.print = console.log;

const P = 16;
const PERIOD_SUM = 9;

function buildValues() {
  return [
    true, false, 0, 1, NaN, -0, 2.5, {}, [], "", "x", "0", null, undefined,
    "abc" + P, 100,
  ];
}


function kernel(n, vals) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    if (vals[j]) s += 1;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("branch-bool: got " + got + ", expected " + expected);
}

function main() {
  const N = 24000000; // ITERATIONS
  const vals = buildValues();
  for (let w = 0; w < 100; w++) check(P, kernel(P, vals));
  const t0 = Date.now();
  const got = kernel(N, vals);
  const t1 = Date.now();
  check(N, got);
  print("branch-bool: " + (t1 - t0));
}

main();
