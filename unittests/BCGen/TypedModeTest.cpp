/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST/Context.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/Instrs.h"
#include "hermes/IRGen/IRGen.h"
#include "hermes/Parser/JSParser.h"
#include "hermes/Sema/FlowContext.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Sema/SemResolve.h"

#include "gtest/gtest.h"

using namespace hermes;

#if HERMES_PARSE_FLOW
namespace {

/// Compile a loop with a closure in a Context without block scoping.
/// \param typed whether to check the types.
/// \return the number of scopes that the global function creates.
unsigned countScopesOfLoop(bool typed) {
  auto context = std::make_shared<Context>();
  context->setParseFlow(ParseFlowSetting::ALL);
  context->setStrictMode(true);
  EXPECT_FALSE(context->getEnableES6BlockScoping());

  parser::JSParser parser(
      *context, "for (let i: number = 0; i < 2; ++i) { (): number => i; }");
  auto parsed = parser.parse();
  EXPECT_TRUE(parsed.hasValue());

  sema::SemContext semCtx{*context};
  flow::FlowContext flowContext{};
  EXPECT_TRUE(
      sema::resolveAST(
          *context, semCtx, typed ? &flowContext : nullptr, *parsed));
  EXPECT_EQ(typed, flowContext.isTyped());

  Module M{context};
  generateIRFromESTree(&M, semCtx, flowContext, *parsed);

  unsigned count = 0;
  for (BasicBlock &BB : *M.getTopLevelFunction()) {
    for (Instruction &I : BB)
      count += llvh::isa<CreateScopeInst>(&I);
  }
  return count;
}

/// Typed code has block scoping, even if the Context doesn't enable it.
TEST(TypedModeTest, AlwaysHasBlockScoping) {
  EXPECT_EQ(1u, countScopesOfLoop(/* typed */ false));
  EXPECT_EQ(2u, countScopesOfLoop(/* typed */ true));
}

} // namespace
#endif
