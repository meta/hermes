/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 -typed -Xdump-functions=decl,assign -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %shermes -O0 -typed -verify-ir -exec %s | %FileCheck --check-prefix=EXEC --match-full-lines %s
// RUN: %shermes -O -typed -verify-ir -exec %s | %FileCheck --check-prefix=EXEC --match-full-lines %s

// The type of an object rest binding is the exact object of the remaining
// fields. Here it equals the recursive alias R, whose IR type is a reserved
// (non-interned) entry. The rest object is narrowed once, straight to R's IR
// type, in a declaration and in an assignment to a binding of type R.

(function () {

type R = {b: string, next: R | null};

function decl(o: {a: number, b: string, next: R | null}): R {
  const {a, ...r} = o;
  return r;
}

function assign(o: {a: number, b: string, next: R | null}): R {
  let a: number;
  let r: R;
  ({a, ...r} = o);
  return r;
}

const tail: R = {b: 'tail', next: null};
const d: R = decl({a: 1, b: 'd', next: tail});
const s: R = assign({a: 2, b: 's', next: null});
const dn = d.next;
print(d.b, dn === null ? 'null' : dn.b, s.b, s.next === null);
// EXEC: d tail s true

})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [decl: function((exactObject(a: number, b: string, next: null|#1=exactObject(b: string, next: null|^1))) => #1), assign: function((exactObject(a: number, b: string, next: null|#1=exactObject(b: string, next: null|^1))) => #1), tail: uninit|exactObject(b: string, next: null|^1), d: uninit|exactObject(b: string, next: null|^1), s: uninit|exactObject(b: string, next: null|^1), dn: null|exactObject(b: string, next: null|^1)]

// CHECK:scope %VS1 [o: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), a: number, r: uninit|exactObject(b: string, next: null|^1)]

// CHECK:function decl(o: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))): exactObject(b: string, next: null|^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))) %o: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), [%VS1.o]: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.a]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %6 = LoadFrameInst (:exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))) %1: environment, [%VS1.o]: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))
// CHECK-NEXT:  %7 = PrLoadInst (:number) %6: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), 0: uint31, "a": string
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: number, [%VS1.a]: number
// CHECK-NEXT:  %9 = PrLoadInst (:string) %6: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), 1: uint31, "b": string
// CHECK-NEXT:  %10 = PrLoadInst (:null|exactObject(b: string, next: null|^1)) %6: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), 2: uint31, "next": string
// CHECK-NEXT:  %11 = AllocTypedObjectInst (:object) empty: any, "b": string, %9: string, "next": string, %10: null|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %12 = UnionNarrowTrustedInst (:exactObject(b: string, next: null|^1)) %11: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: exactObject(b: string, next: null|^1), [%VS1.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %14 = LoadFrameInst (:uninit|exactObject(b: string, next: null|^1)) %1: environment, [%VS1.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %15 = ThrowIfInst (:exactObject(b: string, next: null|^1)) %14: uninit|exactObject(b: string, next: null|^1), type(uninit)
// CHECK-NEXT:        ReturnInst %15: exactObject(b: string, next: null|^1)
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [o: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), a: number, r: uninit|exactObject(b: string, next: null|^1)]

// CHECK:function assign(o: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))): exactObject(b: string, next: null|^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))) %o: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), [%VS2.o]: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS2.a]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS2.a]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %8 = LoadFrameInst (:exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))) %1: environment, [%VS2.o]: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1))
// CHECK-NEXT:  %9 = PrLoadInst (:number) %8: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), 0: uint31, "a": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: number, [%VS2.a]: number
// CHECK-NEXT:  %11 = PrLoadInst (:string) %8: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), 1: uint31, "b": string
// CHECK-NEXT:  %12 = PrLoadInst (:null|exactObject(b: string, next: null|^1)) %8: exactObject(a: number, b: string, next: null|exactObject(b: string, next: null|^1)), 2: uint31, "next": string
// CHECK-NEXT:  %13 = AllocTypedObjectInst (:object) empty: any, "b": string, %11: string, "next": string, %12: null|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %14 = UnionNarrowTrustedInst (:exactObject(b: string, next: null|^1)) %13: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: exactObject(b: string, next: null|^1), [%VS2.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %16 = LoadFrameInst (:uninit|exactObject(b: string, next: null|^1)) %1: environment, [%VS2.r]: uninit|exactObject(b: string, next: null|^1)
// CHECK-NEXT:  %17 = ThrowIfInst (:exactObject(b: string, next: null|^1)) %16: uninit|exactObject(b: string, next: null|^1), type(uninit)
// CHECK-NEXT:        ReturnInst %17: exactObject(b: string, next: null|^1)
// CHECK-NEXT:function_end
