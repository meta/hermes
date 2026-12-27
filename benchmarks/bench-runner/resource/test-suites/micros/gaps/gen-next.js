/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// gen-next: one `g.next(j)` call on a generator that yields 7 values; the eighth call is terminal (P = 8).
// EXPECT-LOOP-OPS: GetById:"next" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 8;
const PERIOD_SUM = 1119;

function* gen(k) {
  let acc = 0;
  for (let m = 0; m < 7; m++) acc += (yield acc + k);
  return acc;
}


function kernel(n, k, mk) {
  "noinline";
  const p = P;
  let s = 0;
  let g = null;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    if (j === 0) g = mk(k);
    const r = g.next(j);
    s += r.done ? r.value + 1000 : r.value;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("gen-next: got " + got + ", expected " + expected);
}

function main() {
  const N = 3000000; // ITERATIONS
  for (let w = 0; w < 100; w++) check(P, kernel(P, 5, gen));
  const t0 = Date.now();
  const got = kernel(N, 5, gen);
  const t1 = Date.now();
  check(N, got);
  print("gen-next: " + (t1 - t0));
}

main();
