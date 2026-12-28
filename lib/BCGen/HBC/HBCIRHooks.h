/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_HBCIRHOOKS_H
#define HERMES_BCGEN_HBC_HBCIRHOOKS_H

#include "hermes/Support/Buffer.h"
#include "hermes/Support/SourceErrorManager.h"
#include "hermes/Utils/Options.h"

#include "llvh/ADT/StringRef.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace hermes {
class Context;
class Function;
class Module;
namespace ESTree {
class ProgramNode;
} // namespace ESTree
namespace sema {
class Decl;
class FunctionInfo;
class LexicalScope;
class SemContext;
} // namespace sema
namespace hbc {
class BCProviderFromSrc;
struct CompileFlags;

namespace detail {

/// Destroy an IR Function owned by a BytecodeFunction (~BytecodeFunction).
/// Contract (Full backend): replaceAllUsesWith(nullptr), detach via
/// eraseFromCompiledFunctionsNoDestroy() or eraseFromParentNoDestroy(), then
/// Value::destroy(F). Called only when F != nullptr.
void destroyFunctionIR(Function *F);

/// \return whether an IR Function is lazy (called only when F != nullptr).
bool isFunctionIRLazy(const Function *F);

/// Reset IR Module after all BytecodeFunctions in the BytecodeModule have been
/// destroyed (BytecodeModule::~BytecodeModule clears functions_ before calling
/// this hook). Called only when M != nullptr.
void resetModuleForMoreCompilation(Module *M);

/// \return the shared AST Context owned by IR Module \p M (M != nullptr).
std::shared_ptr<Context> shareModuleContext(const Module *M);

/// \return whether IR Module \p M was compiled with lazy compilation enabled
/// (M != nullptr).
bool isModuleLazyCompilation(const Module *M);

/// \return the AST Context owned by IR Module \p M (M != nullptr).
Context *getModuleContext(Module *M);

/// Compile a parsed/resolved AST through the IR + optional optimization +
/// HBC BytecodeGenerator pipeline.
std::pair<std::unique_ptr<BCProviderFromSrc>, std::string>
createBCProviderFromSrcIR(
    const std::shared_ptr<Context> &context,
    const std::shared_ptr<sema::SemContext> &semCtx,
    ESTree::ProgramNode *program,
    SMRange parsedSourceRange,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &opts,
    const std::function<void(Module &)> &runOptimizationPasses,
    const std::function<std::string()> &getErrorString);

/// Compile a lazy IR function in \p provider at \p funcID.
void compileLazyFunctionIR(
    BCProviderFromSrc *provider,
    uint32_t funcID,
    bool &success,
    std::string &error);

/// Compile a local eval module in \p provider enclosed by IR \p
/// enclosingIRFunc (enclosingIRFunc != nullptr).
void compileEvalIR(
    std::unique_ptr<Buffer> src,
    BCProviderFromSrc *provider,
    Function *enclosingIRFunc,
    const CompileFlags &compileFlags,
    uint32_t lexicalScopeIdxInParentFunction,
    bool &success,
    std::unique_ptr<BCProviderFromSrc> &result,
    std::string &error);

/// \return the source range of IR Function \p F (F != nullptr).
SMRange getFunctionIRSourceRange(Function *F);

/// \return the sema::FunctionInfo attached to IR Function \p F via its
/// EvalCompilationDataInst, or nullptr if none exists (F != nullptr).
const sema::FunctionInfo *getFunctionIRSemInfo(Function *F);

/// \return {varScopeDepth, slotInEnv} for \p decl in \p lexScope relative to
/// \p beginLexScope using IR Variable / VariableScope metadata.
std::pair<uint32_t, uint32_t> getVariableInfoAtDepthIR(
    sema::Decl *decl,
    sema::LexicalScope *beginLexScope,
    sema::LexicalScope *lexScope);

} // namespace detail
} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_HBCIRHOOKS_H
