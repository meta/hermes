/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// Direct-only implementation of HBC IR backend hooks. Linked into
/// hermesHBCBackendDirect / HermesCompilerDirect so runtime builds compile JS
/// natively via DirectBCGen without linking IR, IRGen, Optimizer, or
/// BytecodeGenerator.
//===----------------------------------------------------------------------===//

#ifdef HERMES_ENABLE_DIRECT_BCGEN

#include "HBCIRHooks.h"

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/Support/ErrorHandling.h"

#include <cassert>

namespace hermes {
namespace hbc {

bool hasIRCompiler() {
  return false;
}

void fullOptimizationPipeline(Module &) {
  hermes_fatal(
      "IR optimization pipeline is not available in Direct-only build");
}

namespace detail {

void destroyFunctionIR(Function *F) {
  (void)F;
  assert(!F && "Direct-only build cannot hold IR Function");
}

bool isFunctionIRLazy(const Function *F) {
  (void)F;
  assert(!F && "Direct-only build cannot hold IR Function");
  return false;
}

void resetModuleForMoreCompilation(Module *M) {
  (void)M;
  assert(!M && "Direct-only build cannot hold IR Module");
}

std::shared_ptr<Context> shareModuleContext(const Module *M) {
  (void)M;
  assert(!M && "Direct-only build cannot hold IR Module");
  return nullptr;
}

bool isModuleLazyCompilation(const Module *M) {
  (void)M;
  assert(!M && "Direct-only build cannot hold IR Module");
  return false;
}

Context *getModuleContext(Module *M) {
  (void)M;
  assert(!M && "Direct-only build cannot hold IR Module");
  return nullptr;
}

std::pair<std::unique_ptr<BCProviderFromSrc>, std::string>
createBCProviderFromSrcIR(
    const std::shared_ptr<Context> &,
    const std::shared_ptr<sema::SemContext> &,
    ESTree::ProgramNode *,
    SMRange,
    llvh::StringRef,
    const BytecodeGenerationOptions &,
    const std::function<void(Module &)> &,
    const std::function<std::string()> &) {
  return {nullptr, "IR compiler is not available in Direct-only build"};
}

void compileLazyFunctionIR(
    BCProviderFromSrc *,
    uint32_t,
    bool &success,
    std::string &error) {
  success = false;
  error = "IR compiler is not available in Direct-only build";
}

void compileEvalIR(
    std::unique_ptr<Buffer>,
    BCProviderFromSrc *,
    Function *enclosingIRFunc,
    const CompileFlags &,
    uint32_t,
    bool &success,
    std::unique_ptr<BCProviderFromSrc> &,
    std::string &error) {
  (void)enclosingIRFunc;
  assert(!enclosingIRFunc && "Direct-only build cannot hold IR Function");
  success = false;
  error = "IR compiler is not available in Direct-only build";
}

SMRange getFunctionIRSourceRange(Function *F) {
  (void)F;
  assert(!F && "Direct-only build cannot hold IR Function");
  return SMRange{};
}

const sema::FunctionInfo *getFunctionIRSemInfo(Function *F) {
  (void)F;
  assert(!F && "Direct-only build cannot hold IR Function");
  return nullptr;
}

std::pair<uint32_t, uint32_t> getVariableInfoAtDepthIR(
    sema::Decl *,
    sema::LexicalScope *,
    sema::LexicalScope *) {
  hermes_fatal("IR compiler is not available in Direct-only build");
}

} // namespace detail
} // namespace hbc
} // namespace hermes

#endif // HERMES_ENABLE_DIRECT_BCGEN
