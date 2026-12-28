/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xes6-block-scoping -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck --check-prefix=SPEC %s
// RUN: %hermes -fno-inline -Xes6-block-scoping -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// REQUIRES: jit
// REQUIRES: jit-arch-arm64

// What Not emits on arm64 for an operand of unknown type, a known number and
// a known boolean. test/jit/not-truthiness.js runs every kind of value through
// these forms on every backend; this file only looks at the instructions. Its
// x86-64 counterpart is test/jit/x86-64/not-emitted.js.
//
// The disassembler prints condition codes as asmjit's numbers: 2 is EQ and 9
// is VC.

function notAny(v) {
  return !v;
}
function notNum(a, b) {
  return !(+a - +b);
}
function notBool(a, b) {
  return !(a < b);
}

print(notAny(0), notAny(''), notAny({}), notNum(1, 1), notBool(1, 2));
// CHECK: true true false true false

// Unknown type: the tag cascade, with no call and no branch before it. Object,
// undefined/null, number and bool/symbol are told apart by the tag; anything
// else (a string, a bigint, the empty value) branches to the slow path.
// SPEC-LABEL: {{^}}notAny:
// SPEC: // Not r{{[0-9]+}}, r{{[0-9]+}}
// SPEC-NOT: // call
// SPEC-NOT: {{[[:space:]](b|cbn?z|tbn?z)(\.[a-z]+)?[[:space:]]}}
// SPEC: asr [[TAG:x[0-9]+]], [[IN:x[0-9]+]], 0x30
// SPEC-NEXT: cmn [[TAG]], 1
// SPEC-NEXT: b.eq [[TRUTHY:L[0-9]+]]
// SPEC-NEXT: cmn [[TAG]], 6
// SPEC-NEXT: b.eq [[FALSY:L[0-9]+]]
// SPEC-NEXT: cmn [[TAG]], 7
// SPEC-NEXT: b.lo [[NUM:L[0-9]+]]
// SPEC-NEXT: cmn [[TAG]], 5
// SPEC-NEXT: b.ne [[SLOW:SLOW_[0-9]+]]
//
// A boolean or a symbol: compare with `false`.
// SPEC-NEXT: mov [[TAG]], 0xFFFB000000000000
// SPEC-NEXT: cmp [[IN]], [[TAG]]
// SPEC-NEXT: cset [[RES:x[0-9]+]], 2
// SPEC-NEXT: b [[ENC:L[0-9]+]]
//
// A number: EQ for 0 and -0, then VS (unordered) forces NaN to true.
// SPEC-NEXT: [[NUM]]:
// SPEC-NEXT: fmov [[D:d[0-9]+]], [[IN]]
// SPEC-NEXT: fcmp [[D]], 0
// SPEC-NEXT: cset [[RES]], 2
// SPEC-NEXT: csinc [[RES]], [[RES]], xzr, 9
// SPEC-NEXT: [[ENC]]:
// SPEC-NEXT: lsl [[RES]], [[RES]], 0x2E
// SPEC-NEXT: movk [[RES]], 0xFFFB, 0x30
// SPEC-NEXT: b [[CONT:CONT_[0-9]+]]
//
// Undefined and null give true, an object false.
// SPEC-NEXT: [[FALSY]]:
// SPEC-NEXT: mov [[RES]], 0x400000000000
// SPEC-NEXT: movk [[RES]], 0xFFFB, 0x30
// SPEC-NEXT: b [[CONT]]
// SPEC-NEXT: [[TRUTHY]]:
// SPEC-NEXT: mov [[RES]], 0xFFFB000000000000
// SPEC-NEXT: [[CONT]]:
//
// The slow path calls the helper and negates its result.
// SPEC: [[SLOW]]:
// SPEC: // call _sh_ljs_to_boolean
// SPEC: eor [[RES]], x0, 1
// SPEC: b [[CONT]]
// SPEC: JIT successfully compiled FunctionID {{[0-9]+}}, 'notAny'

// A known number: one compare, no call.
// SPEC-LABEL: {{^}}notNum:
// SPEC: // Not r{{[0-9]+}}, r{{[0-9]+}}
// SPEC-NOT: // call
// SPEC: fcmp {{d[0-9]+}}, 0
// SPEC-NEXT: cset [[NRES:x[0-9]+]], 2
// SPEC-NEXT: csinc [[NRES]], [[NRES]], xzr, 9
// SPEC-NEXT: lsl [[NRES]], [[NRES]], 0x2E
// SPEC-NOT: _sh_ljs_to_boolean
// SPEC: JIT successfully compiled FunctionID {{[0-9]+}}, 'notNum'

// A known boolean, in place: flip the bool bit.
// SPEC-LABEL: {{^}}notBool:
// SPEC: // Not [[B:r[0-9]+]], [[B]]
// SPEC-NEXT: eor [[BX:x[0-9]+]], [[BX]], 0x400000000000
// SPEC-NOT: _sh_ljs_to_boolean
// SPEC: JIT successfully compiled FunctionID {{[0-9]+}}, 'notBool'
