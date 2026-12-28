/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-2rec: one JSON.parse of two 2-key records, [{"a":1,"b":2},{"a":3,"b":4}] (below the prediction threshold).
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
// Per text v: length (2) + r[0].a (v + 1) + r[1].b (v + 4) = 2v + 7: 7, 9,
// 11, 13; their sum is 40.
const PERIOD_SUM = 40;

function build() {
  const texts = [];
  for (let v = 0; v < P; v++) {
    texts.push(JSON.stringify([{a: v + 1, b: v + 2}, {a: v + 3, b: v + 4}]));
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
    s += r.length + r[0].a + r[1].b;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-2rec: got " + got + ", expected " + expected);
}

function main() {
  const N = 400000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-2rec: " + (t1 - t0));
}

main();
