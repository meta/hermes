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

// The load of a compound assignment, a logical assignment or an update of a
// super property passes the receiver as `this` to a getter, like the store does
// to a setter (ES2024 13.15.2, 13.4 and 10.1.8.1).
// See also test/BCGen/HBC/Direct/super-compound-receiver.js for -Od.

"use strict";

var log = [];
var symbol = Symbol("symbol");

function accessors(proto) {
  function define(key, field) {
    Object.defineProperty(proto, key, {
      get: function () {
        log.push("get " + this.name);
        return this[field];
      },
      set: function (v) {
        log.push("set " + this.name + " " + String(v));
        this[field] = v;
      },
    });
  }
  define("x", "x_");
  define(symbol, "s_");
  define(0, "e_");
  return proto;
}

function check(name, result) {
  print(name + ":", log.join(), "->", result);
  log = [];
}

// The values that a getter would read from the prototype are all wrong.
var proto = accessors({ name: "proto", x_: "bad", s_: "bad", e_: "bad" });

function make(methods) {
  Object.setPrototypeOf(methods, proto);
  methods.name = "obj";
  methods.x_ = 10;
  methods.s_ = 20;
  methods.e_ = 30;
  return methods;
}

// Object literal methods.
var obj = make({
  add() {
    return (super.x += 1);
  },
  addComputed(key) {
    return (super[key] += 1);
  },
  addElement() {
    return (super[0] += 1);
  },
  and() {
    return (super.x &&= 7);
  },
  or() {
    return (super.x ||= 8);
  },
  orStore() {
    this.x_ = 0;
    return (super.x ||= 8);
  },
  nullish() {
    return (super.x ??= 9);
  },
  nullishStore() {
    this.x_ = null;
    return (super.x ??= 9);
  },
  prefix() {
    return ++super.x;
  },
  postfix() {
    return super.x--;
  },
  prefixComputed(key) {
    return --super[key];
  },
  postfixComputed(key) {
    return super[key]++;
  },
  arrow() {
    return (() => (() => super.x++)())();
  },
  *generator() {
    super.x += yield 1;
    return super.x;
  },
  get accessor() {
    return (super.x += 1);
  },
});
check("add", obj.add());
// CHECK-LABEL: add: get obj,set obj 11 -> 11
check("computed", obj.addComputed("x"));
// CHECK-NEXT: computed: get obj,set obj 12 -> 12
check("symbol", obj.addComputed(symbol));
// CHECK-NEXT: symbol: get obj,set obj 21 -> 21
check("element", obj.addElement());
// CHECK-NEXT: element: get obj,set obj 31 -> 31
check("and", obj.and());
// CHECK-NEXT: and: get obj,set obj 7 -> 7
check("or", obj.or());
// CHECK-NEXT: or: get obj -> 7
check("or store", obj.orStore());
// CHECK-NEXT: or store: get obj,set obj 8 -> 8
check("nullish", obj.nullish());
// CHECK-NEXT: nullish: get obj -> 8
check("nullish store", obj.nullishStore());
// CHECK-NEXT: nullish store: get obj,set obj 9 -> 9
check("prefix", obj.prefix());
// CHECK-NEXT: prefix: get obj,set obj 10 -> 10
check("postfix", obj.postfix());
// CHECK-NEXT: postfix: get obj,set obj 9 -> 10
check("prefix computed", obj.prefixComputed("x"));
// CHECK-NEXT: prefix computed: get obj,set obj 8 -> 8
check("postfix computed", obj.postfixComputed("x"));
// CHECK-NEXT: postfix computed: get obj,set obj 9 -> 8
check("arrow", obj.arrow());
// CHECK-NEXT: arrow: get obj,set obj 10 -> 9
var generator = obj.generator();
generator.next();
check("generator", generator.next(5).value);
// CHECK-NEXT: generator: get obj,set obj 15,get obj -> 15
check("accessor", obj.accessor);
// CHECK-NEXT: accessor: get obj,set obj 16 -> 16

// The receiver is not the object the method was defined on.
var other = { name: "other", x_: 1 };
check("other receiver", obj.add.call(other));
// CHECK-NEXT: other receiver: get other,set other 2 -> 2
check("receiver fields", other.x_ + " " + obj.x_ + " " + proto.x_);
// CHECK-NEXT: receiver fields:  -> 2 16 bad

// Classes.
class Base {}
accessors(Base.prototype);
accessors(Base);
class Derived extends Base {
  name = "derived";
  x_ = 1;
  field = super.x++;
  constructor(early) {
    if (early) super.x++;
    super();
    super.x += 1;
  }
  method() {
    return ++super.x;
  }
  static x_ = 5;
  static method() {
    return (super.x += 1);
  }
}
var derived = new Derived(false);
check("constructor", derived.field);
// CHECK-NEXT: constructor: get derived,set derived 2,get derived,set derived 3 -> 1
check("method", derived.method());
// CHECK-NEXT: method: get derived,set derived 4 -> 4
check("static method", Derived.method());
// CHECK-NEXT: static method: get Derived,set Derived 6 -> 6
try {
  new Derived(true);
} catch (e) {
  check("before super()", e.name);
}
// CHECK-NEXT: before super(): -> ReferenceError

// A primitive receiver is not converted in strict mode.
var receiverType = {
  __proto__: {
    get x() {
      log.push("get " + typeof this);
      return 1;
    },
    set x(v) {
      log.push("set " + typeof this);
    },
  },
  method() {
    return (super.x += 1);
  },
};
check("primitive", receiverType.method.call(5));
// CHECK-NEXT: primitive: get number,set number -> 2

// A proxy as the prototype gets the receiver too.
var proxied = {
  __proto__: new Proxy(
    {},
    {
      get(target, key, receiver) {
        log.push("get " + receiver.name);
        return 1;
      },
      set(target, key, value, receiver) {
        log.push("set " + receiver.name);
        return true;
      },
    }
  ),
  name: "proxied",
  method() {
    return super.x++;
  },
};
check("proxy", proxied.method());
// CHECK-NEXT: proxy: get proxied,set proxied -> 1

// A home object with a null prototype throws a TypeError.
var nullProto = {
  __proto__: null,
  method() {
    super.x += 1;
  },
};
try {
  nullProto.method();
  print("nullProto: no throw");
} catch (e) {
  print("nullProto: " + e.name);
}
// CHECK-NEXT: nullProto: TypeError
