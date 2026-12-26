/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcustom-opt=simplestackpromotion,mem2reg,typeinference,instsimplify,functionanalysis,inlining -Xdump-functions=frame,phi,unary,binary,compare,addString,parent,other,returned -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -Xcustom-opt=typeinference,functionanalysis,simplestackpromotion,inlining -Xdump-functions=stack -dump-ir %s | %FileCheck --match-full-lines --check-prefix=STACK %s
// RUN: %hermesc -typed -Xcustom-opt=simplestackpromotion,mem2reg,functionanalysis,typeinference,instsimplify,inlining -Xdump-functions=result -dump-ir %s | %FileCheck --match-full-lines --check-prefix=RESULT %s
// RUN: %hermesc -typed -O -Xdump-functions=phiLater,knownResult,ifNumber -dump-ir %s | %FileCheck --match-full-lines --check-prefix=OPT %s
// RUN: %hermesc -typed -Xenable-tdz -O -Xdump-functions=throwIf -dump-ir %s | %FileCheck --match-full-lines --check-prefix=TDZ %s

// A call through a variable of type any passes a value of type any to a typed
// parameter, and gets it back if the function returns the parameter. When such
// a call is inlined, or replaced by the argument that it returns, the value
// must be narrowed if an instruction relies on the type of the parameter or of
// the call.

'use strict';

function frame(v: any): any {
  const f: any = (x: number): any => (): number => x;
  return f(v);
}
// CHECK-LABEL:function frame(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// CHECK-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[X]]: number, [{{.*}}.x]: number
// CHECK:function_end

function stack(v: any): any {
  const f: any = (x: number): number => x;
  return f(v);
}
// STACK-LABEL:function stack(v: any): any{{.*}}
// STACK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// STACK-NEXT:{{ +}}StoreStackInst [[X]]: number, %{{[0-9]+}}: number
// STACK:function_end

function phi(v: any): any {
  const f: any = (x: number, c: any): number => (c ? x : 1) * 2;
  return f(v, v);
}
// CHECK-LABEL:function phi(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// CHECK:  %{{[0-9]+}} = PhiInst (:number) [[X]]: number, {{.*}}
// CHECK:function_end

// The phi is the only user of the call when the call is replaced by v. The
// multiplication relies on the type that the phi has at that time.
function phiLater(v: any, c: any): any {
  const f: any = (x: number): number => {
    'noinline';
    return x;
  };
  const p: number = c ? f(v) : 1;
  return p * 2;
}
// OPT-LABEL:function phiLater(v: any, c: any): number{{.*}}
// OPT:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// OPT:  [[PHI:%[0-9]+]] = PhiInst (:number) [[X]]: number, {{.*}}
// OPT-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[PHI]]: number, 2: {{.*}}
// OPT:function_end

// The check of y is removed after inlining, so that the multiplication uses the
// argument.
function throwIf(v: any): any {
  const f = (x: number): number => {
    let y: number = x;
    return ((): number => y * 2)();
  };
  const apply: any = (g: any): any => g(v);
  return apply(f);
}
// TDZ-LABEL:function throwIf(v: any): number{{.*}}
// TDZ:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// TDZ-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[X]]: number, 2: {{.*}}
// TDZ:function_end

function unary(v: any): any {
  const f: any = (x: number): number => -x;
  return f(v);
}
// CHECK-LABEL:function unary(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// CHECK-NEXT:  %{{[0-9]+}} = FNegate (:number) [[X]]: number
// CHECK:function_end

function binary(v: any): any {
  const f: any = (x: number): number => x * 2;
  return f(v);
}
// CHECK-LABEL:function binary(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// CHECK-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[X]]: number, 2: {{.*}}
// CHECK:function_end

function compare(v: any): any {
  const f: any = (x: number): boolean => x < 2;
  return f(v);
}
// CHECK-LABEL:function compare(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: any
// CHECK-NEXT:  %{{[0-9]+}} = FLessThanInst (:boolean) [[X]]: number, 2: {{.*}}
// CHECK:function_end

function addString(v: any): any {
  const f: any = (x: string): string => x + 'a';
  return f(v);
}
// CHECK-LABEL:function addString(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:string) %{{[0-9]+}}: any
// CHECK-NEXT:  %{{[0-9]+}} = StringConcatInst (:string) [[X]]: string, "a": string
// CHECK:function_end

class A {
  m(): number {
    return 1;
  }
}
class B extends A {
  m(): number {
    return 2;
  }
}
function parent(v: any): any {
  const f: any = (x: A): number => x.m();
  return f(v);
}
// CHECK-LABEL:function parent(v: any): any{{.*}}
// CHECK:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:classInstance(A)) %{{[0-9]+}}: any
// CHECK-NEXT:  %{{[0-9]+}} = TypedLoadParentInst ({{.*}}) [[X]]: classInstance(A)
// CHECK:function_end

function result(v: any): any {
  const f: any = (x: number, c: any): number => {
    if (c) return x;
    return 1;
  };
  return f(v, v) * 2;
}
// RESULT-LABEL:function result(v: any): number{{.*}}
// RESULT:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES:%[0-9]+]]: number, 2: {{.*}}
// RESULT:  [[PHI:%[0-9]+]] = PhiInst (:any) {{.*}}
// RESULT-NEXT:  [[RES]] = UnionNarrowTrustedInst (:number) [[PHI]]: any
// RESULT:function_end

// The call of f stays, but InstSimplify knows what it returns.
function knownResult(v: any): any {
  const f: any = (x: number): number => {
    'noinline';
    return x;
  };
  return f(v) * 2;
}
// OPT-LABEL:function knownResult(v: any): number{{.*}}
// OPT:  %{{[0-9]+}} = CallInst (:number) %{{.*}}, [[ARG:%[0-9]+]]: any
// OPT-NEXT:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) [[ARG]]: any
// OPT-NEXT:  %{{[0-9]+}} = FMultiplyInst (:number) [[X]]: number, 2: {{.*}}
// OPT:function_end

// Only strings are passed to ifNumber, so it never calls second. InstSimplify
// replaces the call by v before TypeInference finds that v is a string, which a
// function that returns a number cannot return.
function neverReached(q: any): any {
  const second: any = (k: any, x: number): number => {
    'noinline';
    return k == null ? 1.5 : x;
  };
  const wrap: any = (k: any, x: any): any => {
    'noinline';
    return k == null ? 1 : x;
  };
  const ifNumber = (v: any): number => {
    'noinline';
    if (typeof v === 'number') return second(0, v);
    return 0.5;
  };
  return ifNumber(wrap(0, `a${q}`)) + ifNumber(wrap(0, `b${q}`)) + second(0, .5);
}
// OPT-LABEL:arrow ifNumber(v: string): number{{.*}}
// OPT:  [[V:%[0-9]+]] = LoadParamInst (:string) %v: string
// OPT:  [[X:%[0-9]+]] = UnionNarrowTrustedInst (:number) [[V]]: string
// OPT-NEXT:{{ +}}ReturnInst [[X]]: number
// OPT:function_end

// These instructions accept any value: no narrow.
function other(v: any): any {
  const f: any = (x: number): any => ({x, t: typeof x});
  return f(v);
}
// CHECK-LABEL:function other(v: any): any{{.*}}
// CHECK-NOT:{{.*}}UnionNarrowTrustedInst (:number){{.*}}
// CHECK:  %{{[0-9]+}} = AllocTypedObjectInst (:object) empty: any, "x": string, %{{[0-9]+}}: any, {{.*}}
// CHECK-NOT:{{.*}}UnionNarrowTrustedInst (:number){{.*}}
// CHECK:function_end

// The return in f is not part of the inlined code, and that of returned accepts
// any value: no narrow.
function returned(v: any): any {
  const f: any = (x: number): number => x;
  return f(v);
}
// CHECK-LABEL:function returned(v: any): any{{.*}}
// CHECK:  [[V:%[0-9]+]] = LoadParamInst (:any) %v: any
// CHECK:{{ +}}ReturnInst [[V]]: any
// CHECK:function_end

(globalThis: any).use = [
  frame, stack, phi, phiLater, throwIf, unary, binary, compare, addString, B,
  parent, result, knownResult, neverReached, other, returned,
];
