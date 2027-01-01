/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-js %s | %FileCheck %s --match-full-lines
// RUN: %hermesc -dump-js -pretty=0 %s | %FileCheck %s --match-full-lines --check-prefix=MIN
// RUN: echo 'import a from "b"; export default class {}' | %hermesc -commonjs -dump-js -pretty=0 - | %FileCheck %s --match-full-lines --check-prefix=CJS
// RUN: echo 'import a from "b"; export default a;' | %hermesc -commonjs -dump-transformed-js -pretty=0 - | %FileCheck %s --match-full-lines --check-prefix=TCJS
// RUN: echo '$SHBuiltin.call(a)' | %hermesc -dump-transformed-js -pretty=0 - | %FileCheck %s --match-full-lines --check-prefix=BUILTIN

// BUILTIN: $SHBuiltin.call(a);
// CJS: import a from "b";export default class{}
// TCJS: import a from "b";export default a;

// Parentheses are printed exactly where they are needed.

(a + b).c; a + b.c; (a, b).c; (a + b)(c);
// CHECK:      (a + b).c;
// CHECK-NEXT: a + b.c;
// CHECK-NEXT: (a, b).c;
// CHECK-NEXT: (a + b)(c);
// MIN: (a+b).c;a+b.c;(a,b).c;(a+b)(c);{{.*}}

(a ** b) ** c; a ** (b ** c); (-a) ** b; a ** -b;
// CHECK-NEXT: (a ** b) ** c;
// CHECK-NEXT: a ** b ** c;
// CHECK-NEXT: (-a) ** b;
// CHECK-NEXT: a ** -b;

(a || b) ?? c; a ?? (b && c); (a ?? b) || c; (a ?? b) ?? c; (a && b) || c;
// CHECK-NEXT: (a || b) ?? c;
// CHECK-NEXT: a ?? (b && c);
// CHECK-NEXT: (a ?? b) || c;
// CHECK-NEXT: a ?? b ?? c;
// CHECK-NEXT: a && b || c;

a - (b - c); (a - b) - c; a * (b + c);
// CHECK-NEXT: a - (b - c);
// CHECK-NEXT: a - b - c;
// CHECK-NEXT: a * (b + c);

(a = b).c; a = (b, c); a = b = c; (a ? b : c) ? d : e; a ? b = c : (d, e);
// CHECK-NEXT: (a = b).c;
// CHECK-NEXT: a = (b, c);
// CHECK-NEXT: a = b = c;
// CHECK-NEXT: (a ? b : c) ? d : e;
// CHECK-NEXT: a ? b = c : (d, e);

(a?.b).c; a?.b.c; (a?.b)(); a?.(b)?.[c, d]; (a?.b)`c`; (a?.b) + c; (1)?.a;
// CHECK-NEXT: (a?.b).c;
// CHECK-NEXT: a?.b.c;
// CHECK-NEXT: (a?.b)();
// CHECK-NEXT: a?.(b)?.[c, d];
// CHECK-NEXT: (a?.b)`c`;
// CHECK-NEXT: a?.b + c;
// CHECK-NEXT: 1?.a;

new (a())(); new (a().b)(); new a.b; new (a?.b)(); new (import(a))();
// CHECK-NEXT: new (a())();
// CHECK-NEXT: new (a().b)();
// CHECK-NEXT: new a.b();
// CHECK-NEXT: new (a?.b)();
// CHECK-NEXT: new (import(a))();

1..a; 1[a]; (-1).a; -1..a; 1e999; 0xan;
// CHECK-NEXT: (1).a;
// CHECK-NEXT: 1[a];
// CHECK-NEXT: (-1).a;
// CHECK-NEXT: -(1).a;
// CHECK-NEXT: 1e999;
// CHECK-NEXT: 0xan;

a => 1; ({a}) => 1; (a = 1) => ({}); () => ({}).a; (() => 1)(); a || (() => 1);
// CHECK-NEXT: a => 1;
// CHECK-NEXT: ({a}) => 1;
// CHECK-NEXT: (a = 1) => ({});
// CHECK-NEXT: () => ({}.a);
// CHECK-NEXT: (() => 1)();
// CHECK-NEXT: a || (() => 1);

(function () {})(); (class {}).a; ({}); (let[0] = 1); ('a'); f(...(a, b), ...c);
// CHECK-NEXT: (function(){}());
// CHECK-NEXT: (class {}.a);
// CHECK-NEXT: ({});
// CHECK-NEXT: (let[0] = 1);
// CHECK-NEXT: ("a");
// CHECK-NEXT: f(...(a, b), ...c);

// Without the parentheses, Hermes reads a declaration.
(using) in a; for ((using) in a) ; async () => { (await using) in a; };
// CHECK-NEXT: (using in a);
// CHECK-NEXT: for((using) in a);
// CHECK-NEXT: async() => {
// CHECK-NEXT:   (await using in a);
// CHECK-NEXT: };

[a,,]; [,]; [a,]; [(a, b), c]; ({a, b: (c, d), [(e, f)]: 1, ...g});
// CHECK-NEXT: [a, , ];
// CHECK-NEXT: [, ];
// CHECK-NEXT: [a, ];
// CHECK-NEXT: [(a, b), c];
// CHECK-NEXT: ({a, b: (c, d), [(e, f)]: 1, ...g});

(a) = () => 1; [(a) = () => 1] = []; (a).b = 1; [(a)] = [];
// CHECK-NEXT: (a) = () => 1;
// CHECK-NEXT: [(a) = () => 1] = [];
// CHECK-NEXT: a.b = 1;
// CHECK-NEXT: [a] = [];

({a = 1} = {}); [{a: b = 1}, , ...[c]] = d; [a,,] = b;
// CHECK-NEXT: ({a = 1} = {});
// CHECK-NEXT: [{a: b = 1}, , ...[c]] = d;
// CHECK-NEXT: [a, , ] = b;

async function f() { (await a) ** b; await (a ** b); (await a).b; await a.b; }
// CHECK-NEXT: async function f(){
// CHECK-NEXT:   (await a) ** b;
// CHECK-NEXT:   await (a ** b);
// CHECK-NEXT:   (await a).b;
// CHECK-NEXT:   await a.b;
// CHECK-NEXT: }

function *g() { yield; yield (a, b); (yield a) + (yield); yield* a; f(yield); }
// CHECK-NEXT: function* g(){
// CHECK-NEXT:   yield;
// CHECK-NEXT:   yield (a, b);
// CHECK-NEXT:   (yield a) + (yield);
// CHECK-NEXT:   yield* a;
// CHECK-NEXT:   f(yield);
// CHECK-NEXT: }
