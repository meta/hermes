/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "JSParserImpl.h"

#include "hermes/AST/ESTreeJSONDumper.h"
#include "hermes/Support/PerfSection.h"

#include "llvh/Support/SaveAndRestore.h"

namespace hermes {
namespace parser {
namespace detail {

#if HERMES_PARSE_TS

Optional<ESTree::Node *> JSParserImpl::parseTypeAnnotationTS(
    Optional<SMLoc> wrappedStart) {
  SMLoc start = tok_->getStartLoc();
  ESTree::Node *result = nullptr;

  bool isAbstract = false;
  if (check(kw_.identAbstract)) {
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext && *optNext == TokenKind::rw_new) {
      isAbstract = true;
      advance(JSLexer::GrammarContext::Type);
    }
  }
  if (check(TokenKind::rw_new)) {
    advance(JSLexer::GrammarContext::Type);
    ESTree::Node *typeParams = nullptr;
    if (check(TokenKind::less)) {
      auto optTypeParams = parseTSTypeParameters();
      if (!optTypeParams)
        return None;
      typeParams = *optTypeParams;
    }
    if (!need(
            TokenKind::l_paren, "in constructor type", "start of type", start))
      return None;
    auto optResult = parseTSFunctionType(
        start, typeParams, IsConstructorType::Yes, isAbstract);
    if (!optResult)
      return None;
    result = *optResult;
  } else if (check(TokenKind::less)) {
    auto optTypeParams = parseTSTypeParameters();
    if (!optTypeParams)
      return None;
    if (!need(TokenKind::l_paren, "in function type", "start of type", start))
      return None;
    auto optResult =
        parseTSFunctionType(start, *optTypeParams, IsConstructorType::No);
    if (!optResult)
      return None;
    result = *optResult;
  } else {
    bool isFunction = false;
    if (check(TokenKind::l_paren)) {
      Optional<bool> optIsFunction = checkTSFunctionType();
      if (!optIsFunction)
        return None;
      isFunction = *optIsFunction;
    }
    auto optResult = isFunction
        ? parseTSFunctionType(start, nullptr, IsConstructorType::No)
        : parseTSUnionType();
    if (!optResult)
      return None;
    result = *optResult;
  }

  ESTree::Node *extendsType = parsedExtendsTypeTS_;
  parsedExtendsTypeTS_ = nullptr;
  if (!extendsType && !inExtendsTypeTS_ &&
      !lexer_.isNewLineBeforeCurrentToken() &&
      checkAndEat(TokenKind::rw_extends, JSLexer::GrammarContext::Type)) {
    CHECK_RECURSION;
    llvh::SaveAndRestore<bool> saveInExtends(inExtendsTypeTS_, true);
    auto optExtends = parseTypeAnnotationTS();
    if (!optExtends)
      return None;
    extendsType = *optExtends;
  }

  if (extendsType) {
    // Parse the rest of a conditional type.
    CHECK_RECURSION;
    if (!eat(
            TokenKind::question,
            JSLexer::GrammarContext::Type,
            "in conditional type",
            "start of type",
            start))
      return None;

    auto optTrue = parseTypeAnnotationTS();
    if (!optTrue)
      return None;
    if (!eat(
            TokenKind::colon,
            JSLexer::GrammarContext::Type,
            "in conditional type",
            "start of type",
            start))
      return None;

    auto optFalse = parseTypeAnnotationTS();
    if (!optFalse)
      return None;

    result = setLocation(
        start,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSConditionalTypeNode(
            result, extendsType, *optTrue, *optFalse));
  }

  if (wrappedStart)
    return setLocation(
        *wrappedStart,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSTypeAnnotationNode(result));

  return result;
}

Optional<ESTree::Node *> JSParserImpl::parseReturnTypeAnnotationTS(
    Optional<SMLoc> wrappedStart) {
  llvh::SaveAndRestore<bool> saveInExtends(inExtendsTypeTS_, false);
  if (!check(TokenKind::identifier))
    return parseTypeAnnotationTS(wrappedStart);

  // Check for `x is T`, which requires backtracking.
  JSLexer::SavePoint savePoint{&lexer_};
  SMLoc start = tok_->getStartLoc();
  ESTree::Node *name = setLocation(
      tok_,
      tok_,
      new (context_)
          ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
  {
    // Collect messages, so that an error in the next token isn't reported twice
    // when restoring the save point.
    CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
    advance(JSLexer::GrammarContext::Type);
    if (check(isIdent_) && !lexer_.isNewLineBeforeCurrentToken()) {
      collect.setDiscardMessages(false);
    } else {
      savePoint.restore();
      name = nullptr;
    }
  }
  if (!name)
    return parseTypeAnnotationTS(wrappedStart);

  auto optPredicate = parseTSTypePredicate(start, name, /* asserts */ false);
  if (!optPredicate || !wrappedStart)
    return optPredicate;
  return setLocation(
      *wrappedStart,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeAnnotationNode(*optPredicate));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypePredicate(
    SMLoc start,
    ESTree::Node *name,
    bool asserts) {
  assert((asserts || check(isIdent_)) && "the predicate has no 'is'");
  CHECK_RECURSION;
  ESTree::Node *type = nullptr;
  if (check(isIdent_)) {
    SMLoc isLoc = advance(JSLexer::GrammarContext::Type).Start;
    auto optType = parseTypeAnnotationTS(isLoc);
    if (!optType)
      return None;
    type = *optType;
  }
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypePredicateNode(name, type, asserts));
}

Optional<ESTree::Node *> JSParserImpl::parseTSUnionType() {
  SMLoc start = tok_->getStartLoc();
  checkAndEat(TokenKind::pipe, JSLexer::GrammarContext::Type);

  auto optFirst = parseTSIntersectionType();
  if (!optFirst)
    return None;

  if (!check(TokenKind::pipe)) {
    // Done with the union, move on.
    return *optFirst;
  }

  ESTree::NodeList types{};
  types.push_back(**optFirst);

  while (checkAndEat(TokenKind::pipe, JSLexer::GrammarContext::Type)) {
    auto optInt = parseTSIntersectionType();
    if (!optInt)
      return None;
    types.push_back(**optInt);
  }

  SMLoc end = getTypeEndLocTS(&types.back());
  return setLocation(
      start, end, new (context_) ESTree::TSUnionTypeNode(std::move(types)));
}

Optional<ESTree::Node *> JSParserImpl::parseTSIntersectionType() {
  SMLoc start = tok_->getStartLoc();
  checkAndEat(TokenKind::amp, JSLexer::GrammarContext::Type);

  auto optFirst = parseTSTypeOperator();
  if (!optFirst)
    return None;

  if (!check(TokenKind::amp)) {
    // Done with the union, move on.
    return *optFirst;
  }

  ESTree::NodeList types{};
  types.push_back(**optFirst);

  while (checkAndEat(TokenKind::amp, JSLexer::GrammarContext::Type)) {
    auto optInt = parseTSTypeOperator();
    if (!optInt)
      return None;
    types.push_back(**optInt);
  }

  SMLoc end = getTypeEndLocTS(&types.back());
  return setLocation(
      start,
      end,
      new (context_) ESTree::TSIntersectionTypeNode(std::move(types)));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeOperator() {
  if (check(inferIdent_))
    return parseTSInferType();
  if (!checkN(keyofIdent_, readonlyIdent_, uniqueIdent_))
    return parseTSPostfixType();

  CHECK_RECURSION;
  UniqueString *op = tok_->getIdentifier();
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;
  auto optType = parseTSTypeOperator();
  if (!optType)
    return None;
  ESTree::Node *type = *optType;
  // As in TypeScript, these operands must not be in parentheses either.
  if (op == readonlyIdent_ &&
      (type->getParens() != 0 ||
       !(llvh::isa<ESTree::TSArrayTypeNode>(type) ||
         llvh::isa<ESTree::TSTupleTypeNode>(type)))) {
    error(
        type->getSourceRange(),
        "'readonly' is only allowed for array and tuple types");
  } else if (
      op == uniqueIdent_ &&
      (type->getParens() != 0 ||
       !llvh::isa<ESTree::TSSymbolKeywordNode>(type))) {
    error(type->getSourceRange(), "'symbol' expected after 'unique'");
  }
  return setLocation(
      start,
      getTypeEndLocTS(type),
      new (context_) ESTree::TSTypeOperatorNode(op, type));
}

Optional<ESTree::Node *> JSParserImpl::parseTSInferType() {
  assert(check(inferIdent_));
  CHECK_RECURSION;
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  if (!need(TokenKind::identifier, "after 'infer'", "start of type", start))
    return None;
  SMRange nameRange = tok_->getSourceRange();
  ESTree::Node *name = setLocation(
      tok_,
      tok_,
      new (context_)
          ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  ESTree::Node *constraint = nullptr;
  SMLoc end = nameRange.End;
  if (check(TokenKind::rw_extends)) {
    bool hasNewLine = lexer_.isNewLineBeforeCurrentToken();
    SMRange extendsRange = advance(JSLexer::GrammarContext::Type);
    Optional<ESTree::Node *> optType;
    {
      llvh::SaveAndRestore<bool> saveInExtends(inExtendsTypeTS_, true);
      optType = parseTypeAnnotationTS();
    }
    if (!optType)
      return None;
    if (!inExtendsTypeTS_ && check(TokenKind::question)) {
      // `infer U` is the type that a conditional type checks, or the end of it.
      if (hasNewLine) {
        error(extendsRange, "'extends' of a conditional type on a new line");
        return None;
      }
      assert(!parsedExtendsTypeTS_ && "the type must have been used");
      parsedExtendsTypeTS_ = *optType;
    } else {
      constraint = *optType;
      end = getPrevTokenEndLoc();
    }
  }

  return setLocation(
      start,
      end,
      new (context_) ESTree::TSInferTypeNode(setLocation(
          nameRange,
          end,
          new (context_) ESTree::TSTypeParameterNode(
              name, constraint, nullptr, false, false, false))));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTupleType() {
  assert(check(TokenKind::l_square));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  ESTree::NodeList types{};

  while (!check(TokenKind::r_square)) {
    auto optType = parseTSTupleElement();
    if (!optType)
      return None;
    types.push_back(**optType);

    if (!checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type))
      break;
  }

  if (!need(
          TokenKind::r_square,
          "at end of tuple type annotation",
          "start of tuple",
          start))
    return None;

  return setLocation(
      start,
      advance(JSLexer::GrammarContext::Type).End,
      new (context_) ESTree::TSTupleTypeNode(std::move(types)));
}

bool JSParserImpl::checkTSTupleElementName() {
  if (!check(TokenKind::identifier) && !tok_->isResWord())
    return false;
  OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
  if (!optNext || *optNext != TokenKind::question)
    return optNext && *optNext == TokenKind::colon;

  // `T?` is a type, but `x?:` is a name.
  JSLexer::SavePoint savePoint{&lexer_};
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
  advance(JSLexer::GrammarContext::Type);
  advance(JSLexer::GrammarContext::Type);
  bool result = check(TokenKind::colon);
  savePoint.restore();
  return result;
}

/// \return whether `?` can follow \p type in a tuple. If not, it would belong
/// to a part of the type.
static bool canBeOptionalTupleElement(ESTree::Node *type) {
  if (type->getParens() != 0)
    return true;
  switch (type->getKind()) {
    case ESTree::NodeKind::TSUnionType:
    case ESTree::NodeKind::TSIntersectionType:
    case ESTree::NodeKind::TSTypeOperator:
    case ESTree::NodeKind::TSInferType:
    case ESTree::NodeKind::TSFunctionType:
    case ESTree::NodeKind::TSConstructorType:
    case ESTree::NodeKind::TSConditionalType:
      return false;
    default:
      return true;
  }
}

Optional<ESTree::Node *> JSParserImpl::parseTSTupleElement() {
  SMLoc start = tok_->getStartLoc();
  bool isRest =
      checkAndEat(TokenKind::dotdotdot, JSLexer::GrammarContext::Type);
  SMLoc elementStart = tok_->getStartLoc();

  ESTree::Node *label = nullptr;
  bool optional = false;
  if (checkTSTupleElementName()) {
    label = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::IdentifierNode(
            tok_->getResWordOrIdentifier(), nullptr, false));
    advance(JSLexer::GrammarContext::Type);
    optional = checkAndEat(TokenKind::question, JSLexer::GrammarContext::Type);
    advance(JSLexer::GrammarContext::Type);
  }

  auto optType = parseTypeAnnotationTS();
  if (!optType)
    return None;
  ESTree::Node *element = *optType;

  if (label) {
    element = setLocation(
        elementStart,
        getPrevTokenEndLoc(),
        new (context_)
            ESTree::TSNamedTupleMemberNode(label, element, optional));
  } else if (
      check(TokenKind::question) && !lexer_.isNewLineBeforeCurrentToken()) {
    if (!canBeOptionalTupleElement(element)) {
      error(
          element->getSourceRange(),
          "this type must be in parentheses before '?'");
    }
    optional = true;
    advance(JSLexer::GrammarContext::Type);
    element = setLocation(
        elementStart,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSOptionalTypeNode(element));
  }

  if (!isRest)
    return element;
  if (optional)
    error(element->getSourceRange(), "a rest element can't be optional");
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSRestTypeNode(element));
}

Optional<ESTree::Node *> JSParserImpl::parseTSFunctionType(
    SMLoc start,
    ESTree::Node *typeParams,
    IsConstructorType isConstructorType,
    bool isAbstract) {
  assert(check(TokenKind::l_paren));
  CHECK_RECURSION;

  // ( ParamList ) => Type
  // ^
  ESTree::NodeList params{};
  if (!parseTSFunctionTypeParams(start, params))
    return None;

  if (!eat(
          TokenKind::equalgreater,
          JSLexer::GrammarContext::Type,
          "in function type",
          "start of function",
          start))
    return None;

  auto optReturnType = parseReturnTypeAnnotationTS();
  if (!optReturnType)
    return None;

  if (isConstructorType == IsConstructorType::Yes) {
    return setLocation(
        start,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSConstructorTypeNode(
            std::move(params), *optReturnType, typeParams, isAbstract));
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSFunctionTypeNode(
          std::move(params), *optReturnType, typeParams));
}

Optional<bool> JSParserImpl::checkTSFunctionType() {
  assert(check(TokenKind::l_paren));
  const char *parenLoc = tok_->getStartLoc().getPointer();
  auto it = tsFunctionTypeWithPattern_.find(parenLoc);
  if (it != tsFunctionTypeWithPattern_.end())
    return it->second;

  JSLexer::SavePoint savePoint{&lexer_};
  uint64_t savedRecHits = recursionLimitHitCount_;
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
  bool hasPattern = false;

  // Consume the tokens up to the one that decides.
  auto checkTokens = [this, &collect, &hasPattern]() {
    advance(JSLexer::GrammarContext::Type);
    if (check(TokenKind::r_paren, TokenKind::dotdotdot))
      return true;

    // The first parameter, without its type.
    while (checkTSParameterModifier())
      advance(JSLexer::GrammarContext::Type);
    if (check(TokenKind::l_brace, TokenKind::l_square)) {
      // An object or tuple type can look like a pattern.
      hasPattern = true;
      if (!parseBindingPattern(Param{}, AllowTypeAnnotation::No) ||
          collect.hasErrors())
        return false;
    } else if (checkN(
                   TokenKind::identifier,
                   TokenKind::rw_this,
                   TokenKind::rw_static,
                   TokenKind::rw_yield)) {
      advance(JSLexer::GrammarContext::Type);
    } else {
      return false;
    }

    if (checkN(
            TokenKind::colon,
            TokenKind::comma,
            TokenKind::question,
            TokenKind::equal))
      return true;
    // It could be a type or a parameter: `(x)` or `(x) => T`.
    return checkAndEat(TokenKind::r_paren, JSLexer::GrammarContext::Type) &&
        check(TokenKind::equalgreater);
  };
  bool result = checkTokens();

  if (recursionLimitHitCount_ != savedRecHits) {
    // The pattern is nested too deeply. Report that here. Parsing it again
    // would hit the limit again, and take exponential time.
    assert(
        (collect.hasErrors() || sm_.isErrorLimitReached()) &&
        "a discarded error must not be counted");
    collect.setDiscardMessages(false);
    return None;
  }
  savePoint.restore();
  if (hasPattern)
    tsFunctionTypeWithPattern_.try_emplace(parenLoc, result);
  return result;
}

bool JSParserImpl::parseTSFunctionTypeParams(
    SMLoc start,
    ESTree::NodeList &params) {
  assert(check(TokenKind::l_paren));

  advance(JSLexer::GrammarContext::Type);

  bool hasNext = true;
  if (check(TokenKind::rw_this)) {
    SMRange thisRange = advance(JSLexer::GrammarContext::Type);
    if (check(TokenKind::question)) {
      error(thisRange, "'this' constraint may not be optional");
      return false;
    }
    ESTree::Node *type = nullptr;
    if (check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optType = parseTypeAnnotationTS(annotStart);
      if (!optType)
        return false;
      type = *optType;
    }
    params.push_back(*setLocation(
        thisRange,
        getPrevTokenEndLoc(),
        new (context_)
            ESTree::IdentifierNode(thisIdent_, type, /* optional */ false)));
    hasNext = checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type);
  }

  while (hasNext && !check(TokenKind::r_paren)) {
    if (check(TokenKind::dotdotdot)) {
      // This must be the last one, without a comma after it.
      auto optRest = parseBindingRestElement(Param{});
      if (!optRest)
        return false;
      params.push_back(**optRest);
      break;
    }

    auto optParam = parseTSParameter(Param{});
    if (!optParam)
      return false;
    params.push_back(**optParam);
    hasNext = checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type);
  }

  if (!eat(
          TokenKind::r_paren,
          JSLexer::GrammarContext::Type,
          "at end of function type parameters",
          "start of parameters",
          start))
    return false;

  return true;
}

ESTree::TSModifiersNode *JSParserImpl::parseTSClassMemberModifiers(
    bool &isStatic,
    bool &declare) {
  auto *modifiers = new (context_)
      ESTree::TSModifiersNode(nullptr, false, false, false, false, false);
  for (;;) {
    bool isStaticToken = check(TokenKind::rw_static);
    if (!isStaticToken &&
        !checkN(
            TokenKind::rw_public,
            TokenKind::rw_private,
            TokenKind::rw_protected,
            readonlyIdent_,
            kw_.identOverride,
            kw_.identAbstract,
            kw_.identAccessor,
            kw_.identDeclare))
      return modifiers;
    // The second `static` is a name.
    if (isStaticToken && isStatic)
      return modifiers;

    // As in TypeScript, the next token can be on another line only for
    // `static`.
    OptValue<TokenKind> optNext = isStaticToken ? lexer_.lookahead1<false>(None)
                                                : lexer_.lookahead1<true>(None);
    if (!optNext)
      return modifiers;
    switch (*optNext) {
      case TokenKind::l_brace:
        // Only a static block can follow.
        if (!isStaticToken)
          return modifiers;
        break;
      // The name.
      case TokenKind::identifier:
      case TokenKind::private_identifier:
      case TokenKind::string_literal:
      case TokenKind::numeric_literal:
      case TokenKind::bigint_literal:
      case TokenKind::l_square:
      // A generator.
      case TokenKind::star:
        // Also names or other modifiers.
#define RESWORD(name) case TokenKind::rw_##name:
#include "hermes/Parser/TokenKinds.def"
        break;
      default:
        return modifiers;
    }

    if (isStaticToken)
      isStatic = true;
    else if (check(readonlyIdent_))
      modifiers->_readonly = true;
    else if (check(kw_.identOverride))
      modifiers->_override = true;
    else if (check(kw_.identAbstract))
      modifiers->_abstract = true;
    else if (check(kw_.identAccessor))
      modifiers->_accessor = true;
    else if (check(kw_.identDeclare))
      declare = true;
    else
      modifiers->_accessibility = tok_->getResWordIdentifier();
    advance();
  }
}

bool JSParserImpl::checkTSParameterModifier() {
  if (!checkN(
          TokenKind::rw_static,
          staticIdent_,
          TokenKind::rw_export,
          readonlyIdent_,
          kw_.identOverride,
          TokenKind::rw_public,
          publicIdent_,
          TokenKind::rw_private,
          privateIdent_,
          TokenKind::rw_protected,
          protectedIdent_))
    return false;
  // As in TypeScript, the next token can be on another line only for these.
  OptValue<TokenKind> optNext =
      checkN(TokenKind::rw_static, staticIdent_, TokenKind::rw_export)
      ? lexer_.lookahead1<false>(None)
      : lexer_.lookahead1<true>(None);
  if (!optNext)
    return false;
  switch (*optNext) {
    // A name or a pattern.
    case TokenKind::identifier:
    case TokenKind::rw_yield:
    case TokenKind::l_brace:
    case TokenKind::l_square:
    // Another modifier, or a name.
    case TokenKind::rw_static:
    case TokenKind::rw_export:
    case TokenKind::rw_public:
    case TokenKind::rw_private:
    case TokenKind::rw_protected:
      return true;
    default:
      return false;
  }
}

Optional<ESTree::TSDecoratedParameterNode *>
JSParserImpl::parseTSDecoratedParameter(Param param, bool outerParamAwait) {
  assert(check(TokenKind::at));
  SMLoc start = tok_->getStartLoc();
  ESTree::NodeList decorators{};
  {
    // `yield` still belongs to the function, as in TypeScript.
    llvh::SaveAndRestore<bool> saveParamAwait(paramAwait_, outerParamAwait);
    if (!parseDecoratorList(decorators))
      return None;
  }
  auto optParam = check(TokenKind::dotdotdot) ? parseBindingRestElement(param)
                                              : parseTSParameter(param);
  if (!optParam)
    return None;
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::TSDecoratedParameterNode(std::move(decorators), *optParam));
}

Optional<ESTree::Node *> JSParserImpl::parseTSParameter(Param param) {
  SMLoc start = tok_->getStartLoc();

  ESTree::NodeLabel accessibilityNode = nullptr;
  bool readonlyNode = false;
  bool staticNode = false;
  bool exportNode = false;
  bool overrideNode = false;

  while (checkTSParameterModifier()) {
    if (!staticNode && checkN(TokenKind::rw_static, staticIdent_)) {
      staticNode = true;
    } else if (!exportNode && check(TokenKind::rw_export)) {
      exportNode = true;
    } else if (!readonlyNode && check(readonlyIdent_)) {
      readonlyNode = true;
    } else if (!overrideNode && check(kw_.identOverride)) {
      overrideNode = true;
    } else if (
        !accessibilityNode && checkN(TokenKind::rw_public, publicIdent_)) {
      accessibilityNode = publicIdent_;
    } else if (
        !accessibilityNode && checkN(TokenKind::rw_private, privateIdent_)) {
      accessibilityNode = privateIdent_;
    } else if (
        !accessibilityNode &&
        checkN(TokenKind::rw_protected, protectedIdent_)) {
      accessibilityNode = protectedIdent_;
    } else {
      // A modifier of the same kind came before it.
      break;
    }
    advance(JSLexer::GrammarContext::Type);
  }

  auto optParam =
      parseBindingElement(param, AllowTypeAnnotation::YesOrOptional);
  if (!optParam)
    return None;

  if (accessibilityNode || readonlyNode || staticNode || exportNode ||
      overrideNode) {
    return setLocation(
        start,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSParameterPropertyNode(
            *optParam,
            accessibilityNode,
            readonlyNode,
            staticNode,
            exportNode,
            overrideNode));
  }

  return *optParam;
}

Optional<ESTree::Node *> JSParserImpl::parseTSDeclaration() {
  assert(checkDeclaration());

  SMLoc start = tok_->getStartLoc();

  if (checkN(TokenKind::rw_interface, interfaceIdent_)) {
    return parseTSInterfaceDeclaration();
  }

  if (checkAndEat(typeIdent_, JSLexer::GrammarContext::Type)) {
    return parseTSTypeAliasDeclaration(start);
  }

  if (checkN(namespaceIdent_, kw_.identModule, kw_.identGlobal))
    return parseTSModuleDeclaration();

  if (checkAndEat(kw_.identDeclare)) {
    llvh::SaveAndRestore<bool> saveAmbient{inTSAmbientContext_, true};
    ESTree::Node *decl;
    if (check(TokenKind::rw_var)) {
      auto optVar = parseVariableStatement(Param{});
      if (!optVar)
        return None;
      decl = *optVar;
    } else {
      auto optDecl = parseDeclaration(Param{});
      if (!optDecl)
        return None;
      decl = *optDecl;
    }
    return setLocation(
        start, decl, new (context_) ESTree::TSAmbientDeclarationNode(decl));
  }

  return parseTSEnumDeclaration();
}

bool JSParserImpl::checkTSAmbientDeclaration() {
  assert(check(kw_.identDeclare));
  JSLexer::SavePoint savePoint{&lexer_};
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
  // A regular expression would have to be scanned to its end.
  advance(JSLexer::GrammarContext::AllowDiv);
  bool result = !lexer_.isNewLineBeforeCurrentToken() &&
      !checkN(kw_.identDeclare, TokenKind::at) &&
      (check(TokenKind::rw_var) || checkDeclaration());
  savePoint.restore();
  return result;
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeAliasDeclaration(
    SMLoc start) {
  if (!need(
          TokenKind::identifier, "in type alias", "start of type alias", start))
    return None;

  ESTree::Node *id = setLocation(
      tok_,
      tok_,
      new (context_)
          ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  ESTree::Node *typeParams = nullptr;
  if (check(TokenKind::less)) {
    auto optTypeParams = parseTSTypeParameters();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }

  if (!eat(
          TokenKind::equal,
          JSLexer::GrammarContext::Type,
          "in type alias",
          "start of type alias",
          start))
    return None;

  auto optRight = parseTypeAnnotationTS();
  if (!optRight)
    return None;
  ESTree::Node *right = *optRight;

  if (!eatSemi())
    return None;

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeAliasDeclarationNode(id, typeParams, right));
}

template <typename HeritageNode>
Optional<ESTree::Node *> JSParserImpl::parseTSHeritage(
    const char *where,
    const char *what,
    SMLoc whatLoc) {
  // Reserved words are only allowed after a `.`.
  if (!need(TokenKind::identifier, where, what, whatLoc))
    return None;
  auto optType = parseTSTypeReference();
  if (!optType)
    return None;
  ESTree::TSTypeReferenceNode *type = *optType;
  // The type arguments belong to the outer node.
  ESTree::Node *typeArgs = type->_typeParameters;
  type->_typeParameters = nullptr;
  if (!typeArgs && check(TokenKind::less)) {
    // Here they can be on a new line.
    auto optTypeArgs = parseTSTypeArguments();
    if (!optTypeArgs)
      return None;
    typeArgs = *optTypeArgs;
  }
  setLocation(type->_typeName, type->_typeName, type);
  return setLocation(
      type, getPrevTokenEndLoc(), new (context_) HeritageNode(type, typeArgs));
}

Optional<ESTree::Node *> JSParserImpl::parseTSInterfaceDeclaration() {
  assert(checkN(TokenKind::rw_interface, interfaceIdent_));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  if (!check(TokenKind::identifier) && !tok_->isResWord()) {
    errorExpected(
        TokenKind::identifier,
        "in interface declaration",
        "start of interface",
        start);
    return None;
  }

  ESTree::Node *id = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::IdentifierNode(
          tok_->getResWordOrIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  ESTree::Node *typeParams = nullptr;
  if (check(TokenKind::less)) {
    auto optTypeParams = parseTSTypeParameters();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }

  ESTree::NodeList extends{};
  if (checkAndEat(
          TokenKind::rw_extends, JSLexer::GrammarContext::AllowRegExp)) {
    do {
      auto optHeritage = parseTSHeritage<ESTree::TSInterfaceHeritageNode>(
          "in interface 'extends'", "start of interface", start);
      if (!optHeritage)
        return None;
      extends.push_back(**optHeritage);

      if (!checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type))
        break;
    } while (!check(TokenKind::l_brace));
  }

  SMLoc bodyStart = tok_->getStartLoc();
  if (!need(
          TokenKind::l_brace,
          "in interface declaration",
          "start of interface",
          start))
    return None;

  ESTree::NodeList members{};
  if (!parseTSObjectTypeMembers(members))
    return None;

  ESTree::Node *body = setLocation(
      bodyStart,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSInterfaceBodyNode(std::move(members)));
  // The '}' was parsed as a part of a type, but a new statement can start.
  lexer_.rescanTokenAfterType(JSLexer::GrammarContext::AllowRegExp);

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSInterfaceDeclarationNode(
          id, body, std::move(extends), typeParams));
}

bool JSParserImpl::parseTSClassImplements(ESTree::NodeList &implements) {
  assert(check(TokenKind::rw_implements) || check(implementsIdent_));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  do {
    auto optHeritage = parseTSHeritage<ESTree::TSClassImplementsNode>(
        "in class 'implements'", "start of 'implements'", start);
    if (!optHeritage)
      return false;
    implements.push_back(**optHeritage);
  } while (checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type));

  return true;
}

void JSParserImpl::checkTSNoTypeSpecifiers(ESTree::NodeList &specifiers) {
  for (ESTree::Node &node : specifiers) {
    auto *import = llvh::dyn_cast<ESTree::ImportSpecifierNode>(&node);
    auto *exp = llvh::dyn_cast<ESTree::ExportSpecifierNode>(&node);
    if ((import && import->_importKind == typeIdent_) ||
        (exp && exp->_exportKind == typeIdent_)) {
      error(
          node.getSourceRange(),
          "'type' is not allowed for a name if the declaration has it");
    }
  }
}

Optional<ESTree::Node *> JSParserImpl::parseTSEnumDeclaration() {
  assert(check(TokenKind::rw_enum, TokenKind::rw_const));
  SMLoc start = tok_->getStartLoc();
  bool isConst = checkAndEat(TokenKind::rw_const);
  assert(check(TokenKind::rw_enum));
  advance();

  auto optName = parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
  if (!optName) {
    errorExpected(
        TokenKind::identifier, "in enum declaration", "start of enum", start);
    return None;
  }
  ESTree::Node *name = *optName;

  if (!eat(
          TokenKind::l_brace,
          JSLexer::GrammarContext::AllowRegExp,
          "in enum declaration",
          "start of enum",
          start))
    return None;

  ESTree::NodeList members{};

  while (!check(TokenKind::r_brace)) {
    auto optMember = parseTSEnumMember();
    if (!optMember)
      return None;
    members.push_back(**optMember);

    if (!checkAndEat(TokenKind::comma))
      break;
  }

  if (!eat(
          TokenKind::r_brace,
          JSLexer::GrammarContext::AllowRegExp,
          "in enum declaration",
          "start of enum",
          start))
    return None;

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::TSEnumDeclarationNode(name, std::move(members), isConst));
}

Optional<ESTree::Node *> JSParserImpl::parseTSEnumMember() {
  SMLoc start = tok_->getStartLoc();

  bool computed = check(TokenKind::l_square);
  auto optName = parsePropertyName();
  if (!optName)
    return None;
  ESTree::Node *name = *optName;

  ESTree::Node *init = nullptr;
  if (checkAndEat(TokenKind::equal)) {
    auto optExpr = parseAssignmentExpression();
    if (!optExpr)
      return None;
    init = *optExpr;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSEnumMemberNode(name, init, computed));
}

Optional<ESTree::Node *> JSParserImpl::parseTSModuleDeclaration() {
  assert(checkN(namespaceIdent_, kw_.identModule, kw_.identGlobal));
  SMLoc start = tok_->getStartLoc();
  UniqueString *kind = tok_->getIdentifier();

  ESTree::Node *id;
  // The name of `global` is `global`.
  if (!check(kw_.identGlobal))
    advance();
  if (check(TokenKind::string_literal)) {
    id = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
    advance();
  } else {
    auto optId = parseTSQualifiedName();
    if (!optId)
      return None;
    id = *optId;
  }

  ESTree::Node *body = nullptr;
  if (check(TokenKind::l_brace) || !llvh::isa<ESTree::StringLiteralNode>(id)) {
    SMLoc bodyStart = tok_->getStartLoc();
    if (!eat(
            TokenKind::l_brace,
            JSLexer::GrammarContext::AllowRegExp,
            "in namespace declaration",
            "start of namespace",
            start))
      return None;

    ESTree::NodeList members{};
    while (!check(TokenKind::r_brace)) {
      if (!parseStatementListItem(Param{}, AllowImportExport::Yes, members))
        return None;
    }

    if (!eat(
            TokenKind::r_brace,
            JSLexer::GrammarContext::AllowRegExp,
            "in namespace declaration",
            "start of namespace",
            start))
      return None;

    body = setLocation(
        bodyStart,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSModuleBlockNode(std::move(members)));
  } else if (!eatSemi()) {
    // declare module "m";
    return None;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSModuleDeclarationNode(id, body, kind));
}

/// \return whether \p kind is a word that is only reserved in strict mode. The
/// parser of TypeScript accepts these as names.
static bool isStrictModeReservedWord(TokenKind kind) {
  switch (kind) {
    case TokenKind::rw_static:
    case TokenKind::rw_implements:
    case TokenKind::rw_interface:
    case TokenKind::rw_package:
    case TokenKind::rw_private:
    case TokenKind::rw_protected:
    case TokenKind::rw_public:
    case TokenKind::rw_yield:
      return true;
    default:
      return false;
  }
}

Optional<ESTree::Node *> JSParserImpl::parseTSImportEquals(
    SMLoc start,
    ESTree::Node *id,
    UniqueString *kind) {
  assert(check(TokenKind::equal));
  advance();
  if (!isStrictModeReservedWord(tok_->getKind()) &&
      !need(
          TokenKind::identifier,
          "after '=' in import declaration",
          "start of import declaration",
          start))
    return None;

  OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
  ESTree::Node *reference;
  if (check(kw_.identRequire) && optNext && *optNext == TokenKind::l_paren) {
    SMLoc requireLoc = advance().Start;
    SMLoc parenLoc = advance().Start;
    if (!need(
            TokenKind::string_literal,
            "in 'require' of import declaration",
            "start of 'require'",
            requireLoc))
      return None;
    ESTree::Node *source = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
    advance();
    if (!eat(
            TokenKind::r_paren,
            JSLexer::GrammarContext::AllowRegExp,
            "at end of 'require'",
            "location of '('",
            parenLoc))
      return None;
    reference = setLocation(
        requireLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSExternalModuleReferenceNode(source));
  } else {
    auto optName = parseTSQualifiedName(/* allowReservedWords */ false);
    if (!optName)
      return None;
    reference = *optName;
  }

  if (!eatSemi())
    return None;
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::TSImportEqualsDeclarationNode(id, reference, kind));
}

Optional<ESTree::Node *> JSParserImpl::parseTSExportAssignment(SMLoc start) {
  assert(check(TokenKind::equal));
  advance();
  auto optExpr = parseAssignmentExpression(ParamIn);
  if (!optExpr)
    return None;
  if (!eatSemi())
    return None;
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSExportAssignmentNode(*optExpr));
}

Optional<ESTree::Node *> JSParserImpl::parseTSNamespaceExport(SMLoc start) {
  assert(check(asIdent_));
  advance();
  if (!checkAndEat(namespaceIdent_)) {
    error(tok_->getSourceRange(), "'namespace' expected after 'export as'");
    return None;
  }
  auto optName = parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
  if (!optName) {
    errorExpected(
        TokenKind::identifier,
        "after 'export as namespace'",
        "start of export",
        start);
    return None;
  }
  if (!eatSemi())
    return None;
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSNamespaceExportDeclarationNode(*optName));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeParameters() {
  assert(check(TokenKind::less));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  ESTree::NodeList params{};

  do {
    auto optType = parseTSTypeParameter();
    if (!optType)
      return None;
    params.push_back(**optType);

    if (!checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type))
      break;
  } while (!check(TokenKind::greater));

  SMLoc end = tok_->getEndLoc();
  if (!eat(
          TokenKind::greater,
          JSLexer::GrammarContext::Type,
          "at end of type parameters",
          "start of type parameters",
          start))
    return None;

  return setLocation(
      start,
      end,
      new (context_) ESTree::TSTypeParameterDeclarationNode(std::move(params)));
}

JSParserImpl::IsTSTypeParameters JSParserImpl::checkTSTypeParameters() {
  assert(check(TokenKind::less));
  JSLexer::SavePoint savePoint{&lexer_};
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};

  // Without JSX, `<T>(x)` is a type assertion if no arrow follows it.
  const auto other = context_.getParseJSX() ? IsTSTypeParameters::No
                                            : IsTSTypeParameters::Maybe;
  auto result = other;
  advance(JSLexer::GrammarContext::Type);
  checkAndEat(TokenKind::rw_const, JSLexer::GrammarContext::Type);
  if (check(TokenKind::identifier)) {
    advance(JSLexer::GrammarContext::Type);
    if (check(TokenKind::comma, TokenKind::equal)) {
      result = IsTSTypeParameters::Yes;
    } else if (
        context_.getParseJSX() &&
        checkAndEat(TokenKind::rw_extends, JSLexer::GrammarContext::Type)) {
      // `extends` is an attribute in `<a extends>`, `<a extends/>` and
      // `<a extends="b">`.
      if (!checkN(TokenKind::greater, TokenKind::slash, TokenKind::equal))
        result = IsTSTypeParameters::Yes;
    }
  }

  savePoint.restore();
  return result;
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeParameter() {
  CHECK_RECURSION;
  SMLoc start = tok_->getStartLoc();

  bool isConst = false;
  bool isIn = false;
  bool isOut = false;
  for (;;) {
    if (check(TokenKind::rw_const)) {
      isConst = true;
    } else if (check(TokenKind::rw_in)) {
      isIn = true;
    } else if (check(outIdent_)) {
      // It is the name if no other one follows.
      OptValue<TokenKind> optNext = lexer_.lookahead1<true>(None);
      if (!optNext ||
          (*optNext != TokenKind::identifier && *optNext != TokenKind::rw_in &&
           *optNext != TokenKind::rw_const))
        break;
      isOut = true;
    } else {
      break;
    }
    advance(JSLexer::GrammarContext::Type);
  }

  if (!need(TokenKind::identifier, "in type parameter", nullptr, {}))
    return None;
  ESTree::IdentifierNode *name = setLocation(
      tok_,
      tok_,
      new (context_)
          ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  ESTree::Node *constraint = nullptr;
  if (checkAndEat(TokenKind::rw_extends, JSLexer::GrammarContext::Type)) {
    auto optType = parseTypeAnnotationTS();
    if (!optType)
      return None;
    constraint = *optType;
  }

  ESTree::Node *init = nullptr;
  if (checkAndEat(TokenKind::equal, JSLexer::GrammarContext::Type)) {
    auto optType = parseTypeAnnotationTS();
    if (!optType)
      return None;
    init = *optType;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeParameterNode(
          name, constraint, init, isConst, isIn, isOut));
}

Optional<ESTree::Node *> JSParserImpl::parseTSPostfixType() {
  llvh::SaveAndRestore<bool> saveInExtends(inExtendsTypeTS_, false);
  SMLoc start = tok_->getStartLoc();
  auto optPrimary = parseTSPrimaryType();
  if (!optPrimary)
    return None;

  ESTree::Node *result = *optPrimary;

  // Parse any [] after the primary type.
  while (!lexer_.isNewLineBeforeCurrentToken() &&
         checkAndEat(TokenKind::l_square, JSLexer::GrammarContext::Type)) {
    if (check(TokenKind::r_square)) {
      result = setLocation(
          start,
          advance(JSLexer::GrammarContext::Type).End,
          new (context_) ESTree::TSArrayTypeNode(result));
    } else {
      auto optType = parseTypeAnnotationTS();
      if (!optType)
        return None;
      if (!eat(
              TokenKind::r_square,
              JSLexer::GrammarContext::Type,
              "in indexed access type",
              "start of type",
              start))
        return None;
      result = setLocation(
          start,
          getPrevTokenEndLoc(),
          new (context_) ESTree::TSIndexedAccessTypeNode(result, *optType));
    }
  }

  return result;
}

Optional<ESTree::Node *> JSParserImpl::parseTSPrimaryType() {
  CHECK_RECURSION;
  SMLoc start = tok_->getStartLoc();
  switch (tok_->getKind()) {
    case TokenKind::star:
      return setLocation(
          start,
          advance(JSLexer::GrammarContext::Type).End,
          new (context_) ESTree::ExistsTypeAnnotationNode());
    case TokenKind::l_paren: {
      // ( Type )
      // ^
      advance(JSLexer::GrammarContext::Type);
      auto optType = parseTypeAnnotationTS();
      if (!optType)
        return None;
      if (!eat(
              TokenKind::r_paren,
              JSLexer::GrammarContext::Type,
              "at end of parenthesized type",
              "start of type",
              start))
        return None;
      (*optType)->incParens();
      return *optType;
    }
    case TokenKind::l_brace:
      return checkTSMappedType() ? parseTSMappedType() : parseTSObjectType();
    case TokenKind::rw_interface:
      return parseTSInterfaceDeclaration();
    case TokenKind::rw_typeof:
      return parseTSTypeQuery();
    case TokenKind::rw_import:
      return parseTSImportType();
    case TokenKind::no_substitution_template:
    case TokenKind::template_head:
      return parseTSTemplateLiteralType();
    case TokenKind::l_square:
      return parseTSTupleType();
    case TokenKind::rw_this: {
      auto *thisType = setLocation(
          start,
          advance(JSLexer::GrammarContext::Type).End,
          new (context_) ESTree::TSThisTypeNode());
      if (check(isIdent_) && !lexer_.isNewLineBeforeCurrentToken())
        return parseTSTypePredicate(start, thisType, /* asserts */ false);
      return thisType;
    }
    case TokenKind::rw_static:
    case TokenKind::identifier:
      if (check(assertsIdent_)) {
        OptValue<TokenKind> optNext = lexer_.lookahead1<true>(None);
        if (optNext &&
            (*optNext == TokenKind::identifier ||
             *optNext == TokenKind::rw_this)) {
          // asserts x is T
          //         ^
          advance(JSLexer::GrammarContext::Type);
          ESTree::Node *name = check(TokenKind::rw_this)
              ? static_cast<ESTree::Node *>(new (context_)
                                                ESTree::TSThisTypeNode())
              : new (context_) ESTree::IdentifierNode(
                    tok_->getIdentifier(), nullptr, false);
          setLocation(tok_, tok_, name);
          advance(JSLexer::GrammarContext::Type);
          return parseTSTypePredicate(start, name, /* asserts */ true);
        }
      }
      if (tok_->getResWordOrIdentifier() == anyIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSAnyKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == booleanIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSBooleanKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == numberIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSNumberKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == symbolIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSSymbolKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == stringIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSStringKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == bigintIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSBigIntKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == neverIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSNeverKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == undefinedIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSUndefinedKeywordNode());
      }
      if (tok_->getResWordOrIdentifier() == unknownIdent_) {
        return setLocation(
            start,
            advance(JSLexer::GrammarContext::Type).End,
            new (context_) ESTree::TSUnknownKeywordNode());
      }

      {
        auto optRef = parseTSTypeReference();
        if (!optRef)
          return None;
        return *optRef;
      }

    case TokenKind::rw_null: {
      SMLoc end = advance(JSLexer::GrammarContext::Type).End;
      return setLocation(
          start,
          end,
          new (context_) ESTree::TSLiteralTypeNode(setLocation(
              start, end, new (context_) ESTree::NullLiteralNode())));
    }

    case TokenKind::rw_void:
      return setLocation(
          start,
          advance(JSLexer::GrammarContext::Type).End,
          new (context_) ESTree::TSVoidKeywordNode());

    case TokenKind::string_literal: {
      UniqueString *str = tok_->getStringLiteral();
      SMLoc end = advance(JSLexer::GrammarContext::Type).End;
      return setLocation(
          start,
          end,
          new (context_) ESTree::TSLiteralTypeNode(setLocation(
              start, end, new (context_) ESTree::StringLiteralNode(str))));
    }

    case TokenKind::minus: {
      // Only a number can follow.
      UniqueString *op = getTokenIdent(TokenKind::minus);
      advance(JSLexer::GrammarContext::Type);
      ESTree::Node *number;
      if (check(TokenKind::numeric_literal)) {
        number = new (context_)
            ESTree::NumericLiteralNode(tok_->getNumericLiteral());
      } else if (check(TokenKind::bigint_literal)) {
        number =
            new (context_) ESTree::BigIntLiteralNode(tok_->getBigIntLiteral());
      } else {
        errorExpected(
            TokenKind::numeric_literal, "after '-'", "start of type", start);
        return None;
      }
      setLocation(tok_, tok_, number);
      SMLoc end = advance(JSLexer::GrammarContext::Type).End;
      return setLocation(
          start,
          end,
          new (context_) ESTree::TSLiteralTypeNode(setLocation(
              start,
              end,
              new (context_) ESTree::UnaryExpressionNode(op, number, true))));
    }

    case TokenKind::numeric_literal: {
      double str = tok_->getNumericLiteral();
      SMLoc end = advance(JSLexer::GrammarContext::Type).End;
      return setLocation(
          start,
          end,
          new (context_) ESTree::TSLiteralTypeNode(setLocation(
              start, end, new (context_) ESTree::NumericLiteralNode(str))));
    }

    case TokenKind::bigint_literal: {
      UniqueString *raw = tok_->getBigIntLiteral();
      SMLoc end = advance(JSLexer::GrammarContext::Type).End;
      return setLocation(
          start,
          end,
          new (context_) ESTree::TSLiteralTypeNode(setLocation(
              start, end, new (context_) ESTree::BigIntLiteralNode(raw))));
    }

    case TokenKind::rw_true:
    case TokenKind::rw_false: {
      bool value = check(TokenKind::rw_true);
      SMLoc end = advance(JSLexer::GrammarContext::Type).End;
      return setLocation(
          start,
          end,
          new (context_) ESTree::TSLiteralTypeNode(setLocation(
              start, end, new (context_) ESTree::BooleanLiteralNode(value))));
    }

    default:
      if (tok_->isResWord()) {
        auto optRef = parseTSTypeReference();
        if (!optRef)
          return None;
        return *optRef;
      }
      error(tok_->getStartLoc(), "unexpected token in type annotation");
      return None;
  }
}

Optional<ESTree::TSTypeReferenceNode *> JSParserImpl::parseTSTypeReference() {
  assert(check(TokenKind::identifier) || tok_->isResWord());
  SMLoc start = tok_->getStartLoc();
  bool startsWithObject = check(kw_.identObject);

  auto optName = parseTSQualifiedName();
  if (!optName)
    return None;
  ESTree::Node *typeName = *optName;
  // The type `object` is a keyword in TypeScript, and has no type arguments.
  bool isObject =
      startsWithObject && llvh::isa<ESTree::IdentifierNode>(typeName);

  ESTree::Node *typeParams = nullptr;
  // On a new line, it is an operator, or starts the next statement.
  if (check(TokenKind::less) && !lexer_.isNewLineBeforeCurrentToken() &&
      !isObject) {
    auto optTypeParams = parseTSTypeArguments();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeReferenceNode(typeName, typeParams));
}

Optional<ESTree::Node *> JSParserImpl::parseTSQualifiedName(
    bool allowReservedWords) {
  SMLoc start = tok_->getStartLoc();
  ESTree::Node *typeName = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::IdentifierNode(
          tok_->getResWordOrIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  while (checkAndEat(TokenKind::period, JSLexer::GrammarContext::Type)) {
    if (!check(TokenKind::identifier) &&
        !(allowReservedWords && tok_->isResWord()) &&
        !isStrictModeReservedWord(tok_->getKind())) {
      errorExpected(
          TokenKind::identifier,
          "in qualified type name",
          "start of type name",
          start);
      return None;
    }
    ESTree::Node *right = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::IdentifierNode(
            tok_->getResWordOrIdentifier(), nullptr, false));
    advance(JSLexer::GrammarContext::Type);
    typeName = setLocation(
        typeName,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSQualifiedNameNode(typeName, right));
  }

  return typeName;
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeQuery() {
  assert(check(TokenKind::rw_typeof));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  ESTree::Node *name = nullptr;
  ESTree::Node *typeArgs = nullptr;
  if (check(TokenKind::rw_import)) {
    // The type arguments after it are a part of the import type.
    auto optImport = parseTSImportType();
    if (!optImport)
      return None;
    name = *optImport;
  } else {
    if (!check(TokenKind::identifier) && !tok_->isResWord()) {
      errorExpected(
          TokenKind::identifier, "in type query", "start of type query", start);
      return None;
    }
    auto optName = parseTSQualifiedName();
    if (!optName)
      return None;
    name = *optName;
    // Unlike after other types, `<<` is an operator here.
    if (check(TokenKind::less) && !lexer_.isNewLineBeforeCurrentToken() &&
        *tok_->getEndLoc().getPointer() != '<') {
      auto optTypeArgs = parseTSTypeArguments();
      if (!optTypeArgs)
        return None;
      typeArgs = *optTypeArgs;
    }
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeQueryNode(name, typeArgs));
}

/// If \p node is a property like `name: value` with an identifier or a string
/// as the name, and the value isn't in parentheses, \return it.
static ESTree::PropertyNode *asImportAttribute(ESTree::Node &node) {
  auto *prop = llvh::dyn_cast<ESTree::PropertyNode>(&node);
  if (!prop || prop->_computed || prop->_method || prop->_shorthand ||
      prop->_kind->str() != "init" || prop->_value->getParens() != 0)
    return nullptr;
  return llvh::isa<ESTree::IdentifierNode>(prop->_key) ||
          llvh::isa<ESTree::StringLiteralNode>(prop->_key)
      ? prop
      : nullptr;
}

/// \return whether \p options has the form `{with: {name: "value"}}`, or the
/// older one with `assert`. No other is allowed in an import type.
static bool isTSImportOptions(ESTree::ObjectExpressionNode *options) {
  if (options->_properties.size() != 1)
    return false;
  auto *with = asImportAttribute(options->_properties.front());
  if (!with)
    return false;
  auto *name = llvh::dyn_cast<ESTree::IdentifierNode>(with->_key);
  auto *attributes = llvh::dyn_cast<ESTree::ObjectExpressionNode>(with->_value);
  if (!name || !attributes ||
      (name->_name->str() != "with" && name->_name->str() != "assert"))
    return false;
  return llvh::all_of(attributes->_properties, [](ESTree::Node &node) {
    auto *attribute = asImportAttribute(node);
    return attribute && llvh::isa<ESTree::StringLiteralNode>(attribute->_value);
  });
}

Optional<ESTree::Node *> JSParserImpl::parseTSImportType() {
  assert(check(TokenKind::rw_import));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  // import("module", {with: {}}).A.B<T>
  //       ^
  if (!eat(
          TokenKind::l_paren,
          JSLexer::GrammarContext::Type,
          "in import type",
          "start of import type",
          start))
    return None;
  if (!need(
          TokenKind::string_literal,
          "in import type",
          "start of import type",
          start))
    return None;
  ESTree::Node *source = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
  advance(JSLexer::GrammarContext::Type);

  ESTree::Node *options = nullptr;
  if (checkAndEat(TokenKind::comma)) {
    if (!need(
            TokenKind::l_brace,
            "in import type",
            "start of import type",
            start))
      return None;
    auto optOptions = parseObjectLiteral();
    if (!optOptions)
      return None;
    options = *optOptions;
    if (!isTSImportOptions(*optOptions)) {
      error(
          options->getSourceRange(),
          "import attributes like {with: {name: \"value\"}} expected");
    }
  }

  if (!eat(
          TokenKind::r_paren,
          JSLexer::GrammarContext::Type,
          "in import type",
          "start of import type",
          start))
    return None;

  ESTree::Node *qualifier = nullptr;
  if (checkAndEat(TokenKind::period, JSLexer::GrammarContext::Type)) {
    if (!check(TokenKind::identifier) && !tok_->isResWord()) {
      errorExpected(
          TokenKind::identifier,
          "in import type",
          "start of import type",
          start);
      return None;
    }
    auto optName = parseTSQualifiedName();
    if (!optName)
      return None;
    qualifier = *optName;
  }

  ESTree::Node *typeArgs = nullptr;
  if (check(TokenKind::less) && !lexer_.isNewLineBeforeCurrentToken()) {
    auto optTypeArgs = parseTSTypeArguments();
    if (!optTypeArgs)
      return None;
    typeArgs = *optTypeArgs;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::TSImportTypeNode(source, options, qualifier, typeArgs));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTemplateLiteralType() {
  assert(checkTemplateLiteral());
  SMLoc start = tok_->getStartLoc();

  ESTree::NodeList quasis{};
  ESTree::NodeList types{};
  if (!parseTemplateSpans(Param{}, TemplateSpan::TypeTS, quasis, types))
    return None;
  SMLoc end = advance(JSLexer::GrammarContext::Type).End;

  if (types.empty()) {
    // As in typescript-estree, this is a literal like a string.
    return setLocation(
        start,
        end,
        new (context_) ESTree::TSLiteralTypeNode(setLocation(
            start,
            end,
            new (context_) ESTree::TemplateLiteralNode(
                std::move(quasis), ESTree::NodeList{}))));
  }
  return setLocation(
      start,
      end,
      new (context_) ESTree::TSTemplateLiteralTypeNode(
          std::move(quasis), std::move(types)));
}

bool JSParserImpl::canFollowTSTypeArgumentsInExpression() {
  // These are the rules of TypeScript.
  if (check(TokenKind::l_paren) || checkTemplateLiteral())
    return true;

  switch (*tok_->getStartLoc().getPointer()) {
    case '>':
      return false;
    case '=':
      // `a<b>=c` has the operator `>=`.
      if (tok_->getStartLoc() == getPrevTokenEndLoc())
        return false;
      break;
  }

  if (check(TokenKind::less))
    return false;
  // These are unary operators here.
  if (check(TokenKind::plus, TokenKind::minus))
    return false;

  if (lexer_.isNewLineBeforeCurrentToken())
    return true;

  // Otherwise nothing can follow that starts an operand of the '>'.
  switch (tok_->getKind()) {
    case TokenKind::identifier:
      return checkN(asIdent_, satisfiesIdent_);
    case TokenKind::private_identifier:
    case TokenKind::numeric_literal:
    case TokenKind::bigint_literal:
    case TokenKind::string_literal:
    case TokenKind::l_square:
    case TokenKind::l_brace:
    case TokenKind::exclaim:
    case TokenKind::tilde:
    case TokenKind::plusplus:
    case TokenKind::minusminus:
    case TokenKind::at:
    case TokenKind::rw_this:
    case TokenKind::rw_super:
    case TokenKind::rw_null:
    case TokenKind::rw_true:
    case TokenKind::rw_false:
    case TokenKind::rw_function:
    case TokenKind::rw_class:
    case TokenKind::rw_new:
    case TokenKind::rw_delete:
    case TokenKind::rw_typeof:
    case TokenKind::rw_void:
    case TokenKind::rw_import:
    // A regular expression.
    case TokenKind::slashequal:
      return false;
    default:
      // TypeScript scans these as names, also in strict mode.
      return !isStrictModeReservedWord(tok_->getKind());
  }
}

ESTree::Node *JSParserImpl::tryParseTSTypeArgumentsInExpression() {
  assert(checkTSTypeArgumentsStart());
  const char *start = tok_->getStartLoc().getPointer();
  auto it = notTSTypeArguments_.find(start);
  if (it != notTSTypeArguments_.end() && recursionDepth_ >= it->second)
    return nullptr;

  JSLexer::SavePoint savePoint{&lexer_};
  uint64_t savedRecHits = recursionLimitHitCount_;
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};

  if (check(TokenKind::lessless))
    lexer_.splitLessLess();
  auto optTypeArgs = parseTSTypeArguments();
  if (optTypeArgs && !collect.hasErrors()) {
    lexer_.rescanTokenAfterType();
    if (!collect.hasErrors() && canFollowTSTypeArgumentsInExpression()) {
      collect.setDiscardMessages(false);
      return *optTypeArgs;
    }
  }

  savePoint.restore();
  // If it hit the limit for the nesting, it could succeed at a lower depth. But
  // trying that for every depth would take too long.
  notTSTypeArguments_[start] = recursionLimitHitCount_ == savedRecHits
      ? 0
      : recursionDepth_ - recursionDepth_ / 4;
  recursionLimitHitCount_ = savedRecHits;
  return nullptr;
}

ESTree::Node *JSParserImpl::parseTSNonNull(SMLoc startLoc, ESTree::Node *expr) {
  assert(checkTSNonNull(expr));
  return setLocation(
      startLoc,
      advance(JSLexer::GrammarContext::AllowDiv).End,
      new (context_) ESTree::TSNonNullExpressionNode(expr));
}

ESTree::Node *JSParserImpl::createTSInstantiationExpression(
    SMLoc startLoc,
    ESTree::Node *expr,
    ESTree::Node *typeArgs) {
  return setLocation(
      startLoc,
      typeArgs,
      new (context_) ESTree::TSInstantiationExpressionNode(expr, typeArgs));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeArguments() {
  assert(check(TokenKind::less));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  ESTree::NodeList params{};

  while (!check(TokenKind::greater)) {
    auto optType = parseTypeAnnotationTS();
    if (!optType)
      return None;
    params.push_back(**optType);

    if (!checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type))
      break;
  }

  SMLoc end = tok_->getEndLoc();
  if (!eat(
          TokenKind::greater,
          JSLexer::GrammarContext::Type,
          "at end of type parameters",
          "start of type parameters",
          start))
    return None;

  return setLocation(
      start,
      end,
      new (context_)
          ESTree::TSTypeParameterInstantiationNode(std::move(params)));
}

Optional<ESTree::Node *> JSParserImpl::parseTSObjectType() {
  assert(check(TokenKind::l_brace));
  SMLoc start = tok_->getStartLoc();

  ESTree::NodeList members{};
  if (!parseTSObjectTypeMembers(members))
    return None;

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeLiteralNode(std::move(members)));
}

bool JSParserImpl::checkTSMappedType() {
  assert(check(TokenKind::l_brace));
  JSLexer::SavePoint savePoint{&lexer_};
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
  bool result = false;

  advance(JSLexer::GrammarContext::Type);
  if (check(TokenKind::plus, TokenKind::minus)) {
    advance(JSLexer::GrammarContext::Type);
    result = check(readonlyIdent_);
  } else {
    checkAndEat(readonlyIdent_, JSLexer::GrammarContext::Type);
    if (checkAndEat(TokenKind::l_square, JSLexer::GrammarContext::Type) &&
        checkAndEat(TokenKind::identifier, JSLexer::GrammarContext::Type))
      result = check(TokenKind::rw_in);
  }

  savePoint.restore();
  return result;
}

Optional<ESTree::Node *> JSParserImpl::parseTSMappedType() {
  assert(check(TokenKind::l_brace));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  // Consume the sign of a modifier, if there is one, and return the label for
  // the modifier.
  auto parseSign = [this]() -> UniqueString * {
    if (!check(TokenKind::plus, TokenKind::minus))
      return getTokenIdent(TokenKind::rw_true);
    UniqueString *sign = getTokenIdent(tok_->getKind());
    advance(JSLexer::GrammarContext::Type);
    return sign;
  };

  // { readonly [K in T as N]?: U; }
  //   ^
  ESTree::NodeLabel readonly = nullptr;
  if (checkN(TokenKind::plus, TokenKind::minus, readonlyIdent_)) {
    readonly = parseSign();
    if (!checkAndEat(readonlyIdent_, JSLexer::GrammarContext::Type)) {
      // checkTSMappedType() has seen it, so the lexer must have given up.
      assert(sm_.isErrorLimitReached() && "'readonly' must follow the sign");
      return None;
    }
  }

  if (!eat(
          TokenKind::l_square,
          JSLexer::GrammarContext::Type,
          "in mapped type",
          "start of type",
          start))
    return None;
  // After a sign, TypeScript accepts any word.
  if (!check(TokenKind::identifier) && !tok_->isResWord()) {
    errorExpected(
        TokenKind::identifier, "in mapped type", "start of type", start);
    return None;
  }
  ESTree::Node *key = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::IdentifierNode(
          tok_->getResWordOrIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);
  if (!eat(
          TokenKind::rw_in,
          JSLexer::GrammarContext::Type,
          "in mapped type",
          "start of type",
          start))
    return None;

  auto optConstraint = parseTypeAnnotationTS();
  if (!optConstraint)
    return None;

  ESTree::Node *nameType = nullptr;
  if (checkAndEat(asIdent_, JSLexer::GrammarContext::Type)) {
    auto optName = parseTypeAnnotationTS();
    if (!optName)
      return None;
    nameType = *optName;
  }

  if (!eat(
          TokenKind::r_square,
          JSLexer::GrammarContext::Type,
          "in mapped type",
          "start of type",
          start))
    return None;

  ESTree::NodeLabel optional = nullptr;
  if (checkN(TokenKind::question, TokenKind::plus, TokenKind::minus)) {
    optional = parseSign();
    if (!eat(
            TokenKind::question,
            JSLexer::GrammarContext::Type,
            "in mapped type",
            "start of type",
            start))
      return None;
  }

  ESTree::Node *type = nullptr;
  if (checkAndEat(TokenKind::colon, JSLexer::GrammarContext::Type)) {
    auto optType = parseTypeAnnotationTS();
    if (!optType)
      return None;
    type = *optType;
  }

  checkAndEat(TokenKind::semi, JSLexer::GrammarContext::Type);
  if (!eat(
          TokenKind::r_brace,
          JSLexer::GrammarContext::Type,
          "at end of mapped type",
          "start of type",
          start))
    return None;

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSMappedTypeNode(
          key, *optConstraint, nameType, optional, readonly, type));
}

bool JSParserImpl::parseTSObjectTypeMembers(ESTree::NodeList &members) {
  assert(check(TokenKind::l_brace));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  while (!check(TokenKind::r_brace) && !check(TokenKind::eof)) {
    auto optMember = parseTSObjectTypeMember();
    if (!optMember)
      return false;
    members.push_back(**optMember);

    // A new line separates members too.
    if (check(TokenKind::comma, TokenKind::semi))
      advance(JSLexer::GrammarContext::Type);
    else if (!lexer_.isNewLineBeforeCurrentToken())
      break;
  }

  return eat(
      TokenKind::r_brace,
      JSLexer::GrammarContext::Type,
      "at end of object type",
      "start of object type",
      start);
}

bool JSParserImpl::checkTSPropertyNameAfterModifier() {
  assert(check(TokenKind::identifier));
  // The property name of `get` and `set` can be on another line.
  OptValue<TokenKind> optNext = check(readonlyIdent_)
      ? lexer_.lookahead1<true>(None)
      : lexer_.lookahead1<false>(None);
  if (!optNext)
    return false;
  switch (*optNext) {
    case TokenKind::identifier:
    case TokenKind::string_literal:
    case TokenKind::numeric_literal:
    case TokenKind::bigint_literal:
    case TokenKind::l_square:
      return true;
    default:
      return *optNext > TokenKind::_first_resword &&
          *optNext < TokenKind::_last_resword;
  }
}

Optional<ESTree::Node *> JSParserImpl::parseTSObjectTypeMember() {
  SMLoc start = tok_->getStartLoc();

  if (check(TokenKind::l_paren, TokenKind::less))
    return parseTSSignature<ESTree::TSCallSignatureDeclarationNode>(start);

  if (check(TokenKind::rw_new)) {
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext &&
        (*optNext == TokenKind::l_paren || *optNext == TokenKind::less)) {
      advance(JSLexer::GrammarContext::Type);
      return parseTSSignature<ESTree::TSConstructSignatureDeclarationNode>(
          start);
    }
  }

  bool readonly = false;
  SMRange readonlyRange;
  if (check(readonlyIdent_) && checkTSPropertyNameAfterModifier()) {
    readonly = true;
    readonlyRange = advance(JSLexer::GrammarContext::Type);
  }

  UniqueString *kind = methodIdent_;
  if (checkN(getIdent_, setIdent_) && checkTSPropertyNameAfterModifier()) {
    kind = tok_->getIdentifier();
    advance(JSLexer::GrammarContext::Type);
  }

  if (kind == methodIdent_ && check(TokenKind::l_square) &&
      eatTSIndexSignatureStart())
    return parseTSIndexSignature(start, readonly, /* isStatic */ false);

  bool computed = check(TokenKind::l_square);
  auto optKey = parsePropertyName(JSLexer::GrammarContext::Type);
  if (!optKey)
    return None;
  ESTree::Node *key = *optKey;

  bool optional = kind == methodIdent_ &&
      checkAndEat(TokenKind::question, JSLexer::GrammarContext::Type);

  if (kind != methodIdent_ || check(TokenKind::l_paren, TokenKind::less)) {
    if (readonly) {
      error(
          readonlyRange,
          "'readonly' is only allowed for properties and index signatures");
    }
    ESTree::Node *typeParams = nullptr;
    ESTree::NodeList params{};
    ESTree::Node *returnType = nullptr;
    if (!parseTSSignatureTypes(start, typeParams, params, returnType))
      return None;
    auto *method = setLocation(
        start,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSMethodSignatureNode(
            key,
            typeParams,
            std::move(params),
            returnType,
            kind,
            optional,
            computed));
    if (kind != methodIdent_)
      checkTSAccessorSignature(method);
    return method;
  }

  ESTree::Node *type = nullptr;
  if (check(TokenKind::colon)) {
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    auto optType = parseTypeAnnotationTS(annotStart);
    if (!optType)
      return None;
    type = *optType;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSPropertySignatureNode(
          key,
          type,
          /* initializer */ nullptr,
          optional,
          computed,
          readonly,
          /* isStatic */ false,
          /* isExport */ false));
}

template <typename SignatureNode>
Optional<ESTree::Node *> JSParserImpl::parseTSSignature(SMLoc start) {
  ESTree::Node *typeParams = nullptr;
  ESTree::NodeList params{};
  ESTree::Node *returnType = nullptr;
  if (!parseTSSignatureTypes(start, typeParams, params, returnType))
    return None;
  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) SignatureNode(typeParams, std::move(params), returnType));
}

bool JSParserImpl::parseTSSignatureTypes(
    SMLoc start,
    ESTree::Node *&typeParams,
    ESTree::NodeList &params,
    ESTree::Node *&returnType) {
  if (check(TokenKind::less)) {
    auto optTypeParams = parseTSTypeParameters();
    if (!optTypeParams)
      return false;
    typeParams = *optTypeParams;
  }

  if (!need(TokenKind::l_paren, "in signature", "start of signature", start))
    return false;
  if (!parseTSFunctionTypeParams(start, params))
    return false;

  if (check(TokenKind::colon)) {
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    auto optType = parseReturnTypeAnnotationTS(annotStart);
    if (!optType)
      return false;
    returnType = *optType;
  }
  return true;
}

void JSParserImpl::checkTSAccessorSignature(
    ESTree::TSMethodSignatureNode *accessor) {
  if (accessor->_typeParameters) {
    error(
        accessor->_typeParameters->getSourceRange(),
        "an accessor can't have type parameters");
  }
  if (accessor->_kind == getIdent_) {
    if (!accessor->_params.empty())
      error(accessor->getSourceRange(), "a getter can't have parameters");
    return;
  }
  // It can't be `this`, optional, a rest parameter or have an initializer.
  auto isValueParam = [this](ESTree::Node &param) {
    if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(&param))
      return !id->_optional && id->_name != thisIdent_;
    return llvh::isa<ESTree::ObjectPatternNode>(&param) ||
        llvh::isa<ESTree::ArrayPatternNode>(&param);
  };
  if (accessor->_params.size() != 1 || !isValueParam(accessor->_params.front()))
    error(
        accessor->getSourceRange(),
        "a setter must have one required parameter");
  if (accessor->_returnType) {
    error(
        accessor->_returnType->getSourceRange(),
        "a setter can't have a return type");
  }
}

bool JSParserImpl::eatTSIndexSignatureStart() {
  assert(check(TokenKind::l_square));
  JSLexer::SavePoint savePoint{&lexer_};
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
  advance(JSLexer::GrammarContext::Type);
  if (check(TokenKind::identifier)) {
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext && *optNext == TokenKind::colon) {
      collect.setDiscardMessages(false);
      return true;
    }
  }
  savePoint.restore();
  return false;
}

Optional<ESTree::Node *>
JSParserImpl::parseTSIndexSignature(SMLoc start, bool readonly, bool isStatic) {
  ESTree::NodeList params{};

  while (!check(TokenKind::r_square)) {
    auto optKey = parseBindingIdentifier(Param{});
    if (!optKey) {
      errorExpected(
          TokenKind::identifier, "in property", "start of property", start);

      return None;
    }
    params.push_back(**optKey);

    if (!checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type))
      break;
  }

  if (!eat(
          TokenKind::r_square,
          JSLexer::GrammarContext::Type,
          "at end of indexer type annotation",
          "start of indexer",
          start))
    return None;

  ESTree::Node *returnType = nullptr;
  if (check(TokenKind::colon)) {
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    auto optType = parseTypeAnnotationTS(annotStart);
    if (!optType)
      return None;
    returnType = *optType;
  }

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSIndexSignatureNode(
          std::move(params), returnType, readonly, isStatic));
}

#endif

} // namespace detail
} // namespace parser
} // namespace hermes
