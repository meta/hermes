/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-2rec-long: one JSON.parse of two records with long string values (about 300 code units): above the size threshold, eligible only after the last record closes, so no rows.
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
// Per text v: r[0].a length (140 + 1) + r[1].b (v + 1) + length (2) =
// 144 + v; the sum over v = 0..3 is 576 + 6 = 582.
const PERIOD_SUM = 582;

function build() {
  const texts = [];
  for (let v = 0; v < P; v++) {
    texts.push(JSON.stringify([
      {a: "x".repeat(140) + v, b: v},
      {a: "y".repeat(140) + v, b: v + 1},
    ]));
  }
  return {texts: texts};
}

function kernel(n, texts) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const r = JSON.parse(texts[j]);
    s += r[0].a.length + r[1].b + r.length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-2rec-long: got " + got + ", expected " + expected);
}

function main() {
  const N = 200000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-2rec-long: " + (t1 - t0));
}

main();
