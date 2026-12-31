/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -eager -Xes6-block-scoping=false %s | %FileCheck --check-prefix=CHECK-ES5 %s
// RUN: %hermes -Od -lazy -Xes6-block-scoping=false %s | %FileCheck --check-prefix=CHECK-ES5 %s
// RUN: %hermes -Od -Xg3 -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -emit-async-break-check -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermesc -Od -Xes6-block-scoping -Xenable-tdz -emit-binary -out %t.hbc %s && %hermes -Xes6-block-scoping -Xenable-tdz %t.hbc | %FileCheck %s
// RUN: %hermes -Od -Xes6-block-scoping -Xenable-tdz -dump-bytecode %s | %FileCheck --check-prefix=CHECK-BC %s

// 1. Simple generator with default param: verify NO redundant ThrowIfEmpty on
//    parameter `a` in inner bytecode (CHECK-BC below).
function* simpleDefault(a = 1) {
  yield a;
}
// CHECK-BC-LABEL: Function<{{.*}}simpleDefault{{.*}}>(3 params
// CHECK-BC-NOT: ThrowIfEmpty
// CHECK-BC: UIntSwitchImm

print("simpleDefault:", simpleDefault().next().value, simpleDefault(9).next().value);
// CHECK: simpleDefault: 1 9
// CHECK-ES5: simpleDefault: 1 9

// 1b. Destructuring parameters WITHOUT parameter expressions (shared
//     paramScope == bodyScope): Parameter decls MUST stay DefInit in inner TDZ.
function* destrParamNoExpr([x, ...y]) {
  yield x + y.length;
}
print("destrParamNoExpr:", destrParamNoExpr([40, 1, 2]).next().value);
// CHECK: destrParamNoExpr: 42
// CHECK-ES5: destrParamNoExpr: 42

// 1c. ArrayPattern normal completion preserves DefInit (NO redundant
//     ThrowIfEmpty on subsequent reads of `a` or `b`).
function* arrayPatTdzKeep(arr) {
  const [a, b] = arr;
  yield a + b;
}
// CHECK-BC-LABEL: Function<{{.*}}arrayPatTdzKeep{{.*}}>(3 params
// CHECK-BC-NOT: ThrowIfEmpty
// CHECK-BC: UIntSwitchImm
print("arrayPatTdzKeep:", arrayPatTdzKeep([20, 22]).next().value);
// CHECK: arrayPatTdzKeep: 42
// CHECK-ES5: arrayPatTdzKeep: 42

// 2. Sync for-of array iteration uses fast native IteratorBegin/Next/Close.
function* fastForOf(arr) {
  var sum = 0;
  for (const x of arr) {
    yield x;
    sum += x;
  }
  return sum;
}
// CHECK-BC-LABEL: Function<{{.*}}fastForOf{{.*}}>(3 params
// CHECK-BC: IteratorBegin
// CHECK-BC: IteratorNext
// CHECK-BC: IteratorClose

var fIt = fastForOf([10, 20, 30]);
print("fastForOf:", fIt.next().value, fIt.next().value, fIt.next().value, fIt.next().value);
// CHECK: fastForOf: 10 20 30 60
// CHECK-ES5: fastForOf: 10 20 30 60

// 3. Reentrancy, SuspendedStart throw/return, Completed next/return/throw,
//    non-constructible, instanceof GeneratorFunction, and call-time snapshots.
function* reentrant() {
  yield 1;
  try {
    reIt.next();
    return "bad";
  } catch (e) {
    return e instanceof TypeError ? "reenter-TypeError" : "other";
  }
}
var reIt = reentrant();
print("reentrant:", reIt.next().value, reIt.next().value);
// CHECK: reentrant: 1 reenter-TypeError
// CHECK-ES5: reentrant: 1 reenter-TypeError

function* startAbrupt() { yield 1; }
var sa1 = startAbrupt();
print("startRet:", sa1.return(77).value, sa1.next().done);
var sa2 = startAbrupt();
try { sa2.throw("err0"); } catch (e) { print("startThrow:", e, sa2.next().done); }
// CHECK: startRet: 77 true
// CHECK: startThrow: err0 true
// CHECK-ES5: startRet: 77 true
// CHECK-ES5: startThrow: err0 true

var nonConstruct = false;
try { new startAbrupt(); } catch (e) { nonConstruct = e instanceof TypeError; }
var GenFn = Object.getPrototypeOf(function* () {}).constructor;
print("proto:", nonConstruct, startAbrupt instanceof GenFn);
// CHECK: proto: true true
// CHECK-ES5: proto: true true

// 4. Nested try/finally + switch break + sloppy switch discriminant before
//    scope declarations + yield* with clobbered global Symbol.
function* switchAndTry(k) {
  switch (k) {
    case 2:
      try { break; } finally { yield "fromSwFin"; }
  }
  return "afterSw";
}
var swIt = switchAndTry(2);
print("switch:", swIt.next().value, swIt.next().value);
// CHECK: switch: fromSwFin afterSw
// CHECK-ES5: switch: fromSwFin afterSw

function* sloppySwitchDiscr() {
  var f = 7;
  switch (yield f) {
    case 0:
      function f() {}
  }
  return typeof f;
}
var ssd = sloppySwitchDiscr();
print("switchDiscr:", ssd.next().value, ssd.next(0).value);
// CHECK: switchDiscr: 7 function
// CHECK-ES5: switchDiscr: 7 function

// 4b. Computed keys, Call4, and partially built array/object literals inside
//     conditional & logical expressions across yield.
function sum3g(a, b, c) { return a + b + c; }
function* exprLiterals(o, cond) {
  var k = o[yield "k"];
  var arr = cond ? [yield "a", 2] : [];
  var obj = cond && { v: yield "o" };
  var c4 = sum3g(1, 2, 3) + (yield "c4");
  return [k, arr[0] + arr[1], obj.v, c4].join(":");
}
var elit = exprLiterals({ key: 99 }, true);
elit.next();
elit.next("key");
elit.next(10);
elit.next(20);
print("exprLiterals:", elit.next(4).value);
// CHECK: exprLiterals: 99:12:20:10
// CHECK-ES5: exprLiterals: 99:12:20:10

var savedSym = globalThis.Symbol;
globalThis.Symbol = undefined;
function* yieldStarIntrinsic() { yield* [5, 6]; }
var ysIt = yieldStarIntrinsic();
print("yieldStarSym:", ysIt.next().value, ysIt.next().value);
globalThis.Symbol = savedSym;
// CHECK: yieldStarSym: 5 6
// CHECK-ES5: yieldStarSym: 5 6

// 5. Capturing `for (let i = 0; i < (yield); i++)` (ES6 per-iter vs ES5 shared).
function* capForLoop() {
  var fns = [];
  for (let i = 0; i < (yield i); i++) {
    fns.push(function() { return i; });
  }
  return fns.map(function(f) { return f(); }).join(":");
}
var cfIt = capForLoop();
cfIt.next();
cfIt.next(3);
cfIt.next(3);
cfIt.next(3);
print("capFor:", cfIt.next(3).value);
// CHECK: capFor: 0:1:2
// CHECK-ES5: capFor: 3:3:3

// 5b. Yield inside while(test) with WhileBodyEnv & inside for(init) with
//     ForScopedEnv (ensures unwritten loop env/carry regs are never spilled!).
function* capWhileTest() {
  var fns = [];
  var k = 0;
  while (yield k) {
    let cur = k++;
    fns.push(function() { return cur; });
  }
  return fns.map(function(f) { return f(); }).join(":");
}
var cwt = capWhileTest();
cwt.next();
cwt.next(true);
cwt.next(true);
print("capWhile:", cwt.next(false).value);
// CHECK: capWhile: 0:1
// CHECK-ES5: capWhile: 1:1

function* capForInit() {
  var fns = [];
  for (let i = (yield 99), get = () => i; i < 2; i++) {
    fns.push(get);
  }
  return fns.map(function(f) { return f(); }).join(":");
}
var cfi = capForInit();
cfi.next();
print("capForInit:", cfi.next(0).value);
// CHECK: capForInit: 0:0
// CHECK-ES5: capForInit: 2:2

// 6. Lazy object-literal generator method with 'show source' preserves toString.
var lazyObj = {
  *m() {
    'show source';
    var pad0 = "padding to exceed lazy threshold for object generator method";
    var pad1 = "additional padding ensuring lazy compilation stub is created";
    var pad2 = "and verifying outer source is recorded while inner skips it";
    void (pad0 + pad1 + pad2);
    yield 123;
  }
};
print("lazySrc:", lazyObj.m.toString().indexOf("*m()") !== -1, lazyObj.m().next().value);
// CHECK: lazySrc: true 123
// CHECK-ES5: lazySrc: true 123

// 7. Wide-mode exercise:
//    (a) >256 env slots across yield, AND
//    (b) >256 genuinely live expression temp registers across yield (`sumAll(yield 0, ..., yield 259)`).
var wideSrc = "function* wideGen() {\n";
for (var wi = 0; wi < 270; ++wi) wideSrc += "  var v" + wi + " = " + wi + ";\n";
wideSrc += "  var s = (yield v0) + (yield v269);\n";
wideSrc += "  return s + v100 + v260;\n}\n";
wideSrc += "var wIt = wideGen(); wIt.next(); wIt.next(10); wIt.next(20).value;";
print("wideGen:", eval(wideSrc));
// CHECK: wideGen: 390
// CHECK-ES5: wideGen: 390

function sumAll() {
  var total = 0;
  for (var i = 0; i < arguments.length; ++i) total += arguments[i];
  return total;
}
var wideTempsSrc = "function* wideLiveYields(fn) {\n  return fn(";
for (var ti = 0; ti < 260; ++ti) {
  if (ti > 0) wideTempsSrc += ",";
  wideTempsSrc += "(yield " + ti + ")";
}
wideTempsSrc += ");\n}\n";
wideTempsSrc +=
    "var wtIt = wideLiveYields(sumAll); var wr = wtIt.next();\n"
    + "while (!wr.done) wr = wtIt.next(wr.value);\n"
    + "wr.value;";
print("wideLiveYields:", eval(wideTempsSrc));
// CHECK: wideLiveYields: 33670
// CHECK-ES5: wideLiveYields: 33670

//    (c) Wide-mode capturing-loop fixed registers crossing register 255
//        (Spec §11.2(c): >256 capturing loops so later loop envRegs > 255!).
var wideLoopsSrc = "function* wideCapLoops() {\n  var fns = [];\n";
for (var li = 0; li < 260; ++li) {
  wideLoopsSrc +=
      "  for (let i = 0; i < 1; ++i) { fns.push(() => i + " + li + "); }\n";
}
wideLoopsSrc +=
    "  for (let j = 0; j < 2; ++j) { fns.push(() => j); yield j; }\n";
wideLoopsSrc += "  return fns[0]() + ':' + fns[259]() + ':' + fns[260]() + ':' + fns[261]();\n}\n";
wideLoopsSrc += "var wl = wideCapLoops(); wl.next(); wl.next(); wl.next().value;";
print("wideCapLoops:", eval(wideLoopsSrc));
// CHECK: wideCapLoops: 0:259:0:1
// CHECK-ES5: wideCapLoops: 1:260:2:2
