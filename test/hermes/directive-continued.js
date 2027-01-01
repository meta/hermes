/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy %s | %FileCheck %s --match-full-lines

// A string is only a directive if the next line can't continue the expression.

function binary() {
  'use strict'
  + 'b';
  return this === undefined;
}
print('binary', binary());
// CHECK: binary false

function member() {
  'use strict' // comment
  .length;
  return this === undefined;
}
print('member', member());
// CHECK-NEXT: member false

function instance() {
  'use strict' /*
  */ instanceof Object;
  return this === undefined;
}
print('instance', instance());
// CHECK-NEXT: instance false

function identifier() {
  'use strict'
  instance;
  return this === undefined;
}
print('identifier', identifier());
// CHECK-NEXT: identifier true

function update() {
  'use strict'
  ++identifier.count;
  return this === undefined;
}
print('update', update());
// CHECK-NEXT: update true

function comment() {
  'use strict' /*
  */ return this === undefined;
}
print('comment', comment());
// CHECK-NEXT: comment true

function number() {
  'use strict'
  .5;
  return this === undefined;
}
print('number', number());
// CHECK-NEXT: number true

function call() {
  'use strict'
  (1);
}
try {
  call();
} catch (e) {
  print('call', e.name);
}
// CHECK-NEXT: call TypeError

// These names only start like `in`.
var inside, in\u0061, in\u00e9;
function names() {
  'use strict'
  inside;
  return this === undefined;
}
function escaped() {
  'use strict'
  in\u0061;
  return this === undefined;
}
function unicode() {
  'use strict'
  iné;
  return this === undefined;
}
print('names', names(), escaped(), unicode());
// CHECK-NEXT: names true true true
