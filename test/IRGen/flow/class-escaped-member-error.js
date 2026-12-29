/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Werror -typed -dump-ir %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// Type inference can carry the type of a class, or of an instance, out of the
// function that defines the class. Static members, accessors, final methods and
// generic methods are in variables of that function, so they cannot be used
// there. The others can.

function call<Z>(f: () => Z): Z {
  return f();
}

const Q = call(() => {
  class Q {
    static field: any = 1;
    static method(): any { return 2; }
    @Hermes.final static get accessor(): any { return 3; }
    @Hermes.final static set accessor(value: any) {}
    @Hermes.final static generic<T>(x: T): T { return x; }

    field: any = 5;
    method(): any { return this.#private(); }
    #private(): any { return 6; }
    @Hermes.final final(): any { return 7; }
    @Hermes.final get accessor(): any { return 8; }
    @Hermes.final set accessor(value: any) {}
    @Hermes.final generic<T>(x: T): T { return x; }
  }
  // This function and those nested in it can reach all members.
  const inReach = (q: Q): any =>
    [Q.field, Q.method(), Q.accessor, Q.generic<number>(1), q.final(),
     q.accessor, q.generic<number>(1)].length;
  return Q;
});
const q = call(() => {
  class P {
    field: any = 5;
    method(): any { return 6; }
    @Hermes.final final(): any { return 7; }
    @Hermes.final get accessor(): any { return 8; }
    @Hermes.final set accessor(value: any) {}
    @Hermes.final generic<T>(x: T): T { return x; }
  }
  return new P();
});

// Compiled before the function that defines the class.
q.field;
q.method();
Q.field;
Q.method();
Q.accessor;
Q.accessor = 1;
Q.generic<number>(1);
q.final();
q.accessor;
q.accessor = 1;
q.generic<number>(1);

// Compiled after it.
function outer(): void {
  const inner = (): void => {
    q.field;
    q.method();
    Q.field;
    Q.method();
    Q.accessor;
    Q.accessor = 1;
    Q.generic<number>(1);
    q.final();
    q.accessor;
    q.accessor = 1;
    q.generic<number>(1);
  };
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}class-escaped-member-error.js:58:1: error: Cannot access member 'field' of a class before its definition.
// CHECK-NEXT:Q.field;
// CHECK-NEXT:^~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:59:1: error: Cannot access member 'method' of a class before its definition.
// CHECK-NEXT:Q.method();
// CHECK-NEXT:^~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:60:1: error: Cannot access member 'accessor' of a class before its definition.
// CHECK-NEXT:Q.accessor;
// CHECK-NEXT:^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:61:1: error: Cannot access member 'accessor' of a class before its definition.
// CHECK-NEXT:Q.accessor = 1;
// CHECK-NEXT:^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:62:1: error: Cannot access member 'generic' of a class before its definition.
// CHECK-NEXT:Q.generic<number>(1);
// CHECK-NEXT:^~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:63:1: error: Cannot access member 'final' of a class before its definition.
// CHECK-NEXT:q.final();
// CHECK-NEXT:^~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:64:1: error: Cannot access member 'accessor' of a class before its definition.
// CHECK-NEXT:q.accessor;
// CHECK-NEXT:^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:65:1: error: Cannot access member 'accessor' of a class before its definition.
// CHECK-NEXT:q.accessor = 1;
// CHECK-NEXT:^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:66:1: error: Cannot access member 'generic' of a class before its definition.
// CHECK-NEXT:q.generic<number>(1);
// CHECK-NEXT:^~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:73:5: error: Cannot access member 'field' of a class outside of the scope that defines it.
// CHECK-NEXT:    Q.field;
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:74:5: error: Cannot access member 'method' of a class outside of the scope that defines it.
// CHECK-NEXT:    Q.method();
// CHECK-NEXT:    ^~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:75:5: error: Cannot access member 'accessor' of a class outside of the scope that defines it.
// CHECK-NEXT:    Q.accessor;
// CHECK-NEXT:    ^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:76:5: error: Cannot access member 'accessor' of a class outside of the scope that defines it.
// CHECK-NEXT:    Q.accessor = 1;
// CHECK-NEXT:    ^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:77:5: error: Cannot access member 'generic' of a class outside of the scope that defines it.
// CHECK-NEXT:    Q.generic<number>(1);
// CHECK-NEXT:    ^~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:78:5: error: Cannot access member 'final' of a class outside of the scope that defines it.
// CHECK-NEXT:    q.final();
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:79:5: error: Cannot access member 'accessor' of a class outside of the scope that defines it.
// CHECK-NEXT:    q.accessor;
// CHECK-NEXT:    ^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:80:5: error: Cannot access member 'accessor' of a class outside of the scope that defines it.
// CHECK-NEXT:    q.accessor = 1;
// CHECK-NEXT:    ^~~~~~~~~~
// CHECK-NEXT:{{.*}}class-escaped-member-error.js:81:5: error: Cannot access member 'generic' of a class outside of the scope that defines it.
// CHECK-NEXT:    q.generic<number>(1);
// CHECK-NEXT:    ^~~~~~~~~
// CHECK-NEXT:Emitted 18 errors. exiting.
