/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xcustom-opt=simplestackpromotion,simplemem2reg,functionanalysis,typeinference,instsimplify,inlining,typeinference -Xdump-functions=rem,f -dump-ir %s | %FileCheck --match-full-lines %s

// The parameter of `rem` can be 1.5, so its `%` becomes an FModuloInst of type
// `number`. Only after `rem` is inlined into `f` is the dividend known to be a
// uint32, and the last TypeInference narrows the FModuloInst.

'use strict';

(function () {
  function rem(x) {
    return x % 16;
  }
  function f(y) {
    return rem(y >>> 0);
  }
  globalThis.f = f;
  print(rem(1.5));
})();

// CHECK-LABEL:function rem(x: number): number {{.*}}
// CHECK:  {{.*}} = FModuloInst (:number) {{.*}}: number, 16: uint31
// CHECK-LABEL:function f(y: any): {{.*}}
// CHECK:  {{.*}} = FModuloInst (:uint31) {{.*}}: uint32, 16: uint31
