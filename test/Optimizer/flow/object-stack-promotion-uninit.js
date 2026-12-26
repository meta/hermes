/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O4 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -typed -O -Xdump-functions=read -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s

// A load by name of a class field that is not initialized yet returns
// undefined, and a typed load throws. Both must still be so when the object is
// promoted to the stack.

'use strict';

(function () {
  class P {
    z: number;
    constructor() {
      this.z = 1.5;
    }
  }

  class Strict {
    r: any;
    p: P;
    constructor(p: P) {
      const self: any = this;
      this.r = self.p === undefined;
      this.p = p;
    }
  }
  print(new Strict(new P()).r);
// CHECK:true

  class Loose {
    r: any;
    p: P;
    constructor(p: P) {
      const self: any = this;
      this.r = self.p == null ? 'null' : 'other';
      this.p = p;
    }
  }
  print(new Loose(new P()).r);
// CHECK-NEXT:null

  class After {
    r: any;
    p: P;
    constructor(p: P) {
      const self: any = this;
      this.p = p;
      this.r = self.p === undefined;
    }
  }
  print(new After(new P()).r);
// CHECK-NEXT:false

  class Typed {
    r: any;
    p: P;
    constructor(p: P) {
      this.r = this.p;
      this.p = p;
    }
  }
  // The "try" is in another function, so that the object is promoted.
  function typed(): any {
    'noinline';
    return new Typed(new P()).r;
  }
  function check() {
    'noinline';
    try {
      print(typed());
    } catch (e) {
      print(e.name);
    }
  }
  check();
// CHECK-NEXT:ReferenceError

  // The object is gone, and the field is the argument.
  class Read {
    p: P;
    constructor(p: P) {
      this.p = p;
    }
  }
  function read(p: P): any {
    const o: any = new Read(p);
    return o.p;
  }
  print(read(new P()).z);
// CHECK-NEXT:1.5

  (globalThis: any).read = read;
})();

// IR-LABEL:function read(p: classInstance(P)): classInstance(P){{.*}}
// IR-NOT:{{.*}}Alloc{{.*}}
// IR:  [[P:%[0-9]+]] = LoadParamInst (:classInstance(P)) %p: classInstance(P)
// IR-NOT:{{.*}}Alloc{{.*}}
// IR:{{ +}}ReturnInst [[P]]: classInstance(P)
// IR:function_end
