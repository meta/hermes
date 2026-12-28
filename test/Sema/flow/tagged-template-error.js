/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -ferror-limit=0 -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

class C {
  x: number;
  constructor() {
    this.x = 0;
  }
  virt(o: C): any {
    return o.x;
  }
  @Hermes.final
  fin(o: C): any {
    return o.x;
  }
  static stat(o: C): any {
    return o.x;
  }
  #priv(o: C): any {
    return o.x;
  }
  ok(s: any, n: number): void {}
  @Hermes.final
  generic<T>(s: any, x: T): void {}
  @Hermes.final @Hermes.overload
  over(s: any, x: number): void {}
  @Hermes.final @Hermes.overload
  over(s: any, x: string): void {}
  priv(): void {
    this.#priv`q`;
  }
}
class D extends C {
  constructor() {
    super();
  }
  sup(): void {
    super.fin`q`;
    super.ok`${'a'}`;
  }
}
class Callable {
  static SH_call(s: any, x: number): void {}
}
class OverloadedCallable {
  @Hermes.final @Hermes.overload
  static SH_call(s: any): void {}
  @Hermes.final @Hermes.overload
  static SH_call(s: any, x: number): void {}
}

// The template object is a frozen untyped array, so it can only flow into
// `any` and `mixed`.
(function (
  c: C,
  toNumber: (s: number) => any,
  toString: (s: string) => any,
  toArray: (s: Array<string>) => any,
  toTuple: (s: [string]) => any,
  toObject: (s: {length: number}) => any,
  toOptional: (s: ?Array<string>) => any,
  toFunction: (s: () => void) => any,
  toRest: (...args: Array<number>) => any,
) {
  c.virt`q`;
  c.fin`q`;
  C.stat`q`;
  toNumber`q`;
  toString`q`;
  toArray`q`;
  toTuple`q`;
  toObject`q`;
  toOptional`q`;
  toFunction`q`;
  toRest`q`;
});

// Substitutions.
(function (
  c: C,
  one: (s: mixed, x: number) => string,
  optional: (s: any, x?: number) => string,
  rest: (s: any, ...xs: Array<number>) => string,
  none: () => string,
) {
  one`q`;
  one`${1}${2}`;
  one`${'a'}`;
  c.ok`${true}`;
  Callable`${'a'}`;
  optional`${1}${2}`;
  rest`${1}${'a'}`;
  none`q`;
  // The result has the return type of the tag.
  let n: number = one`${1}`;
  // Errors in substitutions are always reported.
  one`${1 - 'a'}`;
  c.unknown`${1 - 'a'}`;
});

// The tag must be callable with this `this`.
(function (
  n: number,
  union: ((s: any) => any) | ((s: any) => string),
  nullable: ?(s: any) => any,
  tuple: [number],
  fnThis: (this: C, s: any) => any,
) {
  n`q`;
  n`${1 - 'a'}`;
  C`q`;
  OverloadedCallable`q`;
  union`q`;
  nullable`q`;
  tuple.length`q`;
  fnThis`q`;
});

// Not supported.
function generic<T>(s: any, x: T): void {}
const native = $SHBuiltin.extern_c({}, function native(x: c_int): void {
  throw 0;
});
(function (c: C, f: (s: any) => any) {
  generic`${1}`;
  c.generic`${1}`;
  c.over`${1}`;
  native`q`;
  f.call`q`;
});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}tagged-template-error.js:36:15: error: ft: tag function parameter 'o' type mismatch: cannot assign mixed to class C
// CHECK-NEXT:    this.#priv`q`;
// CHECK-NEXT:              ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:44:14: error: ft: tag function parameter 'o' type mismatch: cannot assign mixed to class C
// CHECK-NEXT:    super.fin`q`;
// CHECK-NEXT:             ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:45:16: error: ft: tag function parameter 'n' type mismatch: cannot assign "a" to number
// CHECK-NEXT:    super.ok`${'a'}`;
// CHECK-NEXT:               ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:71:9: error: ft: tag function parameter 'o' type mismatch: cannot assign mixed to class C
// CHECK-NEXT:  c.virt`q`;
// CHECK-NEXT:        ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:72:8: error: ft: tag function parameter 'o' type mismatch: cannot assign mixed to class C
// CHECK-NEXT:  c.fin`q`;
// CHECK-NEXT:       ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:73:9: error: ft: tag function parameter 'o' type mismatch: cannot assign mixed to class C
// CHECK-NEXT:  C.stat`q`;
// CHECK-NEXT:        ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:74:11: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to number
// CHECK-NEXT:  toNumber`q`;
// CHECK-NEXT:          ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:75:11: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to string
// CHECK-NEXT:  toString`q`;
// CHECK-NEXT:          ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:76:10: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to class Array<string>
// CHECK-NEXT:  toArray`q`;
// CHECK-NEXT:         ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:77:10: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to [string]
// CHECK-NEXT:  toTuple`q`;
// CHECK-NEXT:         ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:78:11: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to object
// CHECK-NEXT:  toObject`q`;
// CHECK-NEXT:          ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:79:13: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to (void | null | class Array<string>)
// CHECK-NEXT:  toOptional`q`;
// CHECK-NEXT:            ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:80:13: error: ft: tag function parameter 's' type mismatch: cannot assign mixed to function
// CHECK-NEXT:  toFunction`q`;
// CHECK-NEXT:            ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:81:9: error: ft: tag function parameter #1 type mismatch: cannot assign mixed to number
// CHECK-NEXT:  toRest`q`;
// CHECK-NEXT:        ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:92:3: error: ft: tag function expects 2 arguments, but 1 supplied
// CHECK-NEXT:  one`q`;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:93:3: error: ft: tag function expects at most 2 arguments, but 3 supplied
// CHECK-NEXT:  one`${1}${2}`;
// CHECK-NEXT:  ^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:94:9: error: ft: tag function parameter 'x' type mismatch: cannot assign "a" to number
// CHECK-NEXT:  one`${'a'}`;
// CHECK-NEXT:        ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:95:10: error: ft: tag function parameter 'n' type mismatch: cannot assign true to number
// CHECK-NEXT:  c.ok`${true}`;
// CHECK-NEXT:         ^~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:96:14: error: ft: tag function parameter 'x' type mismatch: cannot assign "a" to number
// CHECK-NEXT:  Callable`${'a'}`;
// CHECK-NEXT:             ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:97:3: error: ft: tag function expects at most 2 arguments, but 3 supplied
// CHECK-NEXT:  optional`${1}${2}`;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:98:14: error: ft: tag function parameter #3 type mismatch: cannot assign "a" to number
// CHECK-NEXT:  rest`${1}${'a'}`;
// CHECK-NEXT:             ^~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:99:3: error: ft: tag function expects at most 0 arguments, but 1 supplied
// CHECK-NEXT:  none`q`;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:101:7: error: ft: incompatible initialization type: cannot assign string to number
// CHECK-NEXT:  let n: number = one`${1}`;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:103:9: error: ft: incompatible binary operation: - cannot be applied to 1 and "a"
// CHECK-NEXT:  one`${1 - 'a'}`;
// CHECK-NEXT:        ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:104:5: error: ft: property unknown not defined in class C
// CHECK-NEXT:  c.unknown`${1 - 'a'}`;
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:104:15: error: ft: incompatible binary operation: - cannot be applied to 1 and "a"
// CHECK-NEXT:  c.unknown`${1 - 'a'}`;
// CHECK-NEXT:              ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:115:3: error: ft: callee is not a function
// CHECK-NEXT:  n`q`;
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}tagged-template-error.js:116:3: error: ft: callee is not a function
// CHECK-NEXT:  n`${1 - 'a'}`;
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}tagged-template-error.js:116:7: error: ft: incompatible binary operation: - cannot be applied to 1 and "a"
// CHECK-NEXT:  n`${1 - 'a'}`;
// CHECK-NEXT:      ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:117:3: error: ft: callee is not a function
// CHECK-NEXT:  C`q`;
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}tagged-template-error.js:118:3: error: ft: overloaded SH_call method not supported
// CHECK-NEXT:  OverloadedCallable`q`;
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}tagged-template-error.js:119:3: error: ft: callee is not a function
// CHECK-NEXT:  union`q`;
// CHECK-NEXT:  ^~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:120:3: error: ft: callee is not a function
// CHECK-NEXT:  nullable`q`;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:121:3: error: ft: callee is not a function
// CHECK-NEXT:  tuple.length`q`;
// CHECK-NEXT:  ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:122:3: error: ft: 'this' type mismatch
// CHECK-NEXT:  fnThis`q`;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:131:3: error: ft: invalid use of generic function outside of call
// CHECK-NEXT:  generic`${1}`;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:132:5: error: ft: generic method generic cannot be referenced outside a call expression
// CHECK-NEXT:  c.generic`${1}`;
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:133:5: error: ft: overloaded method over cannot be referenced outside a call expression
// CHECK-NEXT:  c.over`${1}`;
// CHECK-NEXT:    ^~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:134:3: error: ft: a native function cannot be used as a template tag
// CHECK-NEXT:  native`q`;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}tagged-template-error.js:135:5: error: ft: named property access only allowed on objects, found function
// CHECK-NEXT:  f.call`q`;
// CHECK-NEXT:    ^~~~
// CHECK-NEXT:Emitted 40 errors. exiting.
