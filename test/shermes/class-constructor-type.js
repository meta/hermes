/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -Xdump-functions=main -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A class value is typed classConstructor(C), covariant in the class: B's
// constructor is stored into a variable that holds A's without a narrow, and
// the static method s, whose 'this' is A's constructor, is called with B's.

function main(): void {
  class A {
    constructor(x: number) {}
    static s(): mixed {
      return this;
    }
  }
  class B extends A {
    constructor(x: number) {
      super(x);
    }
  }
  let c = A;
  c = B;
  print(c === B, B.s() === B, A.s() === A);
}
main();

// IR-LABEL:function main(): undefined [typed]
// IR:  %{{[0-9]+}} = CreateFunctionInst (:classConstructor(A)) %{{[0-9]+}}: environment, %VS{{[0-9]+}}: any, %A(): functionCode((this: classInstance(A), number) => undefined)
// IR:  %{{[0-9]+}} = CreateFunctionInst (:classConstructor(B)) %{{[0-9]+}}: environment, %VS{{[0-9]+}}: any, %B(): functionCode((this: classInstance(B), number) => undefined)
// IR:       StoreFrameInst %{{[0-9]+}}: environment, %{{[0-9]+}}: classConstructor(A), [%VS{{[0-9]+}}.c]: uninit|classConstructor(A)
// IR-NEXT:  [[BLOAD:%[0-9]+]] = LoadFrameInst (:uninit|classConstructor(B)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.B]: uninit|classConstructor(B)
// IR-NEXT:  [[B:%[0-9]+]] = ThrowIfInst (:classConstructor(B)) [[BLOAD]]: uninit|classConstructor(B), type(uninit)
// IR-NOT:   UnionNarrowTrustedInst
// IR:       StoreFrameInst %{{[0-9]+}}: environment, [[B]]: classConstructor(B), [%VS{{[0-9]+}}.c]: uninit|classConstructor(A)
// IR:  [[CLOAD:%[0-9]+]] = LoadFrameInst (:uninit|classConstructor(A)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.c]: uninit|classConstructor(A)
// IR-NEXT:  [[C:%[0-9]+]] = ThrowIfInst (:classConstructor(A)) [[CLOAD]]: uninit|classConstructor(A), type(uninit)
// IR:  %{{[0-9]+}} = BinaryStrictlyEqualInst (:boolean) [[C]]: classConstructor(A), %{{[0-9]+}}: classConstructor(B)
// IR-NEXT:  [[THISLOAD:%[0-9]+]] = LoadFrameInst (:uninit|classConstructor(B)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.B]: uninit|classConstructor(B)
// IR-NEXT:  [[THIS:%[0-9]+]] = ThrowIfInst (:classConstructor(B)) [[THISLOAD]]: uninit|classConstructor(B), type(uninit)
// IR:  %{{[0-9]+}} = CallInst [njsf] (:any) %{{[0-9]+}}: object, %s(): functionCode((this: classConstructor(A)) => any), true: boolean, empty: any, undefined: undefined, [[THIS]]: classConstructor(B)
// IR:  function_end

// CHECK: true true true
