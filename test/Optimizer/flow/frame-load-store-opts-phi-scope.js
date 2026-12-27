/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcustom-opt=lowergeneratorfunction,simplestackpromotion,frameloadstoreopts,simplemem2reg,frameloadstoreopts "-Xdump-functions=?anon_0_f" -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// The generator reloads its scope in several blocks, so B is only accessed
// through a scope that is a Phi. The stack location for B must come after it.

'use strict';

(function () {
  async function f(A: any): any {
    let i = 0;
    while (i++ < 2) {
      let B = A;
      if (B !== A) throw 1;
      print(B === A);
      try {
        print('t');
      } catch (e) {}
    }
  }
  f(1);
})();

// CHECK-LABEL:generator inner ?anon_0_f({{.*}}
// CHECK:  [[SCOPE:%[0-9]+]] = PhiInst (:environment) {{.*}}
// CHECK-NEXT:  [[B:%[0-9]+]] = AllocStackInst (:any) $B: any
// CHECK:{{ +}}StoreFrameInst [[SCOPE]]: environment, {{.*}}, [{{.*}}.B]: any
// CHECK:function_end

// EXEC:true
// EXEC-NEXT:t
// EXEC-NEXT:true
// EXEC-NEXT:t
