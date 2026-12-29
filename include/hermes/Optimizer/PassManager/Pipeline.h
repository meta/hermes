/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_OPTIMIZER_PASSMANAGER_PIPELINE_H
#define HERMES_OPTIMIZER_PASSMANAGER_PIPELINE_H

#include "hermes/IR/IR.h"

#include <string>
#include <vector>

namespace hermes {
class Module;

/// Run the optimization passes named in \p Opts, in this order. Generators are
/// lowered before the first pass that is not known to support them, even if
/// \p Opts lists LowerGeneratorFunction later or not at all.
/// \return false if a name is unknown, without running anything.
bool runCustomOptimizationPasses(
    Module &M,
    const std::vector<std::string> &Opts);

/// Run optimization passes corresponding to -O3
void runFullOptimizationPasses(Module &M);

/// Run optimization passes corresponding to -O4
void runOptimizationPassesToFixedPoint(Module &M);

/// Run optimization passes corresponding to -Og
void runDebugOptimizationPasses(Module &M);

/// Run optimization passes corresponding to -O0
void runNoOptimizationPasses(Module &M);

/// Run optimization passes for the native backend.
void runNativeBackendOptimizationPasses(Module &M);

} // namespace hermes

#endif // HERMES_OPTIMIZER_PASSMANAGER_PIPELINE_H
