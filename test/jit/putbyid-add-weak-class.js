/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// The add cache holds its result class weakly. When the add thunk
// (putbyid-add-emitted.js) takes the class from the cache while the old
// generation is being marked, it must hand the class to the marker
// (HadesGC::weakRefReadBarrier()): a class that no object had when marking
// began is otherwise swept under the objects that got it since.
//
// An old generation collection begins in a young generation collection, is
// marked by the next one and swept soon after, and the allocation below
// fills the old generation fast enough that the next begins in the one
// after that. The count of finished old generation collections goes up in
// the pause that begins the next one. So each round allocates, with no
// object of the class alive, until that count goes up: the collection that
// has just begun found the class unmarked and still in the cache. The round
// then adds the property to new objects at once and keeps them, allocates
// through the young generation collection that ends the marking and half
// as much again for the sweep, and reads the objects back. A round in which
// the next collection does not begin there, or its marking takes longer
// than that, tests nothing; with the heap sizes of the lit configurations
// most rounds do.
//
// Fails (an assertion or a crash in the read-back) without the append in
// the marking part of Emitter::emitPutByIdAddThunk(): checked on x86-64 and
// arm64 in each heap mode.

function addW(o, v) {
  o.w = v;
}

// The objects of the class, in a global: main() must not have one of them
// in a register while a round begins. check() empties the array rather than
// replacing it: a register of the global code still holds this first one.
var kept = [];

function make(i) {
  var o = {id: i};
  addW(o, i + 0.5);
  kept.push(o);
}

// Read the objects back through Object.entries(), which goes to the class
// for the names. Not with `o.w`: a compiled property read specializes on
// the class of the objects it has seen, and the JIT keeps every class it
// has specialized on alive (JITContext's usedHCs), so every round would
// find the class marked.
function check() {
  var bad = 0;
  for (var k = 0; k < kept.length; ++k) {
    var e = Object.entries(kept[k]);
    if (
      e.length !== 2 ||
      e[0][0] !== 'id' ||
      e[1][0] !== 'w' ||
      e[1][1] !== e[0][1] + 0.5
    )
      ++bad;
  }
  kept.length = 0;
  return bad;
}

function youngCollections() {
  return HermesInternal.getInstrumentedStats().js_gcSpecific
    .js_numYGCollections;
}
function oldCollections() {
  return HermesInternal.getInstrumentedStats().js_gcSpecific
    .js_numOGCollections;
}

// A window of objects that live long enough to be promoted and then die,
// so that the old generation keeps filling and collecting.
var ring = new Array(8192);
var r = 0;

function allocate(batches) {
  for (var n = 0; n < batches; ++n)
    for (var k = 0; k < 256; ++k) ring[r++ & 8191] = {a: r, b: [r, k]};
}

// Allocate until \p count() has gone up. \return how much that took.
function allocateUntilNext(count) {
  var start = count();
  var batches = 0;
  do {
    allocate(1);
    ++batches;
  } while (count() === start);
  return batches;
}

function main() {
  // Compile addW() with a warm add cache, and promote the class with the
  // objects.
  for (var i = 0; i < 20; ++i) make(i);
  gc();
  gc();
  var bad = check();

  for (var round = 0; round < 25; ++round) {
    allocateUntilNext(oldCollections);
    for (var i = 0; i < 100; ++i) make(i);
    allocate(allocateUntilNext(youngCollections) >> 1);
    bad += check();
  }
  print('bad', bad);
}

main();
// CHECK:bad 0
