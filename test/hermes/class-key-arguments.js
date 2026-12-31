/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// `arguments` in the key of a class element is that of the function around the
// class, also after a field with an initializer, which has its own.

print("start");
// CHECK: start

function parameter(arguments) {
  return class {
    field = 1;
    [arguments]() {}
    #privateField = 1;
    static [arguments]() {}
    static staticField = 1;
    static [arguments + 2] = 1;
  };
}
let Class = parameter("key");
print(typeof Class.prototype.key, typeof Class.key, Class.key2);
// CHECK-NEXT: function function 1

function object() {
  return class {
    field = 1;
    [arguments[0]] = 1;
    static #privateField = 1;
    static [arguments[1]] = 1;
  };
}
Class = object("first", "second");
print(Object.keys(new Class()), Object.keys(Class));
// CHECK-NEXT: field,first second

function variable() {
  let arguments = "variable";
  return class {
    field = 1;
    static [arguments] = 1;
  };
}
print(Object.keys(variable("wrong")));
// CHECK-NEXT: variable

// There is no `arguments` in global code.
Class = class {
  field = 1;
  static [typeof arguments] = 1;
};
print(Object.keys(Class));
// CHECK-NEXT: undefined
