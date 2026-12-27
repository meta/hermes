/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// alloc-arr-literal: one array literal `[j, "b", y, z]` stored into `out[j]`, then element 0 read back.
// EXPECT-LOOP-OPS: NewArray DefineOwnInDenseArray PutByValLoose GetByIndex
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 4416;

function build() {
  return new Array(P).fill(null);
}

function sumOut(out) {
  let t = 0;
  for (let m = 0; m < P; m++) t += out[m][0] + out[m][1].length + out[m][2] + out[m][3];
  return t;
}


function kernel(n, out, y, z) {
  "noinline";
  const p = P;
  out.fill(null);
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const a = [j, "b", y, z];
    out[j] = a;
    s += a[0];
  }
  return s + (n / P) * sumOut(out);
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("alloc-arr-literal: got " + got + ", expected " + expected);
}

function main() {
  const N = 9000000; // ITERATIONS
  const out = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, out, 2, 3));
  const t0 = Date.now();
  const got = kernel(N, out, 2, 3);
  const t1 = Date.now();
  check(N, got);
  print("alloc-arr-literal: " + (t1 - t0));
}

main();
