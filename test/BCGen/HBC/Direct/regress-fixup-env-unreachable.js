/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -Xg3 -Xes6-block-scoping %S/../regress-fixup-env-unreachable.js | %FileCheck --match-full-lines %S/../regress-fixup-env-unreachable.js
