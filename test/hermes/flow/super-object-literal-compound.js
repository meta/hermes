/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -w -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -w -typed -O %s | %FileCheck --match-full-lines %s

// 'super' in an untyped object literal of typed code passes the receiver to the
// getter. See also test/hermes/super-compound-receiver.js.

'use strict';

(function () {
  function make() {
    return {
      __proto__: {
        get x() { return this.id; },
        set x(v) { print(this.id, v); },
      },
      id: 5,
      method() {
        super.x += 1;
        super['x']++;
      },
    };
  }
  make().method();
  // CHECK-LABEL: 5 6
  // CHECK-NEXT: 5 6
})();
