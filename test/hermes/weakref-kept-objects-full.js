/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xmicrotask-queue -O -gc-sanitize-handles=0 -gc-init-heap=4M -gc-max-heap=12M %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -O -Wx,-Xmicrotask-queue,-gc-sanitize-handles=0,-gc-init-heap=4M,-gc-max-heap=12M %s | %FileCheck --match-full-lines %s
// REQUIRES: !slow_debug

"use strict";

// The targets of WeakRefs created or dereferenced in a job are kept alive until
// the job ends. Check that running out of heap for them throws an exception,
// and that nothing crashes afterwards.

print("weakref kept objects full");
// CHECK-LABEL: weakref kept objects full

var early = {name: "early"};
var weak = new WeakRef(early);

setTimeout(function () {
  // Symbols take no space in the GC heap, so nearly all of it is the table of
  // targets, and it is the growth of that table that fails. How many targets
  // fit depends on the GC, the heap segment size and the size of heap values,
  // but never this many with segments of up to 16 MB.
  try {
    for (var i = 0; i <= 2097152; ++i) new WeakRef(Symbol());
    print("FAIL: constructor did not throw");
  } catch (e) {
    print("constructor", e.name);
  }
  // CHECK-NEXT: constructor RangeError

  // This target is not in the full table, so adding it fails too.
  try {
    weak.deref();
    print("FAIL: deref did not throw");
  } catch (e) {
    print("deref", e.name);
  }
  // CHECK-NEXT: deref RangeError

  // Finalize whatever the failed constructor left behind.
  gc();

  setTimeout(function () {
    // The targets are released at the end of the job.
    print("next job", weak.deref().name);
    // CHECK-NEXT: next job early
  }, 0);
}, 0);
