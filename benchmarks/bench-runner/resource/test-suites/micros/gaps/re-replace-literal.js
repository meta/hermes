/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-replace-literal: one `s.replace(/NQ_VQ/g, '')` on a 4 KB string with 56 occurrences.
// EXPECT-LOOP-OPS: GetById:"replace" Call3
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
const PERIOD_SUM = 16134;

// Deterministic pseudo-random step, identical under every engine.
function next(x) {
  return (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
}

function build() {
  const texts = [];
  let x = 777;
  for (let v = 0; v < P; v++) {
    let t = "";
    for (let k = 0; k < 56; k++) {
      // 72 lowercase characters, then one marker: 56 * 77 = 4312 bytes.
      for (let c = 0; c < 72; c++) {
        x = next(x);
        t += String.fromCharCode(97 + (x >> 8) % 26);
      }
      t += "NQ_VQ";
    }
    texts.push(t + "x".repeat(v));
  }
  // benchmarks/octane/regexp.js:697
  return {texts: texts, re: /NQ_VQ/g};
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
    throw new Error("re-replace-literal: got " + got + ", expected " + expected);
}

function main() {
  const N = 40000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.re));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.re);
  const t1 = Date.now();
  check(N, got);
  print("re-replace-literal: " + (t1 - t0));
}

main();
