/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -lazy %s | %FileCheck %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -lazy %s | %FileCheck %s

// 1. Direct lazy function + captured closures across lazy boundaries.
function makeCounter(seed) {
  var pad0 = "padding to ensure lazy parse threshold is exceeded cleanly";
  var pad1 = "more padding for outer makeCounter function body";
  var pad2 = "even more padding so makeCounter and inner functions are lazy";
  var count = seed;
  function inc(delta) {
    var innerPad0 = "padding inside lazy Direct closure inc";
    var innerPad1 = "additional padding inside lazy Direct closure inc";
    count += delta;
    return count;
  }
  function read() {
    var readPad0 = "padding inside lazy Direct closure read";
    var readPad1 = "additional padding inside lazy Direct closure read";
    return count;
  }
  return { inc: inc, read: read };
}

var ctr = makeCounter(10);
print("lazy-counter:", ctr.inc(5), ctr.inc(7), ctr.read());
// CHECK: lazy-counter: 15 22 22

// 2. Lazy function whose reparsed body triggers IR fallback: generator.
function makeGenOuter(base) {
  var x = base;
  var pad = "padding for outer function enclosing lazy generator";
  function* lazyGen(step) {
    var gpad0 = "padding inside lazy generator body for IR fallback";
    var gpad1 = "extra padding inside lazy generator body for IR fallback";
    x += step;
    yield x;
    x *= 2;
    yield x;
    return x + 1;
  }
  return { gen: lazyGen, getX: function() { return x; } };
}

var go = makeGenOuter(3);
var it = go.gen(4);
var r1 = it.next();
var r2 = it.next();
var r3 = it.next();
print("lazy-gen:", r1.value, r2.value, r3.value, r3.done, go.getX());
// CHECK: lazy-gen: 7 14 15 true 14

// 3. Lazy function whose reparsed body triggers IR fallback: async function.
function makeAsyncOuter(start) {
  var total = start;
  var pad = "padding for outer function enclosing lazy async function";
  async function lazyAsync(a, b) {
    var apad0 = "padding inside lazy async function body for IR fallback";
    var apad1 = "extra padding inside lazy async function body for IR fallback";
    total += await Promise.resolve(a);
    total += await Promise.resolve(b);
    return total;
  }
  return { run: lazyAsync, getTotal: function() { return total; } };
}

var ao = makeAsyncOuter(100);
var asyncResult = null;
ao.run(20, 3).then(function(v) {
  asyncResult = v;
  print("lazy-async:", v, ao.getTotal());
});

// 4. Lazy function whose reparsed body contains an ES6 class.
function makeClassOuter(offset) {
  var factor = offset;
  var pad = "padding for outer function enclosing lazy class-containing fn";
  function lazyClassFactory(init) {
    var cpad0 = "padding inside lazy function whose body contains ES6 class";
    var cpad1 = "extra padding inside lazy function whose body contains class";
    class Base {
      constructor(v) {
        this.v = v;
      }
      baseVal() {
        return this.v + factor;
      }
    }
    class Derived extends Base {
      constructor(v, extra) {
        super(v);
        this.extra = extra;
      }
      compute() {
        factor += 1;
        return super.baseVal() + this.extra;
      }
    }
    return new Derived(init, 5);
  }
  return { make: lazyClassFactory, getFactor: function() { return factor; } };
}

var co = makeClassOuter(10);
var inst = co.make(7);
print("lazy-class:", inst.compute(), co.getFactor());
// CHECK: lazy-class: 23 11

// Microtask flush prints lazy-async after synchronous checks.
// CHECK: lazy-async: 123 123
