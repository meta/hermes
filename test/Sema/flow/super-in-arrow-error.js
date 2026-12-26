/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-ir -ferror-limit=0 %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// A typed constructor must start with its only super() call, so one in an arrow
// function is an error, whether or not the constructor starts with another one.

class A {}

class AfterSuper extends A {
  constructor() {
    super();
    const f = (): void => {
      super();
    };
    f();
  }
}

class NoSuper extends A {
  constructor() {
    const f = () => super();
    f();
  }
}

class Nested extends A {
  constructor() {
    super();
    const f = () => {
      const g = async () => {
        super();
      };
      g();
    };
    f();
  }
}

class InParam extends A {
  constructor(f: any = () => super()) {
    super();
  }
}

// Reported once, not for each specialization.
class Generic<T> extends A {
  constructor(x: T) {
    super();
    const f = () => super();
    f();
  }
}
new Generic<number>(1);
new Generic<string>('a');

const E: any = class extends A {
  constructor() {
    super();
    const f = () => super();
    f();
  }
};

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}super-in-arrow-error.js:19:7: error: ft: super() call in an arrow function is not supported
// CHECK-NEXT:      super();
// CHECK-NEXT:      ^~~~~~~
// CHECK-NEXT:{{.*}}super-in-arrow-error.js:27:21: error: ft: super() call in an arrow function is not supported
// CHECK-NEXT:    const f = () => super();
// CHECK-NEXT:                    ^~~~~~~
// CHECK-NEXT:{{.*}}super-in-arrow-error.js:37:9: error: ft: super() call in an arrow function is not supported
// CHECK-NEXT:        super();
// CHECK-NEXT:        ^~~~~~~
// CHECK-NEXT:{{.*}}super-in-arrow-error.js:46:30: error: ft: super() call in an arrow function is not supported
// CHECK-NEXT:  constructor(f: any = () => super()) {
// CHECK-NEXT:                             ^~~~~~~
// CHECK-NEXT:{{.*}}super-in-arrow-error.js:55:21: error: ft: super() call in an arrow function is not supported
// CHECK-NEXT:    const f = () => super();
// CHECK-NEXT:                    ^~~~~~~
// CHECK-NEXT:{{.*}}super-in-arrow-error.js:65:21: error: ft: super() call in an arrow function is not supported
// CHECK-NEXT:    const f = () => super();
// CHECK-NEXT:                    ^~~~~~~
// CHECK-NEXT:Emitted 6 errors. exiting.
