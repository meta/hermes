/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xenable-tdz %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -Xenable-tdz %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -fstatic-builtins %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -fstatic-builtins %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -direct-eval=0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -O %s | %FileCheck --match-full-lines %s

// The language semantics of `with`. The output matches V8, except for refbase,
// refbase2, forininit and yieldbase, where V8 resolves the reference after
// evaluating the right side, strictgone, where V8 does not check again that the
// property exists, and destrorder, where V8 calls next() first.

function section(n, f) { var r; try { r = f(); } catch (e) { r = 'threw ' + e.name; } print(n + ': ' + (typeof r === 'string' ? r : JSON.stringify(r))); }
section('finally', function () { var y = 'outer', log = []; function f(o) { try { with (o) { return x; } } finally { log.push(y); } } var r = f({x: 1, y: 'inner'}); return [r, log]; });
section('finally2', function () { var log = [], y = 'outer'; for (var i = 0; i < 2; i++) { try { with ({y: 'in'}) { if (i) continue; log.push(y); } } finally { log.push(y); with ({y: 'fin'}) log.push(y); } } return log; });
section('gen', function () { function* g(o) { with (o) { var t = yield x; x = t; yield x; yield* [1].map(function () { return x; }); } } var o = {x: 1}, it = g(o); return [it.next(), it.next(5), it.next(), it.next(), o]; });
section('genloop', function () { function* g() { for (var i = 0; i < 2; i++) with ({v: i}) { yield function () { return v; }; yield v; } } var a = [...g()]; return a.map(function (f) { return typeof f === 'function' ? f() : f; }); });
section('args', function () { function f() { var a = arguments, r = []; with ({}) { r.push(arguments.length, arguments[0]); r.push(Math.max.apply(Math, arguments)); } with ({arguments: [7, 8, 9]}) { r.push(arguments.length, arguments[0]); r.push(Math.max.apply(Math, arguments)); } return r; } return f(1, 2); });
section('imul', function () { with ({Math: {imul: function () { return 'mine'; }}}) return Math.imul(2, 3); });
section('imul2', function () { with ({}) return Math.imul(2, 3); });
section('consts', function () { with ({undefined: 1, NaN: 2, Infinity: 3}) return [undefined, NaN, Infinity]; });
section('consts2', function () { with ({}) return [typeof undefined, isNaN(NaN), Infinity > 1]; });
section('strictfn', function () { var o = {x: 1}; Object.defineProperty(o, 'ro', {value: 1}); with (o) { return (function () { 'use strict'; x = 2; var r = [x]; try { ro = 5; r.push('no') } catch (e) { r.push(e.name); } try { zz = 5; r.push('no') } catch (e) { r.push(e.name); } return r; })(); } });
section('class', function () { var B = null; with ({k: 'key', v: 5, B: class { b() { return 'B'; } }}) { class C extends B { [k]() { return v; } f = v + 1; static s = v + 2; static { this.t = v + 3; } get() { return v; } } var c = new C(); return [c.key(), c.f, C.s, C.t, c.get(), c.b()]; } });
section('defparam', function () { with ({d: 4}) { return (function (a = d, b = () => d + a) { var d = 100; return [a, b(), d]; })(); } });
section('var', function () { var o = {a: 1, b: 2}; with (o) { var a = 10, [b, c] = [20, 30], {e = a} = {}; for (var a of [40, 50]); for (var b in {q: 1}); } return [o, a === undefined, b === undefined, c, e]; });
section('update', function () { var o = {n: 1, s: '5'}, m = 1; with (o) { var r = [n++, ++n, n--, s++, m++, ++m, n += 5, n **= 2, m ||= 7, s &&= 'z', u = 1]; } return [o, m, r]; });
section('refbase', function () { var o = {x: 1}, x = 'outer'; with (o) { x = (delete o.x, 2); } return [o, x]; });
section('refbase2', function () { var o = {}, x = 'outer'; with (o) { x = (o.x = 1, 2); } return [o, x]; });
section('callthis', function () { var o = {f() { return this === o; }}; function g() { return this === undefined || this === globalThis; } with (o) return [f(), (0, f)(), (f)(), f?.(), f`x`, g(), new (function () { this.q = 1; })().q]; });
section('evalcall', function () { with ({eval: function (s) { return [this.m, s]; }, m: 'M'}) return [eval('1+1'), eval(...['1+2'])]; });
section('unscop', function () { var x = 'o', p = {x: 'p'}; p[Symbol.unscopables] = {x: true}; var a = []; with (p) { a.push(x); x = 1; p[Symbol.unscopables].x = false; a.push(x); } return [a, x, p]; });
section('nested', function () { var r = []; with ({a: 1, b: 1}) { let c = 'let'; with ({b: 2, c: 'with'}) { r.push(a, b, c); { let b = 3; r.push(b); (function () { r.push(a, b, c); var a = 0; })(); } } r.push(c); } return r; });
section('fndecl', function () { var o = {f: 'of'}; with (o) { function f() { return 'fd'; } var r = f(); } return [r, o, f()]; });
section('namedfn', function () { return (function f() { with ({}) { f = 1; } return typeof f; })(); });
section('destr', function () { var o = {a: 0, b: 0}, log = []; with (o) { [a, b = a] = [5]; ({x: a, ...b} = {x: 6, y: 7}); } return o; });
section('primitive', function () { with ('abc') return [length, charAt(1), toUpperCase()]; });
section('switch', function () { with ({k: 2}) switch (k) { case 1: return 'one'; case k: return 'k'; } });
section('catch', function () { with ({e: 'with'}) try { throw 'exc'; } catch (e) { return e; } });
section('chain', function () { var o = {a: 0, b: 0, c: 0}, d; with (o) a = b = d = c = function () {}; return [o.a.name, d === o.b]; });
section('opt', function () { var o = {a: {b: function () { return this === o.a; }}, n: null}; with (o) return [a?.b(), n?.x, n?.(), a.zz?.(), delete a?.b]; });
section('delete', function () { var o = {x: 1}, l = 1; with (o) return [delete x, delete l, delete nonexistent, 'x' in o]; });
section('typeof', function () { with ({x: 1}) return [typeof x, typeof nonexist, typeof x === 'number', typeof nonexist === 'undefined', typeof typeof x]; });
section('proto', function () { var o = Object.create({inh: 1}); with (o) { inh = 2; } return [o.inh, Object.keys(o)]; });
section('reentrant', function () { function f(n) { with ({n: n}) { if (n > 0) f(n - 1); return n; } } return f(3); });
section('getter', function () { var c = 0, o = {get x() { return ++c; }, set x(v) { c = v; }}; with (o) { x += 10; x; } return c; });

// The code of `finally` is generated in the scope of each exit from the `try`,
// but must not see its `with`.
section('finallyouter', function () { var log = []; function f(exit) { with ({y: 'outer'}) { for (var i = 0; i < 2; i++) try { with ({y: 'inner'}) { if (exit === 'return') return y; if (exit === 'throw') throw y; if (i) break; continue; } } catch (e) { log.push(e, y); } finally { log.push(y); (function () { log.push(y); })(); } } } f('return'); f('loop'); f('throw'); return log; });
section('genfinally', function () { var log = []; function* g() { with ({y: 'outer'}) { try { with ({y: 'inner'}) { yield y; return y; } } finally { log.push(y); } } } var it = g(); it.next(); log.push(it.next().value); it = g(); it.next(); log.push(it.return(5).value); return log; });

section('loops', function () { var fns = [], i, k; for (i = 0; i < 2; i++) with ({v: i}) fns.push(function () { return v; }); while (i-- > 0) with ({v: 10 + i}) fns.push(() => v); i = 20; do with ({v: i}) fns.push(() => v); while (++i < 22); for (k in {a: 1, b: 1}) with ({v: k}) fns.push(() => v); for (k of [30, 31]) with ({v: k}) fns.push(() => v); return fns.map(function (f) { return f(); }); });
section('forininit', function () { var o = {x: 1}; with (o) { for (var x = (delete o.x, 2) in {}); for (var f = () => x in {}); } return [o, x, f.name, f()]; });
section('forinname', function () { for (var f = function () {} in {}); return f.name; });
section('yieldbase', function () { var o = {x: 1}, x = 'outer'; function* g() { with (o) { x = yield; } } var it = g(); it.next(); delete o.x; it.next(2); return [o, x]; });
section('strictgone', function () { var o = {x: 1, y: 1, get [Symbol.unscopables]() { delete o.y; }}, x, y, r = []; with (o) (function () { 'use strict'; try { typeof y; r.push('no'); } catch (e) { r.push(e.name); } try { x = (delete o.x, 2); r.push('no'); } catch (e) { r.push(e.name); } })(); return r; });
section('fnname', function () { var o = {f: 1}, r = []; (function f() { with (o) f = 2; r.push(o.f); with (o) (function () { 'use strict'; f = 3; })(); r.push(o.f); with ({}) f = 4; r.push(typeof f); with ({}) (function () { 'use strict'; try { f = 5; } catch (e) { r.push(e.name); } })(); })(); return r; });

// The object is searched for a target of a destructuring assignment before the
// next step of the iterator, but not if the value can't be destructured.
section('destrorder', function () { var log = [], a; function claim(t, throwAt) { return new Proxy(t, {has(_, k) { if (typeof k === 'string') log.push('has ' + k); if (k === throwAt) throw 0; return k in t; }}); } var it = {[Symbol.iterator]() { return {next() { log.push('next'); return {value: 1, done: false}; }, return() { log.push('return'); return {}; }}; }}; function run(o, f) { log.push(':'); try { f(o); } catch (e) { log.push(e ? e.name : e); } } run(claim({a: 1}), function (o) { with (o) ({x: a} = null); }); run(claim({}, 'a'), function (o) { with (o) [a] = it; }); run({set a(v) { throw 0; }}, function (o) { with (o) [a] = it; }); return log; });
section('applyargs', function () { function f() { with ({arguments: [7, 8, 9]}) return Math.max.apply(Math, arguments); } function g() { with ({}) return Math.max.apply(Math, arguments); } return [f(1, 2), g(1, 2)]; });
section('runtime', function () { var o = {x: 1, f() { return this === o; }}; return [new Function('o', 'with (o) { x++; return [x, f()]; }')(o), (0, eval)('(function (o) { with (o) return function () { return x; }; })')(o)(), o.x]; });
section('super', function () { var base = {m() { return this.n; }}; with ({k: 1}) { var o = {__proto__: base, n: 5, m() { with ({k: 2}) return super.m() + k; }}; class A { m() { return 'A'; } } class B extends A { m() { return super.m() + k; } } return [o.m(), new B().m()]; } });
section('unscop2', function () { var inner = {x: 'inner', y: 'inner'}; inner[Symbol.unscopables] = {x: true}; with ({x: 'outer', y: 'outer'}) with (inner) { var r = [x, y]; x = 1; return [r, x, inner.x]; } });
section('typedarray', function () { var t = new Uint8Array(1); Object.setPrototypeOf(t, {__proto__: Uint8Array.prototype, NaN: 'proto', q: 'proto'}); with (t) return [typeof NaN, q, length]; });
section('deadgen', function () { function* g(o) { yield 1; if (false) with (o) { print(() => x); var y = 1; yield 2; print(x, y); } yield 3; } return [...g({x: 1})]; });

// CHECK-LABEL: finally: [1,["outer"{{\]\]}}
// CHECK-NEXT: finally2: ["in","outer","fin","outer","fin"]
// CHECK-NEXT: gen: [{"value":1,"done":false},{"value":5,"done":false},{"value":5,"done":false},{"done":true},{"x":5}]
// CHECK-NEXT: genloop: [0,0,1,1]
// CHECK-NEXT: args: [2,1,2,3,7,9]
// CHECK-NEXT: imul: mine
// CHECK-NEXT: imul2: 6
// CHECK-NEXT: consts: [1,2,3]
// CHECK-NEXT: consts2: ["undefined",true,true]
// CHECK-NEXT: strictfn: [2,"TypeError","ReferenceError"]
// CHECK-NEXT: class: [5,6,7,8,5,"B"]
// CHECK-NEXT: defparam: [4,8,100]
// CHECK-NEXT: var: [{"a":50,"b":"q"},true,true,30,10]
// CHECK-NEXT: update: [{"n":49,"s":"z"},3,[1,3,3,5,1,3,7,49,3,"z",1{{\]\]}}
// CHECK-NEXT: refbase: [{"x":2},"outer"]
// CHECK-NEXT: refbase2: [{"x":1},2]
// CHECK-NEXT: callthis: [true,false,true,true,true,true,1]
// CHECK-NEXT: evalcall: {{\[\[}}"M","1+1"],["M","1+2"{{\]\]}}
// CHECK-NEXT: unscop: {{\[\[}}"o","p"],1,{"x":"p"}]
// CHECK-NEXT: nested: [1,2,"with",3,null,3,"with","let"]
// CHECK-NEXT: fndecl: ["fd",{"f":"of"},"fd"]
// CHECK-NEXT: namedfn: function
// CHECK-NEXT: destr: {"a":6,"b":{"y":7}}
// CHECK-NEXT: primitive: [3,"b","ABC"]
// CHECK-NEXT: switch: k
// CHECK-NEXT: catch: exc
// CHECK-NEXT: chain: ["c",true]
// CHECK-NEXT: opt: [true,null,null,null,true]
// CHECK-NEXT: delete: [true,false,true,false]
// CHECK-NEXT: typeof: ["number","undefined",true,true,"string"]
// CHECK-NEXT: proto: [2,["inh"{{\]\]}}
// CHECK-NEXT: reentrant: 3
// CHECK-NEXT: getter: 12
// CHECK-NEXT: finallyouter: ["outer","outer","outer","outer","outer","outer","inner","outer","outer","outer","inner","outer","outer","outer"]
// CHECK-NEXT: genfinally: ["outer","inner","outer",5]
// CHECK-NEXT: loops: [0,1,11,10,20,21,"a","b",30,31]
// CHECK-NEXT: forininit: [{"x":2},null,"f",2]
// CHECK-NEXT: forinname: f
// CHECK-NEXT: yieldbase: [{"x":2},"outer"]
// CHECK-NEXT: strictgone: ["ReferenceError","ReferenceError"]
// CHECK-NEXT: fnname: [2,3,"function","TypeError"]
// CHECK-NEXT: destrorder: [":","TypeError",":","has it","has a","return",0,":","next","return",0]
// CHECK-NEXT: applyargs: [9,2]
// CHECK-NEXT: runtime: {{\[\[}}2,true],2,2]
// CHECK-NEXT: super: [7,"A1"]
// CHECK-NEXT: unscop2: {{\[\[}}"outer","inner"],1,"inner"]
// CHECK-NEXT: typedarray: ["number","proto",1]
// CHECK-NEXT: deadgen: [1,3]
