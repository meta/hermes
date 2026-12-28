/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-small: one JSON.parse of a single 4-key object (no nested objects).
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
// Per text v: id (10v + 1) + name length (5) + score (1.5v) + flag (1 when
// v is even): 7, 17.5, 30, 40.5; their sum is 95.
const PERIOD_SUM = 95;

function build() {
  const texts = [];
  for (let v = 0; v < P; v++) {
    texts.push(JSON.stringify({
      id: v * 10 + 1,
      name: "rec-" + v,
      score: v * 1.5,
      flag: v % 2 === 0,
    }));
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
    s += r.id + r.name.length + r.score + (r.flag ? 1 : 0);
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-small: got " + got + ", expected " + expected);
}

function main() {
  const N = 400000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-small: " + (t1 - t0));
}

main();
