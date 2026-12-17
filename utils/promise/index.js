// @nolint
// This file is used to generate InternalBytecode/Promise.js
// See InternalBytecode/README.md for more details.

const Promise = require('promise/setimmediate/es6-extensions');

require('promise/setimmediate/finally');

// expose Promise to global.
globalThis.Promise = Promise;

// register the JavaScript implemented `enable` function into
// the Hermes' internal promise rejection tracker.
const rejectionTracking = require('promise/setimmediate/rejection-tracking');
function enableHook(options = {}) {
  options = options || {};
  rejectionTracking.disable();
  // Integrator callbacks must not throw. They run synchronously inside
  // promise rejection and handler registration, and throwing can
  // interrupt those operations.
  const {onReject, onHandle} = options;
  if (typeof onReject === 'function' && typeof onHandle === 'function') {
    const pending = new WeakSet();
    // These private fields are from the pinned npm package's
    // promise/setimmediate/core, not the checked-in runtime bundle.
    Promise._B = function (promise) {
      if (promise._y === 2 && pending.delete(promise)) {
        onHandle(promise);
      }
    };
    Promise._C = function (promise, reason) {
      if (promise._x === 0) {
        pending.add(promise);
        onReject(promise, reason);
      }
    };
    return;
  }
  rejectionTracking.enable(options);
}
HermesInternal?.setPromiseRejectionTrackingHook?.(enableHook);
