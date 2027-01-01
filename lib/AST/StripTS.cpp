/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST/Config.h"

#if HERMES_PARSE_TS

#include "hermes/AST/RecursiveVisitor.h"
#include "hermes/AST/StripTS.h"

namespace hermes {

namespace {

using namespace ESTree;

/// Visitor that strips erasable TypeScript syntax from the AST.
/// Non-erasable constructs (enums, namespaces with values, parameter
/// properties, decorators of parameters, `accessor`, `import defer`,
/// `export =`, and `import =` without `type`) produce errors.
class StripTSTransformer
    : public ESTree::RecursionDepthTracker<StripTSTransformer> {
 public:
  static constexpr bool kEnableNodeListMutation = true;

  explicit StripTSTransformer(Context &context)
      : context_(context), sm_(context.getSourceErrorManager()) {}

  /// Default visitor: recurse into children.
  void visit(Node *node) {
    visitESTreeChildren(*this, node);
  }

  // --- Erasable: type assertions unwrapped to their expression ---

  void visit(TSAsExpressionNode *node, Node **ppNode) {
    // First recurse into the expression child.
    visitESTreeChildren(*this, node);
    // Replace `x as T` with just `x`.
    replaceWithExpression(node, ppNode, node->_expression);
  }

  void visit(TSTypeAssertionNode *node, Node **ppNode) {
    // First recurse into the expression child.
    visitESTreeChildren(*this, node);
    // Replace `<T>x` with just `x`.
    replaceWithExpression(node, ppNode, node->_expression);
  }

  void visit(TSSatisfiesExpressionNode *node, Node **ppNode) {
    visitESTreeChildren(*this, node);
    // Replace `x satisfies T` with just `x`.
    replaceWithExpression(node, ppNode, node->_expression);
  }

  void visit(TSNonNullExpressionNode *node, Node **ppNode) {
    visitESTreeChildren(*this, node);
    // Replace `x!` with just `x`.
    replaceWithExpression(node, ppNode, node->_expression);
  }

  void visit(TSInstantiationExpressionNode *node, Node **ppNode) {
    visitESTreeChildren(*this, node);
    // Replace `x<T>` with just `x`.
    replaceWithExpression(node, ppNode, node->_expression);
  }

  // --- Assignments: `f<T>` can't be a target, but `f` can ---

  void visit(AssignmentExpressionNode *node) {
    checkTarget(node->_left);
    visitESTreeChildren(*this, node);
  }

  void visit(AssignmentPatternNode *node) {
    checkTarget(node->_left);
    visitESTreeChildren(*this, node);
  }

  void visit(UpdateExpressionNode *node) {
    checkTarget(node->_argument);
    visitESTreeChildren(*this, node);
  }

  void visit(ForInStatementNode *node) {
    checkTarget(node->_left);
    visitESTreeChildren(*this, node);
  }

  void visit(ForOfStatementNode *node) {
    checkTarget(node->_left);
    visitESTreeChildren(*this, node);
  }

  void visit(RestElementNode *node) {
    checkTarget(node->_argument);
    visitESTreeChildren(*this, node);
  }

  // --- Erasable: type-only declarations removed from body ---

  void visit(TSTypeAliasDeclarationNode *node, Node **ppNode) {
    // Remove the entire node from its parent list.
    *ppNode = nullptr;
  }

  void visit(TSInterfaceDeclarationNode *node, Node **ppNode) {
    // Remove the entire node from its parent list.
    *ppNode = nullptr;
  }

  void visit(TSAmbientDeclarationNode *node, Node **ppNode) {
    // Remove the entire node from its parent list.
    *ppNode = nullptr;
  }

  void visit(TSNamespaceExportDeclarationNode *node, Node **ppNode) {
    // Remove the entire node from its parent list.
    *ppNode = nullptr;
  }

  void visit(TSDeclareFunctionNode *node, Node **ppNode) {
    checkNoDecoratedParameter(node);
    // Remove the entire node from its parent list.
    *ppNode = nullptr;
  }

  // --- Erasable: type-only imports/exports removed ---

  void visit(ImportDeclarationNode *node, Node **ppNode) {
    if (node->_importKind ==
        context_.getIdentifier("type").getUnderlyingPointer()) {
      *ppNode = nullptr;
      return;
    }
    visitESTreeChildren(*this, node);
  }

  void visit(ImportSpecifierNode *node, Node **ppNode) {
    // The declaration stays even if this was the only specifier, because it
    // loads the module.
    if (node->_importKind ==
        context_.getIdentifier("type").getUnderlyingPointer())
      *ppNode = nullptr;
  }

  void visit(ExportSpecifierNode *node, Node **ppNode) {
    if (node->_exportKind ==
        context_.getIdentifier("type").getUnderlyingPointer())
      *ppNode = nullptr;
  }

  void visit(ExportNamedDeclarationNode *node, Node **ppNode) {
    if (node->_exportKind ==
        context_.getIdentifier("type").getUnderlyingPointer()) {
      *ppNode = nullptr;
      return;
    }
    // Recurse into children first (the declaration may be a TS node).
    visitESTreeChildren(*this, node);
    // If the declaration was a stripped TS node (type alias/interface),
    // it will have been set to nullptr. If there are also no specifiers, or
    // only types, remove the entire export.
    if (!node->_declaration && node->_specifiers.empty() && !node->_source) {
      *ppNode = nullptr;
      return;
    }
  }

  void visit(ExportDefaultDeclarationNode *node, Node **ppNode) {
    visitESTreeChildren(*this, node);
    // The declaration was only a type.
    if (!node->_declaration)
      *ppNode = nullptr;
  }

  void visit(ExportAllDeclarationNode *node, Node **ppNode) {
    if (node->_exportKind ==
        context_.getIdentifier("type").getUnderlyingPointer()) {
      *ppNode = nullptr;
      return;
    }
    visitESTreeChildren(*this, node);
  }

  // --- Erasable: strip type annotations from identifiers ---

  void visit(IdentifierNode *node) {
    node->_typeAnnotation = nullptr;
    node->_optional = false;
  }

  // --- Erasable: strip type params/return types from functions ---

  void visit(FunctionDeclarationNode *node) {
    node->_typeParameters = nullptr;
    node->_returnType = nullptr;
    node->_predicate = nullptr;
    stripThisParameter(node->_params);
    visitESTreeChildren(*this, node);
  }

  void visit(FunctionExpressionNode *node) {
    node->_typeParameters = nullptr;
    node->_returnType = nullptr;
    node->_predicate = nullptr;
    stripThisParameter(node->_params);
    visitESTreeChildren(*this, node);
  }

  void visit(ArrowFunctionExpressionNode *node) {
    node->_typeParameters = nullptr;
    node->_returnType = nullptr;
    node->_predicate = nullptr;
    visitESTreeChildren(*this, node);
  }

  // --- Erasable: strip type params from classes ---

  void visit(ClassDeclarationNode *node) {
    node->_typeParameters = nullptr;
    node->_superTypeArguments = nullptr;
    node->_implements.clear();
    visitESTreeChildren(*this, node);
  }

  void visit(ClassExpressionNode *node) {
    node->_typeParameters = nullptr;
    node->_superTypeArguments = nullptr;
    node->_implements.clear();
    visitESTreeChildren(*this, node);
  }

  // --- Erasable: members of classes that are only types ---

  void visit(TSDeclareMethodNode *node, Node **ppNode) {
    auto *modifiers = llvh::cast<TSModifiersNode>(node->_tsModifiers);
    // Only methods can be overloaded.
    if (!modifiers->_abstract &&
        (node->_kind->str() == "get" || node->_kind->str() == "set")) {
      sm_.error(
          node->getSourceRange(),
          "an accessor that isn't abstract must have a body");
    }
    checkNoDecorator(node->_decorators);
    checkNoDecoratedParameter(llvh::cast<TSDeclareFunctionNode>(node->_value));
    *ppNode = nullptr;
  }

  void visit(TSIndexSignatureNode *node, Node **ppNode) {
    *ppNode = nullptr;
  }

  // --- Erasable: strip type annotations from class properties ---

  void visit(ClassPropertyNode *node, Node **ppNode) {
    auto *modifiers = llvh::cast_or_null<TSModifiersNode>(node->_tsModifiers);
    if (node->_declare || (modifiers && modifiers->_abstract)) {
      // The property isn't defined here.
      checkNoDecorator(node->_decorators);
      *ppNode = nullptr;
      return;
    }
    checkNoAccessor(node, modifiers);
    node->_typeAnnotation = nullptr;
    node->_optional = false;
    node->_tsModifiers = nullptr;
    visitESTreeChildren(*this, node);
  }

  void visit(ClassPrivatePropertyNode *node) {
    checkNoAccessor(
        node, llvh::cast_or_null<TSModifiersNode>(node->_tsModifiers));
    node->_typeAnnotation = nullptr;
    node->_optional = false;
    node->_tsModifiers = nullptr;
    visitESTreeChildren(*this, node);
  }

  // --- Erasable: strip type arguments from call/new/JSX expressions ---

  void visit(CallExpressionNode *node) {
    node->_typeArguments = nullptr;
    visitESTreeChildren(*this, node);
  }

  void visit(NewExpressionNode *node) {
    node->_typeArguments = nullptr;
    visitESTreeChildren(*this, node);
  }

  void visit(OptionalCallExpressionNode *node) {
    node->_typeArguments = nullptr;
    visitESTreeChildren(*this, node);
  }

#if HERMES_PARSE_JSX
  void visit(JSXOpeningElementNode *node) {
    node->_typeArguments = nullptr;
    visitESTreeChildren(*this, node);
  }
#endif

  // --- Erasable: strip type annotations from patterns ---

  void visit(ObjectPatternNode *node) {
    node->_typeAnnotation = nullptr;
    for (Node &property : node->_properties) {
      if (auto *prop = llvh::dyn_cast<PropertyNode>(&property))
        checkTarget(prop->_value);
    }
    visitESTreeChildren(*this, node);
  }

  void visit(ArrayPatternNode *node) {
    node->_typeAnnotation = nullptr;
    for (Node &element : node->_elements)
      checkTarget(&element);
    visitESTreeChildren(*this, node);
  }

  // --- Non-erasable: produce errors ---

  void visit(TSImportEqualsDeclarationNode *node, Node **ppNode) {
    if (node->_importKind ==
        context_.getIdentifier("type").getUnderlyingPointer()) {
      *ppNode = nullptr;
      return;
    }
    sm_.error(
        node->getSourceRange(),
        "TypeScript `import =` is not supported with --transform-ts");
  }

  void visit(TSExportAssignmentNode *node) {
    sm_.error(
        node->getSourceRange(),
        "TypeScript `export =` is not supported with --transform-ts");
  }

  void visit(TSEnumDeclarationNode *node) {
    sm_.error(
        node->getStartLoc(),
        "TypeScript enums are not supported with --transform-ts");
  }

  void visit(TSModuleDeclarationNode *node, Node **ppNode) {
    if (isTypeOnly(node)) {
      *ppNode = nullptr;
      return;
    }
    sm_.error(
        node->getStartLoc(),
        "TypeScript namespaces/modules are not supported with --transform-ts");
  }

  void visit(TSParameterPropertyNode *node) {
    sm_.error(
        node->getStartLoc(),
        "TypeScript parameter properties are not supported "
        "with --transform-ts");
  }

  void visit(TSDeferredImportNode *node) {
    sm_.error(
        node->getSourceRange(),
        "`import defer` is not supported with --transform-ts");
  }

  void visit(TSDecoratedParameterNode *node) {
    sm_.error(
        node->getStartLoc(),
        "TypeScript parameter decorators are not supported "
        "with --transform-ts");
  }

  void recursionDepthExceeded(Node *n) {
    sm_.error(
        n->getEndLoc(), "Too many nested expressions/statements/declarations");
  }

 private:
  /// Replace \p node with \p expr, which is a part of it. The parentheses stay,
  /// because a function doesn't get the name `a` in `(a!) = () => {}`.
  static void replaceWithExpression(Node *node, Node **ppNode, Node *expr) {
    for (unsigned i = 0, e = node->getParens(); i != e; ++i)
      expr->incParens();
    *ppNode = expr;
  }

  /// \return whether \p statement, which is in a namespace, is only a type or a
  ///   namespace with nothing but types. TypeScript creates no object for a
  ///   namespace that contains only these.
  static bool isTypeOnly(Node *statement) {
    // An alias that isn't exported. If the namespace uses it at runtime,
    // another statement isn't only a type.
    if (llvh::isa<TSImportEqualsDeclarationNode>(statement))
      return true;
    if (auto *exportNode =
            llvh::dyn_cast<ExportNamedDeclarationNode>(statement)) {
      if (!exportNode->_declaration)
        return exportNode->_exportKind->str() == "type";
      statement = exportNode->_declaration;
    }
    // `declare` before a type changes nothing.
    if (auto *ambient = llvh::dyn_cast<TSAmbientDeclarationNode>(statement)) {
      statement = ambient->_declaration;
    }
    if (auto *module = llvh::dyn_cast<TSModuleDeclarationNode>(statement)) {
      auto *block = llvh::cast_or_null<TSModuleBlockNode>(module->_body);
      if (!block)
        return true;
      for (Node &member : block->_body) {
        if (!isTypeOnly(&member))
          return false;
      }
      return true;
    }
    return llvh::isa<TSInterfaceDeclarationNode>(statement) ||
        llvh::isa<TSTypeAliasDeclarationNode>(statement);
  }

  /// Report an error if the property \p node has the modifier `accessor`, which
  /// has an effect at runtime.
  /// \param modifiers can be null.
  void checkNoAccessor(Node *node, TSModifiersNode *modifiers) {
    if (modifiers && modifiers->_accessor) {
      sm_.error(
          node->getStartLoc(),
          "accessor properties are not supported with --transform-ts");
    }
  }

  /// Report an error if there is a decorator in \p decorators. They belong to a
  /// member that is only a type, but would have an effect at runtime.
  void checkNoDecorator(NodeList &decorators) {
    if (!decorators.empty()) {
      sm_.error(
          decorators.front().getSourceRange(),
          "a member that is only a type can't have a decorator");
    }
  }

  /// Report an error for each parameter of \p node that has a decorator.
  void checkNoDecoratedParameter(TSDeclareFunctionNode *node) {
    for (Node &param : node->_params) {
      if (llvh::isa<TSDecoratedParameterNode>(&param)) {
        sm_.error(
            param.getStartLoc(),
            "a parameter of a function without a body can't have a decorator");
      }
    }
  }

  /// Report an error if a value is assigned to \p target, and it has type
  /// arguments, which are about to be removed.
  void checkTarget(Node *target) {
    for (;;) {
      if (llvh::isa<TSInstantiationExpressionNode>(target)) {
        sm_.error(
            target->getSourceRange(), "invalid assignment left-hand side");
        return;
      }
      // These are allowed, and can be around it.
      if (auto *nonNull = llvh::dyn_cast<TSNonNullExpressionNode>(target))
        target = nonNull->_expression;
      else if (auto *as = llvh::dyn_cast<TSAsExpressionNode>(target))
        target = as->_expression;
      else if (auto *sat = llvh::dyn_cast<TSSatisfiesExpressionNode>(target))
        target = sat->_expression;
      else if (auto *assertion = llvh::dyn_cast<TSTypeAssertionNode>(target))
        target = assertion->_expression;
      else
        return;
    }
  }

  /// Remove a parameter `this: T` from the start of \p params, which is only a
  /// type.
  void stripThisParameter(NodeList &params) {
    if (params.empty())
      return;
    auto *id = llvh::dyn_cast<IdentifierNode>(&params.front());
    if (id && id->_name->str() == "this")
      params.pop_front();
  }

  Context &context_;
  SourceErrorManager &sm_;
};

} // namespace

Node *stripTS(Context &context, Node *node) {
  StripTSTransformer transformer(context);
  visitESTreeNode(transformer, node, nullptr);
  if (context.getSourceErrorManager().getErrorCount())
    return nullptr;
  return node;
}

} // namespace hermes

#endif // HERMES_PARSE_TS
