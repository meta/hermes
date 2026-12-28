/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O4 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O4 -Xlegacy-mem2reg -verify-ir %s | %FileCheck --match-full-lines %s

// f is inlined before the declaration of D, where the variable that holds the
// home object of D has not been stored to. Its load follows a check of D, which
// always fails. SimpleMem2Reg must not create a phi without entries for it, and
// Mem2Reg must not look for a store in a block before the entry.

'use strict';

(function () {
  function test(): mixed {
    const f = () => new D().v;
    const r = f();
    class D {
      v: number = 1;
    }
    return r;
  }
  try {
    print(test());
  } catch (e) {
    print(e.name);
  }
})();
// CHECK:ReferenceError
