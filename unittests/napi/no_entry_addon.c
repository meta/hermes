/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/**
 * A shared library that is not a NAPI addon: it neither exports
 * napi_register_module_v1 nor registers a module.
 */

int napiNoEntryAddonValue = 1;
