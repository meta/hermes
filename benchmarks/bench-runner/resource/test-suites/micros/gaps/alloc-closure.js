/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// alloc-closure: one closure `() => k + j` created and stored into `out[j]`, not called; the store is read back and compared.
// EXPECT-LOOP-OPS: CreateClosure GetByVal
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 2400;

function build() {
  return new Array(P).fill(null);
}

function sumOut(out) {
  let t = 0;
  for (let m = 0; m < P; m++) t += out[m]();
  return t;
}


function kernel(n, out, k) {
  "noinline";
  const p = P;
  out.fill(null);
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const c = () => k + j;
    out[j] = c;
    s += out[j] === c ? 1 : 0;
  }
  return s + (n / P) * sumOut(out);
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("alloc-closure: got " + got + ", expected " + expected);
}

function main() {
  const N = 12000000; // ITERATIONS
  const out = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, out, 5));
  const t0 = Date.now();
  const got = kernel(N, out, 5);
  const t1 = Date.now();
  check(N, got);
  print("alloc-closure: " + (t1 - t0));
}

main();
