/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -commonjs %s %S/cjs-es-exports-dep.js %S/cjs-es-exports-dep2.js %S/cjs-es-exports-dep3.js | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -commonjs %s %S/cjs-es-exports-dep.js %S/cjs-es-exports-dep2.js %S/cjs-es-exports-dep3.js | %FileCheck --match-full-lines %s

import * as dep from './cjs-es-exports-dep.js';
import f, {a, default as g, A as B} from './cjs-es-exports-dep.js';
import C from './cjs-es-exports-dep2.js';
export default function () {}

print(Object.keys(dep).join());
// CHECK: a,b,c,d,A,ns,D,h,C,default

// The default export has the key `default`.
print(f === g, f === dep.default, f.name);
// CHECK-NEXT: true true f

// This is also the name of an anonymous function or class.
print(exports.default.name, C.name, new dep.D().constructor.name);
// CHECK-NEXT: default default D

print(a, dep.b, dep.c.join(), JSON.stringify(dep.d), new B().e);
// CHECK-NEXT: 1 2 3,4 {"y":5} 6

print(dep.ns.default === C, dep.C === C, dep.h());
// CHECK-NEXT: true true 7
