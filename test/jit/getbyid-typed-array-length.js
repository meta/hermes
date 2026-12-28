/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xhermes-internal-test-methods %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xhermes-internal-test-methods -gc-sanitize-handles=1 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xhermes-internal-test-methods -Xdump-jitcode=3 %s | %FileCheck --check-prefix=DUMP %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xhermes-internal-test-methods -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -dump-bytecode %s | %FileCheck --check-prefix=BC %s
// REQUIRES: jit

// The typed-array intrinsic getter tier (2026-12-16 intrinsic getters
// spec, "JIT tier").
//
// Kind functions (u8, f16, f32, f64, bi64, bu64; element widths 1, 2,
// 4, 8, 8, 8): three sites each (length, byteLength, byteOffset), one
// kind per function, over a view at byte offset 8 of a 64-byte buffer
// with 4 elements: 4 + 100 * 4w + 10000 * 8 for element width w.
// Version 1 (compiled before the first call) has no tier, so each call
// declines three times and every site records its kind. Calls 1-5
// decline 15 times; call 6's first site is the 16th decline: a crossing
// with progress (taSeen single, taTier 0), so version 2 emits all three
// sites' tiers (the DUMP lines). Call 6 finishes in version 1; calls
// 7-16 run version 2: 10 * 3 = 30 hits per function, 180 for the six.
// Then separate calls of u8 in version 2, three hits each: the view
// again, a zero-length view at offset 8 of the non-empty buffer
// (byteOffset still reads 8), a view of a zero-size buffer
// and a detached non-empty view (both 0 for every name, the null data_
// rule): 4 * 3 = 12.
// selfLen writes the result into its source register (BC): calls 1-15
// decline, call 16 crosses with progress, version 2 has the tier; two
// separate calls hit: 2.
// mixed: one site fed a Uint8Array 16 times (version 2 has the Uint8
// tier, taTier 1), then in separate calls of version 2: {length: 5}
// (class mismatch, falls through; the helper records the own shape),
// {} (undefined), a Uint8Array subclass instance (its class is not the
// root class: the getter's 4), an Int8Array (the helper moves taSeen to
// 255) and the Uint8Array again (still hits: 1). That is 4 declines in
// version 2. Then 12 calls alternating two new object shapes with an own
// `length`, so the single read cache entry never matches and each
// declines: the 16th decline crosses with progress (the recorded own
// shapes), so version 3 is compiled; taSeen is 255, so it re-emits the
// previous body's tier (seen 255 tier 1, the DUMP line). Two separate
// calls with Uint8Arrays in version 3 hit: 2. Hits at mixed: 1 + 2 = 3.
// pair: a.length (site A) and o.q (site B), fed (Uint8Array, {q: 1})
// 16 times. Version 1: A declines on every call, B only on call 1 (the
// generic tier's read cache entry holds {q: 1}'s class from then on);
// call 15's A decline is the 16th: progress at A (and B's warmed
// cache), so version 2 has A's tier. Call 16: 1 hit at A. Then a
// separate call with an Int8Array (A declines, taSeen 255; B hits),
// then 15 calls with the Uint8Array and objects alternating two new
// shapes {r, q} and {s, q}: A hits (15) and B declines each time; the
// 15th is version 2's 16th decline, a crossing whose progress is B's new
// shapes alone (A is at 255), so version 3 is compiled and keeps A's
// Uint8 tier (the DUMP line). Two separate calls in version 3: 2 more A
// hits. Hits at A: 1 + 15 + 2 = 18.
// NumByIdIntrinsicHits = 180 + 12 + 2 + 3 + 18 = 215.
// getSize reads a Map's `size` 64 times: the helper's intrinsic hit
// sets only `seen` (and `changed` on the first call), and taSeen stays 0.
// Its crossings at calls 16, 32, 48 and 64 have nothing to progress; the
// first is a changed crossing and the next three are not, so the fourth
// demotes the site (NumByIdDemotions 1) and none recompiles.
// NumRecompiles = 6 (kind functions) + 1 (selfLen) + 2 (mixed) + 2
// (pair) + 0 (getSize) = 11. main runs each of its recording GetById
// sites once, fewer than 16 declines in all; the drive functions have
// none.
function main() {
  function u8(a) {
    return a.length + 100 * a.byteLength + 10000 * a.byteOffset;
  }
  function f16(a) {
    return a.length + 100 * a.byteLength + 10000 * a.byteOffset;
  }
  function f32(a) {
    return a.length + 100 * a.byteLength + 10000 * a.byteOffset;
  }
  function f64(a) {
    return a.length + 100 * a.byteLength + 10000 * a.byteOffset;
  }
  function bi64(a) {
    return a.length + 100 * a.byteLength + 10000 * a.byteOffset;
  }
  function bu64(a) {
    return a.length + 100 * a.byteLength + 10000 * a.byteOffset;
  }
  function selfLen(a) {
    a = a.length;
    return a;
  }
  function mixed(x) {
    return x.length;
  }
  function pair(a, o) {
    return a.length + o.q;
  }
  function getSize(m) {
    return m.size;
  }
  // n calls of f(x); the sum of the results.
  function drive(f, x, n) {
    var r = 0;
    for (var i = 0; i < n; ++i)
      r += f(x);
    return r;
  }
  // n calls of f(a, o); the sum of the results.
  function drive2(f, a, o, n) {
    var r = 0;
    for (var i = 0; i < n; ++i)
      r += f(a, o);
    return r;
  }
  // n calls of f(a, o), o alternating two shapes with q: 2; the sum of
  // the results.
  function driveAlt(f, a, n) {
    var r = 0;
    for (var i = 0; i < n; ++i)
      r += f(a, i & 1 ? {s: i, q: 2} : {r: i, q: 2});
    return r;
  }
  // n calls of f(o), o alternating two shapes with length: 5; the sum of
  // the results.
  function driveObj(f, n) {
    var r = 0;
    for (var i = 0; i < n; ++i)
      r += f(i & 1 ? {b: i, length: 5} : {a: i, length: 5});
    return r;
  }

  var buf = new ArrayBuffer(64);
  var vu8 = new Uint8Array(buf, 8, 4);
  print(
      drive(u8, vu8, 16),
      drive(f16, new Float16Array(buf, 8, 4), 16),
      drive(f32, new Float32Array(buf, 8, 4), 16),
      drive(f64, new Float64Array(buf, 8, 4), 16),
      drive(bi64, new BigInt64Array(buf, 8, 4), 16),
      drive(bu64, new BigUint64Array(buf, 8, 4), 16));
  var zeroLen = new Uint8Array(buf, 8, 0);
  var zeroSize = new Uint8Array(new ArrayBuffer(0));
  var buf2 = new ArrayBuffer(16);
  var detached = new Uint8Array(buf2, 4, 4);
  HermesInternal.detachArrayBuffer(buf2);
  print(u8(vu8), u8(zeroLen), u8(zeroSize), u8(detached));

  var u3 = new Uint8Array(3);
  print(drive(selfLen, u3, 16), selfLen(u3), selfLen(vu8));

  class Sub extends Uint8Array {}
  var five = {length: 5};
  print(drive(mixed, u3, 16));
  print(
      mixed(five),
      mixed({}),
      mixed(new Sub(4)),
      mixed(new Int8Array(6)),
      mixed(u3));
  print(driveObj(mixed, 12));
  print(mixed(u3), mixed(vu8));

  print(drive2(pair, u3, {q: 1}, 16));
  print(pair(new Int8Array(6), {q: 1}));
  print(driveAlt(pair, u3, 15));
  print(pair(u3, {q: 1}), pair(vu8, {r: 0, q: 2}));

  print(drive(getSize, new Map([[1, 2]]), 64));
}
main();

// OUT: 1286464 1292864 1305664 1331264 1331264 1331264
// OUT-NEXT: 80404 80000 0 0
// OUT-NEXT: 48 3 4
// OUT-NEXT: 48
// OUT-NEXT: 5 undefined 4 6 3
// OUT-NEXT: 60
// OUT-NEXT: 3 4
// OUT-NEXT: 64
// OUT-NEXT: 7
// OUT-NEXT: 75
// OUT-NEXT: 4 6
// OUT-NEXT: 64
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'u8' (version 2)
// DUMP: // Get typed array intrinsic (site {{[0-9]+}}, kind 1)
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'u8' (version 2)
// DUMP: JIT ById intrinsic sites: seen 1 tier 1 failed 0; seen 1 tier 1 failed 0; seen 1 tier 1 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'f16' (version 2)
// DUMP: JIT ById intrinsic sites: seen 8 tier 8 failed 0; seen 8 tier 8 failed 0; seen 8 tier 8 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'f32' (version 2)
// DUMP: JIT ById intrinsic sites: seen 9 tier 9 failed 0; seen 9 tier 9 failed 0; seen 9 tier 9 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'f64' (version 2)
// DUMP: JIT ById intrinsic sites: seen 10 tier 10 failed 0; seen 10 tier 10 failed 0; seen 10 tier 10 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'bi64' (version 2)
// DUMP: JIT ById intrinsic sites: seen 12 tier 12 failed 0; seen 12 tier 12 failed 0; seen 12 tier 12 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'bu64' (version 2)
// DUMP: JIT ById intrinsic sites: seen 11 tier 11 failed 0; seen 11 tier 11 failed 0; seen 11 tier 11 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'selfLen' (version 2)
// DUMP: JIT ById intrinsic sites: seen 1 tier 1 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'mixed' (version 2)
// DUMP: JIT ById intrinsic sites: seen 1 tier 1 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'mixed' (version 3)
// DUMP: // Get typed array intrinsic (site {{[0-9]+}}, kind 1)
// DUMP: JIT ById intrinsic sites: seen 255 tier 1 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'pair' (version 2)
// DUMP: JIT ById intrinsic sites: seen 1 tier 1 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'pair' (version 3)
// DUMP: // Get typed array intrinsic (site {{[0-9]+}}, kind 1)
// DUMP: JIT ById intrinsic sites: seen 255 tier 1 failed 0{{$}}
// DUMP-NOT: (version 4)
// CNT: NumRecompiles: 11{{$}}
// CNT: NumByIdDemotions: 1{{$}}
// CNT: NumByIdIntrinsicHits: 215{{$}}
// BC-LABEL: Function<selfLen>(
// BC: GetById{{[A-Za-z]*}} [[R:r[0-9]+]], [[R]],
