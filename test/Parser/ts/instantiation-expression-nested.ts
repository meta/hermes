/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %python -c "print('f < {[' * 28 + 'x' + ']: t} > y' * 28)" | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s

// A type can contain an expression. This must not take exponential time.
// CHECK: "computed":true,"method":false,"shorthand":false}]},"operator":"<"},"right":{"type":"Identifier","name":"y"},"operator":">"},"directive":null}]}
