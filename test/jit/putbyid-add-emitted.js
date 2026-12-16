/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// What a PutById site that has cached a property add emits: a call to the
// function's add thunk ahead of the helper call, and one thunk for the
// function. putbyid-add.js runs the adds; this file only looks at the
// comments and labels, which are the same on every backend.
//
// Threshold mode, not -Xjit=force: a site calls the thunk only when its
// write cache entry has an add cache entry at compile time, which needs the
// function to have run interpreted first.

// Both sites only ever add, so their write caches name no class and the
// add is all that goes ahead of the helper.
function Point(x, y) {
  this.x = x;
  this.y = y;
}

// A site that stores to an existing property of one class and adds to
// another: the add follows the two store tiers.
function setP(o, v) {
  o.p = v;
}

var sum = 0;
for (var i = 0; i < 20; ++i) {
  var pt = new Point(i, i + 1);
  var has = {p: 0};
  setP(has, i);
  setP(has, i);
  var fresh = {q: 0};
  setP(fresh, i);
  sum += pt.x + pt.y + has.p + fresh.p;
}
print(sum);

// setP is compiled first: it is called three times as often.
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'setP'
// CHECK: // Put to object specialization
// CHECK: // Write property cache
// CHECK: // Inline store with barrier predicate
// CHECK: // Cached property add
// CHECK: {{(call|bl)}} PUT_ADD
// CHECK: // call _jit_put_by_id
// CHECK: {{^}}// PutById add thunk
// CHECK-NEXT: {{^}}PUT_ADD:
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'Point'
// CHECK: // PutById
// CHECK-NOT: // Write property cache
// CHECK: // Cached property add
// CHECK: {{(call|bl)}} PUT_ADD
// CHECK: // call _jit_put_by_id
// CHECK: // PutById
// CHECK: // Cached property add
// CHECK: {{(call|bl)}} PUT_ADD
// CHECK: // call _jit_put_by_id
// CHECK: {{^}}// PutById add thunk
// CHECK-NEXT: {{^}}PUT_ADD:
// CHECK-NOT: {{^}}PUT_ADD:
// CHECK: {{^}}780{{$}}
