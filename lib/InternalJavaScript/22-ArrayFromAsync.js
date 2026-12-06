/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

function initArrayFromAsync() {
  var HermesPromise = globalThis.Promise;
  var HermesTypeError = TypeError;
  var HermesArray = Array;
  var HermesObject = Object;
  var HermesProxy = typeof Proxy === 'function' ? Proxy : undefined;
  var FunctionPrototype = Function.prototype;
  var functionCall = FunctionPrototype.bind.call(
    FunctionPrototype.call,
    FunctionPrototype.call
  );
  var ObjectDefineProperty = Object.defineProperty;
  var SymbolIterator = Symbol.iterator;
  var SymbolAsyncIterator = Symbol.asyncIterator;
  var MAX_SAFE_INTEGER = 9007199254740991;

  var spawnAsync = internalBytecodeResult.spawnAsync;
  var performInternalThen = internalBytecodeResult.performInternalThen;
  var createInternalHandler = internalBytecodeResult.createInternalHandler;
  var createPendingPromiseCore =
    internalBytecodeResult.createPendingPromiseCore;
  var resolvePromiseCore = internalBytecodeResult.resolvePromiseCore;
  var rejectPromiseCore = internalBytecodeResult.rejectPromiseCore;
  var promiseResolveCoreNonExact =
    internalBytecodeResult.promiseResolveCoreNonExact;

  function isObject(value) {
    return (
      (typeof value === 'object' && value !== null) ||
      typeof value === 'function'
    );
  }

  function getMethod(value, key) {
    var func = value[key];
    if (func === undefined || func === null) return undefined;
    if (typeof func !== 'function') {
      throw new HermesTypeError(
        'Array.fromAsync: iterator method is not callable'
      );
    }
    return func;
  }

  var constructTrap = {
    construct: function () {
      return {};
    },
  };
  function isConstructor(value) {
    if (value === HermesArray) return true;
    if (typeof value !== 'function') return false;
    try {
      if (HermesProxy !== undefined) {
        new (new HermesProxy(value, constructTrap))();
      } else {
        (class extends value {});
      }
      return true;
    } catch (e) {
      return false;
    }
  }

  function lengthOfArrayLike(obj) {
    var len = +obj.length;
    if (!(len > 0)) return 0;
    if (len > MAX_SAFE_INTEGER) return MAX_SAFE_INTEGER;
    return len - (len % 1);
  }

  var dataDescriptor = {
    __proto__: null,
    value: undefined,
    writable: true,
    enumerable: true,
    configurable: true,
  };
  function createDataPropertyOrThrow(obj, key, value) {
    dataDescriptor.value = value;
    ObjectDefineProperty(obj, key, dataDescriptor);
    dataDescriptor.value = undefined;
  }

  function promiseResolve(value) {
    if (value instanceof HermesPromise && value.constructor === HermesPromise) {
      return value;
    }
    return promiseResolveCoreNonExact(value);
  }

  function closeSyncIteratorOnThrow(iterator) {
    try {
      var returnMethod = iterator.return;
      if (returnMethod !== undefined && returnMethod !== null) {
        functionCall(returnMethod, iterator);
      }
    } catch (e) {}
  }

  function asyncFromSyncContinuation(result, syncIterator, closeOnRejection) {
    var promise = createPendingPromiseCore();
    var done, value, valueWrapper;
    try {
      done = !!result.done;
      value = result.value;
    } catch (e) {
      rejectPromiseCore(promise, e);
      return promise;
    }
    try {
      valueWrapper = promiseResolve(value);
    } catch (e) {
      if (!done && closeOnRejection) closeSyncIteratorOnThrow(syncIterator);
      rejectPromiseCore(promise, e);
      return promise;
    }
    var closeOnReject = !done && closeOnRejection;
    var handler = createInternalHandler(
      function (v) {
        resolvePromiseCore(promise, {value: v, done: done});
      },
      function (error) {
        if (closeOnReject) closeSyncIteratorOnThrow(syncIterator);
        rejectPromiseCore(promise, error);
      },
      promise
    );
    performInternalThen(valueWrapper, handler);
    return promise;
  }

  function asyncFromSyncNext(syncIterator, syncNext) {
    var result;
    try {
      result = functionCall(syncNext, syncIterator);
      if (!isObject(result)) {
        throw new HermesTypeError(
          'Array.fromAsync: iterator result is not an object'
        );
      }
    } catch (e) {
      var promise = createPendingPromiseCore();
      rejectPromiseCore(promise, e);
      return promise;
    }
    return asyncFromSyncContinuation(result, syncIterator, true);
  }

  function asyncFromSyncReturn(syncIterator) {
    var promise;
    var result;
    try {
      var returnMethod = getMethod(syncIterator, 'return');
      if (returnMethod === undefined) {
        promise = createPendingPromiseCore();
        resolvePromiseCore(promise, {value: undefined, done: true});
        return promise;
      }
      result = functionCall(returnMethod, syncIterator);
      if (!isObject(result)) {
        throw new HermesTypeError(
          'Array.fromAsync: iterator result is not an object'
        );
      }
    } catch (e) {
      promise = createPendingPromiseCore();
      rejectPromiseCore(promise, e);
      return promise;
    }
    return asyncFromSyncContinuation(result, syncIterator, false);
  }

  function* fromAsyncBody(C, asyncItems, mapper, thisArg) {
    var mapping = mapper !== undefined; // steps 2-3
    if (mapping && typeof mapper !== 'function') {
      throw new HermesTypeError('Array.fromAsync: mapper is not a function');
    }

    // step 5
    var usingAsyncIterator = getMethod(asyncItems, SymbolAsyncIterator);
    var usingSyncIterator;
    if (usingAsyncIterator === undefined) {
      usingSyncIterator = getMethod(asyncItems, SymbolIterator); // step 6.a
    }

    var A, k, mappedValue;
    // step 8
    if (usingAsyncIterator !== undefined || usingSyncIterator !== undefined) {
      var isSync = usingAsyncIterator === undefined;
      var iterator = functionCall( // steps 6.b, 7
        isSync ? usingSyncIterator : usingAsyncIterator,
        asyncItems
      );
      if (!isObject(iterator)) {
        throw new HermesTypeError('Array.fromAsync: iterator is not an object');
      }
      var nextMethod = iterator.next;

      A = isConstructor(C) ? new C() : []; // steps 8.a-b
      k = 0;
      while (true) {
        var error;
        var threw = false;
        if (k >= MAX_SAFE_INTEGER) { // step 8.d.i
          error = new HermesTypeError('Array.fromAsync: too many elements');
          threw = true;
        } else {
          var nextResult = isSync // step 8.d.iii
            ? asyncFromSyncNext(iterator, nextMethod)
            : functionCall(nextMethod, iterator);
          nextResult = yield nextResult; // step 8.d.iv
          if (!isObject(nextResult)) { // step 8.d.v
            throw new HermesTypeError(
              'Array.fromAsync: iterator result is not an object'
            );
          }
          if (nextResult.done) { // steps 8.d.vi-vii
            A.length = k;
            return A;
          }
          var nextValue = nextResult.value; // step 8.d.viii
          try {
            if (mapping) { // step 8.d.ix
              mappedValue = functionCall(mapper, thisArg, nextValue, k);
              mappedValue = yield mappedValue;
            } else {
              mappedValue = nextValue;
            }
            createDataPropertyOrThrow(A, k, mappedValue); // step 8.d.xi
          } catch (e) {
            error = e;
            threw = true;
          }
        }

        if (threw) { // steps 8.d.ix, 8.d.xii
          var returnResult;
          if (isSync) {
            returnResult = asyncFromSyncReturn(iterator);
          } else {
            try {
              var returnMethod = getMethod(iterator, 'return');
              if (returnMethod === undefined) throw error;
              returnResult = functionCall(returnMethod, iterator);
            } catch (e) {
              throw error;
            }
          }
          try {
            yield returnResult;
          } catch (e) {}
          throw error;
        }
        k++;
      }
    }

    var arrayLike = HermesObject(asyncItems); // step 9.b
    var len = lengthOfArrayLike(arrayLike); // step 9.c
    A = isConstructor(C) ? new C(len) : new HermesArray(len); // steps 9.d-e
    for (k = 0; k < len; k++) {
      var kValue = yield arrayLike[k]; // steps 9.g.ii-iii
      if (mapping) {
        // step 9.g.iv
        mappedValue = yield functionCall(mapper, thisArg, kValue, k);
      } else {
        mappedValue = kValue;
      }
      createDataPropertyOrThrow(A, k, mappedValue); // step 9.g.vi
    }
    A.length = len; // step 9.h
    return A;
  }

  var fromAsync = {
    fromAsync(asyncItems) {
      return spawnAsync(
        fromAsyncBody(this, asyncItems, arguments[1], arguments[2])
      );
    },
  }.fromAsync;

  ObjectDefineProperty(HermesArray, 'fromAsync', {
    value: fromAsync,
    writable: true,
    enumerable: false,
    configurable: true,
  });
}

initArrayFromAsync();
