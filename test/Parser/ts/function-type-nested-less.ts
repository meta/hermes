/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: echo "type T = ({b = " "a</*"{1..1100}"*/" "a}: B) => C;" | %hermesc -parse-ts -dump-ast - | %FileCheck --check-prefix=FUNC %s
// RUN: echo "type T = ({[" "a</*"{1..1100}"*/" "a]: B[]});" | %hermesc -parse-ts -dump-ast - | %FileCheck --check-prefix=OBJ %s
// RUN: echo "type T = ({b = c ? (x) : [" "a</*"{1..1100}"*/" "a]}: B[]) => C;" | %hermesc -parse-ts -dump-ast - | %FileCheck --check-prefix=FUNC %s

// The parser tries to read these as type arguments first, and hits the limit for
// the nesting. That is not an error, also if the pattern has another one.
// FUNC: TSFunctionType
// OBJ: TSTypeLiteral
