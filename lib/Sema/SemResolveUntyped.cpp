/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/SemResolve.h"

#include "SemanticResolver.h"
#include "hermes/AST/ESTree.h"
#include "hermes/Support/PerfSection.h"

namespace hermes {
namespace sema {

bool resolveAST(
    Context &astContext,
    SemContext &semCtx,
    ESTree::ProgramNode *root,
    const DeclarationFileListTy &ambientDecls) {
  PerfSection validation("Resolving JavaScript global AST");
  SemanticResolver resolver{
      astContext,
      semCtx,
      &ambientDecls,
      /* saveDecls */ nullptr,
      /* compile */ true,
      /* typed */ false};
  return resolver.run(root);
}

bool resolveASTLazy(
    Context &astContext,
    SemContext &semCtx,
    ESTree::FunctionLikeNode *root,
    FunctionInfo *semInfo,
    bool parentHadSuperBinding) {
  PerfSection validation("Resolving JavaScript lazy AST");
  SemanticResolver resolver{
      astContext,
      semCtx,
      /* ambientDecls */ nullptr,
      /* saveDecls */ nullptr,
      /* compile */ true};
  return resolver.runLazy(root, semInfo, parentHadSuperBinding);
}

bool resolveASTInScope(
    Context &astContext,
    SemContext &semCtx,
    ESTree::ProgramNode *root,
    FunctionInfo *semInfo,
    bool parentHadSuperBinding) {
  PerfSection validation("Resolving JavaScript AST");
  SemanticResolver resolver{
      astContext,
      semCtx,
      /* ambientDecls */ nullptr,
      /* saveDecls */ nullptr,
      /* compile */ true};
  return resolver.runInScope(root, semInfo, parentHadSuperBinding);
}

bool resolveASTForParser(
    Context &astContext,
    SemContext &semCtx,
    ESTree::Node *root) {
  SemanticResolver resolver{
      astContext,
      semCtx,
      /* ambientDecls */ nullptr,
      /* saveDecls */ nullptr,
      /* compile */ false};
  return resolver.run(llvh::cast<ESTree::ProgramNode>(root));
}

} // namespace sema
} // namespace hermes
