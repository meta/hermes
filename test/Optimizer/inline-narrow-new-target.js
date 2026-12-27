/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xenable-tdz -Xcustom-opt=simplestackpromotion,frameloadstoreopts,mem2reg,functionanalysis,inlining -Xdump-functions=captured,superInArrow,func -dump-ir %s | %FileCheck --match-full-lines --check-prefix=TDZ %s
// RUN: %hermesc -O -Xdump-functions=make,makePlain -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -Xcustom-opt=simplestackpromotion,frameloadstoreopts,mem2reg,functionanalysis,inlining -Xdump-functions=makeFunc -dump-ir %s | %FileCheck --match-full-lines --check-prefix=FUNC %s

// The new.target of a class constructor is an object, and that of a function is
// an object or undefined, but the new.target operand of a call can have a wider
// type. When such a call is inlined, the operand must be narrowed if it is
// stored into the variable that captures new.target.

// With TDZ, the class is not used directly, but through a narrow to any that
// removes "empty".
function captured() {
  class C {
    constructor() {
      (() => new.target)();
    }
  }
  new C();
}
// TDZ-LABEL:function captured(): any{{.*}}
// TDZ:  [[NT:%[0-9]+]] = UnionNarrowTrustedInst (:object) %{{[0-9]+}}: any
// TDZ-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[NT]]: object, {{.*}}new.target]: object
// TDZ:function_end

function superInArrow(B) {
  class D extends B {
    constructor() {
      (() => {
        super();
      })();
    }
  }
  new D();
}
// TDZ-LABEL:function superInArrow(B: any): any{{.*}}
// TDZ:  [[NT:%[0-9]+]] = UnionNarrowTrustedInst (:object) %{{[0-9]+}}: any
// TDZ-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[NT]]: object, {{.*}}new.target]: object
// TDZ:function_end

function func() {
  const F = function () {
    (() => new.target)();
  };
  new F();
}
// TDZ-LABEL:function func(): any{{.*}}
// TDZ:  [[NT:%[0-9]+]] = UnionNarrowTrustedInst (:undefined|object) %{{[0-9]+}}: any
// TDZ-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[NT]]: undefined|object, {{.*}}new.target]: undefined|object
// TDZ:function_end

// Without TDZ, a class that is used above its definition is loaded from a
// variable that can also be undefined.
function early(sink) {
  sink(function make() {
    return new C();
  });
  class C {
    constructor() {
      this.f = () => new.target;
    }
  }
}
// CHECK-LABEL:function make(): object{{.*}}
// CHECK:  [[NT:%[0-9]+]] = UnionNarrowTrustedInst (:untypedFunction) %{{[0-9]+}}: undefined|untypedFunction
// CHECK-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[NT]]: untypedFunction, {{.*}}new.target]: object
// CHECK:function_end

// The same happens without TDZ for a function that is loaded from its variable.
function inOther(sink) {
  function NT() {
    const f = () => new.target;
    sink(f() !== undefined);
  }
  sink(function makeFunc() {
    return new NT();
  });
}
// FUNC-LABEL:function makeFunc(): any{{.*}}
// FUNC:  [[NT:%[0-9]+]] = UnionNarrowTrustedInst (:undefined|object) %{{[0-9]+}}: any
// FUNC-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[NT]]: undefined|object, {{.*}}new.target]: undefined|object
// FUNC:function_end

// Nothing here needs the type of new.target: no narrow.
function earlyPlain(sink) {
  sink(function makePlain() {
    return new C();
  });
  class C {
    constructor() {
      this.x = 1;
    }
  }
}
// CHECK-LABEL:function makePlain(): object{{.*}}
// CHECK-NOT:{{.*}}UnionNarrowTrustedInst{{.*}}
// CHECK:  %{{[0-9]+}} = LoadPropertyInst (:any) %{{[0-9]+}}: undefined|untypedFunction, "prototype": string
// CHECK-NOT:{{.*}}UnionNarrowTrustedInst{{.*}}
// CHECK:function_end
