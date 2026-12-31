/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -target=HBC -dump-bytecode %S/../define-own-by-index-large.js | %FileCheck --check-prefix=CHKBC %S/../define-own-by-index-large.js
// RUN: %hermes -Od %S/../define-own-by-index-large.js | %FileCheck --match-full-lines %S/../define-own-by-index-large.js

// Large indices with DirectBCGen.
