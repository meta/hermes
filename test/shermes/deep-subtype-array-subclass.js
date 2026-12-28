/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -dump-ir -Xdump-functions=main %s | %FileCheck --check-prefix=IR %s
// RUN: %shermes -typed -O -dump-ir %s | %FileCheck --check-prefix=OPT --implicit-check-not='UnionNarrowTrustedInst (:array(number))' %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A class extending Array<number> stored into number[] slots: a local
// variable and a static field. A class whose superclass chain ends at
// array(number) is a subtype of it (DS7), so neither store needs a narrow.
// typed-new-array.js stores the same pair (its `const a: number[] = f`) and
// runs it, but checks no IR. Flow does not see push on Foo ("property push
// not defined in class Foo"), so it is called through the number[] binding.

(function main() {

class Foo extends Array<number> {
  m(): number {
    return 1;
  }
}
class S {
  static slot: number[] = [];
}

const f: Foo = new Foo();
const a: number[] = f;
a.push(3);
S.slot = f;
print(S.slot[0], a.length);
// CHECK: 3 1

})();

// IR-LABEL: function main(
// IR-NOT: UnionNarrowTrustedInst (:array(number)) %{{[0-9]+}}: classInstance(Foo)
// IR: StoreFrameInst %{{[0-9]+}}: environment, %{{[0-9]+}}: classInstance(Foo), [%VS{{[0-9]+}}.a]: uninit|array(number)
// IR-NOT: UnionNarrowTrustedInst (:array(number)) %{{[0-9]+}}: classInstance(Foo)
// IR: StoreFrameInst %{{[0-9]+}}: environment, %{{[0-9]+}}: classInstance(Foo), [%VS{{[0-9]+}}.slot]: uninit|array(number)
// IR-NOT: UnionNarrowTrustedInst (:array(number)) %{{[0-9]+}}: classInstance(Foo)
// IR: function_end

// At -O the stores are promoted, and the fast-array instructions take f's
// value, classInstance(Foo), directly: there is no narrow to array(number),
// and the cast of a's value to number[] is redundant only because Foo is a
// subtype of array(number).
// OPT: [[F:%[0-9]+]] = UnionNarrowTrustedInst (:classInstance(Foo)) %{{[0-9]+}}: object
// OPT-NEXT: FastArrayPushInst 3: uint31, [[F]]: classInstance(Foo)
// OPT: FastArrayLoadInst (:number) [[F]]: classInstance(Foo), 0: uint31
// OPT-NEXT: FastArrayLengthInst (:uint32) [[F]]: classInstance(Foo)
