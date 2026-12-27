/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-stringify-replacer: one JSON.stringify with a call-counting identity replacer function of a 64-record array.
// EXPECT-LOOP-OPS: GetById:"stringify" Call3
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
const PERIOD_SUM = 36718;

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

function kernel(n, values, replacer, counts) {
  "noinline";
  const p = P;
  counts.n = 0;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += JSON.stringify(values[j], replacer).length;
  }
  return s + counts.n;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-stringify-replacer: got " + got + ", expected " + expected);
}

function main() {
  const N = 8000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.values, b.replacer, b.counts));
  const t0 = Date.now();
  const got = kernel(N, b.values, b.replacer, b.counts);
  const t1 = Date.now();
  check(N, got);
  print("json-stringify-replacer: " + (t1 - t0));
}

main();
