/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// getter-map-size: one `size` read of a Map.
// EXPECT-LOOP-OPS: GetById:"size"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 2080;

function build() {
  const pool = [];
  for (let j = 0; j < P; j++) {
    const m = new Map();
    for (let k = 0; k <= j; k++) m.set("k" + k, k);
    pool.push(m);
  }
  return pool;
}

function kernel(n, pool) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += pool[j].size;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("getter-map-size: got " + got + ", expected " + expected);
}

function main() {
  const N = 8000000; // ITERATIONS
  const pool = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, pool));
  const t0 = Date.now();
  const got = kernel(N, pool);
  const t1 = Date.now();
  check(N, got);
  print("getter-map-size: " + (t1 - t0));
}

main();
