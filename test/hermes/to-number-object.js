/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Checks ToNumber of an object, for every type of primitive that it converts to
// and every kind of value that its @@toPrimitive can have.

// ToNumber of `o`, or the name of the error it throws.
function n(o) {
  try {
    return String(Number.prototype.toString.call(+o));
  } catch (e) {
    return e.name;
  }
}
// An object whose valueOf returns `v`.
function v(v) {
  return {valueOf: () => v};
}
// An object with `method` as its @@toPrimitive, whose valueOf returns 1.
function tp(method) {
  return {[Symbol.toPrimitive]: method, valueOf: () => 1};
}

// The primitive is converted by its type.
print("number", n(v(7)), 1 / +v(-0));
// CHECK: number 7 -Infinity
print("string", n(v(" 0x10 ")), n(v("1" + 2)), n(v("")), n(v("z")));
// CHECK-NEXT: string 16 12 0 NaN
print("other", n(v(true)), n(v(false)), n(v(null)), n(v(undefined)));
// CHECK-NEXT: other 1 0 0 NaN
print("throws", n(v(5n)), n(v(Symbol("s"))));
// CHECK-NEXT: throws TypeError TypeError
// valueOf returns an object, so toString is used.
print("toString", n({valueOf: () => ({}), toString: () => "8"}), n([9]));
// CHECK-NEXT: toString 8 9
print("neither", n({valueOf: () => ({}), toString: 1}));
// CHECK-NEXT: neither TypeError

// @@toPrimitive is used if it is callable, ignored if it is undefined or null,
// and an error otherwise.
print("method", n(tp(h => (h === "number" ? "3" : 4))), n(tp(() => null)));
// CHECK-NEXT: method 3 0
print("method-object", n(tp(() => ({}))));
// CHECK-NEXT: method-object TypeError
print("no-method", n(tp(undefined)), n(tp(null)));
// CHECK-NEXT: no-method 1 1
print("bad-method", n(tp(1)), n(tp("s")), n(tp({})), n(tp(false)));
// CHECK-NEXT: bad-method TypeError TypeError TypeError TypeError

// The receiver of an inherited getter, and of the method it returns, is the
// object being converted.
var obj;
class A {
  get [Symbol.toPrimitive]() {
    var self = this;
    return function (hint) {
      return self === obj && this === obj && hint === "number" ? 6 : 0;
    };
  }
}
class B extends A {}
obj = new B();
print("getter", n(obj));
// CHECK-NEXT: getter 6
print("getter-throws", n({
  get [Symbol.toPrimitive]() {
    throw new RangeError();
  },
}));
// CHECK-NEXT: getter-throws RangeError

// An accessor without a getter gives an undefined method, so the conversion
// uses valueOf, both own and inherited.
print("setter-only", n({set [Symbol.toPrimitive](x) {}, valueOf: () => 1}));
// CHECK-NEXT: setter-only 1
var setterOnlyChild = Object.create({set [Symbol.toPrimitive](x) {}});
setterOnlyChild.valueOf = () => 2;
print("setter-only-inherited", n(setterOnlyChild));
// CHECK-NEXT: setter-only-inherited 2

// A Proxy sees one [[Get]] of the symbol, then one of the method.
var keys = [];
var proxy = new Proxy({valueOf: () => 5}, {
  get(target, key, receiver) {
    keys.push(typeof key + " " + String(key) + " " + (receiver === proxy));
    return target[key];
  },
});
print("proxy", n(proxy), keys.join(", "));
// CHECK-NEXT: proxy 5 symbol Symbol(Symbol.toPrimitive) true, string valueOf true

// A Proxy without traps forwards the [[Get]] to its target, whose prototype has
// the getter. The receiver is still the Proxy.
obj = new Proxy(new B(), {});
print("proxy-getter", n(obj));
// CHECK-NEXT: proxy-getter 6
// The same for an object that inherits from the Proxy.
obj = Object.create(obj);
print("proxy-parent-getter", n(obj));
// CHECK-NEXT: proxy-parent-getter 6

var revoked = Proxy.revocable({valueOf: () => 1}, {});
print("before-revoke", n(revoked.proxy));
// CHECK-NEXT: before-revoke 1
revoked.revoke();
print("revoked", n(revoked.proxy), n(Object.create(revoked.proxy)));
// CHECK-NEXT: revoked TypeError TypeError

// The built-in methods. Date's depends on the hint, and Symbol's returns the
// symbol, which is not a number.
var date = new Date(5);
print("date", n(date), typeof (date + 1), date - 1);
// CHECK-NEXT: date 5 string 4
var sym = Symbol("s");
print("symbol", n(Object(sym)), {[sym]: 7}[Object(sym)]);
// CHECK-NEXT: symbol TypeError 7
