/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): calls.
// Every case prints the same in the interpreter and under the JIT. The
// forwards counter is the test's own count of forwards made; the CNT run
// checks that the helper's fast path made exactly that many.
//
// Forwards: values 4, V 3, declared 2, wFact 20 (n = 20 down to 1), this 2,
// then-calls 6, targets 12, generators 3, gc 4: 56.

var forwards = 0;

// One code block for every wrapper below: mk(f) forwards to f.
function mk(f) {
  return function w() {
    ++forwards;
    return f.apply(this, arguments);
  };
}

// The frames of a trace, without the source positions.
function frames(e) {
  return e.stack
    .split('\n')
    .slice(1)
    .map(function (l) {
      return l.trim().replace(/\(.*:[0-9]+:[0-9]+\)/, '(js)');
    })
    .join(' < ');
}

function trace(f) {
  try {
    f();
    print('no exception');
  } catch (e) {
    print(e.name + ': ' + frames(e));
  }
}

// The same, from the builtin's frame outwards: for targets whose own
// frames belong to machinery this test is not about.
function traceFromApply(f) {
  try {
    f();
    print('no exception');
  } catch (e) {
    print(
      e.name + ': ' +
        frames(e).replace(/^.* < at apply \(native\)/, 'at apply (native)'),
    );
  }
}

function show() {
  var s = String(this && this.tag) + ' ' + arguments.length + ':';
  for (var i = 0; i < arguments.length && i < 9; ++i)
    s += ' ' + typeof arguments[i] + '=' + String(arguments[i]);
  return s;
}

function sum() {
  var s = 0;
  for (var i = 0; i < arguments.length; ++i) s += arguments[i];
  return this.tag + ' ' + arguments.length + ' ' + s + ' ' +
    arguments[arguments.length - 1];
}

function thrower(x) {
  if (x === 'throw') throw new Error('thrown');
  return 'thrower ' + x;
}

// Called once each, after w() is hot: interpreted in the threshold run.
function coldOnce(x) {
  return 'cold ' + x + ' ' + arguments.length;
}
function coldThrow(x) {
  throw new Error('cold ' + x);
}

function id(x) {
  return x;
}
function thenCalls(a, b) {
  ++forwards;
  var r = show.apply(this, arguments);
  return id(r) + ' | ' + id(a) + id(b);
}

// The wrapper is called with new and forwards with a plain call.
function V() {
  ++forwards;
  this.initialize.apply(this, arguments);
}
V.prototype.initialize = function (x, y) {
  this.x = x;
  this.y = y;
  this.n = arguments.length;
  this.nt = new.target === undefined;
};

// Three declared parameters, called with fewer and with more.
function declared(a, b, c) {
  ++forwards;
  return show.apply(this, arguments);
}

// The target calls the wrapper again.
function fact(n) {
  return n <= 1 ? 1 : n * wFact(n - 1);
}
var wFact = mk(fact);

function sloppyThis() {
  return typeof this;
}
function strictThis() {
  'use strict';
  return typeof this;
}

// A strict wrapper forwards a primitive receiver as it is.
function strictWrap() {
  'use strict';
  ++forwards;
  return strictThis.apply(this, arguments);
}

function gcTarget(a, b) {
  gc();
  return a.v + b.v;
}

function* gen(a, b) {
  yield a;
  yield b;
  yield arguments.length;
}
function boom() {
  throw new Error('init');
}
function* genInit(a = boom()) {
  yield a;
}
async function asyncThrow(x) {
  throw new Error('async ' + x);
}

var recv = {tag: 'recv'};

print('values');
var wShow = mk(show);
print(wShow.call(recv));
print(wShow.call(recv, 1));
print(wShow.call(undefined, 1, 2.5, 's', null, undefined, true, 10n));
var big = [];
for (var i = 0; i < 300; ++i) big.push(i);
print(mk(sum).apply(recv, big));

for (var i = 0; i < 3; ++i) {
  var v = new V(i, 's', 4);
  print(v.x, v.y, v.n, v.nt, v instanceof V);
}
print(declared.call(recv, 1));
print(declared.call(recv, 1, 2, 3, 4, 5));
print(wFact(20));
print(mk(sloppyThis).call(5), strictWrap.call(5));

print('then calls');
for (var i = 0; i < 6; ++i) print(thenCalls.call(recv, i, 'x'));

print('targets');
var wThrower = mk(thrower);
for (var i = 0; i < 6; ++i) thrower(i);
print(wThrower(1));
trace(function () {
  wThrower('throw');
});
print(mk(coldOnce)(1, 2));
trace(function () {
  mk(coldThrow)(3);
});
print(mk(Math.max)(3, 9, 4));
trace(function () {
  mk(JSON.parse)('{');
});
var bound = show.bind(recv, 'b1', 'b2');
print(mk(bound)(3));
trace(function () {
  mk(thrower.bind(null, 'throw'))();
});
var bound2 = bound.bind(null, 'c1');
print(mk(bound2)(4, 5));
trace(function () {
  mk(thrower.bind(null).bind(null, 'throw'))();
});
var proxy = new Proxy(show, {
  apply: function (target, thisVal, args) {
    if (args[0] === 'throw') throw new Error('trap');
    return 'trap ' + thisVal.tag + ' ' + args.length + ' ' + args[1];
  },
});
print(mk(proxy).call(recv, 1, 2, 3));
traceFromApply(function () {
  mk(proxy)('throw');
});

print('generators');
var it = mk(gen)(7, 8, 9);
print(it.next().value, it.next().value, it.next().value, it.next().done);
traceFromApply(function () {
  mk(genInit)();
});
mk(asyncThrow)(5).catch(function (e) {
  // Only the frames from the async function outwards: the ones inside it
  // belong to the internal async machinery.
  print(
    'async',
    e.message,
    frames(e).replace(/^.* < at asyncThrow/, 'at asyncThrow'),
  );
});

print('gc');
var wGc = mk(gcTarget);
for (var i = 0; i < 4; ++i) {
  var a = {v: i};
  var b = {v: i * 10};
  print(wGc(a, b), a.v, b.v);
}

print('forwards', forwards);

// CHECK: values
// CHECK-NEXT: recv 0:
// CHECK-NEXT: recv 1: number=1
// CHECK-NEXT: undefined 7: number=1 number=2.5 string=s object=null undefined=undefined boolean=true bigint=10
// CHECK-NEXT: recv 300 44850 299
// CHECK-NEXT: 0 s 3 true true
// CHECK-NEXT: 1 s 3 true true
// CHECK-NEXT: 2 s 3 true true
// CHECK-NEXT: recv 1: number=1
// CHECK-NEXT: recv 5: number=1 number=2 number=3 number=4 number=5
// CHECK-NEXT: 2432902008176640000
// CHECK-NEXT: object number
// CHECK-NEXT: then calls
// CHECK-NEXT: recv 2: number=0 string=x | 0x
// CHECK-NEXT: recv 2: number=1 string=x | 1x
// CHECK-NEXT: recv 2: number=2 string=x | 2x
// CHECK-NEXT: recv 2: number=3 string=x | 3x
// CHECK-NEXT: recv 2: number=4 string=x | 4x
// CHECK-NEXT: recv 2: number=5 string=x | 5x
// CHECK-NEXT: targets
// CHECK-NEXT: thrower 1
// CHECK-NEXT: Error: at thrower (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: cold 1 2
// CHECK-NEXT: Error: at coldThrow (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: 9
// CHECK-NEXT: SyntaxError: at parse (native) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: recv 3: string=b1 string=b2 number=3
// CHECK-NEXT: Error: at thrower (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: recv 5: string=b1 string=b2 string=c1 number=4 number=5
// CHECK-NEXT: Error: at thrower (js) < at apply (native) < at w (js) < at anonymous (js) < at trace (js) < at global (js)
// CHECK-NEXT: trap recv 3 2
// CHECK-NEXT: Error: at apply (native) < at w (js) < at anonymous (js) < at traceFromApply (js) < at global (js)
// CHECK-NEXT: generators
// CHECK-NEXT: 7 8 3 true
// CHECK-NEXT: Error: at apply (native) < at w (js) < at anonymous (js) < at traceFromApply (js) < at global (js)
// CHECK-NEXT: gc
// CHECK-NEXT: 0 0 0
// CHECK-NEXT: 11 1 10
// CHECK-NEXT: 22 2 20
// CHECK-NEXT: 33 3 30
// CHECK-NEXT: forwards 56
// CHECK-NEXT: async async 5 at asyncThrow (js) < at apply (native) < at w (js) < at global (js)

// CNT: NumForwardedCalls: 56{{$}}
