/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'interface A {\n  a: T\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s

// CHECK: :3:1: error: '}' expected at end of object type
// CHECK-NEXT: :1:13: note: start of object type
