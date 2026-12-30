/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Compiled by shermes into the SHUnitTest unit. Its top level calls back into
// a function the test defines in bytecode, then returns or throws depending on
// `shUnitShouldThrow`. The test calls the functions that it defines.
globalThis.catchInUnit = function (f) {
  try {
    f();
  } catch (e) {}
};
globalThis.throwInUnit = function (e) {
  throw e;
};
onUnit(1);
if (globalThis.shUnitShouldThrow) throw new Error('from unit');
42;
