/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --match-full-lines --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -gc-sanitize-handles=1 %s | %FileCheck --match-full-lines --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xdump-jitcode=3 %s | %FileCheck --check-prefix=DUMP %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// JIT code that is specialized for the hidden class of a large built-in object
// keeps that class alive after a change to the object has replaced it. The
// class of such an object belongs to it alone (a single-owner class), and the
// replacement takes its property map. The old class must survive a collection
// without its map, and the compiled code must not take the object for one that
// still has it.
//
// rd() reads through the prototype, so its version 1, which has only the
// generic cache for own properties, calls the helper on every read. The 16th
// read, the 15th of the first loop, compiles version 2 with a guard on the one
// class seen so far, the original class of Math, and the rest of the loop
// hits. Version 2 was therefore compiled before Math changed; compiled later,
// it would have known two classes.
// Adding Math.zzz replaces the class, so the guard misses, and the 16th read
// of the second loop compiles version 3. It has two entries because the
// replaced class is still alive after gc(): compiled code refers to it.
// Adding Math.toString replaces the class again, and the one read after that
// misses. NumRecompiles = 2.
//
// own() stays at version 1: after the first miss the generic cache serves an
// own property without the helper. It covers that cache across the changes.
//
// In a build with assertions, fails if anything looks a property up in a
// replaced class: HiddenClass::findProperty, tryFindPropertyFast,
// findPropertyNoAlloc and findOwnPropertyNoAlloc all assert that a single-owner
// class still has its map. Fails (DUMP) if compiled code doesn't keep the class
// alive: version 3 then has one entry. Fails if an add keeps the class of Math:
// the last line is "true false", and there is no version 3. Fails (DUMP and
// CNT) if a published class is a dictionary: no guard is emitted for a
// dictionary receiver, and rd() isn't recompiled.

function rd(o) { return o.toString; }
function own(o) { return o.abs; }
function main(M) {
  var a = own(M), t = rd(M);
  for (var i = 0; i < 50; ++i) { rd(M); own(M); }
  M.zzz = 1;            // replaces Math's class
  gc();
  for (var i = 0; i < 50; ++i) { rd(M); own(M); }
  print(own(M) === a, rd(M) === t);
  M.toString = main;    // replaces it again
  gc();
  print(own(M) === a, rd(M) === main);
}
main(Math);
// OUT: true true
// OUT-NEXT: true true

// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'rd' (version 2)
// DUMP: // Get polymorphic chain (1 entries)
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'rd' (version 2)
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'rd' (version 3)
// DUMP: // Get polymorphic chain (2 entries)
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'rd' (version 3)
// CNT: NumRecompiles: 2{{$}}
