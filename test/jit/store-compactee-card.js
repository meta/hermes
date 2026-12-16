/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s -- byid | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s -- byval | %FileCheck --match-full-lines %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// While a segment is being compacted, a store into an old object outside it
// of a pointer into it must dirty the store's card, so that the young
// collection that evacuates the compactee updates the slot. The inline store
// tiers do that themselves (Emitter::emitSafeStoreHVOrSlow()).
//
// The objects that move are replaced with new ones all through the run, so
// that they are promoted into every new old-generation segment, among them
// the ones later picked as compactees. Each swap stores two of them into two
// old holders. The ring of objects that are promoted and then die keeps old
// generation collections, and compactions, running.
//
// `byid` swaps object properties (PutById), `byval` array elements
// (PutByVal).
//
// Fails under HERMES_SLOW_DEBUG, in HadesGC::verifyCardTable(), when the
// card is not dirtied for a pointer into the compactee; checked by making
// the store skip the card for it, which fails `byid` and `byval`.

function swap(h, b) {
  var x = h.p;
  h.p = b.p;
  b.p = x;
}

function swapElem(a, i, j) {
  var x = a[i];
  a[i] = a[j];
  a[j] = x;
}

var seed = 1;
function rnd(n) {
  seed = (seed * 1103515245 + 12345) & 0x7fffffff;
  return seed % n;
}

function main(which) {
  var N = 4096;
  var H = [];
  for (var i = 0; i < N; ++i)
    H.push(which === 'byid' ? {p: {id: i}} : {id: i});
  // Compile the two functions with warm caches.
  for (var i = 0; i < 8; ++i) {
    swap({p: {id: 0}}, {p: {id: 1}});
    swapElem([{id: 0}, {id: 1}], 0, 1);
  }
  // Promote everything.
  gc();
  gc();

  var ring = new Array(16384);
  var r = 0;
  for (var i = 0; i < 30000; ++i) {
    for (var k = 0; k < 48; ++k)
      ring[r++ & 16383] = {a: i, b: [i, k]};
    var x = rnd(N);
    if (which === 'byid') {
      H[x].p = {id: H[x].p.id};
      for (var k = 0; k < 4; ++k)
        swap(H[rnd(N)], H[rnd(N)]);
    } else {
      H[x] = {id: H[x].id};
      for (var k = 0; k < 4; ++k)
        swapElem(H, rnd(N), rnd(N));
    }
  }
  gc();

  // Every id is still there exactly once.
  var bad = 0;
  var seen = [];
  for (var i = 0; i < N; ++i) {
    var id = which === 'byid' ? H[i].p.id : H[i].id;
    if (seen[id])
      ++bad;
    seen[id] = true;
  }
  print('bad', bad);
}

main(hermescli.getScriptArgs()[0]);
// CHECK:bad 0
