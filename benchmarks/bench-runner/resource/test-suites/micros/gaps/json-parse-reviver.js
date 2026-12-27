/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-reviver: one JSON.parse with a call-counting identity reviver of a 64-record array (about 9 KB).
// EXPECT-LOOP-OPS: GetById:"parse" Call3
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
const PERIOD_SUM = 10502;

function build() {
  const texts = [];
  const values = [];
  for (let v = 0; v < P; v++) {
    const recs = [];
    for (let r = 0; r < 64; r++) {
      recs.push({
        id: v * 1000 + r,
        name: "record-" + v + "-" + r,
        score: r * 1.5 + v,
        label: "label" + (r % 7),
        flag: r % 2 === 0,
        nested: {x: r, y: v, tag: "n" + (r % 5)},
        tags: ["a" + (r % 3), "b", r],
      });
    }
    values.push(recs);
    texts.push(JSON.stringify(recs));
  }
  const counts = {n: 0};
  return {texts: texts, values: values, counts: counts,
          reviver: function (k, v) { counts.n++; return v; },
          replacer: function (k, v) { counts.n++; return v; }};
}

function kernel(n, texts, reviver, counts) {
  "noinline";
  const p = P;
  counts.n = 0;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const r = JSON.parse(texts[j], reviver);
    s += r.length + r[0].id + r[63].nested.y + r[31].score
      + r[17].name.length + r[40].label.charCodeAt(5)
      + r[63].nested.tag.charCodeAt(1);
  }
  return s + counts.n;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-reviver: got " + got + ", expected " + expected);
}

function main() {
  const N = 5000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.reviver, b.counts));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.reviver, b.counts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-reviver: " + (t1 - t0));
}

main();
