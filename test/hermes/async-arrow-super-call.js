/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// super() in an async arrow inside a derived constructor.

print("async arrow super");
// CHECK: async arrow super

class Base {
  constructor(x) {
    this.x = x;
  }
}

var resolved;
class Derived extends Base {
  constructor() {
    resolved = (async () => {
      super(42);
      await null;
      return this;
    })();
  }
}

var d = new Derived();
print(d instanceof Derived, d.x);
// CHECK-NEXT: true 42

class Fields extends Base {
  y = 7;
  constructor() {
    (async (v = 1) => super(v))();
  }
}

var f = new Fields();
print(f instanceof Fields, f.x, f.y);
// CHECK-NEXT: true 1 7

class EarlyThis extends Base {
  constructor() {
    (async () => {
      try {
        this;
      } catch (e) {
        print(e.name);
      }
      super(0);
    })();
  }
}

new EarlyThis();
// CHECK-NEXT: ReferenceError

resolved.then(function (obj) {
  print(obj === d);
});
// CHECK-NEXT: true
