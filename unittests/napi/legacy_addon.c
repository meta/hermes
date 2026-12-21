/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/**
 * A test NAPI addon that registers itself through the deprecated
 * napi_module_register() from a static constructor, instead of exporting
 * napi_register_module_v1. It exports exports.name = LEGACY_ADDON_NAME.
 * The build compiles it twice with different names.
 */

#include "hermes/napi/js_native_api.h"
#include "hermes/napi/node_api.h"

static napi_value init(napi_env env, napi_value exports) {
  napi_value name;
  napi_create_string_utf8(env, LEGACY_ADDON_NAME, NAPI_AUTO_LENGTH, &name);
  napi_set_named_property(env, exports, "name", name);
  return exports;
}

static napi_module legacyModule =
    {1, 0, __FILE__, init, LEGACY_ADDON_NAME, NULL, {0}};

__attribute__((constructor)) static void registerLegacyModule(void) {
  napi_module_register(&legacyModule);
}
