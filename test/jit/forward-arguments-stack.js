/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off -max-register-stack=1024 %s > %t.int
// RUN: %FileCheck --match-full-lines %s < %t.int
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -max-register-stack=1024 %s > %t.force && diff %t.int %t.force
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -max-register-stack=1024 %s > %t.thr && diff %t.int %t.thr
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines --check-prefix=DEFAULT %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -max-register-stack=4194304 %s | %FileCheck --match-full-lines --check-prefix=DEFAULT %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): the
// register stack boundary. With 1024 registers the forward in wMax() stops
// fitting at some argument count below 1024; the interpreter's count is the
// reference and the JIT runs must print the same. The helper declines when
// fewer than the target's frame plus the 32-register reserve are free, as
// the builtin does.
//
// Neither DEFAULT run reaches the sweep's boundary. With the default
// register stack the recursion ends when the register stack does, through
// the helper's decline. With 4194304 registers it ends when the native
// stack does, which the helper does not check itself and leaves to the
// callee.

function wMax() {
  return Math.max.apply(this, arguments);
}

// The largest argument count the forward in wMax() has room for. The target
// is native, so nothing but the forward's own frame is allocated.
function sweep(limit) {
  var a = [];
  var largest = -1;
  var successes = 0;
  for (var n = 0; n <= limit; ++n) {
    try {
      if (wMax.apply(null, a) !== (n === 0 ? -Infinity : n - 1))
        throw new Error('wrong result for ' + n);
      largest = n;
      ++successes;
    } catch (e) {
      if (!(e instanceof RangeError)) throw e;
    }
    a.push(n);
  }
  return largest + ' ' + (successes === largest + 1);
}

function rec() {
  return rec.apply(this, arguments);
}

print('sweep', sweep(1024));
try {
  rec(1, 2);
} catch (e) {
  print('recursion', e.name);
}
print('after', wMax(1, 5, 3));

// CHECK: sweep {{[0-9][0-9][0-9]}} true
// CHECK-NEXT: recursion RangeError
// CHECK-NEXT: after 5

// DEFAULT: sweep 1024 true
// DEFAULT-NEXT: recursion RangeError
// DEFAULT-NEXT: after 5
