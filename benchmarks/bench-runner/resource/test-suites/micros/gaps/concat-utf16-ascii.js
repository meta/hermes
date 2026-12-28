/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// concat-utf16-ascii: two short-string concatenations: `pa[j] + j` and `pa[j] + "-" + pb[j]`, `pa` UTF-16, lengths summed.
// EXPECT-LOOP-OPS: GetByVal Add GetById:"length"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 630;

function build(tag) {
  const pool = [];
  for (let j = 0; j < P; j++) pool.push(tag + String.fromCharCode(97 + (j % 26)));
  return pool;
}


function kernel(n, pa, pb) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += (pa[j] + j).length | 0;
    s += (pa[j] + "-" + pb[j]).length | 0;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("concat-utf16-ascii: got " + got + ", expected " + expected);
}

function main() {
  const N = 3840000; // ITERATIONS
  const pa = build("\u03c0");
  const pb = build("qq");
  for (let w = 0; w < 100; w++) check(P, kernel(P, pa, pb));
  const t0 = Date.now();
  const got = kernel(N, pa, pb);
  const t1 = Date.now();
  check(N, got);
  print("concat-utf16-ascii: " + (t1 - t0));
}

main();
