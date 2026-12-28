/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -O -Xdump-functions=make -dump-lir %s | %FileCheck --match-full-lines %s

// A new environment holds undefined in all slots, which is also the value of
// uninit. So a variable without a default value needs no first store, but one
// that starts with a default value does.

'use strict';

(function (sink: any) {
  class C {
    v: number = 1;
  }
  function make(arg: C): any {
    'noinline';
    let object: C;
    let count: number;
    sink((): number => object.v + count);
    object = arg;
    count = 1;
    return 0;
  }
  sink(make);
})((globalThis: any).sink);

// CHECK-LABEL:function make(arg: {{.*}}
// CHECK-NOT:{{ +}}StoreFrameInst {{.*}}.object]{{.*}}
// CHECK:{{ +}}StoreFrameInst {{.*}}, [{{.*}}.count]: {{.*}}
// CHECK:  {{.*}} = HBCCallNInst {{.*}}
// CHECK:{{ +}}StoreFrameInst {{.*}}, [{{.*}}.object]: {{.*}}
// CHECK:{{ +}}StoreFrameInst {{.*}}, [{{.*}}.count]: {{.*}}
// CHECK:function_end
