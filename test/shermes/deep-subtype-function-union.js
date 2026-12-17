/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -verify-ir -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -dump-ir %s | %FileCheck --check-prefix=IR --implicit-check-not='=> string)|function(' %s

// A union of two function types whose parameters are related classes. With
// contravariant parameters (DS5), (x: Animal) => string is a subtype of
// (x: Dog) => string, so the union is the supertype arm, (x: Dog) => string:
// no line prints a union of the two arms. pick's return type is the union
// annotation lowered by IRGen, and the conditional in its body is joined by
// TypeInference; each call of pick has the supertype arm as its type.

(function () {

class Animal {}
class Dog extends Animal {}

function onAnimal(x: Animal): string {
  return 'animal';
}
function onDog(x: Dog): string {
  return 'dog';
}

function pick(b: boolean): ((x: Animal) => string) | ((x: Dog) => string) {
  'noinline';
  // Flow types the conditional as the union of its arms.
  return b ? onAnimal : onDog;
}

const f: (x: Dog) => string = pick(true);
const g: (x: Dog) => string = pick(false);
print(f(new Dog()), g(new Dog()));
// CHECK: animal dog

})();

// IR: CallInst {{.*}}(:function((classInstance(Dog)) => string))
// IR: CallInst {{.*}}(:function((classInstance(Dog)) => string))
