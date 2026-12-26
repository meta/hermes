/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O4 -Xdump-functions=f -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O4 %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// `square` is inlined into `f`, which is only called with strings. So the
// operands of the multiplication are strings, in code that never runs. That
// leaves no type for the result: a multiplication of strings returns a number,
// but the one of `square` is known to return a bigint. It keeps the type it had.

'use strict';

(function () {
  const square: any = (x: bigint): bigint => x * x;

  function f(v: any): any {
    'noinline';
    return typeof v === 'bigint' ? square(v) : 0;
  }

  print(f('abc'), f('abcd'));
})();

// CHECK-LABEL:function f(v: string): {{.*}}
// CHECK:  {{.*}} = BinaryMultiplyInst (:bigint) {{.*}}
// CHECK-LABEL:function_end

// EXEC: 0 0
