/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Od %s | %FileCheck %s --match-full-lines

// The definition of each static or instance field, and the call of each static
// block, has its own location.

function stack(f) {
  try {
    f();
  } catch (e) {
    print(e.message);
    print(e.stack.split('\n').filter(l => /initializer/.test(l)).join('\n'));
  }
}

stack(() => {
  class A {
    static a = 1;
    static {
      undeclared();
    }
  }
});
// CHECK: Property 'undeclared' doesn't exist
// CHECK-NEXT:     at <static_elements_initializer:A> ({{.*}}:[[@LINE-6]]:5)

stack(() => {
  class B {
    static {
      Object.freeze(this);
    }
    static b = 1;
  }
});
// CHECK-NEXT: Cannot add new property 'b'
// CHECK-NEXT:     at <static_elements_initializer:B> ({{.*}}:[[@LINE-4]]:5)

class Base {
  constructor(o) {
    return o;
  }
}

stack(() => {
  class C extends Base {
    c = 1;
    #d = 2;
  }
  var o = {};
  new C(o);
  new C(o);
});
// CHECK-NEXT: Cannot initialize private field twice.
// CHECK-NEXT:     at <instance_members_initializer:C> ({{.*}}:[[@LINE-7]]:5)
