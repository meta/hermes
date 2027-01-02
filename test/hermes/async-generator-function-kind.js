/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// The runtime knows that a function is an async generator, though the compiler
// turns it into an ordinary function: it can't be constructed, and toString()
// shows what it is. All of this must be the same before and after a lazy
// function is compiled, so check each function twice, with a call in between.

function check(name, f) {
  for (var i = 0; i < 2; ++i) {
    var error = "constructed";
    try {
      new f();
    } catch (e) {
      error = e.name;
    }
    var desc = Object.getOwnPropertyDescriptor(f, "prototype");
    print(
      name,
      error,
      f.length,
      f.toString(),
      typeof desc.value,
      desc.writable,
      desc.enumerable,
      desc.configurable,
    );
    f({});
  }
}

async function* decl(a, b) {}
check("decl", decl);
// CHECK-LABEL: decl TypeError 2 async function *decl(a0, a1) { [bytecode] } object true false false
// CHECK-NEXT: decl TypeError 2 async function *decl(a0, a1) { [bytecode] } object true false false

check("expr", async function* (a) { yield a; });
// CHECK-NEXT: expr TypeError 1 async function *(a0) { [bytecode] } object true false false
// CHECK-NEXT: expr TypeError 1 async function *(a0) { [bytecode] } object true false false

check("named expr", async function* named() { yield 1; });
// CHECK-NEXT: named expr TypeError 0 async function *named() { [bytecode] } object true false false
// CHECK-NEXT: named expr TypeError 0 async function *named() { [bytecode] } object true false false

check("object method", {async *m(a, b, c) { yield 1; }}.m);
// CHECK-NEXT: object method TypeError 3 async function *m(a0, a1, a2) { [bytecode] } object true false false
// CHECK-NEXT: object method TypeError 3 async function *m(a0, a1, a2) { [bytecode] } object true false false

class C {
  async *method(a) { yield 1; }
  static async *staticMethod() { yield 1; }
  async *#priv(a, b) { yield 1; }
  static async *#staticPriv(a) { yield 1; }
  getPriv() { return this.#priv; }
  static getStaticPriv() { return C.#staticPriv; }
}
check("method", C.prototype.method);
// CHECK-NEXT: method TypeError 1 async function *method(a0) { [bytecode] } object true false false
// CHECK-NEXT: method TypeError 1 async function *method(a0) { [bytecode] } object true false false
check("static", C.staticMethod);
// CHECK-NEXT: static TypeError 0 async function *staticMethod() { [bytecode] } object true false false
// CHECK-NEXT: static TypeError 0 async function *staticMethod() { [bytecode] } object true false false
check("private", new C().getPriv());
// CHECK-NEXT: private TypeError 2 async function *#priv(a0, a1) { [bytecode] } object true false false
// CHECK-NEXT: private TypeError 2 async function *#priv(a0, a1) { [bytecode] } object true false false
check("static private", C.getStaticPriv());
// CHECK-NEXT: static private TypeError 1 async function *#staticPriv(a0) { [bytecode] } object true false false
// CHECK-NEXT: static private TypeError 1 async function *#staticPriv(a0) { [bytecode] } object true false false

// `length` stops at the first default value or rest parameter.
check("default", async function* ({a}, [b] = [], c) {});
// CHECK-NEXT: default TypeError 1 async function *(a0) { [bytecode] } object true false false
// CHECK-NEXT: default TypeError 1 async function *(a0) { [bytecode] } object true false false
check("rest", async function* (a, ...rest) {});
// CHECK-NEXT: rest TypeError 1 async function *(a0) { [bytecode] } object true false false
// CHECK-NEXT: rest TypeError 1 async function *(a0) { [bytecode] } object true false false

// The other kinds of functions are not affected.
print(new (function f() {})() instanceof Object);
// CHECK-NEXT: true
print((async function f() {}).toString());
// CHECK-NEXT: async function f() { [bytecode] }
print((function* f() {}).toString());
// CHECK-NEXT: function *f() { [bytecode] }

// The parameters and `arguments` still reach the body.
(async function () {
  async function* args(a, b = a + 1, ...rest) {
    yield [a, b, rest, arguments.length];
  }
  print(JSON.stringify((await args(1).next()).value));
  // CHECK-NEXT: [1,2,[],1]
  print(JSON.stringify((await args(1, 5, 6, 7).next()).value));
  // CHECK-NEXT: [1,5,[6,7],4]
})();
