/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s > %t.js
// RUN: %hermes -Od -eager %t.js 2>/dev/null | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -target=HBC -dump-bytecode -pretty-disassemble=false %t.js 2>/dev/null | %FileCheck --check-prefix=CHKBC %s

// Generate a program with more than 65,536 functions, BigInts and identifiers,
// and check that instructions with an index into these tables do not truncate
// it. Without -eager, functions are compiled lazily and get small indices.
// test/jit/large-table-indices.js uses this file too. -O would take minutes in a
// sanitizer build.

print('"use strict";');
print('var f;');
// This is in functions that are never called, because the JIT can't compile a
// function of this size on arm64.
for (var i = 0; i < 65600; ++i) {
  if (i % 1000 === 0)
    print('f = function() {');
  print('f = function() { return this.p' + i + ' + ' + (i + 10) + 'n; };');
  if (i % 1000 === 999 || i === 65599)
    print('};');
}

// Indices are assigned to outer functions first, so the code to check has to be
// in a function that is nested as deeply as the ones above.
print('(function main() {');

print('class Base { m() { return "base"; } }');
print('class Derived extends Base { m() { return "derived"; } }');
print('print(new Base().m(), new Derived().m());');
// CHECK: base derived
// CHKBC-LABEL: Function<main>(
// CHKBC: CreateBaseClass {{.*}}, 656{{[0-9][0-9]}}<UInt32>
// CHKBC: CreateDerivedClass {{.*}}, 656{{[0-9][0-9]}}<UInt32>

print('function *gen() { yield "generated"; }');
print('print(gen().next().value);');
// CHECK-NEXT: generated
// CHKBC-LABEL: Function<gen>(
// CHKBC: CreateGenerator {{.*}}, 656{{[0-9][0-9]}}<UInt32>

print('f = function big() { return 123456789012345678901n; };');
print('print(f());');
// CHECK-NEXT: 123456789012345678901
// CHKBC-LABEL: Function<big>(
// CHKBC: LoadConstBigInt {{.*}}, 65600<UInt32>

print('f = function put() { undeclared = 1; };');
print('try { f(); } catch (e) { print(e.message); }');
// CHECK-NEXT: Property 'undeclared' doesn't exist
// CHKBC-LABEL: Function<put>(
// CHKBC: TryPutByIdStrict {{.*}}, 656{{[0-9][0-9]}}<UInt32>

print('})();');
