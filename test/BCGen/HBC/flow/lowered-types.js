/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O4 -fstatic-builtins -Xdump-functions=builtin,imul,argsLength,argsField -dump-lir %s | %FileCheck --match-full-lines %s

// Instructions that are lowered to others must keep their type, because their
// users rely on it.

'use strict';

(function (sink: any) {
  // Inlining makes the builtin the callee of a typed call.
  const invoke: any = (f: (x: number) => number): number => f(-1.5) * 2;
  sink(function builtin(): any {
    return invoke(Math.abs);
  });

  // In the others, the typed function is inlined in code that is never reached,
  // for a value of another type.
  const concat: any = (f: () => string): string => f() + 'a';
  sink(function imul(v: any): any {
    const f: any = Math.imul;
    return typeof f === 'string' ? concat(f) : 0.5;
  });

  const stringLength: any = (s: string): number => s.length * 2;
  sink(function argsLength() {
    const a: any = arguments;
    return typeof a === 'string' ? stringLength(a) : 0.5;
  });

  // The field is in different slots, so it is loaded by name.
  type Union = {x: number, y: number} | {a: string, x: number};
  const field: any = (o: Union): number => o.x * 2;
  sink(function argsField() {
    const a: any = arguments;
    return typeof a === 'string' ? field(a) : 0.5;
  });
})((globalThis: any).sink);

// CHECK-LABEL:function builtin(): number{{.*}}
// CHECK:  [[RES:%[0-9]+]] = CallBuiltinInst (:number) [Math.abs]: {{.*}}
// CHECK:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES]]: number, %{{[0-9]+}}: {{.*}}
// CHECK:function_end

// CHECK-LABEL:function imul(v: any): {{.*}}
// CHECK:  [[IMUL:%[0-9]+]] = ImulInst {{.*}}
// CHECK-NEXT:  [[RES:%[0-9]+]] = UnionNarrowTrustedInst (:string) [[IMUL]]: {{.*}}
// CHECK-NEXT:  %{{[0-9]+}} = HBCStringConcatInst (:string) [[RES]]: string, %{{[0-9]+}}: string
// CHECK:function_end

// CHECK-LABEL:function argsLength(): number{{.*}}
// CHECK:  [[RES:%[0-9]+]] = LIRGetArgumentsLengthInst (:number) {{.*}}
// CHECK:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES]]: number, %{{[0-9]+}}: {{.*}}
// CHECK:function_end

// CHECK-LABEL:function argsField(): number{{.*}}
// CHECK:  [[RES:%[0-9]+]] = LIRGetArgumentsPropByValStrictInst (:number) {{.*}}
// CHECK:  %{{[0-9]+}} = FMultiplyInst (:number) [[RES]]: number, %{{[0-9]+}}: {{.*}}
// CHECK:function_end
