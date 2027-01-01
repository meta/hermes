/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -O0 %s 2>&1) | %FileCheck %s --match-full-lines

// The check whether an object has the private methods already has the location of
// the first one.
class Base {
  constructor(o) {
    return o;
  }
}
class C extends Base {
  a = 1;
  #b() {}
  #c() {}
}
var o = {};
new C(o);
new C(o);
// CHECK: {{.*}}Cannot initialize private field twice.
// CHECK:     at <instance_members_initializer:C> ({{.*}}:[[@LINE-7]]:3)
