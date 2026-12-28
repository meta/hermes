/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=mkTuple,mkObj,mkEmpty,rest,widen -typed -dump-ir -O %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --check-prefix=EXEC --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --check-prefix=EXEC --match-full-lines %s

// Typed tuple literals, object literals and object rest bindings are allocated
// as plain object and narrowed (trusted) to their lowered tuple(...) or
// exactObject(...) type, so returning them needs no runtime cast.

(function () {

function mkTuple(x: number): [number, string] {
  'noinline';
  return [x, 's'];
}

function mkObj(x: number): {x: number, y: string} {
  'noinline';
  return {x: x, y: 's'};
}

function mkEmpty(): {} {
  'noinline';
  return {};
}

function rest(o: {a: number, b: string, c: number}): {b: string, c: number} {
  'noinline';
  const {a, ...r} = o;
  return r;
}

// An object stored into bindings whose type is not its own exact type: Flow
// lets {x: number} flow into {+x: number | string}, since a readonly field is
// covariant, and so does the IR (DS6). The value reaches the typed static
// field and the return as it is, with neither a narrow nor a runtime cast,
// and type inference narrows the static field and the return type to the
// value's own type.
type RO = {+x: number | string};
class Store {
  static o: RO;
}
function widen(n: number): RO {
  'noinline';
  const o: {x: number} = {x: n};
  let local: RO = o;
  function read(): RO {
    return local;
  }
  Store.o = read();
  return o;
}

print(mkTuple(1)[0], mkTuple(2)[1], mkObj(3).x, mkObj(4).y, typeof mkEmpty());
// EXEC: 1 s 3 s object
print(rest({a: 1, b: 'b', c: 2}).b, rest({a: 3, b: 'd', c: 4}).c);
// EXEC-NEXT: b 4
print(widen(5).x, Store.o.x);
// EXEC-NEXT: 5 5

})();

// Auto-generated content below. Please do not modify manually.

// CHECK:function mkTuple(x: uint31): tuple(number, string) [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:uint31) %x: uint31
// CHECK-NEXT:  %1 = AllocTypedObjectInst (:object) empty: any, "0": string, %0: uint31, "1": string, "s": string
// CHECK-NEXT:  %2 = UnionNarrowTrustedInst (:tuple(number, string)) %1: object
// CHECK-NEXT:       ReturnInst %2: tuple(number, string)
// CHECK-NEXT:function_end

// CHECK:function mkObj(x: uint31): exactObject(x: number, y: string) [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:uint31) %x: uint31
// CHECK-NEXT:  %1 = AllocTypedObjectInst (:object) empty: any, "x": string, %0: uint31, "y": string, "s": string
// CHECK-NEXT:  %2 = UnionNarrowTrustedInst (:exactObject(x: number, y: string)) %1: object
// CHECK-NEXT:       ReturnInst %2: exactObject(x: number, y: string)
// CHECK-NEXT:function_end

// CHECK:function mkEmpty(): exactObject() [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %1 = UnionNarrowTrustedInst (:exactObject()) %0: object
// CHECK-NEXT:       ReturnInst %1: exactObject()
// CHECK-NEXT:function_end

// CHECK:function rest(o: exactObject(a: number, b: string, c: number)): exactObject(b: string, c: number) [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:exactObject(a: number, b: string, c: number)) %o: exactObject(a: number, b: string, c: number)
// CHECK-NEXT:  %1 = PrLoadInst (:string) %0: exactObject(a: number, b: string, c: number), 1: uint31, "b": string
// CHECK-NEXT:  %2 = PrLoadInst (:number) %0: exactObject(a: number, b: string, c: number), 2: uint31, "c": string
// CHECK-NEXT:  %3 = AllocTypedObjectInst (:object) empty: any, "b": string, %1: string, "c": string, %2: number
// CHECK-NEXT:  %4 = UnionNarrowTrustedInst (:exactObject(b: string, c: number)) %3: object
// CHECK-NEXT:       ReturnInst %4: exactObject(b: string, c: number)
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [o: uninit|exactObject(x: number)]

// CHECK:function widen(n: uint31): exactObject(x: number) [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = AllocTypedObjectInst (:object) empty: any, "x": string, 5: uint31
// CHECK-NEXT:  %2 = UnionNarrowTrustedInst (:exactObject(x: number)) %1: object
// CHECK-NEXT:       StoreFrameInst %0: environment, %2: exactObject(x: number), [%VS0.o]: uninit|exactObject(x: number)
// CHECK-NEXT:       ReturnInst %2: exactObject(x: number)
// CHECK-NEXT:function_end
