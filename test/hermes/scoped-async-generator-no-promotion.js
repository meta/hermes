/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Annex B.3.2 function promotion only applies to plain function declarations.
// Async functions and generators declared in a block must stay block scoped
// in non-strict mode.

print('scoped async/generator functions');
// CHECK-LABEL: scoped async/generator functions

function plain() {
  {
    function f() {}
  }
  return typeof f;
}
print(plain());
// CHECK-NEXT: function

function asyncFunc() {
  {
    async function f() {}
    print(typeof f);
  }
  return typeof f;
}
print(asyncFunc());
// CHECK-NEXT: function
// CHECK-NEXT: undefined

function generator() {
  {
    function* f() {}
    print(typeof f);
  }
  return typeof f;
}
print(generator());
// CHECK-NEXT: function
// CHECK-NEXT: undefined

// Other block-like scopes.
function nested() {
  if (true) {
    async function f() {}
  }
  switch (1) {
    case 1:
      function* g() {}
  }
  try {
    throw 1;
  } catch (e) {
    function* h() {}
  }
  return typeof f + ' ' + typeof g + ' ' + typeof h;
}
print(nested());
// CHECK-NEXT: undefined undefined undefined

// The block-scoped binding must not overwrite an outer variable.
function outerVar() {
  var f = 1;
  {
    async function f() {}
  }
  return typeof f;
}
print(outerVar());
// CHECK-NEXT: number

// A block-scoped async function or generator is a lexical declaration, so it
// prevents the promotion of a same-named function in an inner block.
function blocksInner() {
  {
    async function f() {}
    {
      function f() {}
    }
  }
  return typeof f;
}
print(blocksInner());
// CHECK-NEXT: undefined

function blocksInnerDeclaredLater() {
  {
    {
      function f() {}
    }
    function* f() {}
  }
  return typeof f;
}
print(blocksInnerDeclaredLater());
// CHECK-NEXT: undefined

// A function-level async function is var-like and does not prevent promotion.
function topLevelDoesNotBlock() {
  async function f() {}
  {
    function f() {
      return 1;
    }
  }
  return f();
}
print(topLevelDoesNotBlock());
// CHECK-NEXT: 1

// Global scope: no global property is created.
{
  async function globalAsync() {}
  function* globalGen() {}
  function globalPlain() {}
}
print(typeof globalAsync, typeof globalGen, typeof globalPlain);
// CHECK-NEXT: undefined undefined function
print(
  globalThis.hasOwnProperty('globalAsync'),
  globalThis.hasOwnProperty('globalGen'),
  globalThis.hasOwnProperty('globalPlain'),
);
// CHECK-NEXT: false false true

// Top-level declarations in a function body are still function scoped.
function topLevel() {
  async function f() {}
  function* g() {}
  return typeof f + ' ' + typeof g;
}
print(topLevel());
// CHECK-NEXT: function function
