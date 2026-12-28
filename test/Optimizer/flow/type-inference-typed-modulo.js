/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O4 -Xdump-functions=hash,chain -dump-ir %s 2>&1 | %FileCheck --match-full-lines %s

// In both functions `v` is known to be a uint32 only after each `%` has become
// an FModuloInst of type `number`. Type inference must narrow them together with
// all other types: a `%` whose type is seen by others only when the pass runs
// again would stay `number` if it is its own dividend, as in `hash`, and each
// run would narrow only one more in `chain`. That would exceed the number of
// times that the passes are run at -O4, with a warning.

(function main() {
  function hash(n: number, p: any): number {
    let v: number = 1.5;
    print(v);
    v = n >>> 0;
    while (p()) v = v % 1000;
    return v;
  }

  function chain(n: number, p: any): number {
    let v: number = 1.5;
    print(v);
    v = n >>> 0;
    let t: number = v % 1000;
    if (p()) t = 1;
    t = t % 999;
    if (p()) t = 2;
    t = t % 998;
    if (p()) t = 3;
    t = t % 997;
    if (p()) t = 4;
    t = t % 996;
    if (p()) t = 5;
    t = t % 995;
    if (p()) t = 6;
    t = t % 994;
    if (p()) t = 7;
    t = t % 993;
    if (p()) t = 8;
    t = t % 992;
    if (p()) t = 9;
    t = t % 991;
    if (p()) t = 10;
    t = t % 990;
    if (p()) t = 11;
    t = t % 989;
    if (p()) t = 12;
    t = t % 988;
    if (p()) t = 13;
    t = t % 987;
    if (p()) t = 14;
    t = t % 986;
    if (p()) t = 15;
    t = t % 985;
    if (p()) t = 16;
    t = t % 984;
    if (p()) t = 17;
    t = t % 983;
    if (p()) t = 18;
    t = t % 982;
    if (p()) t = 19;
    t = t % 981;
    if (p()) t = 20;
    t = t % 980;
    return t;
  }

  globalThis.x = [hash, chain];
})();

// CHECK-NOT:{{.*}}max iterations{{.*}}
// CHECK-LABEL:function hash(n: number, p: any): uint32 [typed]
// CHECK:  {{.*}} = PhiInst (:uint32) {{.*}}
// CHECK:  {{.*}} = FModuloInst (:uint31) {{.*}}: uint32, 1000: uint31
// CHECK-LABEL:function chain(n: number, p: any): uint31 [typed]
// CHECK-NOT:{{.*}} = {{(FModuloInst|PhiInst)}} (:number){{.*}}
// CHECK:  {{.*}} = FModuloInst (:uint31) {{.*}}: uint31, 980: uint31
// CHECK-LABEL:function_end
