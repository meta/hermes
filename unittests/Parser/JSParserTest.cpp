/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Parser/JSParser.h"
#include "DiagContext.h"
#include "hermes/AST/Config.h"

#include "gtest/gtest.h"

using llvh::cast;
using llvh::dyn_cast;
using llvh::isa;

using namespace hermes::parser;
using namespace hermes;

namespace {

/// Utility for asserting the type of the first expression in a program.
[[maybe_unused]] void assertFirstExpressionType(
    llvh::Optional<ESTree::ProgramNode *> parsed,
    std::function<bool(const hermes::ESTree::NodePtr &)> isType) {
  ASSERT_TRUE(parsed.hasValue());
  auto *programNode = llvh::dyn_cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(nullptr != programNode);

  ASSERT_TRUE(
      llvh::isa<ESTree::ExpressionStatementNode>(programNode->_body.front()));
  auto *exprStmtNode = llvh::dyn_cast<ESTree::ExpressionStatementNode>(
      &programNode->_body.front());

  ASSERT_TRUE(isType(exprStmtNode->_expression));
}

TEST(JSParserTest, Function1) {
  Context context;
  JSParser parser(context, "function func (a, b) { return 10 }");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
}

TEST(JSParserTest, Function1Err) {
  Context context;
  DiagContext diag(context);
  JSParser parser(context, "function func (a+) {}");
  auto parsed = parser.parse();
  ASSERT_FALSE(parsed.hasValue());
  ASSERT_EQ(1, diag.getErrCountClear());
}

TEST(JSParserTest, TestIf) {
  Context context;

  JSParser parser(context, "var a; if (a) ++a; else --a;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
}

TEST(JSParserTest, TestWith) {
  Context context;
  JSParser parser(context, "with (x) { prop = 0; }");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto *programNode = llvh::dyn_cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(nullptr != programNode);

  ASSERT_TRUE(llvh::isa<ESTree::WithStatementNode>(programNode->_body.front()));
}

TEST(JSParserTest, TestSwitch) {
  Context context;
  JSParser parser(context, "switch (0) {case 1: break; case 2: break}");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto *programNode = llvh::dyn_cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(nullptr != programNode);

  auto *switchNode =
      llvh::dyn_cast<ESTree::SwitchStatementNode>(&programNode->_body.front());
  ASSERT_TRUE(nullptr != switchNode);
  ASSERT_EQ(2u, switchNode->_cases.size());
}

TEST(JSParserTest, TestSwitchTwoDefaults) {
  Context context;
  DiagContext diag(context);
  JSParser parser(
      context, "switch (0) {default: break; case 2: break; default: }");
  auto parsed = parser.parse();
  ASSERT_FALSE(parsed.hasValue());
}

TEST(JSParserTest, TestThrow) {
  Context context;
  JSParser parser(context, "throw 1");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto *programNode = llvh::dyn_cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(nullptr != programNode);

  ASSERT_TRUE(
      llvh::isa<ESTree::ThrowStatementNode>(programNode->_body.front()));
}

TEST(JSParserTest, TestBadThrowNewLine) {
  Context context;
  DiagContext diag(context);
  JSParser parser(context, "throw\n1;");
  auto parsed = parser.parse();
  ASSERT_FALSE(parsed.hasValue());
}

TEST(JSParserTest, TestTry) {
  Context context;
  JSParser parser(context, "try {1;} catch (e) {2} finally {3}");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto *programNode = llvh::dyn_cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(nullptr != programNode);

  ASSERT_TRUE(llvh::isa<ESTree::TryStatementNode>(programNode->_body.front()));
}

TEST(JSParserTest, TestBadTry) {
  Context context;
  DiagContext diag(context);
  JSParser parser(context, "try {1;} cetch {2;}");
  auto parsed = parser.parse();
  ASSERT_FALSE(parsed.hasValue());
}

TEST(JSParserTest, TestDebugger) {
  Context context;
  JSParser parser(context, "debugger;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto *programNode = llvh::dyn_cast<ESTree::ProgramNode>(parsed.getValue());
  ASSERT_TRUE(nullptr != programNode);

  ASSERT_TRUE(
      llvh::isa<ESTree::DebuggerStatementNode>(programNode->_body.front()));
}

TEST(JSParserTest, TestDiv) {
  Context context;
  JSParser parser(
      context,
      "a / b; "
      "a + b / c; "
      "(a) / b; "
      "a /= b; "
      "a[1] / b; "
      "func().prop / b;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
}

TEST(JSParserTest, TestRegExp) {
  Context context;
  JSParser parser(
      context,
      "/aaa/; "
      "var a = /aaa/;"
      "/aaa/ / /aaa/;");
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
}

TEST(JSParserTest, TestStoredComments) {
  Context context;
  JSParser parser(context, "'hi' /* hi */");
  parser.setStoreComments(true);
  auto parsed = parser.parse();
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_EQ(1, parser.getStoredComments().size());
}

TEST(JSParserTest, TestUnterminatedBOMInDirective) {
  Context context;
  // Begin an unterminated Byte Order Mark (BOM) after the first one.
  JSParser parser(context, "\"\"\xef\xbb\xbf\xef");
  auto parsed = parser.parse();
  ASSERT_FALSE(parsed.hasValue());

  SourceErrorManager &sm = context.getSourceErrorManager();
  EXPECT_EQ(sm.getErrorCount(), 2);
}

#if HERMES_PARSE_FLOW
TEST(JSParserTest, TestAmbiguousCallFlowSyntax) {
  // In regular Flow mode, call expressions with type arguments are parsed
  Context context1;
  context1.setParseFlow(ParseFlowSetting::ALL);

  JSParser parser1(context1, "foo<T>(x)");
  auto parsed1 = parser1.parse();

  assertFirstExpressionType(
      parsed1, llvh::isa<ESTree::CallExpressionNode, hermes::ESTree::NodePtr>);

  // In unambiguous Flow mode, call expressions with type arguments are instead
  // parsed as BinaryExpressions.
  Context context2;
  context2.setParseFlow(ParseFlowSetting::UNAMBIGUOUS);

  JSParser parser2(context2, "foo<T>(x)");
  auto parsed2 = parser2.parse();

  assertFirstExpressionType(
      parsed2,
      llvh::isa<ESTree::BinaryExpressionNode, hermes::ESTree::NodePtr>);
}

TEST(JSParserTest, TestAmbiguousNewFlowSyntax) {
  // In regular Flow mode, new expressions with type arguments are parsed
  Context context1;
  context1.setParseFlow(ParseFlowSetting::ALL);

  JSParser parser1(context1, "new foo<T>(x)");
  auto parsed1 = parser1.parse();

  assertFirstExpressionType(
      parsed1, llvh::isa<ESTree::NewExpressionNode, hermes::ESTree::NodePtr>);

  // In unambiguous Flow mode, new expressions with type arguments are instead
  // parsed as BinaryExpressions.
  Context context2;
  context2.setParseFlow(ParseFlowSetting::UNAMBIGUOUS);

  JSParser parser2(context2, "new foo<T>(x)");
  auto parsed2 = parser2.parse();

  assertFirstExpressionType(
      parsed2,
      llvh::isa<ESTree::BinaryExpressionNode, hermes::ESTree::NodePtr>);
}
#endif

TEST(JSParserTest, TestStoredTokens) {
  Context context;
#if HERMES_PARSE_FLOW
  context.setParseFlow(ParseFlowSetting::ALL);
#endif
#if HERMES_PARSE_JSX
  context.setParseJSX(true);
#endif

  {
    JSParser parser(context, "1 + 2");
    parser.setStoreTokens(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto toks = parser.getStoredTokens();
    ASSERT_EQ(4, toks.size());
    EXPECT_EQ(TokenKind::numeric_literal, toks[0].getKind());
    EXPECT_EQ(TokenKind::plus, toks[1].getKind());
    EXPECT_EQ(TokenKind::numeric_literal, toks[2].getKind());
    EXPECT_EQ(TokenKind::eof, toks[3].getKind());
  }

  {
    JSParser parser(context, "async function foo() {}");
    parser.setStoreTokens(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto toks = parser.getStoredTokens();
    ASSERT_EQ(8, toks.size());
    EXPECT_EQ(TokenKind::identifier, toks[0].getKind());
    EXPECT_EQ(TokenKind::rw_function, toks[1].getKind());
    EXPECT_EQ(TokenKind::identifier, toks[2].getKind());
    EXPECT_EQ(TokenKind::l_paren, toks[3].getKind());
    EXPECT_EQ(TokenKind::r_paren, toks[4].getKind());
    EXPECT_EQ(TokenKind::l_brace, toks[5].getKind());
    EXPECT_EQ(TokenKind::r_brace, toks[6].getKind());
    EXPECT_EQ(TokenKind::eof, toks[7].getKind());
  }

  {
    // The parser looks at the token after `async`.
    JSParser parser(context, "async /* c */ x => x;");
    parser.setStoreTokens(true);
    parser.setStoreComments(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    EXPECT_EQ(6, parser.getStoredTokens().size());
    EXPECT_EQ(1, parser.getStoredComments().size());
  }

  {
    // The parser looks at the token after `let`.
    JSParser parser(context, "let / 2; for (let / 2;;);");
    parser.setStoreTokens(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto toks = parser.getStoredTokens();
    ASSERT_EQ(14, toks.size());
    EXPECT_EQ(TokenKind::identifier, toks[0].getKind());
    EXPECT_EQ(TokenKind::slash, toks[1].getKind());
    EXPECT_EQ(TokenKind::numeric_literal, toks[2].getKind());
    EXPECT_EQ(TokenKind::rw_for, toks[4].getKind());
    EXPECT_EQ(TokenKind::identifier, toks[6].getKind());
    EXPECT_EQ(TokenKind::slash, toks[7].getKind());
  }

#if HERMES_PARSE_FLOW
  {
    // The type scans `?` as one token, and then the parser scans `??`.
    JSParser parser(context, "x as T ?? y");
    parser.setStoreTokens(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto toks = parser.getStoredTokens();
    ASSERT_EQ(6, toks.size());
    EXPECT_EQ(TokenKind::identifier, toks[2].getKind());
    EXPECT_EQ(TokenKind::questionquestion, toks[3].getKind());
    EXPECT_EQ(
        2,
        toks[3].getSourceRange().End.getPointer() -
            toks[3].getSourceRange().Start.getPointer());
    EXPECT_EQ(TokenKind::identifier, toks[4].getKind());
  }
#endif

#if HERMES_PARSE_FLOW && HERMES_PARSE_JSX
  {
    JSParser parser(context, "async < 3");
    parser.setStoreTokens(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto toks = parser.getStoredTokens();
    ASSERT_EQ(4, toks.size());
    EXPECT_EQ(TokenKind::identifier, toks[0].getKind());
    EXPECT_EQ(TokenKind::less, toks[1].getKind());
    EXPECT_EQ(TokenKind::numeric_literal, toks[2].getKind());
    EXPECT_EQ(TokenKind::eof, toks[3].getKind());
  }
#endif
}

#if HERMES_PARSE_FLOW
TEST(JSParserTest, TestStoredCommentsAndTokensInSwitchCaseExclusion) {
  {
    Context context;
    context.setParseFlow(ParseFlowSetting::ALL);
    JSParser parser(
        context,
        "switch(q){case (a): T[] => 1/*keep*/, (b): U[] => (d) : c => 1;}");
    parser.setStoreComments(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto comments = parser.getStoredComments();
    ASSERT_EQ(1u, comments.size());
    EXPECT_EQ("keep", comments[0].getString());
  }
  {
    Context context;
    context.setParseFlow(ParseFlowSetting::ALL);
    JSParser parser(
        context,
        "switch(q){case (a): T[] => 1/*keep*/, (b): U[] => (d) : c => 1;}");
    parser.setStoreTokens(true);
    auto parsed = parser.parse();
    ASSERT_TRUE(parsed.hasValue());
    auto toks = parser.getStoredTokens();
    ASSERT_EQ(34u, toks.size());
    EXPECT_EQ(TokenKind::rw_switch, toks.front().getKind());
    EXPECT_EQ(TokenKind::rw_case, toks[5].getKind());
    EXPECT_EQ(TokenKind::comma, toks[15].getKind());
    EXPECT_EQ(TokenKind::colon, toks[27].getKind());
    EXPECT_EQ(TokenKind::eof, toks.back().getKind());
  }
}
#endif

/// \param body how the body of a function in \p src starts. The last one
/// counts.
/// \return what the pre-parser found out about that function.
PreParsedFunctionInfo
preParseFunction(Context &context, llvh::StringRef src, llvh::StringRef body) {
  uint32_t bufId = context.getSourceErrorManager().addNewSourceBuffer(
      llvh::MemoryBuffer::getMemBuffer(src, "lazy"));
  EXPECT_NE(nullptr, JSParser::preParseBuffer(context, bufId)) << src.str();
  const auto &functionInfo =
      context.getPreParsedBufferInfo(bufId)->functionInfo;
  auto it =
      functionInfo.find(SMLoc::getFromPointer(src.data() + src.rfind(body)));
  if (it == functionInfo.end()) {
    ADD_FAILURE() << "no function body found in " << src.str();
    return {};
  }
  return it->second;
}

/// \return whether the pre-parser found that the function with the last \p body
///   in \p src is an arrow function that might use the `arguments` of the
///   function around it.
bool lazyArrowMayUseArguments(
    Context &context,
    llvh::StringRef src,
    llvh::StringRef body = "{}") {
  return preParseFunction(context, src, body).mayUseOuterArguments;
}

TEST(JSParserTest, LazyArrowUsesArguments) {
  Context context;
  for (const char *src : {
           "(x = arguments) => {}",
           "async (x = arguments) => {}",
           "({[arguments]: x}) => {}",
           "(x = {y: arguments}) => {}",
           "(x = {arguments}) => {}",
           "(x = class extends arguments {}) => {}",
           "(x = () => arguments) => {}",
           "(x = () => { arguments; }) => {}",
           "(x = (y = arguments) => y) => {}",
           "(x = arguments, y = function() { arguments; }) => {}",
           "(x = arguments, y = function(z = arguments) { z; }) => {}",
           "(x = arguments, y = {set p(z = arguments) { z; }}) => {}",
           "(x = {set [arguments](y = arguments) { y; }}) => {}",
           "(...[x = arguments]) => {}",
       })
    EXPECT_TRUE(lazyArrowMayUseArguments(context, src)) << src;

  // In the body.
  for (const char *src : {
           "() => { return arguments; }",
           "() => { return {arguments}; }",
           "() => { return {x: arguments}; }",
           "() => { return class { [arguments]() {} }; }",
       })
    EXPECT_TRUE(lazyArrowMayUseArguments(context, src, "{ return")) << src;
}

/// If the pre-parser is wrong about these, the function around them saves its
/// `arguments` without a need. That only takes time, so other tests can't fail.
TEST(JSParserTest, LazyArrowDoesNotUseArguments) {
  Context context;
  for (const char *src : {
           "arguments => {}",
           "(arguments), (x) => {}",
           "f(arguments, (x = 1) => {})",
           "g = [arguments, () => arguments, x => {}]",
           "(x = function() { arguments; }) => {}",
           "(x = function(y = arguments) { y; }) => {}",
           "(x = {m(y = arguments) { arguments; }}) => {}",
           "(x = {get p() { arguments; }}) => {}",
           "(x = {set p(y = arguments) { arguments; }}) => {}",
           "(x = class { m(y = arguments) { arguments; } }) => {}",
       })
    EXPECT_FALSE(lazyArrowMayUseArguments(context, src)) << src;

  // The function around the arrow function is not one: Sema finds the uses in
  // it when it compiles the function.
  EXPECT_FALSE(lazyArrowMayUseArguments(
      context, "function f() { return () => arguments; }", "{ return"));
}

/// The key of a method or field is a part of the function around the class or
/// object, but the rest isn't.
TEST(JSParserTest, LazyFunctionContainsArrowFunctions) {
  Context context;
  for (const char *src : {
           "function f() { return class { [() => 1]() {} } }",
           "function f() { return class { get [() => 1]() {} } }",
           "function f() { return class { static [() => 1] = 1; m() {} } }",
           "function f() { return {[() => 1]() {}} }",
           "function f() { return {get [() => 1]() {}} }",
           "function f() { return {set [() => 1](x) {}} }",
           "function f() { return {async *[() => 1]() {}} }",
           "function f() { return {x: () => 1, m() {}} }",
           "function f() { return class extends (() => 1)() { m() {} } }",
       }) {
    EXPECT_TRUE(
        preParseFunction(context, src, "{ return").containsArrowFunctions)
        << src;
    EXPECT_FALSE(preParseFunction(context, src, "{}").containsArrowFunctions)
        << src;
  }
  for (const char *src : {
           "function f() { return class { m(x = () => 1) { () => 1; } } }",
           "function f() { return class { x = () => 1; } }",
           "function f() { return class { static { () => 1; } } }",
           "function f() { return {m(x = () => 1) { () => 1; }} }",
           "function f() { return {get x() { () => 1; }} }",
           "function f() { return {set x(y = () => 1) { () => 1; }} }",
       })
    EXPECT_FALSE(
        preParseFunction(context, src, "{ return").containsArrowFunctions)
        << src;

  // The parameters are a part of the function.
  for (const char *src : {
           "function f() { return function(x = () => 1) {} }",
           "function f() { return function(x = {y: () => 1}) {} }",
           "function f() { return {m(x = () => 1) {}} }",
           "function f() { return {set x(y = () => 1) {}} }",
           "function f() { return class { m(x = () => 1) {} } }",
       }) {
    EXPECT_FALSE(
        preParseFunction(context, src, "{ return").containsArrowFunctions)
        << src;
    EXPECT_TRUE(preParseFunction(context, src, "{}").containsArrowFunctions)
        << src;
  }
}

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
/// With types, `(x): y => {}` in a conditional can be an arrow function, so
/// some of these are parsed more than once.
void testLazyTypedArrowArguments(Context &context) {
  EXPECT_TRUE(lazyArrowMayUseArguments(context, "(x: T = arguments): T => {}"));
  EXPECT_TRUE(
      lazyArrowMayUseArguments(context, "<T>(x: T = arguments): T => {}"));
  EXPECT_TRUE(lazyArrowMayUseArguments(
      context, "async <T>(x: T = arguments): T => {}"));
  EXPECT_TRUE(
      lazyArrowMayUseArguments(context, "a ? (b) : (x = arguments) => {}"));
  EXPECT_TRUE(
      lazyArrowMayUseArguments(context, "a ? (x = arguments): T => {} : c"));
  EXPECT_FALSE(lazyArrowMayUseArguments(context, "a ? (arguments) : x => {}"));
  EXPECT_FALSE(
      lazyArrowMayUseArguments(context, "a ? (arguments) : (x) => {}"));
  // The first arrow function is parsed twice.
  llvh::StringRef twice = "a ? (x => { return arguments; }) : y => {}";
  EXPECT_TRUE(lazyArrowMayUseArguments(context, twice, "{ return"));
  EXPECT_FALSE(lazyArrowMayUseArguments(context, twice));
}
#endif

#if HERMES_PARSE_FLOW
TEST(JSParserTest, LazyFlowFunctionContainsArrowFunctions) {
  Context context;
  context.setParseFlow(ParseFlowSetting::ALL);
  context.setParseFlowComponentSyntax(true);
  context.setParseFlowRecords(true);
  for (const char *src : {
           "function f() { return; component C(x = () => 1) {} }",
           "function f() { return; hook useH(x = () => 1) {} }",
           "function f() { return; record R { m(x = () => 1) {} } }",
       }) {
    EXPECT_FALSE(
        preParseFunction(context, src, "{ return").containsArrowFunctions)
        << src;
    EXPECT_TRUE(preParseFunction(context, src, "{}").containsArrowFunctions)
        << src;
  }
}

TEST(JSParserTest, LazyFlowArrowArguments) {
  Context context;
  context.setParseFlow(ParseFlowSetting::ALL);
  testLazyTypedArrowArguments(context);

  // A component has its own `arguments`, also in its parameters.
  context.setParseFlowComponentSyntax(true);
  EXPECT_FALSE(lazyArrowMayUseArguments(
      context,
      "() => { component C(x: T = arguments) { arguments; } }",
      "{ component"));
}
#endif

#if HERMES_PARSE_TS
TEST(JSParserTest, LazyTSArrowArguments) {
  Context context;
  context.setParseTS(true);
  testLazyTypedArrowArguments(context);
}
#endif

}; // anonymous namespace
