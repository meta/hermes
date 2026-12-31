/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST/TS2Flow.h"

#include "hermes/AST/RecursiveVisitor.h"

#if HERMES_PARSE_TS && HERMES_PARSE_FLOW
namespace hermes {

namespace {

/// Class to validate the result of TS to Flow AST conversion.
class TS2FlowValidator {
 public:
  explicit TS2FlowValidator(Context &context) : context_(context) {}

  /// Validates the result of TS to Flow AST conversion.
  /// Reports errors via the context's source manager if validation fails.
  /// \param program the program node that went through TS to Flow conversion.
  /// \return true if there was no validation error, false otherwise.
  bool validate(ESTree::ProgramNode *program) {
    auto &sm = context_.getSourceErrorManager();
    if (sm.getErrorCount())
      return false;

    visitESTreeNodeNoReplace(*this, program);

    return sm.getErrorCount() == 0;
  }

  bool incRecursionDepth(ESTree::Node *) {
    return true;
  }

  void decRecursionDepth() {}

  void visit(ESTree::Node *node, ESTree::Node *parent) {
    // Report an error if node is a TSNode.
    if (llvh::isa<ESTree::TSNode>(node)) {
      return reportError(node, parent);
    }

    visitESTreeChildren(*this, node);
  }

 private:
  void reportError(ESTree::Node *node, ESTree::Node *parent) {
    context_.getSourceErrorManager().error(
        node->getSourceRange(),
        "ts2flow: remaining TS node " + node->getNodeName() + " in " +
            (parent ? parent->getNodeName() : "<unknown>"));
  }

  Context &context_;
};

/// Class to convert TS AST to Flow AST.
class TS2FlowConverter
    : public ESTree::RecursionDepthTracker<TS2FlowConverter> {
 public:
  TS2FlowConverter(Context &context)
      : context_(context),
        sm_(context.getSourceErrorManager()),
        thisIdent_(context.getStringTable().getIdentifier("this")) {}

  /// Convert any TS annotation nodes to Flow annotation nodes, in place.
  /// Reports errors via the context's source manager if conversion fails.
  /// \param program the top-level program node.
  /// \return the converted program node. nullptr on error.
  ESTree::ProgramNode *convert(ESTree::ProgramNode *program) {
    if (sm_.getErrorCount())
      return nullptr;

    visitESTreeNodeNoReplace(*this, program);

    if (sm_.getErrorCount())
      return nullptr;

    if (!TS2FlowValidator(context_).validate(program)) {
      return nullptr;
    }

    return program;
  }

  /// Base case: visit the node's children.
  void visit(ESTree::Node *node) {
    visitESTreeChildren(*this, node);
  }

  void visit(ESTree::IdentifierNode *node) {
    node->_typeAnnotation = convertTSNode(node->_typeAnnotation);
    visitESTreeChildren(*this, node);
  }

  void visit(ESTree::ClassPropertyNode *node) {
    visitField(node);
  }

  void visit(ESTree::ClassPrivatePropertyNode *node) {
    visitField(node);
  }

  void visit(ESTree::FunctionDeclarationNode *node) {
    visitFunction(node);
  }

  void visit(ESTree::FunctionExpressionNode *node) {
    visitFunction(node);
  }

  void visit(ESTree::ArrowFunctionExpressionNode *node) {
    visitFunction(node);
  }

  void visit(ESTree::ClassDeclarationNode *node) {
    visitClass(node);
  }

  void visit(ESTree::ClassExpressionNode *node) {
    visitClass(node);
  }

  void visit(ESTree::CallExpressionNode *node) {
    visitCall(node);
  }

  void visit(ESTree::OptionalCallExpressionNode *node) {
    visitCall(node);
  }

  void visit(ESTree::NewExpressionNode *node) {
    visitCall(node);
  }

  /// Convert an assertion stored directly in a parent's expression field.
  void visit(ESTree::TSAsExpressionNode *node, ESTree::Node **replacement) {
    if (auto *converted = convertTSNode(node))
      *replacement = converted;
  }

  /// Iterate over the given list and convert any TS nodes in the list.
  void visit(ESTree::NodeList &list, ESTree::Node *parent) {
    for (auto iter = list.begin(), end = list.end(); iter != end; ++iter) {
      auto &node = *iter;

      if (!llvh::isa<ESTree::TSNode>(node)) {
        ESTree::visitESTreeNodeNoReplace(*this, &node, parent);
        continue;
      }

      // Convert a TSNode to a matching Flow node and replace the TSNode with
      // the result node.
      if (auto *result = convertTSNode(&node)) {
        iter = list.insert(iter, *result);
        list.remove(node);
      }
    }
  }

  void recursionDepthExceeded(ESTree::Node *n) {
    sm_.error(
        n->getEndLoc(),
        "ts2flow: too many nested expressions/statements/declarations");
  }

 private:
  /// Convert the TS nodes in \p node, a public or private field of a class.
  template <typename FieldNode>
  void visitField(FieldNode *node) {
    node->_typeAnnotation = convertTSNode(node->_typeAnnotation);
    if (auto *mods =
            llvh::cast_or_null<ESTree::TSModifiersNode>(node->_tsModifiers)) {
      if (mods->_readonly || mods->_accessibility || mods->_abstract ||
          mods->_accessor) {
        sm_.error(
            node->getSourceRange(),
            "ts2flow: accessibility, readonly, abstract and accessor modifiers "
            "are not supported yet.");
      }
      node->_tsModifiers = nullptr;
    }
    visitESTreeChildren(*this, node);
  }

  /// Convert the TS nodes in \p node, a function of any kind.
  template <typename FunctionNode>
  void visitFunction(FunctionNode *node) {
    if (!node->_params.empty()) {
      // A `this` parameter without a type says nothing.
      auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(&node->_params.front());
      if (id && !id->_typeAnnotation &&
          Identifier::getFromPointer(id->_name) == thisIdent_)
        node->_params.pop_front();
    }
    node->_typeParameters = convertTSNode(node->_typeParameters);
    node->_returnType = convertTSNode(node->_returnType);
    visitESTreeChildren(*this, node);
  }

  /// Convert the TS nodes in \p node, a class declaration or expression.
  template <typename ClassNode>
  void visitClass(ClassNode *node) {
    node->_typeParameters = convertTSNode(node->_typeParameters);
    node->_superTypeArguments = convertTSNode(node->_superTypeArguments);
    // The type checker ignores this clause in Flow too.
    node->_implements.clear();
    visitESTreeChildren(*this, node);
  }

  /// Convert the TS nodes in \p node, a call of any kind or `new`.
  template <typename CallNode>
  void visitCall(CallNode *node) {
    node->_typeArguments = convertTSNode(node->_typeArguments);
    visitESTreeChildren(*this, node);
  }

  /// Converts the given node to a matching Flow node, when the given
  /// node is a TS node. Otherwise, returns the given node as is. It returns
  /// nullptr after reporting an error via the context's source manager when
  /// the conversion failed.
  ESTree::Node *convertTSNode(ESTree::Node *node) {
    if (!node || !llvh::isa<ESTree::TSNode>(node)) {
      return node;
    }

    switch (node->getKind()) {
#define CASE(KIND)             \
  case ESTree::NodeKind::KIND: \
    return convertTSNode(llvh::cast<ESTree::KIND##Node>(node));
      CASE(TSTypeAnnotation)
      CASE(TSAnyKeyword)
      CASE(TSNumberKeyword)
      CASE(TSBooleanKeyword)
      CASE(TSStringKeyword)
      CASE(TSSymbolKeyword)
      CASE(TSVoidKeyword)
      CASE(TSUndefinedKeyword)
      CASE(TSUnknownKeyword)
      CASE(TSNeverKeyword)
      CASE(TSBigIntKeyword)
      CASE(TSLiteralType)
      CASE(TSArrayType)
      CASE(TSAsExpression)
      CASE(TSTypeReference)
      CASE(TSTypeAliasDeclaration)
      CASE(TSFunctionType)
      CASE(TSTypeParameterDeclaration)
      CASE(TSTypeParameter)
      CASE(TSTypeParameterInstantiation)
#undef CASE
      default:
        sm_.error(
            node->getSourceRange(),
            "ts2flow: unsupported node conversion for " + node->getNodeName());
        return nullptr;
    }
  }

#define DEFINE_CONVERT_TSNODE_SIMPLE(TS, FLOW)          \
  ESTree::Node *convertTSNode(ESTree::TS##Node *node) { \
    return createNode<ESTree::FLOW##Node>(node);        \
  }
  DEFINE_CONVERT_TSNODE_SIMPLE(TSAnyKeyword, AnyTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSNumberKeyword, NumberTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSBooleanKeyword, BooleanTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSStringKeyword, StringTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSSymbolKeyword, SymbolTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSVoidKeyword, VoidTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSUndefinedKeyword, VoidTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSUnknownKeyword, MixedTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSNeverKeyword, EmptyTypeAnnotation)
  DEFINE_CONVERT_TSNODE_SIMPLE(TSBigIntKeyword, BigIntTypeAnnotation)
#undef DEFINE_CONVERT_TSNODE_SIMPLE

  ESTree::Node *convertTSNode(ESTree::TSTypeAnnotationNode *node) {
    return createNode<ESTree::TypeAnnotationNode>(
        node, convertTSNode(node->_typeAnnotation));
  }

  ESTree::Node *convertTSNode(ESTree::TSLiteralTypeNode *node) {
    switch (node->_literal->getKind()) {
      case ESTree::NodeKind::NullLiteral:
        return createNode<ESTree::NullLiteralTypeAnnotationNode>(node);
      case ESTree::NodeKind::NumericLiteral: {
        auto *lit = llvh::cast<ESTree::NumericLiteralNode>(node->_literal);
        return createNode<ESTree::NumberLiteralTypeAnnotationNode>(
            node, lit->_value, getRawString(lit->getSourceRange()));
      }
      case ESTree::NodeKind::StringLiteral: {
        auto *lit = llvh::cast<ESTree::StringLiteralNode>(node->_literal);
        return createNode<ESTree::StringLiteralTypeAnnotationNode>(
            node, lit->_value, getRawString(lit->getSourceRange()));
      }
      case ESTree::NodeKind::BooleanLiteral: {
        auto *lit = llvh::cast<ESTree::BooleanLiteralNode>(node->_literal);
        return createNode<ESTree::BooleanLiteralTypeAnnotationNode>(
            node, lit->_value, getRawString(lit->getSourceRange()));
      }
      case ESTree::NodeKind::BigIntLiteral: {
        auto *lit = llvh::cast<ESTree::BigIntLiteralNode>(node->_literal);
        return createNode<ESTree::BigIntLiteralTypeAnnotationNode>(
            node, lit->_bigint);
      }
      case ESTree::NodeKind::UnaryExpression: {
        // -1
        auto *minus = llvh::cast<ESTree::UnaryExpressionNode>(node->_literal);
        if (auto *lit =
                llvh::dyn_cast<ESTree::NumericLiteralNode>(minus->_argument)) {
          return createNode<ESTree::NumberLiteralTypeAnnotationNode>(
              node, -lit->_value, getRawString(minus->getSourceRange()));
        }
        LLVM_FALLTHROUGH;
      }
      default:
        sm_.error(
            node->getSourceRange(),
            "ts2flow: unsupported literal type " +
                node->_literal->getNodeName());
        return nullptr;
    }
  }

  ESTree::Node *convertTSNode(ESTree::TSArrayTypeNode *node) {
    return createNode<ESTree::ArrayTypeAnnotationNode>(
        node, convertTSNode(node->_elementType));
  }

  /// Convert an ordinary TS `as` assertion to the Flow explicit cast.
  ESTree::Node *convertTSNode(ESTree::TSAsExpressionNode *node) {
    if (auto *ref =
            llvh::dyn_cast<ESTree::TSTypeReferenceNode>(node->_typeAnnotation);
        ref && !ref->_typeParameters && ref->getParens() == 0) {
      if (auto *ident = llvh::dyn_cast<ESTree::IdentifierNode>(ref->_typeName);
          ident && ident->_name->str() == "const") {
        sm_.error(node->getSourceRange(), "ts2flow: 'as const' is unsupported");
        return nullptr;
      }
    }

    auto *type = convertTSNode(node->_typeAnnotation);
    if (!type)
      return nullptr;
    ESTree::visitESTreeNode(*this, node->_expression, node);
    return createNode<ESTree::AsExpressionNode>(node, node->_expression, type);
  }

  ESTree::Node *convertTSNode(ESTree::TSTypeReferenceNode *node) {
    return createNode<ESTree::GenericTypeAnnotationNode>(
        node, node->_typeName, convertTSNode(node->_typeParameters));
  }

  ESTree::Node *convertTSNode(ESTree::TSTypeAliasDeclarationNode *node) {
    return createNode<ESTree::TypeAliasNode>(
        node,
        node->_id,
        convertTSNode(node->_typeParameters),
        convertTSNode(node->_typeAnnotation));
  }

  ESTree::Node *convertTSNode(ESTree::TSTypeParameterDeclarationNode *node) {
    return createNode<ESTree::TypeParameterDeclarationNode>(
        node, convertTSNodes(node->_params));
  }

  ESTree::Node *convertTSNode(ESTree::TSTypeParameterInstantiationNode *node) {
    return createNode<ESTree::TypeParameterInstantiationNode>(
        node, convertTSNodes(node->_params));
  }

  ESTree::Node *convertTSNode(ESTree::TSTypeParameterNode *node) {
    ESTree::Node *bound = nullptr;
    if (node->_constraint) {
      bound = createNode<ESTree::TypeAnnotationNode>(
          node->_constraint, convertTSNode(node->_constraint));
    }
    // `in out` is the default in Flow.
    ESTree::Node *variance = nullptr;
    if (node->_in != node->_out) {
      variance = createNode<ESTree::VarianceNode>(
          node,
          context_.getIdentifier(node->_in ? "in" : "out")
              .getUnderlyingPointer());
    }
    return createNode<ESTree::TypeParameterNode>(
        node,
        llvh::cast<ESTree::IdentifierNode>(node->_name)->_name,
        node->_const,
        bound,
        variance,
        convertTSNode(node->_default),
        /* usesExtendsBound */ bound != nullptr);
  }

  /// Convert the nodes in \p list with convertTSNode(), and take them out of
  /// it.
  /// \return the converted nodes, without those that could not be converted.
  ESTree::NodeList convertTSNodes(ESTree::NodeList &list) {
    ESTree::NodeList result{};
    while (!list.empty()) {
      ESTree::Node &node = list.front();
      list.pop_front();
      if (ESTree::Node *converted = convertTSNode(&node))
        result.push_back(*converted);
    }
    return result;
  }

  ESTree::Node *convertTSNode(ESTree::TSFunctionTypeNode *node) {
    auto *typeParameters = convertTSNode(node->_typeParameters);
    auto *returnType = convertTSNode(node->_returnType);

    // Extract `this` and `...` from params if exist.
    // In TS AST, `this` and `...` are included in params, while
    // FunctionTypeAnnotation in Flow AST has them in dedicated fields.

    // `this` is a normal IdentifierNode in TS AST.
    ESTree::Node *thisNode = nullptr;
    if (!node->_params.empty()) {
      auto &firstArg = node->_params.front();
      if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(&firstArg)) {
        if (Identifier::getFromPointer(id->_name) == thisIdent_) {
          // Without a type, it says nothing.
          if (id->_typeAnnotation)
            thisNode = convertIdentifierToFunctionTypeParam(*id);
          node->_params.pop_front();
        }
      }
    }

    ESTree::Node *restNode = nullptr;
    if (!node->_params.empty()) {
      auto &lastArg = node->_params.back();
      if (auto *rest = llvh::dyn_cast<ESTree::RestElementNode>(&lastArg)) {
        restNode = convertRestElementToFunctionTypeParam(*rest);
        node->_params.pop_back();
      }
    }

    ESTree::NodeList params{};
    for (auto &param : node->_params) {
      ESTree::Node *convertedParam = nullptr;
      switch (param.getKind()) {
        case ESTree::NodeKind::Identifier:
          convertedParam = convertIdentifierToFunctionTypeParam(
              llvh::cast<ESTree::IdentifierNode>(param));
          break;
        default:
          break;
      }

      if (!convertedParam) {
        sm_.error(
            param.getSourceRange(),
            "ts2flow: failed to convert a function type node");
        return nullptr;
      }

      params.push_back(*convertedParam);
    }

    return createNode<ESTree::FunctionTypeAnnotationNode>(
        node,
        std::move(params),
        thisNode,
        returnType,
        restNode,
        typeParameters);
  }

  /// Convert the given IdentifierNode in TS AST to FunctionTypeParamNode.
  /// The given IdentifierNode may be modified and reused as the name of
  /// the returned FunctionTypeParam.
  /// \param node an IdentifierNode in TS AST.
  /// \return a FunctionTypeParamNode. nullptr on error.
  ESTree::FunctionTypeParamNode *convertIdentifierToFunctionTypeParam(
      ESTree::IdentifierNode &node) {
    // A parameter without a type is any.
    ESTree::Node *typeAnnotation = node._typeAnnotation
        ? convertTSNode(node._typeAnnotation)
        : createNode<ESTree::AnyTypeAnnotationNode>(&node);
    if (auto *typeAnnotationNode =
            llvh::dyn_cast_or_null<ESTree::TypeAnnotationNode>(
                typeAnnotation)) {
      typeAnnotation = typeAnnotationNode->_typeAnnotation;
    }
    if (!typeAnnotation) {
      sm_.error(
          node.getSourceRange(), "ts2flow: failed to convert type annotation");
      return nullptr;
    }

    bool optional = node._optional;

    // `this` doesn't have name in FunctionTypeParamNode.
    // Otherwise, reuse the given node as name.
    ESTree::Node *name = nullptr;
    if (Identifier::getFromPointer(node._name) != thisIdent_) {
      node._typeAnnotation = nullptr;
      node._optional = false;
      name = &node;
    }

    return createNode<ESTree::FunctionTypeParamNode>(
        &node, name, typeAnnotation, optional);
  }

  /// Convert the given RestElementNode in TS AST to FunctionTypeParamNode.
  /// \param node an RestElementNode in TS AST.
  /// \return a FunctionTypeParamNode. nullptr on error.
  ESTree::FunctionTypeParamNode *convertRestElementToFunctionTypeParam(
      ESTree::RestElementNode &node) {
    auto *argument = node._argument;
    switch (argument->getKind()) {
      case ESTree::NodeKind::Identifier:
        return convertIdentifierToFunctionTypeParam(
            *llvh::cast<ESTree::IdentifierNode>(argument));
      default:
        sm_.error(
            node.getSourceRange(), "ts2flow: failed to convert rest element");
        return nullptr;
    }
  }

  template <typename T, typename... Args>
  T *createNode(const ESTree::Node *src, Args &&...args) {
    auto *node = new (context_) T(std::forward<Args>(args)...);
    node->copyLocationFrom(src);
    return node;
  }

  UniqueString *getRawString(llvh::SMRange range) {
    return context_.getStringTable().getString(
        llvh::StringRef{
            range.Start.getPointer(),
            (size_t)(range.End.getPointer() - range.Start.getPointer())});
  }

  Context &context_;

  /// A reference to Context::getSourceErrorManager() for easier access.
  SourceErrorManager &sm_;

  // Memoize some keywords for convenience.
  Identifier thisIdent_;
};

} // anonymous namespace

ESTree::ProgramNode *convertTSToFlow(
    Context &context,
    ESTree::ProgramNode *program) {
  return TS2FlowConverter(context).convert(program);
}

} // namespace hermes
#endif
