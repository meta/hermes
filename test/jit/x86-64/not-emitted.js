/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xes6-block-scoping -Xjit=force -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck --check-prefix=SPEC %s
// RUN: %hermes -fno-inline -Xes6-block-scoping -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// REQUIRES: jit

// What Not emits on x86-64 for an operand of unknown type, a known number and
// a known boolean. test/jit/not-truthiness.js runs every kind of value through
// these forms on every backend; this file only looks at the instructions. Its
// arm64 counterpart is test/jit/not-emitted-arm64.js.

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
// SPEC-NOT: {{[[:space:]]j[a-z]+[[:space:]]}}
// SPEC: sar [[TAG:r[a-z0-9]+]], 0x30
// SPEC-NEXT: cmp [[TAG]], 0xFFFFFFFFFFFFFFFF
// SPEC-NEXT: je [[TRUTHY:L[0-9]+]]
// SPEC-NEXT: cmp [[TAG]], 0xFFFFFFFFFFFFFFFA
// SPEC-NEXT: je [[FALSY:L[0-9]+]]
// SPEC-NEXT: cmp [[TAG]], 0xFFFFFFFFFFFFFFF9
// SPEC-NEXT: jb [[NUM:L[0-9]+]]
// SPEC-NEXT: cmp [[TAG]], 0xFFFFFFFFFFFFFFFB
// SPEC-NEXT: jne [[SLOW:SLOW_[0-9]+]]
//
// A boolean or a symbol: compare with `false`.
// SPEC-NEXT: cmp [[IN:r[a-z0-9]+]], qword ptr [RO_DATA{{.*}}]
// SPEC-NEXT: sete [[RES8:[a-z0-9]+]]
// SPEC-NEXT: jmp [[ENC:L[0-9]+]]
//
// A number: ZF after vucomisd against 0.0 is set for 0, -0 and NaN.
// SPEC-NEXT: [[NUM]]:
// SPEC-NEXT: vmovq [[XMM:xmm[0-9]+]], [[IN]]
// SPEC-NEXT: vucomisd [[XMM]], qword ptr [RO_DATA{{.*}}]
// SPEC-NEXT: sete [[RES8]]
// SPEC-NEXT: [[ENC]]:
// SPEC-NEXT: movzx {{[a-z0-9]+}}, [[RES8]]
// SPEC-NEXT: shl [[RES:r[a-z0-9]+]], 0x2E
// SPEC-NEXT: mov [[BASE:r[a-z0-9]+]], 0xFFFB000000000000
// SPEC-NEXT: or [[RES]], [[BASE]]
// SPEC-NEXT: jmp [[CONT:CONT_[0-9]+]]
//
// Undefined and null give true, an object false.
// SPEC-NEXT: [[FALSY]]:
// SPEC-NEXT: mov [[RES]], 0xFFFB400000000000
// SPEC-NEXT: jmp [[CONT]]
// SPEC-NEXT: [[TRUTHY]]:
// SPEC-NEXT: mov [[RES]], 0xFFFB000000000000
// SPEC-NEXT: [[CONT]]:
//
// The slow path calls the helper and negates its result.
// SPEC: [[SLOW]]:
// SPEC: // call _sh_ljs_to_boolean
// SPEC: movzx {{[a-z0-9]+}}, al
// SPEC-NEXT: xor {{[a-z0-9]+}}, 1
// SPEC: jmp [[CONT]]
// SPEC: JIT successfully compiled FunctionID {{[0-9]+}}, 'notAny'

// A known number: one compare, no call.
// SPEC-LABEL: {{^}}notNum:
// SPEC: // Not r{{[0-9]+}}, r{{[0-9]+}}
// SPEC-NOT: // call
// SPEC: vucomisd {{xmm[0-9]+}}, qword ptr [RO_DATA{{.*}}]
// SPEC-NEXT: sete [[NRES8:[a-z0-9]+]]
// SPEC-NEXT: movzx {{[a-z0-9]+}}, [[NRES8]]
// SPEC-NEXT: shl [[NRES:r[a-z0-9]+]], 0x2E
// SPEC-NOT: _sh_ljs_to_boolean
// SPEC: JIT successfully compiled FunctionID {{[0-9]+}}, 'notNum'

// A known boolean, in place: flip the bool bit.
// SPEC-LABEL: {{^}}notBool:
// SPEC: // Not [[B:r[0-9]+]], [[B]]
// SPEC-NEXT: btc {{r[a-z0-9]+}}, 0x2E
// SPEC-NOT: _sh_ljs_to_boolean
// SPEC: JIT successfully compiled FunctionID {{[0-9]+}}, 'notBool'
