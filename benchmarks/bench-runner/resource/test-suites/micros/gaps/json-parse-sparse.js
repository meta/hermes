/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-sparse: one JSON.parse of one object of about 400 code units, nested objects at three depths, no repeated key.
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
// No object repeats a shape, so no object closes through the parser's
// hidden-class cache and key prediction never becomes eligible: no rows, no
// hits, no misses (the cost of the inactive hooks). Per text v: a0 length
// (100 + 1) + d0 (v) + c2 length (80 + 1) + a2 length (60 + 1) = 243 + v;
// the sum over v = 0..3 is 972 + 6 = 978.
const PERIOD_SUM = 978;

function build() {
  const texts = [];
  for (let v = 0; v < P; v++) {
    texts.push(JSON.stringify({
      a0: "a".repeat(100) + v,
      a1: {
        b0: "b".repeat(60),
        b1: {c0: "c".repeat(40), c1: {d0: v}, c2: "e".repeat(80) + v},
        b2: 1,
      },
      a2: "f".repeat(60) + v,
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
    s += r.a0.length + r.a1.b1.c1.d0 + r.a1.b1.c2.length + r.a2.length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-sparse: got " + got + ", expected " + expected);
}

function main() {
  const N = 200000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-sparse: " + (t1 - t0));
}

main();
