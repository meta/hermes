/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -commonjs -dump-sema %s 2>&1 | %FileCheck %s --match-full-lines --implicit-check-not=warning

'use strict';

// A type can have the same name as a variable.
import {type A, b as c} from 'a';
import type {D} from 'a';
import typeof E from 'a';
function A() {}
class D {}
const E = 1;

// These names aren't variables of this module.
export {f as g} from 'a';
export * as h from 'a';
export type {I as J} from 'a';
export {c as k};
declare export {l as m};
declare export {n} from 'a';

// CHECK:    {{ *}}Decl %d.{{[0-9]+}} 'c' Import
// CHECK-NEXT:{{ *}}Decl %d.{{[0-9]+}} 'A' Var
// CHECK-NEXT:{{ *}}Decl %d.{{[0-9]+}} 'D' Class
// CHECK-NEXT:{{ *}}Decl %d.{{[0-9]+}} 'E' Const
