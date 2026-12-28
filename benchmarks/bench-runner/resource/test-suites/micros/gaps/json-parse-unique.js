/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// json-parse-unique: one JSON.parse of a 64-record array whose keys differ at every slot from the previous record's.
// EXPECT-LOOP-OPS: GetById:"parse" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
// Per text v: length (64) + r[0].k0_0 (1000v) + r[63].k63_0 (1000v + 63) +
// r[31].k31_2 (46.5 + v) + r[17].k17_1.length ("s-v-17", 6) =
// 179.5 + 2001v; the sum over v = 0..3 is 4 * 179.5 + 2001 * 6 = 12724.
const PERIOD_SUM = 12724;

function build() {
  const texts = [];
  for (let v = 0; v < P; v++) {
    const recs = [];
    for (let r = 0; r < 64; r++) {
      // Record r's keys k<r>_0 .. k<r>_3: no key repeats at a slot.
      const rec = {};
      rec["k" + r + "_0"] = v * 1000 + r;
      rec["k" + r + "_1"] = "s-" + v + "-" + r;
      rec["k" + r + "_2"] = r * 1.5 + v;
      rec["k" + r + "_3"] = r % 2 === 0;
      recs.push(rec);
    }
    texts.push(JSON.stringify(recs));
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
    s += r.length + r[0].k0_0 + r[63].k63_0 + r[31].k31_2
      + r[17].k17_1.length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("json-parse-unique: got " + got + ", expected " + expected);
}

function main() {
  const N = 20000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts));
  const t0 = Date.now();
  const got = kernel(N, b.texts);
  const t1 = Date.now();
  check(N, got);
  print("json-parse-unique: " + (t1 - t0));
}

main();
