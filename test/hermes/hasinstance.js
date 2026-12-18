/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s


var C = {x: 2}
C[Symbol.hasInstance] = function(o) {
  // 'this' is C.
  // o is the object being tested for.
  print(this.x, o.isC);
  return o.isC;
}

print({isC:true} instanceof C);
// CHECK: 2 true
// CHECK: true

print({isC:false} instanceof C);
// CHECK: 2 false
// CHECK: false

// A null @@hasInstance is treated like undefined (GetMethod).
function NullHasInstance() {}
Object.defineProperty(NullHasInstance, Symbol.hasInstance, {value: null});
print(new NullHasInstance() instanceof NullHasInstance);
// CHECK: true
print({} instanceof NullHasInstance);
// CHECK: false
try {
  ({}) instanceof {[Symbol.hasInstance]: null};
} catch (e) {
  print(e.constructor.name);
}
// CHECK: TypeError
