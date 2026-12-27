/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -direct-eval=0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -direct-eval=0 -lazy %s | %FileCheck --match-full-lines %s

function expectSyntaxError(label, code) {
  try {
    eval(code);
    print(label, 'NO ERROR');
  } catch (e) {
    print(label, e.name + ': ' + e.message);
  }
}

expectSyntaxError('new-super-args', 'new super({}, {})');
// CHECK: new-super-args SyntaxError: 1:5:cannot use 'new' with 'super()'

expectSyntaxError('new-super-empty', 'new super()');
// CHECK-NEXT: new-super-empty SyntaxError: 1:5:cannot use 'new' with 'super()'

expectSyntaxError('new-new-super', 'new new super()');
// CHECK-NEXT: new-new-super SyntaxError: 1:9:cannot use 'new' with 'super()'

expectSyntaxError('new-super-in-ctor', 'class B extends Object { constructor() { new super(); } }');
// CHECK-NEXT: new-super-in-ctor SyntaxError: 1:46:cannot use 'new' with 'super()'

expectSyntaxError('new-import', "new import('foo')");
// CHECK-NEXT: new-import SyntaxError: 1:5:cannot use 'new' with 'import()'

expectSyntaxError('new-new-import', "new new import('foo')");
// CHECK-NEXT: new-new-import SyntaxError: 1:9:cannot use 'new' with 'import()'

// Uncalled lazy functions must still reject `new super(...)` and `new import(...)`
// eagerly at parse time. Pad past the 64 KiB lazy-eval threshold so
// evalInEnvironment actually enters preParseBuffer().
var pad = 'var x = 1; '.repeat(6000);
expectSyntaxError('lazy-new-super', 'function unused() { ' + pad + 'new super({}, {}); }');
// CHECK-NEXT: lazy-new-super SyntaxError: 1:66025:cannot use 'new' with 'super()'

expectSyntaxError('lazy-new-import', 'function unused() { ' + pad + "new import('foo'); }");
// CHECK-NEXT: lazy-new-import SyntaxError: 1:66025:cannot use 'new' with 'import()'

// Valid forms must still compile and execute.
class Base {
  constructor() {
    return function (v) { this.val = v; };
  }
}
Base.Sub = function (v) {
  this.tag = v;
};

class Derived extends Base {
  constructor() {
    var inst = new (super())(42);
    return inst;
  }
  static makeDot() {
    return new super.Sub('dot');
  }
  static makeBracket() {
    return new super['Sub']('bracket');
  }
}

print('valid-paren', new Derived().val);
// CHECK-NEXT: valid-paren 42
print('valid-dot', Derived.makeDot().tag);
// CHECK-NEXT: valid-dot dot
print('valid-bracket', Derived.makeBracket().tag);
// CHECK-NEXT: valid-bracket bracket
