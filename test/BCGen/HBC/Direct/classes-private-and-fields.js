/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc -O0 -eager -Xes6-block-scoping -Xenable-tdz -test262 -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -Xg3 -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck --check-prefix=CHKOUT %s

// 1. Instance & static public/private fields: evaluation order, undefined
//    default, and computed field keys with setFunctionName.
function testFieldsOrderAndNames() {
  let order = [];
  const kFn = "compFn";
  const kArr = "compArr";
  const kCls = "compCls";
  const kSym = Symbol("symField");

  class C {
    undefPub;
    #undefPriv;
    [(order.push("k1"), kFn)] = function () {
      return 1;
    };
    [(order.push("k2"), kArr)] = () => 2;
    [(order.push("k3"), kCls)] = class {};
    [(order.push("k4"), kSym)] = (order.push("init-sym"), 99);
    #privInit = (order.push("init-priv"), 42);
    plainFn = function () {};
    static sUndef;
    static #sPrivUndef;
    static [(order.push("sk1"), "sKey")] = (order.push("init-sKey"), 7);
    static #sPriv = (order.push("init-sPriv"), 8);
    readAll() {
      return (
        this.undefPub +
        ":" +
        this.#undefPriv +
        ":" +
        this.#privInit +
        ":" +
        this[kSym] +
        ":" +
        this[kFn].name +
        ":" +
        this[kArr].name +
        ":" +
        this[kCls].name +
        ":" +
        this.plainFn.name +
        ":" +
        C.sUndef +
        ":" +
        C.#sPrivUndef +
        ":" +
        C.sKey +
        ":" +
        C.#sPriv
      );
    }
  }
  order.push("before-new");
  let c = new C();
  return order.join(",") + "|" + c.readAll();
}
print("fields:", testFieldsOrderAndNames());
// CHKOUT: fields: k1,k2,k3,k4,sk1,init-sKey,init-sPriv,before-new,init-sym,init-priv|undefined:undefined:42:99:compFn:compArr:compCls:plainFn:undefined:undefined:7:8

// CHKBC: Function<testFieldsOrderAndNames>(
// CHKBC: CreatePrivateName
// CHKBC: CreateBaseClass

// 2. Private methods, standalone private getters, standalone private setters
//    (P2), private getter/setter pairs, and brand checks (instance & static).
function testPrivateMethodsAccessorsAndBrands() {
  class Box {
    #val = 10;
    #setLog = 0;
    #m(k) {
      return this.#val * k;
    }
    get #getOnly() {
      return this.#val + 1;
    }
    set #setOnly(v) {
      this.#setLog = v;
    }
    get #gs() {
      return this.#val;
    }
    set #gs(v) {
      this.#val = v;
    }

    static #sv = 50;
    static #sm(k) {
      return this.#sv + k;
    }
    static get #sGetOnly() {
      return this.#sv * 2;
    }
    static set #sSetOnly(v) {
      this.#sv = v;
    }
    static get #sgs() {
      return this.#sv;
    }
    static set #sgs(v) {
      this.#sv = v;
    }

    exercise() {
      this.#setOnly = 77;
      let g1 = this.#getOnly;
      let m1 = this.#m(3);
      let gsBefore = this.#gs;
      this.#gs = 20;
      let gsAfter = this.#gs;

      let readSetOnlyErr = "none";
      try {
        void this.#setOnly;
      } catch (e) {
        readSetOnlyErr = e.name;
      }
      let writeGetOnlyErr = "none";
      try {
        this.#getOnly = 5;
      } catch (e) {
        writeGetOnlyErr = e.name;
      }
      let writeMethodErr = "none";
      try {
        this.#m = 5;
      } catch (e) {
        writeMethodErr = e.name;
      }

      return (
        this.#setLog +
        ":" +
        g1 +
        ":" +
        m1 +
        ":" +
        gsBefore +
        ":" +
        gsAfter +
        ":" +
        readSetOnlyErr +
        ":" +
        writeGetOnlyErr +
        ":" +
        writeMethodErr
      );
    }

    static checkBrands(other) {
      let errs = [];
      let ops = [
        () => other.#val,
        () => {
          other.#val = 1;
        },
        () => other.#m(1),
        () => other.#getOnly,
        () => {
          other.#setOnly = 1;
        },
        () => other.#gs,
        () => {
          other.#gs = 1;
        },
      ];
      for (let op of ops) {
        try {
          op();
          errs.push("no-throw");
        } catch (e) {
          errs.push(e.name);
        }
      }
      return errs.join(",");
    }

    static exerciseStatic() {
      let a = this.#sm(5);
      let b = this.#sGetOnly;
      this.#sSetOnly = 60;
      let c = this.#sgs;
      this.#sgs = 65;
      let d = this.#sgs;
      return a + ":" + b + ":" + c + ":" + d;
    }

    static readStaticFieldViaThis() {
      return this.#sv;
    }
  }
  class SubBox extends Box {}
  class Unrelated {}

  let b = new Box();
  let subStaticErr = "none";
  try {
    SubBox.readStaticFieldViaThis();
  } catch (e) {
    subStaticErr = e.name;
  }
  return (
    b.exercise() +
    "|" +
    Box.exerciseStatic() +
    "|" +
    Box.checkBrands({}) +
    "|" +
    Box.checkBrands(new Unrelated()) +
    "|" +
    subStaticErr
  );
}
print("priv-accessors:", testPrivateMethodsAccessorsAndBrands());
// CHKOUT: priv-accessors: 77:11:30:10:20:TypeError:TypeError:TypeError|55:100:60:65|TypeError,TypeError,TypeError,TypeError,TypeError,TypeError,TypeError|TypeError,TypeError,TypeError,TypeError,TypeError,TypeError,TypeError|TypeError

// 3. Double-init check via base constructor returning existing instance.
function testDoubleInit() {
  class Base {
    constructor(existing) {
      if (existing) return existing;
    }
  }
  let initEvalCount = 0;
  class SubField extends Base {
    #f = ++initEvalCount;
    getF() {
      return this.#f;
    }
  }
  class SubMethod extends Base {
    #m() {
      return 1;
    }
  }

  let firstField = new SubField(null);
  let fieldErr = "none";
  try {
    new SubField(firstField);
  } catch (e) {
    fieldErr =
      e.name +
      ":" +
      (e.message.indexOf("Cannot initialize private field twice.") >= 0);
  }

  let firstMethod = new SubMethod(null);
  let methodErr = "none";
  try {
    new SubMethod(firstMethod);
  } catch (e) {
    methodErr =
      e.name +
      ":" +
      (e.message.indexOf("Cannot initialize private field twice.") >= 0);
  }
  return firstField.getF() + "|" + initEvalCount + "|" + fieldErr + "|" + methodErr;
}
print("double-init:", testDoubleInit());
// CHKOUT: double-init: 1|2|TypeError:true|TypeError:true

// 4. `#x in obj` (fields, methods, getters, setters, wrong class, primitives).
function testPrivateIn() {
  class A {
    #f = 1;
    #m() {}
    get #g() {
      return 2;
    }
    set #s(v) {}
    get #gs() {
      return 3;
    }
    set #gs(v) {}
    static test(o) {
      return [
        #f in o,
        #m in o,
        #g in o,
        #s in o,
        #gs in o,
      ].join(",");
    }
    static testPrim(p) {
      try {
        return #f in p;
      } catch (e) {
        return e.name;
      }
    }
  }
  class B {}
  return (
    A.test(new A()) +
    "|" +
    A.test({}) +
    "|" +
    A.test(new B()) +
    "|" +
    A.testPrim(42) +
    "," +
    A.testPrim(null) +
    "," +
    A.testPrim("str")
  );
}
print("priv-in:", testPrivateIn());
// CHKOUT: priv-in: true,true,true,true,true|false,false,false,false,false|false,false,false,false,false|TypeError,TypeError,TypeError

// 5. Optional chaining `obj?.#x` & `obj?.#m()`, receiver preservation.
function testOptionalPrivate() {
  class Opt {
    #x;
    constructor(x) {
      this.#x = x;
    }
    #m(delta) {
      return this.#x + delta;
    }
    get #g() {
      return this.#x * 2;
    }
    static run() {
      let a = new Opt(10);
      let b = new Opt(999);
      let n = null;
      let u = undefined;
      let cur = a;
      // Receiver must remain `a` even though argument mutates `cur = b`.
      let callRes = cur?.#m(((cur = b), 5));
      return [
        String(n?.#x),
        String(u?.#m(1)),
        a?.#x,
        a?.#g,
        callRes,
        cur.#x,
      ].join(",");
    }
  }
  return Opt.run();
}
print("opt-priv:", testOptionalPrivate());
// CHKOUT: opt-priv: undefined,undefined,10,20,15,999

// 6. Compound, update, and logical assignment on private fields & accessors.
function testPrivateCompoundAndLogical() {
  let objEvalCount = 0;
  let rhsSkippedEval = 0;
  let gsGets = 0;
  let gsSets = 0;
  class Acc {
    #x = 10;
    #accVal = 0;
    get #gs() {
      ++gsGets;
      return this.#accVal;
    }
    set #gs(v) {
      ++gsSets;
      this.#accVal = v;
    }
    test() {
      let self = this;
      function getSelf() {
        ++objEvalCount;
        return self;
      }
      getSelf().#x += 5; // 15
      let pre = ++this.#x; // 16
      let post = this.#x++; // 16 -> 17
      let dec = --this.#x; // 16

      // Logical assignment with short-circuiting.
      this.#x ||= (++rhsSkippedEval, 999); // stays 16
      this.#x ??= (++rhsSkippedEval, 888); // stays 16
      this.#x &&= 30; // becomes 30

      // Private getter/setter compound, update, logical assignment.
      this.#gs ||= 5; // get(0), set(5)
      this.#gs += 10; // get(5), set(15)
      let gPre = ++this.#gs; // get(15), set(16)
      let gPost = this.#gs++; // get(16), set(17)
      this.#gs ||= (++rhsSkippedEval, 999); // get(17), skipped

      return [
        objEvalCount,
        rhsSkippedEval,
        pre,
        post,
        dec,
        this.#x,
        gPre,
        gPost,
        this.#gs,
        gsGets,
        gsSets,
      ].join(",");
    }
  }
  return new Acc().test();
}
print("priv-compound:", testPrivateCompoundAndLogical());
// CHKOUT: priv-compound: 1,0,16,16,16,30,16,16,17,6,4

// 7. Static blocks: separate `var` scope, `super`, `this`, private field &
//    method/setter access (tested under both non-debug and -Xg3 per P6!), and
//    source-order interleaving with static fields.
function testStaticBlocks() {
  var outerVar = "outer";
  let log = [];
  class SBase {
    static baseVal = 100;
    static baseFn() {
      return this.label + ":" + this.baseVal;
    }
  }
  class SSub extends SBase {
    static label = (log.push("f1"), "SSub");
    static #secret = (log.push("pf1"), 7);
    static #sink = 0;
    static #sMethod(n) {
      return this.#secret + n;
    }
    static set #sSet(v) {
      this.#sink = v;
    }
    static {
      // `var` is scoped to the static block, not `testStaticBlocks`.
      log.push("sb1:" + typeof outerVar + ":" + typeof innerVar);
      var outerVar = "inner";
      var innerVar = 123;
      this.#sSet = super.baseVal + this.#sMethod(3);
      log.push("sb1-after:" + outerVar + ":" + innerVar + ":" + super.baseFn());
    }
    static afterBlock = (log.push("f2:" + this.#sink), this.#sink * 2);
    static {
      log.push("sb2:" + this.afterBlock + ":" + (#secret in this));
    }
  }
  return (
    outerVar +
    "|" +
    typeof innerVar +
    "|" +
    SSub.afterBlock +
    "|" +
    log.join(",")
  );
}
print("static-blocks:", testStaticBlocks());
// CHKOUT: static-blocks: outer|undefined|220|f1,pf1,sb1:undefined:undefined,sb1-after:inner:123:SSub:100,f2:110,sb2:220:true

// 8. Anonymous class expressions in computed fields (instance & static) and
//    computed object properties receive SetFunctionName BEFORE methods and
//    static initializers run.
function testComputedClassNamingOrder() {
  class Outer {
    ["inner"] = class {
      static observed = this.name;
      static name = "kept";
    };
    static ["sInner"] = class {
      static observed = this.name;
      static name = "sKept";
    };
    static ["sMethodName"] = class {
      static name() {
        return 77;
      }
    };
  }
  const o = new Outer();
  const obj1 = {
    ["k3"]: class {
      static name() {
        return 99;
      }
    },
  };
  const obj2 = {
    ["k4"]: class {
      static observed = this.name;
    },
  };
  const sym = Symbol("symCls");
  const objSym = {
    [sym]: class {
      static observed = this.name;
    },
  };
  return [
    o.inner.observed,
    o.inner.name,
    Outer.sInner.observed,
    Outer.sInner.name,
    Outer.sMethodName.name(),
    obj1.k3.name(),
    obj2.k4.observed,
    objSym[sym].observed,
  ].join("|");
}
print("computed-cls-name:", testComputedClassNamingOrder());
// CHKOUT: computed-cls-name: inner|kept|sInner|sKept|77|99|k4|[symCls]

// 9. Multiline computed anonymous class expression preserves its own source
//    location when CreateDerivedClass throws (both object literal & class field).
function testComputedAnonClassDebugLoc() {
  let objLine = -1;
  let clsObjLine = -1;
  try {
    let baseErr = new Error();
    const obj = {
      ["C"]:
        class extends 1 {},
    };
    void obj;
  } catch (e) {
    let m = String(e.stack).match(/:(\d+):\d+\)/);
    clsObjLine = m ? Number(m[1]) : -1;
  }
  let baseLine = -1;
  try {
    throw new Error();
  } catch (e) {
    let m = String(e.stack).match(/:(\d+):\d+\)/);
    baseLine = m ? Number(m[1]) : -1;
  }
  // `class extends 1 {}` is 9 lines before `throw new Error()`.
  let fieldLine = -1;
  try {
    class Host {
      ["F"] =
        class extends 1 {};
    }
    new Host();
  } catch (e) {
    let m = String(e.stack).match(/:(\d+):\d+\)/);
    fieldLine = m ? Number(m[1]) : -1;
  }
  // `class extends 1 {};` inside Host is 10 lines after `throw new Error()`.
  return (baseLine - clsObjLine) + "|" + (fieldLine - baseLine);
}
print("computed-cls-loc:", testComputedAnonClassDebugLoc());
// CHKOUT: computed-cls-loc: 9|10

// Verify Direct private opcodes emitted natively (zero IR fallback):
// CHKBC: Function<wideClassRetry>(1 params, {{2[6-9][0-9]|[3-9][0-9][0-9]}} registers,
// CHKBC: Function<<instance_members_initializer:C>>(
// CHKBC: AddOwnPrivateBySym
// CHKBC: NCFunction<exercise>(
// CHKBC: GetOwnPrivateBySym
// CHKBC: PutOwnPrivateBySym
// CHKBC: PrivateIsIn
// CHKBC: Function<<SSub:static_block_0>>(
// CHKBC: GetByIdWithReceiverLong

// 13. Normal-to-wide (>256 regs) retry inside a function containing a named
//     ClassExpression with private field/method, computed field key, static
//     block, and self-name reference in static initialization.
function wideClassTakeLast() {
  return arguments[arguments.length - 1];
}
function wideClassRetry() {
  var c0 = 1, c1 = 2, c2 = 3, c3 = 4, c4 = 5, c5 = 6, c6 = 7, c7 = 8, c8 = 9, c9 = 10;
  var key = "dyn";
  var Cls = class NamedWide {
    #priv = 10;
    #mul(n) { return this.#priv * n; }
    [key] = 5;
    static selfOk = NamedWide.name;
    static blockVal = 0;
    static {
      this.blockVal = NamedWide.selfOk === "NamedWide" ? 7 : -1;
    }
    compute() { return this.#mul(3) + this[key]; }
  };
  var extra = wideClassTakeLast(
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c0, c1, c2, c3, c4, c5, c6, c7, c8, c9,
    c9
  );
  return new Cls().compute() + ":" + Cls.blockVal + ":" + extra;
}
print("wideClassRetry:", wideClassRetry());
// CHKOUT: wideClassRetry: 35:7:10
