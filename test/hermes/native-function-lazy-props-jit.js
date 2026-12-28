/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: jit
// RUN: %hermes -O -Xes6-block-scoping -Xjit=force %S/native-function-lazy-props.js | %FileCheck --match-full-lines %S/native-function-lazy-props.js

// native-function-lazy-props.js under -Xjit=force, with the same expected
// output. A separate file because a build without the JIT rejects the option.
