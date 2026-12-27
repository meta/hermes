/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-exec-nomatch: one `/^ba/.exec(s)` (Octane's re0, regexp.js:476) on a string not starting with `ba`; checksum counts null results.
// EXPECT-LOOP-OPS: GetById:"exec" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 64;

// Deterministic pseudo-random step, identical under every engine.
function next(x) {
  return (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
}

function build() {
  const texts = [];
  let x = 31;
  for (let j = 0; j < P; j++) {
    x = next(x);
    // Never starts with "ba".
    texts.push("ab" + (x % 100000) + "-bar" + j);
  }
  // benchmarks/octane/regexp.js:476
  return {texts: texts, re: /^ba/};
}

function kernel(n, texts, re) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    if (re.exec(texts[j]) === null) s++;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("re-exec-nomatch: got " + got + ", expected " + expected);
}

function main() {
  const N = 4000000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.re));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.re);
  const t1 = Date.now();
  check(N, got);
  print("re-exec-nomatch: " + (t1 - t0));
}

main();
