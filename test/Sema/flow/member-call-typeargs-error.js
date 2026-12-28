/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -ferror-limit=0 -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// A member call with explicit type arguments is checked for every kind of
// receiver. See method-typeargs-error.js for class instances.

type Fn = (x: number) => number;

class C {
  static field: number = 1;
  static fn: Fn = (x: number): number => x;
  static method(x: number): number { return x; }
  @Hermes.final static #secret<T>(x: T): T { return x; }
  num: number = 1;
  method(x: number): number { return x; }
  @Hermes.final generic<T>(x: T): T { return x; }
  @Hermes.final bounded<T: number>(x: T): T { return x; }
  @Hermes.final #priv<T>(x: T): T { return x; }
}

// The member is not generic.
(function nonGeneric(
  o: {f: Fn, call: Fn},
  optional: ?{f: Fn, call: Fn},
  d: {[string]: Fn},
  u: {f: Fn} | {f: Fn, g: number},
  c: ?C,
  s: string,
  optionalString: ?string,
  literals: 'a' | 'b',
  n: number,
  optionalNumber: ?number,
  a: ?(number[]),
) {
  o.f<number>(1);
  o.f<number>('a');
  o.call<number>(1);
  optional.f<number>(1);
  optional.call<number>(1);
  d.f<number>(1);
  u.f<number>(1);
  c.method<number>(1);
  C.method<number>(1);
  C.fn<number>(1);
  C.prototype.method<number>(1);
  s.charAt<number>(1);
  optionalString.charAt<number>(1);
  literals.charAt<number>(1);
  n.toFixed<number>(1);
  optionalNumber.toFixed<number>(1);
  a.slice<number>(1);
});

// The member does not exist.
(function unknownMember(
  o: {f: Fn},
  optional: ?{f: Fn},
  u: {f: Fn} | {g: Fn},
  mixedUnion: C | string,
  c: ?C,
  s: string,
  n: number,
  b: boolean,
  m: mixed,
  f: Fn,
) {
  o.unknown<number>(1);
  optional.unknown<number>(1);
  u.f<number>(1);
  mixedUnion.generic<number>(1);
  c.unknown<number>(1);
  C.unknown<number>(1);
  s.unknown<number>(1);
  n.unknown<number>(1);
  b.toString<number>(1);
  m.unknown<number>(1);
  f.unknown<number>(1);
});

// The member is not a function.
(function notFunction(o: {f: number}, c: C, s: string) {
  o.f<number>(1);
  c.num<number>(1);
  C.field<number>(1);
  C.prototype<number>(1);
  s.length<number>(1);
});

// The call of a generic method is checked for a nullable object.
(function nullable(c: ?C) {
  c.generic<number>('a');
  c.generic<number>();
  c.generic<number, string>(1);
  // Failed inferred specialization reports the bound error without a follow-on
  // "callee is not a function" error.
  c.bounded('a');
});

// Private methods are only visible in their class.
class Other extends C {
  @Hermes.final static #secret<T>(x: T): T { return x; }
  @Hermes.final #priv<T>(x: T): T { return x; }
  static test(c: C): void {
    c.#priv<number>(1);
    C.#secret<number>(1);
    super.unknown<number>(1);
  }
  static testReceivers(a: any, s: string, o: {f: Fn}): void {
    a.#priv<number>(1);
    s.#priv<number>(1);
    o.#priv<number>(1);
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}member-call-typeargs-error.js:41:6: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  o.f<number>(1);
// CHECK-NEXT:     ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:42:6: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  o.f<number>('a');
// CHECK-NEXT:     ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:43:9: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  o.call<number>(1);
// CHECK-NEXT:        ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:44:13: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  optional.f<number>(1);
// CHECK-NEXT:            ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:45:16: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  optional.call<number>(1);
// CHECK-NEXT:               ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:46:6: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  d.f<number>(1);
// CHECK-NEXT:     ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:47:6: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  u.f<number>(1);
// CHECK-NEXT:     ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:48:11: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  c.method<number>(1);
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:49:11: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  C.method<number>(1);
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:50:7: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  C.fn<number>(1);
// CHECK-NEXT:      ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:51:21: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  C.prototype.method<number>(1);
// CHECK-NEXT:                    ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:52:11: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  s.charAt<number>(1);
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:53:24: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  optionalString.charAt<number>(1);
// CHECK-NEXT:                       ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:54:18: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  literals.charAt<number>(1);
// CHECK-NEXT:                 ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:55:12: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  n.toFixed<number>(1);
// CHECK-NEXT:           ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:56:25: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  optionalNumber.toFixed<number>(1);
// CHECK-NEXT:                        ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:57:10: error: ft: type arguments provided for non-generic method
// CHECK-NEXT:  a.slice<number>(1);
// CHECK-NEXT:         ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:73:5: error: ft: property unknown not defined in object
// CHECK-NEXT:  o.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:74:12: error: ft: property unknown not defined in object
// CHECK-NEXT:  optional.unknown<number>(1);
// CHECK-NEXT:           ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:75:5: error: ft: property 'f' is not present in all arms of the union
// CHECK-NEXT:  u.f<number>(1);
// CHECK-NEXT:    ^
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:76:14: error: ft: property 'generic' cannot be read on union with non-object arm string
// CHECK-NEXT:  mixedUnion.generic<number>(1);
// CHECK-NEXT:             ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:77:5: error: ft: property unknown not defined in class C
// CHECK-NEXT:  c.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:78:5: error: ft: static property unknown not defined in class C
// CHECK-NEXT:  C.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:79:5: error: ft: unknown string property
// CHECK-NEXT:  s.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:80:5: error: ft: unknown number property
// CHECK-NEXT:  n.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:81:5: error: ft: named property access only allowed on objects, found boolean
// CHECK-NEXT:  b.toString<number>(1);
// CHECK-NEXT:    ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:82:5: error: ft: named property access only allowed on objects, found mixed
// CHECK-NEXT:  m.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:83:5: error: ft: named property access only allowed on objects, found function Fn
// CHECK-NEXT:  f.unknown<number>(1);
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:88:3: error: ft: callee is not a function
// CHECK-NEXT:  o.f<number>(1);
// CHECK-NEXT:  ^~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:89:3: error: ft: callee is not a function
// CHECK-NEXT:  c.num<number>(1);
// CHECK-NEXT:  ^~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:90:3: error: ft: callee is not a function
// CHECK-NEXT:  C.field<number>(1);
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:91:3: error: ft: callee is not a function
// CHECK-NEXT:  C.prototype<number>(1);
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:92:3: error: ft: callee is not a function
// CHECK-NEXT:  s.length<number>(1);
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:97:21: error: ft: function parameter 'x' type mismatch: cannot assign "a" to number
// CHECK-NEXT:  c.generic<number>('a');
// CHECK-NEXT:                    ^~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:98:3: error: ft: function expects 1 arguments, but 0 supplied
// CHECK-NEXT:  c.generic<number>();
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:99:3: error: type argument mismatch, expected 1, found 2
// CHECK-NEXT:  c.generic<number, string>(1);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:102:3: error: ft: type argument for type parameter 'T' is incompatible with its bound
// CHECK-NEXT:  c.bounded('a');
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:110:7: error: ft: private field #priv not visible outside class C
// CHECK-NEXT:    c.#priv<number>(1);
// CHECK-NEXT:      ^~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:111:7: error: ft: private static #secret not visible outside class C
// CHECK-NEXT:    C.#secret<number>(1);
// CHECK-NEXT:      ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:112:11: error: ft: static property unknown not defined in class C
// CHECK-NEXT:    super.unknown<number>(1);
// CHECK-NEXT:          ^~~~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:115:7: error: ft: private name access only allowed on class instances, found any
// CHECK-NEXT:    a.#priv<number>(1);
// CHECK-NEXT:      ^~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:116:7: error: ft: private name access only allowed on class instances, found string
// CHECK-NEXT:    s.#priv<number>(1);
// CHECK-NEXT:      ^~~~~
// CHECK-NEXT:{{.*}}member-call-typeargs-error.js:117:7: error: ft: private name access only allowed on class instances, found object
// CHECK-NEXT:    o.#priv<number>(1);
// CHECK-NEXT:      ^~~~~
// CHECK-NEXT:Emitted 43 errors. exiting.
