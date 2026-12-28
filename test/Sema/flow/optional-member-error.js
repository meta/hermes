/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -w -ferror-limit=0 -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// An optional member expression reads a property, so it cannot read members
// that typed mode does not store as properties of the object.

class Base {
  static inherited: number = 1;
  @Hermes.final inheritedMethod(): void {}
}
class C extends Base {
  static field: number = 1;
  static method(): void {}
  @Hermes.final static get getter(): number { return 1; }
  next: ?C = null;
  @Hermes.final method(): void {}
  @Hermes.final get getter(): number { return 1; }
  @Hermes.final set setter(v: number) {}
  @Hermes.final generic<T>(x: T): T { return x; }
  @Hermes.final @Hermes.overload overloaded(x: number): void {}
  @Hermes.final @Hermes.overload overloaded(x: string): void {}
  #x: ?C = null;
  checkPrivate(c: C): void {
    // A private name mid-chain reports the private-name error and continues as any.
    c?.#x.method;
  }
}

class List extends Array<C> {
  constructor() {
    super(1);
  }
}

(function instance(c: C, optional: ?C) {
  c?.method;
  c?.getter;
  c?.setter;
  c?.generic;
  c?.overloaded;
  c?.inheritedMethod;
  c?.['method'];
  optional?.method;
  typeof optional?.method;
  (optional?.method)();
  (optional?.method)`a`;
  C.prototype?.method;
  const key = 'method';
  c?.[key];
});

// Computed keys whose type has a single value.
class Keys {
  @Hermes.final true(): void {}
  @Hermes.final false(): void {}
  @Hermes.final null(): void {}
  @Hermes.final undefined(): void {}
}
(function keys(k: Keys, o: {true: C}) {
  const yes = true;
  k?.[yes];
  k?.[false];
  k?.[null];
  k?.[undefined];
  o?.[true].method;
});

(function statics() {
  C?.field;
  C?.method;
  C?.getter;
  C?.inherited;
});

(function arrays(a: number[], t: [number, C], optional: ?[number]) {
  a?.push;
  a?.map;
  t?.length;
  t?.['length'];
  optional?.length;
});

(function arraySubclass(list: List) {
  list?.push;
  list?.map;
  list?.[0].method;
});

(function unions(u: C | {method: number}, v: string | [number]) {
  u?.method;
  v?.length;
});

// The rest of a chain.
(function chains(
  c: C,
  a: C[],
  t: [number, C],
  o: {c: ?C},
  numeric: {'0': C},
  i: number,
  j: 0 | 1,
  d: {[string]: C},
  u: {c: number} | {c: C},
) {
  c?.next.method;
  c?.next?.next?.method;
  c.next?.next.next.method;
  a?.[0].method;
  a?.['0'].method;
  a?.[i].method;
  a?.[j].method;
  t?.[1].method;
  t?.['1'].method;
  o?.c.method;
  numeric?.[0].method;
  d?.key.method;
  d?.['key'].method;
  u?.c.method;
  C?.prototype.method;
  // Only one error per chain.
  c?.method.method;
  // Deleting an optional member reports only the delete error.
  delete c?.method;
});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}optional-member-error.js:31:8: error: ft: private name access not supported in optional member expressions
// CHECK-NEXT:    c?.#x.method;
// CHECK-NEXT:       ^~
// CHECK-NEXT:{{.*}}optional-member-error.js:42:6: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.method;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:43:6: error: ft: property getter is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.getter;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:44:6: error: ft: property setter is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.setter;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:45:6: error: ft: property generic is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.generic;
// CHECK-NEXT:     ^~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:46:6: error: ft: property overloaded is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.overloaded;
// CHECK-NEXT:     ^~~~~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:47:6: error: ft: property inheritedMethod is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.inheritedMethod;
// CHECK-NEXT:     ^~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:48:7: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.['method'];
// CHECK-NEXT:      ^~~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:49:13: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  optional?.method;
// CHECK-NEXT:            ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:50:20: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  typeof optional?.method;
// CHECK-NEXT:                   ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:51:14: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  (optional?.method)();
// CHECK-NEXT:             ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:52:14: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  (optional?.method)`a`;
// CHECK-NEXT:             ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:53:16: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  C.prototype?.method;
// CHECK-NEXT:               ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:55:7: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.[key];
// CHECK-NEXT:      ^~~
// CHECK-NEXT:{{.*}}optional-member-error.js:67:7: error: ft: property true is not stored on the object, optional access not supported
// CHECK-NEXT:  k?.[yes];
// CHECK-NEXT:      ^~~
// CHECK-NEXT:{{.*}}optional-member-error.js:68:7: error: ft: property false is not stored on the object, optional access not supported
// CHECK-NEXT:  k?.[false];
// CHECK-NEXT:      ^~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:69:7: error: ft: property null is not stored on the object, optional access not supported
// CHECK-NEXT:  k?.[null];
// CHECK-NEXT:      ^~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:70:7: error: ft: property undefined is not stored on the object, optional access not supported
// CHECK-NEXT:  k?.[undefined];
// CHECK-NEXT:      ^~~~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:71:13: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  o?.[true].method;
// CHECK-NEXT:            ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:75:6: error: ft: property field is not stored on the object, optional access not supported
// CHECK-NEXT:  C?.field;
// CHECK-NEXT:     ^~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:76:6: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  C?.method;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:77:6: error: ft: property getter is not stored on the object, optional access not supported
// CHECK-NEXT:  C?.getter;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:78:6: error: ft: property inherited is not stored on the object, optional access not supported
// CHECK-NEXT:  C?.inherited;
// CHECK-NEXT:     ^~~~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:82:6: error: ft: property push is not stored on the object, optional access not supported
// CHECK-NEXT:  a?.push;
// CHECK-NEXT:     ^~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:83:6: error: ft: property map is not stored on the object, optional access not supported
// CHECK-NEXT:  a?.map;
// CHECK-NEXT:     ^~~
// CHECK-NEXT:{{.*}}optional-member-error.js:84:6: error: ft: property length is not stored on the object, optional access not supported
// CHECK-NEXT:  t?.length;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:85:7: error: ft: property length is not stored on the object, optional access not supported
// CHECK-NEXT:  t?.['length'];
// CHECK-NEXT:      ^~~~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:86:13: error: ft: property length is not stored on the object, optional access not supported
// CHECK-NEXT:  optional?.length;
// CHECK-NEXT:            ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:90:9: error: ft: property push is not stored on the object, optional access not supported
// CHECK-NEXT:  list?.push;
// CHECK-NEXT:        ^~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:91:9: error: ft: property map is not stored on the object, optional access not supported
// CHECK-NEXT:  list?.map;
// CHECK-NEXT:        ^~~
// CHECK-NEXT:{{.*}}optional-member-error.js:92:13: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  list?.[0].method;
// CHECK-NEXT:            ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:96:6: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  u?.method;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:97:6: error: ft: property length is not stored on the object, optional access not supported
// CHECK-NEXT:  v?.length;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:112:11: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.next.method;
// CHECK-NEXT:          ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:113:18: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.next?.next?.method;
// CHECK-NEXT:                 ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:114:21: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c.next?.next.next.method;
// CHECK-NEXT:                    ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:115:10: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  a?.[0].method;
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:116:12: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  a?.['0'].method;
// CHECK-NEXT:           ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:117:10: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  a?.[i].method;
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:118:10: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  a?.[j].method;
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:119:10: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  t?.[1].method;
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:120:12: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  t?.['1'].method;
// CHECK-NEXT:           ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:121:8: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  o?.c.method;
// CHECK-NEXT:       ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:122:16: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  numeric?.[0].method;
// CHECK-NEXT:               ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:123:10: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  d?.key.method;
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:124:14: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  d?.['key'].method;
// CHECK-NEXT:             ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:125:8: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  u?.c.method;
// CHECK-NEXT:       ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:126:16: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  C?.prototype.method;
// CHECK-NEXT:               ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:128:6: error: ft: property method is not stored on the object, optional access not supported
// CHECK-NEXT:  c?.method.method;
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}optional-member-error.js:130:3: error: ft: cannot delete property of typed object
// CHECK-NEXT:  delete c?.method;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 50 errors. exiting.
