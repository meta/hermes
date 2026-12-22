/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Checks how a definition is compared and merged with the property that exists.
//
// A property that is neither writable nor configurable can be redefined with a
// value only if it is the same value as the current one, as SameValue compares
// them. Strings and BigInts are compared by content, not by identity.

// Redefine a read-only property whose value is `current` with `value`. Print
// whether Object.defineProperty returned the object, or the name of the error
// it threw, then the result of Reflect.defineProperty.
function redefine(name, current, value) {
  var o = Object.defineProperty({}, "p", {value: current});
  var res;
  try {
    res = Object.defineProperty(o, "p", {value: value}) === o;
  } catch (e) {
    res = e.name;
  }
  print(name, res, Reflect.defineProperty(o, "p", {value: value}));
}

// The strings and BigInts are computed at run time, so equal ones are different
// objects in the heap.
var zero = Number("0");
function str(s) {
  return s.split("").join("");
}

redefine("equal-string", str("abc"), str("abc"));
// CHECK: equal-string true true
redefine("equal-utf16-string", str("ab\u0416"), str("ab\u0416"));
// CHECK-NEXT: equal-utf16-string true true
redefine("different-string", str("abc"), str("abd"));
// CHECK-NEXT: different-string TypeError false
redefine("equal-bigint", BigInt(str("12345")), BigInt(str("12345")));
// CHECK-NEXT: equal-bigint true true
redefine("different-bigint", BigInt(str("12345")), BigInt(str("12346")));
// CHECK-NEXT: different-bigint TypeError false

redefine("number", 1.5, 1.5);
// CHECK-NEXT: number true true
redefine("different-number", 1.5, 2.5);
// CHECK-NEXT: different-number TypeError false
redefine("nan", NaN, zero / zero);
// CHECK-NEXT: nan true true
// SameValue tells the two zeros apart.
redefine("minus-zero", -0, -zero);
// CHECK-NEXT: minus-zero true true
redefine("plus-to-minus-zero", 0, -0);
// CHECK-NEXT: plus-to-minus-zero TypeError false
redefine("minus-to-plus-zero", -0, 0);
// CHECK-NEXT: minus-to-plus-zero TypeError false
redefine("string-to-number", str("1"), 1);
// CHECK-NEXT: string-to-number TypeError false

// An attribute that the descriptor gives is set, to false too, and one that it
// does not give keeps its value. The same holds for the getter and the setter.
var g1 = () => 1, g2 = () => 2, s1 = v => {}, s2 = v => {};
var names = new Map([[g1, "g1"], [g2, "g2"], [s1, "s1"], [s2, "s2"]]);

// Define `first`, then `second`, and print the property.
function merge(name, first, second) {
  var o = Object.defineProperty({}, "p", first);
  Object.defineProperty(o, "p", second);
  var d = Object.getOwnPropertyDescriptor(o, "p");
  var res = [];
  for (var k in d)
    res.push(k[0] + "=" + (names.get(d[k]) || d[k]));
  print(name, res.join(" "));
}

var all = {value: 1, writable: true, enumerable: true, configurable: true};
merge("writable-false", all, {writable: false});
// CHECK-NEXT: writable-false v=1 w=false e=true c=true
merge("enumerable-false", all, {enumerable: false});
// CHECK-NEXT: enumerable-false v=1 w=true e=false c=true
merge("configurable-false", all, {configurable: false});
// CHECK-NEXT: configurable-false v=1 w=true e=true c=false
merge("value-only", all, {value: 2});
// CHECK-NEXT: value-only v=2 w=true e=true c=true
merge("value-and-false", all, {value: 2, enumerable: false});
// CHECK-NEXT: value-and-false v=2 w=true e=false c=true
var none = {value: 1, configurable: true};
merge("writable-true", none, {writable: true});
// CHECK-NEXT: writable-true v=1 w=true e=false c=true
merge("enumerable-true", none, {enumerable: true});
// CHECK-NEXT: enumerable-true v=1 w=false e=true c=true

var pair = {get: g1, set: s1, enumerable: true, configurable: true};
merge("getter-only", pair, {get: g2});
// CHECK-NEXT: getter-only g=g2 s=s1 e=true c=true
merge("setter-only", pair, {set: s2});
// CHECK-NEXT: setter-only g=g1 s=s2 e=true c=true
merge("accessor-enumerable", pair, {enumerable: false});
// CHECK-NEXT: accessor-enumerable g=g1 s=s1 e=false c=true
merge("accessor-to-data", pair, {value: 3});
// CHECK-NEXT: accessor-to-data v=3 w=false e=true c=true
merge("data-to-accessor", all, {get: g1});
// CHECK-NEXT: data-to-accessor g=g1 s=undefined e=true c=true
