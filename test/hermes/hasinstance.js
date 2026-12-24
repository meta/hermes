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

// instanceof on a bound function uses the target's own @@hasInstance.
function Target() {}
Object.defineProperty(Target, Symbol.hasInstance, {
  value: function (v) {
    print('target hasInstance', this === Target);
    return v === 42;
  },
});
var BoundTarget = Target.bind();
print(42 instanceof BoundTarget, {} instanceof BoundTarget);
// CHECK: target hasInstance true
// CHECK: target hasInstance true
// CHECK: true false
print(42 instanceof BoundTarget.bind().bind());
// CHECK: target hasInstance true
// CHECK: true

// Without one, the bound target's prototype chain is checked.
function Plain() {}
var BoundPlain = Plain.bind().bind();
print(new Plain() instanceof BoundPlain, {} instanceof BoundPlain);
// CHECK: true false

// A long bind chain does not overflow the native stack. Reset each name so
// the "bound bound ..." names do not grow with the depth.
var deep = Plain;
for (var i = 0; i < 100000; ++i) {
  deep = deep.bind();
  Object.defineProperty(deep, 'name', {value: undefined});
}
print(new Plain() instanceof deep);
// CHECK: true

// An intermediate bound function's own @@hasInstance wins over the target's.
var Mid = Target.bind();
Object.defineProperty(Mid, Symbol.hasInstance, {
  value: function (v) {
    print('mid hasInstance', this === Mid);
    return true;
  },
});
print({} instanceof Mid.bind());
// CHECK: mid hasInstance true
// CHECK: true

function boundTargetWith(desc) {
  function F() {}
  Object.defineProperty(F, Symbol.hasInstance, desc);
  return F.bind();
}
function tryInstanceof(name, v, C) {
  try {
    print(name + ':', v instanceof C);
  } catch (e) {
    print(name + ':', e === 'thrown' ? e : e.constructor.name);
  }
}
tryInstanceof('non-callable handler', {}, boundTargetWith({value: 1}));
// CHECK: non-callable handler: TypeError
tryInstanceof(
  'throwing getter',
  {},
  boundTargetWith({
    get() {
      throw 'thrown';
    },
  }),
);
// CHECK: throwing getter: thrown
tryInstanceof(
  'throwing handler',
  {},
  boundTargetWith({
    value() {
      throw 'thrown';
    },
  }),
);
// CHECK: throwing handler: thrown
var nullHandler = boundTargetWith({value: null});
tryInstanceof('null handler, primitive', 1, nullHandler);
// CHECK: null handler, primitive: false
tryInstanceof('null handler, object', {}, nullHandler);
// CHECK: null handler, object: false

// A null or undefined handler on a bound target falls back to its prototype
// chain.
function NullF() {}
Object.defineProperty(NullF, Symbol.hasInstance, {value: null});
function UndefF() {}
Object.defineProperty(UndefF, Symbol.hasInstance, {value: undefined});
print(new NullF() instanceof NullF.bind(), new UndefF() instanceof UndefF.bind());
// CHECK: true true
print({} instanceof UndefF.bind());
// CHECK: false
