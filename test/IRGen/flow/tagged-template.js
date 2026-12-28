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

// CHECK:scope %VS0 [exports: any, C: uninit|classConstructor(C), fin: uninit|object, #priv: uninit|object, stat: uninit|object, Callable: uninit|classConstructor(Callable), SH_call: uninit|object, <fieldInitFuncVar:C>: object, ?C.prototype: classInstance(), ?Callable.prototype: classInstance(), main: function((classInstance(C), function((any=, string) => string), any=, any=) => any)]

// CHECK:scope %VS1 []

// CHECK:function private(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(C)) %<this>: classInstance(C)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS1: any, %1: environment
// CHECK-NEXT:  %3 = LoadFrameInst (:uninit|object) %1: environment, [%VS0.#priv]: uninit|object
// CHECK-NEXT:  %4 = ThrowIfInst (:object) %3: uninit|object, type(uninit)
// CHECK-NEXT:  %5 = GetTemplateObjectInst (:any) 0: uint31, true: boolean, "": string
// CHECK-NEXT:  %6 = CallInst [njsf] (:number) %4: object, %#priv(): functionCode((this: classInstance(C), any=) => number), true: boolean, empty: any, undefined: undefined, %0: classInstance(C), %5: any
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [c: classInstance(C), typed: function((any=, string) => string), untyped: any, x: any]

// CHECK:function main(c: classInstance(C), typed: function((any=, string) => string), untyped: any, x: any): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:classInstance(C)) %c: classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: classInstance(C), [%VS2.c]: classInstance(C)
// CHECK-NEXT:  %4 = LoadParamInst (:function((any=, string) => string)) %typed: function((any=, string) => string)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((any=, string) => string), [%VS2.typed]: function((any=, string) => string)
// CHECK-NEXT:  %6 = LoadParamInst (:any) %untyped: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: any, [%VS2.untyped]: any
// CHECK-NEXT:  %8 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: any, [%VS2.x]: any
// CHECK-NEXT:  %10 = LoadFrameInst (:classInstance(C)) %1: environment, [%VS2.c]: classInstance(C)
// CHECK-NEXT:  %11 = LoadFrameInst (:uninit|object) %0: environment, [%VS0.fin]: uninit|object
// CHECK-NEXT:  %12 = ThrowIfInst (:object) %11: uninit|object, type(uninit)
// CHECK-NEXT:  %13 = GetTemplateObjectInst (:any) 1: uint31, true: boolean, "": string, "": string
// CHECK-NEXT:  %14 = CallInst [njsf] (:string) %12: object, %fin(): functionCode((this: classInstance(C), any=, string) => string), true: boolean, empty: any, undefined: undefined, %10: classInstance(C), %13: any, "a": string
// CHECK-NEXT:  %15 = LoadFrameInst (:uninit|classConstructor(C)) %0: environment, [%VS0.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %16 = ThrowIfInst (:classConstructor(C)) %15: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %17 = LoadFrameInst (:uninit|object) %0: environment, [%VS0.stat]: uninit|object
// CHECK-NEXT:  %18 = ThrowIfInst (:object) %17: uninit|object, type(uninit)
// CHECK-NEXT:  %19 = GetTemplateObjectInst (:any) 2: uint31, true: boolean, "": string
// CHECK-NEXT:  %20 = CallInst [njsf] (:number) %18: object, %stat(): functionCode((this: classConstructor(C), any=) => number), true: boolean, empty: any, undefined: undefined, %16: classConstructor(C), %19: any
// CHECK-NEXT:  %21 = LoadFrameInst (:uninit|object) %0: environment, [%VS0.SH_call]: uninit|object
// CHECK-NEXT:  %22 = ThrowIfInst (:object) %21: uninit|object, type(uninit)
// CHECK-NEXT:  %23 = LoadFrameInst (:uninit|classConstructor(Callable)) %0: environment, [%VS0.Callable]: uninit|classConstructor(Callable)
// CHECK-NEXT:  %24 = ThrowIfInst (:classConstructor(Callable)) %23: uninit|classConstructor(Callable), type(uninit)
// CHECK-NEXT:  %25 = GetTemplateObjectInst (:any) 3: uint31, true: boolean, "": string
// CHECK-NEXT:  %26 = CallInst [njsf] (:number) %22: object, %SH_call(): functionCode((this: classConstructor(Callable), any=) => number), true: boolean, empty: any, undefined: undefined, %24: classConstructor(Callable), %25: any
// CHECK-NEXT:  %27 = LoadFrameInst (:function((any=, string) => string)) %1: environment, [%VS2.typed]: function((any=, string) => string)
// CHECK-NEXT:  %28 = GetTemplateObjectInst (:any) 4: uint31, true: boolean, "": string, "": string
// CHECK-NEXT:  %29 = LoadFrameInst (:any) %1: environment, [%VS2.x]: any
// CHECK-NEXT:  %30 = CheckedTypeCastInst (:string) %29: any, type(string)
// CHECK-NEXT:  %31 = CallInst [njsf] (:string) %27: function((any=, string) => string), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %28: any, %30: string
// CHECK-NEXT:  %32 = LoadFrameInst (:any) %1: environment, [%VS2.untyped]: any
// CHECK-NEXT:  %33 = GetTemplateObjectInst (:any) 5: uint31, true: boolean, "": string, "": string
// CHECK-NEXT:  %34 = LoadFrameInst (:any) %1: environment, [%VS2.x]: any
// CHECK-NEXT:  %35 = CallInst (:any) %32: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %33: any, %34: any
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
