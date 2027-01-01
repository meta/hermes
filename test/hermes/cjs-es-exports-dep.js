/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: true

// Used by cjs-es-exports.js.

export const {a, b: [b = 2, ...c], ...d} = {a: 1, b: [undefined, 3, 4], y: 5};
export class A {
  e = 6;
}
export * as ns from './cjs-es-exports-dep2.js';
export {default as D} from './cjs-es-exports-dep3.js';
export * from './cjs-es-exports-dep2.js';
export {default as C} from './cjs-es-exports-dep2.js';
export default function f() {}
