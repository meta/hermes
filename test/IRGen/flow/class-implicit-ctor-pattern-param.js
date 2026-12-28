/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Werror -typed -O0 -dump-ir %s | %FileCheck --match-full-lines %s

// A function that forwards the arguments of a constructor has a parameter
// without a name for a destructured one. It used to crash the IR printer.

class A {
  constructor({a}: {a: number}) {}
}
class B extends A {}
const C: any = class {
  constructor({a}: {a: number}) {}
};
// CHECK-LABEL:derived constructor B({{.*}}param: {{.*}}): undefined
// CHECK-LABEL:base constructor "C 1#"({{.*}}param: {{.*}}): classInstance()
