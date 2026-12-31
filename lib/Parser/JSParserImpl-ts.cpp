/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "JSParserImpl.h"

#include "hermes/AST/ESTreeJSONDumper.h"
#include "hermes/Support/PerfSection.h"

namespace hermes {
namespace parser {
namespace detail {

#if HERMES_PARSE_TS

Optional<ESTree::Node *> JSParserImpl::parseTypeAnnotationTS(
    Optional<SMLoc> wrappedStart) {
  SMLoc start = tok_->getStartLoc();
  ESTree::Node *result = nullptr;

  if (check(TokenKind::identifier)) {
    // Need to check if this is a predicate, which requires backtracking.
    // Collect messages before advancing so a lexer error on the lookahead token
    // is not emitted twice when restoring the save point.
    JSLexer::SavePoint savePoint{&lexer_};
    ESTree::Node *id = setLocation(
        tok_,
        tok_,
        new (context_)
            ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
    bool isPredicate = false;
    {
      CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
      advance(JSLexer::GrammarContext::Type);
      if (check(isIdent_) && !lexer_.isNewLineBeforeCurrentToken()) {
        collect.setDiscardMessages(false);
        isPredicate = true;
      } else {
        savePoint.restore();
      }
    }
    if (isPredicate) {
      SMLoc wrappedStart = advance(JSLexer::GrammarContext::Type).Start;
      CHECK_RECURSION;
      auto optType = parseTypeAnnotationTS(wrappedStart);
      if (!optType)
        return None;
      result = setLocation(
          start,
          getPrevTokenEndLoc(),
          new (context_) ESTree::TSTypePredicateNode(id, *optType));
    }
  }

  if (!result) {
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
              TokenKind::l_paren,
              "in constructor type",
              "start of type",
              start))
        return None;
      auto optResult =
          parseTSFunctionType(start, typeParams, IsConstructorType::Yes);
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
  }

  if (!lexer_.isNewLineBeforeCurrentToken() &&
      checkAndEat(TokenKind::rw_extends, JSLexer::GrammarContext::Type)) {
    CHECK_RECURSION;
    // Parse a conditional type.
    auto optCheck = parseTypeAnnotationTS();
    if (!optCheck)
      return None;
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
        result,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSConditionalTypeNode(
            result, *optCheck, *optTrue, *optFalse));
  }

  if (wrappedStart)
    return setLocation(
        *wrappedStart,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSTypeAnnotationNode(result));

  return result;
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

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSUnionTypeNode(std::move(types)));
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

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSIntersectionTypeNode(std::move(types)));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTypeOperator() {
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
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeOperatorNode(op, type));
}

Optional<ESTree::Node *> JSParserImpl::parseTSTupleType() {
  assert(check(TokenKind::l_square));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  ESTree::NodeList types{};

  while (!check(TokenKind::r_square)) {
    auto optType = parseTypeAnnotationTS();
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

Optional<ESTree::Node *> JSParserImpl::parseTSFunctionType(
    SMLoc start,
    ESTree::Node *typeParams,
    IsConstructorType isConstructorType) {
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

  auto optReturnType = parseTypeAnnotationTS();
  if (!optReturnType)
    return None;

  if (isConstructorType == IsConstructorType::Yes) {
    return setLocation(
        start,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSConstructorTypeNode(
            std::move(params), *optReturnType, typeParams));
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
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext.hasValue() && *optNext == TokenKind::colon) {
      SMLoc thisStart = advance(JSLexer::GrammarContext::Type).Start;
      advance(JSLexer::GrammarContext::Type);
      auto typeAnnotation = parseTypeAnnotationTS();
      if (!typeAnnotation)
        return false;

      params.push_back(*setLocation(
          thisStart,
          getPrevTokenEndLoc(),
          new (context_) ESTree::IdentifierNode(
              thisIdent_, *typeAnnotation, /* optional */ false)));
      hasNext = checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type);
    } else if (optNext.hasValue() && *optNext == TokenKind::question) {
      error(tok_->getSourceRange(), "'this' constraint may not be optional");
      return false;
    }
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

    auto optParam = parseTSFunctionTypeParam();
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

bool JSParserImpl::checkTSParameterModifier() {
  if (!checkN(
          TokenKind::rw_static,
          staticIdent_,
          TokenKind::rw_export,
          readonlyIdent_,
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

Optional<ESTree::Node *> JSParserImpl::parseTSFunctionTypeParam() {
  SMLoc start = tok_->getStartLoc();

  ESTree::NodeLabel accessibilityNode = nullptr;
  bool readonlyNode = false;
  bool staticNode = false;
  bool exportNode = false;

  while (checkTSParameterModifier()) {
    if (!staticNode && checkN(TokenKind::rw_static, staticIdent_)) {
      staticNode = true;
    } else if (!exportNode && check(TokenKind::rw_export)) {
      exportNode = true;
    } else if (!readonlyNode && check(readonlyIdent_)) {
      readonlyNode = true;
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

  auto optParam = parseBindingElement(Param{});
  if (!optParam)
    return None;

  if (accessibilityNode || readonlyNode || staticNode || exportNode) {
    return setLocation(
        start,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSParameterPropertyNode(
            *optParam,
            accessibilityNode,
            readonlyNode,
            staticNode,
            exportNode));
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

  if (check(namespaceIdent_)) {
    return parseTSNamespaceDeclaration();
  }

  assert(check(TokenKind::rw_enum));
  return parseTSEnumDeclaration();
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
  assert(check(TokenKind::rw_enum));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  auto optName = parseBindingIdentifier(Param{});
  if (!optName) {
    errorExpected(
        TokenKind::identifier, "in enum declaration", "start of enum", start);
    return None;
  }
  ESTree::Node *name = *optName;

  if (!eat(
          TokenKind::l_brace,
          JSLexer::GrammarContext::Type,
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

    if (!checkAndEat(TokenKind::comma, JSLexer::GrammarContext::Type))
      break;
  }

  if (!eat(
          TokenKind::r_brace,
          JSLexer::GrammarContext::Type,
          "in enum declaration",
          "start of enum",
          start))
    return None;

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSEnumDeclarationNode(name, std::move(members)));
}

Optional<ESTree::Node *> JSParserImpl::parseTSEnumMember() {
  SMLoc start = tok_->getStartLoc();

  auto optName = parseBindingIdentifier(Param{});
  if (!optName) {
    errorExpected(
        TokenKind::identifier, "in enum member", "start of member", start);
    return None;
  }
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
      new (context_) ESTree::TSEnumMemberNode(name, init));
}

Optional<ESTree::Node *> JSParserImpl::parseTSNamespaceDeclaration() {
  assert(check(namespaceIdent_));
  SMLoc start = advance(JSLexer::GrammarContext::Type).Start;

  auto optName = parseTSQualifiedName();
  if (!optName) {
    errorExpected(
        TokenKind::identifier,
        "in namespace declaration",
        "start of namespace",
        start);
    return None;
  }
  ESTree::Node *name = *optName;

  if (!eat(
          TokenKind::l_brace,
          JSLexer::GrammarContext::Type,
          "in namespace declaration",
          "start of namespace",
          start))
    return None;

  ESTree::NodeList members{};

  while (!check(TokenKind::r_brace)) {
    auto optMember =
        parseStatementListItem(Param{}, AllowImportExport::Yes, members);
    if (!optMember)
      return None;
  }

  if (!eat(
          TokenKind::r_brace,
          JSLexer::GrammarContext::Type,
          "in namespace declaration",
          "start of namespace",
          start))
    return None;

  ESTree::Node *body = setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSModuleBlockNode(std::move(members)));

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSModuleMemberNode(name, body));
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
      new (context_) ESTree::TSTypeParameterNode(name, constraint, init));
}

Optional<ESTree::Node *> JSParserImpl::parseTSPostfixType() {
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
    case TokenKind::l_square:
      return parseTSTupleType();
    case TokenKind::rw_this:
      return setLocation(
          start,
          advance(JSLexer::GrammarContext::Type).End,
          new (context_) ESTree::TSThisTypeNode());
    case TokenKind::rw_static:
    case TokenKind::identifier:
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

Optional<ESTree::Node *> JSParserImpl::parseTSQualifiedName() {
  SMLoc start = tok_->getStartLoc();
  ESTree::Node *typeName = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::IdentifierNode(
          tok_->getResWordOrIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  while (checkAndEat(TokenKind::period, JSLexer::GrammarContext::Type)) {
    if (!check(TokenKind::identifier) && !tok_->isResWord()) {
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

  if (!(tok_->isResWord() || check(TokenKind::identifier))) {
    errorExpected(
        TokenKind::identifier, "in type query", "start of type query", start);
    return None;
  }

  ESTree::Node *typeName = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::IdentifierNode(
          tok_->getResWordOrIdentifier(), nullptr, false));
  advance(JSLexer::GrammarContext::Type);

  while (checkAndEat(TokenKind::period, JSLexer::GrammarContext::Type)) {
    if (!check(TokenKind::identifier) && !tok_->isResWord()) {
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

  return setLocation(
      start,
      getPrevTokenEndLoc(),
      new (context_) ESTree::TSTypeQueryNode(typeName));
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

  if (kind == methodIdent_ && check(TokenKind::l_square)) {
    JSLexer::SavePoint savePoint{&lexer_};
    bool isIndexSignature = false;
    {
      CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
      advance(JSLexer::GrammarContext::Type);
      if (check(TokenKind::identifier)) {
        OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
        isIndexSignature = optNext && *optNext == TokenKind::colon;
      }
      collect.setDiscardMessages(!isIndexSignature);
    }
    if (isIndexSignature)
      return parseTSIndexSignature(start, readonly);
    savePoint.restore();
  }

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
    auto optType = parseTypeAnnotationTS(annotStart);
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

Optional<ESTree::Node *> JSParserImpl::parseTSIndexSignature(
    SMLoc start,
    bool readonly) {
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
          std::move(params), returnType, readonly));
}

#endif

} // namespace detail
} // namespace parser
} // namespace hermes
