/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 -fno-std-globals -typed -dump-ir -Xdump-functions=main,private %s | %FileCheckOrRegen %s --match-full-lines

'use strict';

// Calls to typed tags have a typed result, and a target if it is known.

class C {
  @Hermes.final
  fin(s: any, x: string): string {
    return x;
  }
  static stat(s: any): number {
    return 1;
  }
  #priv(s: any): number {
    return 1;
  }
  private(): void {
    this.#priv``;
  }
}
class Callable {
  static SH_call(s: any): number {
    return 1;
  }
}

return function main(
  c: C,
  typed: (s: any, x: string) => string,
  untyped: any,
  x: any,
) {
  c.fin`${'a'}`;
  C.stat``;
  Callable``;
  typed`${x}`;
  untyped`${x}`;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, C: any, fin: empty|object, #priv: empty|object, stat: empty|object, Callable: any, SH_call: empty|object, <fieldInitFuncVar:C>: object, ?C.prototype: classInstance(), ?Callable.prototype: classInstance(), main: any]

// CHECK:scope %VS1 []

// CHECK:function private(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(C)) %<this>: classInstance(C)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS1: any, %1: environment
// CHECK-NEXT:  %3 = LoadFrameInst (:empty|object) %1: environment, [%VS0.#priv]: empty|object
// CHECK-NEXT:  %4 = ThrowIfInst (:object) %3: empty|object, type(empty)
// CHECK-NEXT:  %5 = GetTemplateObjectInst (:any) 0: number, true: boolean, "": string
// CHECK-NEXT:  %6 = CallInst [njsf] (:number) %4: object, %#priv(): functionCode((this: classInstance(C), any=) => number), true: boolean, empty: any, undefined: undefined, %0: classInstance(C), %5: any
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [c: any, typed: any, untyped: any, x: any]

// CHECK:function main(c: classInstance(C), typed: function((any=, string) => string), untyped: any, x: any): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:classInstance(C)) %c: classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: classInstance(C), [%VS2.c]: any
// CHECK-NEXT:  %4 = LoadParamInst (:function((any=, string) => string)) %typed: function((any=, string) => string)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((any=, string) => string), [%VS2.typed]: any
// CHECK-NEXT:  %6 = LoadParamInst (:any) %untyped: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: any, [%VS2.untyped]: any
// CHECK-NEXT:  %8 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: any, [%VS2.x]: any
// CHECK-NEXT:  %10 = LoadFrameInst (:any) %1: environment, [%VS2.c]: any
// CHECK-NEXT:  %11 = CheckedTypeCastInst (:classInstance(C)) %10: any, type(classInstance(C))
// CHECK-NEXT:  %12 = LoadFrameInst (:empty|object) %0: environment, [%VS0.fin]: empty|object
// CHECK-NEXT:  %13 = ThrowIfInst (:object) %12: empty|object, type(empty)
// CHECK-NEXT:  %14 = GetTemplateObjectInst (:any) 1: number, true: boolean, "": string, "": string
// CHECK-NEXT:  %15 = CallInst [njsf] (:string) %13: object, %fin(): functionCode((this: classInstance(C), any=, string) => string), true: boolean, empty: any, undefined: undefined, %11: classInstance(C), %14: any, "a": string
// CHECK-NEXT:  %16 = LoadFrameInst (:any) %0: environment, [%VS0.C]: any
// CHECK-NEXT:  %17 = CheckedTypeCastInst (:classConstructor(C)) %16: any, type(classConstructor(C))
// CHECK-NEXT:  %18 = LoadFrameInst (:empty|object) %0: environment, [%VS0.stat]: empty|object
// CHECK-NEXT:  %19 = ThrowIfInst (:object) %18: empty|object, type(empty)
// CHECK-NEXT:  %20 = GetTemplateObjectInst (:any) 2: number, true: boolean, "": string
// CHECK-NEXT:  %21 = CallInst [njsf] (:number) %19: object, %stat(): functionCode((this: classConstructor(C), any=) => number), true: boolean, empty: any, undefined: undefined, %17: classConstructor(C), %20: any
// CHECK-NEXT:  %22 = LoadFrameInst (:empty|object) %0: environment, [%VS0.SH_call]: empty|object
// CHECK-NEXT:  %23 = ThrowIfInst (:object) %22: empty|object, type(empty)
// CHECK-NEXT:  %24 = LoadFrameInst (:any) %0: environment, [%VS0.Callable]: any
// CHECK-NEXT:  %25 = CheckedTypeCastInst (:classConstructor(Callable)) %24: any, type(classConstructor(Callable))
// CHECK-NEXT:  %26 = GetTemplateObjectInst (:any) 3: number, true: boolean, "": string
// CHECK-NEXT:  %27 = CallInst [njsf] (:number) %23: object, %SH_call(): functionCode((this: classConstructor(Callable), any=) => number), true: boolean, empty: any, undefined: undefined, %25: classConstructor(Callable), %26: any
// CHECK-NEXT:  %28 = LoadFrameInst (:any) %1: environment, [%VS2.typed]: any
// CHECK-NEXT:  %29 = CheckedTypeCastInst (:function((any=, string) => string)) %28: any, type(function((any=, string) => string))
// CHECK-NEXT:  %30 = GetTemplateObjectInst (:any) 4: number, true: boolean, "": string, "": string
// CHECK-NEXT:  %31 = LoadFrameInst (:any) %1: environment, [%VS2.x]: any
// CHECK-NEXT:  %32 = CheckedTypeCastInst (:string) %31: any, type(string)
// CHECK-NEXT:  %33 = CallInst [njsf] (:string) %29: function((any=, string) => string), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %30: any, %32: string
// CHECK-NEXT:  %34 = LoadFrameInst (:any) %1: environment, [%VS2.untyped]: any
// CHECK-NEXT:  %35 = GetTemplateObjectInst (:any) 5: number, true: boolean, "": string, "": string
// CHECK-NEXT:  %36 = LoadFrameInst (:any) %1: environment, [%VS2.x]: any
// CHECK-NEXT:  %37 = CallInst (:any) %34: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %35: any, %36: any
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
