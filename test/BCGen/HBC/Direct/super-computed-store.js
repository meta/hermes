/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %S/../../../hermes/super-computed-store.js | %FileCheck --match-full-lines %S/../../../hermes/super-computed-store.js
// RUN: %hermes -Od -lazy %S/../../../hermes/super-computed-store.js | %FileCheck --match-full-lines %S/../../../hermes/super-computed-store.js
