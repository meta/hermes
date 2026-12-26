/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcustom-opt=simplestackpromotion,mem2reg,typeinference,instsimplify,functionanalysis,inlining,instsimplify -Xdump-functions=never -dump-ir %s | %FileCheck --match-full-lines %s

// mul() is inlined in code that is never reached, and gets numbers there. When
// the multiplication is simplified for them, the result must stay a bigint,
// because the variable r is one.

'use strict';

(function (sink: any) {
  const mul: any = (x: bigint): any => {
    const r: bigint = x * x;
    return (): bigint => r;
  };
  sink(function never(v: number): any {
    return typeof (v: any) === 'bigint' ? mul(v) : 0;
  });
})((globalThis: any).sink);

// CHECK-LABEL:function never(v: number): any{{.*}}
// CHECK:  [[MUL:%[0-9]+]] = FMultiplyInst (:number) [[V:%[0-9]+]]: number, [[V]]: number
// CHECK-NEXT:  [[R:%[0-9]+]] = UnionNarrowTrustedInst (:bigint) [[MUL]]: number
// CHECK-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[R]]: bigint, [{{.*}}.r]: undefined|bigint
// CHECK:function_end
