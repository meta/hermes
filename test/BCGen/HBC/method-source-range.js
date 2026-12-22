/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -eager -Xg3 -Xhermes-internal-test-methods %s | %FileCheck --check-prefix=CHKEAGER %s
// RUN: %hermes -O0 -lazy -Xg3 -Xhermes-internal-test-methods %s | %FileCheck --check-prefix=CHKIRLAZY %s
// DirectBCGen (-Od) RUN lines live in Direct/method-source-range.js.

"show source";

// Pad function bodies past the lazy compilation threshold so -lazy exercises
// lazy stubs + lazy reparsing for every method, accessor, and fallback kind.
var k = "cm";
var gk = "cg";
var sk = "cs";
var ck = "ccm";

var o = {
  m(a) { return a + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  get g() { return 1 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  set s(v) { var t = v + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  [k]() { return 2 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  get [gk]() { return 3 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  set [sk](v) { var t = v + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  async am() { return 4 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  *gm() { yield 5 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
  propFn: function() { return 6 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; },
};

class S {
  constructor() { var t = "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  cm() { return 7 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  static sm() { return 8 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  get cg() { return 9 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  set cs(v) { var t = v + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  [ck]() { return 10 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  #pm() { return 11 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  get #pg() { return 12 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  getPm() { return this.#pm; }
  readPg() { return this.#pg; }
  async acm() { return 13 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
  *gcm() { yield 14 + "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"; }
}

var s = new S();

function show(tag, fn) {
  var loc = HermesInternal.getFunctionLocation(fn);
  print(tag, loc.lineNumber + ":" + loc.columnNumber, fn.toString().slice(0, 16));
}

function showSrcOnly(tag, fn) {
  print(tag, fn.toString().slice(0, 16));
}

print("=== BEFORE ===");
// CHKEAGER: === BEFORE ===
// CHKLAZY: === BEFORE ===

showSrcOnly("o.m", o.m);
showSrcOnly("o.g", Object.getOwnPropertyDescriptor(o, "g").get);
showSrcOnly("o.s", Object.getOwnPropertyDescriptor(o, "s").set);
showSrcOnly("o[k]", o[k]);
showSrcOnly("o[gk]", Object.getOwnPropertyDescriptor(o, gk).get);
showSrcOnly("o[sk]", Object.getOwnPropertyDescriptor(o, sk).set);
showSrcOnly("o.am", o.am);
showSrcOnly("o.gm", o.gm);
showSrcOnly("o.propFn", o.propFn);
showSrcOnly("S.ctor", S);
showSrcOnly("S.cm", s.cm);
showSrcOnly("S.sm", S.sm);
showSrcOnly("S.cg", Object.getOwnPropertyDescriptor(S.prototype, "cg").get);
showSrcOnly("S.cs", Object.getOwnPropertyDescriptor(S.prototype, "cs").set);
showSrcOnly("S[ck]", s[ck]);
showSrcOnly("S.#pm", s.getPm());
showSrcOnly("S.acm", s.acm);
showSrcOnly("S.gcm", s.gcm);

// CHKEAGER-NEXT: o.m m(a) { return a
// CHKEAGER-NEXT: o.g get g() { return
// CHKEAGER-NEXT: o.s set s(v) { var t
// CHKEAGER-NEXT: o[k] [k]() { return 2
// CHKEAGER-NEXT: o[gk] get [gk]() { ret
// CHKEAGER-NEXT: o[sk] set [sk](v) { va
// CHKEAGER-NEXT: o.am async am() { ret
// CHKEAGER-NEXT: o.gm *gm() { yield 5
// CHKEAGER-NEXT: o.propFn function() { ret
// CHKEAGER-NEXT: S.ctor constructor() {
// CHKEAGER-NEXT: S.cm cm() { return 7
// CHKEAGER-NEXT: S.sm static sm() { re
// CHKEAGER-NEXT: S.cg get cg() { retur
// CHKEAGER-NEXT: S.cs set cs(v) { var
// CHKEAGER-NEXT: S[ck] [ck]() { return
// CHKEAGER-NEXT: S.#pm #pm() { return 1
// CHKEAGER-NEXT: S.acm async acm() { re
// CHKEAGER-NEXT: S.gcm *gcm() { yield 1

// CHKLAZY-NEXT: o.m m(a) { return a
// CHKLAZY-NEXT: o.g get g() { return
// CHKLAZY-NEXT: o.s set s(v) { var t
// CHKLAZY-NEXT: o[k] [k]() { return 2
// CHKLAZY-NEXT: o[gk] get [gk]() { ret
// CHKLAZY-NEXT: o[sk] set [sk](v) { va
// CHKLAZY-NEXT: o.am async am() { ret
// CHKLAZY-NEXT: o.gm *gm() { yield 5
// CHKLAZY-NEXT: o.propFn function() { ret
// CHKLAZY-NEXT: S.ctor constructor() {
// CHKLAZY-NEXT: S.cm cm() { return 7
// CHKLAZY-NEXT: S.sm static sm() { re
// CHKLAZY-NEXT: S.cg get cg() { retur
// CHKLAZY-NEXT: S.cs set cs(v) { var
// CHKLAZY-NEXT: S[ck] [ck]() { return
// CHKLAZY-NEXT: S.#pm #pm() { return 1
// CHKLAZY-NEXT: S.acm async acm() { re
// CHKLAZY-NEXT: S.gcm *gcm() { yield 1

// Trigger compilation of every lazy method / accessor / fallback.
o.m(1);
o.g;
o.s = 1;
o[k]();
o[gk];
o[sk] = 1;
o.am();
o.gm().next();
o.propFn();
s.cm();
S.sm();
s.cg;
s.cs = 1;
s[ck]();
s.getPm().call(s);
s.readPg();
s.acm();
s.gcm().next();

print("=== AFTER ===");
// CHKEAGER-NEXT: === AFTER ===
// CHKLAZY-NEXT: === AFTER ===

show("o.m", o.m);
show("o.g", Object.getOwnPropertyDescriptor(o, "g").get);
show("o.s", Object.getOwnPropertyDescriptor(o, "s").set);
show("o[k]", o[k]);
show("o[gk]", Object.getOwnPropertyDescriptor(o, gk).get);
show("o[sk]", Object.getOwnPropertyDescriptor(o, sk).set);
show("o.am", o.am);
show("o.gm", o.gm);
show("o.propFn", o.propFn);
show("S.ctor", S);
show("S.cm", s.cm);
show("S.sm", S.sm);
show("S.cg", Object.getOwnPropertyDescriptor(S.prototype, "cg").get);
show("S.cs", Object.getOwnPropertyDescriptor(S.prototype, "cs").set);
show("S[ck]", s[ck]);
show("S.#pm", s.getPm());
show("S.acm", s.acm);
show("S.gcm", s.gcm);

// CHKEAGER-NEXT: o.m 22:3 m(a) { return a
// CHKEAGER-NEXT: o.g 23:3 get g() { return
// CHKEAGER-NEXT: o.s 24:3 set s(v) { var t
// CHKEAGER-NEXT: o[k] 25:3 [k]() { return 2
// CHKEAGER-NEXT: o[gk] 26:3 get [gk]() { ret
// CHKEAGER-NEXT: o[sk] 27:3 set [sk](v) { va
// CHKEAGER-NEXT: o.am 28:3 async am() { ret
// CHKEAGER-NEXT: o.gm 29:3 *gm() { yield 5
// CHKEAGER-NEXT: o.propFn 30:11 function() { ret
// CHKEAGER-NEXT: S.ctor 34:3 constructor() {
// CHKEAGER-NEXT: S.cm 35:3 cm() { return 7
// CHKEAGER-NEXT: S.sm 36:3 static sm() { re
// CHKEAGER-NEXT: S.cg 37:3 get cg() { retur
// CHKEAGER-NEXT: S.cs 38:3 set cs(v) { var
// CHKEAGER-NEXT: S[ck] 39:3 [ck]() { return
// CHKEAGER-NEXT: S.#pm 40:3 #pm() { return 1
// CHKEAGER-NEXT: S.acm 44:3 async acm() { re
// CHKEAGER-NEXT: S.gcm 45:3 *gcm() { yield 1

// CHKLAZY-NEXT: o.m 22:3 m(a) { return a
// CHKLAZY-NEXT: o.g 23:3 get g() { return
// CHKLAZY-NEXT: o.s 24:3 set s(v) { var t
// CHKLAZY-NEXT: o[k] 25:3 [k]() { return 2
// CHKLAZY-NEXT: o[gk] 26:3 get [gk]() { ret
// CHKLAZY-NEXT: o[sk] 27:3 set [sk](v) { va
// CHKLAZY-NEXT: o.am 28:3 async am() { ret
// CHKLAZY-NEXT: o.gm 29:3 *gm() { yield 5
// CHKLAZY-NEXT: o.propFn 30:11 function() { ret
// CHKLAZY-NEXT: S.ctor 34:3 constructor() {
// CHKLAZY-NEXT: S.cm 35:3 cm() { return 7
// CHKLAZY-NEXT: S.sm 36:3 static sm() { re
// CHKLAZY-NEXT: S.cg 37:3 get cg() { retur
// CHKLAZY-NEXT: S.cs 38:3 set cs(v) { var
// CHKLAZY-NEXT: S[ck] 39:3 [ck]() { return
// CHKLAZY-NEXT: S.#pm 40:3 #pm() { return 1
// CHKLAZY-NEXT: S.acm 44:3 async acm() { re
// CHKLAZY-NEXT: S.gcm 45:3 *gcm() { yield 1

// Methods nested inside an IR-fallback generator under -lazy must preserve
// their enclosing Property source range and [[FunctionLocation]] after first
// call (ESTreeIRGen::doLazyFunction).
var nestedGen = {
  *g1() {
    yield {
      m2() {},
      get x() { return 1; },
      *g2() {},
    };
  },
};
var p = nestedGen.g1().next().value;

print("=== NESTED BEFORE ===");
// CHKEAGER-NEXT: === NESTED BEFORE ===
// CHKLAZY-NEXT: === NESTED BEFORE ===
show("p.m2", p.m2);
show("p.x", Object.getOwnPropertyDescriptor(p, "x").get);
show("p.g2", p.g2);
// CHKEAGER-NEXT: p.m2 207:7 m2() {}
// CHKEAGER-NEXT: p.x 208:7 get x() { return
// CHKEAGER-NEXT: p.g2 209:7 *g2() {}
// CHKLAZY-NEXT: p.m2 undefined:undefined m2() {}
// CHKLAZY-NEXT: p.x undefined:undefined get x() { return
// CHKLAZY-NEXT: p.g2 undefined:undefined *g2() {}

p.m2();
p.x;
p.g2().next();

print("=== NESTED AFTER ===");
// CHKEAGER-NEXT: === NESTED AFTER ===
// CHKLAZY-NEXT: === NESTED AFTER ===
show("p.m2", p.m2);
show("p.x", Object.getOwnPropertyDescriptor(p, "x").get);
show("p.g2", p.g2);
// CHKEAGER-NEXT: p.m2 207:7 m2() {}
// CHKEAGER-NEXT: p.x 208:7 get x() { return
// CHKEAGER-NEXT: p.g2 209:7 *g2() {}
// CHKLAZY-NEXT: p.m2 207:7 m2() {}
// CHKLAZY-NEXT: p.x 208:7 get x() { return
// CHKLAZY-NEXT: p.g2 209:7 *g2() {}

// CHKIRLAZY: === NESTED AFTER ===
// CHKIRLAZY-NEXT: p.m2 207:7 m2() {}
// CHKIRLAZY-NEXT: p.x 208:7 get x() { return
// CHKIRLAZY-NEXT: p.g2 209:7 *g2() {}
