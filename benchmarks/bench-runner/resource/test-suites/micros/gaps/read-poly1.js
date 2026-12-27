/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// read-poly1: one object: `o.x * k + o.y * k + o.z * k`, objects of 1 shape round-robin.
// EXPECT-LOOP-OPS: GetById:"x" GetById:"y" GetById:"z"
if (typeof print === "undefined") globalThis.print = console.log;

const P = 64;
const PERIOD_SUM = 18720;
function C0(x, y, z) {
  this.x = x;
  this.y = y;
  this.z = z;
}
function C1(x, y, z) {
  this.a = 0;
  this.x = x;
  this.y = y;
  this.z = z;
}
function C2(x, y, z) {
  this.z = z;
  this.y = y;
  this.x = x;
}
function C3(x, y, z) {
  this.b = 1;
  this.c = 2;
  this.x = x;
  this.y = y;
  this.z = z;
}

function build() {
  const pool = [];
  for (let j = 0; j < P; j++) {
    const m = j % 1;
    if (m === 0) pool.push(new C0(j, j + 1, j + 2));
    else if (m === 1) pool.push(new C1(j, j + 1, j + 2));
    else if (m === 2) pool.push(new C2(j, j + 1, j + 2));
    else pool.push(new C3(j, j + 1, j + 2));
  }
  return pool;
}

function kernel(n, pool, k) {
  "noinline";
  const p = P;
  let s = 0;
  for (let i = 0; i < n; i++) {
    const o = pool[i % p];
    s += o.x * k + o.y * k + o.z * k;
  }
  return s;
}

function check(n, got) {
  const expected = (n / P) * PERIOD_SUM;
  if (got !== expected)
    throw new Error("read-poly1: got " + got + ", expected " + expected);
}

function main() {
  const N = 18000000; // ITERATIONS
  const pool = build();
  for (let w = 0; w < 100; w++) check(P, kernel(P, pool, 3));
  const t0 = Date.now();
  const got = kernel(N, pool, 3);
  const t1 = Date.now();
  check(N, got);
  print("read-poly1: " + (t1 - t0));
}

main();
