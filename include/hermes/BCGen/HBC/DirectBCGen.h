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
#include "hermes/IR/IR.h"
#include "hermes/IRGen/IRGen.h"
#include "hermes/Utils/Options.h"

#include "llvh/ADT/Optional.h"
#include "llvh/ADT/StringRef.h"

#include <cstdint>
#include <memory>

namespace hermes {
class Context;
class Module;
class VariableScope;

namespace ESTree {
class FunctionLikeNode;
class ProgramNode;
} // namespace ESTree

namespace sema {
class SemContext;
} // namespace sema

namespace hbc {

/// \return true if \p funcNode's own body (stopping at nested
/// FunctionLikeNode boundaries) uses only constructs supported by DirectBCGen.
/// Nested unsupported functions are handled via per-function IR fallback.
bool isDirectBCFunctionSupported(ESTree::FunctionLikeNode *funcNode);

/// Materialize stub IR VariableScopes in \p destMod's DirectBridgeCache for
/// \p scopeID (and its parentID ancestor chain across parentTable links),
/// bridge global declarations from \p semCtx, and map \p capturedState slots
/// into \p outCaptured.
/// \param ownerScopeTable when non-null, pins each newly created bridged
///   VariableScope and records {&destMod, entryTable, entry->id, vs} on
///   ownerScopeTable->ownedBridgeScopes (including bridged ancestor entries)
///   for deterministic teardown & rollback; when null (standalone evalMod with
///   no DirectScopeTable), bridged scopes die wholesale with \p destMod.
/// \return the bridged VariableScope* for \p scopeID, or nullptr if \p scopeID
///   is kInvalidDirectScopeID.
VariableScope *buildDirectIRBridge(
    Module &destMod,
    sema::SemContext &semCtx,
    const DirectScopeTable *table,
    DirectScopeID scopeID,
    const DirectCapturedState &capturedState,
    DirectScopeTable *ownerScopeTable,
    DirectFallbackCapturedState &outCaptured);

/// Create a DirectBatchTransaction capturing \p bm's pre-batch function count,
/// literal buffer/shape table sizes, and StringSwitchImm count for lossless
/// rollback.
DirectBatchTransaction beginDirectBatchTransaction(const BytecodeModule &bm);

/// Commit a completed DirectBatchTransaction into \p bm, publishing staged
/// debug info, restoring retained IR ownership, installing staged functions
/// (installing lazyRootReplacement last), merging sorted FunctionSourceTable
/// entries, flushing strings, updating BCProviderFromSrc refs, and resetting
/// \p fallbackMod for future compilation if non-null.
void commitDirectBatchTransaction(
    BytecodeModule &bm,
    Context &context,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    Module *fallbackMod,
    DirectBatchTransaction &tx);

/// Roll back a failed DirectBatchTransaction without leaving partial functions,
/// leaked FunctionSourceTable/DebugInfo entries, or unpublished fallback IR in
/// \p bm or \p fallbackMod.
void rollbackDirectBatchTransaction(
    BytecodeModule &bm,
    Module *fallbackMod,
    DirectBatchTransaction &tx);

/// Remove ScopeEntry rows, declSlots, privateDecls, and primaryScopeID
/// mappings with DirectScopeID > \p scopesBefore after a rolled-back batch.
void rollbackScopeTableEntries(
    DirectScopeTable &scopeTable,
    size_t scopesBefore);

/// Compile an already-parsed, semantically resolved Program directly to a
/// BytecodeModule without constructing Hermes IR (falling back per-function to
/// IR only for constructs that require IR lowering or test-forced fallback).
std::unique_ptr<BytecodeModule> generateBytecodeModuleDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::ProgramNode *program,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    std::shared_ptr<Module> *outFallbackModule = nullptr);

/// Compile a single lazily parsed function directly into an existing
/// BytecodeModule, replacing \p lazyFuncID on success (routing to per-function
/// IR fallback automatically if the reparsed body requires IR).
bool generateBytecodeFunctionLazyDirect(
    BytecodeModule &bm,
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::FunctionLikeNode *funcNode,
    uint32_t lazyFuncID,
    FileAndSourceMapIdCache &debugIdCache,
    const BytecodeGenerationOptions &options,
    std::shared_ptr<Module> *inOutFallbackModule = nullptr);

/// Compile a debugger local-eval Program directly in the lexical scope of an
/// enclosing function, producing a new BytecodeModule (with its own standalone
/// fallback Module if any nested function falls back to IR).
std::unique_ptr<BytecodeModule> generateBytecodeModuleForEvalDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &evalSemCtx,
    ESTree::ProgramNode *program,
    const DirectFunctionMeta &enclosingEvalMeta,
    uint32_t lexicalScopeIdxInParentFunction,
    DirectScopeID stoppedDirectScopeID,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    std::shared_ptr<Module> *outFallbackModule = nullptr);

/// Test-only routing override for generator and async functions in
/// DirectBCGen (available in both Debug and Release builds so lit tests can
/// exercise IR-bridge fallback coverage).
enum class DirectGeneratorMode : uint8_t {
  Default,
  ForceFallback,
};

/// Configure the process-wide test override for generator/async routing in
/// DirectBCGen (thread-safe relaxed atomic).
void setDirectGeneratorModeForTest(DirectGeneratorMode mode);

/// \return the active generator/async routing override.
DirectGeneratorMode getDirectGeneratorModeForTest();

/// Process-wide relaxed atomic counters recording DirectBCGen fallback
/// reservations and generator outer/inner normal->wide retries for tests.
struct DirectBatchStats {
  uint64_t fallbackReservations = 0;
  uint64_t outerWideRetries = 0;
  uint64_t innerWideRetries = 0;
};

/// Reset all DirectBatchStats counters to zero.
void resetDirectBatchStatsForTest();

/// \return a snapshot of DirectBatchStats counters.
DirectBatchStats getDirectBatchStatsForTest();

/// Increment the fallback reservation counter (called when queuing a pending IR
/// fallback root).
void recordDirectFallbackReservation();

/// Increment the generator/async outer normal->wide retry counter.
void recordDirectOuterWideRetry();

/// Increment the generator/async inner normal->wide retry counter.
void recordDirectInnerWideRetry();

#ifndef NDEBUG
/// Test-only hook forcing BytecodeModuleGenerator::generateFallbackFunctions to
/// report a deterministic encoding failure when reaching the \p rootIdx-th
/// fallback root in tx.reservedFallbackFuncIDs (in emission order).
void setFailOnFallbackRootIndexForTest(llvh::Optional<uint32_t> rootIdx);

/// \return the currently configured test failure fallback root index, if any.
llvh::Optional<uint32_t> getFailOnFallbackRootIndexForTest();
#endif

} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_DIRECTBCGEN_H
