/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -Xdump-functions=manyArgs,template -dump-lir %s | %FileCheck --match-full-lines %s

// Calls with 255 or more arguments and template objects are lowered to other
// calls, which must have the same type.

(function (sink) {
  function f(x) {
    'noinline';
    return x * 1.5 - 1;
  }
  sink(function manyArgs(x) {
    return f(
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x,
      x, x, x, x, x, x, x, x, x, x, x, x, x, x, x
    ) * 2;
  });

  function tag(strings) {
    return () => strings;
  }
  sink(function template() {
    return tag`a`;
  });
})(globalThis.sink);

// CHECK-LABEL:function manyArgs(x: any): number
// CHECK:  [[RES:%[0-9]+]] = HBCCallWithArgCountInst (:number) {{.*}}
// CHECK:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES]]: number, %{{[0-9]+}}: {{.*}}
// CHECK:function_end

// CHECK-LABEL:function template(): untypedFunction
// CHECK:  [[OBJ:%[0-9]+]] = CallBuiltinInst (:object) [HermesBuiltin.getTemplateObject]: {{.*}}
// CHECK:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[OBJ]]: object, [{{.*}}.strings]: object
// CHECK:function_end
