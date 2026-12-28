/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -exec -O %s | %FileCheck --match-full-lines %s

// A tagged template calls its tag like a function: the template object is an
// argument of type `mixed`, the substitutions are checked against the other
// parameters, and the result has the return type of the tag.

'use strict';

print('functions');
// CHECK-LABEL: functions
function strings(s: any): string {
  return s.join('_') + '/' + s.raw.join('_');
}
function one(s: mixed, x: number): string {
  return strings(s) + '/' + String(x);
}
function optional(s: any, x?: number): string {
  return s[0] + String(x);
}
function rest(s: any, ...xs: Array<number>): number {
  let sum: number = s.length;
  for (const x of xs) sum += x * 10;
  return sum;
}
function restOnly(...args: Array<mixed>): number {
  return args.length;
}
let str: string = one`a\x41${2}b`;
print(str, str.length);
// CHECK-NEXT: aA_b/a\x41_b/2 14
print(optional`a`, optional`a${3}`);
// CHECK-NEXT: aundefined a3
let sum: number = rest`a` + rest`${1}${2}`;
print(sum, restOnly`a`, restOnly`${1}${'b'}`);
// CHECK-NEXT: 34 1 3
// A literal is typed by the type of its parameter.
function pairs(
  s: any,
  first: [number],
  ...xs: Array<[number, string]>
): string {
  let res: string = String(first[0]);
  for (const x of xs) res += String(x[0]) + x[1];
  return res;
}
print(pairs`${[0]}`, pairs`${[0]}${[1, 'a']}${[2, 'b']}`);
// CHECK-NEXT: 0 01a2b

print('checked casts');
// CHECK-LABEL: checked casts
let x: any = 5;
print(one`${x}`);
// CHECK-NEXT: _/_/5
x = 'not a number';
try {
  one`${x}`;
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
function nullable(x: ?number): string {
  return one`${x}`;
}
print(nullable(6));
// CHECK-NEXT: _/_/6
try {
  nullable(null);
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

print('members');
// CHECK-LABEL: members
class C {
  x: number = 7;
  field: (s: any) => string = (s: any): string => 'field ' + s[0];
  virt(s: any, y: number): number {
    return this.x + y;
  }
  @Hermes.final
  fin(s: any, y: number): number {
    return this.x * y;
  }
  @Hermes.final
  get getter(): (s: any) => string {
    return this.field;
  }
  #priv(s: any, y: number): number {
    return this.x - y;
  }
  callPriv(): number {
    return this.#priv`${1}`;
  }
  callback(s: any, f: (x: number) => number): number {
    return f(this.x);
  }
  returnsTag(s: any): (s: any) => string {
    return (s2: any): string => s[0] + s2[0];
  }
  static stat(s: any, y: number): number {
    return y;
  }
  static #privStat(s: any, y: number): number {
    return -y;
  }
  static callPrivStat(): number {
    return C.#privStat`${1}`;
  }
  static data: (s: any) => string = (s: any): string => 'data ' + s[0];
}
class D extends C {
  constructor() {
    super();
  }
  virt(s: any, y: number): number {
    return -1;
  }
  callSuper(): number {
    return super.virt`${3}`;
  }
  static callSuper(): number {
    return super.stat`${3}`;
  }
}
let c: C = new C();
let d: D = new D();
print(c.virt`${1}`, d.virt`${1}`, (d: C).virt`${1}`, d.callSuper());
// CHECK-NEXT: 8 -1 -1 10
print(c.fin`${2}`, c.callPriv(), c.field`a`, c.getter`b`);
// CHECK-NEXT: 14 6 field a field b
print(C.stat`${2}`, C.callPrivStat(), C.data`a`, D.callSuper());
// CHECK-NEXT: 2 -1 data a 3
// The type of an unannotated function comes from the parameter of the tag.
print(c.callback`${x => x + 1}`, c.returnsTag`a``b`);
// CHECK-NEXT: 8 ab
let o: {t: (s: any) => string} = {t: (s: any): string => 'object ' + s[0]};
print(o.t`a`);
// CHECK-NEXT: object a

print('SH_call');
// CHECK-LABEL: SH_call
class Callable {
  static base: number = 100;
  static SH_call(s: any, x: number): number {
    return Callable.base + s.length + x;
  }
}
let called: number = Callable`${1}`;
print(called);
// CHECK-NEXT: 103

print('untyped tags');
// CHECK-LABEL: untyped tags
function untyped(s, ...xs) {
  return s.join('_') + '/' + xs.join('_');
}
print(untyped`a${1}b${'c'}`, (one: any)`${2}`);
// CHECK-NEXT: a_b_/1_c _/_/2
// So are built-in methods of strings.
print('abc'.concat`x${1}`);
// CHECK-NEXT: abcx,1
let tuple: [number] = [1];
try {
  (tuple.length: any)`a`;
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

print('evaluation order');
// CHECK-LABEL: evaluation order
let log: string = '';
function getTag(): (s: any, x: mixed) => string {
  log += 'tag,';
  return (s: any, x: mixed): string => log + 'call';
}
print(getTag()`${(log += 'substitution,')}`);
// CHECK-NEXT: tag,substitution,call

print('generic functions');
// CHECK-LABEL: generic functions
function generic<T>(x: T, tag: (s: any, x: T) => string): string {
  return tag`${x}`;
}
print(generic<number>(1, (s: any, x: number): string => 'number ' + String(x)));
// CHECK-NEXT: number 1
print(generic<string>('a', (s: any, x: string): string => 'string ' + x));
// CHECK-NEXT: string a
