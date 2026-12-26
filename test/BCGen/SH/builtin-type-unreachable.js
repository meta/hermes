/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O -Xdump-functions=element,concatenated -dump-lir %s | %FileCheck --match-full-lines %s

// In code that is never reached, Inlining makes Math.abs the callee of a typed
// call that returns a string. The call of the builtin must stay a string, also
// after the TypeInference that follows in the native backend, which knows that
// Math.abs returns a number.

'use strict';

(function (sink: any) {
  const inArray: any = (f: (x: number) => string): any => [f(-1.5)];
  const concat: any = (f: (x: number) => string): string => f(-1.5) + 'a';
  const apply: any = (g: any, f: any): any => g(f);

  sink(function element(): any {
    const f: any = Math.abs;
    return typeof f === 'string' ? apply(inArray, f) : 0.5;
  });

  sink(function concatenated(): any {
    const f: any = Math.abs;
    return typeof f === 'string' ? apply(concat, f) : 0.5;
  });
})((globalThis: any).sink);

// CHECK-LABEL:function element(): {{.*}}
// CHECK:  %{{[0-9]+}} = CallBuiltinInst (:string) [Math.abs]: {{.*}}
// CHECK:function_end

// CHECK-LABEL:function concatenated(): {{.*}}
// CHECK:  [[RES:%[0-9]+]] = CallBuiltinInst (:string) [Math.abs]: {{.*}}
// CHECK:  %{{[0-9]+}} = StringConcatInst (:string) [[RES]]: string, %{{[0-9]+}}: string
// CHECK:function_end
