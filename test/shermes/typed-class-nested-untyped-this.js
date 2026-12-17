/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -Xdump-functions=f,k -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// An untyped function nested in a method of a typed class does not take the
// class instance as its 'this'. f.call() keeps its call sites unknown.

class C {
  m(): boolean {
    const f = function () { return this === undefined; };
    return f.call(undefined);
  }
}
print(new C().m());

// The same holds for a method of a class expression, which the legacy class
// lowering compiles, nested in a method of a typed class.
class D {
  m(): boolean {
    const L: any = class {
      k() { return this; }
    };
    const o: any = new L();
    return o.k() === o;
  }
}
print(new D().m());

// IR-LABEL: function f(): any
// IR-NEXT: %BB0:
// IR-NEXT:   %0 = LoadParamInst (:any) %<this>: any
// IR-LABEL: method k(): any
// IR-NEXT: %BB0:
// IR-NEXT:   %0 = LoadParamInst (:any) %<this>: any

// CHECK: true
// CHECK-NEXT: true
