/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -Xparse-component-syntax -Xcompile=false -dump-sema %s 2>&1 | %FileCheck %s --match-full-lines

// The warning has the name of the component or hook. This used to fail an
// assertion. The name of a component's parameter isn't a reference.

'use strict';

hook useH() {
  undeclared1;
}
// CHECK: {{.*}}: warning: the variable "undeclared1" was not declared in function "useH"
// CHECK-NOT: {{.*}}"property"{{.*}}

component C(property as local: number) {
  undeclared2;
}
// CHECK: {{.*}}: warning: the variable "undeclared2" was not declared in function "C"
