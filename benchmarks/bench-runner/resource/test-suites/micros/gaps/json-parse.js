/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse: one JSON.parse of a 64-record array (about 9 KB).
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
const PERIOD_SUM = 6914;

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
  return {texts: texts, values: values, reviver: function (k, v) { return v; },
          replacer: function (k, v) { return v; }};
}

function kernel(n, texts) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const r = JSON.parse(texts[j]);
    s += r.length + r[0].id + r[63].nested.y + r[31].score
      + r[17].name.length + r[40].label.charCodeAt(5)
      + r[63].nested.tag.charCodeAt(1);
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse: got " + got + ", expected " + expected);
}

function main() {
  const N = 15000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse: " + (t1 - t0));
}

main();
