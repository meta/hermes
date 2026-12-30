/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -O -target=HBC %s | %FileCheck --match-full-lines %s
"use strict";

print('btoa');
// CHECK-LABEL: btoa
print(btoa('123'));
// CHECK-NEXT: MTIz
print(btoa('\xff\xfe\xfd'));
// CHECK-NEXT: //79
['\u03A9', 'a\u03A9', 'ab\u03A9'].forEach(function (s) {
  try {
    btoa(s);
  } catch (e) {
    print(e.message);
  }
});
// CHECK-NEXT: Found invalid character when converting to base64
// CHECK-NEXT: Found invalid character when converting to base64
// CHECK-NEXT: Found invalid character when converting to base64
