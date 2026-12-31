/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -fno-inline -target=HBC -dump-bytecode %s | %FileCheck --match-full-lines %s

// The disassembler prints the function or the string that an operand refers to.

class Base {
  field = 1;
}
class Derived extends Base {}
print(new Derived().field);

// CHECK-LABEL: Function<global>({{.*}}
// CHECK: CreateBaseClass {{.*}}, Constructor<Base>
// CHECK: CreateDerivedClass {{.*}}, Constructor<Derived>

// CHECK-LABEL: {{.*}}Function<<instance_members_initializer:Base>>({{.*}}
// CHECK: DefineOwnById {{.*}}, "field"
