/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Xasync-generators -O %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck %s --match-full-lines
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck %s --match-full-lines

// The directives of an async generator apply to the function itself, too.

async function* shown() { 'show source'; yield 1; }
print(shown.toString());
// CHECK: async function* shown() { 'show source'; yield 1; }

async function* hidden() { 'hide source'; yield 1; }
print(hidden.toString());
// CHECK-NEXT: function hidden() { [native code] }

async function* sensitive() { 'sensitive'; yield 1; }
print(sensitive.toString());
// CHECK-NEXT: function sensitive() { [native code] }

async function* strict() {
  'use strict';
  yield this;
}

async function* loose() {
  yield this === globalThis;
}

var obj = {
  async *strict() {
    'hide source';
    'use strict';
    yield typeof this;
  },
  async *loose() {
    yield typeof this;
  },
};

(async function() {
  print('strict', (await strict().next()).value);
  print('strict call', (await strict.call(1).next()).value);
  print('loose', (await loose().next()).value);
  print('strict method', (await obj.strict.call(1).next()).value);
  print('loose method', (await obj.loose.call(1).next()).value);
})();
// CHECK-NEXT: strict undefined
// CHECK-NEXT: strict call 1
// CHECK-NEXT: loose true
// CHECK-NEXT: strict method number
// CHECK-NEXT: loose method object
