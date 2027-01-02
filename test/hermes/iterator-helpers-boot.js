/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// The iterator helpers are installed by internal JS at boot. This test pins
// what a program can observe of them: the own keys (in order), attributes,
// function names and lengths of Iterator, Iterator.prototype, the helper
// prototype and the wrapper prototype of Iterator.from, and the results and
// errors of every helper, so a change in install order, attributes or
// behaviour fails here.

'use strict';

function main() {
  function fmt(v) {
    if (Array.isArray(v)) return '[' + v.map(fmt).join(',') + ']';
    if (typeof v === 'string') return JSON.stringify(v);
    if (typeof v === 'symbol') return String(v);
    if (typeof v === 'function') return 'function ' + v.name;
    if (v === 0 && 1 / v < 0) return '-0';
    if (v !== null && typeof v === 'object') {
      return (
        '{' +
        Object.keys(v)
          .map(function (k) {
            return k + ':' + fmt(v[k]);
          })
          .join(',') +
        '}'
      );
    }
    return String(v);
  }

  function fnInfo(f) {
    return 'name=' + JSON.stringify(f.name) + ' length=' + f.length;
  }

  function describe(label, obj) {
    print(label);
    var keys = Reflect.ownKeys(obj);
    for (var i = 0; i < keys.length; ++i) {
      var k = keys[i];
      var d = Object.getOwnPropertyDescriptor(obj, k);
      var line = '  ' + String(k) + ' ';
      line += d.enumerable ? 'e' : '-';
      line += d.configurable ? 'c' : '-';
      if ('value' in d) {
        line += d.writable ? 'w' : '-';
        line += ' data ' + typeof d.value;
        if (typeof d.value === 'function') line += ' ' + fnInfo(d.value);
        else if (typeof d.value !== 'object') line += ' ' + fmt(d.value);
      } else {
        line += ' accessor';
        line += ' get:' + (d.get ? fnInfo(d.get) : 'undefined');
        line += ' set:' + (d.set ? fnInfo(d.set) : 'undefined');
      }
      print(line);
    }
  }

  function show(label, f) {
    var r;
    try {
      r = fmt(f());
    } catch (e) {
      r = 'threw ' + e.name + ': ' + e.message;
    }
    print(label + ': ' + r);
  }

  // An iterator whose next() returns a non-object.
  function badNext() {
    return {
      __proto__: Iterator.prototype,
      next: function () {
        return 1;
      },
    };
  }

  // An iterator over [1, 2, 3] that counts return() calls.
  var closed = 0;
  function counted() {
    var i = 0;
    return {
      __proto__: Iterator.prototype,
      next: function () {
        ++i;
        return {value: i, done: i > 3};
      },
      return: function () {
        ++closed;
        return {};
      },
    };
  }

  var helperProto = Object.getPrototypeOf(
    Iterator.prototype.map.call([].values(), function (x) {
      return x;
    }),
  );
  var wrapperProto = Object.getPrototypeOf(
    Iterator.from({
      next: function () {},
    }),
  );

  describe('Iterator', Iterator);
  describe('Iterator.prototype', Iterator.prototype);
  describe('helper prototype', helperProto);
  describe('wrapper prototype', wrapperProto);
  print(
    'protos ' +
      (Object.getPrototypeOf(Iterator) === Function.prototype) +
      ' ' +
      (Object.getPrototypeOf(Iterator.prototype) === Object.prototype) +
      ' ' +
      (Object.getPrototypeOf(helperProto) === Iterator.prototype) +
      ' ' +
      (Object.getPrototypeOf(wrapperProto) === Iterator.prototype) +
      ' ' +
      (Object.getPrototypeOf(Object.getPrototypeOf([].values())) ===
        Iterator.prototype),
  );
  show('toStringTag', function () {
    return Object.prototype.toString.call(Iterator.prototype);
  });
  show('helper toStringTag', function () {
    return Object.prototype.toString.call(helperProto);
  });

  var dbl = function (x) {
    return x * 2;
  };
  var odd = function (x) {
    return x % 2 === 1;
  };
  var gt1 = function (x) {
    return x > 1;
  };

  // Iterator constructor.
  show('Iterator()', function () {
    return Iterator();
  });
  show('new Iterator()', function () {
    return new Iterator();
  });
  show('subclass', function () {
    class Sub extends Iterator {}
    var s = new Sub();
    return [s instanceof Iterator, s.constructor === Sub];
  });

  // map
  show('map', function () {
    return [1, 2, 3].values().map(dbl).toArray();
  });
  show('map index', function () {
    return [5, 6]
      .values()
      .map(function (x, i) {
        return [x, i];
      })
      .toArray();
  });
  show('map step', function () {
    var it = [1].values().map(dbl);
    return [it.next(), it.next()];
  });
  show('map non-callable', function () {
    return [].values().map(1);
  });
  show('map non-object this', function () {
    return Iterator.prototype.map.call(1, dbl);
  });
  show('map bad next', function () {
    return badNext().map(dbl).next();
  });
  show('map return', function () {
    closed = 0;
    var it = counted().map(dbl);
    it.next();
    return [it.return(), closed, it.next()];
  });

  // filter
  show('filter', function () {
    return [1, 2, 3, 4].values().filter(odd).toArray();
  });
  show('filter non-callable', function () {
    return [].values().filter({});
  });
  show('filter bad next', function () {
    return badNext().filter(odd).next();
  });

  // take
  show('take', function () {
    return [1, 2, 3].values().take(2).toArray();
  });
  show('take 0', function () {
    closed = 0;
    var r = counted().take(0).toArray();
    return [r, closed];
  });
  show('take negative', function () {
    return [].values().take(-1);
  });
  show('take NaN', function () {
    return [].values().take(NaN);
  });
  show('take bad next', function () {
    return badNext().take(1).next();
  });

  // drop
  show('drop', function () {
    return [1, 2, 3].values().drop(1).toArray();
  });
  show('drop negative', function () {
    return [].values().drop(-1);
  });
  show('drop NaN', function () {
    return [].values().drop(NaN);
  });
  show('drop bad next', function () {
    return badNext().drop(1).next();
  });

  // flatMap
  show('flatMap', function () {
    return [1, 2]
      .values()
      .flatMap(function (x) {
        return [x, x * 10];
      })
      .toArray();
  });
  show('flatMap iterator', function () {
    return [1]
      .values()
      .flatMap(function (x) {
        return [x, x].values();
      })
      .toArray();
  });
  show('flatMap string', function () {
    return [1]
      .values()
      .flatMap(function () {
        return 'ab';
      })
      .toArray();
  });
  show('flatMap String object', function () {
    return [1]
      .values()
      .flatMap(function () {
        return new String('ab');
      })
      .toArray();
  });
  show('flatMap non-callable', function () {
    return [].values().flatMap(null);
  });
  show('flatMap bad next', function () {
    return badNext().flatMap(dbl).next();
  });

  // reduce
  show('reduce', function () {
    return [1, 2, 3].values().reduce(function (a, b) {
      return a + b;
    });
  });
  show('reduce initial', function () {
    return [1, 2, 3].values().reduce(function (a, b, i) {
      return a + b * i;
    }, 100);
  });
  show('reduce empty', function () {
    return [].values().reduce(function (a, b) {
      return a + b;
    });
  });
  show('reduce non-callable', function () {
    return [].values().reduce('x');
  });
  show('reduce bad next', function () {
    return badNext().reduce(dbl, 0);
  });

  // toArray
  show('toArray', function () {
    return new Set([1, 2]).values().toArray();
  });
  show('toArray bad next', function () {
    return badNext().toArray();
  });

  // forEach
  show('forEach', function () {
    var acc = [];
    var r = ['a', 'b'].values().forEach(function (x, i) {
      acc.push(x + i);
    });
    return [r, acc];
  });
  show('forEach non-callable', function () {
    return [].values().forEach(undefined);
  });
  show('forEach bad next', function () {
    return badNext().forEach(dbl);
  });

  // some
  show('some', function () {
    return [
      [1, 2].values().some(gt1),
      [1].values().some(gt1),
    ];
  });
  show('some closes', function () {
    closed = 0;
    var r = counted().some(function (x) {
      return x === 1;
    });
    return [r, closed];
  });
  show('some non-callable', function () {
    return [].values().some(1);
  });
  show('some bad next', function () {
    return badNext().some(gt1);
  });

  // every
  show('every', function () {
    return [
      [2, 3].values().every(gt1),
      [1, 2].values().every(gt1),
    ];
  });
  show('every non-callable', function () {
    return [].values().every(1);
  });
  show('every bad next', function () {
    return badNext().every(gt1);
  });

  // find
  show('find', function () {
    return [
      [1, 2, 3].values().find(gt1),
      [1].values().find(gt1),
    ];
  });
  show('find non-callable', function () {
    return [].values().find(1);
  });
  show('find bad next', function () {
    return badNext().find(gt1);
  });

  // Iterator.from
  show('from array', function () {
    var it = [1, 2].values();
    return [Iterator.from(it) === it, Iterator.from([1, 2]).toArray()];
  });
  show('from string', function () {
    return Iterator.from('a😀b').toArray();
  });
  show('from wrapper', function () {
    var i = 0;
    var w = Iterator.from({
      next: function () {
        ++i;
        return {value: i, done: i > 2};
      },
    });
    return [w instanceof Iterator, w.next(), w.toArray(), w.return()];
  });
  show('from wrapper return', function () {
    closed = 0;
    var src = counted();
    var w = Iterator.from({
      next: function () {
        return src.next();
      },
      return: function () {
        return src.return();
      },
    });
    return [w.return(), closed];
  });
  show('from wrapper bad this', function () {
    return wrapperProto.next.call({});
  });
  show('from number', function () {
    return Iterator.from(5);
  });
  show('from new', function () {
    return new Iterator.from([]);
  });
  show('from bad iterator', function () {
    return Iterator.from({
      [Symbol.iterator]: function () {
        return 1;
      },
    });
  });

  // Iterator.concat
  show('concat', function () {
    return Iterator.concat([1, 2], new Set([3]), [4]).toArray();
  });
  show('concat empty', function () {
    return Iterator.concat().toArray();
  });
  show('concat non-object', function () {
    return Iterator.concat([1], 'ab');
  });
  show('concat non-iterable', function () {
    return Iterator.concat({});
  });
  show('concat bad next', function () {
    return Iterator.concat({
      [Symbol.iterator]: function () {
        return badNext();
      },
    }).next();
  });

  // Math.sumPrecise
  show('sumPrecise', function () {
    return Math.sumPrecise([1e20, 0.1, -1e20]);
  });
  show('sumPrecise empty', function () {
    return Math.sumPrecise([]);
  });
  show('sumPrecise -0', function () {
    return Math.sumPrecise([-0, -0]);
  });
  show('sumPrecise inf', function () {
    return [
      Math.sumPrecise([Infinity, 1]),
      Math.sumPrecise([Infinity, -Infinity]),
    ];
  });
  show('sumPrecise non-iterable', function () {
    return Math.sumPrecise(1);
  });
  show('sumPrecise non-number', function () {
    return Math.sumPrecise([1, '2']);
  });
  show('sumPrecise iterator', function () {
    return Math.sumPrecise([1, 2, 3].values().map(dbl));
  });
}

main();

// CHECK: Iterator
// CHECK-NEXT:   length -c- data number 0
// CHECK-NEXT:   name -c- data string "Iterator"
// CHECK-NEXT:   prototype --- data object
// CHECK-NEXT:   from -cw data function name="from" length=1
// CHECK-NEXT:   concat -cw data function name="concat" length=0
// CHECK-NEXT: Iterator.prototype
// CHECK-NEXT:   constructor -c accessor get:name="get constructor" length=0 set:name="set constructor" length=1
// CHECK-NEXT:   drop -cw data function name="drop" length=1
// CHECK-NEXT:   every -cw data function name="every" length=1
// CHECK-NEXT:   filter -cw data function name="filter" length=1
// CHECK-NEXT:   find -cw data function name="find" length=1
// CHECK-NEXT:   flatMap -cw data function name="flatMap" length=1
// CHECK-NEXT:   forEach -cw data function name="forEach" length=1
// CHECK-NEXT:   map -cw data function name="map" length=1
// CHECK-NEXT:   reduce -cw data function name="reduce" length=1
// CHECK-NEXT:   some -cw data function name="some" length=1
// CHECK-NEXT:   take -cw data function name="take" length=1
// CHECK-NEXT:   toArray -cw data function name="toArray" length=0
// CHECK-NEXT:   Symbol(Symbol.iterator) -cw data function name="[Symbol.iterator]" length=0
// CHECK-NEXT:   Symbol(Symbol.dispose) -cw data function name="[Symbol.dispose]" length=0
// CHECK-NEXT:   Symbol(Symbol.toStringTag) -c accessor get:name="get [Symbol.toStringTag]" length=0 set:name="set [Symbol.toStringTag]" length=1
// CHECK-NEXT: helper prototype
// CHECK-NEXT:   next -cw data function name="next" length=0
// CHECK-NEXT:   return -cw data function name="return" length=0
// CHECK-NEXT:   Symbol(Symbol.toStringTag) -c- data string "Iterator Helper"
// CHECK-NEXT: wrapper prototype
// CHECK-NEXT:   next -cw data function name="next" length=0
// CHECK-NEXT:   return -cw data function name="return" length=0
// CHECK-NEXT: protos true true true true true
// CHECK-NEXT: toStringTag: "[object Iterator]"
// CHECK-NEXT: helper toStringTag: "[object Iterator Helper]"
// CHECK-NEXT: Iterator(): threw TypeError: `Iterator` can not be called or constructed directly
// CHECK-NEXT: new Iterator(): threw TypeError: `Iterator` can not be called or constructed directly
// CHECK-NEXT: subclass: [true,true]
// CHECK-NEXT: map: [2,4,6]
// CHECK-NEXT: map index: {{\[\[}}5,0],[6,1]]
// CHECK-NEXT: map step: [{value:2,done:false},{value:undefined,done:true}]
// CHECK-NEXT: map non-callable: threw TypeError: `mapper` must be a function
// CHECK-NEXT: map non-object this: threw TypeError: `this` value must be an Object
// CHECK-NEXT: map bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: map return: [{value:undefined,done:true},1,{value:undefined,done:true}]
// CHECK-NEXT: filter: [1,3]
// CHECK-NEXT: filter non-callable: threw TypeError: `predicate` must be a function
// CHECK-NEXT: filter bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: take: [1,2]
// CHECK-NEXT: take 0: {{\[\[}}],1]
// CHECK-NEXT: take negative: threw RangeError: `limit` must be a >= 0
// CHECK-NEXT: take NaN: threw RangeError: `limit` must be a non-NaN number
// CHECK-NEXT: take bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: drop: [2,3]
// CHECK-NEXT: drop negative: threw RangeError: `limit` must be a >= 0
// CHECK-NEXT: drop NaN: threw RangeError: `limit` must be a non-NaN number
// CHECK-NEXT: drop bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: flatMap: [1,10,2,20]
// CHECK-NEXT: flatMap iterator: [1,1]
// CHECK-NEXT: flatMap string: threw TypeError: obj must be an Object
// CHECK-NEXT: flatMap String object: ["a","b"]
// CHECK-NEXT: flatMap non-callable: threw TypeError: `mapper` must be a function
// CHECK-NEXT: flatMap bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: reduce: 6
// CHECK-NEXT: reduce initial: 108
// CHECK-NEXT: reduce empty: threw TypeError: Reduce of empty iterator with no initial value
// CHECK-NEXT: reduce non-callable: threw TypeError: `reducer` must be a function
// CHECK-NEXT: reduce bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: toArray: [1,2]
// CHECK-NEXT: toArray bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: forEach: [undefined,["a0","b1"]]
// CHECK-NEXT: forEach non-callable: threw TypeError: `fn` must be a function
// CHECK-NEXT: forEach bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: some: [true,false]
// CHECK-NEXT: some closes: [true,1]
// CHECK-NEXT: some non-callable: threw TypeError: `predicate` must be a function
// CHECK-NEXT: some bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: every: [true,false]
// CHECK-NEXT: every non-callable: threw TypeError: `predicate` must be a function
// CHECK-NEXT: every bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: find: [2,undefined]
// CHECK-NEXT: find non-callable: threw TypeError: `predicate` must be a function
// CHECK-NEXT: find bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: from array: [true,[1,2]]
// CHECK-NEXT: from string: ["a","😀","b"]
// CHECK-NEXT: from wrapper: [true,{value:1,done:false},[2],{value:undefined,done:true}]
// CHECK-NEXT: from wrapper return: [{},1]
// CHECK-NEXT: from wrapper bad this: threw TypeError: `this` value is not an Iterator.from wrapper
// CHECK-NEXT: from number: threw TypeError: obj must be an Object
// CHECK-NEXT: from new: threw TypeError: Function is not a constructor
// CHECK-NEXT: from bad iterator: threw TypeError: iterator must be an Object
// CHECK-NEXT: concat: [1,2,3,4]
// CHECK-NEXT: concat empty: []
// CHECK-NEXT: concat non-object: threw TypeError: `Iterator.concat` requires all arguments to be objects
// CHECK-NEXT: concat non-iterable: threw TypeError: `Iterator.concat` requires all arguments to be iterable
// CHECK-NEXT: concat bad next: threw TypeError: iterator next must return an object
// CHECK-NEXT: sumPrecise: 0.1
// CHECK-NEXT: sumPrecise empty: -0
// CHECK-NEXT: sumPrecise -0: -0
// CHECK-NEXT: sumPrecise inf: [Infinity,NaN]
// CHECK-NEXT: sumPrecise non-iterable: threw TypeError: Math.sumPrecise requires an iterable
// CHECK-NEXT: sumPrecise non-number: threw TypeError: Math.sumPrecise expects numbers
// CHECK-NEXT: sumPrecise iterator: 12
