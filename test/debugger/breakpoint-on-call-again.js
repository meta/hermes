/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb %s < %s.debug | %FileCheckOrRegen --match-full-lines %s
// REQUIRES: debugger

// A breakpoint on a call or a return must stop every time.

function fn() {
  print('fn');
}

function onCall(a) {
  fn();
  return a;
}

function onReturn(a) {
  return a;
}

// No other JS function runs between the calls in these loops.
var nativeFn = Math.abs;
function onNativeCall() {
  for (var i = 0; i < 3; ++i) {
    nativeFn(i);
  }
}
function onThrowingNativeCall() {
  for (var i = 0; i < 3; ++i) {
    try {
      nativeFn(Symbol());
    } catch (e) {}
  }
}

function throwing() {
  throw 1;
}
function onThrowingCall() {
  for (var i = 0; i < 3; ++i) {
    try {
      throwing();
    } catch (e) {}
  }
}

// The return is the next instruction after the call.
function recurse(n) {
  if (n === 0) return 0;
  return recurse(n - 1);
}

// The native function throws after the comparator has returned a symbol.
function compare(a) {
  if (a === 1) {
    try {
      [Symbol(), Symbol()].sort(compare);
    } catch (e) {}
  }
  return a;
}

function onDebuggerStatementAndCall() {
  debugger;
  fn();
}

debugger;

print('call of a JS function');
onCall(1);
onCall(2);
onCall(3);

print('return to a native function');
[1, 2, 3].forEach(onReturn);

print('call of a native function');
onNativeCall();

print('call of a native function that throws');
onThrowingNativeCall();

print('call of a JS function that throws');
onThrowingCall();

print('return after a recursive call');
recurse(3);

print('return to a native function that throws');
compare(1);

print('debugger statement and call');
onDebuggerStatementAndCall();
onDebuggerStatementAndCall();

print('calls in an expression that the debugger evaluates');
debugger;
onCall(4);
onReturn(5);

print('evaluate a call that the current function is about to make');
onDebuggerStatementAndCall();
print('end');

// Auto-generated content below. Please do not modify manually.

// CHECK:Break on 'debugger' statement in global: {{.*}}breakpoint-on-call-again.js[3]:73:1
// CHECK-NEXT:Set breakpoint 1 at {{.*}}breakpoint-on-call-again.js[3]:18:5
// CHECK-NEXT:Set breakpoint 2 at {{.*}}breakpoint-on-call-again.js[3]:23:3
// CHECK-NEXT:Set breakpoint 3 at {{.*}}breakpoint-on-call-again.js[3]:30:13
// CHECK-NEXT:Set breakpoint 4 at {{.*}}breakpoint-on-call-again.js[3]:36:15
// CHECK-NEXT:Set breakpoint 5 at {{.*}}breakpoint-on-call-again.js[3]:47:15
// CHECK-NEXT:Set breakpoint 6 at {{.*}}breakpoint-on-call-again.js[3]:55:3
// CHECK-NEXT:Set breakpoint 7 at {{.*}}breakpoint-on-call-again.js[3]:65:3
// CHECK-NEXT:Set breakpoint 8 at {{.*}}breakpoint-on-call-again.js[3]:69:3
// CHECK-NEXT:Set breakpoint 9 at {{.*}}breakpoint-on-call-again.js[3]:70:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:call of a JS function
// CHECK-NEXT:Break on breakpoint 1 in onCall: {{.*}}breakpoint-on-call-again.js[3]:18:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:Break on breakpoint 1 in onCall: {{.*}}breakpoint-on-call-again.js[3]:18:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:Break on breakpoint 1 in onCall: {{.*}}breakpoint-on-call-again.js[3]:18:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:return to a native function
// CHECK-NEXT:Break on breakpoint 2 in onReturn: {{.*}}breakpoint-on-call-again.js[3]:23:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 2 in onReturn: {{.*}}breakpoint-on-call-again.js[3]:23:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 2 in onReturn: {{.*}}breakpoint-on-call-again.js[3]:23:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:call of a native function
// CHECK-NEXT:Break on breakpoint 3 in onNativeCall: {{.*}}breakpoint-on-call-again.js[3]:30:13
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 3 in onNativeCall: {{.*}}breakpoint-on-call-again.js[3]:30:13
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 3 in onNativeCall: {{.*}}breakpoint-on-call-again.js[3]:30:13
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:call of a native function that throws
// CHECK-NEXT:Break on breakpoint 4 in onThrowingNativeCall: {{.*}}breakpoint-on-call-again.js[3]:36:15
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 4 in onThrowingNativeCall: {{.*}}breakpoint-on-call-again.js[3]:36:15
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 4 in onThrowingNativeCall: {{.*}}breakpoint-on-call-again.js[3]:36:15
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:call of a JS function that throws
// CHECK-NEXT:Break on breakpoint 5 in onThrowingCall: {{.*}}breakpoint-on-call-again.js[3]:47:15
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 5 in onThrowingCall: {{.*}}breakpoint-on-call-again.js[3]:47:15
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 5 in onThrowingCall: {{.*}}breakpoint-on-call-again.js[3]:47:15
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:return after a recursive call
// CHECK-NEXT:Break on breakpoint 6 in recurse: {{.*}}breakpoint-on-call-again.js[3]:55:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 6 in recurse: {{.*}}breakpoint-on-call-again.js[3]:55:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 6 in recurse: {{.*}}breakpoint-on-call-again.js[3]:55:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:return to a native function that throws
// CHECK-NEXT:Break on breakpoint 7 in compare: {{.*}}breakpoint-on-call-again.js[3]:65:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 7 in compare: {{.*}}breakpoint-on-call-again.js[3]:65:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:debugger statement and call
// CHECK-NEXT:Break on breakpoint 8 in onDebuggerStatementAndCall: {{.*}}breakpoint-on-call-again.js[3]:69:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 9 in onDebuggerStatementAndCall: {{.*}}breakpoint-on-call-again.js[3]:70:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:Break on breakpoint 8 in onDebuggerStatementAndCall: {{.*}}breakpoint-on-call-again.js[3]:69:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 9 in onDebuggerStatementAndCall: {{.*}}breakpoint-on-call-again.js[3]:70:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:calls in an expression that the debugger evaluates
// CHECK-NEXT:Break on 'debugger' statement in global: {{.*}}breakpoint-on-call-again.js[3]:103:1
// CHECK-NEXT:fn
// CHECK-NEXT:8
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 1 in onCall: {{.*}}breakpoint-on-call-again.js[3]:18:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:Break on breakpoint 2 in onReturn: {{.*}}breakpoint-on-call-again.js[3]:23:3
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:evaluate a call that the current function is about to make
// CHECK-NEXT:Break on breakpoint 8 in onDebuggerStatementAndCall: {{.*}}breakpoint-on-call-again.js[3]:69:3
// CHECK-NEXT:fn
// CHECK-NEXT:undefined
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:Break on breakpoint 9 in onDebuggerStatementAndCall: {{.*}}breakpoint-on-call-again.js[3]:70:5
// CHECK-NEXT:Continuing execution
// CHECK-NEXT:fn
// CHECK-NEXT:end
