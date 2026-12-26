/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcustom-opt=simplestackpromotion,mem2reg,instsimplify,functionanalysis,funcsigopts -Xdump-functions=twice,same,fits -dump-ir %s | %FileCheck --match-full-lines %s

// twice() and same() are only called with a string, in code that is never
// reached. The string must not replace the parameter, which is a number for the
// multiplication and for the return. The argument of fits() replaces it.

'use strict';

(function (sink: any) {
  const twice: any = (x: number): number => x * 2;
  const same: any = (x: number): number => x;
  const fits: any = (x: number): number => x;
  sink(function (v: any): any {
    if (typeof v === 'number' && typeof v === 'string') {
      twice('a');
      same('b');
    }
    return fits(1.5);
  });
})((globalThis: any).sink);

// CHECK-LABEL:arrow twice(x: number): number{{.*}}
// CHECK:  [[X:%[0-9]+]] = LoadParamInst (:number) %x: number
// CHECK-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[X]]: number, 2: {{.*}}
// CHECK:function_end

// CHECK-LABEL:arrow same(x: number): number{{.*}}
// CHECK:  [[X:%[0-9]+]] = LoadParamInst (:number) %x: number
// CHECK-NEXT:{{ +}}ReturnInst [[X]]: number
// CHECK:function_end

// CHECK-LABEL:arrow fits(x: number): number{{.*}}
// CHECK:{{ +}}ReturnInst 1.5: number
// CHECK:function_end
