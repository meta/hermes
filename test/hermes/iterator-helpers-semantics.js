/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// The iterator helpers must perform the observable operations of the spec
// in the order of its steps. Each case below runs a helper over iterators
// whose property reads and calls are logged, and prints the log followed by
// the result ("=> ..."). A case fails if an operation is added, dropped or
// reordered, or if the result changes.

'use strict';

var log = [];
function L(s) {
  log.push(s);
}
function fmt(v) {
  if (v === undefined) return 'undefined';
  if (typeof v === 'function') return 'fn';
  if (typeof v === 'symbol') return String(v);
  if (typeof v === 'string') return JSON.stringify(v);
  if (Array.isArray(v)) return '[' + v.map(fmt).join(',') + ']';
  if (v !== null && typeof v === 'object') {
    var parts = Object.keys(v).map(function (k) {
      return k + ':' + fmt(v[k]);
    });
    return '{' + parts.join(',') + '}';
  }
  return String(v);
}
/// \return a description of the thrown value \p e: the message for an
/// Error that the test threw, so that two of them can be told apart, and
/// only the name for an error that the engine threw.
function thrown(e) {
  if (e && e.constructor === Error) return 'Error(' + e.message + ')';
  return e && e.name ? e.name : fmt(e);
}
/// Run \p f, then print \p label, the log and the result or the error
/// thrown.
function T(label, f) {
  var r;
  try {
    r = fmt(f());
  } catch (e) {
    r = 'threw ' + thrown(e);
  }
  L('=> ' + r);
  print(label + ': ' + log.join(' | '));
  log = [];
}
/// Run \p f and log what it throws; \p prop ("name" or "message") is
/// which property of the error to log.
function caught(prop, f) {
  try {
    f();
  } catch (e) {
    L('caught ' + e[prop]);
  }
}

/// \return a logging iterator named \p name over \p vals that inherits from
/// Iterator.prototype. \p opts.throwAt is the index of a next() call that
/// throws. \p opts.ret selects the "return" property: absent ('none'), a
/// getter that throws ('getthrow'), null ('null'), not callable
/// ('noncallable'), a method that throws ('throw'), a method that returns a
/// non-object ('nonobj'), or by default a method that returns an object.
function it(name, vals, opts) {
  opts = opts || {};
  var i = 0;
  function result(done, v) {
    return {
      get done() {
        L(name + '.done');
        return done;
      },
      get value() {
        L(name + (done ? '.value!' : '.value'));
        return v;
      },
    };
  }
  var target = {
    __proto__: Iterator.prototype,
    get next() {
      L(name + '.get next');
      return function () {
        L(name + '.next');
        if (opts.throwAt === i) {
          i++;
          throw new Error('next' + name);
        }
        return i < vals.length ? result(false, vals[i++]) : result(true);
      };
    },
  };
  if (opts.ret !== 'none') {
    Object.defineProperty(target, 'return', {
      get: function () {
        L(name + '.get return');
        if (opts.ret === 'getthrow') throw new Error('getret' + name);
        if (opts.ret === 'null') return null;
        if (opts.ret === 'noncallable') return 5;
        return function () {
          L(name + '.return');
          if (opts.ret === 'throw') throw new Error('ret' + name);
          return opts.ret === 'nonobj' ? 1 : {};
        };
      },
      configurable: true,
    });
  }
  return target;
}
/// \return an iterable whose Symbol.iterator method logs \p label and
/// returns \p f().
function iterable(label, f) {
  var o = {};
  o[Symbol.iterator] = function () {
    if (label) L(label);
    return f();
  };
  return o;
}
/// \return the results of \p n calls of h.next(): the value, or 'D' if done.
function drain(h, n) {
  var out = [];
  for (var k = 0; k < n; k++) {
    var r = h.next();
    out.push(r.done ? 'D' : r.value);
  }
  return out;
}
var idf = function (x) {
  L('cb ' + x);
  return x;
};
var thr = function (x) {
  L('cb ' + x);
  throw new Error('cb');
};
var pair = function (x) {
  L('cb ' + x);
  return [x, x];
};
/// \return \p r.next() if \p r is a helper object, else \p r.
function firstOf(r) {
  return r && r.next ? r.next() : r;
}

// Argument validation, callback errors and errors of the underlying next().
['map', 'filter', 'flatMap', 'forEach', 'some', 'every', 'find', 'reduce']
  .forEach(function (m) {
    T(m + ' noncallable', function () {
      return it('a', [1])[m](undefined);
    });
    T(m + ' noncallable retthrow', function () {
      return it('a', [1], {ret: 'throw'})[m](1);
    });
    T(m + ' noncallable getretthrow', function () {
      return it('a', [1], {ret: 'getthrow'})[m](1);
    });
    T(m + ' cb throws', function () {
      return firstOf(it('a', [1, 2], {ret: 'throw'})[m](thr, 0));
    });
    T(m + ' next throws', function () {
      return firstOf(it('a', [1, 2], {throwAt: 0})[m](idf, 0));
    });
    T(m + ' primitive this', function () {
      return Iterator.prototype[m].call('s', idf);
    });
    T(m + ' new', function () {
      return new Iterator.prototype[m](idf);
    });
  });

// The helper object: next() and return() in every generator state.
['map', 'filter', 'take', 'drop', 'flatMap'].forEach(function (m) {
  var arg = m === 'take' || m === 'drop' ? 1 : m === 'flatMap' ? pair : idf;
  function helper(vals, opts) {
    return it('a', vals, opts)[m](arg);
  }
  T(m + ' drain', function () {
    return drain(helper([1, 2, 3]), 5);
  });
  T(m + ' return at start', function () {
    var h = helper([1, 2]);
    return [h.return(), h.next(), h.return()];
  });
  T(m + ' return at start retthrow', function () {
    var h = helper([1, 2], {ret: 'throw'});
    caught('message', function () {
      h.return();
    });
    return [h.next(), h.return()];
  });
  T(m + ' return at yield', function () {
    var h = helper([1, 2, 3]);
    h.next();
    return [h.return(), h.next(), h.return()];
  });
  T(m + ' return at yield nonobj', function () {
    var h = helper([1, 2, 3], {ret: 'nonobj'});
    h.next();
    caught('name', function () {
      h.return();
    });
    return h.next();
  });
  T(m + ' return at yield noret', function () {
    var h = helper([1, 2, 3], {ret: 'none'});
    h.next();
    return [h.return(), h.next()];
  });
  T(m + ' return at yield null', function () {
    var h = helper([1, 2, 3], {ret: 'null'});
    h.next();
    return [h.return(), h.next()];
  });
  T(m + ' return at yield noncallable', function () {
    var h = helper([1, 2, 3], {ret: 'noncallable'});
    h.next();
    caught('name', function () {
      h.return();
    });
    return h.next();
  });
  T(m + ' after done', function () {
    var h = helper([]);
    return [h.next(), h.next(), h.return()];
  });
  T(m + ' after throw', function () {
    var h = helper([1], {throwAt: 0});
    caught('message', function () {
      h.next();
    });
    return [h.next(), h.return()];
  });
  T(m + ' bad this next', function () {
    return helper([1]).next.call({});
  });
  T(m + ' bad this return', function () {
    return helper([1]).return.call(1);
  });
  T(m + ' next not callable', function () {
    return {__proto__: Iterator.prototype, next: 5}[m](arg).next();
  });
  T(m + ' proto', function () {
    var h = helper([1]);
    return [
      Object.getPrototypeOf(Object.getPrototypeOf(h)) === Iterator.prototype,
      Object.prototype.toString.call(h),
      Reflect.ownKeys(h).length,
      h.constructor === Iterator,
    ];
  });
});

T('map reentrant', function () {
  var h = it('a', [1, 2]).map(function (x) {
    caught('name', function () {
      h.next();
    });
    caught('name', function () {
      h.return();
    });
    return x;
  });
  return [h.next(), h.next()];
});
/// \return an iterator whose return() calls next() and return() of the
/// helper that \p get() returns, logging what each gives or throws.
function reentering(name, get) {
  return {
    __proto__: Iterator.prototype,
    next: function () {
      return {done: false, value: 1};
    },
    return: function () {
      L(name + '.return');
      try {
        L('next ' + fmt(get().next()));
      } catch (e) {
        L('next threw ' + e.name);
      }
      try {
        L('return ' + fmt(get().return()));
      } catch (e) {
        L('return threw ' + e.name);
      }
      return {};
    },
  };
}
// While return() closes the underlying iterator, the helper is completed
// if it had not started and executing if it was suspended at a yield.
T('map return at start reenters', function () {
  var h = reentering('a', function () {
    return h;
  }).map(idf);
  return h.return();
});
T('map return at yield reenters', function () {
  var h = reentering('a', function () {
    return h;
  }).map(idf);
  h.next();
  return [h.return(), h.next()];
});
T('flatMap return at yield reenters', function () {
  var get = function () {
    return h;
  };
  var h = reentering('o', get).flatMap(function (x) {
    return reentering('i', get);
  });
  h.next();
  return [h.return(), h.next()];
});
T('map counter', function () {
  return it('a', ['x', 'y'])
    .map(function (v, i) {
      return v + i + arguments.length + (this === undefined);
    })
    .toArray();
});
T('filter counter', function () {
  return it('a', [5, 6, 7])
    .filter(function (v, i) {
      L('i' + i);
      return i !== 1;
    })
    .toArray();
});

// The limit of take and drop.
var limits = [
  ['0', 0],
  ['-0', -0],
  ['0.9', 0.9],
  ['-0.9', -0.9],
  ['1.5', 1.5],
  ['"2"', '2'],
  ['null', null],
  ['undefined', undefined],
  ['NaN', NaN],
  ['-1', -1],
  ['Infinity', Infinity],
  ['-Infinity', -Infinity],
  ['2**53', 2 ** 53],
  ['2**53-1', 2 ** 53 - 1],
  ['true', true],
  ['[]', []],
  ['""', ''],
  ['"x"', 'x'],
  ['symbol', Symbol('s')],
  ['bigint', 1n],
  [
    'valueOf',
    {
      valueOf: function () {
        L('valueOf');
        return 1;
      },
    },
  ],
  [
    'valueOf throws',
    {
      valueOf: function () {
        throw new Error('vo');
      },
    },
  ],
];
limits.forEach(function (entry) {
  ['take', 'drop'].forEach(function (m) {
    T(m + ' limit ' + entry[0], function () {
      return drain(it('a', [1, 2, 3])[m](entry[1]), 4);
    });
  });
});
T('take 0 return', function () {
  var h = it('a', [1]).take(0);
  return [h.next(), h.next()];
});
T('take 1 exhaust', function () {
  var h = it('a', [1, 2]).take(1);
  return [h.next(), h.next(), h.next()];
});
T('take 0 retthrow', function () {
  var h = it('a', [1], {ret: 'throw'}).take(0);
  caught('message', function () {
    h.next();
  });
  return h.next();
});
T('drop inf', function () {
  return drain(it('a', [1, 2]).drop(Infinity), 2);
});
T('drop more', function () {
  return drain(it('a', [1, 2]).drop(5), 2);
});
T('drop then return', function () {
  var h = it('a', [1, 2, 3]).drop(1);
  h.next();
  return h.return();
});

// flatMap: the inner iterator.
function inners(opts) {
  return function (x) {
    return it('i' + x, [x, x * 10], opts);
  };
}
T('flatMap inner', function () {
  return drain(it('o', [1, 2]).flatMap(inners()), 6);
});
T('flatMap return mid', function () {
  var h = it('o', [1, 2]).flatMap(inners());
  h.next();
  return [h.return(), h.next()];
});
T('flatMap return mid inner retthrow', function () {
  var h = it('o', [1, 2]).flatMap(inners({ret: 'throw'}));
  h.next();
  caught('message', function () {
    h.return();
  });
  return h.next();
});
T('flatMap return mid outer retthrow', function () {
  var h = it('o', [1, 2], {ret: 'throw'}).flatMap(inners());
  h.next();
  caught('message', function () {
    h.return();
  });
  return h.next();
});
T('flatMap return mid both retthrow', function () {
  var h = it('o', [1, 2], {ret: 'throw'}).flatMap(inners({ret: 'throw'}));
  h.next();
  caught('message', function () {
    h.return();
  });
  return h.next();
});
T('flatMap inner next throws', function () {
  var h = it('o', [1, 2]).flatMap(function (x) {
    return it('i' + x, [x], {throwAt: 0});
  });
  caught('message', function () {
    h.next();
  });
  return h.next();
});
T('flatMap mapper returns prim', function () {
  var h = it('o', [1, 2]).flatMap(function (x) {
    return 5;
  });
  caught('name', function () {
    h.next();
  });
  return h.next();
});
T('flatMap mapper returns string', function () {
  var h = it('o', [1]).flatMap(function (x) {
    return 'ab';
  });
  caught('name', function () {
    h.next();
  });
  return h.next();
});
T('flatMap mapper returns noniterable obj', function () {
  var h = it('o', [1]).flatMap(function (x) {
    return {
      next: function () {
        L('rawnext');
        return {done: true};
      },
    };
  });
  return h.next();
});
T('flatMap iterator method null', function () {
  var o = it('i', [7]);
  o[Symbol.iterator] = null;
  var h = it('o', [1]).flatMap(function (x) {
    return o;
  });
  return drain(h, 2);
});
T('flatMap iterator method returns prim', function () {
  var h = it('o', [1]).flatMap(function (x) {
    return iterable('iter', function () {
      return 1;
    });
  });
  caught('name', function () {
    h.next();
  });
  return h.next();
});
T('flatMap iterator getter order', function () {
  var h = it('o', [1]).flatMap(function (x) {
    var r = {};
    Object.defineProperty(r, Symbol.iterator, {
      get: function () {
        L('get @@iterator');
        return function () {
          L('call @@iterator ' + (this === r));
          return it('i', [9]);
        };
      },
    });
    return r;
  });
  return drain(h, 2);
});
T('flatMap empty inners', function () {
  var h = it('o', [1, 2, 3]).flatMap(function (x) {
    return [];
  });
  return drain(h, 2);
});
T('flatMap counter', function () {
  return it('o', ['a', 'b'])
    .flatMap(function (v, i) {
      return [v + i];
    })
    .toArray();
});

// The consuming methods.
T('reduce no init', function () {
  return it('a', [1, 2, 3]).reduce(function (a, v, i) {
    L('r' + a + v + i);
    return a + v;
  });
});
T('reduce init undefined', function () {
  return it('a', [1, 2]).reduce(function (a, v, i) {
    L('r' + a + v + i);
    return v;
  }, undefined);
});
T('reduce empty', function () {
  return it('a', []).reduce(function () {});
});
T('reduce empty init', function () {
  return it('a', []).reduce(function () {}, 7);
});
T('toArray', function () {
  return it('a', [1, 2]).toArray();
});
T('toArray primitive this', function () {
  return Iterator.prototype.toArray.call(1);
});
T('forEach', function () {
  return it('a', [1, 2]).forEach(function (v, i) {
    L('f' + v + i + (this === undefined));
    return 9;
  });
});
function is2(v) {
  return v === 2;
}
T('some hit', function () {
  return it('a', [1, 2, 3]).some(is2);
});
T('some hit retthrow', function () {
  return it('a', [1, 2, 3], {ret: 'throw'}).some(is2);
});
T('some hit nonobj', function () {
  return it('a', [1, 2, 3], {ret: 'nonobj'}).some(is2);
});
T('some miss', function () {
  return it('a', [1]).some(function (v) {
    return 0;
  });
});
T('every miss', function () {
  return it('a', [1, 2, 3]).every(function (v) {
    return v < 2;
  });
});
T('every all', function () {
  return it('a', [1]).every(function (v) {
    return 'x';
  });
});
T('find hit', function () {
  return it('a', [1, 2, 3]).find(function (v, i) {
    return i === 1;
  });
});
T('find miss', function () {
  return it('a', [1]).find(function (v) {
    return '';
  });
});

// Iterator.from.
T('from iterator instance', function () {
  var a = it('a', [1]);
  return Iterator.from(a) === a;
});
T('from plain', function () {
  var o = {
    next: function () {
      L('n');
      return {done: false, value: 1};
    },
    return: function () {
      L('r');
      return {x: 1};
    },
  };
  var w = Iterator.from(o);
  var proto = Object.getPrototypeOf(w);
  return [
    w === o,
    w.next(),
    w.return(),
    Object.getPrototypeOf(proto) === Iterator.prototype,
    Reflect.ownKeys(proto).map(String),
  ];
});
T('from plain noret', function () {
  var w = Iterator.from({
    next: function () {
      return {};
    },
  });
  return [w.return(), w.next()];
});
T('from getter order', function () {
  var o = {};
  Object.defineProperty(o, Symbol.iterator, {
    get: function () {
      L('get @@iterator');
      return undefined;
    },
  });
  Object.defineProperty(o, 'next', {
    get: function () {
      L('get next');
      return function () {
        L('next ' + (this === o));
        return {done: true};
      };
    },
  });
  var w = Iterator.from(o);
  L('made');
  return [w.next(), w.next()];
});
T('from proxy', function () {
  var target = {
    next: function () {
      return {done: true};
    },
  };
  var p = new Proxy(target, {
    get: function (t, k, r) {
      L('get ' + String(k));
      return Reflect.get(t, k, r);
    },
    getPrototypeOf: function (t) {
      L('gpo');
      return Reflect.getPrototypeOf(t);
    },
  });
  return Iterator.from(p) === p;
});
T('from string', function () {
  return Iterator.from('ab').toArray();
});
T('from String obj', function () {
  return Iterator.from(new String('ab')).toArray();
});
[1, null, undefined, true, Symbol('s'), 1n].forEach(function (v) {
  T('from ' + typeof v, function () {
    return Iterator.from(v);
  });
});
T('from iter returns prim', function () {
  return Iterator.from(
    iterable('', function () {
      return 3;
    }),
  );
});
T('from iter noncallable', function () {
  var o = {};
  o[Symbol.iterator] = 3;
  return Iterator.from(o);
});
T('from wrapper bad this', function () {
  var w = Iterator.from({next: function () {}});
  caught('name', function () {
    w.next.call({});
  });
  caught('name', function () {
    w.return.call({});
  });
  return 1;
});
T('from wrapper return order', function () {
  var o = {next: function () {}};
  Object.defineProperty(o, 'return', {
    get: function () {
      L('get return');
      return function () {
        L('return ' + (this === o) + arguments.length);
        return 5;
      };
    },
  });
  return Iterator.from(o).return();
});
T('from length', function () {
  return [
    Iterator.from.length,
    Iterator.concat.length,
    Iterator.length,
    Iterator.name,
  ];
});

// Iterator.concat.
/// \return an object whose Symbol.iterator getter logs 'get ' + \p name and
/// whose method logs 'open ' + \p name.
function logged(name, f) {
  var o = {};
  Object.defineProperty(o, Symbol.iterator, {
    get: function () {
      L('get ' + name);
      return function () {
        L('open ' + name);
        return f();
      };
    },
  });
  return o;
}
T('concat basic', function () {
  return Iterator.concat([1, 2], it('a', [3]), new Set([4])).toArray();
});
T('concat validation order', function () {
  var a = logged('a', function () {
    return it('ia', [1]);
  });
  var b = logged('b', function () {
    return it('ib', [2]);
  });
  var h = Iterator.concat(a, b);
  L('made');
  return drain(h, 3);
});
T('concat non-object', function () {
  return Iterator.concat(
    logged('a', function () {}),
    1,
  );
});
T('concat string', function () {
  return Iterator.concat('ab');
});
T('concat no iterator', function () {
  return Iterator.concat({});
});
T('concat null iterator', function () {
  var a = {};
  a[Symbol.iterator] = null;
  return Iterator.concat(a);
});
T('concat noncallable iterator', function () {
  var a = {};
  a[Symbol.iterator] = 5;
  return Iterator.concat(a);
});
T('concat open returns prim', function () {
  var h = Iterator.concat(
    iterable('', function () {
      return 1;
    }),
  );
  caught('name', function () {
    h.next();
  });
  return h.next();
});
T('concat return at start', function () {
  var h = Iterator.concat(
    iterable('open', function () {
      return it('ia', [1]);
    }),
  );
  return [h.return(), h.next()];
});
T('concat return mid', function () {
  var a = iterable('', function () {
    return it('ia', [1, 2]);
  });
  var b = iterable('open b', function () {
    return it('ib', [3]);
  });
  var h = Iterator.concat(a, b);
  h.next();
  return [h.return(), h.next()];
});
T('concat return mid retthrow', function () {
  var h = Iterator.concat(
    iterable('', function () {
      return it('ia', [1, 2], {ret: 'throw'});
    }),
  );
  h.next();
  caught('message', function () {
    h.return();
  });
  return h.next();
});
T('concat inner throws', function () {
  var a = iterable('', function () {
    return it('ia', [1], {throwAt: 0});
  });
  var h = Iterator.concat(a, [9]);
  caught('message', function () {
    h.next();
  });
  return h.next();
});
T('concat arg mutation', function () {
  var arr = [1, 2];
  var h = Iterator.concat(arr);
  arr.push(3);
  return h.toArray();
});
T('concat new', function () {
  return new Iterator.concat([]);
});
T('concat proto', function () {
  var h = Iterator.concat();
  return [
    Object.prototype.toString.call(h),
    h.next(),
    Object.getPrototypeOf(h) === Object.getPrototypeOf([].values().map(idf)),
  ];
});

// The Iterator constructor.
T('ctor call', function () {
  return Iterator();
});
T('ctor new', function () {
  return new Iterator();
});
T('ctor subclass', function () {
  class S extends Iterator {}
  var s = new S();
  return [
    Object.getPrototypeOf(s) === S.prototype,
    s instanceof Iterator,
    Reflect.ownKeys(s).length,
  ];
});
T('ctor reflect', function () {
  function NT() {}
  var o = Reflect.construct(Iterator, [], NT);
  return Object.getPrototypeOf(o) === NT.prototype;
});
T('ctor reflect non-object prototype', function () {
  function NT() {}
  return [null, 1, undefined].map(function (proto) {
    NT.prototype = proto;
    var o = Reflect.construct(Iterator, [], NT);
    return Object.getPrototypeOf(o) === Iterator.prototype;
  });
});
T('ctor reflect bound', function () {
  var o = Reflect.construct(Iterator, [], function () {}.bind(null));
  return Object.getPrototypeOf(o) === Iterator.prototype;
});
T('ctor reflect Object', function () {
  var o = Reflect.construct(Iterator, [], Object);
  return Object.getPrototypeOf(o) === Object.prototype;
});
T('ctor reflect self', function () {
  return Reflect.construct(Iterator, [], Iterator);
});
T('ctor props', function () {
  var d = Object.getOwnPropertyDescriptor(Iterator, 'prototype');
  var g = Object.getOwnPropertyDescriptor(globalThis, 'Iterator');
  var arrayIterProto = Object.getPrototypeOf([].values());
  return [
    [d.writable, d.enumerable, d.configurable],
    [g.writable, g.enumerable, g.configurable],
    Iterator.prototype === Object.getPrototypeOf(arrayIterProto),
    Reflect.ownKeys(Iterator).map(String),
    Reflect.ownKeys(Iterator.prototype).map(String),
  ];
});

// The accessors of Iterator.prototype.
['constructor', Symbol.toStringTag].forEach(function (k) {
  var n = String(k);
  var d = Object.getOwnPropertyDescriptor(Iterator.prototype, k);
  function child() {
    return {__proto__: Iterator.prototype};
  }
  T('acc get ' + n, function () {
    var v = d.get.call(undefined);
    return [v === Iterator || v, d.enumerable, d.configurable];
  });
  T('acc set proto ' + n, function () {
    Iterator.prototype[k] = 1;
    return 'no throw';
  });
  T('acc set prim ' + n, function () {
    return d.set.call(1, 2);
  });
  T('acc set new own ' + n, function () {
    var o = child();
    var r = d.set.call(o, 5);
    var od = Object.getOwnPropertyDescriptor(o, k);
    return [r, od.value, od.writable, od.enumerable, od.configurable];
  });
  T('acc set assign ' + n, function () {
    var o = child();
    o[k] = 6;
    return [Reflect.ownKeys(o).map(String), o[k]];
  });
  T('acc set existing ' + n, function () {
    var o = child();
    Object.defineProperty(o, k, {
      value: 1,
      writable: true,
      enumerable: false,
      configurable: false,
    });
    d.set.call(o, 8);
    var od = Object.getOwnPropertyDescriptor(o, k);
    return [od.value, od.enumerable];
  });
  T('acc set existing ro ' + n, function () {
    var o = child();
    Object.defineProperty(o, k, {value: 1, writable: false});
    return d.set.call(o, 8);
  });
  T('acc set nonext ' + n, function () {
    return d.set.call(Object.preventExtensions(child()), 8);
  });
  T('acc set proxy ' + n, function () {
    var p = new Proxy(
      {},
      {
        getOwnPropertyDescriptor: function (t, kk) {
          L('gopd ' + String(kk));
          return Reflect.getOwnPropertyDescriptor(t, kk);
        },
        defineProperty: function (t, kk, dd) {
          L('define ' + String(kk) + ' ' + fmt(dd));
          return Reflect.defineProperty(t, kk, dd);
        },
        set: function (t, kk, v, r) {
          L('set ' + String(kk));
          return Reflect.set(t, kk, v, r);
        },
      },
    );
    d.set.call(p, 3);
    d.set.call(p, 4);
    return 1;
  });
});

// CHECK: map noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: map noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: map noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: map cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: map next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: map primitive this: => threw TypeError
// CHECK-NEXT: map new: => threw TypeError
// CHECK-NEXT: filter noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: filter noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: filter noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: filter cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: filter next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: filter primitive this: => threw TypeError
// CHECK-NEXT: filter new: => threw TypeError
// CHECK-NEXT: flatMap noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: flatMap noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: flatMap noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: flatMap cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: flatMap next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: flatMap primitive this: => threw TypeError
// CHECK-NEXT: flatMap new: => threw TypeError
// CHECK-NEXT: forEach noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: forEach noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: forEach noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: forEach cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: forEach next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: forEach primitive this: => threw TypeError
// CHECK-NEXT: forEach new: => threw TypeError
// CHECK-NEXT: some noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: some noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: some noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: some cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: some next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: some primitive this: => threw TypeError
// CHECK-NEXT: some new: => threw TypeError
// CHECK-NEXT: every noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: every noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: every noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: every cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: every next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: every primitive this: => threw TypeError
// CHECK-NEXT: every new: => threw TypeError
// CHECK-NEXT: find noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: find noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: find noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: find cb throws: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: find next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: find primitive this: => threw TypeError
// CHECK-NEXT: find new: => threw TypeError
// CHECK-NEXT: reduce noncallable: a.get return | a.return | => threw TypeError
// CHECK-NEXT: reduce noncallable retthrow: a.get return | a.return | => threw TypeError
// CHECK-NEXT: reduce noncallable getretthrow: a.get return | => threw TypeError
// CHECK-NEXT: reduce cb throws: a.get next | a.next | a.done | a.value | cb 0 | a.get return | a.return | => threw Error(cb)
// CHECK-NEXT: reduce next throws: a.get next | a.next | => threw Error(nexta)
// CHECK-NEXT: reduce primitive this: => threw TypeError
// CHECK-NEXT: reduce new: => threw TypeError
// CHECK-NEXT: map drain: a.get next | a.next | a.done | a.value | cb 1 | a.next | a.done | a.value | cb 2 | a.next | a.done | a.value | cb 3 | a.next | a.done | => [1,2,3,"D","D"]
// CHECK-NEXT: map return at start: a.get next | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map return at start retthrow: a.get next | a.get return | a.return | caught reta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map return at yield: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map return at yield nonobj: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: map return at yield noret: a.get next | a.next | a.done | a.value | cb 1 | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map return at yield null: a.get next | a.next | a.done | a.value | cb 1 | a.get return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map return at yield noncallable: a.get next | a.next | a.done | a.value | cb 1 | a.get return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: map after done: a.get next | a.next | a.done | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map after throw: a.get next | a.next | caught nexta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map bad this next: a.get next | => threw TypeError
// CHECK-NEXT: map bad this return: a.get next | => threw TypeError
// CHECK-NEXT: map next not callable: => threw TypeError
// CHECK-NEXT: map proto: a.get next | => [true,"[object Iterator Helper]",0,true]
// CHECK-NEXT: filter drain: a.get next | a.next | a.done | a.value | cb 1 | a.next | a.done | a.value | cb 2 | a.next | a.done | a.value | cb 3 | a.next | a.done | => [1,2,3,"D","D"]
// CHECK-NEXT: filter return at start: a.get next | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter return at start retthrow: a.get next | a.get return | a.return | caught reta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter return at yield: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter return at yield nonobj: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: filter return at yield noret: a.get next | a.next | a.done | a.value | cb 1 | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter return at yield null: a.get next | a.next | a.done | a.value | cb 1 | a.get return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter return at yield noncallable: a.get next | a.next | a.done | a.value | cb 1 | a.get return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: filter after done: a.get next | a.next | a.done | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter after throw: a.get next | a.next | caught nexta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: filter bad this next: a.get next | => threw TypeError
// CHECK-NEXT: filter bad this return: a.get next | => threw TypeError
// CHECK-NEXT: filter next not callable: => threw TypeError
// CHECK-NEXT: filter proto: a.get next | => [true,"[object Iterator Helper]",0,true]
// CHECK-NEXT: take drain: a.get next | a.next | a.done | a.value | a.get return | a.return | => [1,"D","D","D","D"]
// CHECK-NEXT: take return at start: a.get next | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take return at start retthrow: a.get next | a.get return | a.return | caught reta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take return at yield: a.get next | a.next | a.done | a.value | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take return at yield nonobj: a.get next | a.next | a.done | a.value | a.get return | a.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: take return at yield noret: a.get next | a.next | a.done | a.value | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take return at yield null: a.get next | a.next | a.done | a.value | a.get return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take return at yield noncallable: a.get next | a.next | a.done | a.value | a.get return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: take after done: a.get next | a.next | a.done | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take after throw: a.get next | a.next | caught nexta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take bad this next: a.get next | => threw TypeError
// CHECK-NEXT: take bad this return: a.get next | => threw TypeError
// CHECK-NEXT: take next not callable: => threw TypeError
// CHECK-NEXT: take proto: a.get next | => [true,"[object Iterator Helper]",0,true]
// CHECK-NEXT: drop drain: a.get next | a.next | a.done | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [2,3,"D","D","D"]
// CHECK-NEXT: drop return at start: a.get next | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop return at start retthrow: a.get next | a.get return | a.return | caught reta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop return at yield: a.get next | a.next | a.done | a.next | a.done | a.value | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop return at yield nonobj: a.get next | a.next | a.done | a.next | a.done | a.value | a.get return | a.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: drop return at yield noret: a.get next | a.next | a.done | a.next | a.done | a.value | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop return at yield null: a.get next | a.next | a.done | a.next | a.done | a.value | a.get return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop return at yield noncallable: a.get next | a.next | a.done | a.next | a.done | a.value | a.get return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: drop after done: a.get next | a.next | a.done | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop after throw: a.get next | a.next | caught nexta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: drop bad this next: a.get next | => threw TypeError
// CHECK-NEXT: drop bad this return: a.get next | => threw TypeError
// CHECK-NEXT: drop next not callable: => threw TypeError
// CHECK-NEXT: drop proto: a.get next | => [true,"[object Iterator Helper]",0,true]
// CHECK-NEXT: flatMap drain: a.get next | a.next | a.done | a.value | cb 1 | a.next | a.done | a.value | cb 2 | a.next | a.done | a.value | cb 3 | => [1,1,2,2,3]
// CHECK-NEXT: flatMap return at start: a.get next | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return at start retthrow: a.get next | a.get return | a.return | caught reta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return at yield: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return at yield nonobj: a.get next | a.next | a.done | a.value | cb 1 | a.get return | a.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: flatMap return at yield noret: a.get next | a.next | a.done | a.value | cb 1 | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return at yield null: a.get next | a.next | a.done | a.value | cb 1 | a.get return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return at yield noncallable: a.get next | a.next | a.done | a.value | cb 1 | a.get return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: flatMap after done: a.get next | a.next | a.done | => [{value:undefined,done:true},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap after throw: a.get next | a.next | caught nexta | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap bad this next: a.get next | => threw TypeError
// CHECK-NEXT: flatMap bad this return: a.get next | => threw TypeError
// CHECK-NEXT: flatMap next not callable: => threw TypeError
// CHECK-NEXT: flatMap proto: a.get next | => [true,"[object Iterator Helper]",0,true]
// CHECK-NEXT: map reentrant: a.get next | a.next | a.done | a.value | caught TypeError | caught TypeError | a.next | a.done | a.value | caught TypeError | caught TypeError | => [{value:1,done:false},{value:2,done:false}]
// CHECK-NEXT: map return at start reenters: a.return | next {value:undefined,done:true} | return {value:undefined,done:true} | => {value:undefined,done:true}
// CHECK-NEXT: map return at yield reenters: cb 1 | a.return | next threw TypeError | return threw TypeError | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return at yield reenters: i.return | next threw TypeError | return threw TypeError | o.return | next threw TypeError | return threw TypeError | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: map counter: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => ["x02true","y12true"]
// CHECK-NEXT: filter counter: a.get next | a.next | a.done | a.value | i0 | a.next | a.done | a.value | i1 | a.next | a.done | a.value | i2 | a.next | a.done | => [5,7]
// CHECK-NEXT: take limit 0: a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit 0: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit -0: a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit -0: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit 0.9: a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit 0.9: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit -0.9: a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit -0.9: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit 1.5: a.get next | a.next | a.done | a.value | a.get return | a.return | => [1,"D","D","D"]
// CHECK-NEXT: drop limit 1.5: a.get next | a.next | a.done | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [2,3,"D","D"]
// CHECK-NEXT: take limit "2": a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.get return | a.return | => [1,2,"D","D"]
// CHECK-NEXT: drop limit "2": a.get next | a.next | a.done | a.next | a.done | a.next | a.done | a.value | a.next | a.done | => [3,"D","D","D"]
// CHECK-NEXT: take limit null: a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit null: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit undefined: a.get return | a.return | => threw RangeError
// CHECK-NEXT: drop limit undefined: a.get return | a.return | => threw RangeError
// CHECK-NEXT: take limit NaN: a.get return | a.return | => threw RangeError
// CHECK-NEXT: drop limit NaN: a.get return | a.return | => threw RangeError
// CHECK-NEXT: take limit -1: a.get return | a.return | => threw RangeError
// CHECK-NEXT: drop limit -1: a.get return | a.return | => threw RangeError
// CHECK-NEXT: take limit Infinity: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: drop limit Infinity: a.get next | a.next | a.done | a.next | a.done | a.next | a.done | a.next | a.done | => ["D","D","D","D"]
// CHECK-NEXT: take limit -Infinity: a.get return | a.return | => threw RangeError
// CHECK-NEXT: drop limit -Infinity: a.get return | a.return | => threw RangeError
// CHECK-NEXT: take limit 2**53: a.get return | a.return | => threw RangeError
// CHECK-NEXT: drop limit 2**53: a.get return | a.return | => threw RangeError
// CHECK-NEXT: take limit 2**53-1: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: drop limit 2**53-1: a.get next | a.next | a.done | a.next | a.done | a.next | a.done | a.next | a.done | => ["D","D","D","D"]
// CHECK-NEXT: take limit true: a.get next | a.next | a.done | a.value | a.get return | a.return | => [1,"D","D","D"]
// CHECK-NEXT: drop limit true: a.get next | a.next | a.done | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [2,3,"D","D"]
// CHECK-NEXT: take limit []: a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit []: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit "": a.get next | a.get return | a.return | => ["D","D","D","D"]
// CHECK-NEXT: drop limit "": a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2,3,"D"]
// CHECK-NEXT: take limit "x": a.get return | a.return | => threw RangeError
// CHECK-NEXT: drop limit "x": a.get return | a.return | => threw RangeError
// CHECK-NEXT: take limit symbol: a.get return | a.return | => threw TypeError
// CHECK-NEXT: drop limit symbol: a.get return | a.return | => threw TypeError
// CHECK-NEXT: take limit bigint: a.get return | a.return | => threw TypeError
// CHECK-NEXT: drop limit bigint: a.get return | a.return | => threw TypeError
// CHECK-NEXT: take limit valueOf: valueOf | a.get next | a.next | a.done | a.value | a.get return | a.return | => [1,"D","D","D"]
// CHECK-NEXT: drop limit valueOf: valueOf | a.get next | a.next | a.done | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [2,3,"D","D"]
// CHECK-NEXT: take limit valueOf throws: a.get return | a.return | => threw Error(vo)
// CHECK-NEXT: drop limit valueOf throws: a.get return | a.return | => threw Error(vo)
// CHECK-NEXT: take 0 return: a.get next | a.get return | a.return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take 1 exhaust: a.get next | a.next | a.done | a.value | a.get return | a.return | => [{value:1,done:false},{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: take 0 retthrow: a.get next | a.get return | a.return | caught reta | => {value:undefined,done:true}
// CHECK-NEXT: drop inf: a.get next | a.next | a.done | a.next | a.done | a.next | a.done | => ["D","D"]
// CHECK-NEXT: drop more: a.get next | a.next | a.done | a.next | a.done | a.next | a.done | => ["D","D"]
// CHECK-NEXT: drop then return: a.get next | a.next | a.done | a.next | a.done | a.value | a.get return | a.return | => {value:undefined,done:true}
// CHECK-NEXT: flatMap inner: o.get next | o.next | o.done | o.value | i1.get next | i1.next | i1.done | i1.value | i1.next | i1.done | i1.value | i1.next | i1.done | o.next | o.done | o.value | i2.get next | i2.next | i2.done | i2.value | i2.next | i2.done | i2.value | i2.next | i2.done | o.next | o.done | => [1,10,2,20,"D","D"]
// CHECK-NEXT: flatMap return mid: o.get next | o.next | o.done | o.value | i1.get next | i1.next | i1.done | i1.value | i1.get return | i1.return | o.get return | o.return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: flatMap return mid inner retthrow: o.get next | o.next | o.done | o.value | i1.get next | i1.next | i1.done | i1.value | i1.get return | i1.return | o.get return | o.return | caught reti1 | => {value:undefined,done:true}
// CHECK-NEXT: flatMap return mid outer retthrow: o.get next | o.next | o.done | o.value | i1.get next | i1.next | i1.done | i1.value | i1.get return | i1.return | o.get return | o.return | caught reto | => {value:undefined,done:true}
// CHECK-NEXT: flatMap return mid both retthrow: o.get next | o.next | o.done | o.value | i1.get next | i1.next | i1.done | i1.value | i1.get return | i1.return | o.get return | o.return | caught reti1 | => {value:undefined,done:true}
// CHECK-NEXT: flatMap inner next throws: o.get next | o.next | o.done | o.value | i1.get next | i1.next | o.get return | o.return | caught nexti1 | => {value:undefined,done:true}
// CHECK-NEXT: flatMap mapper returns prim: o.get next | o.next | o.done | o.value | o.get return | o.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: flatMap mapper returns string: o.get next | o.next | o.done | o.value | o.get return | o.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: flatMap mapper returns noniterable obj: o.get next | o.next | o.done | o.value | rawnext | o.next | o.done | => {value:undefined,done:true}
// CHECK-NEXT: flatMap iterator method null: o.get next | o.next | o.done | o.value | i.get next | i.next | i.done | i.value | i.next | i.done | o.next | o.done | => [7,"D"]
// CHECK-NEXT: flatMap iterator method returns prim: o.get next | o.next | o.done | o.value | iter | o.get return | o.return | caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: flatMap iterator getter order: o.get next | o.next | o.done | o.value | get @@iterator | call @@iterator true | i.get next | i.next | i.done | i.value | i.next | i.done | o.next | o.done | => [9,"D"]
// CHECK-NEXT: flatMap empty inners: o.get next | o.next | o.done | o.value | o.next | o.done | o.value | o.next | o.done | o.value | o.next | o.done | => ["D","D"]
// CHECK-NEXT: flatMap counter: o.get next | o.next | o.done | o.value | o.next | o.done | o.value | o.next | o.done | => ["a0","b1"]
// CHECK-NEXT: reduce no init: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | r121 | a.next | a.done | a.value | r332 | a.next | a.done | => 6
// CHECK-NEXT: reduce init undefined: a.get next | a.next | a.done | a.value | rundefined10 | a.next | a.done | a.value | r121 | a.next | a.done | => 2
// CHECK-NEXT: reduce empty: a.get next | a.next | a.done | => threw TypeError
// CHECK-NEXT: reduce empty init: a.get next | a.next | a.done | => 7
// CHECK-NEXT: toArray: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.next | a.done | => [1,2]
// CHECK-NEXT: toArray primitive this: => threw TypeError
// CHECK-NEXT: forEach: a.get next | a.next | a.done | a.value | f10true | a.next | a.done | a.value | f21true | a.next | a.done | => undefined
// CHECK-NEXT: some hit: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.get return | a.return | => true
// CHECK-NEXT: some hit retthrow: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.get return | a.return | => threw Error(reta)
// CHECK-NEXT: some hit nonobj: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.get return | a.return | => threw TypeError
// CHECK-NEXT: some miss: a.get next | a.next | a.done | a.value | a.next | a.done | => false
// CHECK-NEXT: every miss: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.get return | a.return | => false
// CHECK-NEXT: every all: a.get next | a.next | a.done | a.value | a.next | a.done | => true
// CHECK-NEXT: find hit: a.get next | a.next | a.done | a.value | a.next | a.done | a.value | a.get return | a.return | => 2
// CHECK-NEXT: find miss: a.get next | a.next | a.done | a.value | a.next | a.done | => undefined
// CHECK-NEXT: from iterator instance: a.get next | => true
// CHECK-NEXT: from plain: n | r | => [false,{done:false,value:1},{x:1},true,["next","return"]]
// CHECK-NEXT: from plain noret: => [{value:undefined,done:true},{}]
// CHECK-NEXT: from getter order: get @@iterator | get next | made | next true | next true | => [{done:true},{done:true}]
// CHECK-NEXT: from proxy: get Symbol(Symbol.iterator) | get next | gpo | => false
// CHECK-NEXT: from string: => ["a","b"]
// CHECK-NEXT: from String obj: => ["a","b"]
// CHECK-NEXT: from number: => threw TypeError
// CHECK-NEXT: from object: => threw TypeError
// CHECK-NEXT: from undefined: => threw TypeError
// CHECK-NEXT: from boolean: => threw TypeError
// CHECK-NEXT: from symbol: => threw TypeError
// CHECK-NEXT: from bigint: => threw TypeError
// CHECK-NEXT: from iter returns prim: => threw TypeError
// CHECK-NEXT: from iter noncallable: => threw TypeError
// CHECK-NEXT: from wrapper bad this: caught TypeError | caught TypeError | => 1
// CHECK-NEXT: from wrapper return order: get return | return true0 | => 5
// CHECK-NEXT: from length: => [1,0,0,"Iterator"]
// CHECK-NEXT: concat basic: a.get next | a.next | a.done | a.value | a.next | a.done | => [1,2,3,4]
// CHECK-NEXT: concat validation order: get a | get b | made | open a | ia.get next | ia.next | ia.done | ia.value | ia.next | ia.done | open b | ib.get next | ib.next | ib.done | ib.value | ib.next | ib.done | => [1,2,"D"]
// CHECK-NEXT: concat non-object: get a | => threw TypeError
// CHECK-NEXT: concat string: => threw TypeError
// CHECK-NEXT: concat no iterator: => threw TypeError
// CHECK-NEXT: concat null iterator: => threw TypeError
// CHECK-NEXT: concat noncallable iterator: => threw TypeError
// CHECK-NEXT: concat open returns prim: caught TypeError | => {value:undefined,done:true}
// CHECK-NEXT: concat return at start: => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: concat return mid: ia.get next | ia.next | ia.done | ia.value | ia.get return | ia.return | => [{value:undefined,done:true},{value:undefined,done:true}]
// CHECK-NEXT: concat return mid retthrow: ia.get next | ia.next | ia.done | ia.value | ia.get return | ia.return | caught retia | => {value:undefined,done:true}
// CHECK-NEXT: concat inner throws: ia.get next | ia.next | caught nextia | => {value:undefined,done:true}
// CHECK-NEXT: concat arg mutation: => [1,2,3]
// CHECK-NEXT: concat new: => threw TypeError
// CHECK-NEXT: concat proto: => ["[object Iterator Helper]",{value:undefined,done:true},true]
// CHECK-NEXT: ctor call: => threw TypeError
// CHECK-NEXT: ctor new: => threw TypeError
// CHECK-NEXT: ctor subclass: => [true,true,0]
// CHECK-NEXT: ctor reflect: => true
// CHECK-NEXT: ctor reflect non-object prototype: => [true,true,true]
// CHECK-NEXT: ctor reflect bound: => true
// CHECK-NEXT: ctor reflect Object: => true
// CHECK-NEXT: ctor reflect self: => threw TypeError
// CHECK-NEXT: ctor props: => {{\[\[}}false,false,false],[true,false,true],true,["length","name","prototype","from","concat"],["constructor","drop","every","filter","find","flatMap","forEach","map","reduce","some","take","toArray","Symbol(Symbol.iterator)","Symbol(Symbol.dispose)","Symbol(Symbol.toStringTag)"]]
// CHECK-NEXT: acc get constructor: => [true,false,true]
// CHECK-NEXT: acc set proto constructor: => threw TypeError
// CHECK-NEXT: acc set prim constructor: => threw TypeError
// CHECK-NEXT: acc set new own constructor: => [undefined,5,true,true,true]
// CHECK-NEXT: acc set assign constructor: => {{\[\[}}"constructor"],6]
// CHECK-NEXT: acc set existing constructor: => [8,false]
// CHECK-NEXT: acc set existing ro constructor: => threw TypeError
// CHECK-NEXT: acc set nonext constructor: => threw TypeError
// CHECK-NEXT: acc set proxy constructor: gopd constructor | define constructor {value:3,writable:true,enumerable:true,configurable:true} | gopd constructor | set constructor | gopd constructor | define constructor {value:4} | => 1
// CHECK-NEXT: acc get Symbol(Symbol.toStringTag): => ["Iterator",false,true]
// CHECK-NEXT: acc set proto Symbol(Symbol.toStringTag): => threw TypeError
// CHECK-NEXT: acc set prim Symbol(Symbol.toStringTag): => threw TypeError
// CHECK-NEXT: acc set new own Symbol(Symbol.toStringTag): => [undefined,5,true,true,true]
// CHECK-NEXT: acc set assign Symbol(Symbol.toStringTag): => {{\[\[}}"Symbol(Symbol.toStringTag)"],6]
// CHECK-NEXT: acc set existing Symbol(Symbol.toStringTag): => [8,false]
// CHECK-NEXT: acc set existing ro Symbol(Symbol.toStringTag): => threw TypeError
// CHECK-NEXT: acc set nonext Symbol(Symbol.toStringTag): => threw TypeError
// CHECK-NEXT: acc set proxy Symbol(Symbol.toStringTag): gopd Symbol(Symbol.toStringTag) | define Symbol(Symbol.toStringTag) {value:3,writable:true,enumerable:true,configurable:true} | gopd Symbol(Symbol.toStringTag) | set Symbol(Symbol.toStringTag) | gopd Symbol(Symbol.toStringTag) | define Symbol(Symbol.toStringTag) {value:4} | => 1
