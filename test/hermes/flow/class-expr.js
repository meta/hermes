/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s

// A class expression is lowered like a class declaration: its instances and its
// home object have the layouts that typed code uses. Constructed through 'any'
// unless noted.

'use strict';

print('fields');
// CHECK-LABEL: fields
{
  class A {}
  const L: any = class {
    x: any;
    n: number;
    s: string;
    b: boolean;
    a: A;
    y: any = this.n + 1;
    show(): void {
      print(this.x, this.n + 1, this.s + '|', this.b, this.y);
      try {
        print(this.a);
      } catch (e) {
        print(e.name);
      }
    }
  };
  const o: any = new L();
  o.show();
// CHECK-NEXT: undefined 1 | false 1
// CHECK-NEXT: ReferenceError
  print(Object.keys(o).join());
// CHECK-NEXT: x,n,s,b,a,y
}

print('constructor');
// CHECK-LABEL: constructor
{
  // More fields than the direct property slots of an object.
  const L: any = class {
    a: any; b: any; c: any; d: any; e: any; f: any; g: any; h: any;
    constructor(a: any, h: any) {
      this.a = a;
      this.h = h;
    }
    get2(): any {
      return this.a + this.h;
    }
  };
  const o: any = new L(3, 4);
  print(o.a, o.g, o.h, o.get2());
// CHECK-NEXT: 3 undefined 4 7
}

print('parameters');
// CHECK-LABEL: parameters
{
  const L: any = class {
    r: string;
    constructor(a: number, b?: number, c: number = 7, ...rest: any[]) {
      this.r = `${a} ${String(b)} ${c} ${rest.length} ${new.target === L}`;
    }
  };
  print(new L(1).r);
// CHECK-NEXT: 1 undefined 7 0 true
  print(new L(1, 2, 3, 4, 5).r);
// CHECK-NEXT: 1 2 3 2 true
  print(L.name, L.length);
// CHECK-NEXT: L 2

  // The constructor gets exactly the arguments of the class if it reads them.
  class A {
    constructor(x?: number) {
      print(x, arguments.length);
    }
  }
  const E: any = class {
    constructor(x?: number) {
      const f = (): number => arguments.length;
      print(x, f());
    }
  };
  new E();
  new E(1, 2, 3);
// CHECK-NEXT: undefined 0
// CHECK-NEXT: 1 3
  const F: any = class extends A {};
  new F();
  new F(1, 2, 3);
// CHECK-NEXT: undefined 0
// CHECK-NEXT: 1 3
}

print('methods');
// CHECK-LABEL: methods
{
  const L: any = class {
    a(): number { return 1; }
    b(): number { return this.a() + 1; }
    c(): number { return this.b() + 1; }
  };
  print(new L().c());
// CHECK-NEXT: 3
}

print('extends a declaration');
// CHECK-LABEL: extends a declaration
{
  class A {
    x: any = 1;
    y: any = 2;
    constructor(q: any) {
      this.x = q;
    }
    f(): any { return this.y; }
    callF(): any { return this.f(); }
  }
  const Implicit: any = class extends A {
    y: any = 5;
    z: any = 6;
    show(): void {
      print(this.x, this.y, this.z, this.callF());
    }
  };
  new Implicit(9).show();
// CHECK-NEXT: 9 5 6 5
  const Explicit: any = class extends A {
    z: any;
    constructor(q: any) {
      super(q + 1);
      this.z = q;
    }
    f(): any { return super.f() + this.z; }
  };
  const o: any = new Explicit(10);
  print(o.x, o.z, o.callF(), o instanceof A);
// CHECK-NEXT: 11 10 12 true
  const a: A = new Explicit(20);
  print(a.x, a.callF());
// CHECK-NEXT: 21 22
}

print('extends a variable');
// CHECK-LABEL: extends a variable
{
  // Assigning to the variable later does not change the superclass.
  class A {
    x: any = 1;
  }
  class A2 extends A {
    a: any = 1; b: any = 2; c: any = 3; d: any = 4; e: any = 5; f: any = 6;
    g: any = 7; h: any = 8;
  }
  let B = A;
  const E: any = class extends B {
    z: any = 2;
  };
  const F: any = class extends B {
    z: any;
    constructor() {
      super();
      this.z = 3;
    }
  };
  B = A2;
  print(new E().x, new E().z, new F().x, new F().z);
// CHECK-NEXT: 1 2 1 3

  // The variable has another class than its type says. The instances would have
  // no room for the fields of that one.
  try {
    print(class extends B {});
  } catch (e) {
    print(e.name, e.message);
  }
// CHECK-NEXT: TypeError The superclass is not the class in the type of its variable
  // The same if the optimizer can see it.
  function second<T>(a: T, b: T): T {
    return b;
  }
  function f(): void {
    const S = second(A, A2);
    const E2: any = class extends S {
      z: number = 2;
    };
    print(new E2().z);
  }
  try {
    f();
  } catch (e) {
    print(e.name);
  }
// CHECK-NEXT: TypeError
  // The same if the class in the type is an expression.
  let G = class {
    g: any = 1;
  };
  const H1: any = class extends G {
    h: any = 2;
  };
  print(new H1().g, new H1().h);
// CHECK-NEXT: 1 2
  G = class extends G {
    i: any = 3;
  };
  try {
    class H2 extends G {}
    print(H2);
  } catch (e) {
    print(e.name);
  }
// CHECK-NEXT: TypeError
}

print('statics of a superclass');
// CHECK-LABEL: statics of a superclass
{
  class A {
    static n: number = 4;
    static make(): any { return 5; }
  }
  const E = class Inner extends A {
    m(): any { return Inner.make() + Inner.n; }
  };
  print(E.make(), new E().m(), E === A);
// CHECK-NEXT: 5 9 false
}

print('extended');
// CHECK-LABEL: extended
{
  const B = class {
    b: number = 2;
    f(): number { return this.b; }
    callF(): number { return this.f() + 100; }
  };
  // Typed new.
  const b = new B();
  print(b.b, b.callF());
// CHECK-NEXT: 2 102
  const E: any = class extends B {
    e: number;
    constructor(e: number) {
      super();
      this.e = e;
    }
    f(): number { return super.f() + this.e; }
  };
  const e: any = new E(9);
  print(e.b, e.e, e.callF(), e instanceof B);
// CHECK-NEXT: 2 9 111 true
  function f(): void {
    class D extends B {
      d: number = 3;
      f(): number { return super.f() + this.d; }
    }
    const d = new D();
    print(d.b, d.d, d.callF(), d instanceof B);
  }
  f();
// CHECK-NEXT: 2 3 105 true
}

print('extends a subclass of Array');
// CHECK-LABEL: extends a subclass of Array
{
  class NumberArray extends Array<number> {
    len(): number { return this.length; }
  }
  const L: any = class extends NumberArray {
    twice(): number { return this.len() * 2; }
  };
  print(new L().twice(), new L().length);
// CHECK-NEXT: 0 0
}

print('name');
// CHECK-LABEL: name
{
  const L: any = class Name {
    v: number;
    constructor(v: number) {
      this.v = v;
    }
    self(): any { return Name; }
    next(): any { return new Name(this.v + 1); }
  };
  const o: any = new L(1);
  print(L.name, o.self() === L, o.next().next().v);
// CHECK-NEXT: Name true 3
}

print('nested');
// CHECK-LABEL: nested
{
  // A class declared in a method of a class expression, and the reverse.
  const L: any = class {
    m(): void {
      class C {
        x: number;
        constructor(x: number) {
          this.x = x;
        }
      }
      print(new C(5).x);
    }
  };
  new L().m();
// CHECK-NEXT: 5
  class D {
    f: number = 42;
    m(): any {
      return class {
        g: any = 1;
        constructor() {}
        getG(): any { return this.g; }
      };
    }
  }
  const M: any = new D().m();
  print(new M().getG(), Object.keys(new M()).join());
// CHECK-NEXT: 1 g
  const H: any = class {
    c: any = class {
      x: any = 3;
      getX(): any { return this.x; }
      callGetX(): any { return this.getX(); }
    };
  };
  const C2: any = new H().c;
  print(new C2().callGetX());
// CHECK-NEXT: 3
}

print('generic');
// CHECK-LABEL: generic
{
  class G<T> {
    v: T;
    constructor(v: T) {
      this.v = v;
    }
    make(): any {
      const L: any = class {
        x: T;
        y: any = 4;
        set(x: T): void { this.x = x; }
        getX(): T { return this.x; }
        callGetX(): T { return this.getX(); }
      };
      return new L();
    }
  }
  const n: any = new G<number>(1).make();
  print(n.callGetX() + 1);
// CHECK-NEXT: 1
  n.set(5);
  print(n.callGetX(), n.y);
// CHECK-NEXT: 5 4
  const s: any = new G<string>('a').make();
  s.set('b');
  print(s.callGetX());
// CHECK-NEXT: b
  function make<T>(x: T): any {
    return new (class {
      v: T;
      constructor(v: T) {
        this.v = v;
      }
      getV(): T { return this.v; }
    })(x);
  }
  print(make<string>('c').getV());
// CHECK-NEXT: c
}

print('in generators and async functions');
// CHECK-LABEL: in generators and async functions
{
  function* g(): any {
    let t: number = 1;
    yield t;
    const L: any = class {
      a: any = t;
      m(): any { return this.a; }
      n(): any { return this.m(); }
    };
    yield new L().n();
    t = 5;
    yield new L().n();
    class K {
      k: any = t;
    }
    const M: any = class extends K {};
    yield new M().k + 1;
  }
  for (const v of (g(): any)) print(v);
// CHECK-NEXT: 1
// CHECK-NEXT: 1
// CHECK-NEXT: 5
// CHECK-NEXT: 6
}

print('evaluated twice');
// CHECK-LABEL: evaluated twice
{
  // A finally block is compiled more than once.
  function f(early: boolean): any {
    let r: any = null;
    try {
      if (early) return 1;
    } finally {
      const K = class {
        y: boolean = early;
        a(): boolean { return this.y; }
      };
      const L: any = class extends K {
        b(): boolean { return this.a(); }
      };
      r = new L().b();
      print(r);
    }
    return r;
  }
  print(f(true), f(false));
// CHECK-NEXT: true
// CHECK-NEXT: false
// CHECK-NEXT: 1 false

  // Each evaluation is another class, also in one scope.
  const classes: any[] = [];
  for (let i: number = 0; i < 2; ++i) {
    classes.push(
      class {
        v: number = 7;
        a(): number { return this.v; }
        b(): number { return this.a() * 10; }
      },
    );
  }
  const C0: any = classes[0];
  const C1: any = classes[1];
  const o0: any = new C0();
  const o1: any = new C1();
  print(o0.b(), o1.b());
// CHECK-NEXT: 70 70
  print(o0 instanceof C0, o0 instanceof C1, o1 instanceof C0, o1 instanceof C1);
// CHECK-NEXT: true false false true
}

print('older evaluations');
// CHECK-LABEL: older evaluations
{
  // Entering the block again resets the variables of the names in it.
  let old: any = null;
  for (let i: number = 0; i < 2; ++i) {
    if (i === 1) {
      const o: any = new old(3);
      print(o.x, o.y, o.sum());
    }
    class A {
      x: number;
      constructor(x: number) {
        this.x = x;
      }
      getX(): number { return this.x; }
    }
    const E: any = class extends A {
      y: number;
      constructor(x: number) {
        super(x);
        this.y = 2;
      }
      sum(): number { return super.getX() + this.getX() + this.y; }
    };
    old = E;
  }
// CHECK-NEXT: 3 2 8

  // Each iteration has its own class, so an older one can still be extended.
  let extend: any = null;
  for (let i: number = 0; i < 2; ++i) {
    if (i === 1)
      print('older', new (extend())().x);
    class B {
      x: number = i;
    }
    const alias = (): any => {
      const C = B;
      return (): any => class extends C {};
    };
    extend = alias();
    print(new (extend())().x);
  }
// CHECK-NEXT: 0
// CHECK-NEXT: older 0
// CHECK-NEXT: 1

  // The condition of a loop is not part of the scope of an iteration, so an
  // older evaluation cannot be extended any more.
  const extenders: any[] = [];
  function keep<T>(C: T): boolean {
    extenders.push((): any => class extends C {});
    return extenders.length < 2;
  }
  while (keep(class { x: number = 1; })) {}
  print(new (extenders[1]())().x);
  try {
    print(extenders[0]());
  } catch (e) {
    print(e.name, e.message);
  }
// CHECK-NEXT: 1
// CHECK-NEXT: TypeError The superclass is not the class in the type of its variable
}

print('operands');
// CHECK-LABEL: operands
{
  // Class expressions compiled while the arguments of a typed 'new' are.
  const T = class {
    all: any;
    constructor(a: any, b: any, c: any) {
      this.all = [a, b, c];
    }
  };
  const t = new T(class {}, class {}, class { z: any = 2; });
  const Z: any = t.all[2];
  print(new Z().z);
// CHECK-NEXT: 2
  // Many of them.
  const u = new T(0, 0, [
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
    class {}, class {}, class {}, class {}, class {}, class {}, class {},
  ]);
  print(u.all[2].length);
// CHECK-NEXT: 56
  function f(C: any = class { x: any = 3; getX(): any { return this.x; } }): any {
    return new C().getX();
  }
  print(f());
// CHECK-NEXT: 3
  print(new (class { x: any = 4; })().x);
// CHECK-NEXT: 4
}

async function f(): any {
  let t: number = 7;
  const L: any = class {
    a: any = t;
    m(): any { return this.a; }
    n(): any { return this.m(); }
  };
  print('async', new L().n());
}
f();
// CHECK-NEXT: async 7
