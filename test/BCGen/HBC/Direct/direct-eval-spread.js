/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %S/../direct-eval-spread.js | %FileCheck --match-full-lines %S/../direct-eval-spread.js
// RUN: %hermes -Od -dump-bytecode %S/../direct-eval-spread.js | %FileCheck --check-prefix=WIDE %S/../direct-eval-spread.js
