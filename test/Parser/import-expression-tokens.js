/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf 'import("m") / 2;' | %hermesc -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=CALL
// RUN: printf 'import.meta\n/ 2 / 1;' | %hermesc -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=META
// RUN: printf 'import\n("m");' | %hermesc -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=NEWLINE
// RUN: printf 'import\n.meta;' | %hermesc -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=NEWLINEMETA
// RUN: (! printf 'import("m" {});' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=COMMA

// A `/` after these expressions is a division.
// CALL: "expression":{"type":"BinaryExpression","left":{"type":"ImportExpression"
// META: "expression":{"type":"BinaryExpression","left":{"type":"BinaryExpression","left":{"type":"MetaProperty"

// COMMA: :1:12: error: ')' expected in import call

// These are not import declarations.
// NEWLINE: "expression":{"type":"ImportExpression"
// NEWLINEMETA: "expression":{"type":"MetaProperty"
