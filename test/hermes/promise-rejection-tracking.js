/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xmicrotask-queue %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s

// The promise rejection tracker must not keep a rejected promise alive after
// its timer fires. Another enablePromiseRejectionTracker() call must neither
// lose the rejections of the earlier tracker, nor mix them up with its own.

print('promise rejection tracking');
// CHECK-LABEL: promise rejection tracking

function enableTracker(name, allRejections) {
  HermesInternal.enablePromiseRejectionTracker({
    allRejections: allRejections,
    onUnhandled: function (id, reason) {
      print(name, 'unhandled', id, reason.message);
    },
    onHandled: function (id, reason) {
      print(name, 'handled', id, reason.message);
    },
  });
}

// Rejects a promise with no handler, and returns a WeakRef to the reason.
function rejectUnhandled(message) {
  var reason = new Error(message);
  Promise.reject(reason);
  return new WeakRef(reason);
}

// Runs fn in a later task, after the timers of the tracker. The shell ignores
// the delay and runs timers in the order of the calls.
function later(fn) {
  setTimeout(fn, 2500);
}

function checkCollected(name, ref) {
  // A WeakRef keeps its target alive until the end of the current job, so
  // collect in a new task.
  later(function () {
    gc();
    print(name, 'collected:', ref.deref() === undefined);
  });
}

// A reported rejection. The first call creates the WeakMap of the tracker, and
// must not use one that user code put in its place.
var OriginalWeakMap = WeakMap;
WeakMap = function () {
  throw new Error('replaced');
};
enableTracker('A', true);
WeakMap = OriginalWeakMap;
var reported = rejectUnhandled('reported');
later(function () {
  checkCollected('reported', reported);
  // CHECK-NEXT: A unhandled 0 reported
  // CHECK-NEXT: reported collected: true

  // A rejection that the whitelist does not report.
  later(function () {
    enableTracker('B', false);
    var filtered = rejectUnhandled('filtered');
    Promise.reject(new TypeError('listed'));
    // CHECK-NEXT: B unhandled 0 listed
    later(function () {
      checkCollected('filtered', filtered);
      // CHECK-NEXT: filtered collected: true

      later(testEnableAgain);
    });
  });
});

// Enable a new tracker while rejections of the old one are pending. The old one
// reports those that get no handler.
function testEnableAgain() {
  enableTracker('C', true);
  var p = Promise.reject(new Error('p'));
  var p2 = Promise.reject(new Error('p2'));
  enableTracker('D', true);
  Promise.reject(new Error('q'));
  p.catch(function () {});
  // CHECK-NEXT: C unhandled 0 p2
  // CHECK-NEXT: D unhandled 0 q
  later(function () {
    // D must not report a handler of p2, because id 0 is q for it.
    p2.catch(function () {});
    later(testSwitchToSync);
  });
}

// The same when the new tracker uses the synchronous mode.
function testSwitchToSync() {
  enableTracker('E', true);
  var r = Promise.reject(new Error('r'));
  Promise.reject(new Error('r2'));
  HermesInternal.enablePromiseRejectionTracker({
    onReject: function (promise, reason) {
      print('onReject', reason.message);
    },
    onHandle: function () {
      print('onHandle');
    },
  });
  r.catch(function () {});
  // CHECK-NEXT: E unhandled 0 r2
  later(testFrozen);
}

function deepFreeze(value) {
  if (typeof value === 'object' && value !== null && !Object.isFrozen(value)) {
    Object.freeze(value);
    Reflect.ownKeys(value).forEach(function (key) {
      deepFreeze(value[key]);
    });
  }
  return value;
}

// User code can freeze a rejected promise with everything it refers to, or
// serialize it. The tracker must work as for any other promise.
function testFrozen() {
  enableTracker('F', true);
  var early = deepFreeze(Promise.reject(new Error('early')));
  early.catch(function (e) {
    print('caught', e.message);
  });
  var late = deepFreeze(Promise.reject(new Error('late')));
  print('serialized', typeof JSON.stringify(late));
  // CHECK-NEXT: serialized string
  // CHECK-NEXT: caught early
  later(function () {
    // CHECK-NEXT: F unhandled 0 late
    late.catch(function (e) {
      print('caught', e.message);
    });
    // CHECK-NEXT: F handled 0 late
    // CHECK-NEXT: caught late
    later(testHandlerInOnHandled);
  });
}

// onHandled is called once, also if it attaches a handler to the promise.
function testHandlerInOnHandled() {
  var calls = 0;
  HermesInternal.enablePromiseRejectionTracker({
    allRejections: true,
    onUnhandled: function () {},
    onHandled: function (id, reason, promise) {
      ++calls;
      promise.catch(function () {});
    },
  });
  var p = Promise.reject(new Error('handled twice'));
  later(function () {
    p.catch(function () {});
    print('onHandled calls:', calls);
    // CHECK-NEXT: onHandled calls: 1
    later(testIds);
  });
}

// The first handler of a reported rejection calls onHandled with the id of the
// report.
function testIds() {
  enableTracker('G', true);
  var a = Promise.reject(new Error('a'));
  var b = Promise.reject(new Error('b'));
  later(function () {
    // CHECK-NEXT: G unhandled 0 a
    // CHECK-NEXT: G unhandled 1 b
    b.catch(function () {});
    b.catch(function () {});
    a.catch(function () {});
    // CHECK-NEXT: G handled 1 b
    // CHECK-NEXT: G handled 0 a
    later(testReplacedBuiltins);
  });
}

// User code can replace the methods of WeakMap that the tracker uses.
function testReplacedBuiltins() {
  var proto = WeakMap.prototype;
  var names = ['get', 'set', 'delete'];
  var originals = names.map((name) => proto[name]);
  names.forEach(function (name) {
    proto[name] = function () {
      throw new Error('replaced');
    };
  });
  enableTracker('H', true);
  Promise.reject(new Error('early')).catch(function (e) {
    print('caught', e.message);
  });
  var late = Promise.reject(new Error('late'));
  // CHECK-NEXT: caught early
  // CHECK-NEXT: H unhandled 0 late
  later(function () {
    late.catch(function () {});
    // CHECK-NEXT: H handled 0 late
    names.forEach((name, i) => (proto[name] = originals[i]));
    later(testNoOnHandled);
  });
}

// With onUnhandled but no onHandled, a late handler is not reported. A warning
// would throw, because the shell has no console.warn.
function testNoOnHandled() {
  HermesInternal.enablePromiseRejectionTracker({
    allRejections: true,
    onUnhandled: function (id, reason) {
      print('I unhandled', id, reason);
    },
  });
  var p = Promise.reject('no onHandled');
  later(function () {
    // CHECK-NEXT: I unhandled 0 no onHandled
    p.catch(function (e) {
      print('caught', e);
    });
    // CHECK-NEXT: caught no onHandled
    later(testTimers);
  });
}

// A handler cancels only a timer that has not fired yet. The environment can
// use the id of a timer that fired for another one.
function testTimers() {
  var originalClearTimeout = clearTimeout;
  var cleared = 0;
  clearTimeout = function (id) {
    ++cleared;
    originalClearTimeout(id);
  };
  var filtered, filteredWithHandler;
  HermesInternal.enablePromiseRejectionTracker({
    whitelist: [
      {
        [Symbol.hasInstance]: function (reason) {
          if (reason === 'handle') filteredWithHandler.catch(function () {});
          return false;
        },
      },
    ],
  });
  Promise.reject('pending').catch(function () {});
  print('cleared', cleared);
  // CHECK-NEXT: cleared 1
  filtered = Promise.reject('filtered');
  // Gets a handler while the callback of the timer runs.
  filteredWithHandler = Promise.reject('handle');
  later(function () {
    filtered.catch(function () {});
    print('cleared', cleared);
    // CHECK-NEXT: cleared 1
    clearTimeout = originalClearTimeout;
    later(testImmediateTimer);
  });
}

// A setTimeout() that runs the callback at once, as mocks in tests may do.
function testImmediateTimer() {
  var originalSetTimeout = setTimeout;
  setTimeout = function (fn) {
    fn();
  };
  HermesInternal.enablePromiseRejectionTracker({
    whitelist: [{[Symbol.hasInstance]: (reason) => reason !== 'filtered'}],
    onUnhandled: function (id, reason, promise) {
      print('K unhandled', id, reason);
      if (reason === 'handle at once') promise.catch(function () {});
    },
    onHandled: function (id, reason) {
      print('K handled', id, reason);
    },
  });
  var p = Promise.reject('handle at once');
  var p2 = Promise.reject('handle later');
  var p3 = Promise.reject('filtered');
  setTimeout = originalSetTimeout;
  // CHECK-NEXT: K unhandled 0 handle at once
  // CHECK-NEXT: K handled 0 handle at once
  // CHECK-NEXT: K unhandled 1 handle later
  p.catch(function () {});
  p2.catch(function () {});
  // CHECK-NEXT: K handled 1 handle later
  p3.catch(function (reason) {
    print('caught', reason);
  });
  // CHECK-NEXT: caught filtered
  later(testThrowingReason);
}

// If the tracker cannot test the reason, a handler must still work.
function testThrowingReason() {
  enableTracker('L', true);
  var revocable = Proxy.revocable({}, {});
  revocable.revoke();
  var reject;
  var p = new Promise(function (_, r) {
    reject = r;
  });
  try {
    reject(revocable.proxy);
  } catch (e) {
    print('reject threw', e.name);
  }
  // CHECK-NEXT: reject threw TypeError
  p.catch(function (e) {
    print('caught the proxy', e === revocable.proxy);
  });
  // CHECK-NEXT: caught the proxy true
  later(testNoCallbacks);
}

// Without callbacks, the tracker writes to console.warn, which the shell lacks.
function testNoCallbacks() {
  console.warn = print;
  HermesInternal.enablePromiseRejectionTracker({allRejections: true});
  var p = Promise.reject('no callbacks');
  later(function () {
    // CHECK-NEXT: Possible Unhandled Promise Rejection (id: 0):
    // CHECK-NEXT:   no callbacks
    p.catch(function () {});
    // CHECK-NEXT: Promise Rejection Handled (id: 0):
    // CHECK-NEXT:   This means you can ignore any previous messages of the form "Possible Unhandled Promise Rejection" with id 0.
    print('end');
    // CHECK-NEXT: end
  });
}
