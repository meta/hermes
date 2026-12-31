/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf '{ @d export class A {} }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NESTED
// RUN: (! printf '@if class A {}' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NAME
// RUN: (! printf '@d()() class A {}' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TWICE
// RUN: (! printf '@d! class A {}' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NONNULL

@d export let x;
// CHECK: {{.*}}:[[@LINE-1]]:1: error: only a class can have decorators
// CHECK-NEXT: @d export let x;
// CHECK-NEXT: ^~

@d export default (class {});
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:1: error: only a class can have decorators
// CHECK-NEXT: @d export default (class {});
// CHECK-NEXT: ^~

@d export @e class A {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:11: error: decorators can't be both before and after 'export'
// CHECK-NEXT: @d export @e class A {}
// CHECK-NEXT:           ^~

// These are references in strict mode.
@let class A {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:2: error: Unexpected usage of 'let' as an identifier reference
// CHECK-NEXT: @let class A {}
// CHECK-NEXT:  ^~~

class A {
  @d;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:3: error: a class member must follow a decorator
// CHECK-NEXT:   @d;
// CHECK-NEXT:   ^~

  @d static {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:3: error: a static block can't have a decorator
// CHECK-NEXT:   @d static {}
// CHECK-NEXT:   ^~
}

if (x) @d class A {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:8: error: declaration not allowed as expression statement
// CHECK-NEXT: if (x) @d class A {}
// CHECK-NEXT:        ^

async function f() { @await class A {} }
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:23: error: Unexpected usage of 'await' as an identifier reference
// CHECK-NEXT: async function f() { @await class A {} }
// CHECK-NEXT:                       ^~~~~
// CHECK-NEXT: Emitted 8 errors. exiting.

// NESTED: :1:6: error: export declaration must be at top level of module
// NAME: :1:2: error: 'identifier' expected in decorator
// TWICE: :1:5: error: 'class' expected in class
// NONNULL: :1:3: error: 'class' expected in class
