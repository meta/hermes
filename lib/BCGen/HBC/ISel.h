/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_ISEL_H
#define HERMES_BCGEN_HBC_ISEL_H

#include "hermes/BCGen/HBC/DebugInfo.h"
#include "hermes/BCGen/HBC/FileAndSourceMapIdCache.h"

namespace hermes {

class Function;
class SourceMapGenerator;
struct BytecodeGenerationOptions;

namespace hbc {

class BytecodeFunctionGenerator;
class HVMRegisterAllocator;
#ifdef HERMES_ENABLE_DIRECT_BCGEN
struct DirectBatchTransaction;
#endif

/// Generate the bytecode stream for the function.
/// When \p tx is non-null, raw debug records are staged into \p tx without
/// mutating DebugInfoGenerator or FileAndSourceMapIdCache before commit.
void runHBCISel(
    Function *F,
    BytecodeFunctionGenerator *BCFGen,
    HVMRegisterAllocator &RA,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    ,
    uint32_t functionID = 0,
    DirectBatchTransaction *tx = nullptr
#endif
);

} // namespace hbc
} // namespace hermes

#endif
