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

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): the
// forwarding function catches what the target throws. The handler is chosen
// by the SavedIP of the builtin's frame, which the helper writes.
//
// Forwards: a round that throws makes 10 (5 wrappers, 5 again()), one that
// returns makes 5. premade 2 * 2, compiled 3 * 10 + 5, interpreted 5 * 2,
// native 10 + 5, bound 10 + 5: 79.

// The forwarding function has the try. T is the target of every forward.
var T;
var fin = 0;

function ok(x) {
  return 'ok ' + x;
}
function noThrow() {
  return 1;
}
function id(x) {
  return x;
}
// A second forwarding function, called from the handlers. It makes an
// ordinary call after its forward, which needs the stack pointer back where
// it was.
function again() {
  var r = ok.apply(this, arguments);
  return id(r);
}

function wCatch() {
  try {
    return T.apply(this, arguments);
  } catch (e) {
    var o = {m: e.name};
    return 'caught ' + o.m + ', ' + again(1);
  }
}

function wFinally() {
  try {
    return T.apply(this, arguments);
  } finally {
    ++fin;
  }
}
function outFinally(x) {
  try {
    return wFinally(x);
  } catch (e) {
    var o = {m: e.name};
    return 'outer caught ' + o.m + ' fin=' + fin + ', ' + again(2);
  }
}

// The forward is in the inner region. noThrow() is called in the outer
// region only, at the same outgoing frame.
function wInner() {
  try {
    noThrow();
    try {
      return T.apply(this, arguments);
    } catch (e) {
      var o = {m: e.name};
      return 'inner handler ' + o.m + ', ' + again(3);
    }
  } catch (e) {
    return 'outer handler ' + e.name;
  }
}

// The forward is between the two regions. noThrow() is called in the inner
// one.
function wBetween() {
  try {
    try {
      noThrow();
    } catch (e) {
      return 'inner handler ' + e.name;
    }
    return T.apply(this, arguments);
  } catch (e) {
    var o = {m: e.name};
    return 'outer handler ' + o.m + ', ' + again(4);
  }
}

function wRethrow() {
  try {
    return T.apply(this, arguments);
  } catch (e) {
    throw new RangeError('rethrown ' + e.name);
  }
}
function outRethrow(x) {
  try {
    return wRethrow(x);
  } catch (e) {
    var o = {m: e.name};
    return o.m + ' ' + e.message + ', ' + again(5);
  }
}

// The nested shapes go first: they are the ones a stale SavedIP sends to the
// wrong handler, and nothing before them in a round can fail on it.
function round(arg) {
  print(wInner(arg));
  print(wBetween(arg));
  print(wCatch(arg));
  print(outFinally(arg));
  print(outRethrow(arg));
}

// Throws a value made before the call. No stack trace is recorded during
// the forward, so the catch dispatch is the only reader of the builtin's
// frame, and a wrong SavedIP shows as the wrong handler.
var premade = new Error('premade');
function throwPremade() {
  throw premade;
}

function thrower(x) {
  if (x === 'no') return 'returned';
  throw new Error('thrown');
}
// Called once each, after the wrappers are hot: interpreted in the threshold
// run.
function cold1() {
  throw new TypeError('cold');
}
function cold2() {
  throw new TypeError('cold');
}
function cold3() {
  throw new TypeError('cold');
}
function cold4() {
  throw new TypeError('cold');
}
function cold5() {
  throw new TypeError('cold');
}

print('premade');
T = throwPremade;
print(wInner());
print(wBetween());

print('compiled');
T = thrower;
for (var i = 0; i < 3; ++i) round('yes');
round('no');

print('interpreted');
T = cold1;
print(wInner());
T = cold2;
print(wBetween());
T = cold3;
print(wCatch());
T = cold4;
print(outFinally());
T = cold5;
print(outRethrow());

print('native');
T = JSON.parse;
round('{');
round('1');

print('bound');
T = thrower.bind(null);
round('yes');
round('no');

// CHECK: premade
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: compiled
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=1, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=2, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=3, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: interpreted
// CHECK-NEXT: inner handler TypeError, ok 3
// CHECK-NEXT: outer handler TypeError, ok 4
// CHECK-NEXT: caught TypeError, ok 1
// CHECK-NEXT: outer caught TypeError fin=5, ok 2
// CHECK-NEXT: RangeError rethrown TypeError, ok 5
// CHECK-NEXT: native
// CHECK-NEXT: inner handler SyntaxError, ok 3
// CHECK-NEXT: outer handler SyntaxError, ok 4
// CHECK-NEXT: caught SyntaxError, ok 1
// CHECK-NEXT: outer caught SyntaxError fin=6, ok 2
// CHECK-NEXT: RangeError rethrown SyntaxError, ok 5
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: bound
// CHECK-NEXT: inner handler Error, ok 3
// CHECK-NEXT: outer handler Error, ok 4
// CHECK-NEXT: caught Error, ok 1
// CHECK-NEXT: outer caught Error fin=8, ok 2
// CHECK-NEXT: RangeError rethrown Error, ok 5
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned
// CHECK-NEXT: returned

// CNT: NumForwardedCalls: 79{{$}}
