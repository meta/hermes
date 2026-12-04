/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s -- byid | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s -- byval | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s -- env | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s -- box | %FileCheck --match-full-lines %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// While the old generation is being marked, a store into an old object must
// hand the slot's previous value to the marker (the snapshot barrier). The
// inline store tiers and the store thunk do that themselves, through the
// snapshot barrier thunk (pinned in x86-64/putbyid-inline-emitted.js and
// putbyid-inline-emitted-arm64.js).
//
// Each move takes the only reference to an old object out of one old object
// and puts it into another. If the marker has already visited the
// destination and not yet the source, the snapshot of the overwritten slot
// is the only thing that keeps the moved object alive: without it the object
// is swept and the read-back, or the collector itself, finds a freed cell.
// Even pairs move from U to V and odd pairs from V to U, so whichever of the
// two arrays the marker visits first, half the moves go against it. The
// allocation between the moves keeps old generation collections running, so
// many moves happen during marking.
//
// `byid` and `byval` move between object properties and array elements;
// `env` moves between variables that closures captured, half of the moves
// overwriting the source with null (StoreNPToEnvironment) and half with
// another object (StoreToEnvironment).
//
// `box` is for boxed doubles, where a number that does not fit a
// SmallHermesValue is a pointer to a BoxedDouble: it overwrites the only
// old slot that holds a box after Array.prototype.concat() has put the same
// box into a new array, which the marker never visits. Without boxed
// doubles it tests nothing.
//
// Fails (a crash, or a wrong read-back) when the snapshot of an old pointer
// is skipped; checked by removing the append from
// Emitter::emitSnapshotBarrierThunk(), which fails all three, and by
// removing the branch on the slot's old contents from
// Emitter::emitNonPointerStoreOrSlow(), which fails `env`, and by making
// the thunk for SmallHermesValue slots store over a BoxedDouble without the
// append, which fails `box` under HV32 and BOXED.

function move(h, b) {
  var x = h.p;
  h.p = null;
  b.p = x;
}

function moveElem(ha, ba, i) {
  var x = ha[i];
  ha[i] = 0;
  ba[i] = x;
}

function setNum(o, v) {
  // Under boxed doubles the previous value is an old BoxedDouble: none of
  // the numbers stored here fits a SmallHermesValue. The thunk hands the
  // box to the marker as it does any cell, so a wrong decode of it fails
  // here. Leaving it out would not, since no other slot here shares the
  // box: `box` is the case for that.
  o.d = v;
}

function setFirst(a, v) {
  a[0] = v;
}

// A variable only its three closures reach.
function makeCell(x) {
  var v = x;
  return {
    take: function take() {
      var t = v;
      v = null;
      return t;
    },
    swap: function swap(o) {
      var t = v;
      v = o;
      return t;
    },
    get: function get() {
      return v;
    },
  };
}

function main(which) {
  var N = 30000;
  var U = [];
  var V = [];
  var filler = {id: -1};
  for (var i = 0; i < N; ++i) {
    if (which === 'byid') {
      U.push({p: i & 1 ? null : {id: i}, d: i + 0.1});
      V.push({p: i & 1 ? {id: i} : null, d: i + 0.1});
    } else if (which === 'env') {
      U.push(makeCell(i & 1 ? null : {id: i}));
      V.push(makeCell(i & 1 ? {id: i} : null));
    } else if (which === 'box') {
      U.push([i + 0.1]);
      V.push(0);
    } else {
      U.push(i & 1 ? 0 : {id: i});
      V.push(i & 1 ? {id: i} : 0);
    }
  }
  // Compile the three functions with warm caches.
  for (var i = 0; i < 8; ++i) {
    var h = {p: {id: 0}, d: 0.1};
    move(h, {p: null, d: 0.1});
    moveElem([h, h], [0, 0], 1);
    setNum(h, i + 0.3);
    setFirst([0.1], i + 0.3);
    var c = makeCell(h);
    c.swap(c.take());
    c.get();
  }
  // Promote everything.
  gc();
  gc();

  // A window of objects that live long enough to be promoted and then die,
  // so that the old generation keeps filling and collecting.
  var ring = new Array(8192);
  var r = 0;
  for (var i = 0; i < N; ++i) {
    for (var k = 0; k < 48; ++k)
      ring[r++ & 8191] = {a: i, b: [i, k]};
    if (which === 'byid') {
      if (i & 1)
        move(V[i], U[i]);
      else
        move(U[i], V[i]);
      setNum(U[i], i + 0.7);
    } else if (which === 'env') {
      var src = i & 1 ? V[i] : U[i];
      var dst = i & 1 ? U[i] : V[i];
      dst.swap(i & 2 ? src.swap(filler) : src.take());
    } else if (which === 'box') {
      // concat() copies the element as it is, box and all.
      V[i] = U[i].concat();
      setFirst(U[i], i + 0.7);
    } else {
      if (i & 1)
        moveElem(V, U, i);
      else
        moveElem(U, V, i);
    }
  }
  gc();

  var bad = 0;
  for (var i = 0; i < N; ++i) {
    if (which === 'box') {
      if (U[i][0] !== i + 0.7 || V[i].length !== 1 || V[i][0] !== i + 0.1)
        ++bad;
      continue;
    }
    var from = i & 1 ? V[i] : U[i];
    var to = i & 1 ? U[i] : V[i];
    if (which === 'byid') {
      if (from.p !== null || U[i].d !== i + 0.7)
        ++bad;
      to = to.p;
    } else if (which === 'env') {
      if (from.get() !== (i & 2 ? filler : null))
        ++bad;
      to = to.get();
    } else if (from !== 0) {
      ++bad;
    }
    if (typeof to !== 'object' || to === null || to.id !== i)
      ++bad;
  }
  print('bad', bad);
}

main(hermescli.getScriptArgs()[0]);
// CHECK:bad 0
