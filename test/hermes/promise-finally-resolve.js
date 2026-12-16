/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Promise.prototype.finally resolves the result of onFinally through
// PromiseResolve, which never reads C.resolve, as the spec and V8 do. The
// expected output is Chromium's.
var __out = [];
var origResolve = Promise.resolve;
var resolveCalls = 0;
Promise.resolve = function (v) { resolveCalls++; return origResolve.call(this, v); };
function Sub(executor) { return Reflect.construct(Promise, [executor], Sub); }
Object.setPrototypeOf(Sub, Promise);
Sub.prototype = Object.create(Promise.prototype, { constructor: { value: Sub, writable: true, configurable: true } });
Sub.resolve = function () { throw new Error("Sub.resolve called"); };
var thenCalls = 0;
var thenable = { then: function (r) { thenCalls++; r("thenable"); } };
var p1 = origResolve.call(Promise, 1).finally(function () { return 5; });
var p2 = Promise.reject(new Error("r")).finally(function () { return 6; });
var p3 = Promise.try(function () { return 7; });
var p4 = new Sub(function (r) { r(8); }).finally(function () { return 9; });
var p5 = origResolve.call(Promise, 10).finally(function () { return thenable; });
var p6 = origResolve.call(Promise, 11).finally(function () { throw new TypeError("in finally"); });
var p7 = Promise.try.call(Sub, function () { return 12; });
function settle(p) { return p.then(function (v) { return "fulfilled " + v; }, function (e) { return "rejected " + e.message; }); }
var results = [];
var chain = settle(p1);
for (var p of [p2, p3, p4, p5, p6, p7]) chain = (function (next) { return chain.then(function (r) { results.push(r); return settle(next); }); })(p);
chain.then(function (last) {
  results.push(last);
  Promise.resolve = origResolve;
  __out.push("finally results: " + results.join(", "));
  __out.push("Promise.resolve calls: " + resolveCalls);
  __out.push("thenable then calls: " + thenCalls);
  __out.push("p4 is Sub: " + (p4 instanceof Sub) + " p7 is Sub: " + (p7 instanceof Sub));
  for (var line of __out) print(line);
});

// CHECK: finally results: fulfilled 1, rejected r, fulfilled 7, fulfilled 8, fulfilled 10, rejected in finally, fulfilled 12
// CHECK-NEXT: Promise.resolve calls: 0
// CHECK-NEXT: thenable then calls: 1
// CHECK-NEXT: p4 is Sub: true p7 is Sub: true
