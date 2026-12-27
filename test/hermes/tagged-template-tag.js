/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// How the tag of a tagged template is evaluated: which function is called, with
// which `this`, and in which order. The template object itself is covered by
// tagged-template.js.
// See also test/BCGen/HBC/Direct/tagged-template-tag.js for -Od.

"use strict";

function attempt(name, f) {
  try {
    print(name, f());
  } catch (e) {
    print(name, e.name);
  }
}

var log = [];
function trace(name, value) {
  log.push(name);
  return value;
}

print("super in object literals");
// CHECK-LABEL: super in object literals
var proto = {
  id: "proto",
  t(strings, ...subs) {
    return [this.id, strings.raw.join("_"), ...subs].join(" ");
  },
  get getter() {
    var id = this.id;
    return function (strings) {
      return id + this.id + strings[0];
    };
  },
  returnsTag(strings) {
    var prefix = this.id + strings[0];
    return function (strings) {
      return prefix + strings[0] + this;
    };
  },
  Ctor(strings) {
    return function (x) {
      this.x = strings[0] + x;
    };
  },
};
var obj = {
  __proto__: proto,
  id: "obj",
  t() {
    return "own method";
  },
  dot() {
    return super.t`a${1}\n${2}b`;
  },
  computed() {
    return super["t"]`a${1}`;
  },
  viaGetter() {
    return super.getter`x`;
  },
  parens() {
    return (super.t)`x`;
  },
  notReference() {
    return (0, super.t)`x`;
  },
  chained() {
    return super.returnsTag`a``b`;
  },
  construct() {
    return new super.Ctor`a`(1).x;
  },
  nested() {
    return super.t`${super.t`in`}`;
  },
  arrow() {
    return (() => () => super.t`x`)()();
  },
  param(x = super.t`x`) {
    return x;
  },
  get accessor() {
    return super.t`x`;
  },
  set accessor(v) {
    print("set accessor", super.t`${v}`);
  },
  *generator() {
    yield super.t`${yield}`;
  },
  async asyncMethod() {
    return super.t`${await 1}`;
  },
  missing() {
    return super.missing`${trace("substitution")}`;
  },
};
print(obj.dot());
// CHECK-NEXT: obj a_\n_b 1 2
print(obj.computed());
// CHECK-NEXT: obj a_ 1
print(obj.viaGetter());
// CHECK-NEXT: objobjx
print(obj.parens());
// CHECK-NEXT: obj x
attempt("notReference", () => obj.notReference());
// CHECK-NEXT: notReference TypeError
print(obj.chained());
// CHECK-NEXT: objabundefined
print(obj.construct());
// CHECK-NEXT: a1
print(obj.nested());
// CHECK-NEXT: obj _ obj in
print(obj.arrow());
// CHECK-NEXT: obj x
print(obj.param());
// CHECK-NEXT: obj x
print(obj.accessor);
// CHECK-NEXT: obj x
obj.accessor = 3;
// CHECK-NEXT: set accessor obj _ 3
var gen = obj.generator();
gen.next();
print(gen.next(4).value);
// CHECK-NEXT: obj _ 4
obj.asyncMethod().then((v) => print("async", v));
// The check that the tag is callable comes after the substitutions.
attempt("missing", () => obj.missing());
// CHECK-NEXT: missing TypeError
print(log.join());
// CHECK-NEXT: substitution
print(obj.dot.call({ id: "other" }));
// CHECK-NEXT: other a_\n_b 1 2

print("super in classes");
// CHECK-LABEL: super in classes
class Base {
  id = "instance";
  t(strings, ...subs) {
    return [this.id, strings.join("_"), ...subs].join(" ");
  }
  static t(strings) {
    return this.name + " static " + strings[0];
  }
}
class Derived extends Base {
  field = super.t`field`;
  static staticField = super.t`field`;
  static {
    print(super.t`block`);
    // CHECK-NEXT: Derived static block
  }
  constructor(mode) {
    if (mode === "dot") super.t`x`;
    if (mode === "key") super[trace("key", "t")]`x`;
    if (mode === "substitution") super.t`${super()}`;
    var arrow = () => super.t`arrow`;
    if (mode === "arrow") arrow();
    super();
    print(super.t`constructor`);
    print(arrow());
  }
  t() {
    return "own method";
  }
  method() {
    return super.t`method`;
  }
  static staticMethod() {
    return super.t`method`;
  }
}
var derived = new Derived();
// CHECK-NEXT: instance constructor
// CHECK-NEXT: instance arrow
print(derived.field);
// CHECK-NEXT: instance field
print(derived.method());
// CHECK-NEXT: instance method
print(Derived.staticField);
// CHECK-NEXT: Derived static field
print(Derived.staticMethod());
// CHECK-NEXT: Derived static method

// `this` is read first, so nothing else is evaluated before super().
log = [];
attempt("dot", () => new Derived("dot"));
// CHECK-NEXT: dot ReferenceError
attempt("key", () => new Derived("key"));
// CHECK-NEXT: key ReferenceError
attempt("substitution", () => new Derived("substitution"));
// CHECK-NEXT: substitution ReferenceError
attempt("arrow", () => new Derived("arrow"));
// CHECK-NEXT: arrow ReferenceError
print(log.length);
// CHECK-NEXT: 0

print("evaluation order");
// CHECK-LABEL: evaluation order
var ordered = {
  __proto__: {
    get t() {
      log.push("get");
      return () => log.push("call");
    },
  },
  method() {
    var key = { toString: () => trace("ToPropertyKey", "t") };
    super[trace("key", key)]`${trace("sub1")}${trace("sub2")}`;
  },
  changeProtoInSubstitution() {
    return super.t`${Object.setPrototypeOf(this, { t: () => "new" })}`;
  },
  changeProtoInKey() {
    return super[(Object.setPrototypeOf(this, { t: () => "newer" }), "t")]`x`;
  },
};
ordered.method();
print(log.join());
// CHECK-NEXT: key,ToPropertyKey,get,sub1,sub2,call
Object.setPrototypeOf(ordered, { t: () => "old" });
print(ordered.changeProtoInSubstitution());
// CHECK-NEXT: old
print(ordered.changeProtoInKey());
// CHECK-NEXT: newer

var tag = () => "old";
print(tag`${(tag = () => "new")}`);
// CHECK-NEXT: old

log = [];
var receiver = {
  get t() {
    log.push("get");
    return function () {
      return this === original;
    };
  },
};
var original = receiver;
print(receiver.t`${((receiver = null), trace("substitution"))}`, log.join());
// CHECK-NEXT: true get,substitution
log = [];
attempt("null receiver", () => receiver.t`${trace("substitution")}`);
// CHECK-NEXT: null receiver TypeError
print(log.length);
// CHECK-NEXT: 0

print("private names");
// CHECK-LABEL: private names
class Private {
  #field = function (strings) {
    return (this instanceof Private) + " " + strings[0];
  };
  #method(strings) {
    return (this instanceof Private) + " " + strings[0];
  }
  get #getter() {
    return this.#field;
  }
  static #static(strings) {
    return (this === Private) + " " + strings[0];
  }
  test() {
    print(this.#field`field`);
    print(this.#method`method`);
    print(this.#getter`getter`);
    print(Private.#static`static`);
    print((this?.#method)`optional`);
  }
}
new Private().test();
// CHECK-NEXT: true field
// CHECK-NEXT: true method
// CHECK-NEXT: true getter
// CHECK-NEXT: true static
// CHECK-NEXT: true optional

print("optional chains");
// CHECK-LABEL: optional chains
var outer = {
  t(strings) {
    return (this === outer) + " " + strings[0];
  },
  inner: {
    t(strings) {
      return (this === outer.inner) + " " + strings[0];
    },
  },
};
print((outer?.t)`a`);
// CHECK-NEXT: true a
print((outer?.["t"])`b`);
// CHECK-NEXT: true b
print((outer?.inner.t)`c`);
// CHECK-NEXT: true c
print((outer.inner?.t)`d`);
// CHECK-NEXT: true d
attempt("short circuit", () => (outer.missing?.t)`e`);
// CHECK-NEXT: short circuit TypeError

// CHECK-NEXT: async obj _ 1
