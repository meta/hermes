/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-split: one `s.split(/[,;] */)` on a 200-character string; checksum is the result length.
// EXPECT-LOOP-OPS: GetById:"split" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 8;
const PERIOD_SUM = 176;

// Deterministic pseudo-random step, identical under every engine.
function next(x) {
  return (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
}

function build() {
  const texts = [];
  let x = 5;
  for (let v = 0; v < P; v++) {
    let t = "";
    while (t.length < 200) {
      x = next(x);
      t += "field" + (x % 1000) + (x % 3 === 0 ? ";" : ",") + (x % 2 === 0 ? " " : "");
    }
    texts.push(t.substring(0, 200));
  }
  return {texts: texts, re: /[,;] */};
}

function kernel(n, texts, re) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += texts[j].split(re).length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("re-split: got " + got + ", expected " + expected);
}

function main() {
  const N = 160000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.re));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.re);
  const t1 = Date.now();
  check(N, got);
  print("re-split: " + (t1 - t0));
}

main();
