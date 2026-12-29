/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// Properties are added to large built-in objects, which have a hidden class of
// their own (a single-owner class). Every add replaces that class. Fails if an
// add loses or renames a property of the object, gives the new property the
// slot of another one, or if a read through an instance finds something else
// afterwards.

function main() {
  // Print the keys of `o`, and read the existing method `name` through
  // `instance`, in a loop so that the read is cached.
  function show(o, instance, name, expected) {
    let good = 0;
    for (let i = 0; i < 20; ++i) {
      if (instance[name] === expected && instance[name] === o[name])
        ++good;
    }
    const keys = Reflect.ownKeys(o);
    // The last key can be a symbol that was there before.
    const names = Object.getOwnPropertyNames(o);
    print(
        keys.length,
        String(keys[keys.length - 1]),
        names[names.length - 1],
        good);
  }

  // The computed put of `o[k]`.
  function put(o, k, v) {
    o[k] = v;
  }

  function test(title, o, instance, name) {
    const expected = o[name];
    print(title);
    show(o, instance, name, expected);
    o.zzz = 1;
    show(o, instance, name, expected);
    put(o, "zzy", 2);
    show(o, instance, name, expected);
    Object.defineProperty(o, "zzx", {value: 3});
    show(o, instance, name, expected);
    print(o.zzz, o.zzy, o.zzx, instance.zzz, instance.zzy, instance.zzx);
  }

  test("Array.prototype", Array.prototype, [], "push");
  test("RegExp", RegExp, Object.create(RegExp), "escape");
  test("Function.prototype", Function.prototype, function() {}, "call");
}
main();

// The first number of each group is the property count of the object, and the
// three after it are that count plus 1, 2 and 3. Update them together with the
// count of the object's BuiltinObjectScope in lib/VM/JSLib/Array.cpp,
// RegExp.cpp or Function.cpp.

// CHECK-LABEL: Array.prototype
// CHECK-NEXT: 42 Symbol(Symbol.unscopables) includes 20
// CHECK-NEXT: 43 Symbol(Symbol.unscopables) zzz 20
// CHECK-NEXT: 44 Symbol(Symbol.unscopables) zzy 20
// CHECK-NEXT: 45 Symbol(Symbol.unscopables) zzx 20
// CHECK-NEXT: 1 2 3 1 2 3
// CHECK-NEXT: RegExp
// CHECK-NEXT: 23 lastParen lastParen 20
// CHECK-NEXT: 24 zzz zzz 20
// CHECK-NEXT: 25 zzy zzy 20
// CHECK-NEXT: 26 zzx zzx 20
// CHECK-NEXT: 1 2 3 1 2 3
// CHECK-NEXT: Function.prototype
// CHECK-NEXT: 10 Symbol(Symbol.hasInstance) arguments 20
// CHECK-NEXT: 11 Symbol(Symbol.hasInstance) zzz 20
// CHECK-NEXT: 12 Symbol(Symbol.hasInstance) zzy 20
// CHECK-NEXT: 13 Symbol(Symbol.hasInstance) zzx 20
// CHECK-NEXT: 1 2 3 1 2 3
