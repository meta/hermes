/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -direct-eval=0 %s | %FileCheck --match-full-lines %s
// RUN: (! echo '$SHBuiltin.call()' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-CALL-ARITY %s
// RUN: (! echo 'var a=[1]; $SHBuiltin.call(...a, null)' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-CALL-SPREAD %s
// RUN: (! echo 'var a=[1]; $SHBuiltin.call(function(){}, ...a)' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-CALL-SPREAD %s
// RUN: (! echo 'var a=[1]; $SHBuiltin.call(function(){}, null, ...a)' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-CALL-SPREAD %s
// RUN: (! echo '$SHBuiltin.extern_c({}, function f(){})' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-EXTERNC %s
// RUN: (! echo '$SHBuiltin.import(0, "x")' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// RUN: (! echo '$SHBuiltin.fastArrayPop([])' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-POP-ARITY %s
// RUN: (! echo '$SHBuiltin.fastArrayPop([], 1)' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-POP-UNTYPED %s
// RUN: (! echo '$SHBuiltin.fastArrayLength()' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-LEN-ARITY %s
// RUN: (! echo '$SHBuiltin.fastArrayLength([])' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-LEN-UNTYPED %s
// RUN: (! echo '$SHBuiltin.objectKeys()' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-KEYS-ARITY %s
// RUN: (! echo '$SHBuiltin.objectKeys({})' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-KEYS-UNTYPED %s
// RUN: (! echo '$SHBuiltin.noSuchBuiltin()' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-UNKNOWN %s

// ERR-CALL-ARITY: {{.*}}error: SH builtin 'call' requires at least 2 arguments
// ERR-CALL-SPREAD: {{.*}}error: unsupported spread argument in $SHBuiltin.call
// ERR-EXTERNC: {{.*}}error: extern_c cannot be used in legacy mode
// ERR-IMPORT: {{.*}}error: $SHBuiltin.import with two arguments is only allowed inside $SHBuiltin.export
// ERR-POP-ARITY: {{.*}}error: fastArrayPop requires exactly two arguments
// ERR-POP-UNTYPED: {{.*}}error: fastArrayPop cannot be used in untyped mode
// ERR-LEN-ARITY: {{.*}}error: fastArrayLength requires exactly one argument
// ERR-LEN-UNTYPED: {{.*}}error: fastArrayLength cannot be used in untyped mode
// ERR-KEYS-ARITY: {{.*}}error: objectKeys requires exactly one argument
// ERR-KEYS-UNTYPED: {{.*}}error: objectKeys cannot be used in untyped mode
// ERR-UNKNOWN: {{.*}}error: unknown SH builtin call

// 1. Basic $SHBuiltin.call with receiver and explicit arguments.
function addWithThis(a, b) {
  return this.base + a + b;
}
print('basic:', $SHBuiltin.call(addWithThis, {base: 30}, 10, 2));
// CHECK: basic: 42

// 2. Suffix mutation protection for callee, receiver, and earlier arguments.
function testMutations() {
  var f = function(x, y) { return this.tag + ':' + x + ':' + y; };
  var g = function() { return 'WRONG'; };
  var recv = {tag: 'orig'};
  var a = 1;
  var r = $SHBuiltin.call(
      f,
      recv,
      a,
      (f = g, recv = {tag: 'mut'}, a = 99, 2));
  return r + '|' + f() + '|' + recv.tag + '|' + a;
}
print('mut:', testMutations());
// CHECK: mut: orig:1:2|WRONG|mut|99

// 3. $SHBuiltin.call inside generator and async function with yield/await in operands.
function* genCall() {
  var fn = function(x, y) { return this.k + x + y; };
  return $SHBuiltin.call(fn, {k: yield 'this'}, yield 'a1', yield 'a2');
}
var it = genCall();
print('gen:', it.next().value, it.next(100).value, it.next(20).value, it.next(3).value);
// CHECK: gen: this a1 a2 123

async function asyncCall() {
  var fn = function(x) { return this.v * x; };
  return $SHBuiltin.call(fn, {v: await Promise.resolve(6)}, await Promise.resolve(7));
}
asyncCall().then(function(v) { print('async:', v); });

// 4. eval() and new Function() with $SHBuiltin.call.
print('eval:', eval('$SHBuiltin.call(function(x){ return this.n + x; }, {n: 40}, 2)'));
// CHECK: eval: 42
var fnCtor = new Function('a', 'b', 'return $SHBuiltin.call(function(x){ return this.v + x; }, {v: a}, b);');
print('Function:', fnCtor(15, 27));
// CHECK: Function: 42

// 5. c_null, moduleFactory (2+ params), export, and 3-arg import fallback.
print('c_null:', $SHBuiltin.c_null(), typeof $SHBuiltin.c_null());
// CHECK: c_null: 0 number

var factory = $SHBuiltin.moduleFactory(0, function(global, require) {
  var ans = 42;
  $SHBuiltin.export('answer', ans);
  var imported = $SHBuiltin.import(0, 'answer', function() { return 77; })();
  return global.ok + ':' + typeof require + ':' + imported;
});
print('factory:', factory({ok: 'yes'}, function() {}));
// CHECK: factory: yes:function:77

// CHECK: async: 42
