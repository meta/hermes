/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST/AsyncGenerator.h"
#include "hermes/AST/TransformationsBase.h"

namespace hermes {

/**
 * Transforms JS async generators to generators according to babel
 * transformation
 * https://babeljs.io/docs/babel-plugin-transform-async-generator-functions
 *
 * An async generator:
 *
 * async function* userFunction(arguments) {
 *   // body containing await calls
 * }
 *
 * is transformed into:
 *
 * let userFunction = (() => {
 *      let _ref = _wrapAsyncGenerator(function* (arguments) { // body
 * containing await calls }); return function userFunction() { return
 * _ref.apply(this, arguments);
 *      };
 * })();
 *
 * userFunction also gets the directives of the body that are visible from
 * outside of the function, for example 'use strict'.
 *
 * and an await call inside the async generator body:
 *  await 1;
 *
 * is transformed into:
 *  yield _awaitAsyncGenerator(1);
 *
 * where _awaitAsyncGenerator and _wrapAsyncGenerator are helper functions
 * defined in 04-AsyncIterator.js
 *
 */
class AsyncGenerator : public TransformationsBase {
 public:
  AsyncGenerator(Context &context) : TransformationsBase(context) {}

  void visit(ESTree::FunctionDeclarationNode *funcDecl, ESTree::Node **ppNode) {
    // Lazy functions are not transformed.
    if (llvh::cast<ESTree::BlockStatementNode>(funcDecl->_body)
            ->isLazyFunctionBody)
      return;

    if (funcDecl->_async && funcDecl->_generator) {
      recurseFunctionBody(funcDecl->_body, true);
      auto *refFunc = transformAsyncGeneratorFunction(
          funcDecl, funcDecl->_params, funcDecl->_body);

      auto *wrapper = createTransformedNode<ESTree::FunctionDeclarationNode>(
          funcDecl,
          funcDecl->_id,
          std::move(funcDecl->_params),
          refFunc,
          nullptr,
          nullptr,
          nullptr,
          false,
          false);
      wrapper->isTransformedAsyncGenerator = true;
      *ppNode = wrapper;
    } else {
      recurseFunctionBody(funcDecl->_body, false);
    }
  }

  void visit(ESTree::FunctionExpressionNode *funcExpr, ESTree::Node **ppNode) {
    // Lazy functions are not transformed.
    if (llvh::cast<ESTree::BlockStatementNode>(funcExpr->_body)
            ->isLazyFunctionBody)
      return;

    if (funcExpr->_async && funcExpr->_generator) {
      recurseFunctionBody(funcExpr->_body, true);
      auto *refFunc = transformAsyncGeneratorFunction(
          funcExpr, funcExpr->_params, funcExpr->_body);

      auto *wrapper = createTransformedNode<ESTree::FunctionExpressionNode>(
          funcExpr,
          funcExpr->_id,
          std::move(funcExpr->_params),
          refFunc,
          nullptr,
          nullptr,
          nullptr,
          false,
          false);
      wrapper->isMethodDefinition = funcExpr->isMethodDefinition;
      wrapper->isTransformedAsyncGenerator = true;
      *ppNode = wrapper;
    } else {
      recurseFunctionBody(funcExpr->_body, false);
    }
  }

  void visit(ESTree::ArrowFunctionExpressionNode *arrowFunc) {
    // An arrow function can't be a generator, so an await inside it belongs
    // to the arrow itself, even when the arrow is nested in an async
    // generator. Pass the whole arrow, because an expression body can itself
    // be an async generator that needs transforming.
    recurseFunctionBody(arrowFunc, false);
  }

  void visit(ESTree::AwaitExpressionNode *awaitExpr, ESTree::Node **ppNode) {
    if (!insideAsyncGenerator) {
      return;
    }

    auto *awaitCall = makeHermesInternalCall(
        awaitExpr, "_awaitAsyncGenerator", NodeVector{awaitExpr->_argument});
    *ppNode = createTransformedNode<ESTree::YieldExpressionNode>(
        awaitExpr, awaitCall, false);
  }

  void visit(ESTree::YieldExpressionNode *yieldExpr, ESTree::Node **ppNode) {
    if (!insideAsyncGenerator) {
      return;
    }

    if (yieldExpr->_delegate) {
      // Transform:  yield* expr
      //        to:  yield* _asyncGeneratorDelegate(expr)
      //
      // Problem: this async generator has been converted to a regular
      // generator. IRGen compiles `yield*` via genYieldStarExpr, which
      // calls emitGetIteratorSlow → Symbol.iterator. But the argument
      // is typically an async iterable that only has Symbol.asyncIterator,
      // so the lookup returns undefined → TypeError.
      //
      // Solution: _asyncGeneratorDelegate (04-AsyncIterator.js) wraps the
      // async iterable in a sync iterator facade. The wrapper's next/throw/
      // return methods call the corresponding method on the inner async
      // iterator and wrap the resulting promise in OverloadYield(promise, 1)
      // (kind=1 = delegate). The wrapper exposes Symbol.iterator, so IRGen's
      // sync yield* protocol works.
      //
      // At runtime, the outer AsyncGenerator driver (AsyncGenerator.resume)
      // sees the OverloadYield with kind=1, resolves the promise, and if
      // the inner iterator is not done, feeds the resolved {value, done}
      // back into the generator. The wrapper's "waiting" flag causes the
      // next call to return that result directly, completing the sync
      // iteration step. The cycle repeats until the inner iterator is done.
      //
      // Special case: yield* await expr
      //   The await must resolve before delegation. visit() only recurses
      //   into children of _argument, so a direct AwaitExpression isn't
      //   transformed. We handle it explicitly:
      //     yield* await expr
      //       → yield* _asyncGeneratorDelegate(yield
      //       _awaitAsyncGenerator(expr))
      //   The inner yield awaits the promise via the AsyncGenerator driver,
      //   then the resolved iterable is passed to _asyncGeneratorDelegate.
      visit(yieldExpr->_argument);
      ESTree::Node *delegateArg = yieldExpr->_argument;
      if (auto *awaitExpr = llvh::dyn_cast_or_null<ESTree::AwaitExpressionNode>(
              delegateArg)) {
        auto *awaitCall = makeHermesInternalCall(
            yieldExpr,
            "_awaitAsyncGenerator",
            NodeVector{awaitExpr->_argument});
        delegateArg = createTransformedNode<ESTree::YieldExpressionNode>(
            yieldExpr, awaitCall, false);
      }
      auto *delegateCall = makeHermesInternalCall(
          yieldExpr, "_asyncGeneratorDelegate", NodeVector{delegateArg});
      *ppNode = createTransformedNode<ESTree::YieldExpressionNode>(
          yieldExpr, delegateCall, true);
      return;
    }

    auto awaitExpr = llvh::dyn_cast_or_null<ESTree::AwaitExpressionNode>(
        yieldExpr->_argument);
    if (awaitExpr) {
      visitESTreeNode(*this, awaitExpr->_argument, awaitExpr);
      *ppNode = createTransformedNode<ESTree::YieldExpressionNode>(
          yieldExpr, awaitExpr->_argument, false);
      return;
    }
    // Any other operand may still contain an await, e.g. `yield [await x]`.
    visitESTreeChildren(*this, yieldExpr);
  }

  void visit(ESTree::Node *node) {
    visitESTreeChildren(*this, node);
  }

 private:
  void recurseFunctionBody(ESTree::Node *body, bool insideAsyncGenerator) {
    // recursively transforms all nested async generators and async expressions
    bool oldInsideAsyncGenerator = this->insideAsyncGenerator;
    this->insideAsyncGenerator = insideAsyncGenerator;
    visitESTreeChildren(*this, body);
    this->insideAsyncGenerator = oldInsideAsyncGenerator;
  }

  ESTree::Node *transformAsyncGeneratorFunction(
      ESTree::Node *funcNode,
      ESTree::NodeList &params,
      ESTree::Node *body) {
    auto *refFunc = createTransformedNode<ESTree::FunctionExpressionNode>(
        funcNode,
        nullptr, // id is null for anonymous function
        std::move(params), // params
        body,
        nullptr, // typeParameters
        nullptr, // returnType
        nullptr, // predicate
        true, // generator
        false); // async
    refFunc->isAsyncGeneratorBody = true;
    // The parameters of a method must have different names.
    refFunc->isMethodDefinition =
        llvh::cast<ESTree::FunctionLikeNode>(funcNode)->isMethodDefinition;

    auto *wrappedRef = isBodyEmpty(body)
        ? refFunc
        : makeHermesInternalCall(
              funcNode, "_wrapAsyncGenerator", NodeVector{refFunc});

    // Create a function body that calls apply on the wrapped function
    ESTree::NodeList statements = copyDirectives(body);
    statements.push_back(*createTransformedNode<ESTree::ReturnStatementNode>(
        funcNode,
        createTransformedNode<ESTree::CallExpressionNode>(
            funcNode,
            createTransformedNode<ESTree::MemberExpressionNode>(
                funcNode,
                wrappedRef,
                makeIdentifierNode(funcNode, "apply"),
                false),
            nullptr,
            NodeVector{
                createTransformedNode<ESTree::ThisExpressionNode>(funcNode),
                makeIdentifierNode(funcNode, "arguments")}
                .toNodeList())));
    auto appliedBody = createTransformedNode<ESTree::BlockStatementNode>(
        funcNode, std::move(statements), /* implicit */ false);

    return appliedBody;
  }

  /// \return copies of the directives at the start of \p body that the outer
  /// function needs: those for the strict mode and for the result of
  /// toString().
  ESTree::NodeList copyDirectives(ESTree::Node *body) {
    ESTree::NodeList directives;
    for (ESTree::Node &statement :
         llvh::cast<ESTree::BlockStatementNode>(body)->_body) {
      auto *directive =
          llvh::dyn_cast<ESTree::ExpressionStatementNode>(&statement);
      if (!directive || !directive->_directive)
        break;
      if (!llvh::is_contained(
              {"use strict", "show source", "hide source", "sensitive"},
              directive->_directive->str()))
        continue;
      auto *literal =
          llvh::cast<ESTree::StringLiteralNode>(directive->_expression);
      directives.push_back(
          *createTransformedNode<ESTree::ExpressionStatementNode>(
              directive,
              createTransformedNode<ESTree::StringLiteralNode>(
                  literal, literal->_value),
              directive->_directive));
    }
    return directives;
  }

  bool isBodyEmpty(ESTree::Node *body) {
    auto *blockStmt = llvh::dyn_cast<ESTree::BlockStatementNode>(body);
    return blockStmt && blockStmt->_body.empty();
  }

  ESTree::Node *getHermesInternalIdentifier(ESTree::Node *srcNode) override {
    ESTree::Node *id =
        makeIdentifierNode(srcNode, "HermesAsyncIteratorsInternal");
    llvh::cast<ESTree::IdentifierNode>(id)->setIgnoresWith();
    return id;
  };

  bool insideAsyncGenerator = false;
};

ESTree::Node *transformAsyncGenerators(Context &context, ESTree::Node *node) {
  AsyncGenerator transformer(context);
  visitESTreeNode(transformer, node, nullptr);
  return node;
}

} // namespace hermes
