/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast -pretty-json %s 2>&1) | %FileCheck --match-full-lines %s

new new a()?.b();
// CHECK: {{.*}}:10:12: error: Constructor calls may not contain an optional chain
// CHECK-NEXT: new new a()?.b();
// CHECK-NEXT:            ^~

new new a().x?.b();
// CHECK-NEXT: {{.*}}:15:14: error: Constructor calls may not contain an optional chain
// CHECK-NEXT: new new a().x?.b();
// CHECK-NEXT:              ^~

new new a()?.();
// CHECK-NEXT: {{.*}}:20:12: error: Constructor calls may not contain an optional chain
// CHECK-NEXT: new new a()?.();
// CHECK-NEXT:            ^~

new F()?.x`abc`;
// CHECK-NEXT: {{.*}}:25:11: error: invalid use of tagged template literal in optional chain
// CHECK-NEXT: new F()?.x`abc`;
// CHECK-NEXT:           ^~~~~
// CHECK-NEXT: {{.*}}:25:1: note: location of optional chain
// CHECK-NEXT: new F()?.x`abc`;
// CHECK-NEXT: ^~~~~~~~~~

new F()?.x()`abc`;
// CHECK-NEXT: {{.*}}:33:13: error: invalid use of tagged template literal in optional chain
// CHECK-NEXT: new F()?.x()`abc`;
// CHECK-NEXT:             ^~~~~
// CHECK-NEXT: {{.*}}:33:1: note: location of optional chain
// CHECK-NEXT: new F()?.x()`abc`;
// CHECK-NEXT: ^~~~~~~~~~~~

new F()().x?.b`abc`;
// CHECK-NEXT: {{.*}}:41:15: error: invalid use of tagged template literal in optional chain
// CHECK-NEXT: new F()().x?.b`abc`;
// CHECK-NEXT:               ^~~~~
// CHECK-NEXT: {{.*}}:41:1: note: location of optional chain
// CHECK-NEXT: new F()().x?.b`abc`;
// CHECK-NEXT: ^~~~~~~~~~~~~~

a?.b()`abc`;
// CHECK-NEXT: {{.*}}:49:7: error: invalid use of tagged template literal in optional chain
// CHECK-NEXT: a?.b()`abc`;
// CHECK-NEXT:       ^~~~~
// CHECK-NEXT: {{.*}}:49:1: note: location of optional chain
// CHECK-NEXT: a?.b()`abc`;
// CHECK-NEXT: ^~~~~~
// CHECK-NEXT: Emitted 7 errors. exiting.
