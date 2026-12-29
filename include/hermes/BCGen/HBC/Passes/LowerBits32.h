/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_PASSES_LOWERBITS32_H
#define HERMES_BCGEN_HBC_PASSES_LOWERBITS32_H

namespace hermes {
class Pass;
namespace hbc {

/// Create a pass that replaces raw integers with numbers, because HBC has no
/// instructions for them. It has to run before all other passes of the
/// lowering. Afterwards the module has no raw integers
/// (Module::hasRawIntegers()).
Pass *createLowerBits32();

} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_PASSES_LOWERBITS32_H
