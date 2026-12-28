/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: true
// Required by cjs-static-require.js.

var n = 0;
exports.greet = function (who) {
  n++;
  return 'hello ' + who;
};
exports.count = function () {
  return n;
};
print('dep loaded');
