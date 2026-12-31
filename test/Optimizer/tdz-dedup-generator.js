/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xenable-tdz -Xes6-block-scoping=false -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -Xes6-block-scoping=false -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xenable-tdz -Xes6-block-scoping=false -O4 %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -Xenable-tdz -Xes6-block-scoping=false -O -Xdump-functions=noCall,noGenerator -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s

// Without block scoping, the variable x is shared by all iterations, and each
// one starts by making it uninitialized. When a function calls the generator
// between two reads of x, the second one needs its own check.

'use strict';

(function () {
  function* gen(kind, sink) {
    for (let i = 0; i < 2; ++i) {
      if (kind === 'straight')
        sink.f = function (next) {
          const a = x;
          next();
          return a + x;
        };
      else if (kind === 'branch')
        sink.f = function (next) {
          const a = x;
          if (a)
            next();
          return a + x;
        };
      else if (kind === 'loop')
        sink.f = function (next) {
          let s = x;
          for (let j = 0; j < 2; ++j) {
            s += x;
            next();
          }
          return s;
        };
      else
        sink.f = function noCall() {
          const a = x;
          sink.a = 1;
          return a + x;
        };
      if (i === 1)
        yield 0;
      const x = 'x';
      yield 0;
    }
  }

  function test(kind) {
    const sink = {};
    const it = gen(kind, sink);
    it.next();
    try {
      print(kind, sink.f(() => it.next()));
    } catch (e) {
      print(kind, e.name);
    }
  }

  test('straight');
// CHECK:straight ReferenceError
  test('branch');
// CHECK-NEXT:branch ReferenceError
  test('loop');
// CHECK-NEXT:loop ReferenceError
  test('no call');
// CHECK-NEXT:no call xx

  // A function that is not a generator cannot continue during the call.
  (function () {
    for (let i = 0; i < 2; ++i) {
      globalThis.g = function noGenerator(next) {
        const a = y;
        next();
        return a + y;
      };
      const y = globalThis.String(i);
      print(globalThis.g(() => 0));
    }
  })();
// CHECK-NEXT:00
// CHECK-NEXT:11
})();

// IR-LABEL:function noGenerator(next{{.*}}
// IR:{{.*}} = ThrowIfInst {{.*}}
// IR-NOT:{{.*}} = ThrowIfInst {{.*}}
// IR:function_end

// The store to sink.a can call a setter.
// IR-LABEL:function noCall(){{.*}}
// IR:{{.*}} = ThrowIfInst {{.*}}
// IR:{{.*}} = ThrowIfInst {{.*}}
// IR:function_end
