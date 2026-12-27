/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// getter-ta-length: one `a.length` read of a Uint8Array view at a non-zero offset.
// EXPECT-LOOP-OPS: GetById:"length"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 3040;

function build() {
  const buf = new ArrayBuffer(P + 64);
  const pool = [];
  for (let j = 0; j < P; j++) pool.push(new Uint8Array(buf, 8 + (j % 8), 16 + j));
  return pool;
}

function kernel(n, pool) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += pool[j].length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("getter-ta-length: got " + got + ", expected " + expected);
}

function main() {
  const N = 6000000; // ITERATIONS
  const pool = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, pool));
  const t0 = Date.now();
  const got = kernel(N, pool);
  const t1 = Date.now();
  check(N, got);
  print("getter-ta-length: " + (t1 - t0));
}

main();
