/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -Xdump-functions=f -dump-ir %s | %FileCheck --match-full-lines %s

// FuncSigOpts replaces the string that is passed for the unused parameter `x`
// with 0. The call that omits the argument still passes undefined. So the type
// of `x`, undefined|string before that, must then contain undefined and 0.

'use strict';

(function () {
  function f(x, y) {
    "noinline";
    return y;
  }
  print(f("unused", 1), f());
})();

// CHECK-LABEL:function f(x: undefined|uint31, y: undefined|uint31): undefined|uint31 {{.*}}
