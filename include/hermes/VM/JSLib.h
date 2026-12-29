/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// JavaScript standard library implementation.
//===----------------------------------------------------------------------===//
#ifndef HERMES_VM_JSLIB_H
#define HERMES_VM_JSLIB_H

#include "hermes/Support/ScopeChain.h"
#include "hermes/VM/CallResult.h"
#include "hermes/VM/Domain.h"
#include "hermes/VM/Handle.h"
#include "hermes/VM/HermesValue.h"

#include <memory>

namespace hermes {
namespace vm {

// External forward declarations.
class Runtime;
class JSArray;
class JSObject;
class HiddenClass;
struct JSLibStorage;

/// Flags controlling the initialization of the global object.
class JSLibFlags {
 public:
  /// If true, the HermesInternal object will be populated, otherwise it will be
  /// empty.
  bool enableHermesInternal = true;
  bool enableHermesInternalTestMethods = false;
};

void initGlobalObject(Runtime &runtime, const JSLibFlags &jsLibFlags);

/// Define the properties of \p unscopables, which is the lazy object
/// Array.prototype[Symbol.unscopables], and make it an ordinary object.
void defineArrayUnscopablesProperties(
    Runtime &runtime,
    Handle<JSObject> unscopables);

/// Populate the builtin function entries in builtins using the corresponding
/// \c BuiltinMethod::xxx index.
void createHermesBuiltins(Runtime &runtime);

std::unique_ptr<JSLibStorage> createJSLibStorage();

/// eval() entry point. Evaluate the given source \p utf8code within the given
/// \p environment. If a local eval is desired, then both codeBlock and
/// lexicalScope must be set.
/// \p strictCaller if true, the compiled code will be in strict mode.
/// \p thisArg is the initial "this" value of the function being evaluated.
/// \p new.target is the initial "new.target" value of the function being
/// evaluated.
/// If \p singleFunction is set, require that the output be only a
/// single function.
/// \p lexicalScopeIdxInParentFunction the lexical scope to perform the eval in.
/// None if performing a non-direct eval.
/// \p directScopeID the physical DirectScopeID for DirectBCGen functions
/// (0 / kInvalidDirectScopeID for IR-compiled functions or global eval).
/// \return the result of evaluation.
CallResult<HermesValue> evalInEnvironment(
    Runtime &runtime,
    llvh::StringRef utf8code,
    bool strictCaller,
    Handle<Environment> environment,
    const CodeBlock *codeBlock,
    Handle<> thisArg,
    Handle<> newTarget,
    bool singleFunction,
    OptValue<uint32_t> lexicalScopeIdxInParentFunction,
    uint32_t directScopeID);

/// If the target CJS module is not initialized, execute it.
/// \param context the RequireContext to pass through the require.
///        If null, use a fast require instead of the slow path.
/// \return the resultant module.exports object.
CallResult<HermesValue> runRequireCall(
    Runtime &runtime,
    Handle<RequireContext> context,
    Handle<Domain> domain,
    uint32_t cjsModuleOffset);

/// The [[ThrowTypeError]] internal function.
CallResult<HermesValue> throwTypeError(void *, Runtime &runtime);

enum class TypeErrorKind {
  RestrictedProperty,
  InvalidDynamicRequire,
  // change this if more errors are added
  NumKinds
};

/// Check for the fast path for array methods that can be optimized when
/// running on an extensible ordinary JSArray with the standard HiddenClass
/// ('length' hasn't been modified) with no accessors or indexed properties in
/// bounds in the prototype chain. The object must also have indexed storage
/// that starts at 0 and ends at the length of the array.
///
/// \param arr the array to check for fast pathing.
/// \param arrayClass Optional: the default HiddenClass of an array. If set,
///   check that arr has this hidden class. This is a very fast (but
///   restrictive) way to check whether ".length" has been changed to be
///   read-only. If the caller doesn't care, or has already checked, this can
///   be nullptr.
/// \param len the length of \p arr.
///
/// \return whether we can use the fast path for Array methods on \p arr.
bool arrayFastPathCheck(
    Runtime &runtime,
    Handle<JSArray> arr,
    Handle<HiddenClass> arrayClass,
    uint32_t len);

/// Typed-language Object.keys/values/entries. Return a new FastArray with
/// prototype \p prototype containing the enumerable own string-keyed property
/// names of \p obj, their values, or [key, value] tuple objects.
/// Typed objects and FastArrays are read directly; other objects (proxies,
/// host objects, accessors, indexed storage) use the generic enumeration.
/// @{
CallResult<HermesValue> objectKeysFastArray(
    Runtime &runtime,
    Handle<JSObject> obj,
    Handle<JSObject> prototype);
CallResult<HermesValue> objectValuesFastArray(
    Runtime &runtime,
    Handle<JSObject> obj,
    Handle<JSObject> prototype);
CallResult<HermesValue> objectEntriesFastArray(
    Runtime &runtime,
    Handle<JSObject> obj,
    Handle<JSObject> prototype);
/// @}

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_JSLIB_H
