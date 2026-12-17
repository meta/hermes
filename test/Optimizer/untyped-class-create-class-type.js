/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -verify-ir -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -verify-ir %s | %FileCheck --match-full-lines --check-prefix=EXEC %s
// RUN: %shermes -O -verify-ir -exec %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// The CreateClassInst of a legacy class is typed from its constructor's code,
// untypedFunction, and keeps that type through TypeInference, which first
// resets it to its inherent type, object. Both backends run it.

class K {
  constructor(x) {
    this.x = x;
  }
}
globalThis.K = K;
print(new K(5).x);

// CHECK-LABEL:function global(): {{.*}}
// CHECK:  %{{[0-9]+}} = CreateClassInst (:untypedFunction) {{.*}}, %K(): functionCode(untyped), {{.*}}

// EXEC: 5
