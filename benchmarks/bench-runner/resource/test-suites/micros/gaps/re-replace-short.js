/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-replace-short: one `s.replace(/\#/g, '')` on a 9-character string without `#`.
// EXPECT-LOOP-OPS: GetById:"replace" Call3
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 576;

function build() {
  const texts = [];
  for (let j = 0; j < P; j++)
    texts.push("id" + (1000000 + j * 7919));
  // benchmarks/octane/regexp.js:487 (re10)
  return {texts: texts, re: /\#/g};
}

function kernel(n, texts, re) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += texts[j].replace(re, '').length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("re-replace-short: got " + got + ", expected " + expected);
}

function main() {
  const N = 2000000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.re));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.re);
  const t1 = Date.now();
  check(N, got);
  print("re-replace-short: " + (t1 - t0));
}

main();
