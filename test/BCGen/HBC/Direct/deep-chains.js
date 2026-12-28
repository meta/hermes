/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -direct-eval=0 %s | %FileCheck --match-full-lines %s
// RUN: echo 'function f(x, y) { var a, b; a = b = x + y; return a + b; }' | %hermesc -Od -dump-bytecode - | %FileCheck --check-prefix=SHORT-BC %s
// RUN: (! echo 'function f() { if (false) { x; } let x = 1; }' | %hermesc -Od -eager -Xenable-tdz -Xes6-block-scoping -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-DEAD-TDZ %s
// RUN: echo '({ get a() { y; let y = 1; }, a: 0 });' | %hermesc -Od -eager -Xenable-tdz -Xes6-block-scoping -dump-bytecode - > /dev/null
// RUN: (! echo '({ get a() { y; let y = 1; }, a: 0, ["b"]: 1 });' | %hermesc -Od -eager -Xenable-tdz -Xes6-block-scoping -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-ACC-TDZ %s
// RUN: (! echo '({ get a() { y; let y = 1; }, a: 0, ...{} });' | %hermesc -Od -eager -Xenable-tdz -Xes6-block-scoping -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-ACC-TDZ %s

// ERR-DEAD-TDZ: {{.*}}error: TDZ violation: reading from uninitialized variable 'x'
// ERR-ACC-TDZ: {{.*}}error: TDZ violation: reading from uninitialized variable 'y'

// Short `a = b = x + y` stays on the destination-driven fast path (Add directly
// into b's register, one Mov into a, zero redundant temp Mov).
// SHORT-BC-LABEL: Function<f>(3 params, {{[0-9]+}} registers, 0 numbers, 0 non-pointers):
// SHORT-BC: LoadParam r[[X:[0-9]+]], 1
// SHORT-BC: LoadParam r[[Y:[0-9]+]], 2
// SHORT-BC: Add r[[B:[0-9]+]], r[[X]], r[[Y]]
// SHORT-BC: Mov r[[A:[0-9]+]], r[[B]]
// SHORT-BC: Add r[[R:[0-9]+]], r[[A]], r[[B]]
// SHORT-BC: Ret r[[R]]

// 1. 1,500-link and 30,000-link +/- chains (exceeding DirectTreeWalker's
//    512/1024 depth cap and native stack limits if tryEvalConstExpr recurses).
(function testPlusMinusChains() {
  function runExpr(src) {
    return eval(src);
  }
  function runFn(body) {
    return new Function(body)();
  }

  // 1,500-link mixed +/- chain with left-to-right subtraction.
  var pm1500 = 'var x = 10000; x' + '+1-2'.repeat(750);
  print('pm1500:', runExpr(pm1500), runFn(pm1500 + '; return x + (0' + '+1-2'.repeat(750) + ');'));
  // CHECK: pm1500: 9250 9250

  // Class expression inside a 1,500-link + chain (prepass class discovery must
  // traverse iteratively without overflowing).
  var cls1500 = 'typeof ((class C {})' + '+1'.repeat(1500) + ')';
  print('cls1500:', runExpr(cls1500));
  // CHECK: cls1500: string

  // 30,000-link +/- chain (exact Sema MAX_NESTED_BINARY limit).
  var pm30k = 'var x = 5; x' + '+1'.repeat(15000) + '-1'.repeat(15000);
  print('pm30k:', runExpr(pm30k));
  // CHECK: pm30k: 5

  // >1,024-byte string concatenation chain (exceeds tryEvalConstExpr 1024 cap).
  var strChain = 'var s = "a"' + '+"b"'.repeat(1200) + '; s.length';
  print('str1200:', runExpr(strChain));
  // CHECK: str1200: 1201

  // 30,001-link chain cleanly rejected with SyntaxError ("Too many nested").
  var pmOver = 'var x = 0; x' + '+1'.repeat(30001);
  try {
    eval(pmOver);
    print('pmOver: UNEXPECTED');
  } catch (e) {
    print('pmOver:', e.name, /Too many nested/.test(e.message));
  }
  // CHECK: pmOver: SyntaxError true
})();

// 2. 1,500-link and 30,000-link `=` assignment chains, nested short-group
//    cumulative recursion stress, mutation/order/pattern/yield/nameHint checks.
(function testAssignChains() {
  // 1,500-link and 30,000-link identifier chains via eval and new Function.
  var eq1500 = 'var a = 0; ' + 'a='.repeat(1500) + '42; a';
  print('eq1500:', eval(eq1500), new Function('var a = 0; ' + 'a='.repeat(1500) + '42; return a;')());
  // CHECK: eq1500: 42 42

  var eq30k = 'var a = 0; ' + 'a='.repeat(30000) + '99; a';
  print('eq30k:', eval(eq30k));
  // CHECK: eq30k: 99

  // 30,001-link `=` chain cleanly rejected with SyntaxError ("Too many nested").
  try {
    eval('var a = 0; ' + 'a='.repeat(30001) + '0');
    print('eqOver: UNEXPECTED');
  } catch (e) {
    print('eqOver:', e.name, /Too many nested/.test(e.message));
  }
  // CHECK: eqOver: SyntaxError true

  // Genuinely nested short groups separated by sequence expressions:
  // `a0=...=(0, a1=...=(0, ... = 7))` (40 groups of 10 = 400 nested links).
  var nested = 'var a = 0; ';
  for (var g = 0; g < 40; ++g) {
    nested += 'a='.repeat(10) + '(0, ';
  }
  nested += '7' + ')'.repeat(40) + '; a';
  print('nested:', eval(nested));
  // CHECK: nested: 7

  // Long chain (>64 links): computed key evaluation order (L->R), setter order
  // (R->L), inner pattern overwriting RHS local, and innermost name inference!
  var src = [
    'var log = [];',
    'var rhs = 10;',
    'var o = {',
    '  set k0(v) { log.push("set0:" + v); },',
    '  set k1(v) { log.push("set1:" + v); },',
    '};',
    'var x = 0, outerFn, innerFn;',
    'o[(log.push("key0"), "k0")] = ' +
        'x = '.repeat(70) +
        'o[(log.push("key1"), "k1")] = ' +
        '([rhs] = [rhs])[0] = rhs;',
    // Check innermost nameHint across >64 links with distinct outer/inner names.
    'outerFn = ' + 'x = '.repeat(70) + 'innerFn = function() {};',
    'log.join(",") + "|" + typeof x + "|" + rhs + "|" + outerFn.name + "|" + innerFn.name;'
  ].join('\n');
  print('order:', eval(src));
  // CHECK: order: key0,key1,set1:10,set0:10|function|10|innerFn|innerFn

  // Inner destructuring pattern overwriting a mutable local RHS in a >64-link
  // chain must NOT clobber the value stored to outer targets!
  var patSrc = [
    'var r = [11], outerVal = 0, tmp = 0;',
    'outerVal = ' + 'tmp = '.repeat(70) + '([r] = r);',
    'Array.isArray(outerVal) + ":" + outerVal[0] + ":" + r;'
  ].join('\n');
  print('patRhs:', eval(patSrc));
  // CHECK: patRhs: true:11:11

  // Function-local (register-backed, non-capturing) >64-link chain proving
  // BOTH the `rhsVal.isMutableLocal()` snapshot AND `chainMut` LHS base/key
  // snapshot guards on register locals.
  var T70 = 't='.repeat(70);
  var localPat = new Function(
      'var r=[11], o, t; o = ' + T70 + '([r] = r); return Array.isArray(o) + ":" + o[0] + ":" + r;')();
  print('localPatRhs:', localPat);
  // CHECK: localPatRhs: true:11:11

  var localBaseMut = new Function(
      'var a={}, A=a, b={}, t; a.x = ' + T70 + '(a = b); return ("x" in A) + ":" + ("x" in b);')();
  print('localBaseMut:', localBaseMut);
  // CHECK: localBaseMut: true:false

  // >1,024-link mixed member + pattern assignment chain.
  var deepMixed = new Function(
      'var o={}, u=0, t=0; o.a = ' + '[u] = '.repeat(600) + 't = '.repeat(600) + '[9]; return o.a[0] + ":" + u;')();
  print('deepMixed:', deepMixed);
  // CHECK: deepMixed: 9:9

  // 10,000-link `[x] = [x] = ...` inside a generator (exercises O(1)
  // enterGenCleanupTry reverse-order lookup instead of O(N^2) forward scan).
  var genDeepPat = new Function(
      'function* g(){ var x; ' + '[x]='.repeat(10000) + '[77]; yield x; } return g().next().value;')();
  print('genDeepPat:', genDeepPat);
  // CHECK: genDeepPat: 77

  // Long `=` chain inside a generator with `yield` in key and RHS.
  var genSrc = [
    '(function*() {',
    '  var target = {}, a = 0;',
    '  target[yield "k"] = ' + 'a = '.repeat(70) + '(yield "v");',
    '  return target.prop + ":" + a;',
    '})()'
  ].join('\n');
  var git = eval(genSrc);
  print('genEq:', git.next().value, git.next('prop').value, git.next(55).value);
  // CHECK: genEq: k v 55:55
})();

// 3. Dead-branch TDZ parity and plain-vs-computed overwritten accessor parity.
//    (Plain object overwritten accessor with TDZ compiles; computed/spread
//     object overwritten accessor with TDZ fails when TDZ is enabled.)
(function testAccessorAndDeadIf() {
  // Plain object with overwritten accessor capturing grandparent local through
  // a non-materializing intermediate function compiles cleanly.
  function outer(gp) {
    function mid() {
      var o = {
        get a() { return gp; },
        a: 123,
        ['b']: 456,
      };
      return o.a + o.b;
    }
    return mid();
  }
  print('accCapture:', outer(1));
  // CHECK: accCapture: 579
})();
