/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck %s --match-full-lines

// Only a variable can have a default value without a `:` in an object pattern.

function check(source) {
  try {
    new Function(source);
    print(source, '- valid');
  } catch (e) {
    print(source, '-', e.name);
  }
}

check('({if = 1} = {});');
// CHECK: ({if = 1} = {}); - SyntaxError
check('({*x = 1} = {});');
// CHECK-NEXT: ({*x = 1} = {}); - SyntaxError
check('({async x = 1} = {});');
// CHECK-NEXT: ({async x = 1} = {}); - SyntaxError
check('({*x: 1});');
// CHECK-NEXT: ({*x: 1}); - SyntaxError
check('({get x = 1} = {});');
// CHECK-NEXT: ({get x = 1} = {}); - SyntaxError
check('({get = 1});');
// CHECK-NEXT: ({get = 1}); - SyntaxError
check('let {if = 1} = {};');
// CHECK-NEXT: let {if = 1} = {}; - SyntaxError
check('let {if} = {};');
// CHECK-NEXT: let {if} = {}; - SyntaxError

// These names are only reserved in strict mode.
check('({static = 1} = {}); let {static} = {};');
// CHECK-NEXT: ({static = 1} = {}); let {static} = {}; - valid
check('"use strict"; ({static = 1} = {});');
// CHECK-NEXT: "use strict"; ({static = 1} = {}); - SyntaxError
check('"use strict"; let {static} = {};');
// CHECK-NEXT: "use strict"; let {static} = {}; - SyntaxError
