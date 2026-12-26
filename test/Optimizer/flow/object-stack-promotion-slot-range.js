/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O4 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -O4 -Xdump-functions=loadNarrow,storeNarrow -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s

// load() and store() are inlined for an object that has no slot 1, in code that
// is never reached. There is no stack location for that slot, so the object
// must not be promoted.

'use strict';

(function () {
  type Wide = {k: number, w: number};
  const load: any = (o: Wide): number => o.w * 2;
  const store: any = (o: Wide): number => {
    o.w = 3.5;
    return 1.5;
  };
  const useLoad: any = (o: any): any => (o.k === 2.5 ? load(o) : 0.5);
  const useStore: any = (o: any): any => (o.k === 2.5 ? store(o) : 0.5);

  function loadNarrow(k: number): any {
    'noinline';
    return useLoad({k});
  }
  function storeNarrow(k: number): any {
    'noinline';
    return useStore({k});
  }
  print(loadNarrow(1.5), useLoad({k: 2.5, w: 3}));
// CHECK:0.5 6
  print(storeNarrow(1.5), useStore({k: 2.5, w: 3}));
// CHECK-NEXT:0.5 1.5
})();

// IR-LABEL:function loadNarrow({{.*}}): number{{.*}}
// IR:  [[ALLOC:%[0-9]+]] = AllocTypedObjectInst (:object) {{.*}}
// IR-NEXT:  [[OBJ:%[0-9]+]] = UnionNarrowTrustedInst ({{.*}}) [[ALLOC]]: object
// IR:  %{{[0-9]+}} = PrLoadInst (:number) [[OBJ]]: {{.*}}, 1: {{.*}}, "w": string
// IR:function_end

// IR-LABEL:function storeNarrow({{.*}}): number{{.*}}
// IR:  [[ALLOC:%[0-9]+]] = AllocTypedObjectInst (:object) {{.*}}
// IR-NEXT:  [[OBJ:%[0-9]+]] = UnionNarrowTrustedInst ({{.*}}) [[ALLOC]]: object
// IR:{{ +}}PrStoreInst 3.5: number, [[OBJ]]: {{.*}}, 1: {{.*}}, "w": string, {{.*}}
// IR:function_end
