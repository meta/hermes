/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// The keys of a sparse array: its indices in ascending order, then its other
// string keys and its symbols, each in the order in which they were added.

var isSparse = HermesInternal.isSparseArray;

function keysForIn(obj) {
  var res = [];
  for (var key in obj) res.push(typeof key + " " + key);
  return res.join();
}

var a = [1];
a.name = "n";
a[Symbol("5")] = "s";
a[5000000] = 2;
a[7] = 3;
Object.defineProperty(a, 3, {value: 4, enumerable: false});
Object.defineProperty(a, 9, {get: () => 5, enumerable: true});

print(isSparse(a), a.length);
// CHECK: true 5000001
print(Object.keys(a).join());
// CHECK-NEXT: 0,7,9,5000000,name
print(Object.getOwnPropertyNames(a).join());
// CHECK-NEXT: 0,3,7,9,5000000,length,name
print(Reflect.ownKeys(a).map(String).join());
// CHECK-NEXT: 0,3,7,9,5000000,length,name,Symbol(5)
print(Reflect.ownKeys(a).every(key => typeof key !== "number"));
// CHECK-NEXT: true
print(Object.entries(a).join(" "));
// CHECK-NEXT: 0,1 7,3 9,5 5000000,2 name,n
print(Object.values(a).join());
// CHECK-NEXT: 1,3,5,2,n
print(keysForIn(a));
// CHECK-NEXT: string 0,string 7,string 9,string 5000000,string name

// An object finds the elements of its prototype, and its own ones hide them.
var child = Object.create(a);
child[7] = 0;
child[8] = 0;
print(keysForIn(child));
// CHECK-NEXT: string 7,string 8,string 0,string 9,string 5000000,string name
print(Object.keys(child).join());
// CHECK-NEXT: 7,8

// A proxy asks for the keys and the descriptors of its target.
var proxy = new Proxy(a, {});
print(Reflect.ownKeys(proxy).map(String).join());
// CHECK-NEXT: 0,3,7,9,5000000,length,name,Symbol(5)
var descs = Object.getOwnPropertyDescriptors(proxy);
print(Reflect.ownKeys(descs).map(String).join());
// CHECK-NEXT: 0,3,7,9,5000000,length,name,Symbol(5)
print(JSON.stringify(descs[3]), JSON.stringify(descs[7]));
// CHECK-NEXT: {"value":4,"writable":false,"enumerable":false,"configurable":false} {"value":3,"writable":true,"enumerable":true,"configurable":true}
print(descs[9].get(), descs[9].set, descs[9].enumerable, descs.length.value);
// CHECK-NEXT: 5 undefined true 5000001
proxy[7] = 30;
print(delete proxy[0], delete proxy[3], 0 in a, 3 in a, a[7]);
// CHECK-NEXT: true false false true 30

// The last index, on an array that has another element. An enumeration that
// tried every index in between would take minutes.
a = [1];
a[4294967294] = 2;
print(isSparse(a), a.length, a[4294967294]);
// CHECK-NEXT: true 4294967295 2
print(Object.keys(a).join(), Object.getOwnPropertyNames(a).join());
// CHECK-NEXT: 0,4294967294 0,4294967294,length
print(keysForIn(a), JSON.stringify({...a}));
// CHECK-NEXT: string 0,string 4294967294 {"0":1,"4294967294":2}
// The next integer is not an index.
a[4294967295] = 3;
print(Object.getOwnPropertyNames(a).join(), a.length);
// CHECK-NEXT: 0,4294967294,length,4294967295 4294967295
Object.defineProperty(a, 4294967293, {value: 4});
print(Object.getOwnPropertyNames(a).join());
// CHECK-NEXT: 0,4294967293,4294967294,length,4294967295
a = [1];
a[4294967294] = 2;
a.length = 0;
print(isSparse(a), a.length, a[0], a[4294967294], Object.keys(a).length);
// CHECK-NEXT: true 0 undefined undefined 0
