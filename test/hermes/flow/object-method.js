/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -w -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -w -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -w -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -w -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s

// Object literals with methods and accessors in typed code.

class Box<T> {
  v: T;
  constructor(v: T) {
    this.v = v;
  }
}
function id<T>(x: T): T {
  return x;
}

// Generics are specialized in all properties.
const generics: any = {
  m(): any {
    return new Box<string>('m').v;
  },
  get g(): any {
    return id<string>('g');
  },
  a: new Box<number>(1),
  __proto__: {
    p: id<string>('p'),
    pm(): any {
      return id<string>('pm');
    },
  },
  b: id<number>(2),
};
print(generics.m(), generics.g, generics.a.v);
// CHECK:m g 1
print(generics.p, generics.pm(), generics.b);
// CHECK-NEXT:p pm 2

// 'this', arguments, generators, accessors and all kinds of keys.
const key: any = 'computed';
const all: any = {
  n: 5,
  m(a: any, b: any): any {
    return [this.n, a, b, arguments.length];
  },
  d(x: any = 7): any {
    return x;
  },
  *gen(): any {
    yield this.n;
  },
  get x(): number {
    return this.n;
  },
  set x(v: number) {
    this.n = v;
  },
  'a b'(): any {
    return 'string key';
  },
  6(): any {
    return 'number key';
  },
  [key](): any {
    return 'computed key';
  },
};
const use: any = new Function(
  'o',
  `
  print(JSON.stringify(o.m(1)), o.d(), [...o.gen()].join());
  o.x = 8;
  print(o.x, o['a b'](), o[6](), o.computed());
  try { new o.m(); } catch (e) { print(e.name); }
  `,
);
use(all);
// CHECK-NEXT:[5,1,null,1] 7 5
// CHECK-NEXT:8 string key number key computed key
// CHECK-NEXT:TypeError

// 'super' is the prototype of the object, also in arrow functions and in a
// class.
class B {
  m(): any {
    return 'B';
  }
}
class C extends B {
  m(): any {
    return 'C';
  }
  make(): any {
    return {
      __proto__: {
        m(): any {
          return 'proto';
        },
        get x(): any {
          return 'x';
        },
      },
      m(): any {
        const f = (): any => super.m();
        return super.m() + ' ' + f() + ' ' + super.x;
      },
      get x(): any {
        return super.x + '!';
      },
      Inner: class extends B {
        m(): any {
          return super.m() + ' in Inner';
        }
      },
    };
  }
  after(): any {
    return super.m();
  }
}
const c = new C();
const o: any = c.make();
print(o.m(), o.x);
// CHECK-NEXT:proto proto x x!
print(new o.Inner().m(), c.after());
// CHECK-NEXT:B in Inner B
