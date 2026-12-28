/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_DIRECTBCGEN_H
#define HERMES_BCGEN_HBC_DIRECTBCGEN_H

#include "hermes/BCGen/HBC/Bytecode.h"
#include "hermes/BCGen/HBC/DirectMeta.h"
#include "hermes/BCGen/HBC/FileAndSourceMapIdCache.h"
#include "hermes/Utils/Options.h"

#include "llvh/ADT/StringRef.h"

#include <cstdint>
#include <memory>

namespace hermes {
class Context;

namespace ESTree {
class FunctionLikeNode;
class ProgramNode;
} // namespace ESTree

namespace sema {
class SemContext;
} // namespace sema

namespace hbc {

/// Create a DirectBatchTransaction capturing \p bm's pre-batch function count,
/// literal buffer/shape table sizes, and StringSwitchImm count for lossless
/// rollback.
DirectBatchTransaction beginDirectBatchTransaction(const BytecodeModule &bm);

/// Commit a completed DirectBatchTransaction into \p bm, publishing staged
/// debug info, installing staged functions (installing lazyRootReplacement
/// last), merging sorted FunctionSourceTable entries, flushing strings, and
/// updating BCProviderFromSrc refs.
void commitDirectBatchTransaction(
    BytecodeModule &bm,
    Context &context,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    DirectBatchTransaction &tx);

/// Roll back a failed DirectBatchTransaction without leaving partial functions
/// or leaked FunctionSourceTable/DebugInfo entries in \p bm.
void rollbackDirectBatchTransaction(
    BytecodeModule &bm,
    DirectBatchTransaction &tx);

/// Remove ScopeEntry rows, declSlots, privateDecls, and primaryScopeID
/// mappings with DirectScopeID > \p scopesBefore after a rolled-back batch.
void rollbackScopeTableEntries(
    DirectScopeTable &scopeTable,
    size_t scopesBefore);

/// Compile an already-parsed, semantically resolved Program directly to a
/// BytecodeModule without constructing Hermes IR.
std::unique_ptr<BytecodeModule> generateBytecodeModuleDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::ProgramNode *program,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache);

/// Compile a single lazily parsed function directly into an existing
/// BytecodeModule, replacing \p lazyFuncID on success.
bool generateBytecodeFunctionLazyDirect(
    BytecodeModule &bm,
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::FunctionLikeNode *funcNode,
    uint32_t lazyFuncID,
    FileAndSourceMapIdCache &debugIdCache,
    const BytecodeGenerationOptions &options);

/// Compile a debugger local-eval Program directly in the lexical scope of an
/// enclosing function, producing a new BytecodeModule.
std::unique_ptr<BytecodeModule> generateBytecodeModuleForEvalDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &evalSemCtx,
    ESTree::ProgramNode *program,
    const DirectFunctionMeta &enclosingEvalMeta,
    uint32_t lexicalScopeIdxInParentFunction,
    DirectScopeID stoppedDirectScopeID,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache);

/// Process-wide relaxed atomic counters recording DirectBCGen normal->wide
/// retries for tests.
struct DirectBatchStats {
  uint64_t ordinaryWideRetries = 0;
  uint64_t outerWideRetries = 0;
  uint64_t innerWideRetries = 0;
};

/// Reset all DirectBatchStats counters to zero.
void resetDirectBatchStatsForTest();

/// \return a snapshot of DirectBatchStats counters.
DirectBatchStats getDirectBatchStatsForTest();

/// Increment the ordinary-function normal->wide retry counter.
void recordDirectOrdinaryWideRetry();

/// Increment the generator/async outer normal->wide retry counter.
void recordDirectOuterWideRetry();

/// Increment the generator/async inner normal->wide retry counter.
void recordDirectInnerWideRetry();

} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_DIRECTBCGEN_H
