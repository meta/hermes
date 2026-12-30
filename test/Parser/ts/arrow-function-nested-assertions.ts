/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast %s | %FileCheck %s
// RUN: echo "x =" "<T>(/*"{1..25}"*/" "a<" "{x:/*"{1..50}"*/" "a</*"{1..150}"*/" "a" "}/*"{1..50}"*/" ")/*"{1..25}"*/" | %hermesc -parse-ts -dump-ast - | %FileCheck %s
// RUN: echo "c ? <T>(x) : [" "a</*"{1..1100}"*/" "a];" | %hermesc -parse-ts -dump-ast - | %FileCheck %s
// RUN: echo "c ? <T>(" "a</*"{1..1100}"*/" "a) : !y;" | %hermesc -parse-ts -dump-ast - | %FileCheck %s
// RUN: echo "<T extends {[" "a</*"{1..1100}"*/" "a]: 1} ? B : C>(x);" | %hermesc -parse-ts -dump-ast - | %FileCheck %s

// Type assertions that could be arrow functions, nested 30 times. The time must
// not double with each level.
// In the other cases, the parser also tries to read each `a<` as type arguments,
// and hits the limit for the nesting. That is not an error, and must not make it
// slower either.
// CHECK: TSTypeAssertion
(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(<T>(x)))))))))))))))))))))))))))))));
