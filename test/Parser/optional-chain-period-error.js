/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'x?..y' | %hermesc -dump-ast - 2>&1) | %FileCheck %s
// RUN: (! printf 'x?. .y' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=SPACE

// CHECK: :1:4: error: 'identifier' expected after '.' or '?.' in member expression
// SPACE: :1:5: error: 'identifier' expected after '.' or '?.' in member expression
