/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xasync-generators -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -lazy -Xasync-generators -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -Xg3 -Xasync-generators -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s

// 1. Async function with default param, rest param, this, arguments, and await.
async function compute(a, b = a * 2, ...rest) {
  var bv = await Promise.resolve(b);
  var sum = this.bias + a + bv + rest.length + arguments[0];
  return await Promise.resolve(sum);
}
compute.call({ bias: 100 }, 5, undefined, "x", "y").then(function(v) {
  print("compute:", v);
});
// CHECK-DAG: compute: 122

// 2. Rejected parameter default returns rejected Promise (not sync throw).
async function badDefault(x = (() => { throw "defErr"; })()) {
  return x;
}
var syncThrew = false;
var pBad;
try {
  pBad = badDefault();
} catch (e) {
  syncThrew = true;
}
pBad.catch(function(e) {
  print("badDefault:", syncThrew, e);
});
// CHECK-DAG: badDefault: false defErr

// 3. Async arrow inheriting this, super(), arguments, and new.target.
class Base {
  constructor(v) { this.base = v; }
  greet() { return "hi:" + this.base; }
}
class Derived extends Base {
  constructor(v) {
    var init = async () => {
      super(await Promise.resolve(v + 1));
      return super.greet() + ":" + arguments[0] + ":" + (new.target === Derived);
    };
    init().then(function(s) { print("derived:", s); });
    return {};
  }
}
new Derived(41);
// CHECK-DAG: derived: hi:42:41:true

// 4. Lazy async function + for-await-of with try/finally and break.
async function lazyForAwait() {
  var pad0 = "padding to exceed lazy threshold for async function testing";
  var pad1 = "additional padding ensuring lazy stub is generated cleanly";
  var pad2 = "and verifying for-await-of close + try/finally works lazily";
  void (pad0 + pad1 + pad2);
  var log = [];
  var i = 0;
  var xs = {
    [Symbol.asyncIterator]() { return this; },
    next() { return Promise.resolve({ value: ++i, done: false }); },
    return() { log.push("closed"); return Promise.resolve({ done: true }); }
  };
  try {
    for await (const x of xs) {
      log.push("v" + x);
      if (x === 2) break;
    }
  } finally {
    await Promise.resolve();
    log.push("fin");
  }
  return log.join(",");
}
lazyForAwait().then(function(s) { print("lazyForAwait:", s); });
// CHECK: lazyForAwait: v1,v2,closed,fin

// 5. Eager and lazy async function* (AsyncGenerator.cpp transform -> native).
async function* lazyAsyncGen(scale) {
  var pad0 = "padding so async generator exceeds lazy compilation threshold";
  var pad1 = "ensuring lazy re-parse runs transformAsyncGenerators cleanly";
  var pad2 = "and emits native DirectBCGen bytecode without IR fallback";
  void (pad0 + pad1 + pad2);
  for await (const x of [Promise.resolve(1), Promise.resolve(2)]) {
    yield (await Promise.resolve(x * scale));
  }
}
(async function() {
  var vals = [];
  for await (const v of lazyAsyncGen(10)) {
    vals.push(v);
  }
  print("lazyAsyncGen:", vals.join(":"));
})();
// CHECK: lazyAsyncGen: 10:20
