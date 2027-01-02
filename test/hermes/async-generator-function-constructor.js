/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s -Wx,-Xasync-generators | %FileCheck --match-full-lines %s

// The AsyncGeneratorFunction constructor.
const AsyncGeneratorFunction = Object.getPrototypeOf(async function* () {}).constructor;
var P = AsyncGeneratorFunction.prototype;
function attrs(o, k) {
  var d = Object.getOwnPropertyDescriptor(o, k);
  return [d.writable, d.enumerable, d.configurable].join(" ");
}

print("properties");
print(AsyncGeneratorFunction.name, AsyncGeneratorFunction.length);
print(Object.getPrototypeOf(AsyncGeneratorFunction) === Function);
print(P === Object.getPrototypeOf(async function* () {}));
print(attrs(AsyncGeneratorFunction, "prototype"), attrs(P, "constructor"));
print(typeof globalThis.AsyncGeneratorFunction);

print("functions");
for (var f of [
  AsyncGeneratorFunction("a", "b = 2", "yield a; yield await b; return 3 // end"),
  new AsyncGeneratorFunction("a, b = 2", "yield a; yield await b; return 3"),
]) {
  print(f.name, f.length, Object.getPrototypeOf(f) === P, f(1) instanceof f);
  print(attrs(f, "prototype"), Reflect.ownKeys(f.prototype).length);
  print(Object.getPrototypeOf(f.prototype) === P.prototype);
  try { new f(); } catch (e) { print(e.name); }
}
print(AsyncGeneratorFunction().length);

print("new.target");
class Sub extends AsyncGeneratorFunction {}
var s = new Sub("yield 5");
print(s instanceof Sub, s instanceof AsyncGeneratorFunction, s() instanceof s);
function NoProto() {}
NoProto.prototype = 1;
print(Object.getPrototypeOf(Reflect.construct(AsyncGeneratorFunction, [], NoProto)) === P);

print("errors");
for (var args of [["yield", ""], ["await", ""], ["a = yield 1", ""], ["a = await 1", ""], ["super()"], ["}"], ["a", "'use strict'; with (a) {}"]]) {
  try { AsyncGeneratorFunction(...args); print("no error", args); } catch (e) { print(e.name); }
}

print("results");
(async () => {
  var r = [];
  var it = f(1);
  for (var i = 0; i < 4; ++i) { var x = await it.next(); r.push(x.value, x.done); }
  for await (var v of s()) r.push(v);
  print(r.join(" "));
})();

// CHECK: properties
// CHECK-NEXT: AsyncGeneratorFunction 1
// CHECK-NEXT: true
// CHECK-NEXT: true
// CHECK-NEXT: false false false false false true
// CHECK-NEXT: undefined
// CHECK-NEXT: functions
// CHECK-NEXT: anonymous 1 true true
// CHECK-NEXT: true false false 0
// CHECK-NEXT: true
// CHECK-NEXT: TypeError
// CHECK-NEXT: anonymous 1 true true
// CHECK-NEXT: true false false 0
// CHECK-NEXT: true
// CHECK-NEXT: TypeError
// CHECK-NEXT: 0
// CHECK-NEXT: new.target
// CHECK-NEXT: true true true
// CHECK-NEXT: true
// CHECK-NEXT: errors
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: SyntaxError
// CHECK-NEXT: results
// CHECK-NEXT: 1 false 2 false 3 true  true 5
