/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xes6-proxy=false %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

print(typeof Array.fromAsync, Array.fromAsync.length, Array.fromAsync.name);
// CHECK: function 1 fromAsync
print('prototype' in Array.fromAsync);
// CHECK-NEXT: false
try {
  new Array.fromAsync([]);
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

function show(label, promise) {
  return promise.then(
    function (v) {
      print(label + ':', JSON.stringify(v), Array.isArray(v));
    },
    function (e) {
      print(label + ': rejected', e.name, e.message);
    }
  );
}

var asyncIterable = {
  [Symbol.asyncIterator]() {
    var i = 0;
    return {
      next() {
        i++;
        return Promise.resolve(i < 3 ? {value: i, done: false} : {done: true});
      },
    };
  },
};

var closed = 0;
var endless = {
  [Symbol.iterator]() {
    var i = 0;
    return {
      next() {
        return {value: i++, done: false};
      },
      return() {
        closed++;
        return {};
      },
    };
  },
};

function Ctor() {
  this.fromCtor = true;
}

var steps = [
  function () {
    return show('sync', Array.fromAsync([1, Promise.resolve(2), 3]));
  },
  // CHECK-NEXT: sync: [1,2,3] true
  function () {
    return show('async', Array.fromAsync(asyncIterable));
  },
  // CHECK-NEXT: async: [1,2] true
  function () {
    return show(
      'array-like',
      Array.fromAsync({length: 2, 0: 'a', 1: Promise.resolve('b')})
    );
  },
  // CHECK-NEXT: array-like: ["a","b"] true
  function () {
    return show(
      'mapper',
      Array.fromAsync(
        [1, 2],
        function (x, i) {
          return Promise.resolve(x * this.m + i);
        },
        {m: 10}
      )
    );
  },
  // CHECK-NEXT: mapper: [10,21] true
  function () {
    return show('bad mapper', Array.fromAsync([1], 5));
  },
  // CHECK-NEXT: bad mapper: rejected TypeError Array.fromAsync: mapper is not a function
  function () {
    return show(
      'rejected value',
      Array.fromAsync([Promise.reject(new Error('boom'))])
    );
  },
  // CHECK-NEXT: rejected value: rejected Error boom
  function () {
    return show(
      'mapper throws',
      Array.fromAsync(endless, function (x) {
        if (x === 2) throw new Error('stop');
        return x;
      })
    ).then(function () {
      print('closed:', closed);
    });
  },
  // CHECK-NEXT: mapper throws: rejected Error stop
  // CHECK-NEXT: closed: 1
  function () {
    return Array.fromAsync.call(Ctor, [1, 2]).then(function (v) {
      print('ctor:', v instanceof Ctor, v.fromCtor, v.length, v[0], v[1]);
    });
  },
  // CHECK-NEXT: ctor: true true 2 1 2
];

steps.reduce(function (prev, step) {
  return prev.then(step);
}, Promise.resolve());
