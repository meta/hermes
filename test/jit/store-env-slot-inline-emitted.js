/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// What StoreToEnvironment, StoreNPToEnvironment and PutOwnBySlotIdx emit:
// the stores that need no write barrier inline, and the rest out of line.
// The two environment stores share the function's store thunk, which runs
// the write barrier predicate and hands what that declines to the runtime;
// PutOwnBySlotIdx keeps its helper. store-inline-env-slot.js and
// store-snapshot-barrier.js run the stores against a collecting heap; this
// file only looks at what is emitted, and only at the comments and labels,
// which are the same on every backend.

function makeCounter() {
  var num = 0; // StoreNPToEnvironment
  var obj = null;
  return {
    setObj: function setObj(v) {
      obj = v; // StoreToEnvironment
    },
    get: function get() {
      return [num, obj];
    },
  };
}

var c = makeCounter();
c.setObj({});
print(c.get().length);

// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'makeCounter'
// CHECK: // StoreNPToEnvironment
// CHECK: // Inline store of a non-pointer
// CHECK: // PutOwnBySlotIdx
// CHECK: // Inline store into the young generation
// CHECK: // Slow path: StoreNPToEnvironment
// CHECK-NEXT: {{^}}SLOW_{{[0-9]+}}:
// CHECK: {{(call|bl)}} STORE_HV
// CHECK: // Slow path: PutOwnBySlotIdx
// CHECK: // call _sh_prstore_direct
// One store thunk serves the function. It is the barrier predicate, with
// the snapshot barrier in its own thunk, and ends in a jump to the runtime.
// CHECK: {{^}}// Store thunk
// CHECK-NEXT: {{^}}STORE_HV:
// CHECK: // Inline store with barrier predicate
// CHECK: // Snapshot barrier
// CHECK: {{(call|bl)}} SNAPSHOT_HV
// CHECK: // {{(jmp|b)}} _jit_store_hv_slot
// CHECK: {{^}}// Snapshot barrier thunk
// CHECK-NEXT: {{^}}SNAPSHOT_HV:
// CHECK-NOT: {{^}}STORE_HV:
// CHECK: JIT compilation of FunctionID {{[0-9]+}}, 'setObj'
// CHECK: // StoreToEnvironment
// CHECK: // Inline store into the young generation
// CHECK: // Slow path: StoreToEnvironment
// CHECK: {{(call|bl)}} STORE_HV
// CHECK: {{^}}// Store thunk
// CHECK: {{^}}2{{$}}
