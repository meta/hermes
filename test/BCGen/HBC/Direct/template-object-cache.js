/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %S/../../../hermes/template-object-cache.js | %FileCheck --match-full-lines %S/../../../hermes/template-object-cache.js
// RUN: %hermes -Od -lazy %S/../../../hermes/template-object-cache.js | %FileCheck --match-full-lines %S/../../../hermes/template-object-cache.js
