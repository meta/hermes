/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-replace-template: one `s.replace(/(\w+)@(\w+)/g, "$2 at $1")` on a 1 KB ASCII string; checksum is the result length.
// EXPECT-LOOP-OPS: GetById:"replace" Call3
if (typeof print === "undefined") globalThis.print = console.log;

const P = 8;
const PERIOD_SUM = 9346;

// Deterministic pseudo-random step, identical under every engine.
function next(x) {
  return (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
}

function build() {
  const texts = [];
  const users = ["alice", "bob", "carol", "dave", "erin", "frank", "grace"];
  const hosts = ["example", "mail", "corp", "site", "host"];
  let x = 12345;
  for (let v = 0; v < P; v++) {
    let t = "";
    while (t.length < 1024) {
      x = next(x);
      const u = users[x % users.length] + (x % 100);
      x = next(x);
      const h = hosts[x % hosts.length];
      x = next(x);
      t += "contact " + u + "@" + h + (x % 3 === 0 ? ", " : " and ");
    }
    texts.push(t);
  }
  return {texts: texts, re: /(\w+)@(\w+)/g};
}

function kernel(n, texts, re) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += texts[j].replace(re, "$2 at $1").length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("re-replace-template: got " + got + ", expected " + expected);
}

function main() {
  const N = 12000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.re));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.re);
  const t1 = Date.now();
  check(N, got);
  print("re-replace-template: " + (t1 - t0));
}

main();
