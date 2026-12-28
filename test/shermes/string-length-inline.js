/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xes6-block-scoping -O -emit-c -o - %s | %FileCheck %s
// RUN: %shermes -Xes6-block-scoping -O -Xsmall-c -emit-c -o - %s | %FileCheck --check-prefix=CHECK-SMALLC %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --check-prefix=CHECK-EXEC --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --check-prefix=CHECK-EXEC --match-full-lines %s

// A `length` read on a receiver that may be a string or an object calls
// _sh_ljs_get_length_rjs_inline (the object cache first, then the string
// test); one on a string loads the length alone; one on a receiver that
// cannot be a string (an array) calls the plain inline helper. Another name
// gets the plain inline helper too, and -Xsmall-c the out-of-line call
// everywhere. The lengths come from strings whose lengthAndFlags_ carries
// the uniqued flag (a literal), the hash flag (a computed property key),
// neither (a concatenation), UTF-16 contents, and a buffered string (a
// concatenation of at least 256 characters).

'use strict';

// Inside a function so that alen's and slen's call sites are all known and
// their parameters typed.
(function () {
function len(s) {
  'noinline';
  return s.length;
}

function foo(o) {
  'noinline';
  return o.foo;
}

function alen(a) {
  'noinline';
  return a.length;
}

function slen(s) {
  'noinline';
  return s.length;
}

// CHECK-LABEL: static SHLegacyValue _1_len(SHRuntime *shr) {
// CHECK-NOT: _sh_ljs_string_length
// CHECK: = _sh_ljs_get_length_rjs_inline(shr,&{{.*}}/*length*/
// CHECK-NOT: _sh_ljs_string_length
// CHECK-LABEL: static SHLegacyValue _2_foo(SHRuntime *shr) {
// CHECK-NOT: _sh_ljs_string_length
// CHECK: = _sh_ljs_get_by_id_rjs_inline(shr,&{{.*}}/*foo*/
// CHECK-NOT: _sh_ljs_string_length
// CHECK-LABEL: static SHLegacyValue _3_alen(SHRuntime *shr) {
// CHECK-NOT: _sh_ljs_string_length
// CHECK: = _sh_ljs_get_by_id_rjs_inline(shr,&{{.*}}/*length*/
// CHECK-NOT: _sh_ljs_string_length
// CHECK-LABEL: static SHLegacyValue _4_slen(SHRuntime *shr) {
// CHECK-NOT: _sh_ljs_get_
// CHECK: = _sh_ljs_double(_sh_ljs_string_length({{[^)]+}}));
// CHECK-NOT: _sh_ljs_get_
// CHECK: }

// CHECK-SMALLC-NOT: _sh_ljs_string_length
// CHECK-SMALLC-NOT: _sh_ljs_get_length_rjs_inline
// CHECK-SMALLC: = _sh_ljs_get_by_id_rjs(shr,&{{.*}}/*length*/
// CHECK-SMALLC-NOT: _sh_ljs_string_length
// CHECK-SMALLC-NOT: _sh_ljs_get_length_rjs_inline

function main(dyn) {
  // `dyn` is "7", unknown to the compiler.
  var o = {};
  var key = 'key' + dyn;
  // Using `key` as a property key computes and caches its hash.
  o[key] = 1;
  // A string concatenation, typed string, of 302 characters.
  var big = '<' + 'x'.repeat(300) + dyn;
  print(len('hello'));
  print(len(key));
  print(len('abc' + dyn + 'def'));
  print(len('€€' + dyn));
  print(len('€€€'));
  print(len(''));
  print(len(big));
  print(len([1, 2, 3]));
  print(len({length: 9}));
  print(foo({foo: 4}));
  print(alen([1, 2, 3, 4, 5]));
  print(alen([]));
  print(slen('hello'));
  print(slen(key));
  print(slen('abc' + dyn));
  print(slen(big));
  print(slen('€€' + dyn));
  print(slen(''));
}

main(String(Math.round(Math.random() * 0) + 7));
})();

// CHECK-EXEC: 5
// CHECK-EXEC-NEXT: 4
// CHECK-EXEC-NEXT: 7
// CHECK-EXEC-NEXT: 3
// CHECK-EXEC-NEXT: 3
// CHECK-EXEC-NEXT: 0
// CHECK-EXEC-NEXT: 302
// CHECK-EXEC-NEXT: 3
// CHECK-EXEC-NEXT: 9
// CHECK-EXEC-NEXT: 4
// CHECK-EXEC-NEXT: 5
// CHECK-EXEC-NEXT: 0
// CHECK-EXEC-NEXT: 5
// CHECK-EXEC-NEXT: 4
// CHECK-EXEC-NEXT: 4
// CHECK-EXEC-NEXT: 302
// CHECK-EXEC-NEXT: 3
// CHECK-EXEC-NEXT: 0
