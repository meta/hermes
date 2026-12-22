/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_IRGEN_IRGEN_H
#define HERMES_IRGEN_IRGEN_H

#include "hermes/AST/Context.h"
#include "hermes/AST/ESTree.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"

#include "llvh/ADT/SmallVector.h"

#include <vector>

namespace hermes {

using DeclarationFileListTy = std::vector<ESTree::ProgramNode *>;

namespace sema {
class SemContext;
}

namespace flow {
class FlowContext;
}

/// Lowers an ESTree program into Hermes IR in \p M.
void generateIRFromESTree(
    Module *M,
    sema::SemContext &semCtx,
    flow::FlowContext &flowContext,
    ESTree::NodePtr node,
    llvh::StringRef topLevelFunctionName = "global");

/// Lowers an ESTree program into Hermes IR in \p M.
void generateIRFromESTree(
    Module *M,
    sema::SemContext &semCtx,
    ESTree::NodePtr node,
    llvh::StringRef topLevelFunctionName = "global");

/// Lowers an ESTree program into Hermes IR in \p M without a top-level
/// function, so that it can be used as a CommonJS module.
/// The same module can occur in any number of segments and all such copies of a
/// module are interchangeable at runtime, but the IR is not shared across them.
/// \param segmentID the ID of the segment containing this module.
/// \param id the ID assigned to the CommonJS module when added to the IR
///           (index when reading filenames for the first time).
/// \param filename the relative filename to the CommonJS module.
void generateIRForCJSModule(
    sema::SemContext &semContext,
    ESTree::FunctionExpressionNode *node,
    uint32_t segmentID,
    uint32_t id,
    llvh::StringRef filename,
    Module *M);

#ifdef HERMES_ENABLE_DIRECT_BCGEN
/// Bridged captured state supplied by DirectBCGen when compiling a nested
/// fallback function into a destination IR Module.
struct DirectFallbackCapturedState {
  Variable *thisVal = nullptr;
  Value *newTarget = nullptr;
  Variable *arguments = nullptr;
  Variable *homeObject = nullptr;
  Variable *clsConstructor = nullptr;
  Variable *clsInstElemInitFunc = nullptr;
};

/// Generate IR for a single nested fallback function from DirectBCGen into
/// \p M, seeding its enclosing bridged VariableScope and captured state.
/// Enrolls every newly created IR Function* (root + all eager/lazy nested
/// children) into \p outCreatedFuncs as IRGen creates them.
/// \return the newly generated root IR Function.
Function *generateDirectFallbackFunctionIR(
    Module *M,
    ESTree::FunctionLikeNode *node,
    sema::SemContext &semCtx,
    Identifier originalName,
    VariableScope *bridgedParentVarScope,
    const DirectFallbackCapturedState &capturedState,
    llvh::SmallVectorImpl<Function *> *outCreatedFuncs = nullptr,
    ESTree::Node *parentNode = nullptr,
    SMRange overrideSourceRange = SMRange{});
#endif

/// Generate IR for a lazy function.
/// Populates the module with any new Functions created as a result.
/// \param F the lazy function to lower, with a LazyCompilationDataInst as the
/// body.
/// \param node the AST node associated with the lazy function.
/// \param semCtx the semantic context for resolution.
/// \param outCreatedFuncs optional sink enrolled with every newly created IR
///   Function* (root + eager/lazy nested children) before returning.
/// \return the newly generated function for lazyData.
Function *generateLazyFunctionIR(
    Function *F,
    ESTree::FunctionLikeNode *node,
    sema::SemContext &semCtx
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    ,
    llvh::SmallVectorImpl<Function *> *outCreatedFuncs = nullptr
#endif
);

/// Generate IR for strict-mode local eval, in a new function.
/// Populates the module with any new Functions created as a result.
/// \param M the module to add the new Functions to.
/// \param evalDataInst contains needed information to seed irgen.
/// \param semCtx the semantic context for resolution.
/// \param bridgedStoppedVarScope optional bridged VariableScope for standalone
///   eval-root IR fallback (bypasses getLexicalScopeData on parent scope).
/// \return the newly generated function.
Function *generateEvalIR(
    Module *M,
    EvalCompilationDataInst *evalDataInst,
    ESTree::FunctionLikeNode *node,
    sema::SemContext &semCtx
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    ,
    VariableScope *bridgedStoppedVarScope = nullptr
#endif
);

} // namespace hermes

#endif
