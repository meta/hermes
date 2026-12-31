/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -emit-binary -target=HBC -out=%t %s && %hbcdump %t -c "disassemble;quit" -objdump-disassemble | %FileCheck %s
// RUN: %hermes -O -target=HBC -dump-bytecode -pretty-disassemble=false %s | %FileCheck --check-prefix=RAW %s
// RUN: %hbcdump %t -c "disassemble;quit" -objdump-disassemble -list-opcodes | %FileCheck --check-prefix=LIST %s

// Instructions in the second level of opcodes have a prefix byte and a second
// opcode byte before the operands.

function f(x, y) {
  return {70000: x, 70001: y};
}

// CHECK-LABEL: <_1>:
// CHECK: [[PREFIX:[0-9a-f][0-9a-f]]] [[OP:[0-9a-f][0-9a-f]]] 00 01 70 11 01 00 DefineOwnByIndex %r0, %r1, $0x011170
// CHECK: [[PREFIX]] [[OP]] 00 01 71 11 01 00 DefineOwnByIndex %r0, %r1, $0x011171
// CHECK-NEXT: Ret

// RAW-LABEL: Function<f>(
// RAW: [@ 0] NewObjectWithBuffer
// RAW-NEXT: [@ 6] LoadParam
// RAW-NEXT: [@ 9] DefineOwnByIndex 0<Reg8>, 1<Reg8>, 70000<UInt32>
// RAW-NEXT: [@ 17] LoadParam
// RAW-NEXT: [@ 20] DefineOwnByIndex 0<Reg8>, 1<Reg8>, 70001<UInt32>
// RAW-NEXT: [@ 28] Ret

// All instructions, with operands that are 0.
// LIST-LABEL: <_4294967295>:
// LIST-NEXT: 00000000:{{.*}}Unreachable
// LIST-NOT: ExtPrefix
// LIST: {{^[0-9a-f]+}}: [[EXT:[0-9a-f][0-9a-f]]] {{[0-9a-f][0-9a-f]}} 00 00 00 00 DeclareGlobalVar $0x000000
// LIST-NEXT: {{^[0-9a-f]+}}: [[EXT]] {{[0-9a-f][0-9a-f]}} 00 00 00 00 00 00 DefineOwnByIndex %r0, %r0, $0x000000
// LIST: CreateGenerator %r0, %r0, $0x000000
// LIST-NOT: {{[0-9a-f]+}}:
