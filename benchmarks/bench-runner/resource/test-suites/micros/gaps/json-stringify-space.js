/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-stringify-space: one JSON.stringify with space 2 of a 64-record array.
// EXPECT-LOOP-OPS: GetById:"stringify" Call4
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
const PERIOD_SUM = 59502;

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

function kernel(n, values) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += JSON.stringify(values[j], null, 2).length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-stringify-space: got " + got + ", expected " + expected);
}

function main() {
  const N = 8000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.values));
  const t0 = Date.now();
  const got = kernel(N, b.values);
  const t1 = Date.now();
  check(N, got);
  print("json-stringify-space: " + (t1 - t0));
}

main();
