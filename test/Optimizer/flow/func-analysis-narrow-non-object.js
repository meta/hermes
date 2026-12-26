/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O4 -Xdump-functions=call,closure -dump-ir %s | %FileCheck --match-full-lines %s

// v holds a number, later a closure. Inlining twice() narrows the value that is
// loaded from v to a number. The closure never gets there, so FunctionAnalysis
// must not follow it, and knows that nothing calls it.

'use strict';

(function (sink: any) {
  const twice: any = (x: number): number => x * 2;
  let v: any = 2.5;
  sink(function call(): any {
    const x: any = v;
    return typeof x === 'number' ? twice(x) : 0;
  });
  v = function closure() {};
})((globalThis: any).sink);

// CHECK-LABEL:function call(): number{{.*}}
// CHECK:  [[V:%[0-9]+]] = LoadFrameInst (:number|untypedFunction) {{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) [[V]]: number|untypedFunction
// CHECK-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[X]]: number, 2: {{.*}}
// CHECK:function_end

// CHECK-LABEL:function closure(): undefined [allCallsitesKnownInStrictMode,unreachable]
