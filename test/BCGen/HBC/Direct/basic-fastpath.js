/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc -O0 -Xes6-block-scoping -Xenable-tdz -test262 -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -g1 -Xes6-block-scoping -Xenable-tdz -test262 %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -g1 -test262 %s | %FileCheck --check-prefix=CHKES5 %s

// 1. Global var declaration.
var g;
print("global-g:", "g" in globalThis, g);
// CHKOUT: global-g: true undefined

// 2. Leaf function: zero Create*Environment / LoadFromEnvironment!
function leafAdd(a, b) {
  var c = a + b;
  return c * 2;
}
print("leafAdd:", leafAdd(3, 4));
// CHKOUT: leafAdd: 14

// CHKBC: Function<global>(
// CHKBC: DeclareGlobalVar  "g"
// CHKBC: Function<leafAdd>(3 params,
// CHKBC-NOT: Create{{.*}}Environment
// CHKBC-NOT: LoadFromEnvironment
// CHKBC: LoadParam
// CHKBC: LoadParam
// CHKBC: Add
// CHKBC: Mul
// CHKBC: Ret

// 3. Intermediate non-materializing function A -> B -> C passes
//    GetParentEnvironment 0.
function outerA(x) {
  function midB() {
    function innerC() {
      return x;
    }
    return innerC;
  }
  return midB;
}
print("chain-ABC:", outerA(42)()());
// CHKOUT: chain-ABC: 42

// CHKBC: Function<outerA>(2 params,
// CHKBC: Create{{.*}}Environment
// CHKBC: CreateClosure

// 4. Mutable-local alias safety: x = x + (x = 1) and f(x, x = 2).
function aliasBinop() {
  var x = 10;
  x = x + (x = 1);
  return x;
}
print("aliasBinop:", aliasBinop());
// CHKOUT: aliasBinop: 11

function pairSum(a, b) {
  return a * 100 + b;
}
function aliasCall() {
  var x = 7;
  var r = pairSum(x, x = 2);
  return r * 10 + x;
}
print("aliasCall:", aliasCall());
// CHKOUT: aliasCall: 7022

// 5. Signed zero (-0.0 vs +0.0).
function testSignedZero() {
  var negZero = -0.0;
  var posZero = 0.0;
  return (1 / negZero === -Infinity) + ":" + (1 / posZero === Infinity);
}
print("signedZero:", testSignedZero());
// CHKOUT: signedZero: true:true

// 6. Direct eval identity check (strict real eval, sloppy real eval, and
//    shadowed/replaced eval).
function strictDirectEval() {
  "use strict";
  var isStrict = eval("(function() { return this; })() === undefined");
  var val = eval("40 + 2");
  return val + ":" + isStrict;
}
print("strictDirectEval:", strictDirectEval());
// CHKOUT: strictDirectEval: 42:true

function sloppyDirectEval() {
  var isSloppy = eval("(function() { return this; })() === globalThis");
  return isSloppy;
}
print("sloppyDirectEval:", sloppyDirectEval());
// CHKOUT: sloppyDirectEval: true

function shadowedEval(eval) {
  return eval(10, 5);
}
print("shadowedEval:", shadowedEval((a, b) => a * 3 + b));
// CHKOUT: shadowedEval: 35

// CHKBC: Function<strictDirectEval>(1 params,
// CHKBC: GetBuiltinClosure {{r[0-9]+}}, "globalThis.eval"
// CHKBC: JStrictNotEqualLong
// CHKBC: DirectEval {{r[0-9]+}}, {{r[0-9]+}}, 1

// 7. Optional chaining (?.).
function testOptionalChaining() {
  var o = Object();
  o.nested = Object();
  o.nested.val = 123;
  o.nested.getVal = function(add) {
    return this.val + add;
  };
  var n = null;
  var u = undefined;
  return (
    n?.a + ":" +
    u?.() + ":" +
    o?.nested?.val + ":" +
    o?.nested?.getVal?.(7) + ":" +
    o?.missing?.getVal?.(7) + ":" +
    (delete n?.a)
  );
}
print("optChain:", testOptionalChaining());
// CHKOUT: optChain: undefined:undefined:123:130:undefined:true

// 8. Logical, conditional, sequence, unary, binary, update, compound &
//    logical assignment.
function testOps() {
  var a = 5;
  a += 3;
  a *= 2;
  a **= 2;
  var b = 0;
  b ||= 10;
  b &&= 20;
  var c = null;
  c ??= 30;
  c ??= 99;
  var d = 1;
  var post = d++;
  var pre = ++d;
  var bits = ((0xf0 & 0x3c) | 0x03) ^ 0x01;
  var shifts = (1 << 4) + (32 >> 2) + (-1 >>> 28);
  var cmp = (2 < 3) && (3 <= 3) && (4 > 3) && (4 >= 4) && (1 == "1") && (1 !== "1");
  var cond = cmp ? (1, 2, 3) : 99;
  var u = (-a) + (+("4")) + (~0) + (!false ? 1 : 0) + (void 0 === undefined ? 1 : 0);
  var o = Object();
  o.k = 1;
  var hasBefore = "k" in o;
  var delRes = delete o.k;
  var hasAfter = "k" in o;
  var inst = o instanceof Object;
  return (
    a + ":" + b + ":" + c + ":" + post + ":" + pre + ":" +
    bits + ":" + shifts + ":" + cond + ":" + u + ":" +
    hasBefore + ":" + delRes + ":" + hasAfter + ":" + inst + ":" +
    typeof undeclared_xyz_123
  );
}
print("ops:", testOps());
// CHKOUT: ops: 256:20:30:1:3:50:39:3:-251:true:true:false:true:undefined

// 9. Call1..4, 6-arg Call, and nested 6-arg call f(1,2,3,4,g(10,20,30,40,50),6).
function sum0() { return 1; }
function sum1(a) { return a; }
function sum2(a, b) { return a + b; }
function sum3(a, b, c) { return a + b + c; }
function sum5(a, b, c, d, e) { return a + b + c + d + e; }
function sum6(a, b, c, d, e, f) { return a + b + c + d + e + f; }
function testCalls() {
  var r1 = sum0();
  var r2 = sum1(2);
  var r3 = sum2(3, 4);
  var r4 = sum3(5, 6, 7);
  var r6 = sum6(1, 2, 3, 4, sum5(10, 20, 30, 40, 50), 6);
  return r1 + ":" + r2 + ":" + r3 + ":" + r4 + ":" + r6;
}
print("calls:", testCalls());
// CHKOUT: calls: 1:2:7:18:166

// 10. Arrow capturing `this` and `arguments`, plus named FunctionExpression.
function testArrowAndNamedFE() {
  var obj = Object();
  obj.base = 100;
  obj.run = function(x, y) {
    var arrow = () => this.base + arguments.length + arguments[0] + x + y;
    return arrow();
  };
  var selfName = function fact(n) {
    fact = 999; // sloppy no-op on FunctionExprName
    return n <= 1 ? 1 : n * fact(n - 1);
  };
  return obj.run(10, 20) + ":" + selfName(5);
}
print("arrowAndFE:", testArrowAndNamedFE());
// CHKOUT: arrowAndFE: 142:120

// 11. "show source" (including non-ASCII surrogate UTF-8) and "hide source".
function showSrc() {
  "show source";
  return "😀";
}
function hideSrc() {
  "hide source";
  return 1;
}
print("showSrc:", showSrc.toString().indexOf('"show source"') >= 0, showSrc());
// CHKOUT: showSrc: true 😀
print("hideSrc:", hideSrc.toString());
// CHKOUT: hideSrc: function hideSrc() { [native code] }

// 12. Local-destination aliasing in member assignment, compound assignment,
//     and prefix update.
function testMemberAssignAlias() {
  var a = Object();
  var x = 0;
  x = (a[x] = 42);
  var r1 = a[0] + ":" + x + ":" + (42 in a);

  var o = Object();
  o.p = 1;
  var y = o;
  y = (y.p = 42);
  var r2 = o.p + ":" + y;

  var o2 = Object();
  o2.p = 2;
  var z = o2;
  var z = (z.p = 42);
  var r3 = o2.p + ":" + z;

  var o3 = Object();
  o3.p = 10;
  var w = o3;
  w = (w.p += 1);
  var r4 = o3.p + ":" + w;

  var a2 = Object();
  a2[0] = 5;
  var idx = 0;
  idx = (a2[idx] += 10);
  var r5 = a2[0] + ":" + idx + ":" + (15 in a2);

  var o4 = Object();
  o4.p = 7;
  var u = o4;
  u = ++u.p;
  var r6 = o4.p + ":" + u;

  var a3 = Object();
  a3[1] = 20;
  var k = 1;
  k = ++a3[k];
  var r7 = a3[1] + ":" + k + ":" + (21 in a3);

  return r1 + "|" + r2 + "|" + r3 + "|" + r4 + "|" + r5 + "|" + r6 + "|" + r7;
}
print("memberAssignAlias:", testMemberAssignAlias());
// CHKOUT: memberAssignAlias: 42:42:false|42:42|42:42|11:11|15:15:false|8:8|21:21:false

// 13. Parenthesized optional member call `(o?.m)()` and `(o?.m)(o = other)`
//     preserving receiver `this === origO`.
function testOptMemberCallThis() {
  var origO = Object();
  origO.tag = "orig";
  origO.m = function(arg) {
    "use strict";
    return (this === origO) + ":" + (this && this.tag) + ":" + (arg === other);
  };
  var other = Object();
  other.tag = "other";
  var o = origO;
  var r1 = (o?.m)();
  var r2 = (o?.m)(o = other);
  return r1 + "|" + r2 + "|" + (o === other);
}
print("optMemberCallThis:", testOptMemberCallThis());
// CHKOUT: optMemberCallThis: true:orig:false|true:orig:true|true

// CHKBC: Function<testOptMemberCallThis>(1 params,
// CHKBC: JEqualLong
// CHKBC: GetByIdShort {{r[0-9]+}}, {{r[0-9]+}}, {{[0-9]+}}, "m"
// CHKBC: Mov
// CHKBC: LoadConstUndefined
// CHKBC: LoadConstUndefined
// CHKBC: Call1

// 14. Void-context LocalReg update emits in-place Inc/Dec with no ToNumeric/Mov.
function testVoidInc(n) {
  var i = 0;
  while (i < n) {
    i++;
  }
  return i;
}
print("voidInc:", testVoidInc(5));
// CHKOUT: voidInc: 5

// CHKBC: Function<testVoidInc>(2 params,
// CHKBC-NOT: ToNumeric
// CHKBC-NOT: Mov
// CHKBC: Inc [[I:r[0-9]+]], [[I]]
// CHKBC-NOT: Mov
// CHKBC: Ret [[I]]

// 15. Direct LocalReg update edge cases: self-assignment, throwing valueOf(),
//     BigInt, const, MaybeInit TDZ, and sloppy FunctionExprName.
function testLocalUpdateEdges() {
  var i = 5;
  i = i++;
  var r1 = i;
  i = ++i;
  var r2 = i;
  var j = i++;
  var r3 = j + ":" + i;

  var origX = {
    valueOf: function() {
      throw "boom";
    },
  };
  var x = origX;
  var y = 123;
  var e1 = "none";
  try {
    x++;
  } catch (e) {
    e1 = e;
  }
  var e2 = "none";
  try {
    y = x++;
  } catch (e) {
    e2 = e;
  }
  var e3 = "none";
  try {
    y = ++x;
  } catch (e) {
    e3 = e;
  }
  var rThrow = e1 + ":" + e2 + ":" + e3 + ":" + (x === origX) + ":" + y;

  var bi = 10n;
  bi++;
  var biOld = bi++;
  var biPre = ++bi;
  bi = bi++;
  var rBig = biOld + ":" + biPre + ":" + bi;

  const c = 7;
  var cErr1 = "none";
  try {
    c++;
  } catch (e) {
    cErr1 = e.name;
  }
  var cErr2 = "none";
  try {
    ++c;
  } catch (e) {
    cErr2 = e.name;
  }
  var rConst = cErr1 + ":" + cErr2 + ":" + c;

  function tdzSwitch(k) {
    switch (k) {
      case 0:
        let z = 10;
      case 1:
        z++;
        return z;
      case 2:
        return z++;
    }
  }
  var tdz0 = tdzSwitch(0);
  var tdz1 = "none";
  try {
    tdzSwitch(1);
  } catch (e) {
    tdz1 = e.name;
  }
  var tdz2 = "none";
  try {
    tdzSwitch(2);
  } catch (e) {
    tdz2 = e.name;
  }
  var rTdz = tdz0 + ":" + tdz1 + ":" + tdz2;

  var sloppyFE = function self(n) {
    var old = self++;
    var pre = ++self;
    self++;
    return (
      (typeof self) + ":" + isNaN(old) + ":" + isNaN(pre) + ":" +
      (n > 0 ? self(n - 1) : "end")
    );
  };
  var rFE = sloppyFE(1);

  return (
    r1 + "|" + r2 + "|" + r3 + "|" + rThrow + "|" +
    rBig + "|" + rConst + "|" + rTdz + "|" + rFE
  );
}
print("localUpdateEdges:", testLocalUpdateEdges());
// CHKOUT: localUpdateEdges: 5|6|6:7|boom:boom:boom:true:123|11:13:13|TypeError:TypeError:7|11:ReferenceError:ReferenceError|function:true:true:function:true:true:end

// 16. Throwing `arguments.length` getter attributes the caller frame to the
//     exact `arguments.length` line under `-g1` (DebugInfoSetting::THROWING) (C8).
function testArgsLengthStackTrace() {
  Object.defineProperty(arguments, "length", {
    get() {
      throw new Error("args-len-boom");
    },
  });
  var markerLine = +new Error().stack.match(/testArgsLengthStackTrace.*:(\d+):\d+/)[1];
  try {
    return arguments.length;
  } catch (e) {
    var throwLine = +e.stack.match(/testArgsLengthStackTrace.*:(\d+):\d+/)[1];
    return (throwLine - markerLine) + ":" + e.message;
  }
}
print("argsLenStack:", testArgsLengthStackTrace());
// CHKOUT: argsLenStack: 2:args-len-boom

// 17. Computed member assignment/update defers ToPropertyKey to GetByVal /
//     PutByVal (matching modern ES, Hermes IR, and Node) without mutating the
//     key local, while handling primitives (Symbol, null, BigInt, integers).
function testComputedKeyCoerceOnce() {
  var n1 = 0;
  var key1 = {
    toString() {
      n1++;
      return n1 === 1 ? "a" : "b";
    },
  };
  var o1 = { a: 1, b: 2 };
  o1[key1] += 10;
  var r1 = n1 + ":" + o1.a + ":" + o1.b + ":" + (typeof key1);

  var n2 = 0;
  var key2 = {
    toString() {
      n2++;
      return n2 === 1 ? "a" : "b";
    },
  };
  var o2 = { a: 1, b: 2 };
  var pre2 = ++o2[key2];
  var r2 = n2 + ":" + pre2 + ":" + o2.a + ":" + o2.b + ":" + (typeof key2);

  var log = [];
  var key3 = {
    toString() {
      log.push("key");
      return "a";
    },
  };
  var o3 = {};
  o3[key3] = (log.push("rhs"), 99);
  var r3 = log.join(",") + ":" + o3.a + ":" + (typeof key3);

  var nFn = 0;
  var fnKey = function() {};
  fnKey.toString = function() {
    nFn++;
    return nFn === 1 ? "f" : "g";
  };
  var oFn = { f: 3, g: 4 };
  oFn[fnKey] += 5;
  var rFn = nFn + ":" + oFn.f + ":" + oFn.g + ":" + (typeof fnKey);

  var sym = Symbol("s");
  var oPrim = { null: 10, "7": 20 };
  oPrim[sym] = 1;
  oPrim[sym] += 2;
  var kNull = null;
  oPrim[kNull] += 5;
  var kBig = 7n;
  oPrim[kBig] += 3;
  var arr = [100, 200];
  var idx = 1;
  arr[0] += 1;
  arr[idx] += 2;
  var rPrim =
    oPrim[sym] + ":" + oPrim["null"] + ":" + oPrim["7"] + ":" +
    arr[0] + ":" + arr[1] + ":" + (kNull === null) + ":" + (kBig === 7n);

  return r1 + "|" + r2 + "|" + r3 + "|" + rFn + "|" + rPrim;
}
print("computedKeyCoerce:", testComputedKeyCoerceOnce());
// CHKOUT: computedKeyCoerce: 2:1:11:object|2:2:1:2:object|rhs,key:99:object|2:3:8:function|3:15:23:101:202:true:true
// CHKES5: computedKeyCoerce: 2:1:11:object|2:2:1:2:object|rhs,key:99:object|2:3:8:function|3:15:23:101:202:true:true

// 18. ES5 named FunctionExpression self-reference identity inside loops must
//     allocate a fresh per-iteration Environment even without
//     -Xes6-block-scoping (C6).
function testES5NamedFELoops() {
  var outWhile = [];
  var nw = 0;
  while ((outWhile.push(function self() { return self; }), ++nw < 2)) {}
  var rWhile =
    (outWhile[0]() === outWhile[0]) + "," + (outWhile[1]() === outWhile[1]);

  var outDo = [];
  var nd = 0;
  do {} while ((outDo.push(function self() { return self; }), ++nd < 2));
  var rDo = (outDo[0]() === outDo[0]) + "," + (outDo[1]() === outDo[1]);

  var outFor = [];
  for (var i = 0; i < 2; i++) {
    outFor.push(function self() { return self; });
  }
  var rFor = (outFor[0]() === outFor[0]) + "," + (outFor[1]() === outFor[1]);

  var outForTest = [];
  for (
    var j = 0;
    (outForTest.push(function self() { return self; }), j < 1);
    j++
  ) {}
  var rForTest =
    (outForTest[0]() === outForTest[0]) + "," +
    (outForTest[1]() === outForTest[1]);

  var outForIn = [];
  for (var k in { a: 1, b: 2 }) {
    outForIn.push(function self() { return self; });
  }
  var rForIn =
    (outForIn[0]() === outForIn[0]) + "," + (outForIn[1]() === outForIn[1]);

  var outForOf = [];
  for (var v of [1, 2]) {
    outForOf.push(function self() { return self; });
  }
  var rForOf =
    (outForOf[0]() === outForOf[0]) + "," + (outForOf[1]() === outForOf[1]);

  return rWhile + "|" + rDo + "|" + rFor + "|" + rForTest + "|" + rForIn + "|" + rForOf;
}
print("es5NamedFELoops:", testES5NamedFELoops());
// CHKOUT: es5NamedFELoops: true,true|true,true|true,true|true,true|true,true|true,true
// CHKES5: es5NamedFELoops: true,true|true,true|true,true|true,true|true,true|true,true

// No unreachable trailing implicit Ret or unused LoadConstUndefined when all
// paths terminate in non-debug mode.
function alwaysReturns(x) {
  if (x)
    return 1;
  else
    return 2;
}
print("alwaysReturns:", alwaysReturns(true), alwaysReturns(false));
// CHKOUT: alwaysReturns: 1 2
// CHKES5: alwaysReturns: 1 2
// CHKBC-LABEL: Function<alwaysReturns>(2 params,
// CHKBC-NOT: LoadConstUndefined
// CHKBC: LoadParam
// CHKBC: JmpFalseLong
// CHKBC: LoadConstUInt8
// CHKBC: Ret
// CHKBC-NOT: JmpLong
// CHKBC: LoadConstUInt8
// CHKBC: Ret
// CHKBC-NOT: LoadConstUndefined
// CHKBC-NOT: Ret
// CHKBC-LABEL: NCFunction<

// CHKBC: Function<midB>(1 params,
// CHKBC-NOT: Create{{.*}}Environment
// CHKBC: GetParentEnvironment {{r[0-9]+}}, 0
// CHKBC: CreateClosure
// CHKBC: Function<innerC>(1 params,
// CHKBC-NOT: Create{{.*}}Environment
// CHKBC: GetParentEnvironment {{r[0-9]+}}, 0
// CHKBC: LoadFromEnvironment
