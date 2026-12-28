/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -Xdump-functions='L,L 1#,C' -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O -verify-ir -Xdump-functions='L,L 1#,C' -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// The constructor of a typed class expression returns undefined, and the
// function that is the value of the class returns the instance. The code after a
// `new` of either one must not become unreachable at -O.

const L: any = class {
  constructor() {
    'noinline';
  }
};
new L();
print('after new');

// An unannotated constructor, too big to inline, constructed twice.
function many(): void {
  const M: any = class {
    constructor() {
      if (Math.random() > 2) print('never 1');
      if (Math.random() > 2) print('never 2');
      if (Math.random() > 2) print('never 3');
      if (Math.random() > 2) print('never 4');
      if (Math.random() > 2) print('never 5');
      if (Math.random() > 2) print('never 6');
      if (Math.random() > 2) print('never 7');
      if (Math.random() > 2) print('never 8');
      if (Math.random() > 2) print('never 9');
      if (Math.random() > 2) print('never 10');
      if (Math.random() > 2) print('never 11');
      if (Math.random() > 2) print('never 12');
      if (Math.random() > 2) print('never 13');
      if (Math.random() > 2) print('never 14');
      if (Math.random() > 2) print('never 15');
      if (Math.random() > 2) print('never 16');
      if (Math.random() > 2) print('never 17');
      if (Math.random() > 2) print('never 18');
      if (Math.random() > 2) print('never 19');
      if (Math.random() > 2) print('never 20');
      if (Math.random() > 2) print('never 21');
      if (Math.random() > 2) print('never 22');
      if (Math.random() > 2) print('never 23');
      if (Math.random() > 2) print('never 24');
      if (Math.random() > 2) print('never 25');
      print('ctor');
    }
  };
  new M();
  print('after first new');
  new M();
  print('after second new');
}
many();

// A typed class declared in a method of a class expression has nothing to do
// with the class expression.
const N: any = class {
  m(): void {
    class C {
      constructor() {
        'noinline';
      }
    }
    new C();
    print('after nested new');
  }
};
new N().m();

// IR-LABEL: base constructor L(): undefined [{{.*}}typed]
// IR-LABEL: base constructor "L 1#"(): classInstance(){{.*}}
// IR-LABEL: base constructor C(): undefined [{{.*}}typed]

// CHECK: after new
// CHECK-NEXT: ctor
// CHECK-NEXT: after first new
// CHECK-NEXT: ctor
// CHECK-NEXT: after second new
// CHECK-NEXT: after nested new
