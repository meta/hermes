/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// getter-arraybuffer: one `byteLength` read of an ArrayBuffer.
// EXPECT-LOOP-OPS: GetById:"byteLength"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 2528;

function build() {
  const pool = [];
  for (let j = 0; j < P; j++) pool.push(new ArrayBuffer(8 + j));
  return pool;
}

function kernel(n, pool) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += pool[j].byteLength;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("getter-arraybuffer: got " + got + ", expected " + expected);
}

function main() {
  const N = 8000000; // ITERATIONS
  const pool = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, pool));
  const t0 = Date.now();
  const got = kernel(N, pool);
  const t1 = Date.now();
  check(N, got);
  print("getter-arraybuffer: " + (t1 - t0));
}

main();
