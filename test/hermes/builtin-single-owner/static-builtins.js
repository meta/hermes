/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O -fstatic-builtins %s | %FileCheck --match-full-lines %s

// Loading code compiled with static builtins makes the listed methods of the
// built-in objects read-only and marks them as static builtins, through a bulk
// update of the property flags. Math has a hidden class of its own (a
// single-owner class) by then. Fails if the update misses a listed method,
// changes one that is not listed, or loses the static builtin mark: only the
// mark makes the assignment in loose code throw.

function main() {
  // The receiver is a parameter so that the compiler doesn't see that the
  // target is a static builtin.
  function set(o) {
    o.abs = 1;
  }

  function show(name) {
    const d = Object.getOwnPropertyDescriptor(Math, name);
    print(name, d.writable, d.configurable);
  }

  show("abs");
  show("random");
  print(Math.abs(-1), Reflect.ownKeys(Math).length);
  try {
    set(Math);
    print("no error");
  } catch (e) {
    print(e.name, e.message);
  }
  Math.zzz = 5;
  print(Math.zzz, Math.max(1, 2), Math.abs(-1), Reflect.ownKeys(Math).length);
}
main();

// 46 is the property count of Math, and 47 is one more. Update them together
// with the count of the BuiltinObjectScope in lib/VM/JSLib/Math.cpp.

// CHECK-LABEL: abs false false
// CHECK-NEXT: random true true
// CHECK-NEXT: 1 46
// CHECK-NEXT: TypeError Attempting to override read-only builtin method 'abs'
// CHECK-NEXT: 5 2 1 47
