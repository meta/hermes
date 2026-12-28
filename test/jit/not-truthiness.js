/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xes6-block-scoping -gc-sanitize-handles=1 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=off -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xes6-block-scoping -Xdump-jitcode=3 %s | %FileCheck --check-prefix=DUMP %s
// REQUIRES: jit

// Not decides !x inline, as JmpTrue and JmpFalse do: a known number with one
// compare against zero, a known boolean by its bit, and any other value by
// its tag, calling the helper only for strings, bigints and the empty value,
// out of line. Every kind of value goes through each form, and the results
// are checked against a table.

// An operand of unknown type.
function notAny(v) {
  return !v;
}

// Operands the compiler types as number: a difference, a quotient (computed
// in JIT code, so 0/0 is the hardware's NaN) and its negation.
function notSub(a, b) {
  return !(+a - +b);
}
function notDiv(a, b) {
  return !(+a / +b);
}
function notNegDiv(a, b) {
  return !-(+a / +b);
}

// An operand the compiler types as boolean.
function notLess(a, b) {
  return !(a < b);
}

// The result register is the input register.
function flip(x, n) {
  for (var i = 0; i < n; ++i)
    x = !x;
  return x;
}

// The result feeds a branch, directly or negated again (in place).
function branchOn(v, w) {
  var t = !v;
  if (w)
    t = !t;
  if (t)
    return 'T';
  return 'F';
}

// A typed result feeds a branch in the same block.
function branchNum(a, b) {
  var t = !(+a - +b);
  var n = 0;
  if (t)
    n = 1;
  return n;
}

var zero = [0][0];
var values = [
  ['true', true, false],
  ['false', false, true],
  ['0', 0, true],
  ['-0', -0, true],
  ['NaN', NaN, true],
  // Computed at run time; the sign of the hardware NaN differs by backend
  // (negative on x86-64), so both signs are covered.
  ['0/0', zero / zero, true],
  ['-(0/0)', -(zero / zero), true],
  ['1', 1, false],
  ['-1', -1, false],
  ['Infinity', Infinity, false],
  ['-Infinity', -Infinity, false],
  ["''", '', true],
  ["'a'", 'a', false],
  ['long string', 'a'.repeat(100), false],
  ['0n', 0n, true],
  ['1n', 1n, false],
  ['-1n', -1n, false],
  ['undefined', undefined, true],
  ['null', null, true],
  ['{}', {}, false],
  ['[]', [], false],
  ['function', function () {}, false],
  ['Symbol()', Symbol(), false],
  ["Symbol('')", Symbol(''), false],
];

var bad = 0;
function check(what, got, want) {
  if (got !== want) {
    ++bad;
    print('FAIL', what, 'got', got, 'want', want);
  }
}

for (var i = 0; i < values.length; ++i) {
  var name = values[i][0];
  var v = values[i][1];
  var want = values[i][2];
  check('!' + name, notAny(v), want);
  check('flip(' + name + ', 1)', flip(v, 1), want);
  check('flip(' + name + ', 2)', flip(v, 2), !want);
  check('flip(' + name + ', 3)', flip(v, 3), want);
  check('branchOn(' + name + ', 0)', branchOn(v, 0), want ? 'T' : 'F');
  check('branchOn(' + name + ', 1)', branchOn(v, 1), want ? 'F' : 'T');
  if (typeof v === 'number') {
    check('!(' + name + ' - 0)', notSub(v, 0), want);
    check('!(' + name + ' / 1)', notDiv(v, 1), want);
    check('!-(' + name + ' / 1)', notNegDiv(v, 1), want);
  }
}

// Numbers computed in the typed functions themselves.
var numCases = [
  [0, 0, true],
  [-0, 0, true],
  [0, -0, true],
  [1, 1, true],
  [2, 1, false],
  [1, 2, false],
  [Infinity, Infinity, true],
  [Infinity, 1, false],
  [NaN, 1, true],
];
// Like String(), but tells -0 apart.
function str(x) {
  return Object.is(x, -0) ? '-0' : String(x);
}
for (var i = 0; i < numCases.length; ++i) {
  var c = numCases[i];
  var args = str(c[0]) + ', ' + str(c[1]);
  check('!(' + str(c[0]) + ' - ' + str(c[1]) + ')', notSub(c[0], c[1]), c[2]);
  check('branchNum(' + args + ')', branchNum(c[0], c[1]), +c[2]);
}
check('!(0 / 0)', notDiv(0, 0), true);
check('!-(0 / 0)', notNegDiv(0, 0), true);
check('!(-0 / 1)', notDiv(-0, 1), true);
check('!(0 / -1)', notDiv(0, -1), true);
check('!(1 / 0)', notDiv(1, 0), false);
check('!(1 / 3)', notDiv(1, 3), false);
check('!-(1 / 3)', notNegDiv(1, 3), false);
check('!(-1 / 0)', notDiv(-1, 0), false);
check('!-(0 / 1)', notNegDiv(0, 1), true);

check('!(1 < 2)', notLess(1, 2), false);
check('!(2 < 1)', notLess(2, 1), true);
check('!(1 < 1)', notLess(1, 1), true);
check('!(NaN < 1)', notLess(NaN, 1), true);
check("!('a' < 'b')", notLess('a', 'b'), false);
check("!('b' < 'a')", notLess('b', 'a'), true);

print('bad', bad);
// CHECK: bad 0

// The untyped Not decides inline and calls the helper only in its slow path;
// the typed ones never call it. Only comments are checked, which are the
// same on every backend; the instructions of each form are checked per
// backend by test/jit/x86-64/not-emitted.js and
// test/jit/not-emitted-arm64.js. Each function is delimited by its own label
// and its "successfully compiled" line, and functions are compiled in the
// order of their first call.

// DUMP-LABEL: {{^}}notAny:
// DUMP: // Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP-NOT: // call _sh_ljs_to_boolean
// DUMP: // Slow path: Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP: // call _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'notAny'
// DUMP-LABEL: {{^}}flip:
// DUMP: // Not [[X:r[0-9]+]], [[X]]
// DUMP-NOT: // call _sh_ljs_to_boolean
// DUMP: // Slow path: Not [[X]], [[X]]
// DUMP: // call _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'flip'
// DUMP-LABEL: {{^}}notSub:
// DUMP: // Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP-NOT: _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'notSub'
// DUMP-LABEL: {{^}}notDiv:
// DUMP: // Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP-NOT: _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'notDiv'
// DUMP-LABEL: {{^}}notNegDiv:
// DUMP: // Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP-NOT: _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'notNegDiv'
// DUMP-LABEL: {{^}}branchNum:
// DUMP: // Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP-NOT: _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'branchNum'
// DUMP-LABEL: {{^}}notLess:
// DUMP: // Not r{{[0-9]+}}, r{{[0-9]+}}
// DUMP-NOT: _sh_ljs_to_boolean
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'notLess'
// DUMP: bad 0
