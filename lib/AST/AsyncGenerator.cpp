/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST/AsyncGenerator.h"
#include "hermes/AST/TransformationsBase.h"

#include "llvh/Support/SaveAndRestore.h"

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
 * function userFunction() {
 *   return _createAsyncGenerator(
 *       _callInnerGenerator(function* (arguments) {
 *         // body containing await calls
 *       }, this, arguments),
 *       $SHBuiltin.getAsyncGeneratorPrototype());
 * }
 *
 * $SHBuiltin.getAsyncGeneratorPrototype() returns the object that the result
 * inherits from: the `prototype` property of userFunction, or
 * %AsyncGeneratorPrototype% if that isn't an object.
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
 * A return statement awaits its operand too, so that `return 1;` becomes
 *  return yield _awaitAsyncGenerator(1);
 *
 * where _awaitAsyncGenerator and _createAsyncGenerator are helper functions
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
      visitFunction(funcDecl, true);
      ESTree::NodeList params = makeWrapperParams(funcDecl);
      auto *refFunc = transformAsyncGeneratorFunction(
          funcDecl, funcDecl->_params, funcDecl->_body);

      auto *wrapper = createTransformedNode<ESTree::FunctionDeclarationNode>(
          funcDecl,
          funcDecl->_id,
          std::move(params),
          refFunc,
          nullptr,
          nullptr,
          nullptr,
          false,
          false);
      wrapper->isTransformedAsyncGenerator = true;
      *ppNode = wrapper;
    } else {
      visitFunction(funcDecl, false);
    }
  }

  void visit(ESTree::FunctionExpressionNode *funcExpr, ESTree::Node **ppNode) {
    // Lazy functions are not transformed.
    if (llvh::cast<ESTree::BlockStatementNode>(funcExpr->_body)
            ->isLazyFunctionBody)
      return;

    if (funcExpr->_async && funcExpr->_generator) {
      visitFunction(funcExpr, true);
      ESTree::NodeList params = makeWrapperParams(funcExpr);
      auto *refFunc = transformAsyncGeneratorFunction(
          funcExpr, funcExpr->_params, funcExpr->_body);

      auto *wrapper = createTransformedNode<ESTree::FunctionExpressionNode>(
          funcExpr,
          funcExpr->_id,
          std::move(params),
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
      visitFunction(funcExpr, false);
    }
  }

  void visit(ESTree::ArrowFunctionExpressionNode *arrow) {
    // Lazy functions are not transformed.
    if (auto *body = llvh::dyn_cast<ESTree::BlockStatementNode>(arrow->_body);
        body && body->isLazyFunctionBody)
      return;

    // An arrow function has its own `await`, even in an async generator.
    visitFunction(arrow, false);
  }

  void visit(ESTree::AwaitExpressionNode *awaitExpr, ESTree::Node **ppNode) {
    // Transform the functions and awaits in the operand first.
    visitESTreeChildren(*this, awaitExpr);
    if (!insideAsyncGenerator) {
      return;
    }

    *ppNode = makeAwait(awaitExpr, awaitExpr->_argument);
  }

  void visit(ESTree::ReturnStatementNode *returnStmt) {
    visitESTreeChildren(*this, returnStmt);
    // ES2025 14.10.1: a return statement of an async generator awaits its
    // operand, before it leaves any enclosing `try`. `return;` doesn't await.
    if (insideAsyncGenerator && returnStmt->_argument) {
      returnStmt->_argument =
          makeAwait(returnStmt->_argument, returnStmt->_argument);
    }
  }

  void visit(ESTree::YieldExpressionNode *yieldExpr, ESTree::Node **ppNode) {
    if (!insideAsyncGenerator) {
      visitESTreeChildren(*this, yieldExpr);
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
      // (kind=1 = delegate, 2 for return, or 3 for the argument of return if
      // the inner iterator has no such method). The wrapper exposes
      // Symbol.iterator, so IRGen's sync yield* protocol works.
      //
      // At runtime, the outer AsyncGenerator driver (resume() and onFulfilled()
      // in 04-AsyncIterator.js) sees the OverloadYield with kind=1 or 2, awaits
      // the promise, and if the inner iterator is not done, feeds the resolved
      // {value, done} back into the generator. The wrapper's "waiting" flag
      // causes the next call to return that result directly, completing the
      // sync iteration step. The cycle repeats until the inner iterator is
      // done.
      //
      // Visiting the operand first also transforms `yield* await expr`, where
      // the await must resolve before the delegation:
      //     yield* _asyncGeneratorDelegate(yield _awaitAsyncGenerator(expr))
      visitESTreeChildren(*this, yieldExpr);
      auto *delegateCall = makeHermesInternalCall(
          yieldExpr,
          "_asyncGeneratorDelegate",
          NodeVector{yieldExpr->_argument});
      *ppNode = createTransformedNode<ESTree::YieldExpressionNode>(
          yieldExpr, delegateCall, true);
      return;
    }

    // `yield` awaits its operand, so drop an `await` directly inside it.
    if (auto *awaitExpr = llvh::dyn_cast_or_null<ESTree::AwaitExpressionNode>(
            yieldExpr->_argument)) {
      yieldExpr->_argument = awaitExpr->_argument;
    }
    visitESTreeChildren(*this, yieldExpr);
  }

  void visit(ESTree::Node *node) {
    visitESTreeChildren(*this, node);
  }

 private:
  /// Transform the async generators nested anywhere in \p func, including its
  /// parameters. If \p isAsyncGenerator, also transform its own `await`,
  /// `yield` and `return`.
  void visitFunction(ESTree::FunctionLikeNode *func, bool isAsyncGenerator) {
    llvh::SaveAndRestore<bool> saveInside(
        insideAsyncGenerator, isAsyncGenerator);
    visitESTreeChildren(*this, func);
  }

  /// \return the expression that replaces an `await` of \p operand, with the
  /// location of \p srcNode.
  ESTree::Node *makeAwait(ESTree::Node *srcNode, ESTree::Node *operand) {
    auto *awaitCall = makeHermesInternalCall(
        srcNode, "_awaitAsyncGenerator", NodeVector{operand});
    return createTransformedNode<ESTree::YieldExpressionNode>(
        srcNode, awaitCall, false);
  }

  /// Make the parameters of the function that replaces the async generator
  /// \p func. The real parameters move to the inner generator, since they must
  /// be initialized there. The wrapper gets one unused identifier for each
  /// parameter counted by the `length` property of the function (ES15.1.5
  /// ExpectedArgumentCount), so that it has the same `length`.
  /// \pre the parameters of \p func have not been moved yet.
  ESTree::NodeList makeWrapperParams(ESTree::FunctionLikeNode *func) {
    ESTree::NodeList params;
    unsigned index = 0;
    for (ESTree::Node &param : ESTree::getParams(func)) {
      // A default value or a rest parameter ends the count.
      if (llvh::isa<ESTree::AssignmentPatternNode>(param) ||
          llvh::isa<ESTree::RestElementNode>(param))
        break;
      // A `this` type annotation is not a parameter.
      if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(&param);
          id && id->_name->str() == "this")
        continue;
      // The name can't be written in JS, so it can't shadow a name used in the
      // inner generator.
      llvh::SmallString<16> name;
      (llvh::Twine("?param") + llvh::Twine(index++)).toVector(name);
      params.push_back(*makeIdentifierNode(&param, name));
    }
    return params;
  }

  /// Make the body of the function that replaces the async generator
  /// \p funcNode. It calls an inner generator with the original \p params and
  /// \p body, passing it the arguments of the outer function, and returns an
  /// async generator object that drives the result.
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

    // Create the inner generator object. The helper calls
    // refFunc.apply(this, arguments), which typed mode doesn't allow here.
    auto *innerGenerator = makeHermesInternalCall(
        funcNode,
        "_callInnerGenerator",
        NodeVector{
            refFunc,
            createTransformedNode<ESTree::ThisExpressionNode>(funcNode),
            makeIdentifierNode(funcNode, "arguments")});

    // Get the prototype of the result. The spec reads the `prototype` property
    // of the function after initializing the parameters, which the call above
    // did, so this has to come second. The builtin finds the function through
    // its stack frame, so it must be called directly by the outer function.
    auto *prototype = createTransformedNode<ESTree::CallExpressionNode>(
        funcNode,
        createTransformedNode<ESTree::MemberExpressionNode>(
            funcNode,
            makeIdentifierNode(funcNode, "$SHBuiltin"),
            makeIdentifierNode(funcNode, "getAsyncGeneratorPrototype"),
            false),
        nullptr,
        ESTree::NodeList{});

    ESTree::NodeList statements = copyDirectives(body);
    statements.push_back(*createTransformedNode<ESTree::ReturnStatementNode>(
        funcNode,
        makeHermesInternalCall(
            funcNode,
            "_createAsyncGenerator",
            NodeVector{innerGenerator, prototype})));
    return createTransformedNode<ESTree::BlockStatementNode>(
        funcNode, std::move(statements), /* implicit */ false);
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
