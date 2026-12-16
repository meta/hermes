/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -target=HBC -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s
"use strict";

function printCallee() {
  print(arguments.callee);
}
function printCaller() {
  print(arguments.caller);
}
function leak() {
  return arguments;
}

print('callee/caller');
// CHECK-LABEL: callee/caller
try { printCallee() } catch(e) { print(e.name) }
// CHECK-NEXT: TypeError
// ES2017 removed the strict arguments.caller property.
try { printCaller() } catch(e) { print(e.name) }
// CHECK-NEXT: undefined
print(leak().hasOwnProperty('caller'));
// CHECK-NEXT: false
try { print(leak().callee); } catch(e) { print(e.name) }
// CHECK-NEXT: TypeError

// %ThrowTypeError% is not extensible, and its length and name are
// non-configurable.
var throwTypeError = Object.getOwnPropertyDescriptor(leak(), 'callee').get;
print(Object.isExtensible(throwTypeError));
// CHECK-NEXT: false
print(JSON.stringify(Object.getOwnPropertyDescriptor(throwTypeError, 'name')));
// CHECK-NEXT: {"value":"","writable":false,"enumerable":false,"configurable":false}
print(JSON.stringify(Object.getOwnPropertyDescriptor(throwTypeError, 'length')));
// CHECK-NEXT: {"value":0,"writable":false,"enumerable":false,"configurable":false}
print(throwTypeError === Object.getOwnPropertyDescriptor(Function.prototype, 'caller').get);
// CHECK-NEXT: true
