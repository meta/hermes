/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// A method of a large built-in object, which has a hidden class of its own (a
// single-owner class), is deleted and added again. Fails if the deleted method
// is still found, if another property is lost or gets the wrong value, or if
// the method is not found through an instance after it was added again.

function main() {
  function test(title, o, instance, name, other) {
    print(title);
    const method = o[name];
    const otherMethod = o[other];
    print(delete o[name]);
    print(Reflect.ownKeys(o).map(String).join(" "));
    print(name in o, typeof instance[name], instance[other] === otherMethod);
    o[name] = method;
    print(Reflect.ownKeys(o).map(String).join(" "));
    print(instance[name] === method, instance[other] === otherMethod);
  }

  test("Reflect", Reflect, Object.create(Reflect), "has", "set");
  print(Reflect.has({a: 1}, "a"));
  test("String.prototype", String.prototype, "", "trim", "slice");
  print(" ab ".trim(), "abc".slice(1));
}
main();

// The key lists are complete. Update them together with the count of the
// object's BuiltinObjectScope in lib/VM/JSLib/Reflect.cpp or String.cpp.

// CHECK-LABEL: Reflect
// CHECK-NEXT: true
// CHECK-NEXT: apply construct defineProperty deleteProperty get getOwnPropertyDescriptor getPrototypeOf isExtensible ownKeys preventExtensions set setPrototypeOf Symbol(Symbol.toStringTag)
// CHECK-NEXT: false undefined true
// CHECK-NEXT: apply construct defineProperty deleteProperty get getOwnPropertyDescriptor getPrototypeOf isExtensible ownKeys preventExtensions set setPrototypeOf has Symbol(Symbol.toStringTag)
// CHECK-NEXT: true true
// CHECK-NEXT: true
// CHECK-NEXT: String.prototype
// CHECK-NEXT: true
// CHECK-NEXT: length constructor toString at valueOf charCodeAt codePointAt concat substring toLowerCase toLocaleLowerCase toUpperCase toLocaleUpperCase substr localeCompare normalize repeat trimStart trimEnd trimLeft trimRight matchAll replaceAll match padEnd padStart replace search charAt endsWith slice split includes indexOf lastIndexOf startsWith isWellFormed toWellFormed Symbol(Symbol.iterator)
// CHECK-NEXT: false undefined true
// CHECK-NEXT: length constructor toString at valueOf charCodeAt codePointAt concat substring toLowerCase toLocaleLowerCase toUpperCase toLocaleUpperCase substr localeCompare normalize repeat trimStart trimEnd trimLeft trimRight matchAll replaceAll match padEnd padStart replace search charAt endsWith slice split includes indexOf lastIndexOf startsWith isWellFormed toWellFormed trim Symbol(Symbol.iterator)
// CHECK-NEXT: true true
// CHECK-NEXT: ab bc
