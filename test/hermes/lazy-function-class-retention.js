/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xmicrotask-queue -O %s | %FileCheck --match-full-lines %s

// A cache hit in getLazyHiddenClassForPrototype must overwrite the
// clazzForPrototypeTmp root. Otherwise the class seeded by Object.create(P)
// keeps P alive after every other reference is gone. Nothing here may
// create an object between step 2 and the creation loop, and the check runs
// in the next job, after the host has released the WeakRef's hold on P.

var sink = new Array(1000);
var P = {};
var ref = new WeakRef(P);
setTimeout(check, 0);

function check() {
  gc();
  print(ref.deref() === undefined);
}

Object.create(P);
P = undefined;
for (var i = 0; i < sink.length; ++i)
  sink[i] = function () {};

// CHECK: true
