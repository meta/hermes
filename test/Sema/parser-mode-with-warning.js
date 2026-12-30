/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xcompile=false -dump-sema %s 2>&1 | %FileCheck %s --match-full-lines
// RUN: %hermesc -dump-sema %s 2>&1 | %FileCheck %s --match-full-lines

// There is no warning about an undeclared name in strict code behind a `with`,
// because it can be a property of the object. This is the same when resolving on
// behalf of a parser.

// CHECK-NOT: {{.*}}"inWith" was not declared{{.*}}
with (o) {
  (function () {
    'use strict';
    inWith;
  })();
}

(function () {
  'use strict';
  outside;
})();
// CHECK: {{.*}}warning: the variable "outside" was not declared in anonymous function
// CHECK-NOT: {{.*}}"inWith" was not declared{{.*}}
