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

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): targets
// the helper declines, which go to the builtin and raise there.
//
// Forwards: wOk 6. wObj and wPrim decline; wOwn fails the compiler's guard
// and never reaches the builtin.

// A target that is not callable. The compiler lowers o.apply(this,
// arguments) whatever o is, behind a guard that o.apply is the real
// Function.prototype.apply, so the builtin's first argument is o.
var o = {apply: Function.prototype.apply};
function wObj() {
  return o.apply(this, arguments);
}
Number.prototype.apply = Function.prototype.apply;
var prim = 5;
function wPrim() {
  return prim.apply(this, arguments);
}
function ok(x) {
  return 'ok ' + x;
}
function wOk() {
  return ok.apply(this, arguments);
}

// A target with its own apply: the guard fails and the forward is an
// ordinary call of that method.
function own() {}
own.apply = function (t, args) {
  return 'own apply ' + args.length;
};
function wOwn() {
  return own.apply(this, arguments);
}

function attempt(f) {
  try {
    print(f(1, 2));
  } catch (e) {
    print(e.name + ': ' + e.message);
  }
}

for (var i = 0; i < 6; ++i) {
  attempt(wObj);
  attempt(wPrim);
  attempt(wOk);
  attempt(wOwn);
}

// CHECK: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2
// CHECK-NEXT: TypeError: Object is not a function
// CHECK-NEXT: TypeError: 5 is not a function
// CHECK-NEXT: ok 1
// CHECK-NEXT: own apply 2

// CNT: NumForwardedCalls: 6{{$}}
