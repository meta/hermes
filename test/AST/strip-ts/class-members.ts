/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s
// RUN: (! printf 'class A { constructor(private x) {}\n get y(): T;\n @d declare z;\n @d abstract m(); }' | %hermesc -transform-ts -dump-transformed-ast - 2>&1) | %FileCheck --check-prefix=ERROR %s

abstract class Shape {
  abstract area(): number;
  abstract readonly name: string;
  [key: string]: unknown;
  describe?(): string { return `${this.name}: ${this.area()}`; }
}

class Square extends Shape {
  override readonly name = 'square';
  side!: number;
  // This is only a type, so it doesn't overwrite the property of the base.
  declare describe: () => string;

  constructor();
  constructor(side: number);
  constructor(side = 1) { super(); this.side = side; }

  override area(): number;
  override area(power?: number): number { return this.side ** (power ?? 2); }
}

print(new Square(3).describe(), new Square().area());
// CHECK: square: 9 1
print(Object.getOwnPropertyNames(new Square(3)).join());
// CHECK-NEXT: name,side
print(Object.getOwnPropertyNames(Shape.prototype).join());
// CHECK-NEXT: constructor,describe

// ERROR: :1:23: error: TypeScript parameter properties are not supported with --transform-ts
// ERROR: :2:2: error: an accessor that isn't abstract must have a body
// ERROR: :3:2: error: a member that is only a type can't have a decorator
// ERROR: :4:2: error: a member that is only a type can't have a decorator
