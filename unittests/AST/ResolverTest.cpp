/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "../Parser/DiagContext.h"
#include "hermes/Parser/JSParser.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Sema/SemResolve.h"

#include "gtest/gtest.h"

using namespace hermes;
using namespace hermes::parser;

namespace {

/// Left side of assignment must be an LValue.
TEST(ResolverTest, TestBadAssignmentLValue) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "a + 1 = 10;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(sema::resolveAST(ctx, semCtx, *parsed));
  EXPECT_EQ(1, diag.getErrCount());
}

/// For-in control expression must be an LValue.
TEST(ResolverTest, TestBadForLValue) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "for(a + 1 in x);");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  EXPECT_EQ(1, diag.getErrCount());
}

/// Test an anonymous break outside of a loop.
TEST(ResolverTest, UnnamedBreakLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "break; for(;;) break; break;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(2, diag.getErrCountClear());
}

/// Test an anonymous continue outside of a loop.
TEST(ResolverTest, UnnamedContinueLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "continue;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(1, diag.getErrCountClear());
}

/// Test an anonymous continue outside of a loop.
TEST(ResolverTest, ContinueInASwitchTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "switch(1) { case 1: continue; }");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(1, diag.getErrCountClear());
}

/// Test a continue with a block label.
TEST(ResolverTest, ContinueWithBlockLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "label1: { continue label1; }");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(1, diag.getErrCountClear());
}

/// Test that multiple labels are correctly attached to the same statement.
TEST(ResolverTest, ChainedNamedLabelsTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(
      ctx,
      "label1: label2: label3: for(;;) { continue label1; continue "
      "label2; continue label3; }");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_TRUE(resolveAST(ctx, semCtx, *parsed));
}

/// Duplicated label in the scope of the previous one.
TEST(ResolverTest, DuplicateNamedLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(
      ctx,
      "label1: { label1: ; }\n"
      "label2: label2: ;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(2, diag.getErrCountClear());
}

TEST(ResolverTest, CorrectDuplicateNamedLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(
      ctx, "label1: { break label1; } label1: for(;;) break label1;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(resolveAST(ctx, semCtx, *parsed));
}

TEST(ResolverTest, ScopeNamedLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "label1: ; for(;;) break label1;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(1, diag.getErrCountClear());
}

TEST(ResolverTest, NamedBreakLabelTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(
      ctx, "break exitLoop; exitLoop: for(;;) break exitLoop; break exitLoop;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  ASSERT_FALSE(resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(2, diag.getErrCountClear());
}

void assertFunctionLikeSourceVisibility(
    llvh::Optional<ESTree::FunctionLikeNode *> funcLikeNode,
    SourceVisibility sourceVisibility) {
  ASSERT_TRUE(funcLikeNode.hasValue());
  ASSERT_EQ(
      (*funcLikeNode)->getSemInfo()->customDirectives.sourceVisibility,
      sourceVisibility);
}

void assertFirstNodeAsFunctionLikeWithSourceVisibility(
    llvh::Optional<ESTree::ProgramNode *> parsed,
    SourceVisibility sourceVisibility) {
  ASSERT_TRUE(parsed.hasValue());
  auto *programNode = llvh::cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(llvh::isa<ESTree::FunctionLikeNode>(programNode->_body.front()));
  auto *funcLikeNode =
      llvh::cast<ESTree::FunctionLikeNode>(&programNode->_body.front());

  ASSERT_EQ(
      funcLikeNode->getSemInfo()->customDirectives.sourceVisibility,
      sourceVisibility);
}

void assertSecondNodeAsFunctionLikeWithSourceVisibility(
    llvh::Optional<ESTree::ProgramNode *> parsed,
    SourceVisibility sourceVisibility) {
  ASSERT_TRUE(parsed.hasValue());
  auto *programNode = llvh::cast<ESTree::ProgramNode>(parsed.getValue());
  auto it = programNode->_body.begin();
  // Step to the 2nd node.
  it++;
  ASSERT_TRUE(llvh::isa<ESTree::FunctionLikeNode>(*it));
  auto *funcLikeNode = llvh::cast<ESTree::FunctionLikeNode>(it);

  ASSERT_EQ(
      funcLikeNode->getSemInfo()->customDirectives.sourceVisibility,
      sourceVisibility);
}

TEST(ResolverTest, SourceVisibilityTest) {
  Context context;
  sema::SemContext semCtx(context);
  // Top-level program node.
  {
    JSParser parser(context, "");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertFunctionLikeSourceVisibility(*parsed, SourceVisibility::Default);
  }
  {
    JSParser parser(context, "'show source'");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    // source visibility is correctly updated after semantic validation.
    assertFunctionLikeSourceVisibility(*parsed, SourceVisibility::ShowSource);
  }
  // Singleton function node.
  {
    JSParser parser(context, "function func (a, b) { return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertFirstNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::Default);
  }
  {
    JSParser parser(context, "function func (a, b) { 'sensitive'; return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertFirstNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::Sensitive);
  }
  {
    JSParser parser(
        context, "function func (a, b) { 'hide source'; return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertFirstNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::HideSource);
  }
  {
    JSParser parser(
        context, "function func (a, b) { 'show source'; return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertFirstNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::ShowSource);
  }
  // Visibility is correctly restored.
  {
    JSParser parser(context, "function foo(x) { 'sensitive' }function bar(){}");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertFirstNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::Sensitive);
    assertSecondNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::Default);
  }
  // Overriding.
  {
    // ShowSource > Default
    JSParser parser(
        context, "'show source'; function func (a, b) { return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertSecondNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::ShowSource);
  }
  {
    // HideSource > ShowSource
    JSParser parser(
        context,
        "'show source'; function func (a, b) { 'hide source'; return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertSecondNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::HideSource);
  }
  {
    // ShowSource < HideSource
    JSParser parser(
        context,
        "'hide source'; function func (a, b) { 'show source'; return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertSecondNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::HideSource);
  }
  {
    // Sensitive > HideSource
    JSParser parser(
        context,
        "'hide source'; function func (a, b) { 'sensitive'; return 10 }");
    auto parsed = parser.parse();
    resolveAST(context, semCtx, *parsed);
    assertSecondNodeAsFunctionLikeWithSourceVisibility(
        parsed, SourceVisibility::Sensitive);
  }
}

/// In CommonJS mode, as hermes-parser resolves every program, lexical
/// declarations may be named like restricted globals.
TEST(ResolverTest, RestrictedGlobalNameInCJSModeTest) {
  Context ctx;
  ctx.setUseCJSModules(true);
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "let Infinity; const NaN = 1; class undefined {}");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  EXPECT_TRUE(sema::resolveASTForParser(ctx, semCtx, *parsed));
  EXPECT_EQ(0, diag.getErrCount());
}

/// In a script, a lexical declaration named like a restricted global is an
/// error.
TEST(ResolverTest, RestrictedGlobalNameInScriptTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  JSParser parser(ctx, "let Infinity;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  EXPECT_FALSE(sema::resolveASTForParser(ctx, semCtx, *parsed));
  EXPECT_EQ(1, diag.getErrCount());
}

#ifdef HERMES_ENABLE_DIRECT_BCGEN

/// Find a Decl by name in \p scope, or nullptr if absent.
sema::Decl *findDeclInScope(
    const sema::LexicalScope *scope,
    llvh::StringRef name) {
  for (sema::Decl *decl : scope->decls) {
    if (decl->name.str() == name) {
      return decl;
    }
  }
  return nullptr;
}

TEST(ResolverTest, CaptureBitsAndHasCapturedDeclTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  const char *src = R"(
    var globalVar = 1;
    function noCapture(p) {
      var a = p + globalVar;
      {
        let sibling = a + 1;
        return sibling;
      }
    }
    function oneLevel(p1, p2) {
      var capturedVar = p1;
      var uncapturedVar = p2;
      function inner() {
        return capturedVar + p1 + globalVar;
      }
      return inner() + uncapturedVar;
    }
    function twoLevel() {
      let deep = 42;
      function mid() {
        var midLocal = 1;
        return () => deep + midLocal;
      }
      function midUncaptured() {
        var own = 2;
        return () => deep + 1;
      }
      return mid()() + midUncaptured()();
    }
    function withEval() {
      var x = 1;
      return eval("x");
    }
    function withPrivate() {
      class C {
        #priv = 1;
        getP() { return this.#priv; }
      }
      return new C().getP();
    }
  )";
  JSParser parser(ctx, src);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(sema::resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(0, diag.getErrCount());

  auto *program = *parsed;
  auto it = program->_body.begin();
  // 0: var globalVar = 1;
  ++it;
  // 1: function noCapture(p)
  auto *noCapture = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  // 2: function oneLevel(p1, p2)
  auto *oneLevel = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  // 3: function twoLevel()
  auto *twoLevel = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  // 4: function withEval()
  auto *withEval = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  // 5: function withPrivate()
  auto *withPrivate = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);

  // Global var referenced from inner functions is never marked captured.
  sema::Decl *globalVarDecl =
      findDeclInScope(semCtx.getGlobalScope(), "globalVar");
  ASSERT_NE(nullptr, globalVarDecl);
  EXPECT_FALSE(globalVarDecl->captured);

  // noCapture: local, param, and block-scoped sibling are all uncaptured.
  auto *noCaptureScope = noCapture->getSemInfo()->getFunctionBodyScope();
  EXPECT_FALSE(noCaptureScope->hasCapturedDecl);
  sema::Decl *pDecl = findDeclInScope(noCaptureScope, "p");
  sema::Decl *aDecl = findDeclInScope(noCaptureScope, "a");
  ASSERT_NE(nullptr, pDecl);
  ASSERT_NE(nullptr, aDecl);
  EXPECT_FALSE(pDecl->captured);
  EXPECT_FALSE(aDecl->captured);
  ASSERT_GE(noCapture->getSemInfo()->getScopes().size(), 2u);
  auto *siblingScope = noCapture->getSemInfo()->getScopes()[1];
  sema::Decl *siblingDecl = findDeclInScope(siblingScope, "sibling");
  ASSERT_NE(nullptr, siblingDecl);
  EXPECT_FALSE(siblingDecl->captured);
  EXPECT_FALSE(siblingScope->hasCapturedDecl);

  // oneLevel: p1 and capturedVar are captured; p2 and uncapturedVar are not.
  auto *oneLevelScope = oneLevel->getSemInfo()->getFunctionBodyScope();
  EXPECT_TRUE(oneLevelScope->hasCapturedDecl);
  sema::Decl *p1Decl = findDeclInScope(oneLevelScope, "p1");
  sema::Decl *p2Decl = findDeclInScope(oneLevelScope, "p2");
  sema::Decl *capturedVarDecl = findDeclInScope(oneLevelScope, "capturedVar");
  sema::Decl *uncapturedVarDecl =
      findDeclInScope(oneLevelScope, "uncapturedVar");
  ASSERT_NE(nullptr, p1Decl);
  ASSERT_NE(nullptr, p2Decl);
  ASSERT_NE(nullptr, capturedVarDecl);
  ASSERT_NE(nullptr, uncapturedVarDecl);
  EXPECT_TRUE(p1Decl->captured);
  EXPECT_FALSE(p2Decl->captured);
  EXPECT_TRUE(capturedVarDecl->captured);
  EXPECT_FALSE(uncapturedVarDecl->captured);

  // twoLevel: deep is captured across 2 levels by inner arrows; midUncaptured's
  // own local stays uncaptured and its scope has hasCapturedDecl == false.
  auto *twoLevelScope = twoLevel->getSemInfo()->getFunctionBodyScope();
  EXPECT_TRUE(twoLevelScope->hasCapturedDecl);
  sema::Decl *deepDecl = findDeclInScope(twoLevelScope, "deep");
  ASSERT_NE(nullptr, deepDecl);
  EXPECT_TRUE(deepDecl->captured);
  ASSERT_EQ(2u, twoLevelScope->hoistedFunctions.size());
  auto *midScope =
      twoLevelScope->hoistedFunctions[0]->getSemInfo()->getFunctionBodyScope();
  auto *midUncapturedScope =
      twoLevelScope->hoistedFunctions[1]->getSemInfo()->getFunctionBodyScope();
  sema::Decl *midLocalDecl = findDeclInScope(midScope, "midLocal");
  sema::Decl *ownDecl = findDeclInScope(midUncapturedScope, "own");
  ASSERT_NE(nullptr, midLocalDecl);
  ASSERT_NE(nullptr, ownDecl);
  EXPECT_TRUE(midLocalDecl->captured);
  EXPECT_TRUE(midScope->hasCapturedDecl);
  EXPECT_FALSE(ownDecl->captured);
  EXPECT_FALSE(midUncapturedScope->hasCapturedDecl);

  // withEval: registerLocalEval sets hasCapturedDecl alongside localEval.
  auto *withEvalScope = withEval->getSemInfo()->getFunctionBodyScope();
  EXPECT_TRUE(withEvalScope->localEval);
  EXPECT_TRUE(withEvalScope->hasCapturedDecl);

  // withPrivate: private field #priv captured by method getP().
  bool foundPriv = false;
  for (sema::LexicalScope *sc : withPrivate->getSemInfo()->getScopes()) {
    if (sema::Decl *privDecl = findDeclInScope(sc, "#priv")) {
      foundPriv = true;
      EXPECT_TRUE(privDecl->captured);
      EXPECT_TRUE(sc->hasCapturedDecl);
    }
  }
  EXPECT_TRUE(foundPriv);
}

TEST(ResolverTest, HasLazyChildrenTest) {
  Context ctx;
  ctx.setLazyCompilation(true);
  ctx.setPreemptiveFunctionCompilationThreshold(0);
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);

  // Expression-body arrows have no block body to skip during LazyParse, so
  // `outer` is parsed eagerly while its nested `lazyChild` has a real lazy
  // body. This exercises propagation to both parent (`outer`) and grandparent
  // (`program`), while leaf functions remain false.
  const char *src = R"(
    var outer = () => (function lazyChild() {
      return 1;
    });
    var eagerLeaf = () => 2;
  )";
  uint32_t bufId = ctx.getSourceErrorManager().addNewSourceBuffer(
      llvh::MemoryBuffer::getMemBuffer(src, "lazy_test.js"));
  auto preParser = JSParser::preParseBuffer(ctx, bufId);
  ASSERT_NE(nullptr, preParser);

  JSParser parser(ctx, bufId, parser::LazyParse);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(sema::resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(0, diag.getErrCount());

  auto *program = *parsed;
  auto it = program->_body.begin();
  auto *outerVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *outerArrow = llvh::cast<ESTree::ArrowFunctionExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(
          &outerVar->_declarations.front())
          ->_init);
  auto *outerBody = llvh::cast<ESTree::BlockStatementNode>(outerArrow->_body);
  ASSERT_FALSE(outerBody->isLazyFunctionBody);

  auto *retStmt =
      llvh::cast<ESTree::ReturnStatementNode>(&outerBody->_body.front());
  auto *lazyChild =
      llvh::cast<ESTree::FunctionExpressionNode>(retStmt->_argument);
  auto *lazyChildBody =
      llvh::cast<ESTree::BlockStatementNode>(lazyChild->_body);
  ASSERT_TRUE(lazyChildBody->isLazyFunctionBody);

  auto *leafVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *eagerLeaf = llvh::cast<ESTree::ArrowFunctionExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(
          &leafVar->_declarations.front())
          ->_init);
  auto *eagerLeafBody =
      llvh::cast<ESTree::BlockStatementNode>(eagerLeaf->_body);
  ASSERT_FALSE(eagerLeafBody->isLazyFunctionBody);

  // Grandparent (program) and parent (outerArrow) both get hasLazyChildren =
  // true; leaf functions (both lazyChild and eagerLeaf) stay false.
  EXPECT_TRUE(program->getSemInfo()->hasLazyChildren);
  EXPECT_TRUE(outerArrow->getSemInfo()->hasLazyChildren);
  EXPECT_FALSE(lazyChild->getSemInfo()->hasLazyChildren);
  EXPECT_FALSE(eagerLeaf->getSemInfo()->hasLazyChildren);
}

TEST(ResolverTest, HasDirectBCUnsupportedTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  const char *src = R"(
    function plain(a) { return a + 1; }
    var plainArrow = (a) => a + 1;
    function* gen() { yield 1; }
    async function asyncFn() { return 1; }
    var asyncArrow = async () => 1;
    function withClassDecl() { class C {} return C; }
    function withClassExpr() { return class {}; }
    function withPrivate() {
      class P {
        #x = 1;
        m() { return this.#x; }
      }
      return P;
    }
    function parentOfAsync() {
      async function inner() { return 1; }
      return inner;
    }
    var objWithSuper = { m() { return super.x; }, *g() {}, async a() {} };
  )";
  JSParser parser(ctx, src);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(sema::resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(0, diag.getErrCount());

  auto *program = *parsed;
  EXPECT_FALSE(program->getSemInfo()->hasDirectBCUnsupported);

  auto it = program->_body.begin();
  auto *plain = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *plainArrowVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *plainArrow = llvh::cast<ESTree::ArrowFunctionExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(
          &plainArrowVar->_declarations.front())
          ->_init);
  auto *gen = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *asyncFn = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *asyncArrowVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *asyncArrow = llvh::cast<ESTree::ArrowFunctionExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(
          &asyncArrowVar->_declarations.front())
          ->_init);
  auto *withClassDecl = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *withClassExpr = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *withPrivate = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *parentOfAsync = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *objVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *objExpr = llvh::cast<ESTree::ObjectExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(&objVar->_declarations.front())
          ->_init);
  auto propIt = objExpr->_properties.begin();
  auto *superMethod = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&*propIt++)->_value);
  auto *genMethod = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&*propIt++)->_value);
  auto *asyncMethod = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&*propIt++)->_value);

  EXPECT_FALSE(plain->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_FALSE(plainArrow->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_TRUE(gen->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_TRUE(asyncFn->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_TRUE(asyncArrow->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_FALSE(withClassDecl->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_FALSE(withClassExpr->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_FALSE(withPrivate->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_FALSE(parentOfAsync->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_FALSE(superMethod->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_TRUE(genMethod->getSemInfo()->hasDirectBCUnsupported);
  EXPECT_TRUE(asyncMethod->getSemInfo()->hasDirectBCUnsupported);
}

TEST(ResolverTest, UsesThisTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);
  const char *src = R"(
    function withThis() { return this.x; }
    function withoutThis(a) { return a + 1; }
    function outerNoThis() {
      function innerUsesThis() { return this; }
      return innerUsesThis;
    }
    var arrowThis = () => this;
    var objSuper = { m() { return super.x; } };
  )";
  JSParser parser(ctx, src);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(sema::resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(0, diag.getErrCount());

  auto *program = *parsed;
  EXPECT_FALSE(program->getSemInfo()->usesThis);

  auto it = program->_body.begin();
  auto *withThis = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *withoutThis = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *outerNoThis = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *arrowVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *arrowThis = llvh::cast<ESTree::ArrowFunctionExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(
          &arrowVar->_declarations.front())
          ->_init);
  auto *objVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *objExpr = llvh::cast<ESTree::ObjectExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(&objVar->_declarations.front())
          ->_init);
  auto *superMethod = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&objExpr->_properties.front())->_value);

  EXPECT_TRUE(withThis->getSemInfo()->usesThis);
  EXPECT_FALSE(withoutThis->getSemInfo()->usesThis);
  EXPECT_FALSE(outerNoThis->getSemInfo()->usesThis);
  auto *innerUsesThis =
      outerNoThis->getSemInfo()->getFunctionBodyScope()->hoistedFunctions[0];
  EXPECT_TRUE(innerUsesThis->getSemInfo()->usesThis);
  EXPECT_TRUE(arrowThis->getSemInfo()->usesThis);
  EXPECT_TRUE(superMethod->getSemInfo()->usesThis);
}

TEST(ResolverTest, MaxLoopDepthTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);

  const char *src = R"(
    function d0() { return 1; }
    function d1Seq(o, a) {
      while (0) {}
      do {} while (0);
      for (var i = 0; i < 1; ++i) {}
      for (var k in o) {}
      for (var v of a) {}
    }
    function d2() { for (;;) { while (0) {} } }
    function d3() { for (;;) { while (0) { do {} while (0); } } }
    function d4() {
      for (;;) { while (0) { do { for (var x of []) {} } while (0); } }
    }
    function dTrySwitch(v) {
      while (0) {
        try {
          switch (v) { case 1: for (;;) {} break; }
        } catch (e) {}
      }
    }
    function dOuterWithInnerFunc() {
      while (0) {
        function innerNoLoop() { return 1; }
        function innerOneLoop() { while (0) {} }
      }
    }
  )";

  JSParser parser(ctx, src);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(sema::resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(0, diag.getErrCount());

  auto *program = *parsed;
  EXPECT_EQ(0u, program->getSemInfo()->maxLoopDepth);

  auto it = program->_body.begin();
  auto *d0 = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *d1Seq = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *d2 = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *d3 = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *d4 = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *dTrySwitch = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *dOuter = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);

  EXPECT_EQ(0u, d0->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(1u, d1Seq->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(2u, d2->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(3u, d3->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(3u, d4->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(2u, dTrySwitch->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(1u, dOuter->getSemInfo()->maxLoopDepth);
  auto *dOuterBody = llvh::cast<ESTree::BlockStatementNode>(dOuter->_body);
  auto *outerWhile =
      llvh::cast<ESTree::WhileStatementNode>(&dOuterBody->_body.front());
  auto *whileBlock = llvh::cast<ESTree::BlockStatementNode>(outerWhile->_body);
  auto wbIt = whileBlock->_body.begin();
  auto *innerNoLoop = llvh::cast<ESTree::FunctionDeclarationNode>(&*wbIt++);
  auto *innerOneLoop = llvh::cast<ESTree::FunctionDeclarationNode>(&*wbIt++);
  EXPECT_EQ(0u, innerNoLoop->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(1u, innerOneLoop->getSemInfo()->maxLoopDepth);

  // Build 300 nested while loops programmatically so the test runs even when
  // JSParser caps parser recursion depth at 128 under HERMES_LIMIT_STACK_DEPTH
  // (ASan), while SemanticResolver still traverses all 300 levels.
  Context deepCtx;
  sema::SemContext deepSemCtx(deepCtx);
  DiagContext deepDiag(deepCtx);
  ESTree::Node *nestedBody = new (deepCtx) ESTree::EmptyStatementNode();
  for (int i = 0; i < 300; ++i) {
    auto *cond = new (deepCtx) ESTree::BooleanLiteralNode(false);
    nestedBody = new (deepCtx) ESTree::WhileStatementNode(nestedBody, cond);
  }
  ESTree::NodeList funcBodyStmts;
  funcBodyStmts.push_back(*nestedBody);
  auto *funcBody =
      new (deepCtx) ESTree::BlockStatementNode(std::move(funcBodyStmts), false);
  auto *fnName = new (deepCtx) ESTree::IdentifierNode(
      deepCtx.getIdentifier("d300").getUnderlyingPointer(), nullptr, false);
  ESTree::NodeList params;
  auto *d300 = new (deepCtx) ESTree::FunctionDeclarationNode(
      fnName,
      std::move(params),
      funcBody,
      nullptr,
      nullptr,
      nullptr,
      false,
      false);
  ESTree::NodeList progBody;
  progBody.push_back(*d300);
  auto *deepProgram = new (deepCtx) ESTree::ProgramNode(std::move(progBody));

  ASSERT_TRUE(sema::resolveAST(deepCtx, deepSemCtx, deepProgram));
  ASSERT_EQ(0, deepDiag.getErrCount());
  // 300 nested loops must saturate at kMaxFunctionLoopDepth (3), never wrapping
  // modulo 256 to 44.
  EXPECT_EQ(sema::kMaxFunctionLoopDepth, d300->getSemInfo()->maxLoopDepth);
  EXPECT_EQ(3u, d300->getSemInfo()->maxLoopDepth);
}

TEST(ResolverTest, UsesSuperTest) {
  Context ctx;
  sema::SemContext semCtx(ctx);
  DiagContext diag(ctx);

  const char *src = R"(
    function plainThis() { return this; }
    var obj = {
      usesSuperMethod() { return super.x; },
      usesThisOnly() { return this.x; },
      arrowUsesSuper() { return () => super.y; },
    };
    class Base {
      baseMethod() { return this; }
    }
    class Derived extends Base {
      constructor() { super(); }
      derivedSuper() { return super.baseMethod(); }
      derivedThis() { return this; }
    }
  )";

  JSParser parser(ctx, src);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(sema::resolveAST(ctx, semCtx, *parsed));
  ASSERT_EQ(0, diag.getErrCount());

  auto *program = *parsed;
  EXPECT_FALSE(program->getSemInfo()->usesSuper);

  auto it = program->_body.begin();
  auto *plainThis = llvh::cast<ESTree::FunctionDeclarationNode>(&*it++);
  auto *objVar = llvh::cast<ESTree::VariableDeclarationNode>(&*it++);
  auto *baseClass = llvh::cast<ESTree::ClassDeclarationNode>(&*it++);
  auto *derivedClass = llvh::cast<ESTree::ClassDeclarationNode>(&*it++);

  EXPECT_FALSE(plainThis->getSemInfo()->usesSuper);
  EXPECT_TRUE(plainThis->getSemInfo()->usesThis);

  auto *objExpr = llvh::cast<ESTree::ObjectExpressionNode>(
      llvh::cast<ESTree::VariableDeclaratorNode>(&objVar->_declarations.front())
          ->_init);
  auto propIt = objExpr->_properties.begin();
  auto *usesSuperMethod = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&*propIt++)->_value);
  auto *usesThisOnly = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&*propIt++)->_value);
  auto *arrowUsesSuper = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::PropertyNode>(&*propIt++)->_value);

  EXPECT_TRUE(usesSuperMethod->getSemInfo()->usesSuper);
  EXPECT_TRUE(usesSuperMethod->getSemInfo()->usesThis);
  EXPECT_FALSE(usesThisOnly->getSemInfo()->usesSuper);
  EXPECT_TRUE(usesThisOnly->getSemInfo()->usesThis);
  EXPECT_FALSE(arrowUsesSuper->getSemInfo()->usesSuper);
  EXPECT_TRUE(arrowUsesSuper->getSemInfo()->containsArrowFunctions);

  auto *arrowBlock =
      llvh::cast<ESTree::BlockStatementNode>(arrowUsesSuper->_body);
  auto *arrowRet =
      llvh::cast<ESTree::ReturnStatementNode>(&arrowBlock->_body.front());
  auto *innerArrow =
      llvh::cast<ESTree::ArrowFunctionExpressionNode>(arrowRet->_argument);
  EXPECT_TRUE(innerArrow->getSemInfo()->usesSuper);

  auto *baseBody = llvh::cast<ESTree::ClassBodyNode>(baseClass->_body);
  auto *baseMethod = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::MethodDefinitionNode>(&baseBody->_body.front())
          ->_value);
  EXPECT_FALSE(baseMethod->getSemInfo()->usesSuper);
  EXPECT_TRUE(baseMethod->getSemInfo()->usesThis);

  auto *derivedBody = llvh::cast<ESTree::ClassBodyNode>(derivedClass->_body);
  auto mIt = derivedBody->_body.begin();
  auto *derivedCtor = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::MethodDefinitionNode>(&*mIt++)->_value);
  auto *derivedSuper = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::MethodDefinitionNode>(&*mIt++)->_value);
  auto *derivedThis = llvh::cast<ESTree::FunctionExpressionNode>(
      llvh::cast<ESTree::MethodDefinitionNode>(&*mIt++)->_value);

  EXPECT_TRUE(derivedCtor->getSemInfo()->usesSuper);
  EXPECT_TRUE(derivedSuper->getSemInfo()->usesSuper);
  EXPECT_FALSE(derivedThis->getSemInfo()->usesSuper);
  EXPECT_TRUE(derivedThis->getSemInfo()->usesThis);
}

#endif // HERMES_ENABLE_DIRECT_BCGEN

} // anonymous namespace
