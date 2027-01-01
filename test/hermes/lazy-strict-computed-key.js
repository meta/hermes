/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -lazy %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Od -lazy %s | %FileCheck %s --match-full-lines

// The key of a strict method isn't strict.

var package = 'm';
var static = 'n';

var obj = {
  [package]() {
    'use strict';
    return this;
  },
  get [static + 010]() {
    'use strict';
    return this.x;
  },
  x: 'getter',
};
print(obj.m.call(undefined));
// CHECK: undefined
print(obj.n8);
// CHECK-NEXT: getter

// A class is strict, also in loose code.
class C {
  ['a' + 1]() {
    return this;
  }
  static static() {
    return 'static';
  }
}
print(C.prototype.a1.call(undefined));
// CHECK-NEXT: undefined
print(C.static());
// CHECK-NEXT: static

function outer() {
  function strict() {
    'use strict';
    return this;
  }
  function loose(static) {
    return static;
  }
  return [strict(), loose(1)];
}
print(outer()[0], outer()[1]);
// CHECK-NEXT: undefined 1

// The name of a parameter is checked after the function turns out to be strict.
var paramName = {
  m(static) {
    'use strict';
  },
};
try {
  paramName.m();
} catch (e) {
  print(e.name, e.message);
}
// CHECK-NEXT: SyntaxError {{.*}}'static' is a reserved word in strict mode
