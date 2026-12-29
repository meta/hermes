/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --match-full-lines %s

'use strict';

// super in methods that are async generators.

async function show(name, iterable) {
  const values = [];
  for await (const value of iterable) values.push(value);
  print(name + ':', values.join(' '));
}

const proto = {
  value: 1,
  self() { return this; },
};

// These methods have super in different places, because a function only keeps the
// object for it if it is used.
const object = {
  __proto__: proto,
  name: 'object',
  async *call() { yield super.self().name; },
  async *inParameter(x = super.value) { yield x; },
  async *inArrow() { yield (() => super.value)(); },
  async *write() { super.written = 5; yield this.written; },
};
const onlyArrow = {
  __proto__: proto,
  async *m() { yield (() => super.value)(); },
};
const onlyParameter = {
  __proto__: proto,
  async *m(x = super.value) { yield x; },
};

class Base {
  method() { return 'Base.method ' + this.name; }
  get getter() { return 'Base.getter'; }
  static method() { return 'static ' + this.id; }
}
class Derived extends Base {
  name = 'derived';
  static id = 'Derived';
  async *m() {
    yield super.method();
    yield await super['getter'];
    // Another object, with its own super.
    const inner = { __proto__: proto, async *m() { yield super.value; } };
    yield* inner.m();
    yield super.getter;
  }
  static async *m() { yield super.method(); }
  async *#p() { yield super.getter; }
  p() { return this.#p(); }
}

(async function () {
  await show('call', object.call());
// CHECK: call: object
  await show('in a parameter', object.inParameter());
// CHECK-NEXT: in a parameter: 1
  await show('in an arrow function', object.inArrow());
// CHECK-NEXT: in an arrow function: 1
  await show('write', object.write());
// CHECK-NEXT: write: 5
  await show('only an arrow function', onlyArrow.m());
// CHECK-NEXT: only an arrow function: 1
  await show('only a parameter', onlyParameter.m());
// CHECK-NEXT: only a parameter: 1
  await show('class', new Derived().m());
// CHECK-NEXT: class: Base.method derived Base.getter 1 Base.getter
  await show('static', Derived.m());
// CHECK-NEXT: static: static Derived
  await show('private', new Derived().p());
// CHECK-NEXT: private: Base.getter
})();
