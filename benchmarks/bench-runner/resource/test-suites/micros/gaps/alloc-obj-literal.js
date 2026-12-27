/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// alloc-obj-literal: one object literal `{a: j, b: y, c: z, d: w}` stored into `out[j]`, then `a` read back.
// EXPECT-LOOP-OPS: NewObjectWithBuffer PutOwnBySlotIdx PutByValLoose GetById:"a"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 4608;

function build() {
  return new Array(P).fill(null);
}

function sumOut(out) {
  let t = 0;
  for (let m = 0; m < P; m++) t += out[m].a + out[m].b + out[m].c + out[m].d;
  return t;
}


function kernel(n, out, y, z, w) {
  "noinline";
  const p = P;
  out.fill(null);
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const o = {a: j, b: y, c: z, d: w};
    out[j] = o;
    s += o.a;
  }
  return s + (n / P) * sumOut(out);
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("alloc-obj-literal: got " + got + ", expected " + expected);
}

function main() {
  const N = 9000000; // ITERATIONS
  const out = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, out, 2, 3, 4));
  const t0 = Date.now();
  const got = kernel(N, out, 2, 3, 4);
  const t1 = Date.now();
  check(N, got);
  print("alloc-obj-literal: " + (t1 - t0));
}

main();
