/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc -O0 -eager -fstatic-builtins -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -fno-static-builtins -dump-bytecode %s | %FileCheck --check-prefix=NOSB %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -Xg3 -dump-bytecode %s | %FileCheck --check-prefix=CHKG3 %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -fstatic-builtins %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -fno-static-builtins %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Xdirect-hbc -O0 -eager -Xg3 -fstatic-builtins %s | %FileCheck --check-prefix=CHKOUT %s

// NOSB-NOT: {{[[:space:]]}}Imul{{[[:space:]]}}
// CHKG3-NOT: JmpBuiltinIsNotLong

// ============================================================================
// 1. fn.call(...) fast path & slow path
// ============================================================================

function strictThis() {
  "use strict";
  return this;
}
function sloppyThis() {
  return this === globalThis;
}
function sumWithThis(a, b, c, d, e) {
  return (
    this.base +
    (a || 0) +
    (b || 0) * 10 +
    (c || 0) * 100 +
    (d || 0) * 1000 +
    (e || 0) * 10000
  );
}

function testCallFast(fn, recv, a, b, c, d, e) {
  return [
    strictThis.call(),
    sloppyThis.call(),
    fn.call(recv),
    fn.call(recv, a),
    fn.call(recv, a, b),
    fn.call(recv, a, b, c),
    fn.call(recv, a, b, c, d),
    fn.call(recv, a, b, c, d, e),
  ].join(",");
}
print("callFast:", testCallFast(sumWithThis, { base: 7 }, 1, 2, 3, 4, 5));
// CHKOUT: callFast: ,true,7,8,28,328,4328,54328

// CHKBC: Function<testCallFast>(
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: Call1
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: Call2
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: Call3
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: Call4

// > 255 arguments on fn.call (CallWithNewTargetLong on both fast & slow paths).
function countAndSum() {
  var total = this.offset;
  for (var i = 0; i < arguments.length; ++i) {
    total += arguments[i];
  }
  return arguments.length + ":" + total;
}
function testCallManyArgs(fn) {
  return fn.call(
    { offset: 1000 },
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
  );
}
print("callManyFast:", testCallManyArgs(countAndSum));
// CHKOUT: callManyFast: 260:1260

var customManyObj = {
  call: function (recv) {
    return "custom:" + recv.offset + ":" + (arguments.length - 1);
  },
};
print("callManySlow:", testCallManyArgs(customManyObj));
// CHKOUT: callManySlow: custom:1000:260

// Argument mutation aliasing on fn.call.
function testCallAlias() {
  var f = function (a, b) {
    return "f:" + this.tag + ":" + a.tag + ":" + b;
  };
  var h = function () {
    return "wrong";
  };
  h.tag = "H";
  var x = { tag: "X1" };
  var res = f.call(x, (f = h), (x = 2));
  return res + "|after:" + (f === h) + ":" + x;
}
print("callAlias:", testCallAlias());
// CHKOUT: callAlias: f:X1:H:2|after:true:2

// Overridden obj.call (slow path).
function testCallOverride() {
  var obj = {
    val: 42,
    call: function (a, b) {
      return this.val + ":" + a + ":" + b;
    },
  };
  return obj.call("hello", 99);
}
print("callOverride:", testCallOverride());
// CHKOUT: callOverride: 42:hello:99

// Non-callable receiver with Function.prototype.call throws TypeError.
function testCallNonCallable() {
  try {
    ({ call: Function.prototype.call }).call(1);
    return "no-throw";
  } catch (e) {
    return e.name;
  }
}
print("callNonCallable:", testCallNonCallable());
// CHKOUT: callNonCallable: TypeError

// Monkey-patched Function.prototype.call (slow path).
function testCallMonkeyPatch() {
  var orig = Function.prototype.call;
  function target(x) {
    return x;
  }
  try {
    Function.prototype.call = function (recv, x) {
      return "patched:" + (this === target) + ":" + recv + ":" + x;
    };
    return target.call("R", 123);
  } finally {
    Function.prototype.call = orig;
  }
}
print("callMonkeyPatch:", testCallMonkeyPatch());
// CHKOUT: callMonkeyPatch: patched:true:R:123

// ============================================================================
// 2. fn.apply(thisVal, arguments) fast path & slow path
// ============================================================================

function collectArgs() {
  var out = [this && this.tag ? this.tag : String(this)];
  for (var i = 0; i < arguments.length; ++i) {
    out.push(arguments[i]);
  }
  return out.join(":");
}

function forwardApply() {
  return collectArgs.apply(this, arguments);
}
print("apply0:", forwardApply.call({ tag: "T" }));
print("apply1:", forwardApply.call({ tag: "T" }, 10));
print("apply3:", forwardApply.call({ tag: "T" }, 1, 2, 3));
print("apply6:", forwardApply.call({ tag: "T" }, 1, 2, 3, 4, 5, 6));
// CHKOUT: apply0: T
// CHKOUT: apply1: T:10
// CHKOUT: apply3: T:1:2:3
// CHKOUT: apply6: T:1:2:3:4:5:6

// CHKBC: Function<forwardApply>(
// CHKBC: JStrictNotEqualLong
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: CallBuiltin {{r[0-9]+}}, "HermesBuiltin.applyArguments", 3
// CHKBC: JmpLong
// CHKBC: ReifyArguments

// Raytrace Class.create pattern.
var Class = {
  create: function () {
    return function () {
      this.initialize.apply(this, arguments);
    };
  },
};
var Point = Class.create();
Point.prototype = {
  initialize: function (x, y, z) {
    this.sum = x + y * 10 + z * 100;
  },
};
print("raytraceClass:", new Point(3, 4, 5).sum);
// CHKOUT: raytraceClass: 543

// Overridden obj.apply (slow path receives real arguments).
function testApplyOverride() {
  var obj = {
    tag: "OBJ",
    apply: function (recv, args) {
      return (
        this.tag +
        ":" +
        recv +
        ":" +
        args.length +
        ":" +
        args[0] +
        ":" +
        args[1]
      );
    },
  };
  return obj.apply("RECV", arguments);
}
print("applyOverride:", testApplyOverride("a", "b"));
// CHKOUT: applyOverride: OBJ:RECV:2:a:b

// Monkey-patched Function.prototype.apply (slow path).
function testApplyMonkeyPatch() {
  var orig = Function.prototype.apply;
  function target() {
    return "fast";
  }
  try {
    Function.prototype.apply = function (recv, args) {
      return "patched:" + (this === target) + ":" + recv + ":" + args[0];
    };
    return target.apply("R", arguments);
  } finally {
    Function.prototype.apply = orig;
  }
}
print("applyMonkeyPatch:", testApplyMonkeyPatch(777));
// CHKOUT: applyMonkeyPatch: patched:true:R:777

// Loop slow-then-fast mutation: iteration 0 hits custom obj.apply which
// reifies and mutates arguments[0] = 99; iteration 1 calls a real function
// whose .apply IS Function.prototype.apply, so JStrictNotEqualLong MUST bail
// out to slow path so iteration 1 observes 99 (NOT original stack arg 1)!
function testApplyLoopSlowThenFast() {
  var custom = {
    apply: function (recv, args) {
      var prev = args[0];
      args[0] = 99;
      return "slow:" + prev;
    },
  };
  function real(x, y) {
    return "real:" + x + ":" + y;
  }
  var targets = [custom, real];
  var results = [];
  for (var i = 0; i < targets.length; ++i) {
    results.push(targets[i].apply(null, arguments));
  }
  return results.join("|");
}
print("applyLoopSlowThenFast:", testApplyLoopSlowThenFast(1, 2));
// CHKOUT: applyLoopSlowThenFast: slow:1|real:99:2

// Conditional prior arguments mutation.
function testApplyCondMutate(flag) {
  if (flag) {
    arguments[1] = 77;
  }
  return collectArgs.apply({ tag: "C" }, arguments);
}
print("applyCondFalse:", testApplyCondMutate(false, 11));
print("applyCondTrue:", testApplyCondMutate(true, 11));
// CHKOUT: applyCondFalse: C:false:11
// CHKOUT: applyCondTrue: C:true:77

// Prior read-only arguments.length does not reify arguments; fast path still runs.
function testApplyAfterLength() {
  var n = arguments.length;
  return n + "|" + collectArgs.apply({ tag: "L" }, arguments);
}
print("applyAfterLength:", testApplyAfterLength("x", "y"));
// CHKOUT: applyAfterLength: 2|L:x:y

// Arrow function forwards enclosing function's arguments, NOT its own.
function testApplyInArrow() {
  var arrow = (a, b) => collectArgs.apply({ tag: "A" }, arguments);
  return arrow("ignored1", "ignored2");
}
print("applyInArrow:", testApplyInArrow("outer1", "outer2"));
// CHKOUT: applyInArrow: A:outer1:outer2

// Shadowed parameter `arguments` and `var arguments`.
function testApplyShadowParam(arguments) {
  return collectArgs.apply({ tag: "SP" }, arguments);
}
print("applyShadowParam:", testApplyShadowParam([10, 20]));
// CHKOUT: applyShadowParam: SP:10:20

function testApplyShadowVar() {
  var arguments = [30, 40];
  return collectArgs.apply({ tag: "SV" }, arguments);
}
print("applyShadowVar:", testApplyShadowVar(1, 2));
// CHKOUT: applyShadowVar: SV:30:40

// Non-callable receiver with Function.prototype.apply throws TypeError.
function testApplyNonCallable() {
  try {
    ({ apply: Function.prototype.apply }).apply(this, arguments);
    return "no-throw";
  } catch (e) {
    return e.name;
  }
}
print("applyNonCallable:", testApplyNonCallable(1));
// CHKOUT: applyNonCallable: TypeError

// ============================================================================
// 3. Math.imul(...) under staticBuiltins & "use static builtin"
// ============================================================================

function testImulDirective(a, b) {
  "use static builtin";
  return Math.imul(a, b);
}
print("imulDirective:", testImulDirective(6, 7));
// CHKOUT: imulDirective: 42

// CHKBC: Function<testImulDirective>(
// CHKBC-NOT: GetGlobalObject
// CHKBC: Imul
// CHKBC: Ret

function testImulZeroArgs() {
  return Math.imul();
}
print("imulZero:", testImulZeroArgs());
// CHKOUT: imulZero: 0

// CHKBC: Function<testImulZeroArgs>(
// CHKBC-NOT: GetGlobalObject
// CHKBC-NOT: {{[[:space:]]}}Imul{{[[:space:]]}}
// CHKBC: LoadConstZero
// CHKBC: Ret

function testImulOneArg() {
  var ok = Math.imul(5);
  var bigErr = "none";
  try {
    Math.imul(1n);
  } catch (e) {
    bigErr = e.name;
  }
  var valErr = "none";
  try {
    Math.imul({
      valueOf: function () {
        throw "boom";
      },
    });
  } catch (e) {
    valErr = e;
  }
  return ok + ":" + bigErr + ":" + valErr;
}
print("imulOneArg:", testImulOneArg());
// CHKOUT: imulOneArg: 0:TypeError:boom

function testImulTwoArgs() {
  var negZeroRes = Math.imul(-0, 5);
  return [
    Math.imul(0xffffffff, 5),
    Math.imul(0x7fffffff, 2),
    negZeroRes,
    1 / negZeroRes === Infinity,
    Math.imul(NaN, 5),
    Math.imul(Infinity, 5),
    Math.imul("5", "6"),
  ].join(",");
}
print("imulTwoArgs:", testImulTwoArgs());
// CHKOUT: imulTwoArgs: -5,-2,0,true,0,0,30

// > 2 args with side effects & local mutation protection.
function testImulExtraArgsMutation() {
  var x = 2;
  var r1 = Math.imul(x, 3, (x = 10));
  var y = 4;
  var r2 = Math.imul(5, y, (y = 20));
  return r1 + ":" + x + "|" + r2 + ":" + y;
}
print("imulExtraArgs:", testImulExtraArgsMutation());
// CHKOUT: imulExtraArgs: 6:10|20:20

// Spread arguments fall back to normal call.
function testImulSpread() {
  return Math.imul(...[3, 4]);
}
print("imulSpread:", testImulSpread());
// CHKOUT: imulSpread: 12

// Shadowed Math (block `let` and parameter).
function testImulShadowed() {
  var r1;
  {
    let Math = {
      imul: function () {
        return 99;
      },
    };
    r1 = Math.imul(2, 3);
  }
  function withParam(Math) {
    return Math.imul(2, 3);
  }
  var r2 = withParam({
    imul: function () {
      return 88;
    },
  });
  return r1 + ":" + r2;
}
print("imulShadowed:", testImulShadowed());
// CHKOUT: imulShadowed: 99:88

// ============================================================================
// 4. Wide-mode (> 256 registers) for Math.imul, fn.call, and fn.apply
// ============================================================================

function wideCallApplyImul() {
  var v0 = 0, v1 = 1, v2 = 2, v3 = 3, v4 = 4, v5 = 5, v6 = 6, v7 = 7, v8 = 8, v9 = 9;
  var v10 = 10, v11 = 11, v12 = 12, v13 = 13, v14 = 14, v15 = 15, v16 = 16, v17 = 17, v18 = 18, v19 = 19;
  var v20 = 20, v21 = 21, v22 = 22, v23 = 23, v24 = 24, v25 = 25, v26 = 26, v27 = 27, v28 = 28, v29 = 29;
  var v30 = 30, v31 = 31, v32 = 32, v33 = 33, v34 = 34, v35 = 35, v36 = 36, v37 = 37, v38 = 38, v39 = 39;
  var v40 = 40, v41 = 41, v42 = 42, v43 = 43, v44 = 44, v45 = 45, v46 = 46, v47 = 47, v48 = 48, v49 = 49;
  var v50 = 50, v51 = 51, v52 = 52, v53 = 53, v54 = 54, v55 = 55, v56 = 56, v57 = 57, v58 = 58, v59 = 59;
  var v60 = 60, v61 = 61, v62 = 62, v63 = 63, v64 = 64, v65 = 65, v66 = 66, v67 = 67, v68 = 68, v69 = 69;
  var v70 = 70, v71 = 71, v72 = 72, v73 = 73, v74 = 74, v75 = 75, v76 = 76, v77 = 77, v78 = 78, v79 = 79;
  var v80 = 80, v81 = 81, v82 = 82, v83 = 83, v84 = 84, v85 = 85, v86 = 86, v87 = 87, v88 = 88, v89 = 89;
  var v90 = 90, v91 = 91, v92 = 92, v93 = 93, v94 = 94, v95 = 95, v96 = 96, v97 = 97, v98 = 98, v99 = 99;
  var v100 = 100, v101 = 101, v102 = 102, v103 = 103, v104 = 104, v105 = 105, v106 = 106, v107 = 107, v108 = 108, v109 = 109;
  var v110 = 110, v111 = 111, v112 = 112, v113 = 113, v114 = 114, v115 = 115, v116 = 116, v117 = 117, v118 = 118, v119 = 119;
  var v120 = 120, v121 = 121, v122 = 122, v123 = 123, v124 = 124, v125 = 125, v126 = 126, v127 = 127, v128 = 128, v129 = 129;
  var v130 = 130, v131 = 131, v132 = 132, v133 = 133, v134 = 134, v135 = 135, v136 = 136, v137 = 137, v138 = 138, v139 = 139;
  var v140 = 140, v141 = 141, v142 = 142, v143 = 143, v144 = 144, v145 = 145, v146 = 146, v147 = 147, v148 = 148, v149 = 149;
  var v150 = 150, v151 = 151, v152 = 152, v153 = 153, v154 = 154, v155 = 155, v156 = 156, v157 = 157, v158 = 158, v159 = 159;
  var v160 = 160, v161 = 161, v162 = 162, v163 = 163, v164 = 164, v165 = 165, v166 = 166, v167 = 167, v168 = 168, v169 = 169;
  var v170 = 170, v171 = 171, v172 = 172, v173 = 173, v174 = 174, v175 = 175, v176 = 176, v177 = 177, v178 = 178, v179 = 179;
  var v180 = 180, v181 = 181, v182 = 182, v183 = 183, v184 = 184, v185 = 185, v186 = 186, v187 = 187, v188 = 188, v189 = 189;
  var v190 = 190, v191 = 191, v192 = 192, v193 = 193, v194 = 194, v195 = 195, v196 = 196, v197 = 197, v198 = 198, v199 = 199;
  var v200 = 200, v201 = 201, v202 = 202, v203 = 203, v204 = 204, v205 = 205, v206 = 206, v207 = 207, v208 = 208, v209 = 209;
  var v210 = 210, v211 = 211, v212 = 212, v213 = 213, v214 = 214, v215 = 215, v216 = 216, v217 = 217, v218 = 218, v219 = 219;
  var v220 = 220, v221 = 221, v222 = 222, v223 = 223, v224 = 224, v225 = 225, v226 = 226, v227 = 227, v228 = 228, v229 = 229;
  var v230 = 230, v231 = 231, v232 = 232, v233 = 233, v234 = 234, v235 = 235, v236 = 236, v237 = 237, v238 = 238, v239 = 239;
  var v240 = 240, v241 = 241, v242 = 242, v243 = 243, v244 = 244, v245 = 245, v246 = 246, v247 = 247, v248 = 248, v249 = 249;
  var v250 = 250, v251 = 251, v252 = 252, v253 = 253, v254 = 254, v255 = 255, v256 = 256, v257 = 257, v258 = 258, v259 = 259;
  var v260 = 260, v261 = 261, v262 = 262, v263 = 263, v264 = 264, v265 = 265, v266 = 266, v267 = 267, v268 = 268, v269 = 269;
  var v270 = 0, v271 = 0, v272 = 0, v273 = 0;
  // Wide destination register >= 256 for Math.imul (verifies flushSpill(spDst)).
  v270 = Math.imul(v268, v269);
  // Exhaust the 16-reg wide short temp pool with 4 nested for-in loops so
  // calleeReg / fastThis / dst spill through wide registers >= 256.
  for (let _s0 in "x") {
    for (let _s1 in "x") {
      for (let _s2 in "x") {
        for (let _s3 in "x") {
          v271 = sumWithThis.call({ base: 10 }, v1, v2, v3);
          v272 = collectArgs.apply({ tag: "W" }, arguments);
          v273 = Math.imul(v268, v269);
        }
      }
    }
  }
  return v270 + "|" + v271 + "|" + v272 + "|" + v273 + "|" + (v0 + v140 + v267);
}
print("wide:", wideCallApplyImul("p", "q"));
// CHKOUT: wide: 72092|331|W:p:q|72092|407

// CHKBC: Function<wideCallApplyImul>(
// CHKBC: MovLong           r1, r{{[0-9]+}}
// CHKBC: MovLong           r2, r{{[0-9]+}}
// CHKBC: Imul              r0, r1, r2
// CHKBC: MovLong           r{{[0-9]+}}, r0
// CHKBC: MovLong           r0, r{{[0-9]+}}
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: JStrictNotEqualLong
// CHKBC: MovLong           r0, r{{[0-9]+}}
// CHKBC: JmpBuiltinIsNotLong
// CHKBC: CallBuiltin       r0, "HermesBuiltin.applyArguments", 3
// CHKBC: MovLong           r{{[0-9]+}}, r0
