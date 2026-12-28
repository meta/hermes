/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// An arguments object becomes sparse in the same cases as an array, but adding
// an element does not change its length.

var isSparse = HermesInternal.isSparseArray;
var define = Object.defineProperty;

// Return the arguments object of a call.
function getArguments() {
  "use strict";
  return arguments;
}

// Return the attributes and the value of the own property key of obj:
// "EWC=5", or "EC,get,set" for an accessor, or "none".
function describe(obj, key) {
  var desc = Object.getOwnPropertyDescriptor(obj, key);
  if (!desc) return "none";
  var res =
    (desc.enumerable ? "E" : "") +
    (desc.writable ? "W" : "") +
    (desc.configurable ? "C" : "");
  if ("value" in desc) return res + "=" + desc.value;
  return res + (desc.get ? ",get" : "") + (desc.set ? ",set" : "");
}

// Print the representation and the length of args, and its elements at indices.
function show(label, args, ...indices) {
  print(
    label,
    isSparse(args) ? "sparse" : "dense",
    "length:" + args.length,
    ...indices.map(i => i + ":" + describe(args, i))
  );
}

// Print what func returns, or the name of the error that it throws.
function attempt(label, func) {
  var res;
  try {
    res = func();
  } catch (e) {
    res = e.name;
  }
  print(label, res);
}

print("other attributes");
// CHECK-LABEL: other attributes

var a = getArguments(1, 2, 3);
show("before", a, 0, 1, 2, 3);
// CHECK-NEXT: before dense length:3 0:EWC=1 1:EWC=2 2:EWC=3 3:none
define(a, 0, {writable: false});
show("change", a, 0, 1, 2);
// CHECK-NEXT: change sparse length:3 0:EC=1 1:EWC=2 2:EWC=3
a[0] = 10;
a[1] = 20;
print(a[0], a[1], a[2], a[3]);
// CHECK-NEXT: 1 20 3 undefined
attempt("strict", () => {
  "use strict";
  a[0] = 10;
});
// CHECK-NEXT: strict TypeError

// A new element. The accessor is called for each read and write.
var log = "";
a = getArguments(1, 2);
define(a, 5, {
  get() {
    log += " get";
    return 6;
  },
  set(value) {
    log += " set " + value;
  },
  configurable: true
});
show("new", a, 0, 1, 2, 5);
// CHECK-NEXT: new sparse length:2 0:EWC=1 1:EWC=2 2:none 5:C,get,set
a[5] = a[5] + 1;
print("accessor:" + log);
// CHECK-NEXT: accessor: get set 7

print("far write");
// CHECK-LABEL: far write

a = getArguments(1, 2);
a[1000000] = 3;
show("near", a, 0, 1, 1000000);
// CHECK-NEXT: near dense length:2 0:EWC=1 1:EWC=2 1000000:EWC=3
a = getArguments(1, 2);
a[5000000] = 3;
show("far", a, 0, 1, 2, 5000000);
// CHECK-NEXT: far sparse length:2 0:EWC=1 1:EWC=2 2:none 5000000:EWC=3
a[2] = 4;
a.name = "n";
define(a, 1, {enumerable: false});
print(Object.keys(a).join(), 5000000 in a, 3 in a);
// CHECK-NEXT: 0,2,5000000,name true false
print(delete a[2], delete a[0], a[0], a[2], a[5000000]);
// CHECK-NEXT: true true undefined undefined 3

Object.freeze(a);
show("freeze", a, 0, 1, 5000000);
// CHECK-NEXT: freeze sparse length:2 0:none 1:=2 5000000:E=3
a[1] = 20;
a[0] = 10;
print(Object.isFrozen(a), delete a[1], a[0], a[1]);
// CHECK-NEXT: true false undefined 2

// The function's own arguments object, which the compiler creates only when it
// is needed. The parameters do not change with it.
function inside(x, y) {
  "use strict";
  var res = [arguments.length, arguments[0]];
  define(arguments, 0, {value: 7, writable: false});
  arguments[5000000] = 8;
  res.push(isSparse(arguments), arguments.length);
  for (var i of [0, 1, 2, 5000000]) res.push(arguments[i]);
  return res.concat(x, y).join();
}
print("inside", inside(5, 6));
// CHECK-NEXT: inside 2,5,true,2,7,6,,8,5,6

print("builtins");
// CHECK-LABEL: builtins

// Return the sparse arguments object 5, a hole, an accessor, 1.
var stored = 3;
var reads = 0;
var writes = 0;
function createSparse() {
  var res = getArguments(5, 0, 3, 1);
  delete res[1];
  define(res, 2, {
    get() {
      ++reads;
      return stored;
    },
    set(value) {
      ++writes;
      stored = value;
    },
    enumerable: true,
    configurable: true
  });
  return res;
}
function list(...args) {
  return args.length + ": " + args.map(String).join();
}
var proto = Array.prototype;

// Everything that reads the elements calls the getter once.
for (var func of [
  args => list(...args),
  args => list.apply(null, args),
  args => list(...Array.from(args)),
  args => {
    var [x, y = 8, ...rest] = args;
    return list(x, y, rest);
  },
  args => proto.join.call(args),
  args => proto.slice.call(args).join(),
  args => proto.map.call(args, x => x * 2).join(),
  args => proto.indexOf.call(args, 1),
  args => new Float64Array(args).join()
]) {
  a = createSparse();
  reads = 0;
  print(func(a), "reads", reads, isSparse(a));
}
// CHECK-NEXT: 4: 5,undefined,3,1 reads 1 true
// CHECK-NEXT: 4: 5,undefined,3,1 reads 1 true
// CHECK-NEXT: 4: 5,undefined,3,1 reads 1 true
// CHECK-NEXT: 3: 5,8,3,1 reads 1 true
// CHECK-NEXT: 5,,3,1 reads 1 true
// CHECK-NEXT: 5,,3,1 reads 1 true
// CHECK-NEXT: 10,,6,2 reads 1 true
// CHECK-NEXT: 3 reads 1 true
// CHECK-NEXT: 5,NaN,3,1 reads 1 true

// The builtins that write set the length too.
a = createSparse();
proto.push.call(a, 7);
show("push", a, 0, 1, 2, 3, 4);
// CHECK-NEXT: push sparse length:5 0:EWC=5 1:none 2:EC,get,set 3:EWC=1 4:EWC=7
print(proto.pop.call(a), proto.pop.call(a), proto.pop.call(a));
// CHECK-NEXT: 7 1 3
show("pop", a, 0, 1, 2, 3, 4);
// CHECK-NEXT: pop sparse length:2 0:EWC=5 1:none 2:none 3:none 4:none
a = createSparse();
reads = writes = 0;
proto.sort.call(a);
show("sort", a, 0, 1, 2, 3);
// CHECK-NEXT: sort sparse length:4 0:EWC=1 1:EWC=3 2:EC,get,set 3:none
print(reads, writes, a[2]);
// CHECK-NEXT: 1 1 5

// The length can be larger than an array index. The builtins then read numbers
// that are not indices, and must not find the elements with their lower 32 bits.
[getArguments(5, 6), createSparse()].forEach(function (args) {
  args.length = 2 ** 32 + 2;
  args[2 ** 32 + 1] = "large";
  var from = 2 ** 32 - 1;
  print(
    isSparse(args),
    proto.indexOf.call(args, 5, from),
    proto.includes.call(args, 5, from),
    proto.indexOf.call(args, "large", from),
    proto.at.call(args, -1),
    proto.at.call(args, -2)
  );
});
// CHECK-NEXT: false -1 false 4294967297 large undefined
// CHECK-NEXT: true -1 false 4294967297 large undefined
