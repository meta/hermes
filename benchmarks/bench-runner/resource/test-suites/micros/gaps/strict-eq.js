/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// strict-eq: one pair `a[j] === b[j]` and `a[j] !== b[j]`, taken branches counted.
// EXPECT-LOOP-OPS: JStrictEqual JStrictNotEqual
if (typeof print === "undefined") globalThis.print = console.log;

const P = 128;
const PERIOD_SUM = 233;

function buildValues() {
  const o1 = {};
  const o2 = {};
  const vals = [
    0, 1, NaN, -0, 1.5, "ab", "cd", undefined, o1, o2, null, true, false, 0, "ab",
    o1,
  ];
  vals[5] = String.fromCharCode(97) + "b";
  vals[14] = "a" + String.fromCharCode(98);
  vals[13] = 1 - 1;
  return vals;
}

function buildPair(vals, shift) {
  const out = [];
  for (let j = 0; j < P; j++) out.push(vals[(j + shift[j >> 4]) % 16]);
  return out;
}


function kernel(n, a, b) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    if (a[j] === b[j]) s += 1;
    if (a[j] !== b[j]) s += 2;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("strict-eq: got " + got + ", expected " + expected);
}

function main() {
  const N = 18000000; // ITERATIONS
  const vals = buildValues();
  const a = buildPair(vals, [0, 0, 0, 0, 0, 0, 0, 0]);
  const b = buildPair(vals, [0, 9, 7, 3, 13, 1, 5, 11]);
  for (let w = 0; w < 100; w++) check(P, kernel(P, a, b));
  const t0 = Date.now();
  const got = kernel(N, a, b);
  const t1 = Date.now();
  check(N, got);
  print("strict-eq: " + (t1 - t0));
}

main();
