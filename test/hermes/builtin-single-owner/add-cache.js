/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: sed -e 's/^var N = 100;$/var N = 0;/' %s > %t.zero.js
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %t.zero.js > %t.zero.out 2>&1
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %s > %t.n.out 2>&1
// RUN: awk '/NumPutByIdTransitionHits/ {print $1}' %t.zero.out > %t.txt
// RUN: awk '/NumPutByIdTransitionHits/ {print $1}' %t.n.out >> %t.txt
// RUN: awk '{hits[NR] = $1} END {print NR, hits[2] - hits[1]}' %t.txt | %FileCheck --match-full-lines %s
// CHECK: 2 398

// Adding properties to objects under Object.prototype, which has a hidden
// class of its own (a single-owner class), is served by the add-property
// cache, both before and after a property is added to Object.prototype.
//
// Both runs create a C that primes the two add sites and keeps their result
// classes alive. The cache holds these classes weakly, so without a live C a
// collection between iterations can clear the entries.
//
// The difference between N = 0 and N = 100 counts the hits from the loops.
// The 2 confirms both runs printed the statistic. The first loop hits twice
// for each of 100 objects. Adding to the cached Object.prototype changes its
// class and bumps the parent cache epoch, so the second loop misses twice
// for the first object and hits twice for each of the other 99: 200 + 198.
//
// If either class of Object.prototype is a dictionary, the cache cannot
// record adds in that loop. If the add keeps Object.prototype's class but
// still bumps the epoch, proto-cache.js catches the stale read cache instead.

var N = 100;
function C(i) { this.a = i; this.b = i; }
function main() {
  var keeper = new C(-1);
  for (var i = 0; i < N; ++i) new C(i);
  Object.prototype.zzz = 1;
  for (var i = 0; i < N; ++i) new C(i);
  print(keeper.a, keeper.b);
}
main();
