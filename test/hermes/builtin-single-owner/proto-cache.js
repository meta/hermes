/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: slow_debug
// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: sed -e 's/^var N = 100;$/var N = 0;/' %s > %t.zero.js
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %t.zero.js > %t.zero.out 2>&1
// RUN: %hermes -Xjit=off -Xes6-block-scoping -O -stats %s > %t.n.out 2>&1
// RUN: awk '/- NumGetById:/ {s = 1} /- NumGetByIdProtoHits:/ {h = $1} END {print s + 0, h + 0}' %t.zero.out > %t.txt
// RUN: awk '/- NumGetById:/ {s = 1} /- NumGetByIdProtoHits:/ {h = $1} END {print s + 0, h + 0}' %t.n.out >> %t.txt
// RUN: awk '{stats += $1; hits[NR] = $2} END {print stats, hits[2] - hits[1]}' %t.txt | %FileCheck --match-full-lines --check-prefix=STAT %s
// STAT: 2 99

// An inherited read whose receiver is a large built-in object, which has a
// hidden class of its own (a single-owner class), is served by the prototype
// read cache, and a property added to the receiver afterwards is seen.
//
// The same source runs with N = 0 and N = 100, and the difference between the
// two NumGetByIdProtoHits is what the loop adds. The one read site is in rd().
// Math has no own toString and its prototype is Object.prototype, so of the 100
// reads in the loop the first takes the slow path and records the classes of
// Math and Object.prototype, and the other 99 hit. Adding Math.toString
// replaces the class of Math, so the last read misses in both runs and finds
// the own property.
// A statistic that is 0 isn't printed, so a missing NumGetByIdProtoHits counts
// as 0. The 2 that is checked before the difference says that both runs printed
// statistics (NumGetById, which is never 0).
//
// Fails if a published class is a dictionary: a read with a dictionary
// receiver isn't recorded as a prototype read, and the difference is 0. Fails
// if the add keeps the class of Math: the last read then hits the stale entry
// and the second line is "false".

var N = 100;
function rd(o) { return o.toString; }
function main(M) {
  var r;
  for (var i = 0; i < N; ++i) r = rd(M);
  print(r === Object.prototype.toString);
  M.toString = main;
  print(rd(M) === main);
}
main(Math);
// CHECK: true
// CHECK-NEXT: true
