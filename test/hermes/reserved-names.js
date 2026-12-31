/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -O %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy %s | %FileCheck %s --match-full-lines

// Names that are reserved in generators or in strict mode.

function check(code) {
  try {
    // Calls it, because the errors of lazy functions are reported late.
    new Function(code)();
    print('valid');
  } catch (e) {
    print(e.name);
  }
}

print('valid');
// CHECK-LABEL: valid

// These are not reserved here.
check('var yield = 1, let = 2; ({yield, let}); [yield + let];');
// CHECK-NEXT: valid
check('var yield = 1; (function*() { (() => ({yield}))(); })().next();');
// CHECK-NEXT: valid
check('(function(static, implements) {})(); (function package() {})();');
// CHECK-NEXT: valid
check('"use strict"; ({yield: 1, let: 2, static: 3}).let;');
// CHECK-NEXT: valid
check('class C { x = ({await}) => 1; }');
// CHECK-NEXT: valid

print('yield');
// CHECK-LABEL: yield
check('(function*() { ({yield}); })().next();');
// CHECK-NEXT: SyntaxError
check('(function*() { ({x: 1, yield}); })().next();');
// CHECK-NEXT: SyntaxError
check('(function*() { ({yield = 1} = {}); })().next();');
// CHECK-NEXT: SyntaxError

print('let');
// CHECK-LABEL: let
check('"use strict"; ({let});');
// CHECK-NEXT: SyntaxError
check('"use strict"; ({let = 1} = {});');
// CHECK-NEXT: SyntaxError
check('"use strict"; var x = let + 1;');
// CHECK-NEXT: SyntaxError
check('"use strict"; typeof let;');
// CHECK-NEXT: SyntaxError
check('class A extends let {}');
// CHECK-NEXT: SyntaxError

print('await');
// CHECK-LABEL: await
check('(async function(x = {await}) {});');
// CHECK-NEXT: SyntaxError
check('({async m(x = {await}) {}});');
// CHECK-NEXT: SyntaxError
check('(async function() { (function(x = {await}) {}); });');
// CHECK-NEXT: valid
check('(async function(x = class { y = {await}; #z = {await}; }) {});');
// CHECK-NEXT: valid
check('(async function() { (class { static y = ({await}) => 1; }); });');
// CHECK-NEXT: valid

print('use strict');
// CHECK-LABEL: use strict
// The names come before the directive.
check('(function(static) {"use strict"})();');
// CHECK-NEXT: SyntaxError
check('(function(x, yield) {"use strict"})();');
// CHECK-NEXT: SyntaxError
check('(function(let) {"use strict"})();');
// CHECK-NEXT: SyntaxError
check('(implements => {"use strict"})();');
// CHECK-NEXT: SyntaxError
check('(function package() {"use strict"})();');
// CHECK-NEXT: SyntaxError
check('function let() {"use strict"} let();');
// CHECK-NEXT: SyntaxError
