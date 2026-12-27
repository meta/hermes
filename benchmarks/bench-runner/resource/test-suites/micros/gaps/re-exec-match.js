/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-exec-match: one `re1.exec(s)` (Octane's re1, regexp.js:477) on a URL it matches; checksum is the length of capture 7 (the path).
// EXPECT-LOOP-OPS: GetById:"exec" Call2
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 1069;

// Deterministic pseudo-random step, identical under every engine.
function next(x) {
  return (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
}

function build() {
  const texts = [];
  const hosts = ["www.facebook.com", "home.myspace.com", "example.org", "a.b.c.net"];
  let x = 99;
  for (let j = 0; j < P; j++) {
    x = next(x);
    texts.push("http://" + hosts[x % hosts.length] + "/dir" + (x % 50) + "/page" + j + ".php" + (j % 3 === 0 ? "?q=" + x : "") + (j % 4 === 0 ? "#frag" + j : ""));
  }
  // benchmarks/octane/regexp.js:477
  return {texts: texts, re: /(((\w+):\/\/)([^\/:]*)(:(\d+))?)?([^#?]*)(\?([^#]*))?(#(.*))?/};
}

function kernel(n, texts, re) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    const m = re.exec(texts[j]);
    s += m[7].length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("re-exec-match: got " + got + ", expected " + expected);
}

function main() {
  const N = 640000; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.texts, b.re));
  const t0 = Date.now();
  const got = kernel(N, b.texts, b.re);
  const t1 = Date.now();
  check(N, got);
  print("re-exec-match: " + (t1 - t0));
}

main();
