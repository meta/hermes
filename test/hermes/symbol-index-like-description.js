/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Check that a Symbol whose description is an index is not an array index.

var s = Symbol("5");
var r = Symbol.for("4");
var a = [1, 2, 3, 4, 5, 6];
a[s] = "sym";
a[r] = "reg";
// An index-like named property: the class has index-like properties
// whether or not symbols count as such, so truncation walks the named
// properties and must skip the symbols.
Object.defineProperty(a, "3", {writable: false});
print(JSON.stringify(Object.getOwnPropertyDescriptor(a, "3")));
// CHECK: {"value":4,"writable":false,"enumerable":true,"configurable":true}
a.length = 2;
print(a.length, String(a[s]), String(a[r]), s in a, r in a,
      Object.getOwnPropertySymbols(a).length,
      String(Object.getOwnPropertyDescriptor(a, "3")));
// CHECK-NEXT: 2 sym reg true true 2 undefined

// A non-configurable Symbol property must not stop the truncation.
var t = Symbol("5");
var b = [1, 2, 3, 4, 5, 6];
Object.defineProperty(b, t, {value: "t"});
// Here too, truncation must walk the named properties to meet the symbol.
Object.defineProperty(b, "3", {writable: false});
print(Reflect.set(b, "length", 2), b.length, b[t]);
// CHECK-NEXT: true 2 t
