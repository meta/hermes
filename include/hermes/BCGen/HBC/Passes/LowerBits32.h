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

/// Create a pass that replaces raw integers with numbers, for bytecode that
/// cannot have them. It has to run before all other passes of the lowering.
/// Afterwards the module has no raw integers (Module::hasRawIntegers()).
Pass *createLowerBits32();

/// Create a pass that keeps raw integers, and replaces only the operations on
/// them that have no bytecode instruction. It has to run after
/// LowerGeneratorFunction, and before LowerCondBranch, which is needed for the
/// comparisons.
Pass *createLegalizeBits32();

} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_PASSES_LOWERBITS32_H
