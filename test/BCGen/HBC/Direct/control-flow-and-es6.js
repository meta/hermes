/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --check-prefix=CHKOUT %s

// 1. Leaf function with loops, fused compare-branch, JmpTypeOfIs, ToInt32,
//    ToUint32, GetByIndex, and ZERO Create*Environment.
function leafFast(arr, n, x) {
  let sum = 0;
  let i = 0;
  while (i < n) {
    sum = (sum + (arr[2] | 0) + (0 | x) + (x >>> 0)) | 0;
    i++;
  }
  if (typeof x === "string") {
    return -1;
  }
  return sum;
}
print("leafFast:", leafFast([10, 20, 30], 3, 5), leafFast([1, 2, 3], 1, "hi"));
// CHKOUT: leafFast: 120 -1

// CHKBC: Function<leafFast>(4 params,
// CHKBC-NOT: Create{{.*}}Environment
// CHKBC: JNotLessLong
// CHKBC: GetByIndex
// CHKBC: ToInt32
// CHKBC: ToInt32
// CHKBC: ToUint32
// CHKBC: JmpTypeOfIsLong

// Also verify NaN-safe negation in fused compare-branches (`NaN < 5` is false!).
function testNaNBranch(v) {
  if (v < 5) {
    return "lt";
  }
  if (!(v <= 5)) {
    return "not-le";
  }
  return "other";
}
print("nanBranch:", testNaNBranch(NaN), testNaNBranch(3), testNaNBranch(5));
// CHKOUT: nanBranch: not-le lt other

// 2. Per-iteration block-scoped `while { let }` and `do { let } while`.
function testWhilePerIter() {
  let fs = [];
  let n = 0;
  while (n < 3) {
    let x = n++ * 10;
    fs.push(() => x);
  }
  let ds = [];
  let m = 0;
  do {
    let y = m++ + 100;
    ds.push(() => y);
  } while (m < 2);
  return fs.map(f => f()).join(",") + "|" + ds.map(f => f()).join(",");
}
print("whilePerIter:", testWhilePerIter());
// CHKOUT: whilePerIter: 0,10,20|100,101

// 3. Per-iteration `for (let)`: body-only capture (with `continue` copy-back)
//    AND header capture (`init`, `test`, `update`).
function testForPerIter() {
  let bodyFs = [];
  for (let i = 0; i < 3; i++) {
    bodyFs.push(() => i);
    if (i === 1) {
      i = 10;
      continue;
    }
  }
  let upFs = [];
  let scopedFs = [];
  let initGet = null;
  for (let i = 0, g = () => i; i < 3; i++, upFs.push(() => i)) {
    if (!initGet) initGet = g;
    scopedFs.push(() => i);
  }
  return (
    bodyFs.map(f => f()).join(",") + "|" +
    initGet() + "|" +
    scopedFs.map(f => f()).join(",") + "|" +
    upFs.map(f => f()).join(",")
  );
}
print("forPerIter:", testForPerIter());
// CHKOUT: forPerIter: 0,10|0|0,1,2|1,2,3

// 4. Per-iteration `for (let [x = () => x] of rows)` AND `for (let x in rhs)` TDZ.
function testForInOfPerIterAndTDZ() {
  let out = [];
  for (let [x = () => x] of [[undefined], [42]]) {
    out.push(x);
  }
  let r1 = (out[0]() === out[0]) + ":" + out[1];

  let rhsClosure = null;
  let bodyClosures = [];
  let srcObj = { a: 1, b: 2 };
  for (let k in (rhsClosure = () => k, srcObj)) {
    bodyClosures.push(() => k);
  }
  let rhsErr = "none";
  try {
    rhsClosure();
  } catch (e) {
    rhsErr = e.name;
  }
  return r1 + "|" + rhsErr + "|" + bodyClosures.map(f => f()).join(",");
}
print("forInOfPerIter:", testForInOfPerIterAndTDZ());
// CHKOUT: forInOfPerIter: true:42|ReferenceError|a,b

// 5. `for-of`: `continue` leaves iterator OPEN; `break` and outer `continue`
//    close iterator.
function makeTrackingIter(values, log, name) {
  let idx = 0;
  return {
    [Symbol.iterator]() {
      return {
        next() {
          if (idx < values.length) {
            return { value: values[idx++], done: false };
          }
          return { value: undefined, done: true };
        },
        return() {
          log.push(name + ":return");
          return { value: undefined, done: true };
        },
      };
    },
  };
}

function testForOfContinueVsBreak() {
  let log = [];
  let seen = [];
  for (let v of makeTrackingIter([1, 2, 3], log, "cont")) {
    if (v === 2) continue;
    seen.push(v);
  }
  let seenBreak = [];
  for (let v of makeTrackingIter([10, 20, 30], log, "brk")) {
    seenBreak.push(v);
    if (v === 20) break;
  }
  outer: for (let i = 0; i < 2; i++) {
    for (let v of makeTrackingIter([7, 8], log, "outer" + i)) {
      if (v === 7) continue outer;
    }
  }
  return seen.join(",") + "|" + seenBreak.join(",") + "|" + log.join(",");
}
print("forOfClose:", testForOfContinueVsBreak());
// CHKOUT: forOfClose: 1,3|10,20|brk:return,outer0:return,outer1:return

// 6. Nested `ArrayPattern` `let [[a]] = outerIter` where `innerIter.next()`
//    throws: inner `return` is NOT called, outer `return` IS called!
function testNestedArrayPatternClose() {
  let log = [];
  let innerIterable = {
    [Symbol.iterator]() {
      return {
        next() {
          log.push("inner:next");
          throw new Error("boom");
        },
        return() {
          log.push("inner:return");
          return { done: true };
        },
      };
    },
  };
  let outerIdx = 0;
  let outerIterable = {
    [Symbol.iterator]() {
      return {
        next() {
          log.push("outer:next");
          if (outerIdx++ === 0) {
            return { value: innerIterable, done: false };
          }
          return { done: true };
        },
        return() {
          log.push("outer:return");
          return { done: true };
        },
      };
    },
  };
  let caught = "none";
  try {
    let [[a]] = outerIterable;
  } catch (e) {
    caught = e.message;
  }
  // Also test normal completion closes unfinished iterator.
  let normalLog = [];
  let [first] = makeTrackingIter([99, 100], normalLog, "norm");
  return caught + "|" + log.join(",") + "|" + first + ":" + normalLog.join(",");
}
print("nestedArrayPat:", testNestedArrayPatternClose());
// CHKOUT: nestedArrayPat: boom|outer:next,inner:next,outer:return|99:norm:return

// 7. Nested `try`/`catch`/`finally`:
//    - `try { try { return 1; } finally { throw 2; } } catch (e) { return e; }` -> 2
//    - Conditional return reopens ALL exited tries!
//    - `return x` snapshots `x` before `finally` mutates `x`.
function testNestedTryThrowInFinally() {
  try {
    try {
      return 1;
    } finally {
      throw 2;
    }
  } catch (e) {
    return e;
  }
}

function testConditionalReturnReopen(cond, log) {
  try {
    try {
      if (cond) return 1;
      throw 99;
    } finally {
      log.push("innerFin");
    }
  } catch (e) {
    log.push("outerCatch:" + e);
    return e;
  }
}

function testReturnSnapshot() {
  let x = 7;
  try {
    return x;
  } finally {
    x = 999;
  }
}

let reopenLog1 = [];
let reopenLog2 = [];
print(
  "tryFinally:",
  testNestedTryThrowInFinally(),
  testConditionalReturnReopen(true, reopenLog1),
  reopenLog1.join(","),
  testConditionalReturnReopen(false, reopenLog2),
  reopenLog2.join(","),
  testReturnSnapshot()
);
// CHKOUT: tryFinally: 2 1 innerFin 99 innerFin,outerCatch:99 7

// 8. Switches: UIntSwitchImm (duplicate -0/0 & dup key + fall-through),
//    StringSwitchImm (duplicate key + fall-through), and comparison-chain
//    discriminator snapshot `switch (x) { case (x = 2): ... }`.
function testUIntSwitch(v) {
  let out = "";
  switch (v) {
    case -0: out += "first0;"; break;
    case 0: out += "dup0;"; break;
    case 1: out += "c1;";
    case 2: out += "c2;"; break;
    case 3: out += "first3;";
    case 4: out += "c4;"; break;
    case 3: out += "dup3;"; break;
    case 5: out += "c5;"; break;
    case 6: out += "c6;"; break;
    case 7: out += "c7;"; break;
    case 8: out += "c8;"; break;
    case 9: out += "c9;"; break;
    case 10: out += "c10;"; break;
    default: out += "def;"; break;
  }
  return out;
}
// CHKBC: Function<testUIntSwitch>(2 params,
// CHKBC: UIntSwitchImm

function testStringSwitch(s) {
  let out = "";
  switch (s) {
    case "k0": out += "v0;"; break;
    case "k1": out += "v1;";
    case "k2": out += "firstK2;"; break;
    case "k2": out += "dupK2;"; break;
    case "k3": out += "v3;"; break;
    case "k4": out += "v4;"; break;
    case "k5": out += "v5;"; break;
    case "k6": out += "v6;"; break;
    case "k7": out += "v7;"; break;
    case "k8": out += "v8;"; break;
    case "k9": out += "v9;"; break;
    case "k10": out += "v10;"; break;
    default: out += "sdef;"; break;
  }
  return out;
}
// CHKBC: Function<testStringSwitch>(2 params,
// CHKBC: StringSwitchImm

function testSwitchSnapshot() {
  let x = 1;
  switch (x) {
    case (x = 2):
      return "wrong:" + x;
    case 1:
      return "ok:" + x;
    default:
      return "def:" + x;
  }
}

print(
  "switches:",
  testUIntSwitch(0),
  testUIntSwitch(-0),
  testUIntSwitch(1),
  testUIntSwitch(3),
  testUIntSwitch(99),
  testStringSwitch("k1"),
  testStringSwitch("k2"),
  testStringSwitch("nope"),
  testSwitchSnapshot()
);
// CHKOUT: switches: first0; first0; c1;c2; first3;c4; def; v1;firstK2; firstK2; sdef; ok:2

// 9. `new`: `new C(mutateCPrototype())` + primitive vs object return
//    (`SelectObject`).
function testNewAndSelectObject() {
  let proto1 = { tag: "p1" };
  let proto2 = { tag: "p2" };
  function C(v) {
    this.v = v;
    if (v === "prim") return 123;
    if (v === "obj") return { custom: true };
  }
  C.prototype = proto1;
  let inst1 = new C((C.prototype = proto2, "prim"));
  let inst2 = new C("obj");
  return (
    (Object.getPrototypeOf(inst1) === proto2) + ":" +
    inst1.tag + ":" + inst1.v + ":" +
    inst2.custom
  );
}
print("newSelect:", testNewAndSelectObject());
// CHKOUT: newSelect: true:p2:prim:true

// CHKBC: Function<testNewAndSelectObject>(1 params,
// CHKBC: CreateThisForNew
// CHKBC: Construct
// CHKBC: SelectObject

// 10. Spread calls `obj.m(1, ...arr, 2)`, spread `new C(1, ...arr, 2)`,
//     spread `eval`, and 260-arg plain call.
function sumAll() {
  let s = 0;
  for (let i = 0; i < arguments.length; i++) s += arguments[i];
  return arguments.length + ":" + s;
}

function testSpreadsAndManyArgs() {
  let obj = {
    name: "receiver",
    m(a, b, c, d) {
      return (this === obj) + ":" + this.name + ":" + [a, b, c, d].join(",");
    },
  };
  let arr = [20, 30];
  let rCall = obj.m(1, ...arr, 2);

  function Pair(a, b, c, d) {
    this.vals = [a, b, c, d].join(",");
  }
  let p = new Pair(1, ...arr, 2);

  let evArgs = ["40 + 2"];
  let rEval1 = eval(...evArgs);
  let emptyEv = [];
  let rEval2 = eval(...emptyEv);
  let rShadowEval = (function(eval) {
    return eval(1, ...arr, 2);
  })((a, b, c, d) => a + b + c + d);

  let r260 = sumAll(
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1,1,1
  );

  return rCall + "|" + p.vals + "|" + rEval1 + ":" + rEval2 + ":" + rShadowEval + "|" + r260;
}
print("spreadMany:", testSpreadsAndManyArgs());
// CHKOUT: spreadMany: true:receiver:1,20,30,2|1,20,30,2|42:undefined:53|260:260

// 11. Default, rest, destructured params + `hasParameterExpressions` body `var`
//     + parameter TDZ.
function testNonSimpleParams(
  a = 10,
  [b, c = 3] = [2],
  { d = 4, ...restObj } = { d: 40, e: 50 },
  ...restArgs
) {
  return [a, b, c, d, restObj.e, restArgs.join("-")].join(",");
}

function testParamExprBodyVar(a = 5, getParamA = () => a) {
  var a;
  let initialBodyA = a;
  a = 99;
  return initialBodyA + ":" + a + ":" + getParamA();
}

function testParamTDZ(a = () => b, b = 1) {
  return a();
}
function testParamTDZThrows(a = (() => b)(), b = 1) {
  return a;
}
let paramTdzErr = "none";
try {
  testParamTDZThrows();
} catch (e) {
  paramTdzErr = e.name;
}
print(
  "params:",
  testNonSimpleParams(undefined, undefined, undefined, 7, 8),
  testParamExprBodyVar(12),
  testParamTDZ(),
  paramTdzErr
);
// CHKOUT: params: 10,2,3,40,50,7-8 12:99:12 1 ReferenceError

// 12. Tagged templates & untagged templates.
function idTag(strings, ...subs) {
  return { strings, subs };
}

function testTemplates() {
  let s1 = idTag`x`.strings;
  let s2 = idTag`x`.strings;
  let loopSites = [];
  for (let i = 0; i < 2; i++) {
    loopSites.push(idTag`loop`.strings);
  }

  let other = {
    label: "other",
    tag(strings, v) { return "OTHER:" + this.label + ":" + v; },
  };
  let obj = {
    label: "orig",
    tag(strings, v) { return "ORIG:" + this.label + ":" + v; },
  };
  let orderRes = obj.tag`${(obj = other, "val")}`;

  let invalidEsc = idTag`\unicode${1}`;
  let toStrObj = { toString() { return "STR"; }, valueOf() { return "VAL"; } };
  let untagged = `hello-${toStrObj}-${1 + 2}`;

  return (
    (s1 === s2) + ":" +
    (loopSites[0] === loopSites[1]) + ":" +
    orderRes + ":" +
    (invalidEsc.strings[0] === undefined) + ":" +
    invalidEsc.strings.raw[0] + ":" +
    untagged
  );
}
print("templates:", testTemplates());
// CHKOUT: templates: false:true:ORIG:orig:val:true:\unicode:hello-STR-3

// 13. RegExp named capture groups (including duplicate group names).
function testRegExpNamedGroups() {
  let re1 = /(?<year>\d{4})-(?<month>\d{2})/;
  let m1 = re1.exec("2026-12");
  let re2 = /(?<g>a)|(?<g>b)/;
  let m2a = re2.exec("a");
  let m2b = re2.exec("b");
  return m1.groups.year + "-" + m1.groups.month + "|" + m2a.groups.g + ":" + m2b.groups.g;
}
print("regexp:", testRegExpNamedGroups());
// CHKOUT: regexp: 2026-12|a:b

// 14. BigInt literals.
function testBigInt() {
  let a = 123456789012345678901234567890n;
  let b = 10n;
  return (a + b).toString() + ":" + (-b).toString() + ":" + (a > b);
}
print("bigint:", testBigInt());
// CHKOUT: bigint: 123456789012345678901234567900:-10:true

// 15. Annex B `if (0) { function f() {} }` and `if (1) { function g() {} }`.
function testAnnexB() {
  if (0) {
    function deadFn() { return 1; }
  }
  if (1) {
    function liveFn() { return 7; }
  }
  return (typeof deadFn) + ":" + liveFn();
}
print("annexB:", testAnnexB());
// CHKOUT: annexB: undefined:7

// 16. TDZ RHS ordering + `let x;` uninitialized transition + sloppy
//     FunctionExprName silent no-op. (Static `const` reassignment requires
//     -test262 in Hermes Sema and is tested in tdz-const.js.)
function testTDZAndConst() {
  let log = [];
  const writeL = () => {
    l = (log.push("rhs"), 2);
  };
  try {
    writeL();
  } catch (e) {
    log.push(e.name);
  }
  let l = 1;
  writeL();
  log.push("val:" + l);
  let u;
  let feRes = (function self() {
    self = 123;
    return typeof self;
  })();
  return log.join(",") + "|" + u + "|" + feRes;
}
print("tdzConst:", testTDZAndConst());
// CHKOUT: tdzConst: rhs,ReferenceError,rhs,val:2|undefined|function

// 17. Sloppy `(arguments) => arguments.length` vs captured `arguments`.
function testArgumentsGuard() {
  let arrowShadow = (arguments) => arguments.length;
  let arrowCapture = () => arguments.length + ":" + arguments[0];
  return arrowShadow([1, 2, 3, 4]) + "|" + arrowCapture();
}
print("argsGuard:", testArgumentsGuard("first", "second"));
// CHKOUT: argsGuard: 4|2:first

// 18. Object literals (buffer, PutOwnBySlotIdx, computed, getters/setters,
//     __proto__, spread) & object destructuring with rest.
function testObjectLiteralsAndDestr() {
  let proto = { inherited: 55 };
  let dynKey = "comp";
  let x = 7;
  let o = {
    __proto__: proto,
    a: 1,
    b: x + 2,
    [dynKey]: 33,
    get g() { return this.a + this.b; },
    ...{ spreadProp: 99 },
  };
  const { a, [dynKey]: cVal, ...rest } = o;
  return (
    o.inherited + ":" + o.g + ":" + a + ":" + cVal + ":" +
    rest.b + ":" + rest.spreadProp + ":" + ("a" in rest)
  );
}
print("objLit:", testObjectLiteralsAndDestr());
// CHKOUT: objLit: 55:10:1:33:9:99:false

// 19. Non-constant / mixed-type switch reaching `default:`, plus UINT32_MAX
//     and UINT32_MAX - 1 switch cases (DenseMap sentinel regression).
function testSwitchRegressions() {
  function nonConstSwitch(x, dyn) {
    switch (x) {
      case dyn:
        return "dyn";
      case 1:
        return "one";
      default:
        return "def-nonconst";
    }
  }
  function mixedTypeSwitch(x) {
    switch (x) {
      case 1:
        return "num";
      case "a":
        return "str";
      default:
        return "def-mixed";
    }
  }
  function maxUintSwitch(x) {
    switch (x) {
      case 4294967286: return "86";
      case 4294967287: return "87";
      case 4294967288: return "88";
      case 4294967289: return "89";
      case 4294967290: return "90";
      case 4294967291: return "91";
      case 4294967292: return "92";
      case 4294967293: return "93";
      case 4294967294: return "94";
      case 4294967295: return "95";
      default: return "other";
    }
  }
  function sloppySwitchDiscrChain() {
    var f = 7;
    switch (f) {
      case 7:
        function f() {}
        return "hit:" + typeof f;
    }
    return "miss";
  }
  function sloppySwitchDiscrUIntTable() {
    var f = 7;
    switch (f) {
      case 0: return "0";
      case 1: return "1";
      case 2: return "2";
      case 3: return "3";
      case 4: return "4";
      case 5: return "5";
      case 6: return "6";
      case 7:
        function f() {}
        return "hit7:" + typeof f;
      case 8: return "8";
      case 9: return "9";
    }
    return "miss";
  }
  return (
    nonConstSwitch(99, 5) + ":" +
    nonConstSwitch(5, 5) + ":" +
    mixedTypeSwitch(true) + ":" +
    maxUintSwitch(4294967294) + ":" +
    maxUintSwitch(4294967295) + ":" +
    maxUintSwitch(0) + ":" +
    sloppySwitchDiscrChain() + ":" +
    sloppySwitchDiscrUIntTable()
  );
}
print("switchReg:", testSwitchRegressions());
// CHKOUT: switchReg: def-nonconst:dyn:def-mixed:94:95:other:hit:function:hit7:function

// 20. Named FunctionExpression in for-of LHS default and for update header
//     preserving per-iteration self-reference identity.
function testNamedFuncExprInLoopHeaders() {
  let forOfOut = [];
  for (let [x = function foo() { return foo; }] of [[], []]) {
    forOfOut.push(x);
  }
  let forUpOut = [];
  for (let i = 0; i < 2; forUpOut.push(function foo() { return [foo, i]; }), i++) {}
  let forVarOut = [];
  for (var j = 0; j < 2; forVarOut.push(function bar() { return bar; }), j++) {}

  let r0 = forUpOut[0]();
  let r1 = forUpOut[1]();
  return (
    (forOfOut[0]() === forOfOut[0]) + ":" +
    (forOfOut[1]() === forOfOut[1]) + ":" +
    (forOfOut[0] !== forOfOut[1]) + "|" +
    (r0[0] === forUpOut[0]) + ":" + r0[1] + ":" +
    (r1[0] === forUpOut[1]) + ":" + r1[1] + "|" +
    (forVarOut[0]() === forVarOut[0]) + ":" +
    (forVarOut[1]() === forVarOut[1]) + ":" +
    (forVarOut[0] !== forVarOut[1])
  );
}
print("loopHeaderFE:", testNamedFuncExprInLoopHeaders());
// CHKOUT: loopHeaderFE: true:true:true|true:1:true:2|true:true:true

// 21. Nested try/finally where inner finally overrides abrupt return or throws.
function testNestedFinallyOverride() {
  let log1 = [];
  function f1() {
    try {
      try {
        return 1;
      } finally {
        return 2;
      }
    } finally {
      log1.push("outer");
    }
  }
  let res1 = f1();

  let log2 = [];
  let caught2 = "none";
  try {
    try {
      try {
        return 1;
      } finally {
        throw "inner-fin-throw";
      }
    } finally {
      log2.push("outer");
    }
  } catch (e) {
    caught2 = e;
  }

  // Also check negative int32 vs -0.0 in constant array literal buffer.
  let nums = [-1, -2147483648, -0, 0];
  return (
    res1 + ":" + log1.join(",") + "|" +
    caught2 + ":" + log2.join(",") + "|" +
    nums[0] + ":" + nums[1] + ":" + Object.is(nums[2], -0) + ":" + Object.is(nums[3], 0)
  );
}
print("nestedFin:", testNestedFinallyOverride());
// CHKOUT: nestedFin: 2:outer|inner-fin-throw:outer|-1:-2147483648:true:true

// 22. Computed property ToPropertyKey runs before value evaluation (C3) and
//     static accessors do not coalesce across computed/spread barriers (C4).
function testObjectComputedAndAccessorBarriers() {
  let log = [];
  let key = {
    toString() {
      log.push("key");
      return "k";
    },
  };
  let oKey = { [key]: (log.push("value"), 1) };

  let oCompBarrier = {
    get x() { return 1; },
    ["x"]: 2,
    get x() { return 3; },
  };
  let oSpreadBarrier = {
    get x() { return 1; },
    ...{ x: 2 },
    get x() { return 3; },
  };
  let oDiffKeyBarrier = {
    get x() { return 1; },
    ["y"]: 2,
    set x(v) { this._x = v; },
  };
  oDiffKeyBarrier.x = 42;
  let oNoBarrier = {
    get x() { return this._x; },
    set x(v) { this._x = v; },
  };
  oNoBarrier.x = 99;

  return (
    log.join(",") + ":" + oKey.k + "|" +
    oCompBarrier.x + ":" + oSpreadBarrier.x + "|" +
    oDiffKeyBarrier.x + ":" + oDiffKeyBarrier._x + ":" + oDiffKeyBarrier.y + "|" +
    oNoBarrier.x
  );
}
print("objBarriers:", testObjectComputedAndAccessorBarriers());
// CHKOUT: objBarriers: key,value:1|3:3|1:42:2|99

// 23. Untagged template literal coerces each substitution with ToString
//     (PreferredType::STRING) before evaluating the next substitution (C5).
function testTemplateCoercionOrder() {
  let log = [];
  let value = {
    toString() {
      log.push("coerce");
      return "a";
    },
  };
  let s1 = `${value}${(log.push("next"), "b")}`;
  let s2 = `${{ valueOf() { return 1; }, toString() { return "a"; } }}${2}`;
  return log.join(",") + ":" + s1 + "|" + s2;
}
print("templateOrder:", testTemplateCoercionOrder());
// CHKOUT: templateOrder: coerce,next:ab|a2

// 24. `while` and `do-while` `_test` per-iteration environments for captured
//     named FunctionExpression `self` scopes and `super` homeObject slots (C6).
function testWhileDoWhileTestEnvs() {
  let wOut = [];
  let n = 0;
  while ((wOut.push(function self() { return self; }), ++n < 2)) {}

  let dOut = [];
  let m = 0;
  do {
  } while ((dOut.push(function self() { return self; }), ++m < 2));

  let wObjs = [];
  let k = 0;
  while ((wObjs.push({ __proto__: { v: k }, m() { return super.v; } }), ++k < 2)) {}

  let dObjs = [];
  let j = 0;
  do {
  } while ((dObjs.push({ __proto__: { v: j }, m() { return super.v; } }), ++j < 2));

  return (
    (wOut[0]() === wOut[0] && wOut[1]() === wOut[1] && wOut[0] !== wOut[1]) + ":" +
    (dOut[0]() === dOut[0] && dOut[1]() === dOut[1] && dOut[0] !== dOut[1]) + "|" +
    wObjs[0].m() + ":" + wObjs[1].m() + "|" +
    dObjs[0].m() + ":" + dObjs[1].m()
  );
}
print("whileTestEnv:", testWhileDoWhileTestEnvs());
// CHKOUT: whileTestEnv: true:true|0:1|0:1

// 25. Object destructuring performs RequireObjectCoercible before evaluating
//     any property key or assignment target (C7).
function testObjDestrRequireObjectCoercible() {
  let out = {};
  let seen1 = 0;
  let err1 = "none";
  try {
    ({ x: out[(seen1++, "x")] } = null);
  } catch (e) {
    err1 = e.name;
  }

  let seen2 = 0;
  let err2 = "none";
  let y = 0;
  try {
    ({ [(seen2++, "x")]: y } = undefined);
  } catch (e) {
    err2 = e.name;
  }

  return err1 + ":" + seen1 + "|" + err2 + ":" + seen2;
}
print("objDestrNull:", testObjDestrRequireObjectCoercible());
// CHKOUT: objDestrNull: TypeError:0|TypeError:0

// 26. Named FunctionExpression in a `for (let ...)` header with a capturing
//     body (ForBodyEnv): its outer name scope has a loop-owned parent scope and
//     must not alias outer parameters/locals in step 6 of assignFixedRegisters.
function testForBodyEnvHeaderNamedFn(a, b) {
  let seen = [];
  for (
    let i = 0, f = function g() { return 1; }, h = function k() { return 2; };
    (seen.push((function t() { return 10; })()), i < 2);
    seen.push((function u() { return 20; })()), i++
  ) {
    let cap = i;
    seen.push((function () { return cap; })() + f() + h());
  }
  return a + ":" + b + ":" + seen.join(",");
}
print("forHeaderNamedFn:", testForBodyEnvHeaderNamedFn(42, 99));
// CHKOUT: forHeaderNamedFn: 42:99:10,3,20,10,4,20,10
