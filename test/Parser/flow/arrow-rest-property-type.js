/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf '({...x: T}) => 1;' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck %s
// RUN: printf '({...x: T} = y) => 1;' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck %s
// RUN: (! printf '({...[x]: T}) => 1;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ERR

// CHECK: {"type":"RestElement","argument":{"type":"Identifier","name":"x","typeAnnotation":{"type":"TypeAnnotation"
// ERR: :1:6: error: identifier expected in parameter list
