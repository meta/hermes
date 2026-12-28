/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermesc -typed -fno-std-globals -O -Xdump-functions=closure,maybe -dump-ir %s | %FileCheck --match-full-lines --check-prefix=OPT %s

// Each variable has the IR type of its declaration. One whose type has no
// default value is uninit until it is assigned, and its loads are checked.
// Functions, and parameters of functions without default values, always have a
// value before they can be read.

'use strict';

(function () {
  class C {}
  function vars(n: number, c: C): void {
    let s: string = 'a';
    let u: ?number;
    let o: C;
    let any1;
    let p: c_ptr;
    o = c;
    n = 1;
    p = p;
    print(s, u, o, any1, n, c, vars);
  }

  // Names and parameters.
  function names(a: number, b: C = new C()): void {
    const f = function self(n: number): number {
      return n > 0 ? self(n - 1) : 0;
    };
    const {x, y: [z]}: {x: string, y: [C]} = {x: 'x', y: [b]};
    try {
      print(a, b, f, x, z);
    } catch (e) {
      print(e);
    }
  }

  // Members of a class that are in variables.
  class M {
    static n: number;
    static c: C;
    static f(): number { return M.n; }
    @Hermes.final
    m(): C { return M.c; }
  }

  // Loads of a captured variable need no check if its type has a default.
  let count: number;
  function closure(): number {
    'noinline';
    count = count + 1;
    return count;
  }

  // Not all paths assign the variable.
  function maybe(b: boolean): number {
    'noinline';
    let x: number;
    if (b) x = 7;
    return x;
  }
  print(vars, names, M.f(), new M().m(), closure(), maybe(print()));
})();

// OPT-LABEL:function closure(): number{{.*}}
// OPT-NOT:{{.*}}(CheckedTypeCast|ThrowIf)Inst{{.*}}
// OPT:  [[COUNT:%[0-9]+]] = LoadFrameInst (:number) {{.*}}
// OPT-NEXT:  [[SUM:%[0-9]+]] = FAddInst (:number) [[COUNT]]: number, 1: {{.*}}
// OPT-NEXT:{{ +}}StoreFrameInst {{.*}}, [[SUM]]: number, {{.*}}
// OPT-NEXT:{{ +}}ReturnInst [[SUM]]: number
// OPT-NEXT:function_end

// OPT-LABEL:function maybe(b: {{.*}}
// OPT:  [[X:%[0-9]+]] = PhiInst (:{{.*}}) 7: {{.*}}, 0: {{.*}}
// OPT-NEXT:{{ +}}ReturnInst [[X]]: {{.*}}
// OPT-NEXT:function_end

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %1: any
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:  %4 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %5 = UnionNarrowTrustedInst (:exactObject()) %4: object
// CHECK-NEXT:  %6 = CallInst [njsf] (:any) %3: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %5: exactObject()
// CHECK-NEXT:       StoreStackInst %6: any, %1: any
// CHECK-NEXT:  %8 = LoadStackInst (:any) %1: any
// CHECK-NEXT:       ReturnInst %8: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [exports: any]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %1: environment, %VS1: any, %" 1#"(): functionCode(untyped)
// CHECK-NEXT:  %5 = CallInst [njsf] (:any) %4: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [C: uninit|classConstructor(C), vars: function((number, classInstance(C)) => undefined), names: function((number, classInstance(C)=) => undefined), M: uninit|classConstructor(M), m: uninit|object, n: number, c: uninit|classInstance(C), f: uninit|object, count: number, closure: function(() => number), maybe: function((boolean) => number), ?C.prototype: classInstance(), ?M.prototype: classInstance()]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.M]: uninit|classConstructor(M)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.m]: uninit|object
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS2.n]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.c]: uninit|classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS2.f]: uninit|object
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS2.count]: number
// CHECK-NEXT:  %9 = CreateFunctionInst (:function((number, classInstance(C)) => undefined)) %1: environment, %VS2: any, %vars(): functionCode((number, classInstance(C)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: function((number, classInstance(C)) => undefined), [%VS2.vars]: function((number, classInstance(C)) => undefined)
// CHECK-NEXT:  %11 = CreateFunctionInst (:function((number, classInstance(C)=) => undefined)) %1: environment, %VS2: any, %names(): functionCode((number, classInstance(C)=) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: function((number, classInstance(C)=) => undefined), [%VS2.names]: function((number, classInstance(C)=) => undefined)
// CHECK-NEXT:  %13 = CreateFunctionInst (:function(() => number)) %1: environment, %VS2: any, %closure(): functionCode(() => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: function(() => number), [%VS2.closure]: function(() => number)
// CHECK-NEXT:  %15 = CreateFunctionInst (:function((boolean) => number)) %1: environment, %VS2: any, %maybe(): functionCode((boolean) => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: function((boolean) => number), [%VS2.maybe]: function((boolean) => number)
// CHECK-NEXT:  %17 = CreateFunctionInst (:classConstructor(C)) %1: environment, %VS2: any, %C(): functionCode((this: classInstance(C)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %17: classConstructor(C), [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %19 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %20 = UnionNarrowTrustedInst (:classInstance()) %19: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %20: classInstance(), [%VS2.?C.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %20: classInstance(), %17: classConstructor(C), "prototype": string
// CHECK-NEXT:  %23 = CreateFunctionInst (:function((this: classInstance(M)) => classInstance(C))) %1: environment, %VS2: any, %m(): functionCode((this: classInstance(M)) => classInstance(C))
// CHECK-NEXT:        StoreFrameInst %1: environment, %23: function((this: classInstance(M)) => classInstance(C)), [%VS2.m]: uninit|object
// CHECK-NEXT:  %25 = CreateFunctionInst (:function((this: classConstructor(M)) => number)) %1: environment, %VS2: any, %f(): functionCode((this: classConstructor(M)) => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: function((this: classConstructor(M)) => number), [%VS2.f]: uninit|object
// CHECK-NEXT:  %27 = CreateFunctionInst (:classConstructor(M)) %1: environment, %VS2: any, %M(): functionCode((this: classInstance(M)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %27: classConstructor(M), [%VS2.M]: uninit|classConstructor(M)
// CHECK-NEXT:  %29 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %30 = UnionNarrowTrustedInst (:classInstance()) %29: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %30: classInstance(), [%VS2.?M.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %30: classInstance(), %27: classConstructor(M), "prototype": string
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.count]: number
// CHECK-NEXT:  %34 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %35 = LoadFrameInst (:function((number, classInstance(C)) => undefined)) %1: environment, [%VS2.vars]: function((number, classInstance(C)) => undefined)
// CHECK-NEXT:  %36 = LoadFrameInst (:function((number, classInstance(C)=) => undefined)) %1: environment, [%VS2.names]: function((number, classInstance(C)=) => undefined)
// CHECK-NEXT:  %37 = LoadFrameInst (:uninit|classConstructor(M)) %1: environment, [%VS2.M]: uninit|classConstructor(M)
// CHECK-NEXT:  %38 = ThrowIfInst (:classConstructor(M)) %37: uninit|classConstructor(M), type(uninit)
// CHECK-NEXT:  %39 = LoadFrameInst (:uninit|object) %1: environment, [%VS2.f]: uninit|object
// CHECK-NEXT:  %40 = ThrowIfInst (:object) %39: uninit|object, type(uninit)
// CHECK-NEXT:  %41 = CallInst [njsf] (:number) %40: object, %f(): functionCode((this: classConstructor(M)) => number), true: boolean, empty: any, undefined: undefined, %38: classConstructor(M)
// CHECK-NEXT:  %42 = LoadFrameInst (:uninit|classConstructor(M)) %1: environment, [%VS2.M]: uninit|classConstructor(M)
// CHECK-NEXT:  %43 = ThrowIfInst (:classConstructor(M)) %42: uninit|classConstructor(M), type(uninit)
// CHECK-NEXT:  %44 = LoadFrameInst (:classInstance()) %1: environment, [%VS2.?M.prototype]: classInstance()
// CHECK-NEXT:  %45 = AllocTypedObjectInst (:object) %44: classInstance()
// CHECK-NEXT:  %46 = UnionNarrowTrustedInst (:classInstance(M)) %45: object
// CHECK-NEXT:  %47 = LoadFrameInst (:uninit|object) %1: environment, [%VS2.m]: uninit|object
// CHECK-NEXT:  %48 = ThrowIfInst (:object) %47: uninit|object, type(uninit)
// CHECK-NEXT:  %49 = CallInst [njsf] (:classInstance(C)) %48: object, %m(): functionCode((this: classInstance(M)) => classInstance(C)), true: boolean, empty: any, undefined: undefined, %46: classInstance(M)
// CHECK-NEXT:  %50 = LoadFrameInst (:function(() => number)) %1: environment, [%VS2.closure]: function(() => number)
// CHECK-NEXT:  %51 = CallInst [njsf] (:number) %50: function(() => number), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %52 = LoadFrameInst (:function((boolean) => number)) %1: environment, [%VS2.maybe]: function((boolean) => number)
// CHECK-NEXT:  %53 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %54 = CallInst (:any) %53: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %55 = CheckedTypeCastInst (:boolean) %54: any, type(boolean)
// CHECK-NEXT:  %56 = CallInst [njsf] (:number) %52: function((boolean) => number), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %55: boolean
// CHECK-NEXT:  %57 = CallInst (:any) %34: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %35: function((number, classInstance(C)) => undefined), %36: function((number, classInstance(C)=) => undefined), %41: number, %49: classInstance(C), %51: number, %56: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [n: number, c: classInstance(C), s: string, u: undefined|null|number, o: uninit|classInstance(C), any1: any, p: number]

// CHECK:function vars(n: number, c: classInstance(C)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS3.n]: number
// CHECK-NEXT:  %4 = LoadParamInst (:classInstance(C)) %c: classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: classInstance(C), [%VS3.c]: classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS3.s]: string
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS3.u]: undefined|null|number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS3.o]: uninit|classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS3.any1]: any
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS3.p]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, "a": string, [%VS3.s]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS3.u]: undefined|null|number
// CHECK-NEXT:        StoreFrameInst %1: environment, uninit: uninit, [%VS3.o]: uninit|classInstance(C)
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS3.any1]: any
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS3.p]: number
// CHECK-NEXT:  %16 = LoadFrameInst (:classInstance(C)) %1: environment, [%VS3.c]: classInstance(C)
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: classInstance(C), [%VS3.o]: uninit|classInstance(C)
// CHECK-NEXT:        StoreFrameInst %1: environment, 1: uint31, [%VS3.n]: number
// CHECK-NEXT:  %19 = LoadFrameInst (:number) %1: environment, [%VS3.p]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: number, [%VS3.p]: number
// CHECK-NEXT:  %21 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %22 = LoadFrameInst (:string) %1: environment, [%VS3.s]: string
// CHECK-NEXT:  %23 = LoadFrameInst (:undefined|null|number) %1: environment, [%VS3.u]: undefined|null|number
// CHECK-NEXT:  %24 = LoadFrameInst (:uninit|classInstance(C)) %1: environment, [%VS3.o]: uninit|classInstance(C)
// CHECK-NEXT:  %25 = ThrowIfInst (:classInstance(C)) %24: uninit|classInstance(C), type(uninit)
// CHECK-NEXT:  %26 = LoadFrameInst (:any) %1: environment, [%VS3.any1]: any
// CHECK-NEXT:  %27 = LoadFrameInst (:number) %1: environment, [%VS3.n]: number
// CHECK-NEXT:  %28 = LoadFrameInst (:classInstance(C)) %1: environment, [%VS3.c]: classInstance(C)
// CHECK-NEXT:  %29 = LoadFrameInst (:function((number, classInstance(C)) => undefined)) %0: environment, [%VS2.vars]: function((number, classInstance(C)) => undefined)
// CHECK-NEXT:  %30 = CallInst (:any) %21: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %22: string, %23: undefined|null|number, %25: classInstance(C), %26: any, %27: number, %28: classInstance(C), %29: function((number, classInstance(C)) => undefined)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [a: number, b: uninit|classInstance(C), f: uninit|function((number) => number), x: string, z: uninit|classInstance(C), self: function((number) => number), e: any]

// CHECK:function names(a: number, b: undefined|classInstance(C)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS4.a]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS4.b]: uninit|classInstance(C)
// CHECK-NEXT:  %4 = LoadParamInst (:number) %a: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: number, [%VS4.a]: number
// CHECK-NEXT:  %6 = LoadParamInst (:undefined|classInstance(C)) %b: undefined|classInstance(C)
// CHECK-NEXT:  %7 = BinaryStrictlyNotEqualInst (:any) %6: undefined|classInstance(C), undefined: undefined
// CHECK-NEXT:       CondBranchInst %7: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %9 = UnionNarrowTrustedInst (:classInstance(C)) %6: undefined|classInstance(C)
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %11 = LoadFrameInst (:uninit|classConstructor(C)) %0: environment, [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %12 = ThrowIfInst (:classConstructor(C)) %11: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %13 = LoadFrameInst (:classInstance()) %0: environment, [%VS2.?C.prototype]: classInstance()
// CHECK-NEXT:  %14 = AllocTypedObjectInst (:object) %13: classInstance()
// CHECK-NEXT:  %15 = UnionNarrowTrustedInst (:classInstance(C)) %14: object
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %17 = PhiInst (:classInstance(C)) %9: classInstance(C), %BB1, %15: classInstance(C), %BB2
// CHECK-NEXT:        StoreFrameInst %1: environment, %17: classInstance(C), [%VS4.b]: uninit|classInstance(C)
// CHECK-NEXT:        StoreFrameInst %1: environment, uninit: uninit, [%VS4.f]: uninit|function((number) => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS4.x]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, uninit: uninit, [%VS4.z]: uninit|classInstance(C)
// CHECK-NEXT:  %22 = CreateFunctionInst (:function((number) => number)) %1: environment, %VS4: any, %self(): functionCode((number) => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %22: function((number) => number), [%VS4.self]: function((number) => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %22: function((number) => number), [%VS4.f]: uninit|function((number) => number)
// CHECK-NEXT:  %25 = LoadFrameInst (:uninit|classInstance(C)) %1: environment, [%VS4.b]: uninit|classInstance(C)
// CHECK-NEXT:  %26 = ThrowIfInst (:classInstance(C)) %25: uninit|classInstance(C), type(uninit)
// CHECK-NEXT:  %27 = AllocTypedObjectInst (:object) empty: any, "0": string, %26: classInstance(C)
// CHECK-NEXT:  %28 = UnionNarrowTrustedInst (:tuple(classInstance(C))) %27: object
// CHECK-NEXT:  %29 = AllocTypedObjectInst (:object) empty: any, "x": string, "x": string, "y": string, %28: tuple(classInstance(C))
// CHECK-NEXT:  %30 = UnionNarrowTrustedInst (:exactObject(x: string, y: tuple(classInstance(C)))) %29: object
// CHECK-NEXT:  %31 = PrLoadInst (:string) %30: exactObject(x: string, y: tuple(classInstance(C))), 0: uint31, "x": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %31: string, [%VS4.x]: string
// CHECK-NEXT:  %33 = PrLoadInst (:tuple(classInstance(C))) %30: exactObject(x: string, y: tuple(classInstance(C))), 1: uint31, "y": string
// CHECK-NEXT:  %34 = PrLoadInst (:classInstance(C)) %33: tuple(classInstance(C)), 0: uint31, "0": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %34: classInstance(C), [%VS4.z]: uninit|classInstance(C)
// CHECK-NEXT:        TryStartInst %BB4, %BB6
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %37 = CatchInst (:any)
// CHECK-NEXT:        StoreFrameInst %1: environment, %37: any, [%VS4.e]: any
// CHECK-NEXT:  %39 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %40 = LoadFrameInst (:any) %1: environment, [%VS4.e]: any
// CHECK-NEXT:  %41 = CallInst (:any) %39: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %40: any
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %44 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %45 = LoadFrameInst (:number) %1: environment, [%VS4.a]: number
// CHECK-NEXT:  %46 = LoadFrameInst (:uninit|classInstance(C)) %1: environment, [%VS4.b]: uninit|classInstance(C)
// CHECK-NEXT:  %47 = ThrowIfInst (:classInstance(C)) %46: uninit|classInstance(C), type(uninit)
// CHECK-NEXT:  %48 = LoadFrameInst (:uninit|function((number) => number)) %1: environment, [%VS4.f]: uninit|function((number) => number)
// CHECK-NEXT:  %49 = ThrowIfInst (:function((number) => number)) %48: uninit|function((number) => number), type(uninit)
// CHECK-NEXT:  %50 = LoadFrameInst (:string) %1: environment, [%VS4.x]: string
// CHECK-NEXT:  %51 = LoadFrameInst (:uninit|classInstance(C)) %1: environment, [%VS4.z]: uninit|classInstance(C)
// CHECK-NEXT:  %52 = ThrowIfInst (:classInstance(C)) %51: uninit|classInstance(C), type(uninit)
// CHECK-NEXT:  %53 = CallInst (:any) %44: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %45: number, %47: classInstance(C), %49: function((number) => number), %50: string, %52: classInstance(C)
// CHECK-NEXT:        TryEndInst %BB4, %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:function_end

// CHECK:scope %VS5 []

// CHECK:function closure(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:number) %0: environment, [%VS2.count]: number
// CHECK-NEXT:  %3 = BinaryAddInst (:any) %2: number, 1: uint31
// CHECK-NEXT:  %4 = CheckedTypeCastInst (:number) %3: any, type(number)
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: number, [%VS2.count]: number
// CHECK-NEXT:  %6 = LoadFrameInst (:number) %0: environment, [%VS2.count]: number
// CHECK-NEXT:       ReturnInst %6: number
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [b: boolean, x: number]

// CHECK:function maybe(b: boolean): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:boolean) %b: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: boolean, [%VS6.b]: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS6.x]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS6.x]: number
// CHECK-NEXT:  %6 = LoadFrameInst (:boolean) %1: environment, [%VS6.b]: boolean
// CHECK-NEXT:       CondBranchInst %6: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       StoreFrameInst %1: environment, 7: uint31, [%VS6.x]: number
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %11 = LoadFrameInst (:number) %1: environment, [%VS6.x]: number
// CHECK-NEXT:        ReturnInst %11: number
// CHECK-NEXT:function_end

// CHECK:scope %VS7 []

// CHECK:function C(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS8 []

// CHECK:function m(): classInstance(C) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:uninit|classConstructor(M)) %0: environment, [%VS2.M]: uninit|classConstructor(M)
// CHECK-NEXT:  %3 = ThrowIfInst (:classConstructor(M)) %2: uninit|classConstructor(M), type(uninit)
// CHECK-NEXT:  %4 = LoadFrameInst (:uninit|classInstance(C)) %0: environment, [%VS2.c]: uninit|classInstance(C)
// CHECK-NEXT:  %5 = ThrowIfInst (:classInstance(C)) %4: uninit|classInstance(C), type(uninit)
// CHECK-NEXT:       ReturnInst %5: classInstance(C)
// CHECK-NEXT:function_end

// CHECK:scope %VS9 []

// CHECK:function f(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS9: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:uninit|classConstructor(M)) %0: environment, [%VS2.M]: uninit|classConstructor(M)
// CHECK-NEXT:  %3 = ThrowIfInst (:classConstructor(M)) %2: uninit|classConstructor(M), type(uninit)
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %0: environment, [%VS2.n]: number
// CHECK-NEXT:       ReturnInst %4: number
// CHECK-NEXT:function_end

// CHECK:scope %VS10 []

// CHECK:function M(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS10: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS11 [n: number]

// CHECK:function self(n: number): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS4: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS11: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS11.n]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS11.n]: number
// CHECK-NEXT:  %5 = BinaryGreaterThanInst (:boolean) %4: number, 0: uint31
// CHECK-NEXT:       CondBranchInst %5: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %8 = LoadFrameInst (:function((number) => number)) %0: environment, [%VS4.self]: function((number) => number)
// CHECK-NEXT:  %9 = LoadFrameInst (:number) %1: environment, [%VS11.n]: number
// CHECK-NEXT:  %10 = BinarySubtractInst (:any) %9: number, 1: uint31
// CHECK-NEXT:  %11 = CheckedTypeCastInst (:number) %10: any, type(number)
// CHECK-NEXT:  %12 = CallInst [njsf] (:number) %8: function((number) => number), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %11: number
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %14 = PhiInst (:number) %12: number, %BB2, 0: uint31, %BB1
// CHECK-NEXT:        ReturnInst %14: number
// CHECK-NEXT:function_end
