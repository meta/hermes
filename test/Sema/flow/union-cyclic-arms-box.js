/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes --typed --dump-sema -fno-std-globals %s | %FileCheckOrRegen %s --match-full-lines

// Unions the checker builds keep their cyclic arms looping, so equal unions
// get equal partitions and the generic specialization cache finds them.
// f1: the types of dz 01a2832c-cafc, on which TypeInfo::compare is not
// transitive; the conditionals build the same union in two orders. f2: the
// annotated U and the conditional's union are equal. f3: nullable recursive
// arms, with NL = null | {next: NL}: {v: ?NL} | {v: number} built by a
// conditional and annotated, the same with {v: NL | void} arms, ?NL |
// number, and [?NL] | [number]. All but ?NL | number used to report a false
// "cannot implicitly cast" or "cannot assign" error on Box.

type T0 = {a: T2};
type T1 = {a: T2, b: T0, c: T1};
type T2 = {a: T0, b: T0, c: T0};
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
function mk<T>(x: T): Box<T> { return new Box<T>(x); }

function f1(c1: boolean, c2: boolean, t0: T0, t1: T1, t2: T2): void {
  const u = c1 ? {v: t0} : c2 ? {v: t1} : {v: t2};
  const w = c1 ? {v: t1} : c2 ? {v: t0} : {v: t2};
  let b = mk(u);
  b = mk(w);
}

type L = {next: L, x: number};
type U = {v: L} | {v: number};
function f2(c: boolean, l: L, n: number): void {
  const u = c ? {v: l} : {v: n};
  let b: Box<U> = mk(u);
}

type NL = null | {next: NL};
function f3(
  c: boolean,
  l: ?NL,
  n: number,
  m: NL | void,
  tl: [?NL],
  tn: [number],
): void {
  const u = c ? {v: l} : {v: n};
  let b: Box<{v: ?NL} | {v: number}> = mk(u);
  const w = c ? {v: n} : {v: m};
  b = mk(w);
  const x = c ? l : n;
  let bx: Box<?NL | number> = mk(x);
  const y = c ? tl : tn;
  let by: Box<[?NL] | [number]> = mk(y);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:%untyped_function.1 = untyped_function()
// CHECK-NEXT:%object.2 = object({
// CHECK-NEXT:  a: %object.4
// CHECK-NEXT:})
// CHECK-NEXT:%object.3 = object({
// CHECK-NEXT:  a: %object.4
// CHECK-NEXT:  b: %object.2
// CHECK-NEXT:  c: %object.3
// CHECK-NEXT:})
// CHECK-NEXT:%object.4 = object({
// CHECK-NEXT:  a: %object.2
// CHECK-NEXT:  b: %object.2
// CHECK-NEXT:  c: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.5 = object({
// CHECK-NEXT:  next: %object.5
// CHECK-NEXT:  x: number
// CHECK-NEXT:})
// CHECK-NEXT:%union.6 = union(%object.27 | %object.26)
// CHECK-NEXT:%function.7 = function(c1: boolean, c2: boolean, t0: %object.2, t1: %object.3, t2: %object.4): void
// CHECK-NEXT:%function.8 = function(c: boolean, l: %object.5, n: number): void
// CHECK-NEXT:%union.9 = union(void | null | %object.45)
// CHECK-NEXT:%tuple.10 = tuple(%union.9)
// CHECK-NEXT:%tuple.11 = tuple(number)
// CHECK-NEXT:%function.12 = function(c: boolean, l: %union.9, n: number, m: %union.9, tl: %tuple.10, tn: %tuple.11): void
// CHECK-NEXT:%object.13 = object({
// CHECK-NEXT:  v: %object.2
// CHECK-NEXT:})
// CHECK-NEXT:%object.14 = object({
// CHECK-NEXT:  v: %object.3
// CHECK-NEXT:})
// CHECK-NEXT:%object.15 = object({
// CHECK-NEXT:  v: %object.4
// CHECK-NEXT:})
// CHECK-NEXT:%union.16 = union(%object.14 | %object.15)
// CHECK-NEXT:%union.17 = union(%object.13 | %object.14 | %object.15)
// CHECK-NEXT:%union.18 = union(%object.13 | %object.15)
// CHECK-NEXT:%class.19 = class(Box {
// CHECK-NEXT:  %constructor: %function.21
// CHECK-NEXT:  %homeObject: %class.46
// CHECK-NEXT:  v: %union.17
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.20 = class_constructor(%class.19)
// CHECK-NEXT:%function.21 = function(this: %class.19, v: %union.17): void
// CHECK-NEXT:%function.22 = function(x: %union.17): %class.19
// CHECK-NEXT:%class.23 = class(Box {
// CHECK-NEXT:  %constructor: %function.25
// CHECK-NEXT:  %homeObject: %class.47
// CHECK-NEXT:  v: %union.6
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.24 = class_constructor(%class.23)
// CHECK-NEXT:%function.25 = function(this: %class.23, v: %union.6): void
// CHECK-NEXT:%object.26 = object({
// CHECK-NEXT:  v: %object.5
// CHECK-NEXT:})
// CHECK-NEXT:%object.27 = object({
// CHECK-NEXT:  v: number
// CHECK-NEXT:})
// CHECK-NEXT:%function.28 = function(x: %union.6): %class.23
// CHECK-NEXT:%union.29 = union(%object.27 | %object.41)
// CHECK-NEXT:%class.30 = class(Box {
// CHECK-NEXT:  %constructor: %function.32
// CHECK-NEXT:  %homeObject: %class.48
// CHECK-NEXT:  v: %union.29
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.31 = class_constructor(%class.30)
// CHECK-NEXT:%function.32 = function(this: %class.30, v: %union.29): void
// CHECK-NEXT:%union.33 = union(void | null | number | %object.45)
// CHECK-NEXT:%class.34 = class(Box {
// CHECK-NEXT:  %constructor: %function.36
// CHECK-NEXT:  %homeObject: %class.49
// CHECK-NEXT:  v: %union.33
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.35 = class_constructor(%class.34)
// CHECK-NEXT:%function.36 = function(this: %class.34, v: %union.33): void
// CHECK-NEXT:%union.37 = union(%tuple.11 | %tuple.10)
// CHECK-NEXT:%class.38 = class(Box {
// CHECK-NEXT:  %constructor: %function.40
// CHECK-NEXT:  %homeObject: %class.50
// CHECK-NEXT:  v: %union.37
// CHECK-NEXT:})
// CHECK-NEXT:%class_constructor.39 = class_constructor(%class.38)
// CHECK-NEXT:%function.40 = function(this: %class.38, v: %union.37): void
// CHECK-NEXT:%object.41 = object({
// CHECK-NEXT:  v: %union.9
// CHECK-NEXT:})
// CHECK-NEXT:%function.42 = function(x: %union.29): %class.30
// CHECK-NEXT:%function.43 = function(x: %union.33): %class.34
// CHECK-NEXT:%function.44 = function(x: %union.37): %class.38
// CHECK-NEXT:%object.45 = object({
// CHECK-NEXT:  next: %union.51
// CHECK-NEXT:})
// CHECK-NEXT:%class.46 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.47 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.48 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.49 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%class.50 = class( {
// CHECK-NEXT:})
// CHECK-NEXT:%union.51 = union(null | %object.45)

// CHECK:SemContext
// CHECK-NEXT:Func strict mayReachImplicitReturn
// CHECK-NEXT:    Scope %s.1
// CHECK-NEXT:        Decl %d.1 'exports' Parameter : any
// CHECK-NEXT:        Decl %d.2 'Box' Class
// CHECK-NEXT:        Decl %d.3 'mk' Var
// CHECK-NEXT:        Decl %d.4 'f1' Var : %function.7
// CHECK-NEXT:        Decl %d.5 'f2' Var : %function.8
// CHECK-NEXT:        Decl %d.6 'f3' Var : %function.12
// CHECK-NEXT:        Decl %d.7 'arguments' Var Arguments
// CHECK-NEXT:        Decl %d.8 'mk' Var : %function.22
// CHECK-NEXT:        Decl %d.9 'Box' Class : %class_constructor.20
// CHECK-NEXT:        Decl %d.10 'Box' Class : %class_constructor.24
// CHECK-NEXT:        Decl %d.11 'mk' Var : %function.28
// CHECK-NEXT:        Decl %d.12 'Box' Class : %class_constructor.31
// CHECK-NEXT:        Decl %d.13 'Box' Class : %class_constructor.35
// CHECK-NEXT:        Decl %d.14 'Box' Class : %class_constructor.39
// CHECK-NEXT:        Decl %d.15 'mk' Var : %function.42
// CHECK-NEXT:        Decl %d.16 'mk' Var : %function.43
// CHECK-NEXT:        Decl %d.17 'mk' Var : %function.44
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        hoistedFunction f1
// CHECK-NEXT:        hoistedFunction f2
// CHECK-NEXT:        hoistedFunction f3
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        hoistedFunction mk
// CHECK-NEXT:        Scope %s.2
// CHECK-NEXT:        Scope %s.3
// CHECK-NEXT:        Scope %s.4
// CHECK-NEXT:        Scope %s.5
// CHECK-NEXT:        Scope %s.6
// CHECK-NEXT:        Scope %s.7
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.8
// CHECK-NEXT:            Decl %d.18 'v' Parameter
// CHECK-NEXT:            Decl %d.19 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.9
// CHECK-NEXT:            Decl %d.20 'x' Parameter
// CHECK-NEXT:            Decl %d.21 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.10
// CHECK-NEXT:            Decl %d.22 'c1' Parameter : boolean
// CHECK-NEXT:            Decl %d.23 'c2' Parameter : boolean
// CHECK-NEXT:            Decl %d.24 't0' Parameter : %object.2
// CHECK-NEXT:            Decl %d.25 't1' Parameter : %object.3
// CHECK-NEXT:            Decl %d.26 't2' Parameter : %object.4
// CHECK-NEXT:            Decl %d.27 'u' Const : %union.17
// CHECK-NEXT:            Decl %d.28 'w' Const : %union.17
// CHECK-NEXT:            Decl %d.29 'b' Let : %class.19
// CHECK-NEXT:            Decl %d.30 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.11
// CHECK-NEXT:            Decl %d.31 'c' Parameter : boolean
// CHECK-NEXT:            Decl %d.32 'l' Parameter : %object.5
// CHECK-NEXT:            Decl %d.33 'n' Parameter : number
// CHECK-NEXT:            Decl %d.34 'u' Const : %union.6
// CHECK-NEXT:            Decl %d.35 'b' Let : %class.23
// CHECK-NEXT:            Decl %d.36 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.12
// CHECK-NEXT:            Decl %d.37 'c' Parameter : boolean
// CHECK-NEXT:            Decl %d.38 'l' Parameter : %union.9
// CHECK-NEXT:            Decl %d.39 'n' Parameter : number
// CHECK-NEXT:            Decl %d.40 'm' Parameter : %union.9
// CHECK-NEXT:            Decl %d.41 'tl' Parameter : %tuple.10
// CHECK-NEXT:            Decl %d.42 'tn' Parameter : %tuple.11
// CHECK-NEXT:            Decl %d.43 'u' Const : %union.29
// CHECK-NEXT:            Decl %d.44 'b' Let : %class.30
// CHECK-NEXT:            Decl %d.45 'w' Const : %union.29
// CHECK-NEXT:            Decl %d.46 'x' Const : %union.33
// CHECK-NEXT:            Decl %d.47 'bx' Let : %class.34
// CHECK-NEXT:            Decl %d.48 'y' Const : %union.37
// CHECK-NEXT:            Decl %d.49 'by' Let : %class.38
// CHECK-NEXT:            Decl %d.50 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.13
// CHECK-NEXT:            Decl %d.51 'x' Parameter : %union.17
// CHECK-NEXT:            Decl %d.52 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.14
// CHECK-NEXT:            Decl %d.53 'v' Parameter : %union.17
// CHECK-NEXT:            Decl %d.54 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.15
// CHECK-NEXT:            Decl %d.55 'v' Parameter : %union.6
// CHECK-NEXT:            Decl %d.56 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.16
// CHECK-NEXT:            Decl %d.57 'x' Parameter : %union.6
// CHECK-NEXT:            Decl %d.58 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.17
// CHECK-NEXT:            Decl %d.59 'v' Parameter : %union.29
// CHECK-NEXT:            Decl %d.60 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.18
// CHECK-NEXT:            Decl %d.61 'v' Parameter : %union.33
// CHECK-NEXT:            Decl %d.62 'arguments' Var Arguments
// CHECK-NEXT:    Func strict mayReachImplicitReturn
// CHECK-NEXT:        Scope %s.19
// CHECK-NEXT:            Decl %d.63 'v' Parameter : %union.37
// CHECK-NEXT:            Decl %d.64 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.20
// CHECK-NEXT:            Decl %d.65 'x' Parameter : %union.29
// CHECK-NEXT:            Decl %d.66 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.21
// CHECK-NEXT:            Decl %d.67 'x' Parameter : %union.33
// CHECK-NEXT:            Decl %d.68 'arguments' Var Arguments
// CHECK-NEXT:    Func strict noImplicitReturn
// CHECK-NEXT:        Scope %s.22
// CHECK-NEXT:            Decl %d.69 'x' Parameter : %union.37
// CHECK-NEXT:            Decl %d.70 'arguments' Var Arguments

// CHECK:FunctionExpression : %untyped_function.1
// CHECK-NEXT:    Id 'exports' [D:E:%d.1 'exports']
// CHECK-NEXT:    BlockStatement
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T0'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T2'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T1'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T2'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T1'
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'T2'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'a'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'b'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'c'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'T0'
// CHECK-NEXT:        ClassDeclaration Scope %s.3
// CHECK-NEXT:            Id 'Box' [D:E:%d.9 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.17
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.21
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.21
// CHECK-NEXT:                        Id 'v' [D:E:%d.53 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.17
// CHECK-NEXT:                                    MemberExpression : %union.17
// CHECK-NEXT:                                        ThisExpression : %class.19
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.53 'v'] : %union.17
// CHECK-NEXT:        ClassDeclaration Scope %s.4
// CHECK-NEXT:            Id 'Box' [D:E:%d.10 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.6
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.25
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.25
// CHECK-NEXT:                        Id 'v' [D:E:%d.55 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.6
// CHECK-NEXT:                                    MemberExpression : %union.6
// CHECK-NEXT:                                        ThisExpression : %class.23
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.55 'v'] : %union.6
// CHECK-NEXT:        ClassDeclaration Scope %s.5
// CHECK-NEXT:            Id 'Box' [D:E:%d.12 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.29
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.32
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.32
// CHECK-NEXT:                        Id 'v' [D:E:%d.59 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.29
// CHECK-NEXT:                                    MemberExpression : %union.29
// CHECK-NEXT:                                        ThisExpression : %class.30
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.59 'v'] : %union.29
// CHECK-NEXT:        ClassDeclaration Scope %s.6
// CHECK-NEXT:            Id 'Box' [D:E:%d.13 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.33
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.36
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.36
// CHECK-NEXT:                        Id 'v' [D:E:%d.61 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.33
// CHECK-NEXT:                                    MemberExpression : %union.33
// CHECK-NEXT:                                        ThisExpression : %class.34
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.61 'v'] : %union.33
// CHECK-NEXT:        ClassDeclaration Scope %s.7
// CHECK-NEXT:            Id 'Box' [D:E:%d.14 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty : %union.37
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition : %function.40
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression : %function.40
// CHECK-NEXT:                        Id 'v' [D:E:%d.63 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression : %union.37
// CHECK-NEXT:                                    MemberExpression : %union.37
// CHECK-NEXT:                                        ThisExpression : %class.38
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.63 'v'] : %union.37
// CHECK-NEXT:        ClassDeclaration Scope %s.2
// CHECK-NEXT:            Id 'Box' [D:E:%d.2 'Box']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:            ClassBody
// CHECK-NEXT:                ClassProperty
// CHECK-NEXT:                    Id 'v'
// CHECK-NEXT:                MethodDefinition
// CHECK-NEXT:                    Id 'constructor'
// CHECK-NEXT:                    FunctionExpression
// CHECK-NEXT:                        Id 'v' [D:E:%d.18 'v']
// CHECK-NEXT:                        BlockStatement
// CHECK-NEXT:                            ExpressionStatement
// CHECK-NEXT:                                AssignmentExpression
// CHECK-NEXT:                                    MemberExpression
// CHECK-NEXT:                                        ThisExpression
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                    Id 'v' [D:E:%d.18 'v']
// CHECK-NEXT:        FunctionDeclaration : %function.22
// CHECK-NEXT:            Id 'mk' [D:E:%d.8 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.51 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression : %class.19
// CHECK-NEXT:                        Id 'Box' [D:E:%d.9 'Box'] : %class_constructor.20
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.51 'x'] : %union.17
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.28
// CHECK-NEXT:            Id 'mk' [D:E:%d.11 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.57 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression : %class.23
// CHECK-NEXT:                        Id 'Box' [D:E:%d.10 'Box'] : %class_constructor.24
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.57 'x'] : %union.6
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.42
// CHECK-NEXT:            Id 'mk' [D:E:%d.15 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.65 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression : %class.30
// CHECK-NEXT:                        Id 'Box' [D:E:%d.12 'Box'] : %class_constructor.31
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.65 'x'] : %union.29
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.43
// CHECK-NEXT:            Id 'mk' [D:E:%d.16 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.67 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression : %class.34
// CHECK-NEXT:                        Id 'Box' [D:E:%d.13 'Box'] : %class_constructor.35
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.67 'x'] : %union.33
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.44
// CHECK-NEXT:            Id 'mk' [D:E:%d.17 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.69 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression : %class.38
// CHECK-NEXT:                        Id 'Box' [D:E:%d.14 'Box'] : %class_constructor.39
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.69 'x'] : %union.37
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration
// CHECK-NEXT:            Id 'mk' [D:E:%d.3 'mk']
// CHECK-NEXT:            Id 'x' [D:E:%d.20 'x']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                ReturnStatement
// CHECK-NEXT:                    NewExpression
// CHECK-NEXT:                        Id 'Box' [D:E:%d.2 'Box']
// CHECK-NEXT:                        TypeParameterInstantiation
// CHECK-NEXT:                            GenericTypeAnnotation
// CHECK-NEXT:                                Id 'T'
// CHECK-NEXT:                        Id 'x' [D:E:%d.20 'x']
// CHECK-NEXT:            TypeParameterDeclaration
// CHECK-NEXT:                TypeParameter
// CHECK-NEXT:        FunctionDeclaration : %function.7
// CHECK-NEXT:            Id 'f1' [D:E:%d.4 'f1']
// CHECK-NEXT:            Id 'c1' [D:E:%d.22 'c1']
// CHECK-NEXT:            Id 'c2' [D:E:%d.23 'c2']
// CHECK-NEXT:            Id 't0' [D:E:%d.24 't0']
// CHECK-NEXT:            Id 't1' [D:E:%d.25 't1']
// CHECK-NEXT:            Id 't2' [D:E:%d.26 't2']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.17
// CHECK-NEXT:                            Id 'c1' [D:E:%d.22 'c1'] : boolean
// CHECK-NEXT:                            ConditionalExpression : %union.16
// CHECK-NEXT:                                Id 'c2' [D:E:%d.23 'c2'] : boolean
// CHECK-NEXT:                                ObjectExpression : %object.15
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't2' [D:E:%d.26 't2'] : %object.4
// CHECK-NEXT:                                ObjectExpression : %object.14
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't1' [D:E:%d.25 't1'] : %object.3
// CHECK-NEXT:                            ObjectExpression : %object.13
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 't0' [D:E:%d.24 't0'] : %object.2
// CHECK-NEXT:                        Id 'u' [D:E:%d.27 'u']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.17
// CHECK-NEXT:                            Id 'c1' [D:E:%d.22 'c1'] : boolean
// CHECK-NEXT:                            ConditionalExpression : %union.18
// CHECK-NEXT:                                Id 'c2' [D:E:%d.23 'c2'] : boolean
// CHECK-NEXT:                                ObjectExpression : %object.15
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't2' [D:E:%d.26 't2'] : %object.4
// CHECK-NEXT:                                ObjectExpression : %object.13
// CHECK-NEXT:                                    Property
// CHECK-NEXT:                                        Id 'v'
// CHECK-NEXT:                                        Id 't0' [D:E:%d.24 't0'] : %object.2
// CHECK-NEXT:                            ObjectExpression : %object.14
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 't1' [D:E:%d.25 't1'] : %object.3
// CHECK-NEXT:                        Id 'w' [D:E:%d.28 'w']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        CallExpression : %class.19
// CHECK-NEXT:                            Id 'mk' [D:E:%d.8 'mk'] : %function.22
// CHECK-NEXT:                            Id 'u' [D:E:%d.27 'u'] : %union.17
// CHECK-NEXT:                        Id 'b' [D:E:%d.29 'b']
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : %class.19
// CHECK-NEXT:                        Id 'b' [D:E:%d.29 'b'] : %class.19
// CHECK-NEXT:                        CallExpression : %class.19
// CHECK-NEXT:                            Id 'mk' [D:E:%d.8 'mk'] : %function.22
// CHECK-NEXT:                            Id 'w' [D:E:%d.28 'w'] : %union.17
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'L'
// CHECK-NEXT:            ObjectTypeAnnotation
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'next'
// CHECK-NEXT:                    GenericTypeAnnotation
// CHECK-NEXT:                        Id 'L'
// CHECK-NEXT:                ObjectTypeProperty
// CHECK-NEXT:                    Id 'x'
// CHECK-NEXT:                    NumberTypeAnnotation
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'U'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'v'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'L'
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'v'
// CHECK-NEXT:                        NumberTypeAnnotation
// CHECK-NEXT:        FunctionDeclaration : %function.8
// CHECK-NEXT:            Id 'f2' [D:E:%d.5 'f2']
// CHECK-NEXT:            Id 'c' [D:E:%d.31 'c']
// CHECK-NEXT:            Id 'l' [D:E:%d.32 'l']
// CHECK-NEXT:            Id 'n' [D:E:%d.33 'n']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.6
// CHECK-NEXT:                            Id 'c' [D:E:%d.31 'c'] : boolean
// CHECK-NEXT:                            ObjectExpression : %object.27
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'n' [D:E:%d.33 'n'] : number
// CHECK-NEXT:                            ObjectExpression : %object.26
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'l' [D:E:%d.32 'l'] : %object.5
// CHECK-NEXT:                        Id 'u' [D:E:%d.34 'u']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        CallExpression : %class.23
// CHECK-NEXT:                            Id 'mk' [D:E:%d.11 'mk'] : %function.28
// CHECK-NEXT:                            Id 'u' [D:E:%d.34 'u'] : %union.6
// CHECK-NEXT:                        Id 'b' [D:E:%d.35 'b']
// CHECK-NEXT:        TypeAlias
// CHECK-NEXT:            Id 'NL'
// CHECK-NEXT:            UnionTypeAnnotation
// CHECK-NEXT:                NullLiteralTypeAnnotation
// CHECK-NEXT:                ObjectTypeAnnotation
// CHECK-NEXT:                    ObjectTypeProperty
// CHECK-NEXT:                        Id 'next'
// CHECK-NEXT:                        GenericTypeAnnotation
// CHECK-NEXT:                            Id 'NL'
// CHECK-NEXT:        FunctionDeclaration : %function.12
// CHECK-NEXT:            Id 'f3' [D:E:%d.6 'f3']
// CHECK-NEXT:            Id 'c' [D:E:%d.37 'c']
// CHECK-NEXT:            Id 'l' [D:E:%d.38 'l']
// CHECK-NEXT:            Id 'n' [D:E:%d.39 'n']
// CHECK-NEXT:            Id 'm' [D:E:%d.40 'm']
// CHECK-NEXT:            Id 'tl' [D:E:%d.41 'tl']
// CHECK-NEXT:            Id 'tn' [D:E:%d.42 'tn']
// CHECK-NEXT:            BlockStatement
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.29
// CHECK-NEXT:                            Id 'c' [D:E:%d.37 'c'] : boolean
// CHECK-NEXT:                            ObjectExpression : %object.27
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'n' [D:E:%d.39 'n'] : number
// CHECK-NEXT:                            ObjectExpression : %object.41
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'l' [D:E:%d.38 'l'] : %union.9
// CHECK-NEXT:                        Id 'u' [D:E:%d.43 'u']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        CallExpression : %class.30
// CHECK-NEXT:                            Id 'mk' [D:E:%d.15 'mk'] : %function.42
// CHECK-NEXT:                            Id 'u' [D:E:%d.43 'u'] : %union.29
// CHECK-NEXT:                        Id 'b' [D:E:%d.44 'b']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.29
// CHECK-NEXT:                            Id 'c' [D:E:%d.37 'c'] : boolean
// CHECK-NEXT:                            ObjectExpression : %object.41
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'm' [D:E:%d.40 'm'] : %union.9
// CHECK-NEXT:                            ObjectExpression : %object.27
// CHECK-NEXT:                                Property
// CHECK-NEXT:                                    Id 'v'
// CHECK-NEXT:                                    Id 'n' [D:E:%d.39 'n'] : number
// CHECK-NEXT:                        Id 'w' [D:E:%d.45 'w']
// CHECK-NEXT:                ExpressionStatement
// CHECK-NEXT:                    AssignmentExpression : %class.30
// CHECK-NEXT:                        Id 'b' [D:E:%d.44 'b'] : %class.30
// CHECK-NEXT:                        CallExpression : %class.30
// CHECK-NEXT:                            Id 'mk' [D:E:%d.15 'mk'] : %function.42
// CHECK-NEXT:                            Id 'w' [D:E:%d.45 'w'] : %union.29
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.33
// CHECK-NEXT:                            Id 'c' [D:E:%d.37 'c'] : boolean
// CHECK-NEXT:                            Id 'n' [D:E:%d.39 'n'] : number
// CHECK-NEXT:                            Id 'l' [D:E:%d.38 'l'] : %union.9
// CHECK-NEXT:                        Id 'x' [D:E:%d.46 'x']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        CallExpression : %class.34
// CHECK-NEXT:                            Id 'mk' [D:E:%d.16 'mk'] : %function.43
// CHECK-NEXT:                            Id 'x' [D:E:%d.46 'x'] : %union.33
// CHECK-NEXT:                        Id 'bx' [D:E:%d.47 'bx']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        ConditionalExpression : %union.37
// CHECK-NEXT:                            Id 'c' [D:E:%d.37 'c'] : boolean
// CHECK-NEXT:                            Id 'tn' [D:E:%d.42 'tn'] : %tuple.11
// CHECK-NEXT:                            Id 'tl' [D:E:%d.41 'tl'] : %tuple.10
// CHECK-NEXT:                        Id 'y' [D:E:%d.48 'y']
// CHECK-NEXT:                VariableDeclaration
// CHECK-NEXT:                    VariableDeclarator
// CHECK-NEXT:                        CallExpression : %class.38
// CHECK-NEXT:                            Id 'mk' [D:E:%d.17 'mk'] : %function.44
// CHECK-NEXT:                            Id 'y' [D:E:%d.48 'y'] : %union.37
// CHECK-NEXT:                        Id 'by' [D:E:%d.49 'by']
