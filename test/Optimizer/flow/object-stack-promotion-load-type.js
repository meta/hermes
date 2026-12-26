/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcustom-opt=simplestackpromotion,mem2reg,typeinference,instsimplify,objectstackpromotion -Xdump-functions=number,push -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -O -Xdump-functions=returned -dump-ir %s | %FileCheck --match-full-lines --check-prefix=RETURN %s

// The field x is in different slots of the two object types, so it is loaded by
// name. When the object is promoted to the stack, the load must stay a number
// for the multiplication.

'use strict';

(function (sink: any) {
  sink(function number(x: number): number {
    const a: {x: number, y: number} = {x, y: 2.5};
    const o: {x: number, y: number} | {a: string, x: number} = a;
    return o.x * 2;
  });

  // stringLength() never gets the object, but the compiler does not know that.
  // The load must stay a number for the return.
  const stringLength: any = (s: string): number => s.length;
  const apply = (f: (a: any) => number, x: any): number => f(x);
  sink(function returned(v: any): number {
    const o: any = {length: 'a', z: v};
    if (typeof v === 'number' && typeof v === 'string')
      return apply(stringLength, o);
    return 2.5;
  });

  // Any value can be added to an array: no narrow.
  sink(function push(x: number): any {
    const a: {x: number, y: number} = {x, y: 2.5};
    const o: {x: number, y: number} | {a: string, x: number} = a;
    return [o.x];
  });
})((globalThis: any).sink);

// CHECK-LABEL:function number(x: number): number{{.*}}
// CHECK:  [[LOAD:%[0-9]+]] = LoadStackInst (:any) %{{[0-9]+}}: any
// CHECK-NEXT:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) [[LOAD]]: any
// CHECK-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[X]]: number, 2: {{.*}}
// CHECK:function_end

// RETURN-LABEL:function returned(v: any): number{{.*}}
// RETURN:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) "a": string
// RETURN-NEXT:{{ +}}ReturnInst [[X]]: number
// RETURN:function_end

// CHECK-LABEL:function push(x: number): array(number){{.*}}
// CHECK:  [[LOAD:%[0-9]+]] = LoadStackInst (:any) %{{[0-9]+}}: any
// CHECK-NEXT:{{ +}}FastArrayPushInst [[LOAD]]: any, %{{[0-9]+}}: array(number)
// CHECK:function_end
