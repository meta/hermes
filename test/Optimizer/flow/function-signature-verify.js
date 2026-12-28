/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -O -verify-ir -Xdump-functions=global,keep,opt -dump-ir %s | %FileCheck %s

// -verify-ir verifies after every pass. FuncSigOpts passes 0 for the unused
// `s` of `keep` and types it any, and TypeInference then types it uint31. Both
// are outside the signature, which the type of an unused parameter may be.
// TypeInference narrows the optional `x` of `opt`, never
// passed, to undefined while `x` still has users; undefined is within the
// signature only because the parameter is optional. Both functions are too
// large to inline and have two call sites.

'use strict';

function keep(x: number, s: string): number {
  let r: number = x;
  r = r * 3 + 1; r = r * 3 + 2; r = r * 3 + 3; r = r * 3 + 4;
  r = r * 3 + 5; r = r * 3 + 6; r = r * 3 + 7; r = r * 3 + 8;
  r = r * 3 + 9; r = r * 3 + 10; r = r * 3 + 11; r = r * 3 + 12;
  r = r * 3 + 13; r = r * 3 + 14; r = r * 3 + 15; r = r * 3 + 16;
  r = r * 3 + 17; r = r * 3 + 18; r = r * 3 + 19; r = r * 3 + 20;
  r = r * 3 + 21; r = r * 3 + 22; r = r * 3 + 23; r = r * 3 + 24;
  r = r * 3 + 25; r = r * 3 + 26; r = r * 3 + 27; r = r * 3 + 28;
  r = r * 3 + 29; r = r * 3 + 30; r = r * 3 + 31; r = r * 3 + 32;
  return r;
}

function opt(x?: number): number {
  let r: number = x === void 0 ? -1 : x;
  r = r * 3 + 1; r = r * 3 + 2; r = r * 3 + 3; r = r * 3 + 4;
  r = r * 3 + 5; r = r * 3 + 6; r = r * 3 + 7; r = r * 3 + 8;
  r = r * 3 + 9; r = r * 3 + 10; r = r * 3 + 11; r = r * 3 + 12;
  r = r * 3 + 13; r = r * 3 + 14; r = r * 3 + 15; r = r * 3 + 16;
  r = r * 3 + 17; r = r * 3 + 18; r = r * 3 + 19; r = r * 3 + 20;
  r = r * 3 + 21; r = r * 3 + 22; r = r * 3 + 23; r = r * 3 + 24;
  r = r * 3 + 25; r = r * 3 + 26; r = r * 3 + 27; r = r * 3 + 28;
  r = r * 3 + 29; r = r * 3 + 30; r = r * 3 + 31; r = r * 3 + 32;
  return r;
}

let sink: number = keep(1, 'a') + keep(2, 'b') + opt() + opt();

// CHECK-LABEL: function global(): undefined
// CHECK: CallInst [njsf] (:number) %{{[0-9]+}}: function((number, string) => number), %keep(): functionCode((number, string) => number), true: boolean, empty: any, undefined: undefined, 0: uint31, 1: uint31, 0: uint31{{$}}
// CHECK-NEXT: CallInst [njsf] (:number) %{{[0-9]+}}: function((number, string) => number), %keep(): functionCode((number, string) => number), true: boolean, empty: any, undefined: undefined, 0: uint31, 2: uint31, 0: uint31{{$}}
// CHECK: CallInst [njsf] (:number) %{{[0-9]+}}: function((number=) => number), %opt(): functionCode((number=) => number), true: boolean, empty: any, undefined: undefined, 0: uint31{{$}}
// CHECK-NEXT: CallInst [njsf] (:number) %{{[0-9]+}}: function((number=) => number), %opt(): functionCode((number=) => number), true: boolean, empty: any, undefined: undefined, 0: uint31{{$}}
// CHECK-LABEL: function keep(x: uint31, s: uint31): number [allCallsitesKnownInStrictMode,typed]
// CHECK-LABEL: function opt(x: undefined): number [allCallsitesKnownInStrictMode,typed]
