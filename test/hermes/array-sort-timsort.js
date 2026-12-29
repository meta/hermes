/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xhermes-internal-test-methods -gc-sanitize-handles=1 %s | %FileCheck --match-full-lines %s

print("array-sort-timsort");
// CHECK-LABEL: array-sort-timsort

function assertEq(actual, expected, msg) {
  if (actual !== expected)
    throw new Error(msg + ": got " + actual + ", expected " + expected);
}

// 1. Already-sorted comparison count: exactly N - 1 = 999 across fast path,
//    generic path (array-like object), and toSorted.
(function testSortedCount() {
  var N = 1000;
  var dense = [];
  for (var i = 0; i < N; i++) dense.push(i);
  var calls = 0;
  dense.sort(function (a, b) { calls++; return a - b; });
  assertEq(calls, 999, "fast-path sorted calls");

  var obj = { length: N };
  for (var i = 0; i < N; i++) obj[i] = i;
  calls = 0;
  Array.prototype.sort.call(obj, function (a, b) { calls++; return a - b; });
  assertEq(calls, 999, "generic sorted calls");

  calls = 0;
  var res = dense.toSorted(function (a, b) { calls++; return a - b; });
  assertEq(calls, 999, "toSorted sorted calls");
  assertEq(res[0], 0, "toSorted[0]");
  assertEq(res[N - 1], N - 1, "toSorted[last]");
  print("sorted-count ok");
})();
// CHECK-NEXT: sorted-count ok

// 2. Strictly descending vs descending-with-duplicates stability.
(function testDescendingStability() {
  var small = [
    { k: 3, id: 0 },
    { k: 2, id: 1 },
    { k: 2, id: 2 },
    { k: 1, id: 3 },
  ];
  small.sort(function (a, b) { return a.k - b.k; });
  assertEq(small.map(function (x) { return x.id; }).join(","), "3,1,2,0", "small desc stability");

  var big = [];
  for (var i = 20; i >= 1; i--) {
    big.push({ k: i, id: 0 });
    big.push({ k: i, id: 1 });
  }
  big.sort(function (a, b) { return a.k - b.k; });
  for (var i = 0; i < 20; i++) {
    assertEq(big[2 * i].k, i + 1, "big desc k0");
    assertEq(big[2 * i].id, 0, "big desc id0");
    assertEq(big[2 * i + 1].k, i + 1, "big desc k1");
    assertEq(big[2 * i + 1].id, 1, "big desc id1");
  }
  print("desc-stability ok");
})();
// CHECK-NEXT: desc-stability ok

// 3. 2015 Timsort merge-stack invariant witnesses (trips Debug assert if the
//    runs_[n - 2] condition in mergeCollapse is omitted).
(function test2015Invariant() {
  function runWitness(lengths) {
    var arr = [];
    var band = lengths.length * 10000;
    for (var r = 0; r < lengths.length; r++) {
      band -= 10000;
      for (var i = 0; i < lengths[r]; i++) {
        arr.push({ k: band + i, id: arr.length });
      }
    }
    arr.sort(function (a, b) { return a.k - b.k; });
    for (var i = 1; i < arr.length; i++) {
      if (arr[i - 1].k > arr[i].k)
        throw new Error("2015 witness unsorted at " + i);
    }
  }
  runWitness([240, 160, 50, 40, 60]);
  runWitness([480, 256, 512, 160, 96, 224]);
  print("2015-invariant ok");
})();
// CHECK-NEXT: 2015-invariant ok

// 4. Galloping in Trim 1, Trim 2, mergeLo (k1/k2), and mergeHi (k1/k2) with
//    derived comparison budgets and tie-breaking witnesses.
(function testGalloping() {
  function pushRange(dst, from, to, id) {
    for (var k = from; k <= to; k++) dst.push({ k: k, id: id });
  }
  function checkSortedAndStable(arr, name) {
    for (var i = 1; i < arr.length; i++) {
      if (arr[i - 1].k > arr[i].k)
        throw new Error(name + " unsorted at " + i);
      if (arr[i - 1].k === arr[i].k && arr[i - 1].id > arr[i].id)
        throw new Error(name + " unstable at key " + arr[i].k);
    }
  }

  // Trim 1 tie witness.
  var trim1 = [];
  pushRange(trim1, 0, 20, 1);
  pushRange(trim1, 50, 69, 1);
  pushRange(trim1, 20, 49, 2);
  trim1.sort(function (a, b) { return a.k - b.k; });
  checkSortedAndStable(trim1, "trim1");

  // mergeLo fixture (N = 320, minRun = 20).
  var lo = [];
  pushRange(lo, 20, 49, 1);
  pushRange(lo, 120, 149, 1);
  pushRange(lo, 220, 249, 1);
  pushRange(lo, 320, 349, 1);
  pushRange(lo, 10, 19, 2);
  pushRange(lo, 49, 88, 2);
  lo.push({ k: 120, id: 2 });
  pushRange(lo, 150, 198, 2);
  lo.push({ k: 220, id: 2 });
  pushRange(lo, 250, 298, 2);
  pushRange(lo, 300, 349, 2);
  assertEq(lo.length, 320, "mergeLo len");
  var calls = 0;
  lo.sort(function (a, b) { calls++; return a.k - b.k; });
  checkSortedAndStable(lo, "mergeLo");
  if (calls - 319 >= 200)
    throw new Error("mergeLo did not gallop: extra calls = " + (calls - 319));

  // mergeHi fixture (N = 320, minRun = 20).
  var hi = [];
  pushRange(hi, 10, 59, 1);
  pushRange(hi, 110, 159, 1);
  pushRange(hi, 210, 259, 1);
  pushRange(hi, 310, 359, 1);
  pushRange(hi, 0, 9, 2);
  pushRange(hi, 60, 87, 2);
  pushRange(hi, 159, 188, 2);
  pushRange(hi, 259, 280, 2);
  pushRange(hi, 281, 308, 2);
  hi.push({ k: 310, id: 2 });
  hi.push({ k: 359, id: 2 });
  assertEq(hi.length, 320, "mergeHi len");
  calls = 0;
  hi.sort(function (a, b) { calls++; return a.k - b.k; });
  checkSortedAndStable(hi, "mergeHi");
  if (calls - 319 >= 200)
    throw new Error("mergeHi did not gallop: extra calls = " + (calls - 319));
  print("galloping ok");
})();
// CHECK-NEXT: galloping ok

// 5. Reuse-time lv_.tmpKeys allocation fixture (N = 96, minRun = 24).
(function testTmpKeysReuse() {
  var a = [];
  for (var i = 0; i < 32; i++) a.push("b" + (i < 10 ? "0" : "") + i);
  for (var i = 0; i < 32; i++) a.push("a" + (i < 10 ? "0" : "") + i);
  a.push("");
  for (var i = 10; i <= 40; i++) a.push(i);
  assertEq(a.length, 96, "tmpKeys len");
  a.sort();
  assertEq(a[0], "", "tmpKeys[0]");
  assertEq(a[1], 10, "tmpKeys[1]");
  assertEq(a[31], 40, "tmpKeys[31]");
  assertEq(a[32], "a00", "tmpKeys[32]");
  assertEq(a[63], "a31", "tmpKeys[63]");
  assertEq(a[64], "b00", "tmpKeys[64]");
  assertEq(a[95], "b31", "tmpKeys[95]");
  print("tmpKeys-reuse ok");
})();
// CHECK-NEXT: tmpKeys-reuse ok

// 6. Default sort observability: left-to-right coercion, throw short-circuit,
//    object non-caching, and Symbol TypeError.
(function testDefaultSortObservability() {
  var log = [];
  var o1 = { toString: function () { log.push("a"); return "2"; } };
  var o2 = { toString: function () { log.push("b"); return "1"; } };
  var arr = [o1, o2];
  arr.sort();
  assertEq(log.join(","), "a,b", "left-to-right ToString");

  var log2 = [];
  var bad = { toString: function () { log2.push("bad"); throw new RangeError("boom"); } };
  var good = { toString: function () { log2.push("good"); return "x"; } };
  var threw = false;
  try {
    [bad, good].sort();
  } catch (e) {
    threw = e instanceof RangeError;
  }
  assertEq(threw, true, "short-circuit threw");
  assertEq(log2.join(","), "bad", "short-circuit skipped second operand");

  var objCalls = 0;
  var objs = [];
  for (var i = 0; i < 20; i++) {
    objs.push({
      v: (i * 7) % 20,
      toString: function () { objCalls++; return String(this.v); },
    });
  }
  objs.sort();
  // Objects must never be cached in lv_.keys: at least 19 comparisons * 2.
  assertEq(objCalls >= 38, true, "object toString not cached");

  var symArr = [2, Symbol("s"), 1];
  threw = false;
  try { symArr.sort(); } catch (e) { threw = e instanceof TypeError; }
  assertEq(threw, true, "Symbol TypeError");
  assertEq(symArr[0], 2, "Symbol receiver unchanged");
  print("default-sort-obs ok");
})();
// CHECK-NEXT: default-sort-obs ok

// 7. undefined partitioning and hole semantics across fast sort, generic sort,
//    and toSorted (fast & slow).
(function testUndefinedAndHoles() {
  // Fast path: materialize dense arrays then delete in-range slots.
  var a1 = [0, undefined, 0];
  delete a1[0];
  delete a1[2];
  var sawUndef = false;
  a1.sort(function (x, y) {
    if (x === undefined || y === undefined) sawUndef = true;
    return x - y;
  });
  assertEq(sawUndef, false, "a1 compareFn undef");
  assertEq(a1.length, 3, "a1 len");
  assertEq(0 in a1, true, "a1 0 in");
  assertEq(a1[0], undefined, "a1[0]");
  assertEq(1 in a1, false, "a1 1 hole");
  assertEq(2 in a1, false, "a1 2 hole");

  var a2 = [undefined, 2, 0, 1];
  delete a2[2];
  a2.sort(function (x, y) {
    if (x === undefined || y === undefined) sawUndef = true;
    return x - y;
  });
  assertEq(sawUndef, false, "a2 compareFn undef");
  assertEq(a2[0], 1, "a2[0]");
  assertEq(a2[1], 2, "a2[1]");
  assertEq(2 in a2 && a2[2] === undefined, true, "a2[2] undef");
  assertEq(3 in a2, false, "a2[3] hole");

  // Generic path: sparse object of length 30 with getter at index 5 returning
  // undefined and adding index 20. collectionCost (4) < 30 - 6 (24), so
  // readExistingIndices re-collects keys rather than falling back to linear.
  var obj = { 1: undefined, 3: 2, 4: 1, length: 30 };
  Object.defineProperty(obj, 5, {
    configurable: true,
    enumerable: true,
    get: function () {
      obj[20] = 0;
      return undefined;
    },
  });
  Array.prototype.sort.call(obj, function (x, y) {
    if (x === undefined || y === undefined) sawUndef = true;
    return x - y;
  });
  assertEq(sawUndef, false, "generic compareFn undef");
  assertEq(obj[0], 0, "generic[0] added by undef getter");
  assertEq(obj[1], 1, "generic[1]");
  assertEq(obj[2], 2, "generic[2]");
  assertEq(3 in obj && obj[3] === undefined, true, "generic[3]");
  assertEq(4 in obj && obj[4] === undefined, true, "generic[4]");
  assertEq(5 in obj, false, "generic[5] deleted");
  assertEq(20 in obj, false, "generic[20] deleted");

  // Proxy trap trace: sort skips holes (has("1") true/false, no get("1"));
  // toSorted reads through holes (calls get("1")).
  var sortHas = [];
  var sortGet = [];
  var sortTarget = { 0: 3, 2: 1, length: 3 };
  var sortProxy = new Proxy(sortTarget, {
    has: function (t, p) { sortHas.push(String(p)); return p in t; },
    get: function (t, p) { sortGet.push(String(p)); return t[p]; },
  });
  Array.prototype.sort.call(sortProxy, function (x, y) { return x - y; });
  assertEq(sortTarget[0], 1, "proxy sort[0]");
  assertEq(sortTarget[1], 3, "proxy sort[1]");
  assertEq(2 in sortTarget, false, "proxy sort[2] deleted");
  assertEq(sortHas.indexOf("1") >= 0, true, "sort checked has(1)");
  assertEq(sortGet.indexOf("1"), -1, "sort skipped get(1) for hole");

  var tsGet = [];
  var tsTarget = { 0: 3, 2: 1, length: 3 };
  var tsProxy = new Proxy(tsTarget, {
    get: function (t, p) { tsGet.push(String(p)); return t[p]; },
  });
  var ts = Array.prototype.toSorted.call(tsProxy, function (x, y) { return x - y; });
  assertEq(ts[0], 1, "proxy toSorted[0]");
  assertEq(ts[1], 3, "proxy toSorted[1]");
  assertEq(Object.hasOwn(ts, 2) && ts[2] === undefined, true, "proxy toSorted[2] own undef");
  assertEq(tsGet.indexOf("1") >= 0, true, "toSorted read through hole 1");

  // toSorted fast path: dense and mixed undefined/hole.
  var fastDense = [3, 1, 2].toSorted(function (x, y) { return x - y; });
  assertEq(fastDense.join(","), "1,2,3", "toSorted fast dense");
  var mixed = [undefined, 3, 0, 1];
  delete mixed[2];
  var fastMixed = mixed.toSorted(function (x, y) {
    if (x === undefined || y === undefined) sawUndef = true;
    return x - y;
  });
  assertEq(sawUndef, false, "toSorted fast mixed undef");
  assertEq(fastMixed[0], 1, "fastMixed[0]");
  assertEq(fastMixed[1], 3, "fastMixed[1]");
  assertEq(Object.hasOwn(fastMixed, 2) && fastMixed[2] === undefined, true, "fastMixed[2]");
  assertEq(Object.hasOwn(fastMixed, 3) && fastMixed[3] === undefined, true, "fastMixed[3]");
  print("undef-holes ok");
})();
// CHECK-NEXT: undef-holes ok

// 8. Reentry, mid-merge exceptions, coercion throws, and write-back exceptions.
(function testReentryAndExceptions() {
  // Same-receiver reentry (outer success overwrites with outer snapshot).
  var re = [4, 2, 3, 1];
  var nested = false;
  re.sort(function (a, b) {
    if (!nested) {
      nested = true;
      re.sort(function (x, y) { return y - x; });
    }
    return a - b;
  });
  assertEq(re.join(","), "1,2,3,4", "reentry outer success");

  // Same-receiver reentry (outer throws -> inner mutations remain).
  var re2 = [4, 2, 3, 1];
  nested = false;
  try {
    re2.sort(function (a, b) {
      if (!nested) {
        nested = true;
        re2.sort(function (x, y) { return y - x; });
        throw new Error("outer fail");
      }
      return a - b;
    });
  } catch (e) {}
  assertEq(re2.join(","), "4,3,2,1", "reentry outer throw keeps inner");

  // Mid-merge throw after scratch is live (N = 80, two sorted runs).
  var m = [];
  for (var i = 40; i < 80; i++) m.push(i);
  for (var i = 0; i < 40; i++) m.push(i);
  var snap = m.slice();
  var count = 0;
  var threw = false;
  try {
    m.sort(function (a, b) {
      if (++count === 85) return { valueOf: function () { throw new TypeError("coerce"); } };
      return a - b;
    });
  } catch (e) {
    threw = e instanceof TypeError;
  }
  assertEq(threw, true, "mid-merge valueOf threw");
  assertEq(m.join(","), snap.join(","), "mid-merge throw receiver unchanged");

  // Write-back exception: setter at index 0 succeeds, index 1 throws.
  var writes = [];
  var wb = { length: 3, 2: 1 };
  Object.defineProperty(wb, 0, {
    enumerable: true,
    configurable: true,
    get: function () { return 3; },
    set: function (v) { writes.push("0:" + v); },
  });
  Object.defineProperty(wb, 1, {
    enumerable: true,
    configurable: true,
    get: function () { return 2; },
    set: function () { throw new RangeError("wb1"); },
  });
  threw = false;
  try {
    Array.prototype.sort.call(wb, function (a, b) { return a - b; });
  } catch (e) {
    threw = e instanceof RangeError;
  }
  assertEq(threw, true, "write-back threw");
  assertEq(writes.join(","), "0:1", "write-back kept index 0 write");
  assertEq(wb[2], 1, "write-back stopped before index 2");

  // Comparator freezes array -> slow write-back throws TypeError.
  var frz = [2, 1];
  threw = false;
  try {
    frz.sort(function (a, b) { Object.freeze(frz); return a - b; });
  } catch (e) {
    threw = e instanceof TypeError;
  }
  assertEq(threw, true, "frozen fallback write-back threw");
  print("reentry-exceptions ok");
})();
// CHECK-NEXT: reentry-exceptions ok

// 9. TypedArray.prototype.sort(compareFn): validation at len <= 1, nonzero
//    byteOffset, BigInt64/BigUint64 stability, detachment, NaN payloads, -0/+0.
(function testTypedArraySort() {
  // Invalid comparator at len 0 and 1 must still throw TypeError.
  for (var len of [0, 1]) {
    var threw = false;
    try { new Int8Array(len).sort(123); } catch (e) { threw = e instanceof TypeError; }
    assertEq(threw, true, "TA invalid cmp len=" + len);
  }

  // Nonzero byteOffset view; start with +0 before -0 so the comparator must
  // actually distinguish signed zero rather than relying on initial order.
  var raw = new ArrayBuffer(8 * 10);
  var full = new Float64Array(raw);
  for (var i = 0; i < 10; i++) full[i] = 100 + i;
  var view = new Float64Array(raw, 16, 6);
  view.set([3.5, 0, -0, -2.25, 1e200, 1.5]);
  view.sort(function (a, b) {
    if (a === 0 && b === 0) return (1 / a) - (1 / b);
    return a - b;
  });
  assertEq(full[0], 100, "prefix untouched");
  assertEq(full[1], 101, "prefix1 untouched");
  assertEq(view[0], -2.25, "view[0]");
  assertEq(Object.is(view[1], -0), true, "view[1] -0");
  assertEq(Object.is(view[2], 0), true, "view[2] +0");
  assertEq(view[5], 1e200, "view[5]");
  assertEq(full[8], 108, "suffix untouched");

  // BigInt64Array and BigUint64Array stability (distinct values with equal key).
  var bi = new BigInt64Array([5n, 2n, 3n, 4n, 1n, 0n]);
  bi.sort(function (a, b) { return Number((a & 1n) - (b & 1n)); });
  assertEq(bi.join(","), "2,4,0,5,3,1", "BigInt64Array stability");

  var bu = new BigUint64Array([15n, 12n, 13n, 14n, 11n, 10n]);
  bu.sort(function (a, b) { return Number((a & 1n) - (b & 1n)); });
  assertEq(bu.join(","), "12,14,10,15,13,11", "BigUint64Array stability");

  // Hermes-specific: distinct Float64 / Float32 / Float16 NaN bit payloads
  // preserved by byte merge sort.
  function nanCmp(a, b) {
    if (Number.isNaN(a) && Number.isNaN(b)) return 0;
    if (Number.isNaN(a)) return 1;
    if (Number.isNaN(b)) return -1;
    return a - b;
  }
  var fbuf = new ArrayBuffer(8 * 4);
  var u64 = new BigUint64Array(fbuf);
  var f64 = new Float64Array(fbuf);
  var nanA = 0x7ff8000000000001n;
  var nanB = 0x7ff8000000000002n;
  u64[0] = 0x4008000000000000n; // 3.0
  u64[1] = nanA;
  u64[2] = nanB;
  u64[3] = 0x3ff0000000000000n; // 1.0
  f64.sort(nanCmp);
  assertEq(f64[0], 1.0, "f64[0]");
  assertEq(f64[1], 3.0, "f64[1]");
  assertEq(u64[2], nanA, "f64 nanA payload preserved & stable");
  assertEq(u64[3], nanB, "f64 nanB payload preserved & stable");

  var f32buf = new ArrayBuffer(4 * 4);
  var u32 = new Uint32Array(f32buf);
  var f32 = new Float32Array(f32buf);
  u32[0] = 0x40400000; // 3.0
  u32[1] = 0x7fc00001;
  u32[2] = 0x7fc00002;
  u32[3] = 0x3f800000; // 1.0
  f32.sort(nanCmp);
  assertEq(f32[0], 1.0, "f32[0]");
  assertEq(f32[1], 3.0, "f32[1]");
  assertEq(u32[2], 0x7fc00001, "f32 nanA payload preserved & stable");
  assertEq(u32[3], 0x7fc00002, "f32 nanB payload preserved & stable");

  var f16buf = new ArrayBuffer(2 * 4);
  var u16 = new Uint16Array(f16buf);
  var f16 = new Float16Array(f16buf);
  u16[0] = 0x4200; // 3.0
  u16[1] = 0x7e01;
  u16[2] = 0x7e02;
  u16[3] = 0x3c00; // 1.0
  f16.sort(nanCmp);
  assertEq(f16[0], 1.0, "f16[0]");
  assertEq(f16[1], 3.0, "f16[1]");
  assertEq(u16[2], 0x7e01, "f16 nanA payload preserved & stable");
  assertEq(u16[3], 0x7e02, "f16 nanB payload preserved & stable");

  // Mid-merge throw after copyBytes has moved elements leaves TypedArray
  // unchanged: [5,6,7,8,1,2,3,4] skips sub-merges (6 boundary checks), fails
  // top boundary check (call 7), moves 1 (call 8), then throws at call 9.
  var ta = new Int32Array([5, 6, 7, 8, 1, 2, 3, 4]);
  var taCalls = 0;
  var threw = false;
  try {
    ta.sort(function (a, b) {
      if (++taCalls === 9) throw new Error("ta mid-merge fail");
      return a - b;
    });
  } catch (e) { threw = true; }
  assertEq(threw, true, "TA mid-merge throw");
  assertEq(ta.join(","), "5,6,7,8,1,2,3,4", "TA unchanged on mid-merge throw");

  // Guarded same-receiver re-entrant TypedArray.prototype.sort.
  var reTa = new Int32Array([4, 2, 3, 1]);
  var reNested = false;
  reTa.sort(function (a, b) {
    if (!reNested) {
      reNested = true;
      reTa.sort(function (x, y) { return y - x; });
    }
    return a - b;
  });
  assertEq(reTa.join(","), "1,2,3,4", "TA reentry outer success");

  // Detachment during compareFn (flag -Xhermes-internal-test-methods required).
  var dbuf = new ArrayBuffer(16);
  var dta = new Int32Array(dbuf);
  dta.set([4, 2, 3, 1]);
  var afterDetachCalls = 0;
  var detached = false;
  dta.sort(function (a, b) {
    if (!detached) {
      detached = true;
      HermesInternal.detachArrayBuffer(dbuf);
    } else {
      afterDetachCalls++;
    }
    return a - b;
  });
  assertEq(afterDetachCalls > 0, true, "comparisons continued from snapshot");
  assertEq(dbuf.byteLength, 0, "buffer remained detached");

  // Detachment during comparator result coercion (valueOf).
  var dbufV = new ArrayBuffer(16);
  var dtaV = new Int32Array(dbufV);
  dtaV.set([4, 2, 3, 1]);
  var detachedV = false;
  var afterDetachV = 0;
  dtaV.sort(function (a, b) {
    if (!detachedV) {
      return {
        valueOf: function () {
          detachedV = true;
          HermesInternal.detachArrayBuffer(dbufV);
          return a - b;
        },
      };
    }
    afterDetachV++;
    return a - b;
  });
  assertEq(afterDetachV > 0, true, "valueOf detach continued from snapshot");
  assertEq(dbufV.byteLength, 0, "valueOf detach stayed detached");

  // Initially detached views of length 0 and 1 throw TypeError before len <= 1 exit.
  for (var bytes of [0, 4]) {
    var dbufInit = new ArrayBuffer(bytes);
    var dtaInit = new Int32Array(dbufInit);
    HermesInternal.detachArrayBuffer(dbufInit);
    threw = false;
    try {
      dtaInit.sort(function (a, b) { return a - b; });
    } catch (e) {
      threw = e instanceof TypeError;
    }
    assertEq(threw, true, "initially detached TA throws bytes=" + bytes);
  }
  print("typedarray-sort ok");
})();
// CHECK-NEXT: typedarray-sort ok
