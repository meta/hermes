/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xhermes-internal-test-methods -O %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -O -emit-binary -out %t.hbc %s && %hermes -Xhermes-internal-test-methods %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

function filled(length) {
  var buffer = new ArrayBuffer(length);
  var view = new Uint8Array(buffer);
  for (var i = 0; i < length; i++) {
    view[i] = i + 1;
  }
  return buffer;
}

function bytes(buffer) {
  return Array.prototype.join.call(new Uint8Array(buffer), ',');
}

print('properties');
// CHECK-LABEL: properties
for (var name of ['transfer', 'transferToFixedLength']) {
  var desc = Object.getOwnPropertyDescriptor(ArrayBuffer.prototype, name);
  print(
    name,
    ArrayBuffer.prototype[name].length,
    desc.writable,
    desc.enumerable,
    desc.configurable,
  );
}
// CHECK-NEXT: transfer 0 true false true
// CHECK-NEXT: transferToFixedLength 0 true false true

print('transfer');
// CHECK-LABEL: transfer
var buffer = filled(4);
var view = new Uint8Array(buffer);
var moved = buffer.transfer();
print(buffer.detached, buffer.byteLength, view.length);
// CHECK-NEXT: true 0 0
print(moved.detached, moved.byteLength, bytes(moved));
// CHECK-NEXT: false 4 1,2,3,4
print(Object.getPrototypeOf(moved) === ArrayBuffer.prototype);
// CHECK-NEXT: true

print('transfer with a length');
// CHECK-LABEL: transfer with a length
print(bytes(filled(4).transfer(6)));
// CHECK-NEXT: 1,2,3,4,0,0
print(bytes(filled(4).transfer(2)));
// CHECK-NEXT: 1,2
print(filled(4).transfer(0).byteLength);
// CHECK-NEXT: 0
print(bytes(filled(4).transfer(3.9)));
// CHECK-NEXT: 1,2,3
print(new ArrayBuffer(0).transfer().byteLength);
// CHECK-NEXT: 0

print('transferToFixedLength');
// CHECK-LABEL: transferToFixedLength
var buffer = filled(3);
var fixed = buffer.transferToFixedLength(5);
print(buffer.detached, bytes(fixed));
// CHECK-NEXT: true 1,2,3,0,0
print(bytes(fixed.transferToFixedLength()), fixed.detached);
// CHECK-NEXT: 1,2,3,0,0 true

print('subclass');
// CHECK-LABEL: subclass
class MyBuffer extends ArrayBuffer {}
var moved = new MyBuffer(2).transfer();
print(moved instanceof MyBuffer, moved.constructor === ArrayBuffer);
// CHECK-NEXT: false true

print('errors');
// CHECK-LABEL: errors
var detached = new ArrayBuffer(4);
HermesInternal.detachArrayBuffer(detached);
try {
  detached.transfer();
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
try {
  ArrayBuffer.prototype.transfer.call(new Uint8Array(4));
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
var buffer = filled(4);
try {
  buffer.transferToFixedLength(-1);
} catch (e) {
  print(e.name, buffer.detached);
}
// CHECK-NEXT: RangeError false
var buffer = filled(4);
try {
  buffer.transfer({
    valueOf: function () {
      HermesInternal.detachArrayBuffer(buffer);
      return 4;
    },
  });
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
