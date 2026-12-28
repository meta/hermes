/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/**
 * A NAPI addon for test/napi/define-properties-napi.js. Each export calls
 * napi_define_properties() with one property, except for makeClass(), which
 * calls napi_define_class(). Except for defineNormal(), the property has
 * the attributes napi_default: it is not writable, enumerable or configurable.
 * If the call fails, the export throws its exception.
 *
 * Exports:
 *   defineValue(object)      -- defines "0", given as utf8name, as the value 7
 *   defineMethod(object)     -- defines "0" as a method that returns 8
 *   defineGetter(object)     -- defines "0" with a getter that returns 9
 *   defineName(object, name) -- defines name, a string or a symbol, as the
 *                               value 7
 *   defineNormal(object, name) -- the same, but the property is writable,
 *                               enumerable and configurable
 *   makeClass()              -- returns a class whose prototype has the method
 *                               "0", which returns 8, the getter "1", which
 *                               returns 9, and the value "2", which is 7. The
 *                               class has the static property "3", also 7.
 */

#include "hermes/napi/js_native_api.h"
#include "hermes/napi/node_api.h"

/// Return a new number, \p value.
static napi_value makeNumber(napi_env env, int32_t value) {
  napi_value result;
  napi_create_int32(env, value, &result);
  return result;
}

/// The method that defineMethod() defines.
static napi_value method(napi_env env, napi_callback_info info) {
  (void)info;
  return makeNumber(env, 8);
}

/// The getter that defineGetter() defines.
static napi_value getter(napi_env env, napi_callback_info info) {
  (void)info;
  return makeNumber(env, 9);
}

/// Define \p prop on the first argument of the call \p info.
/// \return NULL. An exception is then pending if the definition failed.
static napi_value defineOnFirstArg(
    napi_env env,
    napi_callback_info info,
    napi_property_descriptor prop) {
  size_t argc = 1;
  napi_value object;
  napi_get_cb_info(env, info, &argc, &object, NULL, NULL);
  napi_status status = napi_define_properties(env, object, 1, &prop);
  if (status != napi_ok && status != napi_pending_exception)
    napi_throw_error(env, NULL, "napi_define_properties failed");
  return NULL;
}

/// defineValue(object)
static napi_value defineValue(napi_env env, napi_callback_info info) {
  napi_property_descriptor prop = {0};
  prop.utf8name = "0";
  prop.value = makeNumber(env, 7);
  prop.attributes = napi_default;
  return defineOnFirstArg(env, info, prop);
}

/// defineMethod(object)
static napi_value defineMethod(napi_env env, napi_callback_info info) {
  napi_property_descriptor prop = {0};
  prop.utf8name = "0";
  prop.method = method;
  prop.attributes = napi_default;
  return defineOnFirstArg(env, info, prop);
}

/// defineGetter(object)
static napi_value defineGetter(napi_env env, napi_callback_info info) {
  napi_property_descriptor prop = {0};
  prop.utf8name = "0";
  prop.getter = getter;
  prop.attributes = napi_default;
  return defineOnFirstArg(env, info, prop);
}

/// Define the second argument of the call \p info as the value 7.
static napi_value defineNameWithAttributes(
    napi_env env,
    napi_callback_info info,
    napi_property_attributes attributes) {
  size_t argc = 2;
  napi_value argv[2];
  napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
  napi_property_descriptor prop = {0};
  prop.name = argv[1];
  prop.value = makeNumber(env, 7);
  prop.attributes = attributes;
  return defineOnFirstArg(env, info, prop);
}

/// defineName(object, name)
static napi_value defineName(napi_env env, napi_callback_info info) {
  return defineNameWithAttributes(env, info, napi_default);
}

/// defineNormal(object, name)
static napi_value defineNormal(napi_env env, napi_callback_info info) {
  return defineNameWithAttributes(
      env,
      info,
      (napi_property_attributes)(napi_writable | napi_enumerable |
                                 napi_configurable));
}

/// The constructor of the class that makeClass() returns.
static napi_value construct(napi_env env, napi_callback_info info) {
  napi_value self;
  napi_get_cb_info(env, info, NULL, NULL, &self, NULL);
  return self;
}

/// makeClass()
static napi_value makeClass(napi_env env, napi_callback_info info) {
  (void)info;
  napi_property_descriptor props[4] = {{0}, {0}, {0}, {0}};
  props[0].utf8name = "0";
  props[0].method = method;
  props[1].utf8name = "1";
  props[1].getter = getter;
  props[2].utf8name = "2";
  props[2].value = makeNumber(env, 7);
  props[3].utf8name = "3";
  props[3].value = makeNumber(env, 7);
  props[3].attributes = napi_static;
  napi_value result = NULL;
  napi_define_class(
      env, "Indexed", NAPI_AUTO_LENGTH, construct, NULL, 4, props, &result);
  return result;
}

/// Set the property \p name of \p exports to a new function that calls \p cb.
static void exportFunction(
    napi_env env,
    napi_value exports,
    const char *name,
    napi_callback cb) {
  napi_value fn;
  napi_create_function(env, name, NAPI_AUTO_LENGTH, cb, NULL, &fn);
  napi_set_named_property(env, exports, name, fn);
}

NAPI_MODULE_INIT() {
  exportFunction(env, exports, "defineValue", defineValue);
  exportFunction(env, exports, "defineMethod", defineMethod);
  exportFunction(env, exports, "defineGetter", defineGetter);
  exportFunction(env, exports, "defineName", defineName);
  exportFunction(env, exports, "defineNormal", defineNormal);
  exportFunction(env, exports, "makeClass", makeClass);
  return exports;
}
