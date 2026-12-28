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

// A store to super[key] evaluates the key before it reads the prototype of the
// home object (ES2024 13.3.7.1), so it uses a prototype set by the key.
// See also test/BCGen/HBC/Direct/super-computed-store.js for -Od.

"use strict";

var log = [];

function makeProto(name) {
  return {
    get x() {
      log.push(name + " get");
      return 10;
    },
    set x(v) {
      log.push(name + " set " + v);
    },
  };
}

// Calls method(key) with a home object whose prototype changes when key() is
// called.
function test(name, methods) {
  var home = methods;
  Object.setPrototypeOf(home, makeProto("old"));
  log = [];
  var result = home.method(function () {
    log.push("key");
    Object.setPrototypeOf(home, makeProto("new"));
    return "x";
  });
  print(name + ":", log.join(), "->", result);
}

test("assignment", {
  method(key) {
    return (super[key()] = 1);
  },
});
// CHECK-LABEL: assignment: key,new set 1 -> 1
test("arrow", {
  method(key) {
    return (() => (super[key()] = 1))();
  },
});
// CHECK-NEXT: arrow: key,new set 1 -> 1
test("compound", {
  method(key) {
    return (super[key()] += 1);
  },
});
// CHECK-NEXT: compound: key,new get,new set 11 -> 11
test("logical and", {
  method(key) {
    return (super[key()] &&= 1);
  },
});
// CHECK-NEXT: logical and: key,new get,new set 1 -> 1
test("logical or", {
  method(key) {
    return (super[key()] ||= 1);
  },
});
// CHECK-NEXT: logical or: key,new get -> 10
test("prefix", {
  method(key) {
    return ++super[key()];
  },
});
// CHECK-NEXT: prefix: key,new get,new set 11 -> 11
test("postfix", {
  method(key) {
    return super[key()]--;
  },
});
// CHECK-NEXT: postfix: key,new get,new set 9 -> 10
test("array pattern", {
  method(key) {
    [super[key()]] = [1];
  },
});
// CHECK-NEXT: array pattern: key,new set 1 -> undefined
test("array pattern default", {
  method(key) {
    [super[key()] = 2] = [];
  },
});
// CHECK-NEXT: array pattern default: key,new set 2 -> undefined
test("array pattern rest", {
  method(key) {
    [...super[key()]] = [1, 2];
  },
});
// CHECK-NEXT: array pattern rest: key,new set 1,2 -> undefined
test("object pattern", {
  method(key) {
    ({ a: super[key()] } = { a: 1 });
  },
});
// CHECK-NEXT: object pattern: key,new set 1 -> undefined
test("object pattern rest", {
  method(key) {
    ({ ...super[key()] } = { a: 1 });
  },
});
// CHECK-NEXT: object pattern rest: key,new set [object Object] -> undefined
test("for-of", {
  method(key) {
    for (super[key()] of [1]);
  },
});
// CHECK-NEXT: for-of: key,new set 1 -> undefined
test("for-in", {
  method(key) {
    for (super[key()] in { a: 1 });
  },
});
// CHECK-NEXT: for-in: key,new set a -> undefined

// The prototype is read before the right-hand side is evaluated. (V8 reads it
// later and uses the new setter.)
test("right-hand side", {
  method(key) {
    super.x = key();
  },
});
// CHECK-NEXT: right-hand side: key,old set x -> undefined
test("computed right-hand side", {
  method(key) {
    super["x"] = key();
  },
});
// CHECK-NEXT: computed right-hand side: key,old set x -> undefined

// Classes, static and not.
class Base {}
class Derived extends Base {
  constructor(key) {
    // `this` is read before the key is evaluated.
    if (key) super[key()] = 1;
    super();
  }
  method(key) {
    super[key()] = 1;
  }
  static method(key) {
    super[key()] = 1;
  }
}
function keyFor(object) {
  return function () {
    log.push("key");
    Object.setPrototypeOf(object, makeProto("new"));
    return "x";
  };
}
log = [];
new Derived().method(keyFor(Derived.prototype));
print("method:", log.join());
// CHECK-NEXT: method: key,new set 1
log = [];
try {
  new Derived(keyFor(Derived.prototype));
} catch (e) {
  print("constructor:", e.name, log.length);
}
// CHECK-NEXT: constructor: ReferenceError 0
log = [];
Derived.method(keyFor(Derived));
print("static method:", log.join());
// CHECK-NEXT: static method: key,new set 1
