/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -Xjit=force -Xdump-jitcode=2 %s 2>&1 | %FileCheck %s
// REQUIRES: jit, direct_bcgen

// Verify native DirectBCGen generator and async outer+inner functions compile
// cleanly under the Hermes JIT on both x86_64 and arm64 — including all
// allocate-before-evaluate expressions, computed keys, Call4, partially built
// array/object literals inside conditional/logical expressions, yield*,
// for-of, async/await, for-await-of, and derived-ctor async arrow super().
function id(x) { return x; }
function sum3(a, b, c) { return a + b + c; }
function Pair(a, b) { this.sum = a + b; }

function* sumGen(n) {
  var acc = 0;
  for (var i = 1; i <= n; ++i) {
    yield i;
    acc += i;
  }
  return acc;
}

function* exprSuspends(obj, cond) {
  var a = id(yield 1);
  var b = new Pair(yield 2, yield 3).sum;
  var c = (yield 4) && (yield 5);
  var d = (yield 6) ? (yield 7) : 0;
  var e = obj?.fn(yield 8);
  var f = obj?.[yield 9];
  var p0 = obj[yield 10];
  var p1 = obj[yield 11](2);
  var p2 = obj[yield 12]?.(3);
  var p3 = obj[yield 13]`tag`;
  var arrInCond = cond ? [yield 14, 9] : [];
  var arrInOr = false || [yield 15];
  var c4 = sum3(1, 2, 3) + (yield 16);
  var g = 0;
  for (const x of (yield 17)) {
    g += x;
  }
  var ys = [];
  for (const x of (function*() { yield* [100, 200]; })()) {
    ys.push(x);
  }
  return [
    a, b, c, d, e, f, p0, p1, p2, p3,
    arrInCond[0] + arrInCond[1], arrInOr[0], c4, g, ys.join("+")
  ].join(",");
}

async function asyncForAwait(xs, flag) {
  var total = 0;
  for await (const x of xs) {
    var obj = flag ? { a: await Promise.resolve(x) } : null;
    total += id(obj.a);
  }
  return total;
}

class Base {
  constructor(v) { this.v = v; }
}
class Derived extends Base {
  constructor(v) {
    var run = async () => {
      super(await Promise.resolve(v + 1));
      return this.v;
    };
    run().then(function(r) { print("jitSuper:", r); });
    return {};
  }
}

var it = sumGen(4);
var out = [];
while (true) {
  var r = it.next();
  out.push(r.value);
  if (r.done) break;
}
print("jitGen:", out.join(","));

var obj = {
  fn(v) { return v * 10; },
  k: 77,
  tag(ss) { return ss[0] + "!"; }
};
var eit = exprSuspends(obj, true);
eit.next();            // yield 1
eit.next(11);          // a = 11, yield 2
eit.next(20);          // yield 3
eit.next(22);          // b = 42, yield 4
eit.next(true);        // yield 5
eit.next(55);          // c = 55, yield 6
eit.next(true);        // yield 7
eit.next(66);          // d = 66, yield 8
eit.next(8);           // e = 80, yield 9
eit.next("k");         // f = 77, yield 10
eit.next("k");         // p0 = 77, yield 11
eit.next("fn");        // p1 = 20, yield 12
eit.next("fn");        // p2 = 30, yield 13
eit.next("tag");       // p3 = "tag!", yield 14
eit.next(31);          // arrInCond = [31, 9] -> 40, yield 15
eit.next(44);          // arrInOr = [44] -> 44, yield 16
eit.next(4);           // c4 = 6 + 4 = 10, yield 17
print("jitExpr:", eit.next([3, 4]).value);

asyncForAwait([Promise.resolve(5), Promise.resolve(6)], true).then(function(t) {
  print("jitAsync:", t);
});
new Derived(41);

// Verify BOTH outer AND inner functions compile under JIT (two distinct
// JIT compilation records per generator pair, plus outer + ?anon_0_ inner for
// asyncForAwait), interleaved with their printed outputs.
// CHECK: JIT successfully compiled FunctionID {{[0-9]+}}, 'sumGen'
// CHECK: JIT successfully compiled FunctionID {{[0-9]+}}, 'sumGen'
// CHECK: jitGen: 1,2,3,4,10
// CHECK: JIT successfully compiled FunctionID {{[0-9]+}}, 'exprSuspends'
// CHECK: JIT successfully compiled FunctionID {{[0-9]+}}, 'exprSuspends'
// CHECK: jitExpr: 11,42,55,66,80,77,77,20,30,tag!,40,44,10,7,100+200
// CHECK: JIT successfully compiled FunctionID {{[0-9]+}}, 'asyncForAwait'
// CHECK: JIT successfully compiled FunctionID {{[0-9]+}}, '?anon_0_asyncForAwait'
// CHECK-DAG: jitAsync: 11
// CHECK-DAG: jitSuper: 42
