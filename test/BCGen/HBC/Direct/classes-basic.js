/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc -O0 -eager -Xes6-block-scoping -Xenable-tdz -test262 -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck --check-prefixes=CHKOUT,CHKTDZ %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -test262 %s | %FileCheck --check-prefixes=CHKOUT,CHKNOTDZ %s

// 1. Base and derived classes: implicit & explicit constructors, ProhibitInvoke.
function testBasicAndProhibitInvoke() {
  class BaseImp {
    tag() {
      return "base-imp";
    }
  }
  class Base {
    constructor(a, b) {
      this.sum = a + b;
    }
    val() {
      return this.sum;
    }
    static sm() {
      return "static-base";
    }
  }
  class SubImp extends Base {}
  class SubExp extends Base {
    constructor(a, b, c) {
      super(a, b);
      this.c = c;
    }
    val() {
      return super.val() + this.c;
    }
  }
  class SubSpread extends Base {
    constructor(...args) {
      super(...args);
    }
  }

  let calls = [];
  for (let fn of [BaseImp, Base, SubImp, SubExp]) {
    try {
      fn();
      calls.push("no-throw");
    } catch (e) {
      calls.push(e.name);
    }
  }
  let sub = new SubExp(10, 20, 5);
  let newMethodErr = "none";
  try {
    new sub.val();
  } catch (e) {
    newMethodErr = e.name;
  }
  let newStaticErr = "none";
  try {
    new Base.sm();
  } catch (e) {
    newStaticErr = e.name;
  }
  let bi = new BaseImp();
  let si = new SubImp(3, 4);
  let ss = new SubSpread(8, 9);
  return (
    bi.tag() +
    "|" +
    si.val() +
    "|" +
    sub.val() +
    "|" +
    ss.val() +
    "|" +
    calls.join(",") +
    "|" +
    newMethodErr +
    "|" +
    newStaticErr
  );
}
print("basic:", testBasicAndProhibitInvoke());
// CHKOUT: basic: base-imp|7|35|17|TypeError,TypeError,TypeError,TypeError|TypeError|TypeError

// CHKBC: Function<testBasicAndProhibitInvoke>(
// CHKBC: CreateBaseClass
// CHKBC: CreateBaseClass
// CHKBC: CreateDerivedClass
// CHKBC: CreateDerivedClass
// CHKBC: CreateDerivedClass

// 2. `this` TDZ before `super()`, double `super()`, default param `super()`.
function testSuperTdzAndDouble() {
  class Base {
    constructor(x) {
      this.x = x;
    }
    baseProp() {
      return this.x;
    }
  }
  class ReadThisBeforeSuper extends Base {
    constructor() {
      let x = this;
      super(1);
    }
  }
  class ReadSuperPropBeforeSuper extends Base {
    constructor() {
      let x = super.baseProp();
      super(1);
    }
  }
  class DefaultParamReadsThis extends Base {
    constructor(a = this) {
      super(a);
    }
  }
  class DefaultParamCallsSuper extends Base {
    constructor(a = super(41)) {
      this.x += 1;
    }
  }
  class DoubleSuper extends Base {
    constructor() {
      super(1);
      super(2);
    }
  }
  class DoubleSuperViaArrow extends Base {
    constructor() {
      const f = () => super(2);
      super(1);
      f();
    }
  }

  let errs = [];
  for (let C of [
    ReadThisBeforeSuper,
    ReadSuperPropBeforeSuper,
    DefaultParamReadsThis,
    DoubleSuper,
    DoubleSuperViaArrow,
  ]) {
    try {
      new C();
      errs.push("no-throw");
    } catch (e) {
      errs.push(e.name);
    }
  }
  let dp = new DefaultParamCallsSuper();
  return errs.join(",") + "|" + dp.x;
}
print("super-tdz:", testSuperTdzAndDouble());
// CHKOUT: super-tdz: ReferenceError,ReferenceError,ReferenceError,ReferenceError,ReferenceError|42

// 3. `super(...)` with > 255 arguments (CallWithNewTargetLong, P8).
function testSuperManyArgs() {
  class ManyBase {
    constructor() {
      this.len = arguments.length;
      this.check = arguments[0] + arguments[130] + arguments[259];
    }
  }
  class ManySub extends ManyBase {
    constructor() {
      super(
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
        11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
        21, 22, 23, 24, 25, 26, 27, 28, 29, 30,
        31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
        41, 42, 43, 44, 45, 46, 47, 48, 49, 50,
        51, 52, 53, 54, 55, 56, 57, 58, 59, 60,
        61, 62, 63, 64, 65, 66, 67, 68, 69, 70,
        71, 72, 73, 74, 75, 76, 77, 78, 79, 80,
        81, 82, 83, 84, 85, 86, 87, 88, 89, 90,
        91, 92, 93, 94, 95, 96, 97, 98, 99, 100,
        101, 102, 103, 104, 105, 106, 107, 108, 109, 110,
        111, 112, 113, 114, 115, 116, 117, 118, 119, 120,
        121, 122, 123, 124, 125, 126, 127, 128, 129, 130,
        131, 132, 133, 134, 135, 136, 137, 138, 139, 140,
        141, 142, 143, 144, 145, 146, 147, 148, 149, 150,
        151, 152, 153, 154, 155, 156, 157, 158, 159, 160,
        161, 162, 163, 164, 165, 166, 167, 168, 169, 170,
        171, 172, 173, 174, 175, 176, 177, 178, 179, 180,
        181, 182, 183, 184, 185, 186, 187, 188, 189, 190,
        191, 192, 193, 194, 195, 196, 197, 198, 199, 200,
        201, 202, 203, 204, 205, 206, 207, 208, 209, 210,
        211, 212, 213, 214, 215, 216, 217, 218, 219, 220,
        221, 222, 223, 224, 225, 226, 227, 228, 229, 230,
        231, 232, 233, 234, 235, 236, 237, 238, 239, 240,
        241, 242, 243, 244, 245, 246, 247, 248, 249, 250,
        251, 252, 253, 254, 255, 256, 257, 258, 259, 260
      );
    }
  }
  let m = new ManySub();
  return m.len + ":" + m.check;
}
print("super-many:", testSuperManyArgs());
// CHKOUT: super-many: 260:392

// 4. Derived & base constructor return coercion (including try/finally).
function testCtorReturns() {
  class Base {
    constructor(v) {
      this.v = v;
    }
  }
  class RetObjNoSuper extends Base {
    constructor() {
      return { custom: 99 };
    }
  }
  class RetFnNoSuper extends Base {
    constructor() {
      return function () {
        return 77;
      };
    }
  }
  class RetUndefAfterSuper extends Base {
    constructor() {
      super(11);
      return undefined;
    }
  }
  class RetUndefNoSuper extends Base {
    constructor() {
      return undefined;
    }
  }
  class RetPrimAfterSuper extends Base {
    constructor(p) {
      super(11);
      return p;
    }
  }
  let finLog = [];
  class RetTryFinallyObj extends Base {
    constructor() {
      try {
        return { ok: 5 };
      } finally {
        finLog.push("obj-fin");
      }
    }
  }
  class RetTryFinallyUndef extends Base {
    constructor() {
      try {
        super(33);
        return undefined;
      } finally {
        finLog.push("undef-fin:" + this.v);
      }
    }
  }
  class RetTryFinallyPrim extends Base {
    constructor() {
      try {
        super(44);
        return 123;
      } finally {
        finLog.push("prim-fin");
      }
    }
  }
  class BaseRetPrim {
    constructor() {
      this.b = 8;
      try {
        return 999;
      } finally {
        finLog.push("base-fin");
      }
    }
  }

  let rObj = new RetObjNoSuper();
  let rFn = new RetFnNoSuper();
  let rUndef = new RetUndefAfterSuper();
  let noSuperErr = "none";
  try {
    new RetUndefNoSuper();
  } catch (e) {
    noSuperErr = e.name;
  }
  let primErrs = [];
  for (let p of [42, "s", null, true]) {
    try {
      new RetPrimAfterSuper(p);
      primErrs.push("no-throw");
    } catch (e) {
      primErrs.push(e.name);
    }
  }
  let tfObj = new RetTryFinallyObj();
  let tfUndef = new RetTryFinallyUndef();
  let tfPrimErr = "none";
  try {
    new RetTryFinallyPrim();
  } catch (e) {
    tfPrimErr = e.name;
  }
  let bPrim = new BaseRetPrim();
  return (
    rObj.custom +
    "|" +
    rFn() +
    "|" +
    rUndef.v +
    "|" +
    noSuperErr +
    "|" +
    primErrs.join(",") +
    "|" +
    tfObj.ok +
    "|" +
    tfUndef.v +
    "|" +
    tfPrimErr +
    "|" +
    bPrim.b +
    "|" +
    finLog.join(",")
  );
}
print("ctor-returns:", testCtorReturns());
// CHKOUT: ctor-returns: 99|77|11|ReferenceError|TypeError,TypeError,TypeError,TypeError|5|33|TypeError|8|obj-fin,undef-fin:33,prim-fin,base-fin

// 5. `super.prop` / `super[k]` load, store, compound, update, call, delete.
function testSuperProperties() {
  let log = [];
  class Base {
    constructor() {
      this._g = 10;
      this.x = 1;
    }
    get g() {
      log.push("get:" + this._g);
      return this._g;
    }
    set g(v) {
      log.push("set:" + this._g + "->" + v);
      this._g = v;
    }
    mul(n) {
      return this._g * n;
    }
  }
  Base.prototype.plain = 100;

  class Sub extends Base {
    testOps() {
      let k = "g";
      let a = super.g;
      super.g = 20;
      super[k] += 5;
      let pre = ++super.g;
      let post = super[k]++;
      // Store on data property defines own property on `this`, not Base.prototype.
      super.plain = 200;
      let m1 = super.mul(2);
      let m2 = super["mul"](3);
      let delErr1 = "none";
      try {
        delete super.g;
      } catch (e) {
        delErr1 = e.name;
      }
      let delKeyEval = false;
      let delErr2 = "none";
      try {
        delete super[(delKeyEval = true, "g")];
      } catch (e) {
        delErr2 = e.name;
      }
      return (
        a +
        ":" +
        pre +
        ":" +
        post +
        ":" +
        this._g +
        ":" +
        this.plain +
        ":" +
        Base.prototype.plain +
        ":" +
        m1 +
        ":" +
        m2 +
        ":" +
        delErr1 +
        ":" +
        delKeyEval +
        ":" +
        delErr2
      );
    }
  }
  let s = new Sub();
  let res = s.testOps();
  return res + "|" + log.join(",");
}
print("super-props:", testSuperProperties());
// CHKOUT: super-props: 10:26:26:27:200:100:54:81:ReferenceError:true:ReferenceError|get:10,set:10->20,get:20,set:20->25,get:25,set:25->26,get:26,set:26->27

// 6. Object-literal `super.prop` (without arrows and with arrows).
function testObjectLiteralSuper() {
  let proto = {
    base: 50,
    get gx() {
      return this.offset + 5;
    },
    set gx(v) {
      this.offset = v;
    },
  };
  let objNoArrow = {
    __proto__: proto,
    offset: 10,
    m() {
      super.gx = 30;
      return super.base + super.gx;
    },
  };
  let objWithArrow = {
    __proto__: proto,
    offset: 2,
    m() {
      const f = () => super.base + super.gx;
      return f();
    },
  };
  return objNoArrow.m() + ":" + objWithArrow.m();
}
print("obj-super:", testObjectLiteralSuper());
// CHKOUT: obj-super: 85:57

// 7. Static/instance methods, getters, setters, computed keys & setFunctionName.
function testMethodsAndNames() {
  const sym = Symbol("mySym");
  const kMethod = "dynM";
  let Anon = class {};
  let evalOrder = [];
  class C {
    get [(evalOrder.push("g"), sym)]() {
      return this._s;
    }
    set [(evalOrder.push("s"), sym)](v) {
      this._s = v;
    }
    [(evalOrder.push("m"), kMethod)]() {
      return "dyn";
    }
    static get sg() {
      return "static-get";
    }
    static set sg(v) {
      C._sg = v;
    }
    static [sym]() {
      return "static-sym";
    }
  }
  let descSym = Object.getOwnPropertyDescriptor(C.prototype, sym);
  let descStatic = Object.getOwnPropertyDescriptor(C, "sg");
  let c = new C();
  c[sym] = 77;
  C.sg = 88;
  return (
    Anon.name +
    "|" +
    evalOrder.join(",") +
    "|" +
    descSym.get.name +
    "|" +
    descSym.set.name +
    "|" +
    C.prototype[kMethod].name +
    "|" +
    descStatic.get.name +
    "|" +
    descStatic.set.name +
    "|" +
    C[sym].name +
    "|" +
    c[sym] +
    "|" +
    C._sg +
    "|" +
    C[sym]()
  );
}
print("names:", testMethodsAndNames());
// CHKOUT: names: Anon|g,s,m|get [mySym]|set [mySym]|dynM|get sg|set sg|[mySym]|77|88|static-sym

// 8. Inner `ClassExprName` constness & TDZ in `extends` and computed keys (P3/P4).
function testClassExprName() {
  let assignErr = "none";
  let Cls = class Inner {
    tryAssign() {
      try {
        Inner = 123;
      } catch (e) {
        assignErr = e.name;
      }
      return Inner === Cls;
    }
  };
  let sameRef = new Cls().tryAssign();

  let compKeyRes = "none";
  try {
    let CompCls = class C {
      [C === undefined ? "ok" : "bad"]() {
        return "hit";
      }
    };
    compKeyRes = new CompCls().ok();
  } catch (e) {
    compKeyRes = e.name;
  }

  let extRes = "none";
  try {
    class ExtBase {}
    let ExtCls = class E extends (E === undefined ? ExtBase : Object) {};
    extRes = new ExtCls() instanceof ExtBase ? "undef-base" : "other";
  } catch (e) {
    extRes = e.name;
  }

  return assignErr + "|" + sameRef + "|" + compKeyRes + "|" + extRes;
}
print("class-expr-name:", testClassExprName());
// CHKTDZ: class-expr-name: TypeError|true|ReferenceError|ReferenceError
// CHKNOTDZ: class-expr-name: TypeError|true|hit|undef-base

// 9. Nested classes: heritage class expression & field-init nested class (P5).
function testNestedClasses() {
  class A extends (class B {
    who() {
      return "B";
    }
  }) {
    who() {
      return super.who() + "+A";
    }
  }
  class OuterField {
    x = class InnerField {
      #y = 42;
      getY() {
        return this.#y;
      }
    };
  }
  let a = new A();
  let of = new OuterField();
  let inner = new of.x();
  return a.who() + "|" + inner.getY();
}
print("nested:", testNestedClasses());
// CHKOUT: nested: B+A|42

// 10. Classes inside `for (let)`, `while`, and `try/finally` (including duplication).
function testLoopsAndFinally() {
  let forClasses = [];
  for (let i = 0; i < 3; ++i) {
    forClasses.push(
      class {
        getI() {
          return i;
        }
      }
    );
  }
  let whileClasses = [];
  let k = 0;
  while (k < 2) {
    let baseVal = k * 10;
    class WBase {
      b() {
        return baseVal;
      }
    }
    class WSub extends WBase {
      v() {
        return super.b() + 1;
      }
    }
    whileClasses.push(new WSub().v());
    ++k;
  }
  let finOut = [];
  function withFinally(retEarly) {
    try {
      if (retEarly) return "early";
      return "late";
    } finally {
      class FinCls {
        m() {
          return retEarly ? "F1" : "F2";
        }
      }
      finOut.push(new FinCls().m());
    }
  }
  let r1 = withFinally(true);
  let r2 = withFinally(false);
  return (
    forClasses.map((C) => new C().getI()).join(",") +
    "|" +
    whileClasses.join(",") +
    "|" +
    r1 +
    "," +
    r2 +
    "|" +
    finOut.join(",")
  );
}
print("loops-finally:", testLoopsAndFinally());
// CHKTDZ: loops-finally: 0,1,2|1,11|early,late|F1,F2
// CHKNOTDZ: loops-finally: 3,3,3|1,11|early,late|F1,F2

// 11. Numeric/array-index field on frozen object returned from super() throws TypeError.
function testFrozenIndexField() {
  class Base {
    constructor() {
      return Object.freeze({});
    }
  }
  class Sub extends Base {
    0 = 1;
  }
  try {
    new Sub();
    return "no-throw";
  } catch (e) {
    return e.name;
  }
}
print("frozen-idx:", testFrozenIndexField());
// CHKOUT: frozen-idx: TypeError

// 12. `delete super[expr]` checks derived-constructor `this` TDZ before
//     evaluating `expr` (ES2023 13.3.7.1).
function testDeleteSuperTdzOrder() {
  class Base {}
  let side = 0;
  let errBefore = "none";
  let sideBefore = -1;
  let errAfter = "none";
  let sideAfter = -1;
  class Sub extends Base {
    constructor() {
      try {
        delete super[(side = 1, "x")];
      } catch (e) {
        errBefore = e.name;
        sideBefore = side;
      }
      super();
      try {
        delete super[(side = 2, "x")];
      } catch (e) {
        errAfter = e.name;
        sideAfter = side;
      }
    }
  }
  new Sub();
  return errBefore + ":" + sideBefore + "|" + errAfter + ":" + sideAfter;
}
print("delete-super-tdz:", testDeleteSuperTdzOrder());
// CHKOUT: delete-super-tdz: ReferenceError:0|ReferenceError:2

// 12b. `delete super[key]` evaluates `this` and the key expression, then throws
//      ReferenceError without calling `ToPropertyKey(key)` (ES2024).
function testDeleteSuperNoToPropertyKey() {
  const log1 = [];
  const kLog = {
    toString() {
      log1.push("ts");
      return "x";
    },
  };
  const log2 = [];
  const kThrow = {
    toString() {
      log2.push("ts");
      throw new TypeError("should not coerce key");
    },
  };
  const obj = {
    __proto__: { x: 1 },
    m1() {
      try {
        delete super[(log1.push("keyexpr"), kLog)];
        return "no-throw";
      } catch (e) {
        return e.name + ";" + log1.join(",");
      }
    },
    m2() {
      try {
        delete super[(log2.push("keyexpr"), kThrow)];
        return "no-throw";
      } catch (e) {
        return e.name + ";" + log2.join(",");
      }
    },
  };
  return obj.m1() + "|" + obj.m2();
}
print("delete-super-key:", testDeleteSuperNoToPropertyKey());
// CHKOUT: delete-super-key: ReferenceError;keyexpr|ReferenceError;keyexpr

// 13. Computed `super[key]` evaluates `key` before `LoadParentNoTraps`
//     (matching ES2024 and Node on prototype swaps inside the key expression
//     itself, where Hermes IR has a pre-existing difference), while deferring
//     `ToPropertyKey` to `GetByValWithReceiver` / `PutByValWithReceiver`
//     (matching ES2024, Node, and Hermes IR on assignment and compound-
//     assignment ordering).
function testComputedSuperProtoOrder() {
  const objLoadKeyExpr = {
    __proto__: { x: 1 },
    m() {
      return super[(Object.setPrototypeOf(objLoadKeyExpr, { x: 2 }), "x")];
    },
  };
  const objLoad = {
    __proto__: { x: 1 },
    m() {
      const key = {
        toString() {
          Object.setPrototypeOf(objLoad, { x: 2 });
          return "x";
        },
      };
      return super[key] + ":" + typeof key;
    },
  };
  const objCall = {
    __proto__: {
      f() {
        return 1;
      },
    },
    m() {
      const key = {
        toString() {
          Object.setPrototypeOf(objCall, {
            f() {
              return 2;
            },
          });
          return "f";
        },
      };
      return super[key]() + ":" + typeof key;
    },
  };
  const objOptCall = {
    __proto__: {
      f() {
        return 1;
      },
    },
    m() {
      const key = {
        toString() {
          Object.setPrototypeOf(objOptCall, {
            f() {
              return 2;
            },
          });
          return "f";
        },
      };
      return super[key]?.() + ":" + typeof key;
    },
  };
  const objTag = {
    __proto__: {
      t() {
        return 1;
      },
    },
    m() {
      const key = {
        toString() {
          Object.setPrototypeOf(objTag, {
            t() {
              return 2;
            },
          });
          return "t";
        },
      };
      return super[key]`hi` + ":" + typeof key;
    },
  };
  const assignLog = [];
  const assignKey = {
    toString() {
      assignLog.push("key");
      return "x";
    },
  };
  class A {}
  class T extends A {
    m() {
      super[assignKey] = (assignLog.push("rhs"), 1);
    }
  }
  new T().m();
  const objMutSafe = {
    __proto__: {},
    m() {
      let k = "a";
      super[k] = ((k = "other"), 99);
      return this.a + ":" + this.other + ":" + k;
    },
  };
  let setLog = [];
  const objCompound = {
    __proto__: {
      get x() {
        return 1;
      },
      set x(v) {
        setLog.push("old:" + v);
      },
    },
    m() {
      const key = {
        toString() {
          setLog.push("key");
          Object.setPrototypeOf(objCompound, {
            get x() {
              return 2;
            },
            set x(v) {
              setLog.push("new:" + v);
            },
          });
          return "x";
        },
      };
      super[key] += 10;
      return setLog.join(",") + ":" + typeof key;
    },
  };
  return (
    objLoadKeyExpr.m() +
    "|" +
    objLoad.m() +
    "|" +
    objCall.m() +
    "|" +
    objOptCall.m() +
    "|" +
    objTag.m() +
    "|" +
    assignLog.join(",") +
    "|" +
    objMutSafe.m() +
    "|" +
    objCompound.m()
  );
}
print("super-proto-order:", testComputedSuperProtoOrder());
// CHKOUT: super-proto-order: 2|1:object|1:object|1:object|1:object|rhs,key|99:undefined:other|key,key,old:11:object

// 14. Class heritage expressions, computed method/field keys, and direct eval
//     inside them execute in strict mode even inside a sloppy function.
function testClassStrictModeHeaderAndKeys() {
  const obj1 = Object.freeze({ x: 1 });
  let keyErr = "no throw";
  try {
    class C {
      [(obj1.x = 2, "m")]() {}
    }
  } catch (e) {
    keyErr = e.name;
  }
  const obj2 = Object.freeze({ x: 1 });
  let heritageErr = "no throw";
  try {
    class D extends ((obj2.x = 2, Object)) {}
  } catch (e) {
    heritageErr = e.name;
  }
  const obj3 = Object.freeze({ x: 1 });
  let fieldKeyErr = "no throw";
  try {
    class E {
      [(obj3.x = 2, "f")] = 1;
    }
  } catch (e) {
    fieldKeyErr = e.name;
  }
  let evalStrict = false;
  class F {
    [(evalStrict = eval("(function() { return this === undefined; })()"),
    "k")]() {}
  }
  // Enclosing sloppy mode must be restored after class evaluation.
  const objAfter = Object.freeze({ x: 1 });
  objAfter.x = 2;
  return (
    keyErr +
    "|" +
    heritageErr +
    "|" +
    fieldKeyErr +
    "|" +
    evalStrict +
    "|" +
    objAfter.x
  );
}
print("class-strict:", testClassStrictModeHeaderAndKeys());
// CHKOUT: class-strict: TypeError|TypeError|TypeError|true|1

// 15. Base constructor normalizes non-object `new.target.prototype` (including
//     `null`) to `Object.prototype`, while `{ __proto__: null }` stays null.
function testBaseCtorNewTargetPrototype() {
  class C {
    constructor() {
      this.ok = 1;
    }
  }
  class CImp {}
  function NTNull() {}
  NTNull.prototype = null;
  function NTNum() {}
  NTNum.prototype = 42;
  const customProto = { tag: "custom" };
  function NTCustom() {}
  NTCustom.prototype = customProto;

  const iNull = Reflect.construct(C, [], NTNull);
  const iNum = Reflect.construct(C, [], NTNum);
  const iCustom = Reflect.construct(C, [], NTCustom);
  const impNull = Reflect.construct(CImp, [], NTNull);
  const nullProtoObj = { __proto__: null };
  return [
    Object.getPrototypeOf(iNull) === Object.prototype,
    Object.getPrototypeOf(iNum) === Object.prototype,
    Object.getPrototypeOf(iCustom) === customProto,
    Object.getPrototypeOf(impNull) === Object.prototype,
    Object.getPrototypeOf(nullProtoObj) === null,
  ].join(",");
}
print("base-nt-proto:", testBaseCtorNewTargetPrototype());
// CHKOUT: base-nt-proto: true,true,true,true,true

// Verify BFS-emitted native Direct class constructors & methods (zero IR fallback):
// CHKBC: Constructor<SubExp>(
// CHKBC: CreateThisForSuper
// CHKBC: CallWithNewTarget
// CHKBC: ThrowIfThisInitialized
// CHKBC: NCFunction<val>(
// CHKBC: GetByIdWithReceiverLong
// CHKBC: Constructor<ManySub>(
// CHKBC: CreateThisForSuper
// CHKBC: CallWithNewTargetLong
// CHKBC: ThrowIfThisInitialized
// CHKBC: NCFunction<testOps>(
// CHKBC: GetByIdWithReceiverLong
// CHKBC: PutByValWithReceiver
