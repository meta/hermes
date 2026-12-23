/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: sed -e 's/@ORDER@/c1 ? {v: t0} : c2 ? {v: t1} : {v: t2}/' %s > %t1.js
// RUN: %shermes --typed --dump-sema -fno-std-globals %t1.js | %FileCheck %s --check-prefix=O012 --match-full-lines
// RUN: sed -e 's/@ORDER@/c1 ? {v: t1} : c2 ? {v: t0} : {v: t2}/' %s > %t2.js
// RUN: %shermes --typed --dump-sema -fno-std-globals %t2.js | %FileCheck %s --check-prefix=O102 --match-full-lines
// RUN: sed -e 's/@ORDER@/c1 ? {v: t2} : c2 ? {v: t1} : {v: t0}/' %s > %t3.js
// RUN: %shermes --typed --dump-sema -fno-std-globals %t3.js | %FileCheck %s --check-prefix=O210 --match-full-lines

// The types of dz 01a2832c-cafc, on which TypeInfo::compare is not
// transitive. The arms {v: T0}, {v: T1} and {v: T2} of the conditional's
// union reach a cycle, so they are looping and keep their source order,
// which each RUN line sets: the dump prints them in that order. (The dumper
// prints one representative of equal unions, so each order is a program of
// its own.)

// O012: %function.{{[0-9]+}} = function(c1: boolean, c2: boolean, t0: [[T0:%object.[0-9]+]], t1: [[T1:%object.[0-9]+]], t2: [[T2:%object.[0-9]+]]): void
// O012-NEXT: [[A:%object.[0-9]+]] = object({
// O012-NEXT:   v: [[T0]]
// O012-NEXT: })
// O012-NEXT: [[B:%object.[0-9]+]] = object({
// O012-NEXT:   v: [[T1]]
// O012-NEXT: })
// O012-NEXT: [[C:%object.[0-9]+]] = object({
// O012-NEXT:   v: [[T2]]
// O012-NEXT: })
// O012: [[U:%union.[0-9]+]] = union([[A]] | [[B]] | [[C]])
// O012: Decl %d.{{[0-9]+}} 'u' Const : [[U]]

// O102: %function.{{[0-9]+}} = function(c1: boolean, c2: boolean, t0: [[T0:%object.[0-9]+]], t1: [[T1:%object.[0-9]+]], t2: [[T2:%object.[0-9]+]]): void
// O102-NEXT: [[A:%object.[0-9]+]] = object({
// O102-NEXT:   v: [[T1]]
// O102-NEXT: })
// O102-NEXT: [[B:%object.[0-9]+]] = object({
// O102-NEXT:   v: [[T0]]
// O102-NEXT: })
// O102-NEXT: [[C:%object.[0-9]+]] = object({
// O102-NEXT:   v: [[T2]]
// O102-NEXT: })
// O102: [[U:%union.[0-9]+]] = union([[A]] | [[B]] | [[C]])
// O102: Decl %d.{{[0-9]+}} 'u' Const : [[U]]

// O210: %function.{{[0-9]+}} = function(c1: boolean, c2: boolean, t0: [[T0:%object.[0-9]+]], t1: [[T1:%object.[0-9]+]], t2: [[T2:%object.[0-9]+]]): void
// O210-NEXT: [[A:%object.[0-9]+]] = object({
// O210-NEXT:   v: [[T2]]
// O210-NEXT: })
// O210-NEXT: [[B:%object.[0-9]+]] = object({
// O210-NEXT:   v: [[T1]]
// O210-NEXT: })
// O210-NEXT: [[C:%object.[0-9]+]] = object({
// O210-NEXT:   v: [[T0]]
// O210-NEXT: })
// O210: [[U:%union.[0-9]+]] = union([[A]] | [[B]] | [[C]])
// O210: Decl %d.{{[0-9]+}} 'u' Const : [[U]]

type T0 = {a: T2};
type T1 = {a: T2, b: T0, c: T1};
type T2 = {a: T0, b: T0, c: T0};

function f(c1: boolean, c2: boolean, t0: T0, t1: T1, t2: T2): void {
  const u = @ORDER@;
}
