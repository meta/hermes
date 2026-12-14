/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -g2 %s | %FileCheck --match-full-lines %s

// A stack trace through the fast paths of f.call() and f.apply(x, arguments)
// reports the location of the call.

function fail() {
  throw new Error('boom');
}

function viaCall(f, x) {
  return f.call(null, x);
}

function viaApply(f) {
  return f.apply(this, arguments);
}

function frameOf(name, fn) {
  try {
    fn();
  } catch (e) {
    return e.stack.split('\n').find(l => l.includes('at ' + name + ' ')).trim();
  }
}

print(frameOf('viaCall', () => viaCall(fail, 1)));
// CHECK: at viaCall ({{.*}}call-fastpath-stack-location.js:18:16)
print(frameOf('viaApply', () => viaApply(fail, 1)));
// CHECK-NEXT: at viaApply ({{.*}}call-fastpath-stack-location.js:22:17)
