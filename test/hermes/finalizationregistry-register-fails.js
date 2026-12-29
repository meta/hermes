/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xmicrotask-queue -O -gc-sanitize-handles=0 -gc-init-heap=18M -gc-max-heap=18M %s | %FileCheck --match-full-lines %s
// REQUIRES: gc_hades, !slow_debug

"use strict";

// When register() fails because the storage of the registry can't grow, the
// registry must not count the cell that it didn't add. The next cleanup checks
// that the count matches the cells that are left.

print("finalizationregistry register fails");
// CHECK-LABEL: finalizationregistry register fails

var registry = new FinalizationRegistry(function (value) {
  print("cleanup", value);
});
var alive = {};
var token = {};
registry.register(alive, "alive");

setTimeout(function () {
  // Symbols take no space in the GC heap. With this heap limit there is room
  // for the cells, but not for growing their storage above 262144 elements.
  // The initial size is the same, so that the GC doesn't compact the heap
  // before that. Compaction needs extra space, depending on the timing.
  var numRegistered = 0;
  try {
    while (true) {
      registry.register(Symbol(), "symbol", token);
      ++numRegistered;
    }
  } catch (e) {
    print(e.name, numRegistered);
  }
  // CHECK-NEXT: RangeError 262143

  // Leave two cells, so that the next cleanup shrinks the storage. The target
  // of one of them is dead after the next GC.
  print(registry.unregister(token));
  // CHECK-NEXT: true
  registry.register({}, "dead");
}, 0);

setTimeout(function () {
  gc();
}, 0);
// CHECK-NEXT: cleanup dead

setTimeout(function () {
  print("done");
  // CHECK-NEXT: done
}, 0);
