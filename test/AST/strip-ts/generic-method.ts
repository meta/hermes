/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s

class A<U> {
  method<T>(x: T): T { return x; }
  static static<T, V = T>(x: T): T { return x; }
  async async<T extends object>(x: T) { return x; }
  *generator<T>(x: T) { yield x; }
  #private<T>(x: T): T { return x; }
  ['computed']<T>(x: T): T { return x; }
  get<T>(x: T): T { return this.#private<T>(x); }
}
const a = new A<string>();
print(a.method<number>(1), A.static(2), a.computed(3), a.get(4));
// CHECK: 1 2 3 4
print([...a.generator(5)].length);
// CHECK-NEXT: 1
