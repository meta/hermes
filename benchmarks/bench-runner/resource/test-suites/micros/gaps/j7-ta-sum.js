/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// j7-ta-sum: one element of `for (let i = 0; i < a.length; i++) s += a[i]`
// over a 4096-element Uint8Array.
// EXPECT-LOOP-OPS: GetById:"length" GetByVal
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4096;
const PERIOD_SUM = 522240;

function build() {
  const a = new Uint8Array(P);
  for (let i = 0; i < P; i++) a[i] = (i * 7 + (i >> 3)) & 255;
  return a;
}

function kernel(n, a) {
  "noinline";
  const p = P;
  let s = 0;
  for (let t = 0; t < n / p; t++) {
    for (let i = 0; i < a.length; i++) s += a[i];
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("j7-ta-sum: got " + got + ", expected " + expected);
}

function main() {
  const N = 20480000; // ITERATIONS
  const a = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, a));
  const t0 = Date.now();
  const got = kernel(N, a);
  const t1 = Date.now();
  check(N, got);
  print("j7-ta-sum: " + (t1 - t0));
}

main();
