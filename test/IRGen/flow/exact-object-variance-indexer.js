/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -dump-ir -O0 %s | %FileCheck --match-full-lines %s

// D7 in doc/plans/ir-type/phase3-5-design.md and DS6 in
// doc/plans/ir-type/deep-structural-subtyping-design.md.

(function () {

// D7: an object type with an indexer is an open key set, which an IR
// exactObject (a closed field list) cannot represent, so it lowers to object.
function indexed(d: {[string]: number}): number {
  return 1;
}
// CHECK-LABEL: function indexed(d: object): number [typed]

// DS6: field variance is part of the IR type, so {+x: number}, {-x: number}
// and {x: number} lower to three types.
function readOnly(o: {+x: number}): number {
  return 1;
}
// CHECK-LABEL: function readOnly(o: exactObject(+x: number)): number [typed]
function writeOnly(o: {-x: number}): number {
  return 1;
}
// CHECK-LABEL: function writeOnly(o: exactObject(-x: number)): number [typed]
function readWrite(o: {x: number}): number {
  return 1;
}
// CHECK-LABEL: function readWrite(o: exactObject(x: number)): number [typed]

// Static fields are typed frame variables. A {x: number} value is stored into
// the {+x: number} and {-x: number} fields as is: an invariant field flows
// into a field of either variance (DS6), so {x: number} is a subtype of both
// field types and IRGen needs no narrow.
class S {
  static ro: {+x: number};
  static wo: {-x: number};
}
function store(o: {x: number}): void {
  S.ro = o;
  S.wo = o;
}
// CHECK-LABEL: function store(o: exactObject(x: number)): undefined [typed]
// CHECK:  [[O1:%[0-9]+]] = LoadFrameInst (:exactObject(x: number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.o]: exactObject(x: number)
// CHECK-NEXT:  StoreFrameInst %{{[0-9]+}}: environment, [[O1]]: exactObject(x: number), [%VS{{[0-9]+}}.ro]: uninit|exactObject(+x: number)
// CHECK:  [[O2:%[0-9]+]] = LoadFrameInst (:exactObject(x: number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.o]: exactObject(x: number)
// CHECK-NEXT:  StoreFrameInst %{{[0-9]+}}: environment, [[O2]]: exactObject(x: number), [%VS{{[0-9]+}}.wo]: uninit|exactObject(-x: number)

// The type of a write-only field bounds the value stored through it, not the
// value it replaces: w's field holds a string here. So the nonPointer flag of
// the store through w, which says that both values are non-pointers, is
// false. Through n's invariant number field, both are numbers.
function storeThrough(s: {x: number | string}, n: {x: number}): void {
  const w: {-x: number} = s;
  w.x = 7;
  n.x = 8;
}
// CHECK-LABEL: function storeThrough(s: exactObject(x: string|number), n: exactObject(x: number)): undefined [typed]
// CHECK:  PrStoreInst 7: uint31, %{{[0-9]+}}: exactObject(-x: number), 0: uint31, "x": string, false: boolean
// CHECK:  PrStoreInst 8: uint31, %{{[0-9]+}}: exactObject(x: number), 0: uint31, "x": string, true: boolean

})();
