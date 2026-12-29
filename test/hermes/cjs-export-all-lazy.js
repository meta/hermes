/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: true

// Used by cjs-export-all.js.

module.exports = Array.prototype[Symbol.unscopables];
