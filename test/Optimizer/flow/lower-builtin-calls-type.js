/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcustom-opt=instsimplify,lowerbuiltincallsoptimized -Xdump-functions=call,apply -dump-ir %s | %FileCheck --match-full-lines %s

// A property named call or apply is in different slots of the two object types,
// so it is loaded by name, like the methods of Function.prototype. Its call
// gets no fast path for these, because that would lose the type of the call.

'use strict';

type Call = (x: number) => number;
type Apply = (self: any, args: any) => number;

(function (sink: any) {
  sink(function call(
    o: {call: Call, z: number} | {a: number, call: Call},
  ): number {
    return o.call(3.5) * 2;
  });

  // Only untyped functions have an arguments object.
  sink(function apply(v) {
    const o: {apply: Apply, z: number} | {a: number, apply: Apply} = v;
    return o.apply(null, arguments) * 2;
  });
})((globalThis: any).sink);

// CHECK-LABEL:function call({{.*}}): number [typed]
// CHECK-NOT:{{.*}}BranchIfBuiltinInst{{.*}}
// CHECK:  [[RES:%[0-9]+]] = CallInst [njsf] (:number) {{.*}}
// CHECK-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES]]: number, 2: {{.*}}
// CHECK:function_end

// CHECK-LABEL:function apply(v: any): any
// CHECK-NOT:{{.*}}BranchIfBuiltinInst{{.*}}
// CHECK:  [[RES:%[0-9]+]] = CallInst [njsf] (:number) {{.*}}
// CHECK-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES]]: number, 2: {{.*}}
// CHECK:function_end
