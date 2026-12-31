/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// The computed key of a class element is evaluated in the function around the
// class, so `super` and `super()` are those of the function.

print("start");
// CHECK: start

function keys(object) {
  return Reflect.ownKeys(object)
    .filter((k) => !["constructor", "length", "name", "prototype"].includes(k))
    .join();
}

let object = {
  __proto__: {x: "x"},
  method() {
    return class {
      [super.x + 1] = 1;
      static [super.x + 2] = 2;
      [(() => super.x + 3)()]() {}
      static get [super.x + 4]() {}
    };
  },
  nested() {
    return class extends (class { get x() { return "instance x"; } }) {
      [super.x + 1] = class { static [super.x]; };
    };
  },
};
let Class = object.method();
print(keys(new Class()), "/", keys(Class), "/", keys(Class.prototype));
// CHECK-NEXT: x1 / x4,x2 / x3

// The class in the field is in the field initializer of the class around it,
// so `super` in its key is that of the instance.
let Nested = object.nested();
print(keys(new Nested()), "/", keys(new Nested().x1));
// CHECK-NEXT: x1 / instance x

class Base {
  constructor(value) { this.value = value; }
  get x() { return "base x"; }
  static get x() { return "static base x"; }
}

class Derived extends Base {
  constructor(how) {
    if (how === "method") {
      class Local { [super(how).value]() {} }
      this.key = keys(Local.prototype);
    } else if (how === "field") {
      class Local extends Object { [super(how).value] = 1; }
      this.key = keys(new Local());
    } else if (how === "this") {
      super(how);
      this.key = keys(class { static [this.value] = 1; });
    } else {
      let Local = class { static [(() => super(how).value)()] = 1; };
      this.key = keys(Local);
    }
  }
  key;
  method() { return keys(class { static [super.x] = 1; }); }
  static method() { return keys(class { static [super.x] = 1; }); }
  static fromBlock;
  static { this.fromBlock = keys(class { static [super.x] = 1; }); }
}
for (let how of ["method", "field", "this", "arrow"]) {
  let derived = new Derived(how);
  print(derived.value, derived.key, derived instanceof Derived);
}
print(new Derived("field").method(), "/", Derived.method());
print(Derived.fromBlock);
// CHECK-NEXT: method method true
// CHECK-NEXT: field field true
// CHECK-NEXT: this this true
// CHECK-NEXT: arrow arrow true
// CHECK-NEXT: base x / static base x
// CHECK-NEXT: static base x
