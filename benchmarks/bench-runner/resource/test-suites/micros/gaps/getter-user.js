/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// getter-user: one `o.x` read where `x` is a `get` accessor two prototype levels up.
// EXPECT-LOOP-OPS: GetById:"x"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 2080;
class A {
  constructor(v) {
    this.v = v;
  }
  get x() {
    return this.v;
  }
}
class B extends A {}

function build() {
  const pool = [];
  for (let j = 0; j < P; j++) pool.push(new B(j + 1));
  return pool;
}

function kernel(n, pool) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const j = i % p;
    s += pool[j].x;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("getter-user: got " + got + ", expected " + expected);
}

function main() {
  const N = 6000000; // ITERATIONS
  const pool = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, pool));
  const t0 = Date.now();
  const got = kernel(N, pool);
  const t1 = Date.now();
  check(N, got);
  print("getter-user: " + (t1 - t0));
}

main();
