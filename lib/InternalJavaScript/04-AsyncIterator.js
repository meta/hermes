/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

function initAsyncIterators() {
    var HermesPromise = globalThis.Promise;

    /**
     * Creates an asynchronous iterator for the given iterable.
     *
     * This function checks if the iterable already has an async iterator.
     * If it does, it returns the existing async iterator.
     * If not, it constructs an async iterator from the iterable's synchronous iterator.
     * The constructed async iterator resolves any promise values within its methods.
     *
     * @param {Iterable} iterable - The iterable object for which to create an async iterator.
     * @returns {AsyncIterator} - An asynchronous iterator for the given iterable.
     */
    function _makeAsyncIterator(iterable) {
        if (iterable[Symbol.asyncIterator]) {
            return iterable[Symbol.asyncIterator]();
        }

        var syncIterator = iterable[Symbol.iterator]();

        // Close the sync iterator, ignoring errors from .return().
        // Used by close-on-rejection paths where IteratorClose is
        // called with an abrupt completion: per §7.4.11 step 5, the
        // original abrupt completion preempts any close error.
        function closeIterator() {
            try {
                var ret = syncIterator.return;
                if (typeof ret === 'function') {
                    ret.call(syncIterator);
                }
            } catch (e) {}
        }

        // Per spec (AsyncFromSyncIteratorContinuation):
        // 1. Read .done and .value from the sync result
        // 2. Wrap the value via PromiseResolve(%Promise%, value)
        // 3. If done is false and closeOnRejection is true, attach an
        //    onRejected handler that calls IteratorClose before propagating
        function handleResult(result, closeOnRejection) {
            // IteratorComplete: result must be an object (functions
            // are objects per ES2025 §6.1.7).
            if (result === null ||
                (typeof result !== 'object' && typeof result !== 'function')) {
                throw new TypeError(
                    'iterator result is not an object');
            }
            var done = result.done;
            var value = result.value;
            if (done) {
                return HermesPromise.resolve(value).then(function(v) {
                    return { done: true, value: v };
                });
            }
            // Wrap value via PromiseResolve. If the value is a rejected
            // promise or a thenable whose .then throws, the onRejected
            // handler closes the sync iterator per spec step 13.
            var valueWrapper;
            try {
                valueWrapper = HermesPromise.resolve(value);
            } catch (e) {
                if (closeOnRejection) {
                    closeIterator();
                }
                throw e;
            }
            return valueWrapper.then(function(v) {
                return { done: false, value: v };
            }, closeOnRejection ? function(error) {
                closeIterator();
                throw error;
            } : undefined);
        }

        return {
            next() {
                try {
                    return handleResult(syncIterator.next(), true);
                } catch (e) {
                    return HermesPromise.reject(e);
                }
            },
            // Per spec §27.1.6.2.2 step 9-10: if value is not present,
            // call return with no arguments.
            return() {
                try {
                    var hasArg = arguments.length > 0;
                    var arg = arguments[0];
                    // Spec GetMethod reads `.return` once; cache to
                    // avoid invoking a getter twice.
                    var retMethod = syncIterator.return;
                    var result;
                    if (typeof retMethod === 'function') {
                        result = hasArg
                            ? retMethod.call(syncIterator, arg)
                            : retMethod.call(syncIterator);
                    } else {
                        result = { done: true, value: arg };
                    }
                    return handleResult(result, false);
                } catch (e) {
                    return HermesPromise.reject(e);
                }
            },
            throw(error) {
                try {
                    // Spec GetMethod reads `.throw` once; cache to
                    // avoid invoking a getter twice.
                    var throwMethod = syncIterator.throw;
                    if (typeof throwMethod !== 'function') {
                        // Per spec §27.1.6.2.3 step 8: close the
                        // iterator, then throw TypeError. The close
                        // is invoked with NormalCompletion, so per
                        // §7.4.11 step 4.d / step 6, a throw from
                        // .return() OR a non-Object result preempts
                        // the "no throw method" TypeError (step 8.d's
                        // IfAbruptRejectPromise on IteratorClose).
                        var ret = syncIterator.return;
                        if (typeof ret === 'function') {
                            var closeResult = ret.call(syncIterator);
                            if (closeResult === null ||
                                (typeof closeResult !== 'object' &&
                                 typeof closeResult !== 'function')) {
                                throw new TypeError(
                                    "iterator.return() did not return an object");
                            }
                        }
                        throw new TypeError(
                            "The iterator does not provide a 'throw' method.");
                    }
                    return handleResult(
                        throwMethod.call(syncIterator, error),
                        true);
                } catch (e) {
                    return HermesPromise.reject(e);
                }
            }
        };
    }

    // Register as "makeAsyncIterator"
    internalBytecodeResult.makeAsyncIterator = _makeAsyncIterator;
}

function initAsyncGenerators() {
    var HermesPromise = globalThis.Promise;
    // User code can replace the global.
    var TypeError = globalThis.TypeError;
    // The parts of 01-Promise.js that an await needs. User code can't replace
    // them.
    var performInternalThen = internalBytecodeResult.performInternalThen;
    var createInternalHandler = internalBytecodeResult.createInternalHandler;
    var cancelInternalHandler = internalBytecodeResult.cancelInternalHandler;
    var createPendingPromiseCore =
        internalBytecodeResult.createPendingPromiseCore;
    var rejectPromiseCore = internalBytecodeResult.rejectPromiseCore;
    var promiseResolveCoreNonExact =
        internalBytecodeResult.promiseResolveCoreNonExact;

    // https://github.com/babel/babel/blob/dcfa42b933299644c4e78168cb4678ecbfae67ed/packages/babel-runtime-corejs3/helpers/esm/wrapAsyncGenerator.js
    // Marks a value yielded by the transformed generator as an operation for the
    // driver below, instead of a user-visible yield. The kinds are:
    //   0: await the value.
    //   1: result of calling next() or throw() on a yield* delegate.
    //   2: result of calling return() on a yield* delegate.
    //   3: argument of return(), if an async yield* delegate has no such method.
    function OverloadYield(value, kind) {
        this.value = value, this.kind = kind;
    }

    // What the driver awaits when the value isn't an OverloadYield: the operand
    // of a user-visible yield, or the argument of return().
    var YIELD = 4;
    var RETURN = 5;

    // What pumpThrowReturn() below returns when a yield* delegate has no
    // return() method.
    var NO_RETURN_METHOD = {};

    // The state of an async generator, which the functions below take as their
    // first argument.
    function createState(generator) {
        return {
            // The inner generator object.
            generator: generator,
            // The first and the last request in the queue, or null.
            currentPromise: null,
            resolveQueue: null,
            // What the inner generator is waiting for: the kind of an
            // OverloadYield, YIELD or RETURN.
            awaitKind: 0,
            // The reaction for all the awaits, since there is only one at a time.
            handler: null,
        };
    }

    // Resume the inner generator by calling its method `key`, and await the
    // value that it yields. This loops instead of calling itself, so that
    // neither awaits that keep failing nor a long queue of requests can overflow
    // the native stack.
    function resume(state, key, argument) {
        while (true) {
            var iteration = null;
            var value;
            try {
                iteration = state.generator[key](argument);
                value = iteration.value;
            } catch (error) {
                value = error;
            }
            if (iteration !== null && !iteration.done) {
                try {
                    if (value instanceof OverloadYield) {
                        state.awaitKind = value.kind;
                        value = value.value;
                    } else {
                        state.awaitKind = YIELD;
                    }
                } catch (error) {
                    // The check called a trap of a proxy, which failed. Treat it
                    // like an await that fails before it starts, see below.
                    key = "throw";
                    argument = error;
                    continue;
                }
            } else {
                // The generator is completed now. A return statement has already
                // awaited its operand.
                var type = iteration === null ? "throw" : "return";
                if (!conclude(state, type, value)) {
                    return;
                }
                key = state.currentPromise.key;
                value = state.currentPromise.arg;
                if (key !== "return") {
                    argument = value;
                    continue;
                }
                state.awaitKind = RETURN;
            }
            try {
                startAwait(state, value);
                return;
            } catch (error) {
                // The await failed before it started, for example in a
                // `constructor` getter of the promise. That's an error at the
                // `await`, `yield` or `yield*`, so the generator can catch it.
                key = "throw";
                argument = error;
            }
        }
    }

    // Start to handle the current request.
    function startRequest(state) {
        var request = state.currentPromise;
        if (request.key !== "return") {
            resume(state, request.key, request.arg);
            return;
        }
        // Await the argument of return() first. If that fails, throw the error
        // into the generator (ES2025 27.6.3.7 AsyncGeneratorUnwrapYieldResumption
        // and 27.6.3.9 AsyncGeneratorAwaitReturn).
        state.awaitKind = RETURN;
        try {
            startAwait(state, request.arg);
        } catch (error) {
            resume(state, "throw", error);
        }
    }

    // Create the reaction for the awaits of a generator. Kept out of
    // startAwait(), so that it captures nothing and needs no environment.
    function makeHandler(state) {
        // The callbacks don't throw, so nothing uses the last promise.
        return createInternalHandler(
            function (value) { onFulfilled(state, value); },
            function (error) { resume(state, "throw", error); },
            createPendingPromiseCore());
    }

    // Resume the generator when `value` is settled. If this throws, it won't be
    // resumed.
    function startAwait(state, value) {
        // Like in resume() in 02-AsyncFn.js.
        var promise =
            value instanceof HermesPromise &&
            value.constructor === HermesPromise
                ? value
                : promiseResolveCoreNonExact(value);
        if (state.handler === null) {
            state.handler = makeHandler(state);
        }
        try {
            performInternalThen(promise, state.handler);
        } catch (error) {
            // Like in resume() in 02-AsyncFn.js.
            cancelInternalHandler(state.handler);
            state.handler = null;
            throw error;
        }
    }

    function onFulfilled(state, resolvedValue) {
        var awaitKind = state.awaitKind;
        if (awaitKind === 0) {
            // kind=0 (await): always resume with the resolved value. This must
            // be "next" even if the current request is a return(): resuming
            // with "return" would abandon the `finally` block containing the
            // await.
            resume(state, "next", resolvedValue);
            return;
        }
        if (awaitKind === RETURN) {
            resume(state, "return", resolvedValue);
            return;
        }
        if (awaitKind !== YIELD) {
            if (awaitKind === 3) {
                resume(state, "return", { done: true, value: resolvedValue });
                return;
            }
            // Hand the result back through the method of the
            // delegate that produced it. That is not always the
            // current request: a return() can run a `finally`
            // block that starts a new yield*, which calls next().
            var nextKey = awaitKind === 2 ? "return" : "next";
            // kind=1 or 2 (delegate yield*). Per spec §15.5.5
            // (yield * AssignmentExpression) step 8.a.iv reads
            // .done once via IteratorComplete; step 8.a.v.1
            // (if done) or step 8.a.vi (if not, inside
            // AsyncGeneratorYield(? IteratorValue(...))) reads
            // .value once. Validate the result is an object
            // (TypeError if not, per step 8.a.iii) and cache
            // both .done and .value up front so the regular
            // generator's yield* protocol below sees them as
            // plain data properties on a fresh object instead
            // of re-invoking the original getters. If
            // validation or .done/.value throws, catch it and
            // throw into the generator so yield* can unwind
            // properly and the generator enters completed
            // state.
            try {
                if (resolvedValue === null ||
                    (typeof resolvedValue !== 'object' &&
                     typeof resolvedValue !== 'function')) {
                    throw new TypeError(
                        "iterator.next() did not return an object");
                }
                var done = resolvedValue.done;
                var value = resolvedValue.value;
            } catch (e) {
                resume(state, "throw", e);
                return;
            }
            if (done) {
                resume(state, nextKey, { done: done, value: value });
                return;
            }
            // The yield* yields the value to the user, without an await.
            try {
                resolvedValue = state.generator[nextKey](
                    { done: done, value: value }).value;
            } catch (error) {
                concludeAndContinue(state, "throw", error);
                return;
            }
        }
        concludeAndContinue(state, "normal", resolvedValue);
    }

    // Settle the promise of the current request, and make the next one
    // current. Return whether there is one.
    function conclude(state, type, result) {
        var currentPromise = state.currentPromise;
        switch (type) {
            case "return":
                currentPromise.resolve({ value: result, done: true });
                break;
            case "throw":
                currentPromise.reject(result);
                break;
            default:
                currentPromise.resolve({ value: result, done: false });
        }
        state.currentPromise = currentPromise.next;
        if (state.currentPromise === null) {
            state.resolveQueue = null;
            return false;
        }
        return true;
    }

    function concludeAndContinue(state, type, result) {
        if (conclude(state, type, result)) {
            startRequest(state);
        }
    }

    // Queue a request to call the method `key`, and return the promise for its
    // result.
    function enqueue(state, key, argument) {
        return new HermesPromise(function (resolve, reject) {
            var promiseCapability = {
                key: key,
                arg: argument,
                resolve: resolve,
                reject: reject,
                next: null
            };
            if (state.resolveQueue !== null) {
                state.resolveQueue.next = promiseCapability;
                state.resolveQueue = promiseCapability;
            } else {
                state.currentPromise = state.resolveQueue = promiseCapability;
                startRequest(state);
            }
        });
    }

    // An async generator object. It holds its state in a private field, which
    // isn't visible as a property. The base constructor creates the object, so
    // that it can have any prototype.
    class AsyncGenerator extends (function (prototype) {
        return { __proto__: prototype };
    }) {
        #state;

        constructor(prototype, state) {
            super(prototype);
            this.#state = state;
        }

        // Queue a request to call the method `key` of the inner generator with
        // `argument`. `object` is the `this` value that user code passed to a
        // method of %AsyncGeneratorPrototype%. If it isn't an async generator,
        // the returned promise is rejected (ES2025 27.6.3.3
        // AsyncGeneratorValidate).
        static enqueue(object, key, argument) {
            if (object === null ||
                (typeof object !== "object" && typeof object !== "function") ||
                !(#state in object)) {
                return new HermesPromise(function (resolve, reject) {
                    reject(new TypeError(
                        "AsyncGenerator.prototype." + key +
                        " called on an object that is not an async generator"));
                });
            }
            return enqueue(object.#state, key, argument);
        }
    }

    /**
     * Implements an asynchronous generator to handle async iteration.
     *
     * This function manages state transitions (next, throw, return)
     * through promises to mimic JavaScript's native async generator behavior.
     * https://github.com/babel/babel/blob/dcfa42b933299644c4e78168cb4678ecbfae67ed/packages/babel-runtime-corejs3/helpers/esm/awaitAsyncGenerator.js
     *
     * @param {Generator} generatorFunction - The inner generator object, whose
     *   parameters are already initialized.
     * @param {Object} prototype - The object that the result inherits from. User
     *   code can call this function, so it creates the result itself, instead of
     *   turning an existing object into an async generator.
     */
    function _createAsyncGenerator(generatorFunction, prototype) {
        return new AsyncGenerator(prototype, createState(generatorFunction));
    }

    // Define the methods of %AsyncGeneratorPrototype%. The rest of it, and its
    // prototype, %AsyncIteratorPrototype%, are created natively. It's the
    // `prototype` of %AsyncGeneratorFunction.prototype%, which every async
    // generator function inherits from. This function is never called.
    var asyncGeneratorPrototype =
        Object.getPrototypeOf(async function* () {}).prototype;
    var methods = {
        next(value) {
            return AsyncGenerator.enqueue(this, "next", value);
        },
        return(value) {
            return AsyncGenerator.enqueue(this, "return", value);
        },
        throw(error) {
            return AsyncGenerator.enqueue(this, "throw", error);
        },
    };
    for (var name in methods) {
        Object.defineProperty(asyncGeneratorPrototype, name, {
            configurable: true,
            enumerable: false,
            value: methods[name],
            writable: true,
        });
    }

    // Call the inner generator function of an async generator with the `this` and
    // the arguments of the outer function. This initializes the parameters.
    function _callInnerGenerator(generatorFunction, thisArg, args) {
        return generatorFunction.apply(thisArg, args);
    }

    // https://github.com/babel/babel/blob/dcfa42b933299644c4e78168cb4678ecbfae67ed/packages/babel-runtime-corejs3/helpers/esm/awaitAsyncGenerator.js
    function _awaitAsyncGenerator(value) {
        return new OverloadYield(value, 0);
    }

    // https://github.com/babel/babel/blob/dcfa42b933299644c4e78168cb4678ecbfae67ed/packages/babel-helpers/src/helpers/asyncGeneratorDelegate.ts
    function _asyncGeneratorDelegate(iterable) {
        var inner;
        var isSyncIterator;
        var asyncIteratorMethod = iterable[Symbol.asyncIterator];
        if (asyncIteratorMethod != null) {
            inner = asyncIteratorMethod.call(iterable);
            isSyncIterator = false;
        } else {
            inner = iterable[Symbol.iterator]();
            isSyncIterator = true;
        }
        // Per spec §7.4.2 GetIteratorDirect step 1, cache the `next`
        // method at iterator creation in IteratorRecord.[[NextMethod]];
        // subsequent yield* iterations call the cached reference rather
        // than re-reading from the iterator object. `throw` and `return`
        // are NOT cached by spec — they are looked up fresh via
        // GetMethod at each use site (§15.5.5 steps 8.b.i / 8.c.ii).
        var nextMethod = inner.next;
        var iter = {}, waiting = false;
        function getMethod(obj, key) {
            var method = obj[key];
            if (method == null) {
                return undefined;
            }
            if (typeof method !== "function") {
                throw new TypeError(key + " is not a function");
            }
            return method;
        }
        function closeSyncIteratorFromRejectedValue(error) {
            // IteratorClose with a throw completion still performs the
            // `return` lookup/call for side effects, but the original throw
            // completion wins over any abrupt completion from closing.
            try {
                var retMethod = getMethod(inner, "return");
                if (retMethod !== undefined) {
                    try {
                        retMethod.call(inner);
                    } catch (e) {
                        // IteratorClose with a throw completion preserves
                        // the original completion.
                    }
                }
            } catch (e) {
                // IteratorClose with a throw completion preserves the
                // original completion.
            }
            throw error;
        }
        // Per spec §27.1.6.4 AsyncFromSyncIteratorContinuation: when
        // wrapping a sync iterator as async, the result is validated as
        // an Object (steps 1-4), the value is wrapped via
        // PromiseResolve(%Promise%, value) (step 7), and an unwrap
        // closure that returns CreateIterResultObject is attached via
        // PerformPromiseThen (step 17). Both done=true and done=false
        // paths Await the value.
        function wrapSyncResult(result, closeOnRejection) {
            if (result === null ||
                (typeof result !== 'object' &&
                 typeof result !== 'function')) {
                throw new TypeError(
                    "iterator.next() did not return an object");
            }
            var done = result.done;
            var value = result.value;
            var valueWrapper;
            try {
                valueWrapper = HermesPromise.resolve(value);
            } catch (e) {
                if (closeOnRejection && !done) {
                    closeSyncIteratorFromRejectedValue(e);
                }
                throw e;
            }
            var onFulfilled = function (v) {
                return { done: done, value: v };
            };
            if (done || !closeOnRejection) {
                return valueWrapper.then(onFulfilled);
            }
            return valueWrapper.then(
                onFulfilled,
                closeSyncIteratorFromRejectedValue);
        }
        function pump(key, value) {
            waiting = true;
            var result, kind = key === "return" ? 2 : 1;
            try {
                result = key === "next"
                    ? nextMethod.call(inner, value)
                    : pumpThrowReturn(key, value);
                if (result === NO_RETURN_METHOD) {
                    if (isSyncIterator) {
                        // Spec §27.1.6.2.2 step 6: don't await the value again.
                        result = { value: value, done: true };
                    } else {
                        // Spec §15.5.5 step 8.c.iii.2: await the argument.
                        result = value;
                        kind = 3;
                    }
                } else if (isSyncIterator) {
                    // For sync inner, route results through
                    // wrapSyncResult so the value is Awaited per
                    // AsyncFromSyncIteratorContinuation. For async inner,
                    // pumpThrowReturn / nextMethod returns a Promise that
                    // already encapsulates the spec semantics.
                    result = wrapSyncResult(result, key !== "return");
                }
            } catch (error) {
                // For async inner, this is an error of the yield* itself.
                if (!isSyncIterator)
                    throw error;
                // For sync inner, %AsyncFromSyncIteratorPrototype% returns a
                // rejected promise instead.
                result = createPendingPromiseCore();
                rejectPromiseCore(result, error);
            }
            // The driver awaits the result. Don't resolve a new promise with it
            // here, because an error while doing that would be lost.
            return {
                done: false,
                value: new OverloadYield(result, kind),
            };
        }
        // Handle throw/return with lazy method lookup per spec.
        // For sync iterators wrapped as async delegates, the spec's
        // %AsyncFromSyncIteratorPrototype% checks for .throw/.return
        // at call time, not at construction time.
        function pumpThrowReturn(key, value) {
            var method = getMethod(inner, key);
            if (method === undefined) {
                if (key === "throw") {
                    // Spec §15.5.5 step 8.b.iii: close the iterator
                    // first, then throw TypeError. For async inner
                    // (step 8.b.iii.3 AsyncIteratorClose §7.4.13) the
                    // close result is Awaited and validated as Object
                    // per AsyncIteratorClose step 4.e; for sync inner
                    // (step 8.b.iii.4 IteratorClose §7.4.11) the close
                    // is sync with the same Object validation at
                    // IteratorClose §7.4.11 step 4.d. In both shapes, close
                    // errors preempt the "no throw" TypeError per
                    // IfAbruptRejectPromise semantics.
                    var retMethod = getMethod(inner, "return");
                    if (retMethod === undefined) {
                        throw new TypeError(
                            "yield* delegate must have a .throw() method");
                    }
                    if (isSyncIterator) {
                        var retResult = retMethod.call(inner);
                        if (retResult === null ||
                            (typeof retResult !== "object" &&
                             typeof retResult !== "function")) {
                            throw new TypeError(
                                "iterator.return() did not return an object");
                        }
                        throw new TypeError(
                            "yield* delegate must have a .throw() method");
                    }
                    return HermesPromise.resolve(retMethod.call(inner)).then(
                        function (result) {
                            if (result === null ||
                                (typeof result !== "object" &&
                                 typeof result !== "function")) {
                                throw new TypeError(
                                    "iterator.return() did not return an object");
                            }
                            throw new TypeError(
                                "yield* delegate must have a .throw() method");
                        });
                }
                // key === "return" and no .return method.
                return NO_RETURN_METHOD;
            }
            return method.call(inner, value);
        }
        iter[Symbol.iterator] = function () { return this; };
        iter.next = function (value) {
            if (waiting) { waiting = false; return value; }
            return pump("next", value);
        };
        // Always install throw and return so the regular generator's
        // yield* protocol can forward them. The lazy lookup in
        // pumpThrowReturn handles the case where the inner iterator
        // doesn't have the method.
        iter["throw"] = function (value) {
            if (waiting) { waiting = false; throw value; }
            return pump("throw", value);
        };
        iter["return"] = function (value) {
            if (waiting) { waiting = false; return value; }
            return pump("return", value);
        };
        return iter;
    }

    // Register _awaitAsyncGenerator so it can be called via GetBuiltinClosure
    // from IRGen for `for await...of` inside async generators.
    internalBytecodeResult.awaitAsyncGenerator = _awaitAsyncGenerator;

    // Since async generators require an AST transformation, using internalBytecodeResult is not feasible.
    var HermesAsyncIteratorsInternal = {
        _createAsyncGenerator,
        _callInnerGenerator,
        _awaitAsyncGenerator,
        _asyncGeneratorDelegate,
    };
    Object.freeze(HermesAsyncIteratorsInternal);
    globalThis.HermesAsyncIteratorsInternal = HermesAsyncIteratorsInternal;
}

// Define %AsyncIteratorPrototype%[Symbol.asyncDispose]. The rest of the object
// is created natively.
function initAsyncIteratorPrototype() {
    var HermesPromise = globalThis.Promise;
    var performInternalThen = internalBytecodeResult.performInternalThen;
    var createInternalHandler = internalBytecodeResult.createInternalHandler;
    var createPendingPromiseCore =
        internalBytecodeResult.createPendingPromiseCore;
    var resolvePromiseCore = internalBytecodeResult.resolvePromiseCore;
    var rejectPromiseCore = internalBytecodeResult.rejectPromiseCore;
    var promiseResolveCoreNonExact =
        internalBytecodeResult.promiseResolveCoreNonExact;

    // This isn't an async function. Those are resumed through the `next` method
    // of the generator prototype, which user code can replace.
    var methods = {
        [Symbol.asyncDispose]() {
            var resultPromise = createPendingPromiseCore();
            // Whether resultPromise is rejected because the await didn't start.
            // The callbacks can still be called then.
            var failed = false;
            try {
                var returnMethod = this.return;
                if (returnMethod == null) {
                    resolvePromiseCore(resultPromise, undefined);
                    return resultPromise;
                }
                // This throws a TypeError if `returnMethod` isn't callable.
                var value = $SHBuiltin.call(returnMethod, this);
                // Like in resume() in 02-AsyncFn.js.
                var promise =
                    value instanceof HermesPromise &&
                    value.constructor === HermesPromise
                        ? value
                        : promiseResolveCoreNonExact(value);
                performInternalThen(
                    promise,
                    createInternalHandler(
                        function () {
                            if (!failed) {
                                resolvePromiseCore(resultPromise, undefined);
                            }
                        },
                        function (error) {
                            if (!failed) {
                                rejectPromiseCore(resultPromise, error);
                            }
                        },
                        resultPromise));
            } catch (error) {
                failed = true;
                rejectPromiseCore(resultPromise, error);
            }
            return resultPromise;
        },
    };

    // The prototype of %AsyncGeneratorPrototype%.
    var asyncIteratorPrototype = Object.getPrototypeOf(
        Object.getPrototypeOf(async function* () {}).prototype);
    Object.defineProperty(asyncIteratorPrototype, Symbol.asyncDispose, {
        configurable: true,
        enumerable: false,
        value: methods[Symbol.asyncDispose],
        writable: true,
    });
}

initAsyncIterators();
initAsyncGenerators();
initAsyncIteratorPrototype();
