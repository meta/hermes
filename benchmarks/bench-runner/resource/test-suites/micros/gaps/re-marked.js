/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// re-marked: ten `replace(re, template)` passes (headings, emphasis, code spans, links) over a 4 KB markdown document; checksum is the result length.
// EXPECT-LOOP-OPS: GetById:"replace" Call3
if (typeof print === "undefined") globalThis.print = console.log;

const P = 4;
const PERIOD_SUM = 20894;

// Deterministic pseudo-random step, identical under every engine.
function next(x) {
  return (Math.imul(x, 1103515245) + 12345) & 0x7fffffff;
}

function build() {
  const docs = [];
  const words = ["alpha", "beta", "gamma", "delta", "epsilon", "zeta"];
  let x = 4242;
  for (let v = 0; v < P; v++) {
    let d = "# Title " + v + "\n\n";
    while (d.length < 4096) {
      x = next(x);
      const w = words[(x >>> 16) % words.length];
      x = next(x);
      const kind = (x >>> 16) % 6;
      if (kind === 0) d += "## Section " + w + " & more\n\n";
      else if (kind === 1) d += "### Sub " + w + "\n\n";
      else if (kind === 2)
        d += "Some **bold " + w + "** and *italic " + w + "* text with `code " + w + "()` here.\n\n";
      else if (kind === 3)
        d += "See [" + w + " docs](http://example.com/" + w + "?a=1&b=2) for <details>.\n\n";
      else d += "Plain text about " + w + " goes on for a while, with no markup.\n\n";
    }
    docs.push(d);
  }
  return {
    docs: docs,
    res: [/&/g, /</g, /^### (.*)$/gm, /^## (.*)$/gm, /^# (.*)$/gm,
          /\*\*([^*]+)\*\*/g, /\*([^*]+)\*/g, /`([^`]+)`/g,
          /\[([^\]]+)\]\(([^)]+)\)/g, /\n\n+/g],
    tpls: ["&amp;", "&lt;", "<h3>$1</h3>", "<h2>$1</h2>", "<h1>$1</h1>",
           "<b>$1</b>", "<i>$1</i>", "<code>$1</code>",
           '<a href="$2">$1</a>', "</p><p>"],
  };
}

function kernel(n, docs, res, tpls) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    let t = docs[j];
    for (let k = 0; k < 10; k++) t = t.replace(res[k], tpls[k]);
    s += t.length;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("re-marked: got " + got + ", expected " + expected);
}

function main() {
  const N = 4500; // ITERATIONS
  const b = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, b.docs, b.res, b.tpls));
  const t0 = Date.now();
  const got = kernel(N, b.docs, b.res, b.tpls);
  const t1 = Date.now();
  check(N, got);
  print("re-marked: " + (t1 - t0));
}

main();
