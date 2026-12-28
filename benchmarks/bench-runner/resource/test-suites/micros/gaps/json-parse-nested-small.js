/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-nested-small: one JSON.parse of {"type":"evt","payload":{"id":1},"seq":3} (below the prediction threshold).
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
// Per text v: type length (3) + payload.id (v + 1) + seq (v + 3) = 2v + 7:
// 7, 9, 11, 13; their sum is 40.
const PERIOD_SUM = 40;

function build() {
  const texts = [];
  for (let v = 0; v < P; v++) {
    texts.push(JSON.stringify({type: "evt", payload: {id: v + 1}, seq: v + 3}));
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
    s += r.type.length + r.payload.id + r.seq;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-nested-small: got " + got + ", expected " + expected);
}

function main() {
  const N = 400000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-nested-small: " + (t1 - t0));
}

main();
