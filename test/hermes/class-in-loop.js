/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -g %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -g -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping=false -exec %s | %FileCheck --match-full-lines %s

// Classes created in different iterations of a loop don't share their name in
// the body, home objects, private names, computed keys or field initializers,
// also without ES6 block scoping.

print("start");
// CHECK: start

function base(n) {
  return class {
    constructor() { this.n = n; }
    get x() { return "x" + n; }
    static get x() { return "static x" + n; }
  };
}

(function everything() {
  let classes = [];
  for (let i = 0; i < 2; i++) {
    classes.push(class Name extends base(i) {
      #field = "field" + this.n;
      static #staticField = "static field" + i;
      #method() { return this.#field; }
      static #staticMethod() { return Name.#staticField; }
      get #accessor() { return "accessor of " + this.#field; }
      ["key" + i] = i;
      static ["static key" + i] = i;
      arrow = () => super.x;
      static fromBlock;
      static { this.fromBlock = super.x; }

      method() { return super.x; }
      static method() { return super.x; }
      privates() {
        return [this.#method(), Name.#staticMethod(), this.#accessor].join();
      }
      name() { return Name; }
      static owns(object) { return #field in object && #method in object; }
    });
  }
  for (let i = 0; i < 2; i++) {
    let Class = classes[i];
    let object = new Class();
    print(object.n, object.method(), object.arrow(), Class.method());
    print(Class.fromBlock, "/", object.privates());
    print(Object.keys(object).join(), "/", Object.keys(Class).join());
    print(object.name() === Class, classes.map((c) => c.owns(object)).join());
  }
})();
// CHECK-NEXT: 0 x0 x0 static x0
// CHECK-NEXT: static x0 / field0,static field0,accessor of field0
// CHECK-NEXT: n,key0,arrow / static key0,fromBlock
// CHECK-NEXT: true true,false
// CHECK-NEXT: 1 x1 x1 static x1
// CHECK-NEXT: static x1 / field1,static field1,accessor of field1
// CHECK-NEXT: n,key1,arrow / static key1,fromBlock
// CHECK-NEXT: true false,true

(function whereInALoop() {
  let printAll = (classes) => print(classes.map((c) => new c().n).join());

  // The constructors are implicit.
  let classes = [];
  let i = 0;
  while (classes.push(class extends base(i) {}) < 3)
    i++;
  printAll(classes);

  classes = [];
  for (i = 0; i < 3; classes.push(class extends base(i) {}))
    i++;
  printAll(classes);

  classes = [];
  for (i = 0; i < 3; i++) {
    try {
      if (i === 1)
        continue;
    } finally {
      class Declaration extends base(i) {
        static self() { return Declaration; }
      }
      classes.push(Declaration);
    }
  }
  printAll(classes);
  print(classes.map((c) => c.self() === c).join());

  // A class in the head and a key of another one.
  classes = [];
  for (i = 0; i < 3; i++) {
    classes.push(
      class extends (class extends base(i) {}) {
        [new (class extends base(i) { m() { return super.x; } })().m()] = 1;
      });
  }
  printAll(classes);
  print(classes.map((c) => Object.keys(new c()).join("-")).join());
})();
// CHECK-NEXT: 0,1,2
// CHECK-NEXT: 1,2,3
// CHECK-NEXT: 0,1,2
// CHECK-NEXT: true,true,true
// CHECK-NEXT: 0,1,2
// CHECK-NEXT: n-x0,n-x1,n-x2

(function inGenerator() {
  function* generator() {
    for (let i = 0; i < 2; i++) {
      yield class extends (yield) {
        [yield] = i;
        method() { return super.x; }
      };
    }
  }
  let iterator = generator();
  let classes = [];
  for (let i = 0; i < 2; i++) {
    iterator.next();
    iterator.next(base(i));
    classes.push(iterator.next("key" + i).value);
  }
  print(classes.map((c) => new c().method()).join());
  print(classes.map((c) => Object.keys(new c()).join("-")).join());
})();
// CHECK-NEXT: x0,x1
// CHECK-NEXT: n-key0,n-key1

(async function inAsyncFunction() {
  let classes = [];
  for (let i = 0; i < 2; i++) {
    classes.push(class extends (await base(i)) {
      [await ("key" + i)] = i;
      method() { return super.x; }
    });
  }
  print(classes.map((c) => new c().method()).join());
  print(classes.map((c) => Object.keys(new c()).join("-")).join());
})();
// CHECK-NEXT: x0,x1
// CHECK-NEXT: n-key0,n-key1
