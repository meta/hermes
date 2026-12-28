/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s -Wx,-Xhermes-internal-test-methods | %FileCheck --match-full-lines %s

// The array builtins, and everything that iterates over an array, on sparse
// arrays and on arrays that become sparse while they run. They must find the
// same elements as in a dense array, and call a getter or a setter exactly
// where the specification reads or writes the element.

var isSparse = HermesInternal.isSparseArray;

// The value of the accessor that makeAccessor() defines, and how often its two
// functions were called.
var stored = 3;
var reads = 0;
var writes = 0;

// Make the element at index of arr an accessor. This makes arr sparse.
function makeAccessor(arr, index) {
  Object.defineProperty(arr, index, {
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
}

// Return a dense array with a hole.
function createDense() {
  return [5, , 3, 1];
}

// Return the same array, but sparse, with an accessor that returns 3.
function createSparse() {
  var arr = createDense();
  makeAccessor(arr, 2);
  return arr;
}

// Return a sparse array without elements.
function createEmpty() {
  var arr = createSparse();
  arr.length = 0;
  return arr;
}

// Return value as a string: the elements of an array, with "-" for a hole and
// "get" for an accessor, which is not called.
function str(value) {
  if (!Array.isArray(value)) return String(value);
  var res = [];
  for (var i = 0; i < value.length; ++i) {
    var desc = Object.getOwnPropertyDescriptor(value, i);
    res.push(!desc ? "-" : "value" in desc ? str(desc.value) : "get");
  }
  return (isSparse(value) ? "sparse" : "dense") + "[" + res.join(" ") + "]";
}

// Call func with a new array from create. Print what it returns or throws, the
// array after the call, and how often the getter (r) and the setter (w) were
// called.
function run(label, create, func) {
  stored = 3;
  var arr = create();
  reads = writes = 0;
  var res;
  try {
    res = func(arr);
  } catch (e) {
    res = e.name;
  }
  print(label + ":", str(res), "|", str(arr), "| r" + reads, "w" + writes);
}

print("reading");
// CHECK-LABEL: reading

run("at", createSparse, arr => [arr.at(0), arr.at(1), arr.at(2), arr.at(-1)]);
// CHECK-NEXT: at: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("indexOf", createSparse, arr => arr.indexOf(1));
// CHECK-NEXT: indexOf: 3 | sparse[5 - get 1] | r1 w0
run("indexOf, hole", createSparse, arr => arr.indexOf(undefined));
// CHECK-NEXT: indexOf, hole: -1 | sparse[5 - get 1] | r1 w0
run("lastIndexOf", createSparse, arr => arr.lastIndexOf(5));
// CHECK-NEXT: lastIndexOf: 0 | sparse[5 - get 1] | r1 w0
run("includes", createSparse, arr => arr.includes(1));
// CHECK-NEXT: includes: true | sparse[5 - get 1] | r1 w0
run("includes, hole", createSparse, arr => arr.includes(undefined));
// CHECK-NEXT: includes, hole: true | sparse[5 - get 1] | r0 w0
run("join", createSparse, arr => arr.join());
// CHECK-NEXT: join: 5,,3,1 | sparse[5 - get 1] | r1 w0
run("toLocaleString", createSparse, arr => arr.toLocaleString());
// CHECK-NEXT: toLocaleString: 5,,3,1 | sparse[5 - get 1] | r1 w0
run("slice", createSparse, arr => arr.slice(1));
// CHECK-NEXT: slice: dense[- 3 1] | sparse[5 - get 1] | r1 w0
run("concat", createSparse, arr => arr.concat(arr, 7));
// CHECK-NEXT: concat: dense[5 - 3 1 5 - 3 1 7] | sparse[5 - get 1] | r2 w0
run("flat", createSparse, arr => [0, [arr]].flat(2));
// CHECK-NEXT: flat: dense[0 5 3 1] | sparse[5 - get 1] | r1 w0
run("flatMap", createSparse, arr => arr.flatMap(x => [x, -x]));
// CHECK-NEXT: flatMap: dense[5 -5 3 -3 1 -1] | sparse[5 - get 1] | r1 w0
run("toReversed", createSparse, arr => arr.toReversed());
// CHECK-NEXT: toReversed: dense[1 3 undefined 5] | sparse[5 - get 1] | r1 w0
run("toSorted", createSparse, arr => arr.toSorted());
// CHECK-NEXT: toSorted: dense[1 3 5 undefined] | sparse[5 - get 1] | r1 w0
run("toSpliced", createSparse, arr => arr.toSpliced(0, 1, 8, 9));
// CHECK-NEXT: toSpliced: dense[8 9 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("with", createSparse, arr => arr.with(0, 8));
// CHECK-NEXT: with: dense[8 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("entries", createSparse, arr => [...arr.entries()].join(" "));
// CHECK-NEXT: entries: 0,5 1, 2,3 3,1 | sparse[5 - get 1] | r1 w0

// These call a function for each element. Some of them skip the holes.
run("forEach", createSparse, arr => {
  var log = [];
  arr.forEach((x, i) => log.push(i + "=" + x));
  return log.join(" ");
});
// CHECK-NEXT: forEach: 0=5 2=3 3=1 | sparse[5 - get 1] | r1 w0
run("map", createSparse, arr => arr.map(x => x * 2));
// CHECK-NEXT: map: dense[10 - 6 2] | sparse[5 - get 1] | r1 w0
run("filter", createSparse, arr => arr.filter(x => x > 1));
// CHECK-NEXT: filter: dense[5 3] | sparse[5 - get 1] | r1 w0
run("some", createSparse, arr => arr.some(x => x === 3));
// CHECK-NEXT: some: true | sparse[5 - get 1] | r1 w0
run("every", createSparse, arr => arr.every(x => x === 5));
// CHECK-NEXT: every: false | sparse[5 - get 1] | r1 w0
run("reduce", createSparse, arr => arr.reduce((acc, x) => acc + "," + x));
// CHECK-NEXT: reduce: 5,3,1 | sparse[5 - get 1] | r1 w0
run("reduceRight", createSparse, arr =>
  arr.reduceRight((acc, x) => acc + "," + x)
);
// CHECK-NEXT: reduceRight: 1,3,5 | sparse[5 - get 1] | r1 w0
run("find", createSparse, arr => arr.find(x => x < 4));
// CHECK-NEXT: find: 3 | sparse[5 - get 1] | r1 w0
run("findIndex", createSparse, arr => arr.findIndex(x => x === undefined));
// CHECK-NEXT: findIndex: 1 | sparse[5 - get 1] | r0 w0
run("findLast", createSparse, arr => arr.findLast(x => x > 1));
// CHECK-NEXT: findLast: 3 | sparse[5 - get 1] | r1 w0
run("findLastIndex", createSparse, arr => arr.findLastIndex(x => x > 3));
// CHECK-NEXT: findLastIndex: 0 | sparse[5 - get 1] | r1 w0

print("writing");
// CHECK-LABEL: writing

run("push", createSparse, arr => arr.push(7, 8));
// CHECK-NEXT: push: 6 | sparse[5 - get 1 7 8] | r0 w0
run("pop", createSparse, arr => arr.pop());
// CHECK-NEXT: pop: 1 | sparse[5 - get] | r0 w0
run("pop twice", createSparse, arr => [arr.pop(), arr.pop()]);
// CHECK-NEXT: pop twice: dense[1 3] | sparse[5 -] | r1 w0
run("shift", createSparse, arr => arr.shift());
// CHECK-NEXT: shift: 5 | sparse[- 3 get] | r1 w1
run("unshift", createSparse, arr => arr.unshift(9));
// CHECK-NEXT: unshift: 5 | sparse[9 5 - 3 1] | r1 w0
run("splice, remove", createSparse, arr => arr.splice(1, 2));
// CHECK-NEXT: splice, remove: dense[- 3] | sparse[5 1] | r1 w0
run("splice, insert", createSparse, arr => arr.splice(1, 0, 8, 9));
// CHECK-NEXT: splice, insert: dense[] | sparse[5 8 get - 3 1] | r1 w1
run("splice, replace", createSparse, arr => arr.splice(2, 1, 4));
// CHECK-NEXT: splice, replace: dense[3] | sparse[5 - get 1] | r1 w1
run("reverse", createSparse, arr => arr.reverse() === arr);
// CHECK-NEXT: reverse: true | sparse[1 3 - 5] | r1 w0
run("sort", createSparse, arr => arr.sort() === arr);
// CHECK-NEXT: sort: true | sparse[1 3 get -] | r1 w1
run("sort, function", createSparse, arr => arr.sort((a, b) => b - a) === arr);
// CHECK-NEXT: sort, function: true | sparse[5 3 get -] | r1 w1
run("fill", createSparse, arr => arr.fill(7) === arr);
// CHECK-NEXT: fill: true | sparse[7 7 get 7] | r0 w1
run("copyWithin", createSparse, arr => arr.copyWithin(0, 2) === arr);
// CHECK-NEXT: copyWithin: true | sparse[3 1 get 1] | r1 w0
run("copyWithin, up", createSparse, arr => arr.copyWithin(1, 0) === arr);
// CHECK-NEXT: copyWithin, up: true | sparse[5 5 - 3] | r1 w0

// The length of these arrays is 0, and so is the size of the dense range of
// every sparse array, so only the hidden class says that they are sparse.
print("empty");
// CHECK-LABEL: empty

run("push", createEmpty, arr => [arr.push(7, 8), Object.keys(arr).join()]);
// CHECK-NEXT: push: dense[2 0,1] | sparse[7 8] | r0 w0
run("pop", createEmpty, arr => arr.pop());
// CHECK-NEXT: pop: undefined | sparse[] | r0 w0
run("shift", createEmpty, arr => arr.shift());
// CHECK-NEXT: shift: undefined | sparse[] | r0 w0
run("unshift", createEmpty, arr => arr.unshift(7));
// CHECK-NEXT: unshift: 1 | sparse[7] | r0 w0
run("splice", createEmpty, arr => [
  arr.splice(0, 0, 7, 8),
  Object.keys(arr).join()
]);
// CHECK-NEXT: splice: dense[dense[] 0,1] | sparse[7 8] | r0 w0
run("slice", createEmpty, arr => arr.slice());
// CHECK-NEXT: slice: dense[] | sparse[] | r0 w0
run("concat", createEmpty, arr => arr.concat(arr, 7));
// CHECK-NEXT: concat: dense[7] | sparse[] | r0 w0
run("toReversed", createEmpty, arr => arr.toReversed());
// CHECK-NEXT: toReversed: dense[] | sparse[] | r0 w0
run("toSorted", createEmpty, arr => arr.toSorted());
// CHECK-NEXT: toSorted: dense[] | sparse[] | r0 w0
run("sort", createEmpty, arr => arr.sort() === arr);
// CHECK-NEXT: sort: true | sparse[] | r0 w0
run("Array.from", createEmpty, arr => Array.from(arr));
// CHECK-NEXT: Array.from: dense[] | sparse[] | r0 w0
run("spread", createEmpty, arr => [...arr]);
// CHECK-NEXT: spread: dense[] | sparse[] | r0 w0

// Return a sparse array whose element 2 cannot be deleted or written to.
function createLocked() {
  var arr = [5, 4, 3];
  Object.defineProperty(arr, 2, {writable: false, configurable: false});
  return arr;
}
print("read-only element");
// CHECK-LABEL: read-only element

run("pop", createLocked, arr => arr.pop());
// CHECK-NEXT: pop: TypeError | sparse[5 4 3] | r0 w0
run("shift", createLocked, arr => arr.shift());
// CHECK-NEXT: shift: TypeError | sparse[4 3 3] | r0 w0
run("splice", createLocked, arr => arr.splice(0, 1));
// CHECK-NEXT: splice: TypeError | sparse[4 3 3] | r0 w0
run("reverse", createLocked, arr => arr.reverse());
// CHECK-NEXT: reverse: TypeError | sparse[3 4 3] | r0 w0
run("sort", createLocked, arr => arr.sort());
// CHECK-NEXT: sort: TypeError | sparse[3 4 3] | r0 w0
run("fill", createLocked, arr => arr.fill(7));
// CHECK-NEXT: fill: TypeError | sparse[7 7 3] | r0 w0
run("push", createLocked, arr => arr.push(7));
// CHECK-NEXT: push: 4 | sparse[5 4 3 7] | r0 w0

// Print the length of arr, its representation, and its elements at indices.
function show(label, arr, ...indices) {
  print(
    label + ":",
    isSparse(arr) ? "sparse" : "dense",
    arr.length,
    ...indices.map(i => (i in arr ? i + "=" + arr[i] : i + "-"))
  );
}

print("far elements");
// CHECK-LABEL: far elements

// The last index. Everything here must visit only a few indices: trying all of
// them would take minutes.
var LAST = 4294967294;
var a = [2];
a[LAST] = 1;
print(a.at(-1), a.at(-2), a.lastIndexOf(1), a.indexOf(1, -1), a.includes(2));
// CHECK-NEXT: 1 undefined 4294967294 4294967294 true
print(str(a.slice(-2)), str([5].concat(a.splice(-1))), a.length);
// CHECK-NEXT: dense[- 1] dense[5 1] 4294967294
print(a.push(3), a.pop(), a.length);
// CHECK-NEXT: 4294967295 3 4294967294
a.push(1);
a.copyWithin(1, -1);
show("copyWithin", a, 0, 1, 2, LAST);
// CHECK-NEXT: copyWithin: sparse 4294967295 0=2 1=1 2- 4294967294=1
a.sort();
show("sort", a, 0, 1, 2, 3, LAST);
// CHECK-NEXT: sort: sparse 4294967295 0=1 1=1 2=2 3- 4294967294-
// The array cannot get longer. push() sets the length last, so it adds the
// element before it fails, but 4294967295 is not an index.
try {
  a.push(5);
} catch (e) {
  print(e.name, a.length, a[4294967295], Object.keys(a).join());
}
// CHECK-NEXT: RangeError 4294967295 5 0,1,2,4294967295

// These write far away from the elements of a dense array.
function createLong() {
  var arr = [2];
  arr.length = 5000000;
  return arr;
}
a = createLong();
a.push(3);
show("push", a, 0, 4999999, 5000000);
// CHECK-NEXT: push: sparse 5000001 0=2 4999999- 5000000=3
a = createLong();
a.fill(3, -2, -1);
show("fill", a, 0, 4999997, 4999998, 4999999);
// CHECK-NEXT: fill: sparse 5000000 0=2 4999997- 4999998=3 4999999-
a = createLong();
a.copyWithin(-1, 0);
show("copyWithin", a, 0, 4999998, 4999999);
// CHECK-NEXT: copyWithin: sparse 5000000 0=2 4999998- 4999999=2
a = createLong();
a.splice(5000000, 0, 3);
show("splice", a, 0, 4999999, 5000000);
// CHECK-NEXT: splice: sparse 5000001 0=2 4999999- 5000000=3

print("iteration");
// CHECK-LABEL: iteration

function list(...args) {
  return args.length + ": " + args.map(String).join();
}
run("for-of", createSparse, arr => {
  var log = [];
  for (var x of arr) log.push(x);
  return log;
});
// CHECK-NEXT: for-of: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("for-of, break", createSparse, arr => {
  for (var x of arr) if (x === 3) break;
  return x;
});
// CHECK-NEXT: for-of, break: 3 | sparse[5 - get 1] | r1 w0
run("spread", createSparse, arr => [0, ...arr, ...arr]);
// CHECK-NEXT: spread: dense[0 5 undefined 3 1 5 undefined 3 1] | sparse[5 - get 1] | r2 w0
run("spread, call", createSparse, arr => list(...arr));
// CHECK-NEXT: spread, call: 4: 5,undefined,3,1 | sparse[5 - get 1] | r1 w0
run("spread, new", createSparse, arr => new Array(...arr));
// CHECK-NEXT: spread, new: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("yield*", createSparse, arr => [
  ...(function* () {
    yield* arr;
  })()
]);
// CHECK-NEXT: yield*: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("Array.from", createSparse, arr => Array.from(arr));
// CHECK-NEXT: Array.from: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("Array.from, function", createSparse, arr => Array.from(arr, x => [x]));
// CHECK-NEXT: Array.from, function: dense[dense[5] dense[undefined] dense[3] dense[1]] | sparse[5 - get 1] | r1 w0
run("destructuring", createSparse, arr => {
  var [x, y = 8, ...rest] = arr;
  return [x, y, rest];
});
// CHECK-NEXT: destructuring: dense[5 8 dense[3 1]] | sparse[5 - get 1] | r1 w0
run("destructuring, first", createSparse, arr => {
  var [x, y] = arr;
  return [x, y];
});
// CHECK-NEXT: destructuring, first: dense[5 undefined] | sparse[5 - get 1] | r0 w0
run("destructuring, parameters", createSparse, arr =>
  (([x, y = 8, z = 9]) => [x, y, z])(arr)
);
// CHECK-NEXT: destructuring, parameters: dense[5 8 3] | sparse[5 - get 1] | r1 w0
run("apply", createSparse, arr => list.apply(null, arr));
// CHECK-NEXT: apply: 4: 5,undefined,3,1 | sparse[5 - get 1] | r1 w0
run("Reflect.apply", createSparse, arr => Reflect.apply(list, null, arr));
// CHECK-NEXT: Reflect.apply: 4: 5,undefined,3,1 | sparse[5 - get 1] | r1 w0
run("Set", createSparse, arr => list(...new Set(arr)));
// CHECK-NEXT: Set: 4: 5,undefined,3,1 | sparse[5 - get 1] | r1 w0
run("new Float64Array", createSparse, arr => new Float64Array(arr));
// CHECK-NEXT: new Float64Array: 5,NaN,3,1 | sparse[5 - get 1] | r1 w0
run("Float64Array.from", createSparse, arr => Float64Array.from(arr));
// CHECK-NEXT: Float64Array.from: 5,NaN,3,1 | sparse[5 - get 1] | r1 w0
run("Float64Array set", createSparse, arr => {
  var res = new Float64Array(5);
  res.set(arr, 1);
  return res;
});
// CHECK-NEXT: Float64Array set: 0,5,NaN,3,1 | sparse[5 - get 1] | r1 w0
run("JSON.stringify, keys", createSparse, arr =>
  JSON.stringify({1: "a", 2: "b", 3: "c", 5: "d"}, arr)
);
// CHECK-NEXT: JSON.stringify, keys: {"5":"d","3":"c","1":"a"} | sparse[5 - get 1] | r1 w0

// The array becomes sparse after the operation has started, for most of them
// after they have read some elements.
print("change");
// CHECK-LABEL: change

// Return an object that makes an element of arr an accessor when it is
// converted to a primitive value or to JSON. The conversion returns result.
function changer(arr, result) {
  function change() {
    if (!isSparse(arr)) makeAccessor(arr, 2);
    return result;
  }
  return {valueOf: change, toString: change, toJSON: change};
}
run("forEach", createDense, arr => {
  var log = [];
  arr.forEach((x, i) => {
    if (i === 0) makeAccessor(arr, 2);
    log.push(i + "=" + x);
  });
  return log.join(" ");
});
// CHECK-NEXT: forEach: 0=5 2=3 3=1 | sparse[5 - get 1] | r1 w0
run("map", createDense, arr =>
  arr.map((x, i) => {
    if (i === 0) makeAccessor(arr, 2);
    return -x;
  })
);
// CHECK-NEXT: map: dense[-5 - -3 -1] | sparse[5 - get 1] | r1 w0
run("reduce, far write", createDense, arr => {
  var res = arr.reduce((acc, x, i) => {
    if (i === 2) arr[5000000] = 9;
    return acc + "," + x;
  });
  arr.length = 4;
  return res;
});
// CHECK-NEXT: reduce, far write: 5,3,1 | sparse[5 - 3 1] | r0 w0
run("sort", createDense, arr => {
  arr.sort((x, y) => {
    if (!isSparse(arr)) makeAccessor(arr, 2);
    return x - y;
  });
});
// CHECK-NEXT: sort: undefined | sparse[1 3 get -] | r0 w1
run("slice", createDense, arr => arr.slice(changer(arr, 1)));
// CHECK-NEXT: slice: dense[- 3 1] | sparse[5 - get 1] | r1 w0
run("splice", createDense, arr => arr.splice(changer(arr, 1), 2));
// CHECK-NEXT: splice: dense[- 3] | sparse[5 1] | r1 w0
run("indexOf", createDense, arr => arr.indexOf(1, changer(arr, 1)));
// CHECK-NEXT: indexOf: 3 | sparse[5 - get 1] | r1 w0
run("lastIndexOf", createDense, arr => arr.lastIndexOf(5, changer(arr, 3)));
// CHECK-NEXT: lastIndexOf: 0 | sparse[5 - get 1] | r1 w0
run("includes", createDense, arr => arr.includes(1, changer(arr, 2)));
// CHECK-NEXT: includes: true | sparse[5 - get 1] | r1 w0
run("concat", createDense, arr => {
  var first = [0];
  Object.defineProperty(first, 0, {
    get() {
      makeAccessor(arr, 2);
      return 0;
    }
  });
  return first.concat(arr);
});
// CHECK-NEXT: concat: dense[0 5 - 3 1] | sparse[5 - get 1] | r1 w0
run("join", createDense, arr => {
  arr[0] = changer(arr, "x");
  return arr.join();
});
// CHECK-NEXT: join: x,,3,1 | sparse[x - get 1] | r1 w0
run("JSON.stringify", createDense, arr => {
  arr[0] = changer(arr, "x");
  return JSON.stringify(arr);
});
// CHECK-NEXT: JSON.stringify: ["x",null,3,1] | sparse[x - get 1] | r1 w0
run("for-of", createDense, arr => {
  var log = [];
  for (var x of arr) {
    if (!isSparse(arr)) makeAccessor(arr, 2);
    log.push(x);
  }
  return log;
});
// CHECK-NEXT: for-of: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("Array.from", createDense, arr =>
  Array.from(arr, x => {
    if (!isSparse(arr)) makeAccessor(arr, 2);
    return x;
  })
);
// CHECK-NEXT: Array.from: dense[5 undefined 3 1] | sparse[5 - get 1] | r1 w0
run("Float64Array set", createDense, arr => {
  arr[0] = changer(arr, 6);
  var res = new Float64Array(4);
  res.set(arr);
  return res;
});
// CHECK-NEXT: Float64Array set: 6,NaN,3,1 | sparse[6 - get 1] | r1 w0
