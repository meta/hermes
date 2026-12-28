/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// Math, which has a hidden class of its own (a single-owner class), is made
// non-extensible, sealed, frozen, and frozen again. Fails if one of these does
// not change the object, changes more than it should, or if an add succeeds
// afterwards.

function main() {
  function add(o) {
    "use strict";
    o.zzz = 1;
  }

  function show(title) {
    print(
        title,
        Object.isExtensible(Math),
        Object.isSealed(Math),
        Object.isFrozen(Math));
    try {
      add(Math);
      print("no error");
    } catch (e) {
      print(e.name, e.message);
    }
    const d = Object.getOwnPropertyDescriptor(Math, "abs");
    print(d.value === Math.abs, d.writable, d.enumerable, d.configurable);
    print(Math.abs(-1), "zzz" in Math, Reflect.ownKeys(Math).length);
  }

  Object.preventExtensions(Math);
  show("preventExtensions");
  Object.seal(Math);
  show("seal");
  Object.freeze(Math);
  show("freeze");
  Object.freeze(Math);
  show("freeze again");
}
main();

// 46 is the property count of Math. Update it together with the count of the
// BuiltinObjectScope in lib/VM/JSLib/Math.cpp.

// CHECK-LABEL: preventExtensions false false false
// CHECK-NEXT: TypeError Cannot add new property 'zzz'
// CHECK-NEXT: true true false true
// CHECK-NEXT: 1 false 46
// CHECK-NEXT: seal false true false
// CHECK-NEXT: TypeError Cannot add new property 'zzz'
// CHECK-NEXT: true true false false
// CHECK-NEXT: 1 false 46
// CHECK-NEXT: freeze false true true
// CHECK-NEXT: TypeError Cannot add new property 'zzz'
// CHECK-NEXT: true false false false
// CHECK-NEXT: 1 false 46
// CHECK-NEXT: freeze again false true true
// CHECK-NEXT: TypeError Cannot add new property 'zzz'
// CHECK-NEXT: true false false false
// CHECK-NEXT: 1 false 46
