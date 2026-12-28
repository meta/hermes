/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Iterator, the Iterator.prototype helpers, Iterator.from and
// Iterator.concat, written against the Iterator sections of ECMA-262. The
// code follows the order of the spec steps, because user code can observe
// that order through getters and proxies; where it does something the spec
// text does not, a comment says why the two are equivalent.
//
// Rules for code in this file that runs after boot:
// - It uses no global and no property of a built-in object. Everything it
//   needs is captured in a local below, while only internal JS has run.
// - It calls a function with an explicit receiver only through
//   $SHBuiltin.call, which user code cannot intercept.
// - It assigns to an array index only where the array already has that
//   element, so no setter on Array.prototype can run (toArray is the
//   exception, see there).
(function () {
  'use strict';

  var $TypeError = TypeError;
  var $RangeError = RangeError;
  var $defineProperty = Object.defineProperty;
  var $getOwnPropertyDescriptor = Object.getOwnPropertyDescriptor;
  var $getPrototypeOf = Object.getPrototypeOf;
  var $setPrototypeOf = Object.setPrototypeOf;
  var $isPrototypeOf = Object.prototype.isPrototypeOf;
  var $trunc = Math.trunc;
  var $iterator = Symbol.iterator;
  var $toStringTag = Symbol.toStringTag;
  var MAX_SAFE_INTEGER = 9007199254740991;
  var objectPrototype = Object.prototype;

  /// %Iterator.prototype%, which the VM creates natively.
  var iteratorPrototype = $getPrototypeOf($getPrototypeOf([][$iterator]()));

  /// Returned by a step function when the iteration is finished. It never
  /// escapes this file, so no user value can be equal to it.
  var DONE = {};

  /// \return true if \p v is an Object in the sense of the spec.
  function isObject(v) {
    return typeof v === 'object' ? v !== null : typeof v === 'function';
  }

  /// IteratorClose(iterator, ThrowCompletion(error)): call iterator.return,
  /// ignore whatever happens there, and throw \p error. Never returns.
  function closeThrow(iterator, error) {
    try {
      var ret = iterator.return;
      if (ret !== undefined && ret !== null) $SHBuiltin.call(ret, iterator);
    } catch (e) {}
    throw error;
  }

  /// IteratorClose(iterator, completion) for a normal or return completion.
  function closeNormal(iterator) {
    var ret = iterator.return;
    if (ret === undefined || ret === null) return;
    var result = $SHBuiltin.call(ret, iterator);
    if (!isObject(result))
      throw new $TypeError('iterator .return must return an object');
  }

  /// IteratorStepValue: \return the next value, or DONE.
  function stepValue(iterator, next) {
    var result = $SHBuiltin.call(next, iterator);
    if (!isObject(result))
      throw new $TypeError('iterator next must return an object');
    if (result.done) return DONE;
    return result.value;
  }

  /// IteratorStep, which does not read the value: \return true if done.
  function stepDone(iterator, next) {
    var result = $SHBuiltin.call(next, iterator);
    if (!isObject(result))
      throw new $TypeError('iterator next must return an object');
    return !!result.done;
  }

  /// GetIteratorFlattenable without its last step: \return the iterator.
  /// The caller reads its "next" (GetIteratorDirect) right after.
  function getIteratorFlattenable(obj, allowStrings) {
    if (!isObject(obj) && !(allowStrings && typeof obj === 'string'))
      throw new $TypeError('obj must be an Object');
    var method = obj[$iterator];
    var iterator =
      method === undefined || method === null
        ? obj
        : $SHBuiltin.call(method, obj);
    if (!isObject(iterator))
      throw new $TypeError('iterator must be an Object');
    return iterator;
  }

  /// The limit validation that take and drop share: close \p O and throw
  /// if \p limit is NaN, is finite and above 2**53 - 1, or is negative.
  /// \return the integer limit.
  function toLimit(O, limit) {
    var numLimit;
    try {
      numLimit = +limit;
    } catch (e) {
      closeThrow(O, e);
    }
    if (numLimit !== numLimit)
      closeThrow(O, new $RangeError('`limit` must be a non-NaN number'));
    if (numLimit > MAX_SAFE_INTEGER && numLimit !== Infinity)
      closeThrow(O, new $RangeError('`limit` must be <= 2**53 - 1'));
    var integerLimit = $trunc(numLimit);
    if (integerLimit < 0)
      closeThrow(O, new $RangeError('`limit` must be a >= 0'));
    return integerLimit;
  }

  /// Throw unless \p O, the receiver of a helper method, is an object.
  function requireObjectThis(O) {
    if (!isObject(O)) throw new $TypeError('`this` value must be an Object');
  }

  // Generator states of an iterator helper.
  var SUSPENDED_START = 0;
  var SUSPENDED_YIELD = 1;
  var EXECUTING = 2;
  var COMPLETED = 3;

  /// An iterator helper object. The spec describes it as a generator made
  /// from an abstract closure; here the closure is \c #step, a function that
  /// returns the next value to yield or DONE. A step function never
  /// observes the completion of a yield, so what the spec does when a yield
  /// completes abruptly (which only return() can cause) is in \c #close.
  class IteratorHelper {
    #state;
    /// () -> value | DONE.
    #step;
    /// Called by return() when suspended at a yield. If undefined, return()
    /// closes #underlying instead.
    #close;
    /// The iterator to close when return() is called before the first
    /// next(), or at a yield if #close is undefined. May be undefined.
    #underlying;

    constructor(step, close, underlying) {
      this.#state = SUSPENDED_START;
      this.#step = step;
      this.#close = close;
      this.#underlying = underlying;
    }

    next() {
      if (!isObject(this) || !(#state in this))
        throw new $TypeError('`this` value is not an Iterator Helper');
      var state = this.#state;
      if (state === EXECUTING)
        throw new $TypeError('generator is executing');
      if (state === COMPLETED) return {value: undefined, done: true};
      this.#state = EXECUTING;
      var step = this.#step;
      var value;
      try {
        value = step();
      } catch (e) {
        this.#state = COMPLETED;
        this.#step = this.#close = this.#underlying = undefined;
        throw e;
      }
      if (value === DONE) {
        this.#state = COMPLETED;
        this.#step = this.#close = this.#underlying = undefined;
        return {value: undefined, done: true};
      }
      this.#state = SUSPENDED_YIELD;
      return {value: value, done: false};
    }

    return() {
      if (!isObject(this) || !(#state in this))
        throw new $TypeError('`this` value is not an Iterator Helper');
      var state = this.#state;
      if (state === EXECUTING)
        throw new $TypeError('generator is executing');
      if (state === COMPLETED) return {value: undefined, done: true};
      var close = this.#close;
      var underlying = this.#underlying;
      this.#step = this.#close = this.#underlying = undefined;
      if (state === SUSPENDED_START) {
        this.#state = COMPLETED;
        if (underlying !== undefined) closeNormal(underlying);
        return {value: undefined, done: true};
      }
      this.#state = EXECUTING;
      try {
        if (close !== undefined) close();
        else closeNormal(underlying);
      } finally {
        this.#state = COMPLETED;
      }
      return {value: undefined, done: true};
    }
  }

  /// The object Iterator.from returns for an iterator that does not inherit
  /// from %Iterator.prototype%.
  class WrapForValidIterator {
    #iterator;
    #next;

    constructor(iterator, next) {
      this.#iterator = iterator;
      this.#next = next;
    }

    next() {
      if (!isObject(this) || !(#iterator in this))
        throw new $TypeError('`this` value is not an Iterator.from wrapper');
      return $SHBuiltin.call(this.#next, this.#iterator);
    }

    return() {
      if (!isObject(this) || !(#iterator in this))
        throw new $TypeError('`this` value is not an Iterator.from wrapper');
      var iterator = this.#iterator;
      var ret = iterator.return;
      if (ret === undefined || ret === null)
        return {value: undefined, done: true};
      return $SHBuiltin.call(ret, iterator);
    }
  }

  /// The Iterator constructor: abstract, so it only constructs through a
  /// subclass.
  function Iterator() {
    if (new.target === undefined || new.target === Iterator)
      throw new $TypeError(
        '`Iterator` can not be called or constructed directly',
      );
    // The spec creates the object from new.target.prototype and falls back
    // to Iterator.prototype if that is not an object. The VM has already
    // created `this`, falling back to Object.prototype, so correct that
    // case. Telling it from a new.target whose prototype is Object.prototype
    // takes a second read of new.target.prototype. An accessor or a Proxy
    // can observe that read, and can make it differ from the first, in
    // which case the result is wrong: dz 01a29035-1c07.
    if (
      $getPrototypeOf(this) === objectPrototype &&
      !isObject(new.target.prototype)
    )
      $setPrototypeOf(this, iteratorPrototype);
  }

  /// SetterThatIgnoresPrototypeProperties(O, %Iterator.prototype%, key, v).
  function setIgnoringPrototype(O, key, v) {
    if (!isObject(O)) throw new $TypeError('`this` value must be an Object');
    if (O === iteratorPrototype)
      throw new $TypeError('Cannot assign to a property of Iterator.prototype');
    if ($getOwnPropertyDescriptor(O, key) === undefined) {
      // A null prototype keeps ToPropertyDescriptor from reading "get" and
      // "set" off Object.prototype.
      $defineProperty(O, key, {
        __proto__: null,
        value: v,
        writable: true,
        enumerable: true,
        configurable: true,
      });
    } else {
      O[key] = v;
    }
  }

  /// The accessors of Iterator.prototype. A subclass prototype or an
  /// instance can assign "constructor" and Symbol.toStringTag as if they
  /// were writable data properties; Iterator.prototype itself cannot.
  var accessors = {
    get constructor() {
      return Iterator;
    },
    set constructor(v) {
      setIgnoringPrototype(this, 'constructor', v);
    },
    get [$toStringTag]() {
      return 'Iterator';
    },
    set [$toStringTag](v) {
      setIgnoringPrototype(this, $toStringTag, v);
    },
  };

  /// The methods of Iterator.prototype, in the order they are installed.
  /// Method syntax makes them non-constructors without a "prototype".
  var prototypeMethods = {
    drop(limit) {
      var O = this;
      requireObjectThis(O);
      var remaining = toLimit(O, limit);
      var next = O.next;
      return new IteratorHelper(
        function () {
          while (remaining > 0) {
            if (remaining !== Infinity) --remaining;
            if (stepDone(O, next)) return DONE;
          }
          return stepValue(O, next);
        },
        undefined,
        O,
      );
    },

    every(predicate) {
      var O = this;
      requireObjectThis(O);
      if (typeof predicate !== 'function')
        closeThrow(O, new $TypeError('`predicate` must be a function'));
      var next = O.next;
      for (var counter = 0; ; ++counter) {
        var value = stepValue(O, next);
        if (value === DONE) return true;
        var result;
        try {
          result = predicate(value, counter);
        } catch (e) {
          closeThrow(O, e);
        }
        if (!result) {
          closeNormal(O);
          return false;
        }
      }
    },

    filter(predicate) {
      var O = this;
      requireObjectThis(O);
      if (typeof predicate !== 'function')
        closeThrow(O, new $TypeError('`predicate` must be a function'));
      var next = O.next;
      var counter = 0;
      return new IteratorHelper(
        function () {
          for (;;) {
            var value = stepValue(O, next);
            if (value === DONE) return DONE;
            var selected;
            try {
              selected = predicate(value, counter);
            } catch (e) {
              closeThrow(O, e);
            }
            ++counter;
            if (selected) return value;
          }
        },
        undefined,
        O,
      );
    },

    find(predicate) {
      var O = this;
      requireObjectThis(O);
      if (typeof predicate !== 'function')
        closeThrow(O, new $TypeError('`predicate` must be a function'));
      var next = O.next;
      for (var counter = 0; ; ++counter) {
        var value = stepValue(O, next);
        if (value === DONE) return undefined;
        var result;
        try {
          result = predicate(value, counter);
        } catch (e) {
          closeThrow(O, e);
        }
        if (result) {
          closeNormal(O);
          return value;
        }
      }
    },

    flatMap(mapper) {
      var O = this;
      requireObjectThis(O);
      if (typeof mapper !== 'function')
        closeThrow(O, new $TypeError('`mapper` must be a function'));
      var next = O.next;
      var counter = 0;
      var innerAlive = false;
      var inner;
      var innerNext;
      return new IteratorHelper(
        function () {
          for (;;) {
            if (innerAlive) {
              var innerValue;
              try {
                innerValue = stepValue(inner, innerNext);
              } catch (e) {
                closeThrow(O, e);
              }
              if (innerValue !== DONE) return innerValue;
              innerAlive = false;
            }
            var value = stepValue(O, next);
            if (value === DONE) return DONE;
            try {
              inner = getIteratorFlattenable(mapper(value, counter), false);
              innerNext = inner.next;
            } catch (e) {
              closeThrow(O, e);
            }
            ++counter;
            innerAlive = true;
          }
        },
        // A yield only happens inside the inner loop: close the inner
        // iterator, then the outer one.
        function () {
          try {
            closeNormal(inner);
          } catch (e) {
            closeThrow(O, e);
          }
          closeNormal(O);
        },
        O,
      );
    },

    forEach(fn) {
      var O = this;
      requireObjectThis(O);
      if (typeof fn !== 'function')
        closeThrow(O, new $TypeError('`fn` must be a function'));
      var next = O.next;
      for (var counter = 0; ; ++counter) {
        var value = stepValue(O, next);
        if (value === DONE) return undefined;
        try {
          fn(value, counter);
        } catch (e) {
          closeThrow(O, e);
        }
      }
    },

    map(mapper) {
      var O = this;
      requireObjectThis(O);
      if (typeof mapper !== 'function')
        closeThrow(O, new $TypeError('`mapper` must be a function'));
      var next = O.next;
      var counter = 0;
      return new IteratorHelper(
        function () {
          var value = stepValue(O, next);
          if (value === DONE) return DONE;
          var mapped;
          try {
            mapped = mapper(value, counter);
          } catch (e) {
            closeThrow(O, e);
          }
          ++counter;
          return mapped;
        },
        undefined,
        O,
      );
    },

    reduce(reducer /*, initialValue */) {
      var O = this;
      requireObjectThis(O);
      if (typeof reducer !== 'function')
        closeThrow(O, new $TypeError('`reducer` must be a function'));
      var next = O.next;
      var accumulator;
      var counter;
      if (arguments.length < 2) {
        accumulator = stepValue(O, next);
        if (accumulator === DONE)
          throw new $TypeError(
            'Reduce of empty iterator with no initial value',
          );
        counter = 1;
      } else {
        accumulator = arguments[1];
        counter = 0;
      }
      for (; ; ++counter) {
        var value = stepValue(O, next);
        if (value === DONE) return accumulator;
        try {
          accumulator = reducer(accumulator, value, counter);
        } catch (e) {
          closeThrow(O, e);
        }
      }
    },

    some(predicate) {
      var O = this;
      requireObjectThis(O);
      if (typeof predicate !== 'function')
        closeThrow(O, new $TypeError('`predicate` must be a function'));
      var next = O.next;
      for (var counter = 0; ; ++counter) {
        var value = stepValue(O, next);
        if (value === DONE) return false;
        var result;
        try {
          result = predicate(value, counter);
        } catch (e) {
          closeThrow(O, e);
        }
        if (result) {
          closeNormal(O);
          return true;
        }
      }
    },

    take(limit) {
      var O = this;
      requireObjectThis(O);
      var remaining = toLimit(O, limit);
      var next = O.next;
      return new IteratorHelper(
        function () {
          if (remaining === 0) {
            closeNormal(O);
            return DONE;
          }
          if (remaining !== Infinity) --remaining;
          return stepValue(O, next);
        },
        undefined,
        O,
      );
    },

    toArray() {
      var O = this;
      requireObjectThis(O);
      var next = O.next;
      var items = [];
      for (;;) {
        var value = stepValue(O, next);
        if (value === DONE) return items;
        // This is a [[Set]], which a setter on an index of Array.prototype
        // can intercept: dz 01a2902a-38fc.
        items[items.length] = value;
      }
    },
  };

  /// The static methods of Iterator, in the order they are installed.
  var staticMethods = {
    from(O) {
      var iterator = getIteratorFlattenable(O, true);
      var next = iterator.next;
      // OrdinaryHasInstance(%Iterator%, iterator): %Iterator%.prototype is
      // not writable, so this is the same prototype chain walk.
      if ($SHBuiltin.call($isPrototypeOf, iteratorPrototype, iterator))
        return iterator;
      return new WrapForValidIterator(iterator, next);
    },

    concat(...items) {
      // \p items is a fresh array, so its existing elements can be replaced
      // without reaching Array.prototype.
      var count = items.length;
      for (var i = 0; i < count; ++i) {
        var item = items[i];
        if (!isObject(item))
          throw new $TypeError(
            '`Iterator.concat` requires all arguments to be objects',
          );
        var method = item[$iterator];
        if (method === undefined || method === null)
          throw new $TypeError(
            '`Iterator.concat` requires all arguments to be iterable',
          );
        if (typeof method !== 'function')
          throw new $TypeError(
            '`Iterator.concat` requires all arguments to be iterable',
          );
        items[i] = {iterable: item, open: method};
      }
      var index = 0;
      var innerAlive = false;
      var inner;
      var innerNext;
      return new IteratorHelper(
        function () {
          for (;;) {
            if (innerAlive) {
              var value = stepValue(inner, innerNext);
              if (value !== DONE) return value;
              innerAlive = false;
            }
            if (index === count) return DONE;
            var record = items[index++];
            var iter = $SHBuiltin.call(record.open, record.iterable);
            if (!isObject(iter))
              throw new $TypeError('iterator must be an Object');
            innerNext = iter.next;
            inner = iter;
            innerAlive = true;
          }
        },
        function () {
          closeNormal(inner);
        },
        undefined,
      );
    },
  };

  // Everything below runs once, at boot, before any user code.

  /// The attributes of a built-in method, reused for every definition.
  var methodDescriptor = {
    __proto__: null,
    value: undefined,
    writable: true,
    enumerable: false,
    configurable: true,
  };

  /// Define each own property of \p methods on \p target as a built-in
  /// method: writable, not enumerable, configurable.
  function installMethods(target, methods) {
    var names = Object.keys(methods);
    for (var i = 0; i < names.length; ++i) {
      methodDescriptor.value = methods[names[i]];
      $defineProperty(target, names[i], methodDescriptor);
    }
  }

  /// Define the accessor \p key of \c accessors on Iterator.prototype, not
  /// enumerable.
  function installAccessor(key) {
    var desc = $getOwnPropertyDescriptor(accessors, key);
    desc.enumerable = false;
    $defineProperty(iteratorPrototype, key, desc);
  }

  /// Turn a class prototype into a prototype object of the spec: it
  /// inherits from %Iterator.prototype% and has no "constructor".
  function makeIteratorPrototype(cls) {
    var proto = cls.prototype;
    delete proto.constructor;
    $setPrototypeOf(proto, iteratorPrototype);
    return proto;
  }

  Iterator.prototype = iteratorPrototype;
  $defineProperty(Iterator, 'prototype', {writable: false});
  installMethods(Iterator, staticMethods);

  installAccessor('constructor');
  installMethods(iteratorPrototype, prototypeMethods);
  installAccessor($toStringTag);

  $defineProperty(makeIteratorPrototype(IteratorHelper), $toStringTag, {
    value: 'Iterator Helper',
    writable: false,
    enumerable: false,
    configurable: true,
  });
  makeIteratorPrototype(WrapForValidIterator);

  methodDescriptor.value = Iterator;
  $defineProperty(globalThis, 'Iterator', methodDescriptor);
})();
