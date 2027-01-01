/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST2JS/AST2JS.h"

#include "hermes/AST/RecursiveVisitor.h"
#include "hermes/Support/Conversions.h"
#include "hermes/Support/SourceErrorManager.h"
#include "hermes/Support/UTF8.h"

#include "llvh/ADT/StringSwitch.h"
#include "llvh/Support/Format.h"
#include "llvh/Support/SaveAndRestore.h"
#include "llvh/Support/raw_ostream.h"

#include <cmath>

namespace hermes {
using namespace ESTree;

namespace {

/// How tightly an expression binds. Every position of an expression has a
/// lowest precedence. An expression below it must be in parentheses.
enum Precedence {
  // a, b
  kSeqPrec,
  // a = b, x => x, yield a
  kAssignPrec,
  // a ? b : c
  kCondPrec,
  // The precedence of binary operators in TokenKinds.def starts at 1.
  kBinPrecStart = kCondPrec,
  kUnaryPrec = kBinPrecStart + 20,
  // a++
  kPostUpdatePrec,
  // a.b, a(), new a()
  kMemberPrec,
  kPrimaryPrec,
};

Precedence getBinaryPrecedence(llvh::StringRef op) {
  return llvh::StringSwitch<Precedence>(op)
#define BINOP(name, str, prec) .Case(str, (Precedence)(prec + kBinPrecStart))
#include "hermes/Parser/TokenKinds.def"
      .Case("in", (Precedence)(8 + kBinPrecStart))
      .Case("instanceof", (Precedence)(8 + kBinPrecStart))
      .Default(kSeqPrec);
}

/// \return the lowest precedence of the left operand of the binary operator \p
///   op.
Precedence getLeftPrecedence(llvh::StringRef op) {
  // `**` groups to the right, and `-a ** b` is a syntax error.
  return op == "**" ? kPostUpdatePrec : getBinaryPrecedence(op);
}

/// \return the lowest precedence of the right operand of the binary operator \p
///   op.
Precedence getRightPrecedence(llvh::StringRef op) {
  auto prec = getBinaryPrecedence(op);
  return op == "**" ? prec : (Precedence)(prec + 1);
}

/// \return whether \p node is a number that is printed with a `-`.
bool isNegativeNumber(Node *node) {
  auto *num = llvh::dyn_cast<NumericLiteralNode>(node);
  return num && std::signbit(num->_value);
}

Precedence getPrecedence(Node *node) {
  switch (node->getKind()) {
    case NodeKind::SequenceExpression:
      return kSeqPrec;
    case NodeKind::AssignmentExpression:
    case NodeKind::AssignmentPattern:
    case NodeKind::ArrowFunctionExpression:
    case NodeKind::YieldExpression:
      return kAssignPrec;
    case NodeKind::ConditionalExpression:
      return kCondPrec;
    case NodeKind::LogicalExpression:
      return getBinaryPrecedence(
          llvh::cast<LogicalExpressionNode>(node)->_operator->str());
    case NodeKind::BinaryExpression:
      return getBinaryPrecedence(
          llvh::cast<BinaryExpressionNode>(node)->_operator->str());
    case NodeKind::UnaryExpression:
    case NodeKind::AwaitExpression:
      return kUnaryPrec;
    case NodeKind::UpdateExpression:
      return llvh::cast<UpdateExpressionNode>(node)->_prefix ? kUnaryPrec
                                                             : kPostUpdatePrec;
    case NodeKind::NumericLiteral:
      return isNegativeNumber(node) ? kUnaryPrec : kPrimaryPrec;
    case NodeKind::MemberExpression:
    case NodeKind::OptionalMemberExpression:
    case NodeKind::CallExpression:
    case NodeKind::OptionalCallExpression:
    case NodeKind::NewExpression:
    case NodeKind::ImportExpression:
    case NodeKind::MetaProperty:
    case NodeKind::TaggedTemplateExpression:
      return kMemberPrec;
    default:
      return kPrimaryPrec;
  }
}

/// An operand and the lowest precedence of its position.
struct Operand {
  Node *node;
  Precedence prec;
};

/// \return the operand that \p node starts with, or a null node if it starts
///   with something else.
Operand getLeftOperand(Node *node) {
  switch (node->getKind()) {
    case NodeKind::SequenceExpression:
      return {
          &llvh::cast<SequenceExpressionNode>(node)->_expressions.front(),
          kAssignPrec};
    case NodeKind::AssignmentExpression:
      return {llvh::cast<AssignmentExpressionNode>(node)->_left, kMemberPrec};
    case NodeKind::ConditionalExpression:
      return {
          llvh::cast<ConditionalExpressionNode>(node)->_test,
          (Precedence)(kCondPrec + 1)};
    case NodeKind::LogicalExpression: {
      auto *bin = llvh::cast<LogicalExpressionNode>(node);
      return {bin->_left, getLeftPrecedence(bin->_operator->str())};
    }
    case NodeKind::BinaryExpression: {
      auto *bin = llvh::cast<BinaryExpressionNode>(node);
      return {bin->_left, getLeftPrecedence(bin->_operator->str())};
    }
    case NodeKind::UpdateExpression: {
      auto *update = llvh::cast<UpdateExpressionNode>(node);
      return {update->_prefix ? nullptr : update->_argument, kMemberPrec};
    }
    case NodeKind::MemberExpression:
      return {llvh::cast<MemberExpressionNode>(node)->_object, kMemberPrec};
    case NodeKind::OptionalMemberExpression:
      return {
          llvh::cast<OptionalMemberExpressionNode>(node)->_object, kMemberPrec};
    case NodeKind::CallExpression:
      return {llvh::cast<CallExpressionNode>(node)->_callee, kMemberPrec};
    case NodeKind::OptionalCallExpression:
      return {
          llvh::cast<OptionalCallExpressionNode>(node)->_callee, kMemberPrec};
    case NodeKind::TaggedTemplateExpression:
      return {
          llvh::cast<TaggedTemplateExpressionNode>(node)->_tag, kMemberPrec};
    default:
      return {nullptr, kSeqPrec};
  }
}

/// \return whether \p node is a part of a chain like `a?.b.c`.
bool isOptionalChain(Node *node) {
  return llvh::isa<OptionalMemberExpressionNode>(node) ||
      llvh::isa<OptionalCallExpressionNode>(node);
}

/// \return whether the arguments after `new` would belong to a call in \p
/// callee,
///   as in `new (a().b)()`.
bool hasCall(Node *callee) {
  for (;;) {
    if (llvh::isa<CallExpressionNode>(callee) ||
        llvh::isa<ImportExpressionNode>(callee) || isOptionalChain(callee))
      return true;
    if (!llvh::isa<MemberExpressionNode>(callee) &&
        !llvh::isa<TaggedTemplateExpressionNode>(callee))
      return false;
    callee = getLeftOperand(callee).node;
  }
}

bool isUnary(Node *node, llvh::StringRef op) {
  auto *unary = llvh::dyn_cast<UnaryExpressionNode>(node);
  return unary && unary->_operator->str() == op;
}
bool isPrefixUpdate(Node *node, llvh::StringRef op) {
  auto *update = llvh::dyn_cast<UpdateExpressionNode>(node);
  return update && update->_prefix && update->_operator->str() == op;
}
bool isIdentifier(Node *node, llvh::StringRef name) {
  auto *id = llvh::dyn_cast<IdentifierNode>(node);
  return id && id->_name->str() == name;
}

/// \return whether \p a and \p b are the same name.
bool isSameName(Node *a, Node *b) {
  auto *id = llvh::dyn_cast<IdentifierNode>(a);
  return id && isIdentifier(b, id->_name->str());
}

/// \return true if \p node ends with an IfStatement without an `else`, so an
///   `else` after it would belong to that.
bool endsWithIfWithoutElse(Node *node) {
  for (;;) {
    if (auto *s = llvh::dyn_cast<IfStatementNode>(node)) {
      if (!s->_alternate)
        return true;
      node = s->_alternate;
    } else if (auto *s = llvh::dyn_cast<WhileStatementNode>(node)) {
      node = s->_body;
    } else if (auto *s = llvh::dyn_cast<ForInStatementNode>(node)) {
      node = s->_body;
    } else if (auto *s = llvh::dyn_cast<ForOfStatementNode>(node)) {
      node = s->_body;
    } else if (auto *s = llvh::dyn_cast<ForStatementNode>(node)) {
      node = s->_body;
    } else if (auto *s = llvh::dyn_cast<WithStatementNode>(node)) {
      node = s->_body;
    } else if (auto *s = llvh::dyn_cast<LabeledStatementNode>(node)) {
      node = s->_body;
    } else {
      return false;
    }
  }
}

/// \return true if the statement or declaration \p node ends with a block when
///   it is printed, so no semicolon must follow.
bool endsWithBlock(Node *node) {
  for (;;) {
    // The body of a statement around \p node.
    Node *body;
    if (llvh::isa<BlockStatementNode>(node) ||
        llvh::isa<FunctionDeclarationNode>(node) ||
        llvh::isa<ClassDeclarationNode>(node) ||
        llvh::isa<SwitchStatementNode>(node) ||
        llvh::isa<TryStatementNode>(node)) {
      return true;
    } else if (auto *s = llvh::dyn_cast<LabeledStatementNode>(node)) {
      node = s->_body;
      continue;
    } else if (auto *s = llvh::dyn_cast<ExportNamedDeclarationNode>(node)) {
      if (!s->_declaration)
        return false;
      node = s->_declaration;
      continue;
    } else if (auto *s = llvh::dyn_cast<ExportDefaultDeclarationNode>(node)) {
      node = s->_declaration;
      continue;
    } else if (auto *s = llvh::dyn_cast<WhileStatementNode>(node)) {
      body = s->_body;
    } else if (auto *s = llvh::dyn_cast<ForInStatementNode>(node)) {
      body = s->_body;
    } else if (auto *s = llvh::dyn_cast<ForOfStatementNode>(node)) {
      body = s->_body;
    } else if (auto *s = llvh::dyn_cast<ForStatementNode>(node)) {
      body = s->_body;
    } else if (auto *s = llvh::dyn_cast<WithStatementNode>(node)) {
      body = s->_body;
    } else if (auto *s = llvh::dyn_cast<IfStatementNode>(node)) {
      body = s->_alternate ? s->_alternate : s->_consequent;
    } else {
      return false;
    }
    // visitStmtOrBlock() prints the semicolon.
    if (llvh::isa<EmptyStatementNode>(body))
      return true;
    node = body;
  }
}

class GenJS {
  /// Output the generated JS here.
  llvh::raw_ostream &OS_;
  /// Used to report nodes that aren't JavaScript.
  SourceErrorManager &sm_;
  /// Pretty print or not.
  bool const pretty_;
  /// Indentation step. In the future it may be configurable.
  static constexpr int indentStep_ = 2;

  /// Current indentation level. Only used in "pretty" mode.
  int indent_ = 0;

  /// Whether we are at the start of a `for` loop, where the operator `in` must
  /// be in some kind of brackets.
  bool noIn_ = false;

  /// Set if there was a node that can't be printed.
  bool failed_ = false;

 public:
  GenJS(llvh::raw_ostream &OS, SourceErrorManager &sm, bool const pretty)
      : OS_(OS), sm_(sm), pretty_(pretty) {}

  /// \return false if \p root can't be printed. Errors were reported then.
  bool doIt(Node *root) {
    visitESTreeNodeNoReplace(*this, root);
    OS_ << '\n';
    return !failed_;
  }

  /// Needed by RecursiveVisitorDispatch. Optionally can protect against too
  /// deep nesting.
  bool incRecursionDepth(Node *) {
    return true;
  }
  void decRecursionDepth() {}

  /// Everything that isn't JavaScript, for example JSX and types.
  void visit(Node *n) {
    reportUnsupported(n, n->getSourceRange());
  }

  void visit(IdentifierNode *node) {
    printSourceText(node->_name->str());
  }
  void visit(SHBuiltinNode *) {
    OS_ << "$SHBuiltin";
  }
  void visit(NullLiteralNode *) {
    OS_ << "null";
  }
  void visit(BooleanLiteralNode *node) {
    OS_ << (node->_value ? "true" : "false");
  }
  void visit(StringLiteralNode *node) {
    OS_ << '"';
    printEscapedStringContents(node->_value->str(), '"');
    OS_ << '"';
  }
  void visit(RegExpLiteralNode *node) {
    // FIXME: escaping, etc?
    OS_ << '/';
    printSourceText(node->_pattern->str());
    OS_ << '/';
    OS_ << node->_flags->str();
  }
  void visit(TemplateLiteralNode *node) {
    constexpr llvh::StringLiteral esc2("${");

    OS_ << '`';
    auto ecur = node->_expressions.begin();
    auto eend = node->_expressions.end();
    for (auto &_elem : node->_quasis) {
      auto *elem = llvh::cast<TemplateElementNode>(&_elem);
      printSourceText(elem->_raw->str());
      if (ecur != eend) {
        OS_ << esc2;
        printInBrackets(&*ecur++, node, kSeqPrec);
        OS_ << '}';
      }
    }
    OS_ << '`';
  }
  void visit(NumericLiteralNode *node) {
    double value = node->_value;
    if (std::signbit(value)) {
      OS_ << '-';
      value = -value;
    }
    if (std::isinf(value)) {
      OS_ << "1e999";
      return;
    }
    char buf8[hermes::NUMBER_TO_STRING_BUF_SIZE];
    llvh::StringRef str = hermes::numberToString(value, buf8, sizeof(buf8));
    OS_.write(str.data(), str.size());
  }
  void visit(BigIntLiteralNode *node) {
    OS_ << node->_bigint->str() << 'n';
  }

  void visit(ThisExpressionNode *) {
    OS_ << "this";
  }
  void visit(SuperNode *) {
    OS_ << "super";
  }
  void visit(MetaPropertyNode *node) {
    visitESTreeNode(*this, node->_meta, node);
    OS_ << '.';
    visitESTreeNode(*this, node->_property, node);
  }

  void visit(TaggedTemplateExpressionNode *node) {
    printLeftOperand(node);
    visitESTreeNode(*this, node->_quasi, node);
  }

  void visit(SequenceExpressionNode *node) {
    printList(node->_expressions, node);
  }

  void visit(ObjectExpressionNode *node) {
    printProps(node->_properties, node);
  }
  void visit(ObjectPatternNode *node) {
    printProps(node->_properties, node);
  }

  void visit(PropertyNode *node) {
    if (node->_shorthand) {
      // `a`, or `a = 1` in a pattern.
      auto *pattern = llvh::dyn_cast<AssignmentPatternNode>(node->_value);
      if (isSameName(node->_key, pattern ? pattern->_left : node->_value)) {
        printExpr(node->_value, node, kAssignPrec);
        return;
      }
    }

    bool const accessor = node->_kind->str() != "init";
    if (accessor || node->_method) {
      printMethod(
          accessor ? node->_kind->str() : "",
          node->_computed,
          node->_key,
          node->_value,
          node);
    } else {
      // Regular property.
      printKey(node->_computed, node->_key, node);
      OS_ << ':';
      space();
      printExpr(node->_value, node, kAssignPrec);
    }
  }

  void visit(YieldExpressionNode *node) {
    OS_ << (node->_delegate ? "yield*" : "yield");
    if (node->_argument) {
      OS_ << ' ';
      printExpr(node->_argument, node, kAssignPrec);
    }
  }
  void visit(AwaitExpressionNode *node) {
    OS_ << "await ";
    printExpr(node->_argument, node, kUnaryPrec);
  }

  void visit(ArrayPatternNode *node) {
    printArray(node->_elements, /* trailingComma */ false, node);
  }
  void visit(ArrayExpressionNode *node) {
    printArray(node->_elements, node->_trailingComma, node);
  }
  void visit(RestElementNode *node) {
    OS_ << "...";
    printExpr(node->_argument, node, kAssignPrec);
  }
  void visit(SpreadElementNode *node) {
    OS_ << "...";
    printExpr(node->_argument, node, kAssignPrec);
  }

  void visit(EmptyNode *node) {}

  void visit(CallExpressionNode *node) {
    printLeftOperand(node);
    printArguments(node->_arguments, node);
  }
  void visit(OptionalCallExpressionNode *node) {
    printLeftOperand(node);
    if (node->_optional)
      OS_ << "?.";
    printArguments(node->_arguments, node);
  }

  void visit(NewExpressionNode *node) {
    OS_ << "new ";
    printExpr(node->_callee, node, kMemberPrec);
    printArguments(node->_arguments, node);
  }
  void visit(ImportExpressionNode *node) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << "import(";
    printExpr(node->_source, node, kAssignPrec);
    if (node->_options) {
      comma();
      printExpr(node->_options, node, kAssignPrec);
    }
    OS_ << ')';
  }

  void visit(AssignmentPatternNode *node) {
    printExpr(node->_left, node, kMemberPrec);
    space();
    OS_ << "=";
    space();
    printExpr(node->_right, node, kAssignPrec);
  }

  void visit(AssignmentExpressionNode *node) {
    printLeftOperand(node);
    space();
    OS_ << node->_operator->str();
    space();
    printExpr(node->_right, node, kAssignPrec);
  }

  void visit(UnaryExpressionNode *node) {
    llvh::StringRef op = node->_operator->str();
    OS_ << op;
    if (isalpha(op.front()))
      OS_ << ' ';
    printAfterOperator(op, node->_argument, node, kUnaryPrec);
  }

  void visit(UpdateExpressionNode *node) {
    if (node->_prefix) {
      OS_ << node->_operator->str();
      printExpr(node->_argument, node, kUnaryPrec);
    } else {
      printLeftOperand(node);
      OS_ << node->_operator->str();
    }
  }

  void visit(MemberExpressionNode *node) {
    printLeftOperand(node);
    printMember(/* optional */ false, node->_computed, node->_property, node);
  }
  void visit(OptionalMemberExpressionNode *node) {
    printLeftOperand(node);
    printMember(node->_optional, node->_computed, node->_property, node);
  }

  void visit(LogicalExpressionNode *node) {
    printBinary(node->_operator->str(), node->_right, node);
  }
  void visit(BinaryExpressionNode *node) {
    printBinary(node->_operator->str(), node->_right, node);
  }
  void visit(ConditionalExpressionNode *node) {
    printLeftOperand(node);
    space();
    OS_ << '?';
    space();
    {
      llvh::SaveAndRestore<bool> allowIn{noIn_, false};
      printExpr(node->_consequent, node, kAssignPrec);
    }
    space();
    OS_ << ':';
    space();
    printExpr(node->_alternate, node, kAssignPrec);
  }

  void visit(VariableDeclarationNode *node) {
    OS_ << node->_kind->str() << ' ';
    printList(node->_declarations, node);
  }

  void visit(VariableDeclaratorNode *node) {
    visitESTreeNode(*this, node->_id, node);
    if (node->_init) {
      OS_ << (pretty_ ? " = " : "=");
      printExpr(node->_init, node, kAssignPrec);
    }
  }

  void visit(ThrowStatementNode *node) {
    OS_ << "throw ";
    visitESTreeNode(*this, node->_argument, node);
  }
  void visit(ReturnStatementNode *node) {
    OS_ << "return";
    if (node->_argument) {
      OS_ << ' ';
      visitESTreeNode(*this, node->_argument, node);
    }
  }
  void visit(DebuggerStatementNode *) {
    OS_ << "debugger";
  }

  void visit(WhileStatementNode *node) {
    OS_ << "while";
    space();
    OS_ << '(';
    visitESTreeNode(*this, node->_test, node);
    OS_ << ')';
    visitStmtOrBlock(node->_body, false, node);
  }

  void visit(DoWhileStatementNode *node) {
    OS_ << "do";
    bool block = visitStmtOrBlock(node->_body, false, node, true);
    endBody(node->_body, block);
    OS_ << "while";
    space();
    OS_ << '(';
    visitESTreeNode(*this, node->_test, node);
    OS_ << ')';
  }

  void visit(IfStatementNode *node) {
    OS_ << "if";
    space();
    OS_ << '(';
    visitESTreeNode(*this, node->_test, node);
    OS_ << ')';
    bool forceBlock =
        node->_alternate && endsWithIfWithoutElse(node->_consequent);
    bool block = visitStmtOrBlock(node->_consequent, forceBlock, node);
    if (!node->_alternate)
      return;
    endBody(node->_consequent, block);
    OS_ << "else";
    visitStmtOrBlock(node->_alternate, false, node, true);
  }

  void visit(WithStatementNode *node) {
    OS_ << "with";
    space();
    OS_ << '(';
    visitESTreeNode(*this, node->_object, node);
    OS_ << ')';
    visitStmtOrBlock(node->_body, false, node);
  }

  /// Visit a statement node which is the body of a loop or a clause in an if.
  /// It could be a block statement.
  /// \param afterKeyword whether there is no `)` before it.
  /// \return true if the statement was printed as a block, or is empty.
  bool visitStmtOrBlock(
      Node *node,
      bool forceBlock,
      Node *parent,
      bool afterKeyword = false) {
    auto *block = llvh::dyn_cast<BlockStatementNode>(node);
    if (llvh::isa<EmptyStatementNode>(node)) {
      OS_ << ';';
      return true;
    }
    if (block && block->_implicit) {
      // The parser adds it around the function in `if (a) function f() {}`.
      node = &block->_body.front();
      block = nullptr;
    }
    if (block && block->_body.empty()) {
      space();
      OS_ << "{}";
      return true;
    }
    if (block || forceBlock) {
      space();
      OS_ << '{';
      incIndent();
      newline();
      if (block)
        visitStmtList(block->_body, block);
      else
        visitStmtInABlock(node, parent);
      decIndent();
      newline();
      OS_ << "}";
      return true;
    } else {
      if (afterKeyword && !pretty_)
        OS_ << ' ';
      incIndent();
      newline();
      visitESTreeNode(*this, node, parent);
      decIndent();
      return false;
    }
  }

  /// Print what is between a statement and a keyword like `else`.
  /// \param block the result of visitStmtOrBlock() for \p node.
  void endBody(Node *node, bool block) {
    if (block) {
      space();
      return;
    }
    if (!endsWithBlock(node))
      OS_ << ';';
    newline();
  }

  void visit(EmptyStatementNode *) {}

  void visit(ForStatementNode *node) {
    OS_ << "for(";
    if (node->_init)
      printForLeft(node->_init, node);
    OS_ << ';';
    if (node->_test) {
      space();
      visitESTreeNode(*this, node->_test, node);
    }
    OS_ << ';';
    if (node->_update) {
      space();
      visitESTreeNode(*this, node->_update, node);
    }
    OS_ << ')';
    visitStmtOrBlock(node->_body, false, node);
  }

  void visit(ForInStatementNode *node) {
    OS_ << "for(";
    printForLeft(node->_left, node);
    OS_ << " in ";
    visitESTreeNode(*this, node->_right, node);
    OS_ << ')';
    visitStmtOrBlock(node->_body, false, node);
  }
  void visit(ForOfStatementNode *node) {
    OS_ << (node->_await ? "for await(" : "for(");
    if (!node->_await && isIdentifier(node->_left, "async"))
      OS_ << "(async)";
    else
      printForLeft(node->_left, node);
    OS_ << " of ";
    printExpr(node->_right, node, kAssignPrec);
    OS_ << ')';
    visitStmtOrBlock(node->_body, false, node);
  }

  void visit(TryStatementNode *node) {
    OS_ << "try";
    visitStmtOrBlock(node->_block, true, node);
    if (node->_handler)
      visitESTreeNode(*this, node->_handler, node);
    if (node->_finalizer) {
      space();
      OS_ << "finally";
      visitStmtOrBlock(node->_finalizer, true, node);
    }
  }
  void visit(CatchClauseNode *node) {
    space();
    OS_ << "catch";
    if (node->_param) {
      space();
      OS_ << '(';
      visitESTreeNode(*this, node->_param, node);
      OS_ << ')';
    }
    visitStmtOrBlock(node->_body, true, node);
  }

  void visit(SwitchStatementNode *node) {
    OS_ << "switch";
    space();
    OS_ << '(';
    visitESTreeNode(*this, node->_discriminant, node);
    OS_ << ')';
    space();
    OS_ << '{';
    newline();
    for (auto &c : node->_cases) {
      visitESTreeNodeNoReplace(*this, &c, node);
      newline();
    }
    OS_ << '}';
  }
  void visit(SwitchCaseNode *node) {
    if (node->_test) {
      OS_ << "case ";
      visitESTreeNode(*this, node->_test, node);
    } else {
      OS_ << "default";
    }
    OS_ << ':';
    if (!node->_consequent.empty()) {
      incIndent();
      newline();
      visitStmtList(node->_consequent, node);
      decIndent();
    }
  }

  void visit(BreakStatementNode *node) {
    OS_ << "break";
    if (node->_label) {
      OS_ << ' ';
      visitESTreeNode(*this, node->_label, node);
    }
  }
  void visit(ContinueStatementNode *node) {
    OS_ << "continue";
    if (node->_label) {
      OS_ << ' ';
      visitESTreeNode(*this, node->_label, node);
    }
  }
  void visit(LabeledStatementNode *node) {
    visitESTreeNode(*this, node->_label, node);
    OS_ << ':';
    newline();
    visitESTreeNode(*this, node->_body, node);
  }

  void visit(BlockStatementNode *node) {
    if (node->_body.empty()) {
      OS_ << "{}";
      return;
    }
    OS_ << '{';
    incIndent();
    newline();

    visitStmtList(node->_body, node);

    decIndent();
    newline();
    OS_ << '}';
  }

  void visit(ProgramNode *node) {
    visitStmtList(node->_body, node);
  }

  void visitStmtInABlock(Node *stmt, Node *parent) {
    visitESTreeNode(*this, stmt, parent);
    if (!endsWithBlock(stmt))
      OS_ << ";";
  }
  void visitStmtList(NodeList &list, Node *parent) {
    int i = 0;
    for (auto &stmt : list) {
      if (i++)
        newline();
      visitStmtInABlock(&stmt, parent);
    }
  }

  void visit(ClassExpressionNode *node) {
    printClass(node);
  }
  void visit(ClassDeclarationNode *node) {
    printClass(node);
  }
  void visit(ClassBodyNode *node) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << '{';
    if (node->_body.empty()) {
      OS_ << '}';
      return;
    }
    incIndent();

    for (auto &p : node->_body) {
      // Fields with `declare` only have a type.
      if (auto *prop = llvh::dyn_cast<ClassPropertyNode>(&p)) {
        if (prop->_declare)
          continue;
      } else if (auto *prop = llvh::dyn_cast<ClassPrivatePropertyNode>(&p)) {
        if (prop->_declare)
          continue;
      }
      newline();
      visitESTreeNodeNoReplace(*this, &p, node);
    }

    decIndent();
    newline();
    OS_ << '}';
  }
  void visit(MethodDefinitionNode *node) {
    printDecorators(node->_decorators, node);
    if (node->_static) {
      OS_ << "static ";
    }
    llvh::StringRef kind = node->_kind->str();
    printMethod(
        kind == "get" || kind == "set" ? kind : "",
        node->_computed,
        node->_key,
        node->_value,
        node);
  }
  void visit(StaticBlockNode *node) {
    OS_ << "static";
    space();
    OS_ << '{';
    if (!node->_body.empty()) {
      incIndent();
      newline();
      visitStmtList(node->_body, node);
      decIndent();
      newline();
    }
    OS_ << '}';
  }
  void visit(ClassPrivatePropertyNode *node) {
    printField(node, /* isPrivate */ true, /* computed */ false);
  }
  void visit(ClassPropertyNode *node) {
    // node should not be a private identifier (i.e., a #id member); but if it
    // is, printField will visit it, and visit(PrivateNameNode *) below will
    // print the '#' appropriately.
    printField(node, /* isPrivate */ false, node->_computed);
  }
  void visit(PrivateNameNode *node) {
    OS_ << '#';
    visitESTreeNode(*this, node->_id, node);
  }
  void visit(DecoratorNode *node) {
    OS_ << '@';
    // `@a.b` and `@a.b()` need no parentheses.
    Node *expr = node->_expression;
    if (auto *call = llvh::dyn_cast<CallExpressionNode>(expr))
      expr = call->_callee;
    while (auto *member = llvh::dyn_cast<MemberExpressionNode>(expr)) {
      if (member->_computed)
        break;
      expr = member->_object;
    }
    printParens(node->_expression, node, !llvh::isa<IdentifierNode>(expr));
  }

  void visit(FunctionExpressionNode *node) {
    visitFuncLike(
        node->_async,
        node->_generator,
        node->_id,
        node->_params,
        node->_body,
        node);
  }

  void visit(FunctionDeclarationNode *node) {
    visitFuncLike(
        node->_async,
        node->_generator,
        node->_id,
        node->_params,
        node->_body,
        node);
  }

  void visit(ArrowFunctionExpressionNode *node) {
    // Single parameter doesn't need parens. But only in expression mode,
    // otherwise it is ugly.
    if ((node->_expression || !pretty_) && node->_params.size() == 1 &&
        llvh::isa<IdentifierNode>(node->_params.front())) {
      if (node->_async)
        OS_ << "async ";
      visitESTreeNodeNoReplace(*this, &node->_params.front(), node);
    } else {
      if (node->_async)
        OS_ << "async";
      printParams(node->_params, node);
    }
    space();
    OS_ << "=>";
    space();
    if (llvh::isa<BlockStatementNode>(node->_body)) {
      llvh::SaveAndRestore<bool> allowIn{noIn_, false};
      visitESTreeNode(*this, node->_body, node);
      return;
    }
    // (x) => ({x: 10}) needs parens to avoid confusing it with a block and a
    // labelled statement.
    Node *first = getFirst(node->_body);
    printParens(
        node->_body,
        node,
        needsParens(node->_body, node, kAssignPrec) ||
            (first && llvh::isa<ObjectExpressionNode>(first)) ||
            (first && llvh::isa<ObjectPatternNode>(first)));
  }

  void visitFuncLike(
      bool async,
      bool generator,
      Node *id,
      NodeList &params,
      Node *body,
      Node *node) {
    if (async)
      OS_ << "async ";
    OS_ << "function";
    if (generator) {
      OS_ << '*';
      if (id)
        space();
    } else {
      if (id)
        OS_ << ' ';
    }
    if (id)
      visitESTreeNode(*this, id, node);
    visitFuncParamsAndBody(params, body, node);
  }

  void visitFuncParamsAndBody(NodeList &params, Node *body, Node *node) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    printParams(params, node);
    visitESTreeNode(*this, body, node);
  }

  /// \return whether \p first, the first part of an expression, would start a
  ///   declaration if it wasn't in parentheses. `using` only does that before a
  ///   name, but Hermes also takes `in` and `instanceof` for one. The same is
  ///   true for `await using`.
  static bool startsDeclaration(Node *first) {
    if (auto *awaitExpr = llvh::dyn_cast<AwaitExpressionNode>(first))
      return isIdentifier(awaitExpr->_argument, "using");
    return isIdentifier(first, "let") || isIdentifier(first, "using");
  }

  void visit(ExpressionStatementNode *node) {
    if (node->_directive) {
      printDirective(node->_directive->str());
      return;
    }
    // Statements like (function () {} + 1) and (let[0] = 1) need parens, and a
    // string that isn't a directive.
    Node *first = getFirst(node->_expression);
    printParens(
        node->_expression,
        node,
        llvh::isa<StringLiteralNode>(node->_expression) ||
            (first &&
             (llvh::isa<FunctionExpressionNode>(first) ||
              llvh::isa<ClassExpressionNode>(first) ||
              llvh::isa<ObjectExpressionNode>(first) ||
              llvh::isa<ObjectPatternNode>(first) ||
              startsDeclaration(first))));
  }

  void visit(ImportDeclarationNode *node) {
    if (!checkKind(node->_importKind, node))
      return;
    OS_ << "import ";
    if (!node->_specifiers.empty()) {
      printSpecifiers<ImportSpecifierNode>(node->_specifiers, node);
      OS_ << " from ";
    }
    visitESTreeNode(*this, node->_source, node);
    printWithClause(node->_attributes, node);
  }
  void visit(ImportSpecifierNode *node) {
    if (checkKind(node->_importKind, node))
      printRenamed(node->_imported, node->_local, node);
  }
  void visit(ImportDefaultSpecifierNode *node) {
    visitESTreeNode(*this, node->_local, node);
  }
  void visit(ImportNamespaceSpecifierNode *node) {
    OS_ << "* as ";
    visitESTreeNode(*this, node->_local, node);
  }
  void visit(ImportAttributeNode *node) {
    visitESTreeNode(*this, node->_key, node);
    OS_ << ':';
    space();
    visitESTreeNode(*this, node->_value, node);
  }

  void visit(ExportNamedDeclarationNode *node) {
    if (!checkKind(node->_exportKind, node))
      return;
    OS_ << "export ";
    if (node->_declaration) {
      visitESTreeNode(*this, node->_declaration, node);
      return;
    }
    if (node->_specifiers.empty())
      OS_ << "{}";
    else
      printSpecifiers<ExportSpecifierNode>(node->_specifiers, node);
    if (node->_source) {
      OS_ << " from ";
      visitESTreeNode(*this, node->_source, node);
      printWithClause(node->_attributes, node);
    }
  }
  void visit(ExportSpecifierNode *node) {
    if (checkKind(node->_exportKind, node))
      printRenamed(node->_local, node->_exported, node);
  }
  void visit(ExportNamespaceSpecifierNode *node) {
    OS_ << "* as ";
    visitESTreeNode(*this, node->_exported, node);
  }
  void visit(ExportDefaultDeclarationNode *node) {
    OS_ << "export default ";
    Node *decl = node->_declaration;
    // An expression like (function () {}).x needs parens.
    Node *first = getFirst(decl);
    printParens(
        decl,
        node,
        needsParens(decl, node, kAssignPrec) ||
            (first &&
             (llvh::isa<FunctionExpressionNode>(first) ||
              llvh::isa<ClassExpressionNode>(first))));
  }
  void visit(ExportAllDeclarationNode *node) {
    if (!checkKind(node->_exportKind, node))
      return;
    OS_ << "export * from ";
    visitESTreeNode(*this, node->_source, node);
    printWithClause(node->_attributes, node);
  }

 private:
  /// Print the attributes of the import or export \p parent, if there are any.
  void printWithClause(NodeList &attributes, Node *parent) {
    if (attributes.empty())
      return;
    OS_ << " with ";
    printProps(attributes, parent);
  }

  void reportUnsupported(Node *node, SMRange range) {
    failed_ = true;
    sm_.error(
        range,
        llvh::Twine("can't print this as JavaScript: ") + node->getNodeName());
  }

  void incIndent() {
    indent_ += indentStep_;
    assert(indent_ > 0 && "Impressive! Indent overflow.");
  }
  void decIndent() {
    indent_ -= indentStep_;
    assert(indent_ >= 0 && "indent underflow");
  }
  void comma() {
    OS_ << (pretty_ ? ", " : ",");
  }
  void space(bool force = false) {
    if (force || pretty_)
      OS_.write(' ');
  }
  void newline() {
    if (pretty_)
      OS_.write('\n').indent(indent_);
  }

  /// \return whether \p child, an operand of \p parent, needs parentheses.
  /// \param prec the lowest precedence of its position.
  bool needsParens(Node *child, Node *parent, Precedence prec);

  /// \return the expression that \p expr starts with when it is printed without
  ///   parentheses around it. Null if it starts with a parenthesis.
  Node *getFirst(Node *expr);

  /// \return whether \p op and the start of \p operand would be another
  ///   operator or a comment without something between them, as in `- -x`.
  bool joinsWithOperator(llvh::StringRef op, Node *operand);

  void printParens(Node *child, Node *parent, bool parens) {
    if (!parens) {
      visitESTreeNode(*this, child, parent);
      return;
    }
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << '(';
    visitESTreeNode(*this, child, parent);
    OS_ << ')';
  }

  /// Print \p child, in parentheses if it needs them.
  /// \param prec the lowest precedence of its position.
  void printExpr(Node *child, Node *parent, Precedence prec) {
    printParens(child, parent, needsParens(child, parent, prec));
  }

  /// Same as printExpr() for a \p child that has brackets around it.
  void printInBrackets(Node *child, Node *parent, Precedence prec) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    printExpr(child, parent, prec);
  }

  /// Print the operand that \p node starts with.
  void printLeftOperand(Node *node) {
    Operand left = getLeftOperand(node);
    printExpr(left.node, node, left.prec);
  }

  /// Print the operand \p child of \p op.
  void printAfterOperator(
      llvh::StringRef op,
      Node *child,
      Node *parent,
      Precedence prec) {
    bool parens = needsParens(child, parent, prec);
    if (!parens && joinsWithOperator(op, child)) {
      if (!pretty_)
        OS_ << ' ';
      else if (op == "+" || op == "-")
        parens = true;
    }
    printParens(child, parent, parens);
  }

  /// Print the binary expression \p node. \p right is its operand after the
  /// operator \p op.
  void printBinary(llvh::StringRef op, Node *right, Node *node) {
    bool const ident = isalpha(op.front());
    printLeftOperand(node);
    space(ident);
    OS_ << op;
    space(ident);
    printAfterOperator(op, right, node, getRightPrecedence(op));
  }

  void printMember(bool optional, bool computed, Node *property, Node *node) {
    if (computed) {
      OS_ << (optional ? "?.[" : "[");
      printInBrackets(property, node, kSeqPrec);
      OS_ << ']';
    } else {
      OS_ << (optional ? "?." : ".");
      visitESTreeNode(*this, property, node);
    }
  }

  /// Print expressions, patterns or declarations with commas between them.
  void printList(NodeList &list, Node *parent) {
    int i = 0;
    for (auto &elem : list) {
      if (i++)
        comma();
      printExpr(&elem, parent, kAssignPrec);
    }
  }

  void printArguments(NodeList &args, Node *parent) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << '(';
    printList(args, parent);
    OS_ << ')';
  }

  void printArray(NodeList &elements, bool trailingComma, Node *parent) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << '[';
    printList(elements, parent);
    // A comma after a missing element isn't optional.
    if (trailingComma ||
        (!elements.empty() && llvh::isa<EmptyNode>(elements.back())))
      comma();
    OS_ << ']';
  }

  /// Print properties or something similar in braces.
  void printProps(NodeList &props, Node *parent) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << '{';
    printList(props, parent);
    OS_ << '}';
  }

  void printKey(bool computed, Node *key, Node *parent) {
    if (computed) {
      OS_ << '[';
      printExpr(key, parent, kAssignPrec);
      OS_ << ']';
    } else {
      visitESTreeNode(*this, key, parent);
    }
  }

  /// Print a method of an object or class.
  /// \param accessorKind `get`, `set`, or empty for other methods.
  void printMethod(
      llvh::StringRef accessorKind,
      bool computed,
      Node *key,
      Node *value,
      Node *parent) {
    auto *func = llvh::dyn_cast<FunctionExpressionNode>(value);
    if (!func) {
      // For example an overload.
      visit(value);
      return;
    }
    if (!accessorKind.empty()) {
      OS_ << accessorKind;
      space(!computed);
    }
    if (func->_async) {
      OS_ << "async";
      space(!computed && !func->_generator);
    }
    if (func->_generator)
      OS_ << '*';
    printKey(computed, key, parent);
    visitFuncParamsAndBody(func->_params, func->_body, func);
  }

  void printParams(NodeList &params, Node *parent) {
    llvh::SaveAndRestore<bool> allowIn{noIn_, false};
    OS_ << '(';
    int i = 0;
    for (auto &param : params) {
      // This is only the type of `this`.
      if (isIdentifier(&param, "this"))
        continue;
      if (i++)
        comma();
      visitESTreeNodeNoReplace(*this, &param, parent);
    }
    OS_ << ')';
  }

  void printDecorators(NodeList &decorators, Node *parent) {
    for (auto &decorator : decorators) {
      visitESTreeNodeNoReplace(*this, &decorator, parent);
      OS_ << ' ';
    }
  }

  template <typename ClassNode>
  void printClass(ClassNode *node) {
    printDecorators(node->_decorators, node);
    OS_ << "class";
    if (node->_id) {
      OS_ << ' ';
      visitESTreeNode(*this, node->_id, node);
    }
    if (node->_superClass) {
      OS_ << " extends ";
      printExpr(node->_superClass, node, kMemberPrec);
    }
    space();
    visitESTreeNode(*this, node->_body, node);
  }

  template <typename FieldNode>
  void printField(FieldNode *node, bool isPrivate, bool computed) {
    if (node->_tsModifiers) {
      // For example `accessor`. They have no location of their own.
      reportUnsupported(node->_tsModifiers, node->getSourceRange());
      return;
    }
    printDecorators(node->_decorators, node);
    if (node->_static)
      OS_ << "static ";
    if (isPrivate)
      OS_ << '#';
    printKey(computed, node->_key, node);
    if (node->_value) {
      OS_ << " = ";
      printExpr(node->_value, node, kAssignPrec);
    }
    OS_ << ';';
  }

  /// Print a declaration or the first expression in the head of a `for` loop.
  void printForLeft(Node *left, Node *parent) {
    llvh::SaveAndRestore<bool> noIn{noIn_, true};
    if (llvh::isa<VariableDeclarationNode>(left)) {
      visitESTreeNode(*this, left, parent);
      return;
    }
    Node *first = getFirst(left);
    printParens(
        left,
        parent,
        needsParens(left, parent, kSeqPrec) ||
            (first && startsDeclaration(first)));
  }

  /// Report an import or export of a type.
  /// \param kind the kind of an import or export. It can be null.
  /// \return false if it was reported.
  bool checkKind(NodeLabel kind, Node *node) {
    if (!kind || kind->str() == "value")
      return true;
    visit(node);
    return false;
  }

  /// Print the names in an import or export, those of the kind \p Named in
  /// braces.
  template <typename Named>
  void printSpecifiers(NodeList &specifiers, Node *parent) {
    bool inBraces = false;
    int i = 0;
    for (auto &specifier : specifiers) {
      if (i++)
        comma();
      if (!inBraces && llvh::isa<Named>(specifier)) {
        inBraces = true;
        OS_ << '{';
      }
      visitESTreeNodeNoReplace(*this, &specifier, parent);
    }
    if (inBraces)
      OS_ << '}';
  }

  void printRenamed(Node *from, Node *to, Node *parent) {
    visitESTreeNode(*this, from, parent);
    if (!isSameName(from, to)) {
      OS_ << " as ";
      visitESTreeNode(*this, to, parent);
    }
  }

  /// Print text that needs no escapes, because it is from the source. The AST
  /// has characters outside the BMP as surrogate pairs, which can't be in it.
  void printSourceText(llvh::StringRef str);

  /// Print a directive.
  /// \param str the source text between the quotes.
  void printDirective(llvh::StringRef str);

  /// Print the escaped contents of the specified string.
  /// \param esc1 Additional character to escape. This is the string separator.
  void printEscapedStringContents(llvh::StringRef str, char esc1);
};

void GenJS::printSourceText(llvh::StringRef str) {
  if (isAllASCII(str.begin(), str.end())) {
    OS_ << str;
    return;
  }
  llvh::SmallVector<char16_t, 32> utf16{};
  convertUTF8WithSurrogatesToUTF16(
      std::back_inserter(utf16), str.begin(), str.end());
  std::string utf8{};
  convertUTF16ToUTF8WithReplacements(utf8, utf16);
  OS_ << utf8;
}

void GenJS::printDirective(llvh::StringRef str) {
  // Only the quotes that were around it can't be in it without a backslash.
  char quote = '"';
  for (size_t i = 0; i < str.size(); ++i) {
    if (str[i] == '\\') {
      ++i;
    } else if (str[i] == '"') {
      quote = '\'';
      break;
    }
  }
  OS_ << quote;
  printSourceText(str);
  OS_ << quote;
}

void GenJS::printEscapedStringContents(llvh::StringRef str, char esc1) {
  for (const char *cur = str.data(), *e = str.data() + str.size(); cur < e;) {
    uint32_t cp = decodeUTF8<true>(cur, [](const llvh::Twine &) {});
    // Check for classic escapes first.
    switch (cp) {
      case '\\':
        OS_ << "\\\\";
        continue;
      case '\b':
        OS_ << "\\b";
        continue;
      case '\f':
        OS_ << "\\f";
        continue;
      case '\n':
        OS_ << "\\n";
        continue;
      case '\r':
        OS_ << "\\r";
        continue;
      case '\t':
        OS_ << "\\t";
        continue;
      case '\v':
        OS_ << "\\v";
        continue;
    }
    // Check for escaping.
    if (cp == (unsigned char)esc1) {
      OS_ << '\\' << esc1;
      continue;
    }
    // Printable.
    if (cp >= 0x20 && cp <= 0x7f) {
      OS_.write((char)cp);
      continue;
    }
    // Non-printable single byte
    if (cp < 0x100) {
      OS_ << "\\x" << llvh::format_hex_no_prefix(cp, 2);
      continue;
    }
    // Non-printable two bytes.
    if (cp < 0x10000) {
      OS_ << "\\u" << llvh::format_hex_no_prefix(cp, 4);
      continue;
    }
    // utf-32 encoded. Decode into a surrogate pair.
    uint16_t u16buf[2], *p = u16buf;
    encodeUTF16(p, cp);
    OS_ << "\\u" << llvh::format_hex_no_prefix(u16buf[0], 4) << "\\u"
        << llvh::format_hex_no_prefix(u16buf[1], 4);
  }
}

bool GenJS::needsParens(Node *child, Node *parent, Precedence prec) {
  if (getPrecedence(child) < prec)
    return true;

  // An anonymous function gets its name in `a = () => {}`, but not in
  // `(a) = () => {}`.
  if (child->getParens() != 0 && llvh::isa<IdentifierNode>(child)) {
    auto *assign = llvh::dyn_cast<AssignmentExpressionNode>(parent);
    auto *pattern = llvh::dyn_cast<AssignmentPatternNode>(parent);
    if ((assign && child == assign->_left) ||
        (pattern && child == pattern->_left))
      return true;
  }

  // for((a in b);..;..) needs parens to avoid confusing it with for(a in b).
  if (auto *bin = llvh::dyn_cast<BinaryExpressionNode>(child))
    return noIn_ && bin->_operator->str() == "in";

  if (auto *logical = llvh::dyn_cast<LogicalExpressionNode>(child)) {
    // `??` can't be mixed with `&&` and `||`.
    auto *outer = llvh::dyn_cast<LogicalExpressionNode>(parent);
    return outer &&
        (outer->_operator->str() == "??") !=
        (logical->_operator->str() == "??");
  }

  if (auto *call = llvh::dyn_cast<NewExpressionNode>(parent))
    return child == call->_callee && hasCall(child);

  // The rest is about an operand at the start.
  if (child != getLeftOperand(parent).node)
    return false;
  auto *member = llvh::dyn_cast<MemberExpressionNode>(parent);
  // `(a?.b).c` isn't the same as `a?.b.c`.
  if (isOptionalChain(child))
    return member || llvh::isa<CallExpressionNode>(parent) ||
        llvh::isa<TaggedTemplateExpressionNode>(parent);
  // In `1.x`, the period would be a part of the number.
  return member && !member->_computed && llvh::isa<NumericLiteralNode>(child);
}

Node *GenJS::getFirst(Node *expr) {
  for (;;) {
    Operand left = getLeftOperand(expr);
    if (!left.node)
      return expr;
    if (needsParens(left.node, expr, left.prec))
      return nullptr;
    expr = left.node;
  }
}

bool GenJS::joinsWithOperator(llvh::StringRef op, Node *operand) {
  Node *first = getFirst(operand);
  if (!first)
    return false;
  if (op == "-") {
    return isUnary(first, "-") || isPrefixUpdate(first, "--") ||
        isNegativeNumber(first);
  }
  if (op == "+")
    return isUnary(first, "+") || isPrefixUpdate(first, "++");
  if (op == "/")
    return llvh::isa<RegExpLiteralNode>(first);
  // `<!--` starts a comment in browsers.
  return op == "<" && isUnary(first, "!") &&
      isPrefixUpdate(llvh::cast<UnaryExpressionNode>(first)->_argument, "--");
}

} // Anonymous namespace

bool generateJS(
    llvh::raw_ostream &OS,
    SourceErrorManager &sm,
    Node *root,
    bool pretty) {
  std::string js;
  llvh::raw_string_ostream jsOS{js};
  if (!GenJS{jsOS, sm, pretty}.doIt(root))
    return false;
  OS << jsOS.str();
  return true;
}

} // namespace hermes
