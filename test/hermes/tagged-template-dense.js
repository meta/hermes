/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// The template object of a tagged template and its raw array are frozen, but
// still dense arrays.

"use strict";

function show(label, array) {
  print(label, HermesInternal.isSparseArray(array), Object.isFrozen(array));
  for (const key of Reflect.ownKeys(array)) {
    const desc = Object.getOwnPropertyDescriptor(array, key);
    const value = key === "raw" ? "raw array" : JSON.stringify(desc.value);
    print(" ", key, value, desc.writable, desc.enumerable, desc.configurable);
  }
}

function tag(strings) {
  show("cooked", strings);
  show("raw", strings.raw);
  for (const array of [strings, strings.raw]) {
    try {
      array[0] = 1;
    } catch (e) {
      print(e.name);
    }
  }
}

tag`a\n${1}b`;
// CHECK: cooked false true
// CHECK-NEXT:   0 "a\n" false true false
// CHECK-NEXT:   1 "b" false true false
// CHECK-NEXT:   length 2 false false false
// CHECK-NEXT:   raw raw array false false false
// CHECK-NEXT: raw false true
// CHECK-NEXT:   0 "a\\n" false true false
// CHECK-NEXT:   1 "b" false true false
// CHECK-NEXT:   length 2 false false false
// CHECK-NEXT: TypeError
// CHECK-NEXT: TypeError

// The cooked and raw strings are the same.
tag`c`;
// CHECK-NEXT: cooked false true
// CHECK-NEXT:   0 "c" false true false
// CHECK-NEXT:   length 1 false false false
// CHECK-NEXT:   raw raw array false false false
// CHECK-NEXT: raw false true
// CHECK-NEXT:   0 "c" false true false
// CHECK-NEXT:   length 1 false false false
// CHECK-NEXT: TypeError
// CHECK-NEXT: TypeError

// An invalid escape has no cooked string.
(function (strings) {
  show("invalid", strings);
})`\unicode`;
// CHECK-NEXT: invalid false true
// CHECK-NEXT:   0 undefined false true false
// CHECK-NEXT:   length 1 false false false
// CHECK-NEXT:   raw raw array false false false

// Each site has one template object, whose other properties cannot be changed
// either.
const seen = [1, 2].map(() => ((strings) => strings)`x`);
print(seen[0] === seen[1]);
// CHECK-NEXT: true
for (const key of ["length", "raw", "other"]) {
  try {
    seen[0][key] = 0;
  } catch (e) {
    print(key, e.name);
  }
}
// CHECK-NEXT: length TypeError
// CHECK-NEXT: raw TypeError
// CHECK-NEXT: other TypeError
