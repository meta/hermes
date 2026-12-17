/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=g -typed -dump-ir -O0 %s | %FileCheckOrRegen --match-full-lines %s

// A recursive union whose variants each refer to the whole union. Each
// variant is printed in full once per printed type, and as a reference `#K`
// to its first occurrence after that. When every path printed every
// variant, `-dump-ir` of this file wrote 193 MB. The output of
// `python3 gen.py 8 argfirst`, with the generator in dz 01a2817a-841a.

(function main() {
class C0 { x: number; constructor() { this.x = 0; } }
class C1 { x: number; constructor() { this.x = 1; } }
class C2 { x: number; constructor() { this.x = 2; } }
class C3 { x: number; constructor() { this.x = 3; } }
class C4 { x: number; constructor() { this.x = 4; } }
class C5 { x: number; constructor() { this.x = 5; } }
class C6 { x: number; constructor() { this.x = 6; } }
class C7 { x: number; constructor() { this.x = 7; } }
type E =
  | {arg: E | null, op: string, val: C0}
  | {arg: E | null, op: string, val: C1}
  | {arg: E | null, op: string, val: C2}
  | {arg: E | null, op: string, val: C3}
  | {arg: E | null, op: string, val: C4}
  | {arg: E | null, op: string, val: C5}
  | {arg: E | null, op: string, val: C6}
  | {arg: E | null, op: string, val: C7};
function g(e: E | null): E | null { return e; }
print(g(null));
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [C0: any, C1: any, C2: any, C3: any, C4: any, C5: any, C6: any, C7: any, g: any, ?C0.prototype: classInstance(), ?C1.prototype: classInstance(), ?C2.prototype: classInstance(), ?C3.prototype: classInstance(), ?C4.prototype: classInstance(), ?C5.prototype: classInstance(), ?C6.prototype: classInstance(), ?C7.prototype: classInstance()]

// CHECK:scope %VS1 [e: any]

// CHECK:function g(e: null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7): null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7) %e: null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7, [%VS1.e]: any
// CHECK-NEXT:  %4 = LoadFrameInst (:any) %1: environment, [%VS1.e]: any
// CHECK-NEXT:  %5 = CheckedTypeCastInst (:null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7) %4: any, type(null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7)
// CHECK-NEXT:       ReturnInst %5: null|exactObject(arg: null|^1|#1=exactObject(arg: null|^2|^1|#2=exactObject(arg: null|^3|^2|^1|#3=exactObject(arg: null|^4|^3|^2|^1|#4=exactObject(arg: null|^5|^4|^3|^2|^1|#5=exactObject(arg: null|^6|^5|^4|^3|^2|^1|#6=exactObject(arg: null|^7|^6|^5|^4|^3|^2|^1|#7=exactObject(arg: null|^8|^7|^6|^5|^4|^3|^2|^1, op: string, val: classInstance(C7)), op: string, val: classInstance(C6))|#7, op: string, val: classInstance(C5))|#6|#7, op: string, val: classInstance(C4))|#5|#6|#7, op: string, val: classInstance(C3))|#4|#5|#6|#7, op: string, val: classInstance(C2))|#3|#4|#5|#6|#7, op: string, val: classInstance(C1))|#2|#3|#4|#5|#6|#7, op: string, val: classInstance(C0))|#1|#2|#3|#4|#5|#6|#7
// CHECK-NEXT:function_end
