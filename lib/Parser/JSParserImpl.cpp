/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "JSParserImpl.h"

#include "hermes/AST/ESTreeJSONDumper.h"
#include "hermes/Support/PerfSection.h"

#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/Support/SaveAndRestore.h"

using llvh::cast;
using llvh::dyn_cast;
using llvh::isa;

namespace hermes {
namespace parser {
namespace detail {

JSParserImpl::JSParserImpl(
    Context &context,
    std::unique_ptr<llvh::MemoryBuffer> input)
    : context_(context),
      kw_(context_.keywords()),
      sm_(context.getSourceErrorManager()),
      lexer_(
          std::move(input),
          context.getSourceErrorManager(),
          context.getAllocator(),
          &context.getStringTable(),
          context.isStrictMode()),
      pass_(FullParse) {
  initializeIdentifiers();
}

JSParserImpl::JSParserImpl(Context &context, uint32_t bufferId, ParserPass pass)
    : context_(context),
      kw_(context_.keywords()),
      sm_(context.getSourceErrorManager()),
      lexer_(
          bufferId,
          context.getSourceErrorManager(),
          context.getAllocator(),
          &context.getStringTable(),
          context.isStrictMode()),
      pass_(pass) {
  preParsed_ = context.getPreParsedBufferInfo(bufferId);
  initializeIdentifiers();
}

void JSParserImpl::initializeIdentifiers() {
  lexer_.setIsFlow(context_.getParseFlow());

  getIdent_ = kw_.identGet;
  setIdent_ = kw_.identSet;
  initIdent_ = kw_.identInit;
  useStrictIdent_ = kw_.identUseStrict;
  showSourceIdent_ = kw_.identShowSource;
  hideSourceIdent_ = kw_.identHideSource;
  sensitiveIdent_ = kw_.identSensitive;
  useStaticBuiltinIdent_ = kw_.identUseStaticBuiltin;
  letIdent_ = kw_.identLet;
  ofIdent_ = kw_.identOf;
  fromIdent_ = kw_.identFrom;
  asIdent_ = kw_.identAs;
  implementsIdent_ = kw_.identImplements;
  interfaceIdent_ = kw_.identInterface;
  packageIdent_ = kw_.identPackage;
  privateIdent_ = kw_.identPrivate;
  protectedIdent_ = kw_.identProtected;
  prototypeIdent_ = kw_.identPrototype;
  publicIdent_ = kw_.identPublic;
  staticIdent_ = kw_.identStatic;
  methodIdent_ = kw_.identMethod;
  constructorIdent_ = kw_.identConstructor;
  yieldIdent_ = kw_.identYield;
  newIdent_ = kw_.identNew;
  targetIdent_ = kw_.identTarget;
  importIdent_ = kw_.identImport;
  metaIdent_ = kw_.identMeta;
  valueIdent_ = kw_.identValue;
  typeIdent_ = kw_.identType;
  asyncIdent_ = kw_.identAsync;
  argumentsIdent_ = kw_.identArguments;
  awaitIdent_ = kw_.identAwait;

#if HERMES_PARSE_FLOW

  typeofIdent_ = kw_.identTypeof;
  declareIdent_ = kw_.identDeclare;
  protoIdent_ = kw_.identProto;
  opaqueIdent_ = kw_.identOpaque;
  plusIdent_ = kw_.identFlowPlus;
  minusIdent_ = kw_.identFlowMinus;
  moduleIdent_ = kw_.identModule;
  exportsIdent_ = kw_.identExports;
  esIdent_ = kw_.identES;
  commonJSIdent_ = kw_.identCommonJS;
  mixinsIdent_ = kw_.identMixins;

  mixedIdent_ = kw_.identMixed;
  emptyIdent_ = kw_.identEmpty;
  boolIdent_ = kw_.identBool;
  voidIdent_ = kw_.identVoid;
  nullIdent_ = kw_.identNull;

  mappedTypeOptionalIdent_ = kw_.identMappedTypeOptional;
  mappedTypePlusOptionalIdent_ = kw_.identMappedTypePlusOptional;
  mappedTypeMinusOptionalIdent_ = kw_.identMappedTypeMinusOptional;

  checksIdent_ = kw_.identChecks;
  impliesIdent_ = kw_.identImplies;

  // Flow Component syntax
  componentIdent_ = kw_.identComponent;
  rendersIdent_ = kw_.identRenders;
  rendersMaybeOperator_ = kw_.identRendersMaybe;
  rendersStarOperator_ = kw_.identRendersStar;
  hookIdent_ = kw_.identHook;

  // Flow match expressions and statements
  matchIdent_ = kw_.identMatch;
  underscoreIdent_ = kw_.identUnderscore;

  // Flow Record syntax
  recordIdent_ = kw_.identRecord;

  // Flow `writeonly` variance modifier (Flow-only counterpart to readonly).
  writeonlyIdent_ = kw_.identWriteonly;
#endif

#if HERMES_PARSE_TS
  uniqueIdent_ = kw_.identUnique;
  satisfiesIdent_ = kw_.identSatisfies;
#endif

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  thisIdent_ = kw_.identThis;
  anyIdent_ = kw_.identAny;
  booleanIdent_ = kw_.identBoolean;
  numberIdent_ = kw_.identNumber;
  stringIdent_ = kw_.identString;
  symbolIdent_ = kw_.identSymbol;
  bigintIdent_ = kw_.identBigint;
  neverIdent_ = kw_.identNever;
  undefinedIdent_ = kw_.identUndefined;
  unknownIdent_ = kw_.identUnknown;
  keyofIdent_ = kw_.identKeyof;
  readonlyIdent_ = kw_.identReadonly;
  namespaceIdent_ = kw_.identNamespace;
  isIdent_ = kw_.identIs;
  inferIdent_ = kw_.identInfer;
  assertsIdent_ = kw_.identAsserts;
  outIdent_ = kw_.identOut;
  constIdent_ = kw_.identConst;
#endif

  // Generate the string representation of all tokens.
  for (unsigned i = 0; i != NUM_JS_TOKENS; ++i)
    tokenIdent_[i] = lexer_.getIdentifier(tokenKindStr((TokenKind)i));
}

Optional<ESTree::ProgramNode *> JSParserImpl::parse() {
  PerfSection parsing("Parsing JavaScript");
  tok_ = lexer_.advance();
  auto res = parseProgram();
  if (!res)
    return None;
  if (lexer_.getSourceMgr().getErrorCount() != 0)
    return None;
  return res.getValue();
}

void JSParserImpl::errorExpected(
    ArrayRef<TokenKind> toks,
    const char *where,
    const char *what,
    SMLoc whatLoc) {
  llvh::SmallString<4> str;
  llvh::raw_svector_ostream ss{str};

  for (unsigned i = 0; i < toks.size(); ++i) {
    // Insert a separator after the first token.
    if (i > 0) {
      // Use " or " instead of ", " before the last token.
      if (i == toks.size() - 1)
        ss << " or ";
      else
        ss << ", ";
    }
    ss << "'" << tokenKindStr(toks[i]) << "'";
  }

  ss << " expected";

  // Optionally append the 'where' description.
  if (where)
    ss << " " << where;

  SMLoc errorLoc = tok_->getStartLoc();
  SourceErrorManager::SourceCoords curCoords;
  SourceErrorManager::SourceCoords whatCoords;

  // If the location of 'what' is provided, find its and the error's source
  // coordinates.
  if (whatLoc.isValid()) {
    sm_.findBufferLineAndLoc(errorLoc, curCoords);
    sm_.findBufferLineAndLoc(whatLoc, whatCoords);
  }

  if (whatCoords.isSameSourceLineAs(curCoords)) {
    // If the what source coordinates are on the same line as the error, show
    // them both.
    sm_.error(
        errorLoc,
        SourceErrorManager::combineIntoRange(whatLoc, errorLoc),
        ss.str(),
        Subsystem::Parser);
  } else {
    sm_.error(errorLoc, ss.str(), Subsystem::Parser);

    if (what && whatCoords.isValid())
      sm_.note(whatLoc, what, Subsystem::Parser);
  }
}

bool JSParserImpl::need(
    TokenKind kind,
    const char *where,
    const char *what,
    SMLoc whatLoc) {
  if (tok_->getKind() == kind) {
    return true;
  }
  errorExpected(kind, where, what, whatLoc);
  return false;
}

bool JSParserImpl::eat(
    TokenKind kind,
    JSLexer::GrammarContext grammarContext,
    const char *where,
    const char *what,
    SMLoc whatLoc) {
  if (need(kind, where, what, whatLoc)) {
    advance(grammarContext);
    return true;
  }
  return false;
}

bool JSParserImpl::checkAndEat(
    TokenKind kind,
    JSLexer::GrammarContext grammarContext) {
  if (tok_->getKind() == kind) {
    advance(grammarContext);
    return true;
  }
  return false;
}

bool JSParserImpl::checkAndEat(
    UniqueString *ident,
    JSLexer::GrammarContext grammarContext) {
  if (check(ident)) {
    advance(grammarContext);
    return true;
  }
  return false;
}

bool JSParserImpl::checkAssign() const {
  return checkN(
      TokenKind::equal,
      TokenKind::starequal,
      TokenKind::slashequal,
      TokenKind::percentequal,
      TokenKind::plusequal,
      TokenKind::minusequal,
      TokenKind::lesslessequal,
      TokenKind::greatergreaterequal,
      TokenKind::greatergreatergreaterequal,
      TokenKind::starstarequal,
      TokenKind::pipepipeequal,
      TokenKind::ampampequal,
      TokenKind::questionquestionequal,
      TokenKind::ampequal,
      TokenKind::caretequal,
      TokenKind::pipeequal);
}

bool JSParserImpl::checkEndAssignmentExpression(
    OfEndsAssignment ofEndsAssignment) const {
  return checkN(
             TokenKind::rw_in,
             TokenKind::r_paren,
             TokenKind::r_brace,
             TokenKind::r_square,
             TokenKind::comma,
             TokenKind::semi,
             TokenKind::colon,
             TokenKind::eof) ||
      (ofEndsAssignment == OfEndsAssignment::Yes && checkUnescaped(ofIdent_)) ||
      lexer_.isNewLineBeforeCurrentToken();
}

bool JSParserImpl::checkAsyncFunction() {
  // async [no LineTerminator here] function
  // ^
  assert(
      checkUnescaped(asyncIdent_) &&
      "check for async function must occur at 'async'");
  // Avoid passing TokenKind::rw_function here, because parseFunctionHelper
  // relies on seeing `async` in order to construct its AST node.
  // This function must also be idempotent to allow for branching based on its
  // result in parseStatementListItem without having to store another flag,
  // for example.
  OptValue<TokenKind> optNext = lexer_.lookahead1(llvh::None);
  return optNext.hasValue() && *optNext == TokenKind::rw_function;
}

bool JSParserImpl::eatSemi(bool optional) {
  if (tok_->getKind() == TokenKind::semi) {
    advance();
    return true;
  }

  if (tok_->getKind() == TokenKind::r_brace ||
      tok_->getKind() == TokenKind::eof) {
    return true;
  }
  if (lexer_.isNewLineBeforeCurrentToken()) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    // If the statement ends with a type, the next token was scanned as a part
    // of that type.
    if (context_.getParseTypes())
      lexer_.rescanTokenAfterType(JSLexer::GrammarContext::AllowRegExp);
#endif
    return true;
  }

  if (!optional)
    error(tok_->getStartLoc(), "';' expected");
  return false;
}

void JSParserImpl::processDirective(UniqueString *directive) {
  seenDirectives_.push_back(directive);
  if (directive == useStrictIdent_)
    setStrictMode(true);
  if (directive == useStaticBuiltinIdent_)
    setUseStaticBuiltin();
}

bool JSParserImpl::recursionDepthExceeded() {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  ++recursionLimitHitCount_;
#endif
  error(
      tok_->getStartLoc(),
      "Too many nested expressions/statements/declarations");
  return true;
}

Optional<ESTree::ProgramNode *> JSParserImpl::parseProgram() {
  SMLoc startLoc = tok_->getStartLoc();
  SaveFunctionState saveFunctionState{this};
  ESTree::NodeList stmtList;

  if (!parseStatementList(
          Param{}, TokenKind::eof, true, AllowImportExport::Yes, stmtList))
    return None;

  SMLoc endLoc = startLoc;
  if (!stmtList.empty()) {
    endLoc = stmtList.back().getEndLoc();
  }
  auto *program = setLocation(
      startLoc,
      endLoc,
      new (context_) ESTree::ProgramNode(std::move(stmtList)));
  return program;
}

Optional<ESTree::Node *> JSParserImpl::parseFunctionDeclaration(
    Param param,
    bool forceEagerly) {
  return parseFunctionHelper(param, true, forceEagerly);
}

Optional<ESTree::Node *> JSParserImpl::parseFunctionHelper(
    Param param,
    bool isDeclaration,
    bool forceEagerly) {
  // function or async function
  assert(check(TokenKind::rw_function) || checkUnescaped(asyncIdent_));
  bool isAsync = checkUnescaped(asyncIdent_);

  SMLoc startLoc = advance().Start;

  if (isAsync) {
    // async function
    //       ^
    advance();
  }

  bool isGenerator = checkAndEat(TokenKind::star);

  // newParamYield setting per the grammar:
  // FunctionDeclaration: BindingIdentifier[?Yield, ?Await]
  // FunctionExpression: BindingIdentifier[~Yield, ~Await]
  // GeneratorFunctionDeclaration: BindingIdentifier[?Yield, ?Await]
  // GeneratorFunctionExpression: BindingIdentifier[+Yield, ~Await]
  // AsyncFunctionDeclaration: BindingIdentifier[?Yield, ?Await]
  // AsyncFunctionExpression: BindingIdentifier[+Yield, +Await]
  // AsyncGeneratorDeclaration: BindingIdentifier[?Yield, ?Await]
  // AsyncGeneratorExpression: BindingIdentifier[+Yield, +Await]
  bool nameParamYield = isDeclaration ? paramYield_ : isGenerator;
  llvh::SaveAndRestore<bool> saveNameParamYield(paramYield_, nameParamYield);
  bool nameParamAwait = isDeclaration ? paramAwait_ : isAsync;
  llvh::SaveAndRestore<bool> saveNameParamAwait(paramAwait_, nameParamAwait);

  // identifier
  auto optId = parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
  // If this is a default function declaration, then we can match
  // [+Default] function ( FormalParameters ) { FunctionBody }
  // so the identifier is optional and we can make it nullptr.
  if (isDeclaration && !param.has(ParamDefault) && !optId) {
    errorExpected(
        TokenKind::identifier,
        "after 'function'",
        "location of 'function'",
        startLoc);
    return None;
  }

  ESTree::Node *typeParams = nullptr;

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(TokenKind::less)) {
    auto optTypeParams = parseTypeParamsFlow();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }
#endif

#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(TokenKind::less)) {
    auto optTypeParams = parseTSTypeParameters();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }
#endif

  // (
  if (!need(
          TokenKind::l_paren,
          "at start of function parameter list",
          isDeclaration ? "function declaration starts here"
                        : "function expression starts here",
          startLoc)) {
    return None;
  }

  ESTree::NodeList paramList;

  SaveFunctionState saveFunctionState{this};
  llvh::SaveAndRestore<bool> saveArgsAndBodyParamYield(
      paramYield_, isGenerator);
  llvh::SaveAndRestore<bool> saveArgsAndBodyParamAwait(paramAwait_, isAsync);

  if (!parseFormalParameters(param, paramList, saveNameParamAwait.get()))
    return None;

  ESTree::Node *returnType = nullptr;
  ESTree::Node *predicate = nullptr;
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(TokenKind::colon)) {
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    if (!check(checksIdent_)) {
      auto optRet = parseReturnTypeAnnotationFlow(annotStart);
      if (!optRet)
        return None;
      returnType = *optRet;
    }

    if (check(checksIdent_)) {
      auto optPred = parsePredicateFlow();
      if (!optPred)
        return None;
      predicate = *optPred;
    }
  }
#endif
#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(TokenKind::colon)) {
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    auto optRet = parseReturnTypeAnnotationTS(annotStart);
    if (!optRet)
      return None;
    returnType = *optRet;
  }
  if (isDeclaration && !check(TokenKind::l_brace) && context_.getParseTS() &&
      eatSemi(/* optional */ true)) {
    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSDeclareFunctionNode(
            optId ? *optId : nullptr,
            std::move(paramList),
            typeParams,
            returnType,
            isGenerator,
            isAsync));
  }
#endif

  // {
  if (!need(
          TokenKind::l_brace,
          isDeclaration ? "in function declaration" : "in function expression",
          isDeclaration ? "start of function declaration"
                        : "start of function expression",
          startLoc)) {
    return None;
  }

  // Grammar context to be used when lexing the closing brace.
  auto grammarContext =
      isDeclaration ? JSLexer::AllowRegExp : JSLexer::AllowDiv;

  if (pass_ == PreParse) {
    // Create the nodes we want to keep before the AllocationScope.
    ESTree::FunctionLikeNode *node;

    if (isDeclaration) {
      auto *decl = new (context_) ESTree::FunctionDeclarationNode(
          optId ? *optId : nullptr,
          std::move(paramList),
          nullptr,
          typeParams,
          returnType,
          predicate,
          isGenerator,
          isAsync);
      // Initialize the node with a blank body.
      decl->_body = new (context_) ESTree::BlockStatementNode({}, false);
      node = decl;
    } else {
      auto *expr = new (context_) ESTree::FunctionExpressionNode(
          optId ? *optId : nullptr,
          std::move(paramList),
          nullptr,
          typeParams,
          returnType,
          predicate,
          isGenerator,
          isAsync);
      // Initialize the node with a blank body.
      expr->_body = new (context_) ESTree::BlockStatementNode({}, false);
      node = expr;
    }

    AllocationScope scope(context_.getAllocator());
    auto body = parseFunctionBody(
        Param{},
        false,
        saveArgsAndBodyParamYield.get(),
        saveNameParamAwait.get(),
        grammarContext,
        true);
    if (!body)
      return None;

    return setLocation(startLoc, body.getValue(), node);
  }

  auto parsedBody = parseFunctionBody(
      Param{},
      forceEagerly,
      saveArgsAndBodyParamYield.get(),
      saveNameParamAwait.get(),
      grammarContext,
      true);
  if (!parsedBody)
    return None;
  auto *body = parsedBody.getValue();

  ESTree::FunctionLikeNode *node;
  if (isDeclaration) {
    auto *decl = new (context_) ESTree::FunctionDeclarationNode(
        optId ? *optId : nullptr,
        std::move(paramList),
        body,
        typeParams,
        returnType,
        predicate,
        isGenerator,
        isAsync);
    node = decl;
  } else {
    auto *expr = new (context_) ESTree::FunctionExpressionNode(
        optId ? *optId : nullptr,
        std::move(paramList),
        body,
        typeParams,
        returnType,
        predicate,
        isGenerator,
        isAsync);
    node = expr;
  }
  return setLocation(startLoc, body, node);
}

bool JSParserImpl::parseFormalParameters(
    Param param,
    ESTree::NodeList &paramList,
    bool outerParamAwait) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
#endif
  // `arguments` in the parameters of a non-arrow function is its own.
  llvh::SaveAndRestore<SMLoc> saveArgumentsLoc(lastArgumentsLoc_);
  assert(check(TokenKind::l_paren) && "FormalParameters must start with '('");
  // (
  SMLoc lparenLoc = advance().Start;

  bool hasNext = true;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  // The first parameter can be 'this' in Flow and TypeScript.
  if (context_.getParseTypes() && check(TokenKind::rw_this)) {
    auto *name = tok_->getResWordIdentifier();
    SMLoc thisParamStart = advance().Start;

    ESTree::Node *type = nullptr;
    // Only Flow requires a type.
    if (!context_.getParseTS() ||
        !checkN(TokenKind::comma, TokenKind::r_paren)) {
      SMLoc annotStart = tok_->getStartLoc();
      if (!eat(
              TokenKind::colon,
              JSLexer::GrammarContext::Type,
              "in 'this' type annotation",
              "start of 'this'",
              thisParamStart))
        return false;

      auto optType = parseTypeAnnotation(annotStart);
      if (!optType)
        return false;
      type = *optType;
    }
    paramList.push_back(*setLocation(
        thisParamStart,
        getPrevTokenEndLoc(),
        new (context_) ESTree::IdentifierNode(name, type, false)));

    hasNext = checkAndEat(TokenKind::comma);
  }
#endif

  while (hasNext && !check(TokenKind::r_paren)) {
#if HERMES_PARSE_TS
    if (check(TokenKind::at) && context_.getParseTS()) {
      auto optDecorated = parseTSDecoratedParameter(param, outerParamAwait);
      if (!optDecorated)
        return false;
      paramList.push_back(**optDecorated);
      if (isa<ESTree::RestElementNode>((*optDecorated)->_parameter))
        break;
      hasNext = checkAndEat(TokenKind::comma);
      continue;
    }
#endif
    if (check(TokenKind::dotdotdot)) {
      // BindingRestElement.
      auto optRestElem = parseBindingRestElement(param);
      if (!optRestElem)
        return false;
      paramList.push_back(*optRestElem.getValue());
      break;
    }

    // BindingElement.
#if HERMES_PARSE_TS
    auto optElem = context_.getParseTS()
        ? parseTSParameter(param)
        : parseBindingElement(param, AllowTypeAnnotation::YesOrOptional);
#else
    auto optElem =
        parseBindingElement(param, AllowTypeAnnotation::YesOrOptional);
#endif
    if (!optElem)
      return false;

    paramList.push_back(*optElem.getValue());

    hasNext = checkAndEat(TokenKind::comma);
  }

  // )
  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowRegExp,
          "at end of function parameter list",
          "start of parameter list",
          lparenLoc)) {
    return false;
  }

  return true;
}

Optional<ESTree::Node *> JSParserImpl::parseStatement(Param param) {
  CHECK_RECURSION;

#define _RET(parseFunc)       \
  if (auto res = (parseFunc)) \
    return res.getValue();    \
  else                        \
    return None;

  switch (tok_->getKind()) {
    case TokenKind::l_brace:
      _RET(parseBlock(param));
    case TokenKind::rw_var:
      _RET(parseVariableStatement(Param{}));
    case TokenKind::semi:
      _RET(parseEmptyStatement());
    case TokenKind::rw_if:
      _RET(parseIfStatement(param.get(ParamReturn)));
    case TokenKind::rw_while:
      _RET(parseWhileStatement(param.get(ParamReturn)));
    case TokenKind::rw_do:
      _RET(parseDoWhileStatement(param.get(ParamReturn)));
    case TokenKind::rw_for:
      _RET(parseForStatement(param.get(ParamReturn)));
    case TokenKind::rw_continue:
      _RET(parseContinueStatement());
    case TokenKind::rw_break:
      _RET(parseBreakStatement());
    case TokenKind::rw_return:
      if (!param.has(ParamReturn) && !context_.allowReturnOutsideFunction()) {
        // Illegal location for a return statement, but we can keep parsing.
        error(tok_->getSourceRange(), "'return' not in a function");
      }
      _RET(parseReturnStatement());
    case TokenKind::rw_with:
      _RET(parseWithStatement(param.get(ParamReturn)));
    case TokenKind::rw_switch:
      _RET(parseSwitchStatement(param.get(ParamReturn)));
    case TokenKind::rw_throw:
      _RET(parseThrowStatement(Param{}));
    case TokenKind::rw_try:
      _RET(parseTryStatement(param.get(ParamReturn)));
    case TokenKind::rw_debugger:
      _RET(parseDebuggerStatement());

    default:
#if HERMES_PARSE_FLOW
      if (context_.getParseFlow() && context_.getParseFlowMatch() &&
          LLVM_UNLIKELY(checkMaybeFlowMatch())) {
        auto optMatch = tryParseMatchStatementFlow(param.get(ParamReturn));
        if (!optMatch)
          return None;
        if (*optMatch)
          return *optMatch;
      }
#endif
      _RET(parseExpressionOrLabelledStatement(param.get(ParamReturn)));
  }

#undef _RET
}

llvh::SmallVector<llvh::SmallString<24>, 1> JSParserImpl::copySeenDirectives()
    const {
  llvh::SmallVector<llvh::SmallString<24>, 1> copies;
  for (UniqueString *directive : llvh::ArrayRef<UniqueString *>(seenDirectives_)
                                     .drop_front(firstFunctionDirective_)) {
    copies.emplace_back(directive->str());
  }
  return copies;
}

Optional<ESTree::BlockStatementNode *> JSParserImpl::parseFunctionBody(
    Param param,
    bool eagerly,
    bool paramYield,
    bool paramAwait,
    JSLexer::GrammarContext grammarContext,
    bool parseDirectives) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<const char *> resetNoColon(
      noTypedArrowAtColon_, nullptr);
  llvh::SaveAndRestore<bool> resetReserveOuter(reserveOuterColon_, false);
  llvh::SaveAndRestore<unsigned> resetExcludeDepth(colonExcludeDepth_, 0);
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
  llvh::SaveAndRestore<SpeculativeColonTracker *> resetTracker(
      speculativeColonTracker_, nullptr);
#endif
  if (pass_ == LazyParse && !eagerly) {
    auto startLoc = tok_->getStartLoc();
    assert(
        preParsed_->functionInfo.count(startLoc) == 1 &&
        "no function info stored during preparse");
    PreParsedFunctionInfo functionInfo = preParsed_->functionInfo[startLoc];
    SMLoc endLoc = functionInfo.end;
    if ((unsigned)(endLoc.getPointer() - startLoc.getPointer()) >=
        context_.getPreemptiveFunctionCompilationThreshold()) {
      lexer_.seek(endLoc);
      advance(grammarContext);
      // Ensure the prev token end loc is set correctly because we used seek to
      // get to the current spot to the advance() had no way to restore it
      // properly.
      // This is necessary to ensure that arrow functions parsed lazily get the
      // correct source range (for "show source").
      lexer_.setPrevTokenEndLoc(endLoc);

      // PreParse collected directives idents into \c PreParsedFunctionInfo,
      // iterate on them and fabricate directive nodes into the body node so
      // the semantic validator can scan them back.
      ESTree::NodeList stmtList;
      for (const llvh::SmallString<24> &directive : functionInfo.directives) {
        auto *strLit = new (context_)
            ESTree::StringLiteralNode(lexer_.getIdentifier(directive));
        auto *dirStmt = new (context_)
            ESTree::ExpressionStatementNode(strLit, strLit->_value);
        stmtList.push_back(*dirStmt);
      }

      auto *body =
          new (context_) ESTree::BlockStatementNode(std::move(stmtList), false);
      body->isLazyFunctionBody = true;
      body->outerStrictMode = outerStrictMode_;
      // Set params based on what they were at the _start_ of the function's
      // source, not what they are now, because they might have changed.
      // For example,
      // get [yield]() {}
      // means different things based on the value of paramYield at `get`,
      // not at the `{`.
      body->paramYield = paramYield;
      body->paramAwait = paramAwait;
      body->bufferId = lexer_.getBufferId();
      body->containsArrowFunctions = functionInfo.containsArrowFunctions;
      body->mayUseOuterArguments = functionInfo.mayUseOuterArguments;
      return setLocation(startLoc, endLoc, body);
    }
  }

  const SMLoc oldArgumentsLoc = lastArgumentsLoc_;
  auto body = parseBlock(
      ParamReturn,
      grammarContext,
      parseDirectives,
      /* isFunctionBody */ true);
  if (!body)
    return None;

  // `arguments` in the body of a non-arrow function is its own.
  if (!isArrowFunction_)
    lastArgumentsLoc_ = oldArgumentsLoc;

  if (pass_ == PreParse) {
    preParsed_->functionInfo[(*body)->getStartLoc()] = PreParsedFunctionInfo{
        (*body)->getEndLoc(), copySeenDirectives(), containsArrowFunctions_};
  }

  return body;
}

Optional<ESTree::Node *> JSParserImpl::parseDeclaration(
    Param param,
    AllowImportExport allowExport) {
  CHECK_RECURSION;

  assert(checkDeclaration() && "invalid start for declaration");

  if (check(TokenKind::rw_function) ||
      (checkUnescaped(asyncIdent_) && checkAsyncFunction())) {
    auto fdecl = parseFunctionDeclaration(Param{});
    if (!fdecl)
      return None;

    return *fdecl;
  }

  if (check(TokenKind::at))
    return parseDecoratedDeclaration(Param{}, allowExport);

  if (check(TokenKind::rw_class) || checkTSAbstractClass())
    return parseClassDeclaration(Param{}, tok_->getStartLoc(), {});

  bool isLexical = check(TokenKind::rw_const) || checkUnescaped(letIdent_);
#if HERMES_PARSE_TS
  if (check(TokenKind::rw_const) && checkTSConstEnum())
    isLexical = false;
#endif
  if (isLexical) {
    auto optLexDecl = parseLexicalDeclaration(ParamIn);
    if (!optLexDecl)
      return None;

    return *optLexDecl;
  }

  if (checkUnescaped(kw_.identUsing) || (checkUnescaped(awaitIdent_))) {
    // using Identifier
    // ^
    // await using Identifier
    // ^
    auto optUsingDecl = parseUsingDeclaration(param);
    if (!optUsingDecl)
      return None;

    return *optUsingDecl;
  }

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow()) {
    auto optDecl = parseFlowDeclaration();
    if (!optDecl)
      return None;
    return *optDecl;
  }
#endif

#if HERMES_PARSE_TS
  if (context_.getParseTS()) {
    auto optDecl = parseTSDeclaration();
    if (!optDecl)
      return None;
    return *optDecl;
  }
#endif

  assert(false && "checkDeclaration() returned true without a declaration");
  return None;
}

bool JSParserImpl::parseStatementListItem(
    Param param,
    AllowImportExport allowImportExport,
    ESTree::NodeList &stmtList) {
  if (checkDeclaration()) {
    auto decl = parseDeclaration(Param{}, allowImportExport);
    if (!decl)
      return false;

    stmtList.push_back(*decl.getValue());
#if HERMES_PARSE_FLOW
  } else if (context_.getParseFlow() && checkDeclareType()) {
    // declare var, declare function, declare interface, etc.
    SMLoc start = advance(JSLexer::GrammarContext::Type).Start;
    auto decl = parseDeclareFLow(start);
    if (!decl)
      return false;
    stmtList.push_back(*decl.getValue());
#endif
  } else if (tok_->getKind() == TokenKind::rw_import) {
    // 'import' can indicate an import declaration, but it's also possible a
    // Statement begins with a call to `import()`, so do a lookahead to see if
    // the next token is '('.
    // It can also be import.meta, so check for '.'.
    auto optNext = lexer_.lookahead1<false>(None);
    if (optNext.hasValue() &&
        (*optNext == TokenKind::l_paren || *optNext == TokenKind::period)) {
      auto stmt = parseStatement(param.get(ParamReturn));
      if (!stmt)
        return false;

      stmtList.push_back(*stmt.getValue());
    } else {
      auto importDecl = parseImportDeclaration();
      if (!importDecl) {
        return false;
      }

      stmtList.push_back(*importDecl.getValue());
      if (allowImportExport == AllowImportExport::No) {
        error(
            importDecl.getValue()->getSourceRange(),
            "import declaration must be at top level of module");
      }
    }
  } else if (tok_->getKind() == TokenKind::rw_export) {
    auto exportDecl = parseExportDeclaration();
    if (!exportDecl) {
      return false;
    }

    if (allowImportExport == AllowImportExport::Yes) {
      stmtList.push_back(**exportDecl);
    } else {
      error(
          exportDecl.getValue()->getSourceRange(),
          "export declaration must be at top level of module");
    }
  } else {
    auto stmt = parseStatement(param.get(ParamReturn));
    if (!stmt)
      return false;

    stmtList.push_back(*stmt.getValue());
  }

  return true;
}

template <typename... Tail>
Optional<bool> JSParserImpl::parseStatementList(
    Param param,
    TokenKind until,
    bool parseDirectives,
    AllowImportExport allowImportExport,
    ESTree::NodeList &stmtList,
    Tail... otherUntil) {
  if (parseDirectives) {
    const SMLoc prologueLoc = tok_->getStartLoc();
    ESTree::ExpressionStatementNode *dirStmt;
    while (check(TokenKind::string_literal) &&
           (dirStmt = parseDirective(prologueLoc)) != nullptr) {
      stmtList.push_back(*dirStmt);
    }
  }

  while (!check(TokenKind::eof) && !checkN(until, otherUntil...)) {
    if (!parseStatementListItem(param, allowImportExport, stmtList)) {
      return None;
    }
  }

  return true;
}

Optional<ESTree::BlockStatementNode *> JSParserImpl::parseBlock(
    Param param,
    JSLexer::GrammarContext grammarContext,
    bool parseDirectives,
    bool isFunctionBody) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<const char *> resetNoColon(
      noTypedArrowAtColon_, nullptr);
  llvh::SaveAndRestore<bool> resetReserveOuter(reserveOuterColon_, false);
  llvh::SaveAndRestore<unsigned> resetExcludeDepth(colonExcludeDepth_, 0);
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
  llvh::SaveAndRestore<SpeculativeColonTracker *> resetTracker(
      speculativeColonTracker_, nullptr);
#endif
  // {
  assert(check(TokenKind::l_brace));
  SMLoc startLoc = advance().Start;

  ESTree::NodeList stmtList;

  if (!parseStatementList(
          param,
          TokenKind::r_brace,
          parseDirectives,
          AllowImportExport::No,
          stmtList)) {
    return None;
  }

  // }
  auto *body = setLocation(
      startLoc,
      tok_,
      new (context_) ESTree::BlockStatementNode(std::move(stmtList), false));
  // The next token isn't a part of the function.
  if (isFunctionBody)
    setStrictMode(outerStrictMode_);
  if (!eat(
          TokenKind::r_brace,
          grammarContext,
          "at end of block",
          "block starts here",
          startLoc))
    return None;

  return body;
}

void JSParserImpl::checkReservedReference(SMRange range, UniqueString *id) {
  // In strict mode, `yield` and all other reserved words are scanned as such.
  if (id == yieldIdent_ && paramYield_)
    error(range, "Unexpected usage of 'yield' as an identifier reference");
  else if (id == letIdent_ && isStrictMode() && !inTSAmbientContext_)
    error(range, "Unexpected usage of 'let' as an identifier reference");
}

void JSParserImpl::checkReparsedIdentifier(ESTree::IdentifierNode *ident) {
  if (paramAwait_ && ident->_name == awaitIdent_) {
    error(
        ident->getSourceRange(),
        "Unexpected usage of 'await' as an identifier");
  }
}

bool JSParserImpl::validateBindingIdentifier(
    Param param,
    SMRange range,
    UniqueString *id,
    TokenKind kind) {
  if (id == yieldIdent_) {
    // yield is permitted as BindingIdentifier in the grammar,
    // and prohibited with static semantics.
    if ((isStrictMode() && !inTSAmbientContext_) || paramYield_) {
      error(range, "Unexpected usage of 'yield' as an identifier");
    }
  }

  if (id == awaitIdent_) {
    // await is permitted as BindingIdentifier in the grammar,
    // and prohibited with static semantics.
    if (paramAwait_) {
      error(range, "Unexpected usage of 'await' as an identifier");
    }
  }

  if (isStrictMode() && id == letIdent_ && !inTSAmbientContext_) {
    // ES9.0 12.1.1
    // BindingIdentifier : Identifier
    // Identifier : IdentifierName (but not ReservedWord)
    // It is a Syntax Error if this phrase is contained in strict mode code
    // and the StringValue of IdentifierName is: "implements", "interface",
    // "let", "package", "private", "protected", "public", "static", or
    // "yield".
    // NOTE: All except 'let' are scanned as reserved words instead of
    // identifiers, so we only check for `let` here.
    error(
        range,
        "Invalid use of strict mode reserved word as binding identifier");
  }

  return isNameKind(kind) || kind == TokenKind::rw_yield;
}

Optional<ESTree::IdentifierNode *> JSParserImpl::parseBindingIdentifier(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  if (!check(TokenKind::identifier) && !tok_->isResWord()) {
    return None;
  }
  SMRange identRng = tok_->getSourceRange();

  // If we have an identifier or reserved word, then store it and the kind,
  // and pass it to the validateBindingIdentifier function.
  UniqueString *id = tok_->getResWordOrIdentifier();
  TokenKind kind = tok_->getKind();
  if (!validateBindingIdentifier(param, tok_->getSourceRange(), id, kind)) {
    return None;
  }
  advance();

  ESTree::Node *type = nullptr;
  bool optional = false;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if (allowTypeAnnotation != AllowTypeAnnotation::No &&
      context_.getParseTypes()) {
    if (check(TokenKind::question)) {
      optional = true;
      advance(JSLexer::GrammarContext::Type);
    }

    if (check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optType = parseTypeAnnotation(annotStart);
      if (!optType)
        return None;
      type = *optType;
    }
  }
#endif

  return setLocation(
      identRng,
      getPrevTokenEndLoc(),
      new (context_) ESTree::IdentifierNode(id, type, optional));
}

Optional<ESTree::VariableDeclarationNode *>
JSParserImpl::parseLexicalDeclaration(Param param) {
  assert(
      (check(TokenKind::rw_var) || check(TokenKind::rw_const) ||
       checkUnescaped(letIdent_)) &&
      "parseLexicalDeclaration() expects var/const/let");
  bool isConst = check(TokenKind::rw_const);
  auto kindIdent = tok_->getResWordOrIdentifier();

  SMLoc startLoc = advance().Start;

  ESTree::NodeList declList;
  if (!parseVariableDeclarationList(param, declList, startLoc))
    return None;

  if (!eatSemi())
    return None;

  if (isConst && !inTSAmbientContext_) {
    for (const ESTree::Node &decl : declList) {
      const auto *varDecl = cast<ESTree::VariableDeclaratorNode>(&decl);
      if (!varDecl->_init) {
        // ES9.0 13.3.1.1
        // LexicalBinding : BindingIdentifier Initializer
        // It is a Syntax Error if Initializer is not present and
        // IsConstantDeclaration of the LexicalDeclaration containing this
        // LexicalBinding is true.
        // Note that we don't perform this check in the SemanticValidator
        // because `const` declarations in `for` loops don't need initializers.
        error(
            varDecl->getSourceRange(),
            "missing initializer in const declaration");
      }
    }
  }

  auto *res = setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::VariableDeclarationNode(kindIdent, std::move(declList)));

  if (!inTSAmbientContext_)
    ensureDestructuringInitialized(res);

  return res;
}

Optional<ESTree::VariableDeclarationNode *> JSParserImpl::parseUsingDeclaration(
    Param param) {
  assert(checkUnescaped(awaitIdent_) || checkUnescaped(kw_.identUsing));

  // Determine if this is 'using' or 'await using'.
  bool isAwaitUsing = checkUnescaped(awaitIdent_);
  SMLoc startLoc = advance().Start;
  UniqueString *kindIdent = kw_.identUsing;

  if (isAwaitUsing) {
    // await using Identifier
    //       ^
    if (isAtErrorLimit())
      return None;
    assert(checkUnescaped(kw_.identUsing));
    advance();
    kindIdent = kw_.identAwaitUsing;
  }

  ESTree::NodeList declList;
  if (!parseVariableDeclarationList(
          param, declList, startLoc, VariableDeclAllowPattern::No))
    return None;

  if (!eatSemi())
    return None;

  // 'using' declarations require initializers.
  for (const ESTree::Node &decl : declList) {
    const auto *varDecl = llvh::cast<ESTree::VariableDeclaratorNode>(&decl);
    if (!varDecl->_init) {
      error(
          varDecl->getSourceRange(),
          "missing initializer in using declaration");
    }
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::VariableDeclarationNode(kindIdent, std::move(declList)));
}

Optional<ESTree::VariableDeclarationNode *>
JSParserImpl::parseVariableStatement(Param param) {
  return parseLexicalDeclaration(ParamIn);
}

Optional<ESTree::PrivateNameNode *> JSParserImpl::parsePrivateName() {
  assert(check(TokenKind::private_identifier));
  auto *privateIdent = tok_->getPrivateIdentifier();
  ESTree::Node *ident = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::IdentifierNode(privateIdent, nullptr, false));
  if (privateIdent == constructorIdent_) {
    error(ident->getSourceRange(), "Private names cannot be '#constructor'");
  }
  SMLoc start = advance(JSLexer::GrammarContext::AllowDiv).Start;
  return setLocation(
      start, ident, new (context_) ESTree::PrivateNameNode(ident));
}

bool JSParserImpl::parseVariableDeclarationList(
    Param param,
    ESTree::NodeList &declList,
    SMLoc declLoc,
    VariableDeclAllowPattern allowPattern) {
  do {
    auto optDecl = parseVariableDeclaration(param, declLoc, allowPattern);
    if (!optDecl)
      return false;
    declList.push_back(*optDecl.getValue());
  } while (checkAndEat(TokenKind::comma));

  return true;
}

void JSParserImpl::ensureDestructuringInitialized(
    ESTree::VariableDeclarationNode *declNode) {
  for (auto &elem : declNode->_declarations) {
    auto *declarator = cast<ESTree::VariableDeclaratorNode>(&elem);

    if (!isa<ESTree::PatternNode>(declarator->_id) || declarator->_init)
      continue;

    error(
        declarator->_id->getSourceRange(),
        "destucturing declaration must be initialized");
  }
}

Optional<ESTree::VariableDeclaratorNode *>
JSParserImpl::parseVariableDeclaration(
    Param param,
    SMLoc declLoc,
    VariableDeclAllowPattern allowPattern) {
  ESTree::Node *target;
  SMLoc startLoc = tok_->getStartLoc();

  if (allowPattern == VariableDeclAllowPattern::Yes &&
      check(TokenKind::l_square, TokenKind::l_brace)) {
    auto optPat = parseBindingPattern(param);
    if (!optPat)
      return None;

    target = *optPat;
  } else {
    auto optIdent = parseBindingIdentifier(Param{});
    if (!optIdent) {
      errorExpected(
          TokenKind::identifier,
          "in declaration",
          "declaration started here",
          declLoc);
      return None;
    }

    target = *optIdent;
#if HERMES_PARSE_TS
    if (check(TokenKind::exclaim) && context_.getParseTS() &&
        param.has(ParamIn) && !(*optIdent)->_typeAnnotation &&
        !(*optIdent)->_optional && !lexer_.isNewLineBeforeCurrentToken()) {
      // x!: T
      advance();
      if (check(TokenKind::colon)) {
        SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
        auto optType = parseTypeAnnotationTS(annotStart);
        if (!optType)
          return None;
        (*optIdent)->_typeAnnotation = *optType;
        target->setEndLoc(getPrevTokenEndLoc());
      }
    }
#endif
  }

  // No initializer?
  if (!check(TokenKind::equal)) {
    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::VariableDeclaratorNode(nullptr, target));
  };

  // Parse the initializer.
  auto debugLoc = advance().Start;

  auto expr = parseAssignmentExpression(
      param,
      /* eagerly */ false,
      AllowTypedArrowFunction::Yes,
      CoverTypedParameters::No);
  if (!expr)
    return None;

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      debugLoc,
      new (context_) ESTree::VariableDeclaratorNode(*expr, target));
}

Optional<ESTree::Node *> JSParserImpl::parseBindingPattern(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
#endif
  assert(
      check(TokenKind::l_square, TokenKind::l_brace) &&
      "BindingPattern expects '{' or '['");
  if (check(TokenKind::l_square)) {
    auto optAB = parseArrayBindingPattern(param, allowTypeAnnotation);
    if (!optAB)
      return None;
    return *optAB;
  } else {
    auto optOB = parseObjectBindingPattern(param, allowTypeAnnotation);
    if (!optOB)
      return None;
    return *optOB;
  }
}

Optional<ESTree::ArrayPatternNode *> JSParserImpl::parseArrayBindingPattern(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  assert(check(TokenKind::l_square) && "ArrayBindingPattern expects '['");
  AllowTypeAnnotation allowElementType =
      allowPatternElementType(allowTypeAnnotation);

  // Eat the '[', recording the start location.
  auto startLoc = advance().Start;

  ESTree::NodeList elemList;

  if (!check(TokenKind::r_square)) {
    for (;;) {
      if (check(TokenKind::comma)) {
        // Elision.
        elemList.push_back(
            *setLocation(tok_, tok_, new (context_) ESTree::EmptyNode()));
      } else if (check(TokenKind::dotdotdot)) {
        // BindingRestElement.
        auto optRestElem = parseBindingRestElement(param, allowElementType);
        if (!optRestElem)
          return None;
        elemList.push_back(*optRestElem.getValue());
        break;
      } else {
        // BindingElement.
        auto optElem = parseBindingElement(param, allowElementType);
        if (!optElem)
          return None;
        elemList.push_back(*optElem.getValue());
      }

      if (!checkAndEat(TokenKind::comma))
        break;
      if (check(TokenKind::r_square)) // Check for ",]".
        break;
    }
  }

  if (!eat(
          TokenKind::r_square,
          JSLexer::AllowDiv,
          "at end of array binding pattern '[...'",
          "location of '['",
          startLoc))
    return None;

  ESTree::Node *type = nullptr;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if (context_.getParseTypes() &&
      allowTypeAnnotation != AllowTypeAnnotation::No) {
#if HERMES_PARSE_TS
    if (allowTypeAnnotation == AllowTypeAnnotation::YesOrOptional &&
        context_.getParseTS()) {
      // `({x}?: T)`. A pattern has no field for this.
      checkAndEat(TokenKind::question, JSLexer::GrammarContext::Type);
    }
#endif
    if (check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optType = parseTypeAnnotation(annotStart);
      if (!optType)
        return None;
      type = *optType;
    }
  }
#endif

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ArrayPatternNode(std::move(elemList), type));
}

Optional<ESTree::Node *> JSParserImpl::parseBindingElement(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  CHECK_RECURSION;
  ESTree::Node *elem;

  if (check(TokenKind::l_square, TokenKind::l_brace)) {
    auto optPat = parseBindingPattern(param, allowTypeAnnotation);
    if (!optPat)
      return None;
    elem = *optPat;
  } else {
    auto optIdent = parseBindingIdentifier(param, allowTypeAnnotation);
    if (!optIdent) {
      error(
          tok_->getStartLoc(),
          "identifier, '{' or '[' expected in binding pattern");
      return None;
    }
    elem = *optIdent;
  }

  // No initializer?
  if (!check(TokenKind::equal))
    return elem;

  auto optInit = parseBindingInitializer(param, elem);
  if (!optInit)
    return None;
  return *optInit;
}

Optional<ESTree::Node *> JSParserImpl::parseBindingRestElement(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  assert(
      check(TokenKind::dotdotdot) &&
      "BindingRestElement expected to start with '...'");

  auto startLoc = advance().Start;

  auto optElem = parseBindingElement(param, allowTypeAnnotation);
  if (!optElem)
    return None;
  if (isa<ESTree::AssignmentPatternNode>(*optElem)) {
    error(
        optElem.getValue()->getSourceRange(),
        "rest elemenent may not have a default initializer");
    return None;
  }
#if HERMES_PARSE_TS
  if (context_.getParseTS()) {
    // Flow allows this.
    auto *ident = dyn_cast<ESTree::IdentifierNode>(*optElem);
    if (ident && ident->_optional)
      error(ident->getSourceRange(), "rest element may not be optional");
  }
#endif

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::RestElementNode(*optElem));
}

Optional<ESTree::AssignmentPatternNode *> JSParserImpl::parseBindingInitializer(
    Param param,
    ESTree::Node *left) {
  assert(check(TokenKind::equal) && "binding initializer requires '='");

  // Parse the initializer.
  auto debugLoc = advance().Start;

  auto expr = parseAssignmentExpression(ParamIn + param);
  if (!expr)
    return None;

  return setLocation(
      left,
      getPrevTokenEndLoc(),
      debugLoc,
      new (context_) ESTree::AssignmentPatternNode(left, *expr));
}

Optional<ESTree::ObjectPatternNode *> JSParserImpl::parseObjectBindingPattern(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  assert(check(TokenKind::l_brace) && "ObjectBindingPattern expects '{'");
  AllowTypeAnnotation allowElementType =
      allowPatternElementType(allowTypeAnnotation);

  // Eat the '{', recording the start location.
  auto startLoc = advance().Start;

  ESTree::NodeList propList{};

  if (!check(TokenKind::r_brace)) {
    for (;;) {
      if (check(TokenKind::dotdotdot)) {
        // BindingRestProperty.
        auto optRestElem = parseBindingRestProperty(param, allowElementType);
        if (!optRestElem)
          return None;
        propList.push_back(*optRestElem.getValue());
        break;
      }
      auto optProp = parseBindingProperty(param, allowElementType);
      if (!optProp)
        return None;

      propList.push_back(**optProp);

      if (!checkAndEat(TokenKind::comma))
        break;
      if (check(TokenKind::r_brace)) // check for ",}"
        break;
    }
  }

  if (!eat(
          TokenKind::r_brace,
          JSLexer::AllowDiv,
          "at end of object binding pattern '{...'",
          "location of '{'",
          startLoc))
    return None;

  ESTree::Node *type = nullptr;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if (context_.getParseTypes() &&
      allowTypeAnnotation != AllowTypeAnnotation::No) {
#if HERMES_PARSE_TS
    if (allowTypeAnnotation == AllowTypeAnnotation::YesOrOptional &&
        context_.getParseTS()) {
      // `({x}?: T)`. A pattern has no field for this.
      checkAndEat(TokenKind::question, JSLexer::GrammarContext::Type);
    }
#endif
    if (check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optType = parseTypeAnnotation(annotStart);
      if (!optType)
        return None;
      type = *optType;
    }
  }
#endif

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ObjectPatternNode(std::move(propList), type));
}

Optional<ESTree::PropertyNode *> JSParserImpl::parseBindingProperty(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  bool computed = check(TokenKind::l_square);
  TokenKind keyKind = tok_->getKind();
  SMLoc startLoc = tok_->getStartLoc();
  auto optKey = parsePropertyName();
  if (!optKey)
    return None;
  ESTree::Node *key = optKey.getValue();

  ESTree::Node *value = nullptr;
  bool shorthand = false;

  if (checkAndEat(TokenKind::colon)) {
    // PropertyName ":" BindingElement
    //               ^
    auto optElement = parseBindingElement(Param{}, allowTypeAnnotation);
    if (!optElement)
      return None;
    value = optElement.getValue();
  } else {
    // SingleNameBinding :
    //   BindingIdentifier Initializer[opt]
    //                     ^

    // Must validate BindingIdentifier, because there are certain identifiers
    // which are valid as PropertyName but not as BindingIdentifier.
    auto *ident = dyn_cast<ESTree::IdentifierNode>(key);
    if (!ident || computed ||
        !validateBindingIdentifier(
            Param{}, ident->getSourceRange(), ident->_name, keyKind)) {
      error(startLoc, "identifier expected in object binding pattern");
      return None;
    }

    shorthand = true;

    if (check(TokenKind::equal)) {
      // BindingIdentifier Initializer
      //                   ^
      // Clone the key because parseBindingInitializer will wrap it.
      auto *left = setLocation(
          ident,
          ident,
          new (context_) ESTree::IdentifierNode(ident->_name, nullptr, false));
      auto optInit = parseBindingInitializer(param + ParamIn, left);
      if (!optInit)
        return None;

      value = *optInit;
    } else {
      // BindingIdentifier
      //                   ^
      // Shorthand property initialization, clone the key directly.
      value = setLocation(
          ident,
          ident,
          new (context_) ESTree::IdentifierNode(ident->_name, nullptr, false));
    }
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::PropertyNode(
          key, value, initIdent_, computed, false, shorthand));
}

Optional<ESTree::Node *> JSParserImpl::parseBindingRestProperty(
    Param param,
    AllowTypeAnnotation allowTypeAnnotation) {
  assert(
      check(TokenKind::dotdotdot) &&
      "BindingRestProperty expected to start with '...'");

  auto startLoc = advance().Start;

  // NOTE: the spec says that this cannot be another pattern, even though it
  // would make sense.
#if 0
  auto optElem = parseBindingElement(param, allowTypeAnnotation);
#else
  auto optElem = parseBindingIdentifier(param, allowTypeAnnotation);
#endif
  if (!optElem) {
    error(
        tok_->getStartLoc(),
        "identifier expected after '...' in object pattern");
    return None;
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::RestElementNode(*optElem));
}

Optional<ESTree::EmptyStatementNode *> JSParserImpl::parseEmptyStatement() {
  assert(check(TokenKind::semi));
  auto *empty =
      setLocation(tok_, tok_, new (context_) ESTree::EmptyStatementNode());
  advance();

  return empty;
}

Optional<ESTree::Node *> JSParserImpl::parseExpressionOrLabelledStatement(
    Param param) {
  bool startsWithIdentifier = check(TokenKind::identifier);

  // ES9.0 13.5
  // Lookahead cannot be any of: {, function, async function, class, let [
  // A class can also start with a decorator.
  // Allow execution to continue because the expression may be parsed,
  // but report an error because it will be ambiguous whether the parse was
  // correct.
  if (checkN(
          TokenKind::l_brace,
          TokenKind::rw_function,
          TokenKind::rw_class,
          TokenKind::at) ||
      (checkUnescaped(asyncIdent_) && checkAsyncFunction())) {
    // There's no need to stop reporting errors.
    error(
        tok_->getSourceRange(),
        "declaration not allowed as expression statement");
  }

  if (checkUnescaped(letIdent_)) {
    // A `/` after the name is a division, which lookahead1() assumes too.
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext && *optNext == TokenKind::l_square) {
      // let [
      error(
          tok_->getSourceRange(),
          "ambiguous 'let [': either a 'let' binding or a member expression");
    }
  }

  SMLoc startLoc = tok_->getStartLoc();
  auto optExpr = parseExpression(ParamIn, CoverTypedParameters::No);
  if (!optExpr)
    return None;

  // Check whether this is a label. The expression must have started with an
  // identifier, be just an identifier and be
  // followed by ':'
  if (startsWithIdentifier && isa<ESTree::IdentifierNode>(optExpr.getValue()) &&
      checkAndEat(TokenKind::colon)) {
    auto *id = cast<ESTree::IdentifierNode>(optExpr.getValue());
    // With an escape, `await` is only a name.
    checkReparsedIdentifier(id);

    ESTree::Node *body = nullptr;
    if (check(TokenKind::rw_function)) {
      auto optFunc = parseFunctionDeclaration(param);
      if (!optFunc)
        return None;
      /// ES9.0 13.13.1
      /// It is a Syntax Error if any source text matches this rule.
      /// LabelledItem : FunctionDeclaration
      /// NOTE: GeneratorDeclarations are disallowed as part of the grammar
      /// as well, so all FunctionDeclarations are disallowed as labeled
      /// items, except via an AnnexB extension which is unsupported in
      /// Hermes.
      error(
          optFunc.getValue()->getSourceRange().Start,
          "Function declaration not allowed as body of labeled statement");
      body = optFunc.getValue();
    } else {
      // Statement
      auto optBody = parseStatement(param.get(ParamReturn));
      if (!optBody)
        return None;
      body = optBody.getValue();
    }

    return setLocation(
        id, body, new (context_) ESTree::LabeledStatementNode(id, body));
  } else {
    if (!eatSemi())
      return None;

    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_)
            ESTree::ExpressionStatementNode(optExpr.getValue(), nullptr));
  }
}

Optional<ESTree::IfStatementNode *> JSParserImpl::parseIfStatement(
    Param param) {
  assert(check(TokenKind::rw_if));
  SMLoc startLoc = advance().Start;

  SMLoc condLoc = tok_->getStartLoc();
  if (!eat(
          TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "after 'if'",
          "location of 'if'",
          startLoc))
    return None;
  auto optTest = parseExpression();
  if (!optTest)
    return None;
  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowRegExp,
          "at end of 'if' condition",
          "'if' condition starts here",
          condLoc))
    return None;

  /// Parse a statement or (only in loose mode) a function declaration.
  /// ES2022 B.3.3 allows FunctionDeclaration as consequent and alternate.
  /// These FunctionDeclarations are supposed to be processed precisely as if
  /// they were surrounded by BlockStatement, including function promotion.
  /// To allow this, surround them with a synthetic BlockStatement and set the
  /// 'implicit' flag to true to indicate that it wasn't in the original source.
  auto parseStatementOrFunctionDeclaration =
      [this, param]() -> Optional<ESTree::Node *> {
    if (check(TokenKind::rw_function)) {
      auto optFunction = parseFunctionDeclaration(Param{});
      if (!optFunction)
        return None;
      if (isStrictMode()) {
        error(
            (*optFunction)->getStartLoc(),
            "In strict mode, functions cannot be declared in if statements");
      }
      auto *function =
          llvh::dyn_cast<ESTree::FunctionDeclarationNode>(*optFunction);
      if (!function) {
        error(
            (*optFunction)->getSourceRange(),
            "a function without a body cannot be declared in an if statement");
        return None;
      }
      if (function->_generator || function->_async) {
        error(
            (*optFunction)->getStartLoc(),
            "Functions in if statements cannot be generator/async");
      }
      ESTree::NodeList stmts;
      stmts.push_back(**optFunction);
      return setLocation(
          *optFunction,
          *optFunction,
          new (context_) ESTree::BlockStatementNode(
              std::move(stmts), /* implicit */ true));
    }
    auto optStatement = parseStatement(param.get(ParamReturn));
    if (!optStatement)
      return None;
    return *optStatement;
  };

  auto optConsequent = parseStatementOrFunctionDeclaration();
  if (!optConsequent)
    return None;

  if (checkAndEat(TokenKind::rw_else)) {
    auto optAlternate = parseStatementOrFunctionDeclaration();
    if (!optAlternate)
      return None;

    return setLocation(
        startLoc,
        optAlternate.getValue(),
        new (context_) ESTree::IfStatementNode(
            optTest.getValue(),
            optConsequent.getValue(),
            optAlternate.getValue()));
  } else {
    return setLocation(
        startLoc,
        optConsequent.getValue(),
        new (context_) ESTree::IfStatementNode(
            optTest.getValue(), optConsequent.getValue(), nullptr));
  }
}

Optional<ESTree::WhileStatementNode *> JSParserImpl::parseWhileStatement(
    Param param) {
  assert(check(TokenKind::rw_while));
  SMLoc startLoc = advance().Start;

  if (!eat(
          TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "after 'while'",
          "location of 'while'",
          startLoc))
    return None;
  auto optTest = parseExpression();
  if (!optTest)
    return None;
  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowRegExp,
          "at end of 'while' condition",
          "location of 'while'",
          startLoc))
    return None;

  auto optBody = parseStatement(param.get(ParamReturn));
  if (!optBody)
    return None;

  return setLocation(
      startLoc,
      optBody.getValue(),
      new (context_)
          ESTree::WhileStatementNode(optBody.getValue(), optTest.getValue()));
}

Optional<ESTree::DoWhileStatementNode *> JSParserImpl::parseDoWhileStatement(
    Param param) {
  assert(check(TokenKind::rw_do));
  SMLoc startLoc = advance().Start;

  auto optBody = parseStatement(param.get(ParamReturn));
  if (!optBody)
    return None;

  SMLoc whileLoc = tok_->getStartLoc();
  if (!eat(
          TokenKind::rw_while,
          JSLexer::AllowRegExp,
          "at end of 'do-while'",
          "'do-while' starts here",
          startLoc))
    return None;

  if (!eat(
          TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "after 'do-while'",
          "location of 'while'",
          whileLoc))
    return None;
  auto optTest = parseExpression();
  if (!optTest)
    return None;
  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowRegExp,
          "at end of 'do-while' condition",
          "location of 'while'",
          whileLoc))
    return None;

  eatSemi(true);

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::DoWhileStatementNode(optBody.getValue(), optTest.getValue()));
}

Optional<ESTree::Node *> JSParserImpl::parseForStatement(Param param) {
  assert(check(TokenKind::rw_for));
  SMLoc startLoc = advance().Start;

  bool await = false;
  SMRange awaitRng;
  if (paramAwait_ && check(awaitIdent_)) {
    awaitRng = advance();
    await = true;
  }

  SMLoc lparenLoc = tok_->getStartLoc();
  if (!eat(
          TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "after 'for'",
          "location of 'for'",
          startLoc))
    return None;

  ESTree::VariableDeclarationNode *decl = nullptr;
  ESTree::NodePtr expr1 = nullptr;

  // Whether the head starts with `let`, but not with a declaration.
  bool startsWithLetName = false;
  bool startsWithAsync = false;

  // In loose mode, `let` can be a name: for (let;;), for (let in x).
  if (checkN(TokenKind::rw_var, TokenKind::rw_const) ||
      (checkUnescaped(letIdent_) &&
       (isStrictMode() || lexer_.isLetFollowedByDeclStart()))) {
    // Productions valid here:
    //   for ( var/let/const VariableDeclarationList
    //   for [await] ( var/let/const VariableDeclaration
    SMLoc varStartLoc = tok_->getStartLoc();
    auto *declIdent = tok_->getResWordOrIdentifier();
    advance();

    ESTree::NodeList declList;
    if (!parseVariableDeclarationList(Param{}, declList, varStartLoc))
      return None;

    auto endLoc = declList.back().getEndLoc();
    decl = setLocation(
        varStartLoc,
        endLoc,
        new (context_)
            ESTree::VariableDeclarationNode(declIdent, std::move(declList)));
  } else if ((checkUnescaped(kw_.identUsing) &&
              lexer_.isUsingFollowedByIdentifier(kw_))) {
    // for ( using Identifier
    //       ^
    // NOTE: lookahead must not be 'using of', so we check that below.
    SMLoc varStartLoc = advance().Start;

    if (checkUnescaped(kw_.identOf)) {
      // for (using of ....)
      //            ^
      // Not actually a 'using' declaration.
      expr1 = setLocation(
          varStartLoc,
          getPrevTokenEndLoc(),
          new (context_)
              ESTree::IdentifierNode(kw_.identUsing, nullptr, false));
    } else {
      // for ( using [no LineTerminator here] ForBinding
      //                                      ^
      // ForBinding: BindingIdentifier
      assert(
          !lexer_.isNewLineBeforeCurrentToken() &&
          "newline checked by isUsingFollowedByIdentifier");
      auto optIdent = parseBindingIdentifier(param);
      if (!optIdent)
        return None;
      ESTree::NodeList declList;
      auto *declarator = setLocation(
          *optIdent,
          *optIdent,
          new (context_) ESTree::VariableDeclaratorNode(nullptr, *optIdent));
      declList.push_back(*declarator);

      decl = setLocation(
          varStartLoc,
          getPrevTokenEndLoc(),
          new (context_) ESTree::VariableDeclarationNode(
              kw_.identUsing, std::move(declList)));
    }
  } else if (
      checkUnescaped(kw_.identAwait) &&
      lexer_.isAwaitUsingFollowedByIdentifier(kw_)) {
    // await using Identifier
    // ^
    SMLoc varStartLoc = advance().Start;
    advance();

    auto optIdent = parseBindingIdentifier(param);
    if (!optIdent)
      return None;
    ESTree::NodeList declList;
    auto *declarator = setLocation(
        *optIdent,
        *optIdent,
        new (context_) ESTree::VariableDeclaratorNode(nullptr, *optIdent));
    declList.push_back(*declarator);

    decl = setLocation(
        varStartLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::VariableDeclarationNode(
            kw_.identAwaitUsing, std::move(declList)));
  } else {
    if (!check(TokenKind::semi)) {
      startsWithLetName = checkUnescaped(letIdent_);
      startsWithAsync = checkUnescaped(asyncIdent_);
      llvh::Optional<ESTree::Node *> optExpr1;
      if (await) {
        //   for await ( LeftHandSideExpression
        //               ^
        optExpr1 = parseLeftHandSideExpression(IsClassHeritageArgument::No);
      } else {
        // ForStatement:
        //   for ( Expression_opt
        //         ^
        // ForInOfStatement:
        //   for ( LeftHandSideExpression
        //         ^
        // Lookahead for LeftHandSideExpression cannot be 'let' or 'async of'.
        // Both are reported below.
        // To distinguish between the two productions here, we let the resolver
        // check that the LHS of the `of` or `in` is valid (the resolver will
        // throw the error instead of the parser).
        optExpr1 = parseExpression(Param{});
      }
      if (!optExpr1)
        return None;
      expr1 = optExpr1.getValue();
    }
  }

  if (check(TokenKind::rw_in) || checkUnescaped(ofIdent_)) {
    // Productions valid here:
    //   for [await] ( var/let/const VariableDeclaration[In] in/of
    //   for [await] ( LeftHandSideExpression in/of

    if (decl && decl->_declarations.size() > 1) {
      error(
          decl->getSourceRange(),
          "Only one binding must be declared in a for-in/for-of loop");
      return None;
    }

    // Check for destructuring pattern on the left and reparse it.
    if (expr1 &&
        (isa<ESTree::ArrayExpressionNode>(expr1) ||
         isa<ESTree::ObjectExpressionNode>(expr1))) {
      auto optExpr1 = reparseAssignmentPattern(expr1, false);
      if (!optExpr1)
        return None;
      expr1 = *optExpr1;
    }

    // Remember whether we are parsing for-in or for-of.
    bool const forInLoop = check(TokenKind::rw_in);
    advance();

    if (forInLoop && await)
      error(awaitRng, "unexpected 'await' in for..in loop");
    if (!forInLoop && startsWithLetName) {
      error(
          expr1->getSourceRange(),
          "the target of a for..of loop can't start with 'let'");
    }
    if (!forInLoop && !await && startsWithAsync &&
        isa<ESTree::IdentifierNode>(expr1)) {
      error(
          expr1->getSourceRange(),
          "the target of a for..of loop can't be 'async'");
    }

    auto optRightExpr =
        forInLoop ? parseExpression() : parseAssignmentExpression(ParamIn);

    if (!eat(
            TokenKind::r_paren,
            JSLexer::AllowRegExp,
            "after 'for(... in/of ...'",
            "location of '('",
            lparenLoc))
      return None;

    auto optBody = parseStatement(param.get(ParamReturn));
    if (!optBody || !optRightExpr)
      return None;

    ESTree::Node *node;
    if (forInLoop) {
      node = new (context_) ESTree::ForInStatementNode(
          decl ? decl : expr1, optRightExpr.getValue(), optBody.getValue());
    } else {
      node = new (context_) ESTree::ForOfStatementNode(
          decl ? decl : expr1,
          optRightExpr.getValue(),
          optBody.getValue(),
          await);
    }
    return setLocation(startLoc, optBody.getValue(), node);
  } else if (checkAndEat(TokenKind::semi)) {
    // Productions valid here:
    //   for ( var/let/const VariableDeclarationList[In] ; Expressionopt ;
    //   Expressionopt )
    //       Statement
    //   for ( Expression[In]opt ; Expressionopt ; Expressionopt ) Statement

    if (await)
      error(awaitRng, "unexpected 'await' in for loop without 'of'");

    if (decl)
      ensureDestructuringInitialized(decl);

    ESTree::NodePtr test = nullptr;
    if (!check(TokenKind::semi)) {
      auto optTest = parseExpression();
      if (!optTest)
        return None;
      test = optTest.getValue();
    }

    if (!eat(
            TokenKind::semi,
            JSLexer::AllowRegExp,
            "after 'for( ... ; ...'",
            "location of '('",
            lparenLoc))
      return None;

    ESTree::NodePtr update = nullptr;
    if (!check(TokenKind::r_paren)) {
      auto optUpdate = parseExpression();
      if (!optUpdate)
        return None;
      update = optUpdate.getValue();
    }

    if (!eat(
            TokenKind::r_paren,
            JSLexer::AllowRegExp,
            "after 'for( ... ; ... ; ...'",
            "location of '('",
            lparenLoc))
      return None;

    auto optBody = parseStatement(param.get(ParamReturn));
    if (!optBody)
      return None;

    return setLocation(
        startLoc,
        optBody.getValue(),
        new (context_) ESTree::ForStatementNode(
            decl ? decl : expr1, test, update, optBody.getValue()));
  } else {
    errorExpected(
        TokenKind::semi,
        TokenKind::rw_in,
        "inside 'for'",
        "location of the 'for'",
        startLoc);
    return None;
  }
}

Optional<ESTree::ContinueStatementNode *>
JSParserImpl::parseContinueStatement() {
  assert(check(TokenKind::rw_continue));
  SMLoc startLoc = advance().Start;

  if (eatSemi(true))
    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::ContinueStatementNode(nullptr));

  if (!need(
          TokenKind::identifier,
          "after 'continue'",
          "location of 'continue'",
          startLoc))
    return None;
  auto *id = setLocation(
      tok_,
      tok_,
      new (context_)
          ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
  advance();

  if (!eatSemi())
    return None;

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ContinueStatementNode(id));
}

Optional<ESTree::BreakStatementNode *> JSParserImpl::parseBreakStatement() {
  assert(check(TokenKind::rw_break));
  SMLoc startLoc = advance().Start;

  if (eatSemi(true))
    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::BreakStatementNode(nullptr));

  if (!need(
          TokenKind::identifier,
          "after 'break'",
          "location of 'break'",
          startLoc))
    return None;
  auto *id = setLocation(
      tok_,
      tok_,
      new (context_)
          ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
  advance();

  if (!eatSemi())
    return None;

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::BreakStatementNode(id));
}

Optional<ESTree::ReturnStatementNode *> JSParserImpl::parseReturnStatement() {
  assert(check(TokenKind::rw_return));
  SMLoc startLoc = advance().Start;

  if (eatSemi(true))
    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::ReturnStatementNode(nullptr));

  auto optArg = parseExpression();
  if (!optArg)
    return None;

  if (!eatSemi())
    return None;

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ReturnStatementNode(optArg.getValue()));
}

Optional<ESTree::WithStatementNode *> JSParserImpl::parseWithStatement(
    Param param) {
  assert(check(TokenKind::rw_with));
  SMLoc startLoc = advance().Start;

  SMLoc lparenLoc = tok_->getStartLoc();
  if (!eat(
          TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "after 'with'",
          "location of 'with'",
          startLoc))
    return None;

  auto optExpr = parseExpression();
  if (!optExpr)
    return None;

  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowRegExp,
          "after 'with (...'",
          "location of '('",
          lparenLoc))
    return None;

  auto optBody = parseStatement(param.get(ParamReturn));
  if (!optBody)
    return None;

  return setLocation(
      startLoc,
      optBody.getValue(),
      new (context_)
          ESTree::WithStatementNode(optExpr.getValue(), optBody.getValue()));
}

Optional<ESTree::SwitchStatementNode *> JSParserImpl::parseSwitchStatement(
    Param param) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<const char *> resetNoColon(
      noTypedArrowAtColon_, nullptr);
  llvh::SaveAndRestore<bool> resetReserveOuter(reserveOuterColon_, false);
  llvh::SaveAndRestore<unsigned> resetExcludeDepth(colonExcludeDepth_, 0);
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
  llvh::SaveAndRestore<SpeculativeColonTracker *> resetTracker(
      speculativeColonTracker_, nullptr);
#endif
  assert(check(TokenKind::rw_switch));
  SMLoc startLoc = advance().Start;

  SMLoc lparenLoc = tok_->getStartLoc();
  if (!eat(
          TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "after 'switch'",
          "location of 'switch'",
          startLoc))
    return None;

  auto optDiscriminant = parseExpression();
  if (!optDiscriminant)
    return None;

  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowRegExp,
          "after 'switch (...'",
          "location of '('",
          lparenLoc))
    return None;

  SMLoc lbraceLoc = tok_->getStartLoc();
  if (!eat(
          TokenKind::l_brace,
          JSLexer::AllowRegExp,
          "after 'switch (...)'",
          "'switch' starts here",
          startLoc))
    return None;

  ESTree::NodeList clauseList;
  SMLoc defaultLocation; // location of the 'default' clause

  // Parse the switch body.
  while (!check(TokenKind::r_brace)) {
    SMLoc clauseStartLoc = tok_->getStartLoc();

    ESTree::NodePtr testExpr = nullptr;
    bool ignoreClause = false; // Set to true in error recovery when we want to
                               // parse but ignore the parsed statements.
    ESTree::NodeList stmtList;

    SMLoc caseLoc = tok_->getStartLoc();
    SMLoc colonLoc;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    struct CaseCommaPoint {
      JSLexer::SavePoint savePoint;
      const char *commaLocPtr;
      size_t prefixCount;
    };
    CollectMessagesRAII::CollectedMessages casePass1Errors;
    const char *casePass1FailLoc = nullptr;
    bool casePass1HitParamError = false;
    SpeculativeColonTracker caseColonTracker{};
    llvh::SmallVector<size_t, 8> caseColonElemIdx;
    llvh::SmallVector<size_t, 4> caseSepColonElemIdx;
    llvh::SmallVector<CaseCommaPoint, 4> commaPoints;
    llvh::SmallVector<CollectMessagesRAII::CollectedMessages, 4> elemMessages;
    ESTree::NodeList pass1ExprList;
    SMLoc pass1ExprStartLoc;
    bool caseNeedPass2 = false;
    bool caseBodyParsed = false;
    llvh::Optional<JSLexer::SavePoint> caseSavePoint;
    // Keep the speculative cache alive through parseStatementList so an
    // enclosing `case` retry re-entering a nested `switch` inside the case body
    // reuses its memoized Pass 1, Pass 2, or exclusion outcome.
    SpeculativeScope caseSpecScope{this, context_.getParseTypes()};
    bool caseTriedPass1 = false;
    SpeculativeProbeKey casePass1Key{{nullptr, nullptr}, 0};
    SpeculativeProbeKey caseFailFastKey{{nullptr, nullptr}, 0};
    uint64_t caseSavedRecHits = recursionLimitHitCount_;
    const char *cachedCaseExcludeColon = nullptr;
    size_t cachedCaseExcludeElemIdx = 0;
    bool cachedCaseExcludeFail = false;
    bool cachedCaseExcludeReserve = false;
    bool cachedCaseFailFast = false;
#endif
    auto parseColonAndBody = [&]() -> bool {
      colonLoc = tok_->getEndLoc(); // save in case the clause is empty
      if (!eat(
              TokenKind::colon,
              JSLexer::AllowRegExp,
              "after 'case ...' or 'default'",
              "location of 'case'/'default'",
              caseLoc))
        return false;

      /// case Expression : StatementList[opt]
      ///                   ^
      return parseStatementList(
                 param.get(ParamReturn),
                 TokenKind::rw_default,
                 false,
                 AllowImportExport::No,
                 stmtList,
                 TokenKind::rw_case,
                 TokenKind::r_brace)
          .hasValue();
    };
    if (check(TokenKind::rw_case)) {
      CHECK_RECURSION;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      if (context_.getParseTypes()) {
        // Under Flow/TS, parse `case <expr> :` with Speculative first so typed
        // arrows in case expressions work. Diagnostics are buffered per comma
        // element so a trailing retry neither drops prefix diagnostics nor
        // duplicates errors from a discarded trailing attempt. Track element
        // count via elemMessages.size() (O(1)) rather than exprList.size()
        // (O(N) on simple_ilist). Do not commit on `,` alone because
        // `case (a): c => 2, foo();` is valid JS whose `,` belongs to the case
        // body; when walking saved comma positions right-to-left, also validate
        // parseColonAndBody() before committing so `case 0, (a): T[] => (b) :
        // c => 1;` falls through to candidate-colon exclusion instead of
        // committing at `: T[]`.
        caseSavePoint.emplace(&lexer_);
        casePass1Key = makeSpeculativeProbeKey(
            SpeculativeProbeKind::SwitchCasePass1,
            caseLoc.getPointer(),
            ParamIn,
            CoverTypedParameters::No,
            AllowTypedArrowFunction::Speculative);
        caseFailFastKey = makeSpeculativeProbeKey(
            SpeculativeProbeKind::SwitchCaseFailFast,
            caseLoc.getPointer(),
            ParamIn,
            CoverTypedParameters::No,
            AllowTypedArrowFunction::Speculative);
        if (failedSpeculativeProbes_.count(caseFailFastKey)) {
          cachedCaseFailFast = true;
        } else if (failedSpeculativeProbes_.count(casePass1Key)) {
          caseNeedPass2 = true;
        } else {
          auto it = switchCaseExcludeColon_.find(casePass1Key);
          if (it != switchCaseExcludeColon_.end()) {
            cachedCaseExcludeColon = it->second.colon;
            cachedCaseExcludeElemIdx = it->second.elemIdx;
            cachedCaseExcludeFail = it->second.expectFail;
            cachedCaseExcludeReserve = it->second.reserveOuter;
            caseNeedPass2 = true;
          }
        }
        if (!caseNeedPass2) {
          caseTriedPass1 = !cachedCaseFailFast;
          caseSavedRecHits = recursionLimitHitCount_;
          SMLoc pass1ExprEndLoc;
          bool pass1Ok = false;
          bool hitRecursionLimit = false;
          CollectMessagesRAII::CollectedMessages recursionTailMsgs;
          uint64_t savedCaseParamErrs = speculativeParamErrorCount_;
          {
            llvh::SaveAndRestore<SpeculativeColonTracker *> saveTracker(
                speculativeColonTracker_, &caseColonTracker);
            for (;;) {
              const char *delimLocPtr = tok_->getStartLoc().getPointer();
              bool elemUseNo = false;
              if (!elemMessages.empty() && !cachedCaseFailFast) {
                auto commaNoKey = makeSpeculativeProbeKey(
                    SpeculativeProbeKind::SwitchCaseCommaNo,
                    delimLocPtr,
                    ParamIn,
                    CoverTypedParameters::No,
                    AllowTypedArrowFunction::No);
                elemUseNo = failedSpeculativeProbes_.count(commaNoKey) != 0;
              }
              size_t curElemIdx = elemMessages.size();
              size_t colonsBefore = caseColonTracker.colons.size();
              size_t sepColonsBefore = caseColonTracker.separatorColons.size();
              CollectMessagesRAII elemCollect{&sm_, /* discardMessages */ true};
              advance(); // consume 'case' or ','
              if (elemMessages.empty())
                pass1ExprStartLoc = tok_->getStartLoc();
              auto optElem = parseAssignmentExpression(
                  ParamIn,
                  /* eagerly */ false,
                  elemUseNo ? AllowTypedArrowFunction::No
                            : AllowTypedArrowFunction::Speculative,
                  CoverTypedParameters::No);
              for (size_t c = colonsBefore; c < caseColonTracker.colons.size();
                   ++c) {
                caseColonElemIdx.push_back(curElemIdx);
              }
              for (size_t c = sepColonsBefore;
                   c < caseColonTracker.separatorColons.size();
                   ++c) {
                caseSepColonElemIdx.push_back(curElemIdx);
              }
              if (optElem && check(TokenKind::colon)) {
                pass1ExprEndLoc = getPrevTokenEndLoc();
                elemMessages.push_back(elemCollect.takeMessages());
                pass1ExprList.push_back(**optElem);
                pass1Ok = true;
                break;
              }
              if (optElem && check(TokenKind::comma)) {
                elemMessages.push_back(elemCollect.takeMessages());
                pass1ExprList.push_back(**optElem);
                commaPoints.push_back(
                    {JSLexer::SavePoint{&lexer_},
                     tok_->getStartLoc().getPointer(),
                     elemMessages.size()});
                continue;
              }
              if (!optElem && recursionLimitHitCount_ != caseSavedRecHits) {
                hitRecursionLimit = true;
                recursionTailMsgs = elemCollect.takeMessages();
                break;
              }
              casePass1HitParamError =
                  speculativeParamErrorCount_ != savedCaseParamErrs;
              if (!optElem && elemCollect.hasErrors()) {
                // Copy prefix messages + failing element messages for deeper
                // Pass 1 error replay if comma retry and Pass 2 both fail.
                casePass1FailLoc = tok_->getStartLoc().getPointer();
                for (const auto &msg : elemMessages) {
                  for (const auto &entry : msg.messages)
                    casePass1Errors.messages.push_back(entry);
                }
                auto tailMsgs = elemCollect.takeMessages();
                for (auto &entry : tailMsgs.messages)
                  casePass1Errors.messages.push_back(std::move(entry));
                casePass1Errors.lastMessageSuppressed =
                    tailMsgs.lastMessageSuppressed;
              }
              break;
            }
          }
          if (hitRecursionLimit) {
            // Replay prefix + tail in exact source order after elemCollect
            // has exited so error-limit priority is preserved.
            for (auto &msgs : elemMessages)
              CollectMessagesRAII::replayMessages(sm_, std::move(msgs));
            CollectMessagesRAII::replayMessages(
                sm_, std::move(recursionTailMsgs));
            return None;
          }
          if (cachedCaseFailFast && !pass1Ok) {
            CollectMessagesRAII::replayMessages(
                sm_, std::move(casePass1Errors));
            return None;
          }
          // If Pass 1 did not end at `:` and we saw earlier comma-separated
          // elements, walk saved `,` positions right-to-left trying No on the
          // element after `,`, committing only if both `:` follows (with a real
          // expression) and parseColonAndBody() succeeds without parameter
          // error.
          if (!pass1Ok && !commaPoints.empty()) {
            for (size_t i = commaPoints.size(); i-- > 0;) {
              commaPoints[i].savePoint.restore();
              stmtList.clear();
              uint64_t savedTailParamErrs = arrowParamErrorCount_;
              uint64_t savedTailRecHits = recursionLimitHitCount_;
              bool tailHitRec = false;
              CollectMessagesRAII::CollectedMessages tailRecMsgs;
              {
                CollectMessagesRAII tailCollect{
                    &sm_, /* discardMessages */ true};
                advance(); // consume ','
                auto optTail = parseAssignmentExpression(
                    ParamIn,
                    /* eagerly */ false,
                    AllowTypedArrowFunction::No,
                    CoverTypedParameters::No);
                if (optTail && check(TokenKind::colon) &&
                    !isCoverOnlyExpression(*optTail)) {
                  SMLoc tailEndLoc = getPrevTokenEndLoc();
                  llvh::SmallVector<SpeculativeProbeKey, 8> tailCommas;
                  bool bodyOk = false;
                  const char *failPtr = nullptr;
                  {
                    llvh::SaveAndRestore<
                        llvh::SmallVector<SpeculativeProbeKey, 8> *>
                        saveTailCommas(activeCaseTailCommas_, &tailCommas);
                    llvh::SaveAndRestore<const char *> saveSkipLimit(
                        caseTailSkipLimit_, nullptr);
                    llvh::SaveAndRestore<const char *> saveShortLoc(
                        caseTailShortCircuitLoc_, nullptr);
                    bodyOk = parseColonAndBody();
                    if (!bodyOk) {
                      failPtr = caseTailShortCircuitLoc_
                          ? caseTailShortCircuitLoc_
                          : tok_->getStartLoc().getPointer();
                    }
                  }
                  if (!bodyOk && recursionLimitHitCount_ == savedTailRecHits) {
                    for (const auto &commaKey : tailCommas)
                      failedCaseTailCommas_.try_emplace(commaKey, failPtr);
                  }
                  if (bodyOk &&
                      (!tailCollect.hasErrors() ||
                       arrowParamErrorCount_ == savedTailParamErrs)) {
                    size_t keep = commaPoints[i].prefixCount;
                    while (elemMessages.size() > keep) {
                      pass1ExprList.pop_back();
                      elemMessages.pop_back();
                    }
                    elemMessages.push_back(tailCollect.takeMessages());
                    pass1ExprList.push_back(**optTail);
                    pass1ExprEndLoc = tailEndLoc;
                    if (speculativeDepth_ > 1 &&
                        recursionLimitHitCount_ == caseSavedRecHits) {
                      auto commaNoKey = makeSpeculativeProbeKey(
                          SpeculativeProbeKind::SwitchCaseCommaNo,
                          commaPoints[i].commaLocPtr,
                          ParamIn,
                          CoverTypedParameters::No,
                          AllowTypedArrowFunction::No);
                      failedSpeculativeProbes_.insert(commaNoKey);
                    }
                    casePass1Errors.messages.clear();
                    pass1Ok = true;
                    caseBodyParsed = true;
                    break;
                  }
                }
                if (recursionLimitHitCount_ != savedTailRecHits) {
                  tailHitRec = true;
                  tailRecMsgs = tailCollect.takeMessages();
                }
              }
              if (tailHitRec) {
                size_t keep = commaPoints[i].prefixCount;
                for (size_t k = 0; k < keep; ++k)
                  CollectMessagesRAII::replayMessages(
                      sm_, std::move(elemMessages[k]));
                CollectMessagesRAII::replayMessages(
                    sm_, std::move(tailRecMsgs));
                return None;
              }
              stmtList.clear();
            }
          }
          if (pass1Ok) {
            size_t elemCount = elemMessages.size();
            for (auto &msgs : elemMessages)
              CollectMessagesRAII::replayMessages(sm_, std::move(msgs));
            if (elemCount == 1) {
              testExpr = &pass1ExprList.front();
            } else {
              testExpr = setLocation(
                  pass1ExprStartLoc,
                  pass1ExprEndLoc,
                  new (context_)
                      ESTree::SequenceExpressionNode(std::move(pass1ExprList)));
            }
          } else {
            caseSavePoint->restore();
            caseNeedPass2 = true;
          }
        }
      } else
#endif
      {
        advance();
        auto optTestExpr = parseExpression(ParamIn, CoverTypedParameters::No);
        if (!optTestExpr)
          return None;
        testExpr = optTestExpr.getValue();
      }
    } else if (checkAndEat(TokenKind::rw_default)) {
      if (defaultLocation.isValid()) {
        error(clauseStartLoc, "more than one 'default' clause in 'switch'");
        sm_.note(defaultLocation, "first 'default' clause was defined here");

        // We want to continue parsing but ignore the statements.
        ignoreClause = true;
      } else {
        defaultLocation = clauseStartLoc;
      }
    } else {
      errorExpected(
          TokenKind::rw_case,
          TokenKind::rw_default,
          "inside 'switch'",
          "location of 'switch'",
          startLoc);
      return None;
    }

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (caseNeedPass2) {
      auto parseCaseExprList = [&](AllowTypedArrowFunction elemAllow,
                                   const char *excludeColon = nullptr,
                                   size_t excludeFromElem = 0,
                                   bool reserveOuter = false) -> bool {
        advance(); // consume 'case'
        SMLoc exprStartLoc = tok_->getStartLoc();
        ESTree::NodeList exprList;
        size_t elemCount = 0;
        for (;;) {
          Optional<ESTree::Node *> optElem;
          {
            bool applyExclude = excludeColon && elemCount >= excludeFromElem;
            llvh::SaveAndRestore<const char *> saveNoColon(
                noTypedArrowAtColon_,
                applyExclude ? excludeColon : noTypedArrowAtColon_);
            llvh::SaveAndRestore<bool> saveReserve(
                reserveOuterColon_,
                applyExclude ? reserveOuter : reserveOuterColon_);
            llvh::SaveAndRestore<unsigned> saveExcludeDepth(
                colonExcludeDepth_,
                applyExclude ? colonExcludeDepth_ + 1 : colonExcludeDepth_);
            optElem = parseAssignmentExpression(
                ParamIn,
                /* eagerly */ false,
                elemAllow,
                CoverTypedParameters::No);
          }
          if (!optElem)
            return false;
          exprList.push_back(**optElem);
          ++elemCount;
          if (!check(TokenKind::comma))
            break;
          advance();
        }
        SMLoc exprEndLoc = getPrevTokenEndLoc();
        if (elemCount == 1) {
          testExpr = &exprList.front();
        } else {
          testExpr = setLocation(
              exprStartLoc,
              exprEndLoc,
              new (context_)
                  ESTree::SequenceExpressionNode(std::move(exprList)));
        }
        return parseColonAndBody();
      };
      if (cachedCaseExcludeColon != nullptr) {
        llvh::SaveAndRestore<SpeculativeColonTracker *> isolateTracker(
            speculativeColonTracker_, nullptr);
        if (!parseCaseExprList(
                AllowTypedArrowFunction::Speculative,
                cachedCaseExcludeColon,
                cachedCaseExcludeElemIdx,
                cachedCaseExcludeReserve) ||
            cachedCaseExcludeFail)
          return None;
      } else {
        bool canTryCaseExclude =
            (casePass1Errors.messages.empty() || casePass1HitParamError ||
             caseColonTracker.sawAsyncColon) &&
            !noTypedArrowAtColon_ && caseColonTracker.seenAny &&
            caseColonTracker.hasCandidates();
        CollectMessagesRAII::CollectedMessages pass2Errors;
        const char *pass2FailLoc = nullptr;
        bool pass2Failed = false;
        bool pass2Provisional = false;
        uint64_t savedPass2RecHits = recursionLimitHitCount_;
        {
          // Wrap BOTH Pass 2 test parsing and parseColonAndBody in one
          // collector so non-fatal test errors are never emitted twice if Pass
          // 1's deeper diagnostic or candidate exclusion wins.
          uint64_t savedPass2ParamErrs = arrowParamErrorCount_;
          CollectMessagesRAII pass2Collect{&sm_, /* discardMessages */ true};
          if (!parseCaseExprList(AllowTypedArrowFunction::No)) {
            if (recursionLimitHitCount_ != savedPass2RecHits) {
              pass2Collect.setDiscardMessages(false);
              return None;
            }
            pass2Failed = true;
            pass2FailLoc = tok_->getStartLoc().getPointer();
            pass2Errors = pass2Collect.takeMessages();
          } else {
            bool pass2HitParamErr = pass2Collect.hasErrors() &&
                arrowParamErrorCount_ != savedPass2ParamErrs;
            bool pass2CoverOnly = isCoverOnlyExpression(testExpr);
            if ((pass2HitParamErr || pass2CoverOnly) && canTryCaseExclude) {
              pass2Provisional = true;
              pass2FailLoc = tok_->getStartLoc().getPointer();
              pass2Errors = pass2Collect.takeMessages();
            } else {
              pass2Collect.setDiscardMessages(false);
              if (caseTriedPass1 && speculativeDepth_ > 1 &&
                  recursionLimitHitCount_ == caseSavedRecHits) {
                failedSpeculativeProbes_.insert(casePass1Key);
              }
            }
          }
        }
        if (pass2Failed || pass2Provisional) {
          bool excludeSucceeded = false;
          const char *winningSuffixColon = nullptr;
          size_t winningSuffixElemIdx = 0;
          bool winningSuffixReserve = false;
          CollectMessagesRAII::CollectedMessages bestFailErrors;
          const char *bestFailLoc = nullptr;
          const char *bestFailColon = nullptr;
          size_t bestFailElemIdx = 0;
          bool bestFailReserve = false;
          size_t bestFailPrefixCount = 0;
          if (canTryCaseExclude) {
            // Both Pass 1 (Speculative) and Pass 2 (No) failed (or Pass 2 had a
            // provisional parameter/cover-only issue). Walk candidate `:`
            // positions right-to-left: Tier 1 excludes arrow return-type `:`
            // only (preserving base ASTs for ambiguous expressions), Tier 2
            // reserves arrow `:` for this `case`, and Tier 3 reserves inner
            // conditional separator `:` positions. For colons inside later
            // comma elements, probe only the suffix starting at that comma and
            // replay only the single winning suffix from `caseSavePoint`.
            llvh::SaveAndRestore<SpeculativeColonTracker *> isolateTracker(
                speculativeColonTracker_, nullptr);
            auto tryCaseCandidates = [&](llvh::ArrayRef<const char *> cands,
                                         llvh::ArrayRef<size_t> elemIdxs,
                                         bool reserveOuter) -> bool {
              for (size_t i = cands.size(); i-- > 0;) {
                size_t elemIdx = elemIdxs[i];
                testExpr = nullptr;
                stmtList.clear();
                uint64_t savedExclParamErrs = arrowParamErrorCount_;
                uint64_t savedExclRecHits = recursionLimitHitCount_;
                uint64_t savedExclResErrs = reservedColonErrorCount_;
                bool exclHitRec = false;
                size_t exclRecPrefixCount = 0;
                CollectMessagesRAII::CollectedMessages exclRecMsgs;
                {
                  CollectMessagesRAII excludeCollect{
                      &sm_, /* discardMessages */ true};
                  if (elemIdx > 0 && elemIdx <= commaPoints.size()) {
                    if (lexer_.getStoreComments() || lexer_.getStoreTokens())
                      caseSavePoint->restore();
                    commaPoints[elemIdx - 1].savePoint.restore();
                    bool tailOk = true;
                    bool tailCoverOnly = false;
                    {
                      llvh::SaveAndRestore<const char *> saveNoColon(
                          noTypedArrowAtColon_, cands[i]);
                      llvh::SaveAndRestore<bool> saveReserve(
                          reserveOuterColon_, reserveOuter);
                      llvh::SaveAndRestore<unsigned> saveExcludeDepth(
                          colonExcludeDepth_, colonExcludeDepth_ + 1);
                      advance(); // consume ','
                      for (;;) {
                        auto optElem = parseAssignmentExpression(
                            ParamIn,
                            /* eagerly */ false,
                            AllowTypedArrowFunction::Speculative,
                            CoverTypedParameters::No);
                        if (!optElem) {
                          tailOk = false;
                          break;
                        }
                        if (isCoverOnlyExpression(*optElem))
                          tailCoverOnly = true;
                        if (!check(TokenKind::comma))
                          break;
                        advance();
                      }
                    }
                    if (tailOk) {
                      llvh::SmallVector<SpeculativeProbeKey, 8> exclCommas;
                      const char *failPtr = nullptr;
                      {
                        llvh::SaveAndRestore<
                            llvh::SmallVector<SpeculativeProbeKey, 8> *>
                            saveTailCommas(
                                activeCaseTailCommas_,
                                bestFailLoc ? &exclCommas : nullptr);
                        llvh::SaveAndRestore<const char *> saveSkipLimit(
                            caseTailSkipLimit_, bestFailLoc);
                        llvh::SaveAndRestore<const char *> saveShortLoc(
                            caseTailShortCircuitLoc_, nullptr);
                        tailOk = parseColonAndBody();
                        if (!tailOk) {
                          failPtr = caseTailShortCircuitLoc_
                              ? caseTailShortCircuitLoc_
                              : tok_->getStartLoc().getPointer();
                        }
                      }
                      if (!tailOk &&
                          recursionLimitHitCount_ == savedExclRecHits) {
                        for (const auto &commaKey : exclCommas)
                          failedCaseTailCommas_.try_emplace(commaKey, failPtr);
                      }
                    }
                    if (tailOk && !tailCoverOnly &&
                        (pass2Failed || !excludeCollect.hasErrors() ||
                         arrowParamErrorCount_ == savedExclParamErrs)) {
                      winningSuffixColon = cands[i];
                      winningSuffixElemIdx = elemIdx;
                      winningSuffixReserve = reserveOuter;
                      excludeSucceeded = true;
                      return true;
                    }
                    if (recursionLimitHitCount_ != savedExclRecHits) {
                      exclHitRec = true;
                      exclRecPrefixCount = commaPoints[elemIdx - 1].prefixCount;
                      exclRecMsgs = excludeCollect.takeMessages();
                    } else if (
                        excludeCollect.hasErrors() &&
                        reservedColonErrorCount_ == savedExclResErrs) {
                      const char *failLoc = tok_->getStartLoc().getPointer();
                      if (!bestFailLoc || failLoc > bestFailLoc) {
                        bestFailLoc = failLoc;
                        bestFailColon = cands[i];
                        bestFailElemIdx = elemIdx;
                        bestFailReserve = reserveOuter;
                        bestFailPrefixCount =
                            commaPoints[elemIdx - 1].prefixCount;
                        bestFailErrors = excludeCollect.takeMessages();
                      }
                    }
                  } else {
                    caseSavePoint->restore();
                    bool exclParsed = parseCaseExprList(
                        AllowTypedArrowFunction::Speculative,
                        cands[i],
                        0,
                        reserveOuter);
                    if (exclParsed && !isCoverOnlyExpression(testExpr) &&
                        (pass2Failed || !excludeCollect.hasErrors() ||
                         arrowParamErrorCount_ == savedExclParamErrs)) {
                      excludeCollect.setDiscardMessages(false);
                      if (caseTriedPass1 && speculativeDepth_ > 1 &&
                          recursionLimitHitCount_ == caseSavedRecHits) {
                        switchCaseExcludeColon_[casePass1Key] = {
                            cands[i], 0, false, reserveOuter};
                      }
                      excludeSucceeded = true;
                      return true;
                    }
                    if (recursionLimitHitCount_ != savedExclRecHits) {
                      exclHitRec = true;
                      exclRecMsgs = excludeCollect.takeMessages();
                    } else if (
                        excludeCollect.hasErrors() &&
                        reservedColonErrorCount_ == savedExclResErrs) {
                      const char *failLoc = tok_->getStartLoc().getPointer();
                      if (!bestFailLoc || failLoc > bestFailLoc) {
                        bestFailLoc = failLoc;
                        bestFailColon = cands[i];
                        bestFailElemIdx = 0;
                        bestFailReserve = reserveOuter;
                        bestFailPrefixCount = 0;
                        bestFailErrors = excludeCollect.takeMessages();
                      }
                    }
                  }
                }
                if (exclHitRec) {
                  for (size_t k = 0; k < exclRecPrefixCount; ++k)
                    CollectMessagesRAII::replayMessages(
                        sm_, std::move(elemMessages[k]));
                  CollectMessagesRAII::replayMessages(
                      sm_, std::move(exclRecMsgs));
                  return false;
                }
              }
              return true;
            };
            if (!tryCaseCandidates(
                    caseColonTracker.colons,
                    caseColonElemIdx,
                    /* reserveOuter */ false))
              return None;
            if (!excludeSucceeded &&
                !tryCaseCandidates(
                    caseColonTracker.colons,
                    caseColonElemIdx,
                    /* reserveOuter */ true))
              return None;
            if (!excludeSucceeded &&
                !tryCaseCandidates(
                    caseColonTracker.separatorColons,
                    caseSepColonElemIdx,
                    /* reserveOuter */ true))
              return None;
            if (winningSuffixColon != nullptr) {
              caseSavePoint->restore();
              testExpr = nullptr;
              stmtList.clear();
              if (!parseCaseExprList(
                      AllowTypedArrowFunction::Speculative,
                      winningSuffixColon,
                      winningSuffixElemIdx,
                      winningSuffixReserve))
                return None;
              if (caseTriedPass1 && speculativeDepth_ > 1 &&
                  recursionLimitHitCount_ == caseSavedRecHits) {
                switchCaseExcludeColon_[casePass1Key] = {
                    winningSuffixColon,
                    winningSuffixElemIdx,
                    false,
                    winningSuffixReserve};
              }
            }
          }
          if (!excludeSucceeded) {
            if (pass2Provisional) {
              if (caseTriedPass1 && speculativeDepth_ > 1 &&
                  recursionLimitHitCount_ == caseSavedRecHits) {
                failedSpeculativeProbes_.insert(casePass1Key);
              }
              caseSavePoint->restore();
              testExpr = nullptr;
              stmtList.clear();
              if (!parseCaseExprList(AllowTypedArrowFunction::No))
                return None;
            } else {
              const char *winLoc = pass2FailLoc;
              CollectMessagesRAII::CollectedMessages *winErrors = &pass2Errors;
              size_t winPrefixCount = 0;
              enum { WinPass2, WinPass1, WinExcl } winner = WinPass2;
              if (!casePass1Errors.messages.empty() && casePass1FailLoc &&
                  (!winLoc || casePass1FailLoc > winLoc)) {
                winLoc = casePass1FailLoc;
                winErrors = &casePass1Errors;
                winner = WinPass1;
              }
              if (!bestFailErrors.messages.empty() && bestFailLoc &&
                  (!winLoc || bestFailLoc > winLoc)) {
                winErrors = &bestFailErrors;
                winPrefixCount = bestFailPrefixCount;
                winner = WinExcl;
              }
              if (caseTriedPass1 && speculativeDepth_ > 1 &&
                  recursionLimitHitCount_ == caseSavedRecHits) {
                if (winner == WinPass2) {
                  failedSpeculativeProbes_.insert(casePass1Key);
                } else if (winner == WinPass1) {
                  failedSpeculativeProbes_.insert(caseFailFastKey);
                } else if (bestFailColon != nullptr) {
                  switchCaseExcludeColon_[casePass1Key] = {
                      bestFailColon, bestFailElemIdx, true, bestFailReserve};
                }
              }
              for (size_t k = 0; k < winPrefixCount; ++k)
                CollectMessagesRAII::replayMessages(
                    sm_, std::move(elemMessages[k]));
              CollectMessagesRAII::replayMessages(sm_, std::move(*winErrors));
              return None;
            }
          }
        }
      }
    } else if (!caseBodyParsed)
#endif
    {
      if (!parseColonAndBody())
        return None;
    }

    if (!ignoreClause) {
      auto clauseEndLoc =
          stmtList.empty() ? colonLoc : stmtList.back().getEndLoc();
      clauseList.push_back(*setLocation(
          clauseStartLoc,
          clauseEndLoc,
          new (context_)
              ESTree::SwitchCaseNode(testExpr, std::move(stmtList))));
    }
  }

  SMLoc endLoc = tok_->getEndLoc();
  if (!eat(
          TokenKind::r_brace,
          JSLexer::AllowRegExp,
          "at end of 'switch' statement",
          "location of '{'",
          lbraceLoc))
    return None;

  return setLocation(
      startLoc,
      endLoc,
      new (context_) ESTree::SwitchStatementNode(
          optDiscriminant.getValue(), std::move(clauseList)));
}

Optional<ESTree::ThrowStatementNode *> JSParserImpl::parseThrowStatement(
    Param param) {
  assert(check(TokenKind::rw_throw));
  SMLoc startLoc = advance().Start;

  if (lexer_.isNewLineBeforeCurrentToken()) {
    error(tok_->getStartLoc(), "'throw' argument must be on the same line");
    sm_.note(startLoc, "location of the 'throw'");
    return None;
  }

  auto optExpr = parseExpression();
  if (!optExpr)
    return None;

  if (!eatSemi())
    return None;

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ThrowStatementNode(optExpr.getValue()));
}

Optional<ESTree::TryStatementNode *> JSParserImpl::parseTryStatement(
    Param param) {
  assert(check(TokenKind::rw_try));
  SMLoc startLoc = advance().Start;

  if (!need(TokenKind::l_brace, "after 'try'", "location of 'try'", startLoc))
    return None;
  auto optTryBody = parseBlock(param.get(ParamReturn));
  if (!optTryBody)
    return None;

  ESTree::CatchClauseNode *catchHandler = nullptr;
  ESTree::BlockStatementNode *finallyHandler = nullptr;

  // Parse the optional 'catch' handler.
  SMLoc handlerStartLoc = tok_->getStartLoc();
  if (checkAndEat(TokenKind::rw_catch)) {
    ESTree::Node *catchParam = nullptr;
    if (checkAndEat(TokenKind::l_paren)) {
      // CatchClause param is optional.
      if (check(TokenKind::l_square, TokenKind::l_brace)) {
        auto optPattern = parseBindingPattern(Param{});
        if (!optPattern)
          return None;
        catchParam = *optPattern;
      } else {
        auto optIdent = parseBindingIdentifier(Param{});
        if (!optIdent) {
          errorExpected(
              TokenKind::identifier,
              "inside catch list",
              "location of 'catch'",
              handlerStartLoc);
          return None;
        }
        catchParam = *optIdent;
      }

      if (!eat(
              TokenKind::r_paren,
              JSLexer::AllowRegExp,
              "after 'catch (...'",
              "location of 'catch'",
              handlerStartLoc))
        return None;
    }

    if (!need(
            TokenKind::l_brace,
            "after 'catch(...)'",
            "location of 'catch'",
            handlerStartLoc))
      return None;
    auto optCatchBody = parseBlock(param.get(ParamReturn));
    if (!optCatchBody)
      return None;

    catchHandler = setLocation(
        handlerStartLoc,
        optCatchBody.getValue(),
        new (context_)
            ESTree::CatchClauseNode(catchParam, optCatchBody.getValue()));
  }

  // Parse the optional 'finally' handler.
  SMLoc finallyLoc = tok_->getStartLoc();
  if (checkAndEat(TokenKind::rw_finally)) {
    if (!need(
            TokenKind::l_brace,
            "after 'finally'",
            "location of 'finally'",
            finallyLoc))
      return None;
    auto optFinallyBody = parseBlock(param.get(ParamReturn));
    if (!optFinallyBody)
      return None;

    finallyHandler = optFinallyBody.getValue();
  }

  // At least one handler must be present.
  if (!catchHandler && !finallyHandler) {
    errorExpected(
        TokenKind::rw_catch,
        TokenKind::rw_finally,
        "after 'try' block",
        "location of 'try'",
        startLoc);
    return None;
  }

  // Use the last handler's location as the end location.
  SMLoc endLoc =
      finallyHandler ? finallyHandler->getEndLoc() : catchHandler->getEndLoc();
  return setLocation(
      startLoc,
      endLoc,
      new (context_) ESTree::TryStatementNode(
          optTryBody.getValue(), catchHandler, finallyHandler));
}

Optional<ESTree::DebuggerStatementNode *>
JSParserImpl::parseDebuggerStatement() {
  assert(check(TokenKind::rw_debugger));
  SMRange startLoc = advance();

  if (!eatSemi())
    return None;

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::DebuggerStatementNode());
}

Optional<ESTree::Node *> JSParserImpl::parsePrimaryExpression() {
  CHECK_RECURSION;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  // Reset Flow cast-paren context before parsing any primary atom (JSX,
  // function/class expressions, import(), decorators, literals, nested parens).
  // `case TokenKind::l_paren:` sets it directly around its own expression.
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
#endif

  switch (tok_->getKind()) {
    case TokenKind::rw_this: {
      auto *res =
          setLocation(tok_, tok_, new (context_) ESTree::ThisExpressionNode());
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::identifier: {
      checkIdentifierReference(tok_->getSourceRange(), tok_->getIdentifier());
      if (checkUnescaped(asyncIdent_) && checkAsyncFunction()) {
        auto func = parseFunctionExpression();
        if (!func)
          return None;
        return func.getValue();
      }
#if HERMES_PARSE_FLOW
      if (context_.getParseFlow() && context_.getParseFlowMatch() &&
          checkMaybeFlowMatch()) {
        return parseMatchCallOrMatchExpressionFlow();
      }
#endif
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_)
              ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
      if (LLVM_UNLIKELY(res->_name == argumentsIdent_))
        lastArgumentsLoc_ = res->getStartLoc();
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::rw_null: {
      auto *res =
          setLocation(tok_, tok_, new (context_) ESTree::NullLiteralNode());
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::rw_true:
    case TokenKind::rw_false: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::BooleanLiteralNode(
              tok_->getKind() == TokenKind::rw_true));
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::numeric_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::NumericLiteralNode(tok_->getNumericLiteral()));
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::bigint_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::BigIntLiteralNode(tok_->getBigIntLiteral()));
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::string_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::regexp_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::RegExpLiteralNode(
              tok_->getRegExpLiteral()->getBody(),
              tok_->getRegExpLiteral()->getFlags()));
      advance(JSLexer::AllowDiv);
      return res;
    }

    case TokenKind::l_square: {
      auto res = parseArrayLiteral();
      if (!res)
        return None;
      return res.getValue();
    }

    case TokenKind::l_brace: {
      auto res = parseObjectLiteral();
      if (!res)
        return None;
      return res.getValue();
    }

    case TokenKind::l_paren: {
      SMLoc startLoc = advance().Start;

      // Cover "()".
      if (check(TokenKind::r_paren)) {
        SMLoc endLoc = advance().End;
        return setLocation(
            startLoc, endLoc, new (context_) ESTree::CoverEmptyArgsNode());
      }

      ESTree::Node *expr;
      if (check(TokenKind::dotdotdot)) {
        auto optRest = parseBindingRestElement(ParamIn);
        if (!optRest)
          return None;

        expr = setLocation(
            *optRest,
            *optRest,
            new (context_) ESTree::CoverRestElementNode(*optRest));
      } else {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
        llvh::SaveAndRestore<bool> saveFlowCast(
            inFlowCastParen_, context_.getParseFlow());
#endif
        auto optExpr = parseExpression(ParamIn, CoverTypedParameters::Yes);
        if (!optExpr)
          return None;
        expr = *optExpr;
      }

#if HERMES_PARSE_FLOW
      if (context_.getParseFlow()) {
        // In both these cases, we set the location to encompass the `()`.
        // (x: T)
        // ^^^^^^
        // by using `startLoc` and `tok_` as the start/end.
        // If `tok_` is not `)`, then we'll error on the `eat` call immediately
        // after these checks.
        if (auto *cover = dyn_cast<ESTree::CoverTypedIdentifierNode>(expr)) {
          if (cover->_right && !cover->_optional) {
            expr = setLocation(
                startLoc,
                tok_,
                new (context_) ESTree::TypeCastExpressionNode(
                    cover->_left, cover->_right));
          }
        } else if (check(TokenKind::colon)) {
          SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
          auto optType = parseTypeAnnotationFlow(annotStart);
          if (!optType)
            return None;
          ESTree::Node *type = *optType;
          expr = setLocation(
              startLoc,
              tok_,
              new (context_) ESTree::TypeCastExpressionNode(expr, type));
        }
      }
#endif

      if (!eat(
              TokenKind::r_paren,
              JSLexer::AllowDiv,
              "at end of parenthesized expression",
              "started here",
              startLoc))
        return None;
      // Record the number of parens surrounding an expression.
      expr->incParens();
      return expr;
    }

    case TokenKind::rw_function: {
      auto fExpr = parseFunctionExpression();
      if (!fExpr)
        return None;
      return fExpr.getValue();
    }

    case TokenKind::at:
    case TokenKind::rw_class: {
      auto optClass = parseClassExpression();
      if (!optClass)
        return None;
      return optClass.getValue();
    }

    case TokenKind::no_substitution_template:
    case TokenKind::template_head: {
      auto optTemplate = parseTemplateLiteral(Param{});
      if (!optTemplate) {
        return None;
      }
      return optTemplate.getValue();
    }

#if HERMES_PARSE_JSX
    case TokenKind::less:
      if (context_.getParseJSX()) {
        auto optJSX = parseJSX();
        if (!optJSX)
          return None;
        return optJSX.getValue();
      }
      error(
          tok_->getStartLoc(),
          "invalid expression (possible JSX: pass -parse-jsx to parse)");
      return None;
#endif

    default:
      if (checkName()) {
        // A word that is not reserved here.
        checkIdentifierReference(
            tok_->getSourceRange(), tok_->getResWordIdentifier());
        auto *res = setLocation(
            tok_,
            tok_,
            new (context_) ESTree::IdentifierNode(
                tok_->getResWordIdentifier(), nullptr, false));
        advance(JSLexer::AllowDiv);
        return res;
      }
      error(tok_->getStartLoc(), "invalid expression");
      return None;
  }
}

Optional<ESTree::ArrayExpressionNode *> JSParserImpl::parseArrayLiteral() {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
#endif
  assert(check(TokenKind::l_square));
  SMLoc startLoc = advance().Start;

  ESTree::NodeList elemList;

  bool trailingComma = false;

  if (!check(TokenKind::r_square)) {
    for (;;) {
      // Elision.
      if (check(TokenKind::comma)) {
        elemList.push_back(
            *setLocation(tok_, tok_, new (context_) ESTree::EmptyNode()));
      } else if (check(TokenKind::dotdotdot)) {
        // Spread.
        auto optSpread = parseSpreadElement();
        if (!optSpread)
          return None;

        elemList.push_back(**optSpread);
      } else {
        auto expr = parseAssignmentExpression();
        if (!expr)
          return None;
        elemList.push_back(*expr.getValue());
      }

      if (!checkAndEat(TokenKind::comma))
        break;
      if (check(TokenKind::r_square)) {
        // Check for ",]".
        trailingComma = true;
        break;
      }
    }
  }

  SMLoc endLoc = tok_->getEndLoc();
  if (!eat(
          TokenKind::r_square,
          JSLexer::AllowDiv,
          "at end of array literal '[...'",
          "location of '['",
          startLoc))
    return None;

  return setLocation(
      startLoc,
      endLoc,
      new (context_)
          ESTree::ArrayExpressionNode(std::move(elemList), trailingComma));
}

bool JSParserImpl::parseObjectProperties(ESTree::NodeList &elemList) {
  if (!check(TokenKind::r_brace)) {
    for (;;) {
      if (check(TokenKind::dotdotdot)) {
        // Spread.
        auto optSpread = parseSpreadElement();
        if (!optSpread)
          return false;

        elemList.push_back(**optSpread);
      } else {
        auto prop = parsePropertyAssignment(false);
        if (!prop)
          return false;

        elemList.push_back(*prop.getValue());
      }

      if (!checkAndEat(TokenKind::comma))
        break;
      if (check(TokenKind::r_brace)) { // check for ",}"
        if (auto *spread =
                dyn_cast<ESTree::SpreadElementNode>(&elemList.back()))
          spread->hasTrailingComma = true;
        break;
      }
    }
  }
  return true;
}

Optional<ESTree::ObjectExpressionNode *> JSParserImpl::parseObjectLiteral() {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
#endif
  assert(check(TokenKind::l_brace));
  SMLoc startLoc = advance().Start;

  ESTree::NodeList elemList;
  if (!parseObjectProperties(elemList))
    return None;

  SMLoc endLoc = tok_->getEndLoc();
  if (!eat(
          TokenKind::r_brace,
          JSLexer::AllowDiv,
          "at end of object literal '{...'",
          "location of '{'",
          startLoc))
    return None;

  return setLocation(
      startLoc,
      endLoc,
      new (context_) ESTree::ObjectExpressionNode(std::move(elemList)));
}

Optional<ESTree::Node *> JSParserImpl::parseSpreadElement() {
  assert(check(TokenKind::dotdotdot) && "SpreadElement must start with '...'");
  auto spreadStartLoc = advance();

  auto optExpr = parseAssignmentExpression();
  if (!optExpr)
    return None;

  return setLocation(
      spreadStartLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::SpreadElementNode(*optExpr));
}

Optional<ESTree::Node *> JSParserImpl::parsePropertyAssignment(bool eagerly) {
  SMLoc startLoc = tok_->getStartLoc();
  ESTree::NodePtr key = nullptr;

  bool computed = false;
  bool generator = false;
  bool async = false;
  bool method = false;
  bool isResWord = false;

  if (checkUnescaped(getIdent_)) {
    UniqueString *ident = tok_->getResWordOrIdentifier();
    SMRange identRng = tok_->getSourceRange();
    advance();

    // This could either be a getter, or a property named 'get'.
    if (checkN(TokenKind::colon, TokenKind::l_paren, TokenKind::equal)) {
      // This is just a property.
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    } else if (context_.getParseTypes() && check(TokenKind::less)) {
      // This is a method definition.
      method = true;
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
#endif
    } else if (check(TokenKind::comma, TokenKind::r_brace)) {
      // If the next token is "," or "}", this is a shorthand property
      // definition.
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
      auto *value = setLocation(
          key,
          key,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
      return setLocation(
          startLoc,
          value,
          new (context_)
              ESTree::PropertyNode(key, value, initIdent_, false, false, true));
    } else {
      // A getter method.
      computed = check(TokenKind::l_square);
      auto optKey = parsePropertyName();
      if (!optKey)
        return None;

      SaveFunctionState saveFunctionState{this};
      SMLoc parenLoc = tok_->getStartLoc();
      if (!eat(
              TokenKind::l_paren,
              JSLexer::AllowRegExp,
              "in getter declaration",
              "start of getter declaration",
              startLoc))
        return None;
      if (!eat(
              TokenKind::r_paren,
              JSLexer::AllowRegExp,
              "in empty getter parameter list",
              "start of getter declaration",
              startLoc))
        return None;

      ESTree::Node *returnType = nullptr;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      if (context_.getParseTypes() && check(TokenKind::colon)) {
        SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
        auto optRet = parseReturnTypeAnnotation(annotStart);
        if (!optRet)
          return None;
        returnType = *optRet;
      }
#endif

      llvh::SaveAndRestore<bool> oldParamYield(paramYield_, false);
      llvh::SaveAndRestore<bool> oldParamAwait(paramAwait_, false);
      if (!need(
              TokenKind::l_brace,
              "in getter declaration",
              "start of getter declaration",
              startLoc))
        return None;
      auto block = parseFunctionBody(
          ParamReturn,
          eagerly,
          oldParamYield.get(),
          oldParamAwait.get(),
          JSLexer::AllowRegExp,
          true);
      if (!block)
        return None;

      auto *funcExpr = new (context_) ESTree::FunctionExpressionNode(
          nullptr,
          ESTree::NodeList{},
          block.getValue(),
          nullptr,
          returnType,
          /* predicate */ nullptr,
          false,
          false);
      funcExpr->isMethodDefinition = true;
      setLocation(parenLoc, block.getValue(), funcExpr);

      auto *node = new (context_) ESTree::PropertyNode(
          optKey.getValue(), funcExpr, getIdent_, computed, false, false);
      return setLocation(startLoc, block.getValue(), node);
    }
  } else if (checkUnescaped(setIdent_)) {
    UniqueString *ident = tok_->getResWordOrIdentifier();
    SMRange identRng = tok_->getSourceRange();
    advance();

    // This could either be a setter, or a property named 'set'.
    if (checkN(TokenKind::colon, TokenKind::l_paren, TokenKind::equal)) {
      // This is just a property.
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    } else if (context_.getParseTypes() && check(TokenKind::less)) {
      // This is a method definition.
      method = true;
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
#endif
    } else if (check(TokenKind::comma, TokenKind::r_brace)) {
      // If the next token is "," or "}", this is a shorthand property
      // definition.
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
      auto *value = setLocation(
          key,
          key,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
      return setLocation(
          startLoc,
          value,
          new (context_)
              ESTree::PropertyNode(key, value, initIdent_, false, false, true));
    } else {
      // A setter method.
      computed = check(TokenKind::l_square);
      auto optKey = parsePropertyName();
      if (!optKey)
        return None;

      SaveFunctionState saveFunctionState{this};
      llvh::SaveAndRestore<bool> oldParamYield(paramYield_, false);
      llvh::SaveAndRestore<bool> oldParamAwait(paramAwait_, false);
      // `arguments` in the parameter is that of the setter.
      llvh::SaveAndRestore<SMLoc> saveArgumentsLoc(lastArgumentsLoc_);

      ESTree::NodeList params;
      SMLoc parenLoc = tok_->getStartLoc();
      eat(TokenKind::l_paren,
          JSLexer::AllowRegExp,
          "in setter declaration",
          "start of setter declaration",
          startLoc);

      // PropertySetParameterList -> FormalParameter -> BindingElement
      auto optParam = parseBindingElement(Param{});
      if (!optParam)
        return None;
      params.push_back(**optParam);

#if HERMES_PARSE_TS
      // Only TypeScript allows a trailing comma here.
      if (check(TokenKind::comma) && context_.getParseTS())
        advance();
#endif

      if (!eat(
              TokenKind::r_paren,
              JSLexer::AllowRegExp,
              "at end of setter parameter list",
              "start of setter declaration",
              startLoc))
        return None;

      ESTree::Node *returnType = nullptr;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      if (context_.getParseTypes() && check(TokenKind::colon)) {
        SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
        auto optRet = parseReturnTypeAnnotation(annotStart);
        if (!optRet)
          return None;
        returnType = *optRet;
      }
#endif

      if (!need(
              TokenKind::l_brace,
              "in setter declaration",
              "start of setter declaration",
              startLoc))
        return None;
      auto block = parseFunctionBody(
          ParamReturn,
          eagerly,
          oldParamYield.get(),
          oldParamAwait.get(),
          JSLexer::AllowRegExp,
          true);
      if (!block)
        return None;

      auto *funcExpr = new (context_) ESTree::FunctionExpressionNode(
          nullptr,
          std::move(params),
          block.getValue(),
          nullptr,
          returnType,
          /* predicate */ nullptr,
          false,
          false);
      funcExpr->isMethodDefinition = true;
      setLocation(parenLoc, block.getValue(), funcExpr);

      auto *node = new (context_) ESTree::PropertyNode(
          optKey.getValue(), funcExpr, setIdent_, computed, false, false);
      return setLocation(startLoc, block.getValue(), node);
    }
  } else if (checkUnescaped(asyncIdent_)) {
    UniqueString *ident = tok_->getResWordOrIdentifier();
    SMRange identRng = tok_->getSourceRange();
    advance();

    // This could either be an async function, or a property named 'async'.
    if (checkN(TokenKind::colon, TokenKind::l_paren, TokenKind::equal)) {
      // This is just a property (or method) called 'async'.
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    } else if (context_.getParseTypes() && check(TokenKind::less)) {
      // This is a method definition.
      method = true;
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
#endif
    } else if (check(TokenKind::comma, TokenKind::r_brace)) {
      // If the next token is "," or "}", this is a shorthand property
      // definition.
      key = setLocation(
          identRng,
          identRng,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
      auto *value = setLocation(
          key,
          key,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));
      return setLocation(
          startLoc,
          value,
          new (context_)
              ESTree::PropertyNode(key, value, initIdent_, false, false, true));
    } else {
      if (lexer_.isNewLineBeforeCurrentToken()) {
        error(
            tok_->getSourceRange(),
            "newline not allowed after 'async' in a method definition");
      }
      // This is an async function, parse the key and set `async` to true.
      async = true;
      method = true;
      generator = checkAndEat(TokenKind::star);
      computed = check(TokenKind::l_square);
      auto optKey = parsePropertyName();
      if (!optKey)
        return None;

      key = optKey.getValue();
    }
  } else if (checkName()) {
    auto *ident = tok_->getResWordOrIdentifier();
    key = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::IdentifierNode(ident, nullptr, false));
    advance();
    // If the next token is "," or "}", this is a shorthand property definition.
    if (check(TokenKind::comma, TokenKind::r_brace)) {
      checkIdentifierReference(key->getSourceRange(), ident);
      if (LLVM_UNLIKELY(ident == argumentsIdent_))
        lastArgumentsLoc_ = startLoc;
      auto *value = setLocation(
          key,
          key,
          new (context_) ESTree::IdentifierNode(ident, nullptr, false));

      return setLocation(
          startLoc,
          value,
          new (context_)
              ESTree::PropertyNode(key, value, initIdent_, false, false, true));
    }
  } else {
    generator = checkAndEat(TokenKind::star);
    computed = check(TokenKind::l_square);
    isResWord = tok_->isResWord();
    auto optKey = parsePropertyName();
    if (!optKey)
      return None;

    key = optKey.getValue();
  }

  ESTree::Node *value;
  bool shorthand = false;

  if (isa<ESTree::IdentifierNode>(key) && check(TokenKind::equal) &&
      !computed && !generator && !async && !isResWord) {
    // Check for CoverInitializedName: IdentifierReference Initializer
    checkIdentifierReference(
        key->getSourceRange(), cast<ESTree::IdentifierNode>(key)->_name);
    auto startLoc = advance().Start;
    auto optInit = parseAssignmentExpression();
    if (!optInit)
      return None;

    shorthand = true;

    value = setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::CoverInitializerNode(*optInit));
  } else if (check(TokenKind::l_paren, TokenKind::less) || async || generator) {
    // Try this branch when we have '(' or '<' to indicate a method
    // or when we know this is async or a generator, because that must also
    // indicate a method, and we must avoid parsing ordinary properties from
    // ':'.

    // Parse the MethodDefinition manually here.
    // Do not use `parseClassElement` because we had to parsePropertyName
    // in this function ourselves and check for SingleNameBindings, which are
    // not parsed with `parsePropertyName`.
    // MethodDefinition:
    // PropertyName "(" UniqueFormalParameters ")" "{" FunctionBody "}"
    //               ^
    SaveFunctionState saveFunctionState{this};
    llvh::SaveAndRestore<bool> oldParamYield(paramYield_, generator);
    llvh::SaveAndRestore<bool> oldParamAwait(paramAwait_, async);

    method = true;

    ESTree::Node *typeParams = nullptr;
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow() && check(TokenKind::less)) {
      auto optTypeParams = parseTypeParamsFlow();
      if (!optTypeParams)
        return None;
      typeParams = *optTypeParams;
    }
#endif
#if HERMES_PARSE_TS
    if (context_.getParseTS() && check(TokenKind::less)) {
      auto optTypeParams = parseTSTypeParameters();
      if (!optTypeParams)
        return None;
      typeParams = *optTypeParams;
    }
#endif

    // (
    SMLoc parenLoc = tok_->getStartLoc();
    if (!need(
            TokenKind::l_paren,
            "in method definition",
            "start of method definition",
            startLoc))
      return None;

    ESTree::NodeList args{};
    if (!parseFormalParameters(Param{}, args, oldParamAwait.get()))
      return None;

    ESTree::Node *returnType = nullptr;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (context_.getParseTypes() && check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optRet = parseReturnTypeAnnotation(annotStart);
      if (!optRet)
        return None;
      returnType = *optRet;
    }
#endif

    if (!need(
            TokenKind::l_brace,
            "in method definition",
            "start of method definition",
            startLoc))
      return None;
    auto optBody = parseFunctionBody(
        ParamReturn,
        eagerly,
        oldParamYield.get(),
        oldParamAwait.get(),
        JSLexer::AllowRegExp,
        true);
    if (!optBody)
      return None;

    auto *funcExpr = new (context_) ESTree::FunctionExpressionNode(
        nullptr,
        std::move(args),
        optBody.getValue(),
        typeParams,
        returnType,
        /* predicate */ nullptr,
        generator,
        async);
    funcExpr->isMethodDefinition = true;
    setLocation(parenLoc, optBody.getValue(), funcExpr);

    value = funcExpr;
  } else {
    if (!eat(
            TokenKind::colon,
            JSLexer::AllowRegExp,
            "in property initialization",
            "start of property initialization",
            startLoc))
      return None;

    auto optValue = parseAssignmentExpression();
    if (!optValue)
      return None;
    value = *optValue;
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::PropertyNode(
          key, value, initIdent_, computed, method, shorthand));
}

Optional<ESTree::Node *> JSParserImpl::parsePropertyName(
    JSLexer::GrammarContext grammarContext) {
  switch (tok_->getKind()) {
    case TokenKind::string_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
      advance(grammarContext);
      return res;
    }

    case TokenKind::numeric_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::NumericLiteralNode(tok_->getNumericLiteral()));
      advance(grammarContext);
      return res;
    }

    case TokenKind::bigint_literal: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::BigIntLiteralNode(tok_->getBigIntLiteral()));
      advance(grammarContext);
      return res;
    }

    case TokenKind::identifier: {
      auto *res = setLocation(
          tok_,
          tok_,
          new (context_)
              ESTree::IdentifierNode(tok_->getIdentifier(), nullptr, false));
      advance(grammarContext);
      return res;
    }

    case TokenKind::l_square: {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
#endif
      SMLoc start = advance().Start;
      auto optExpr = parseAssignmentExpression(ParamIn);
      if (!optExpr) {
        return None;
      }
      if (!need(
              TokenKind::r_square,
              "at end of computed property key",
              "start of property key",
              start)) {
        return llvh::None;
      }
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      if (context_.getParseTypes() && isCoverOnlyExpression(*optExpr))
        error((*optExpr)->getSourceRange(), "invalid property name");
#endif
      advance(grammarContext);
      return *optExpr;
    }

    default:
      if (tok_->isResWord()) {
        auto *res = setLocation(
            tok_,
            tok_,
            new (context_) ESTree::IdentifierNode(
                tok_->getResWordIdentifier(), nullptr, false));
        advance(grammarContext);
        return res;
      } else {
        error(
            tok_->getSourceRange(),
            "invalid property name - must be a string, number or identifier");
        return None;
      }
  }
}

Optional<ESTree::Node *> JSParserImpl::parseTemplateLiteral(Param param) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
#endif
  assert(checkTemplateLiteral() && "invalid template literal start");

  SMLoc start = tok_->getStartLoc();

  ESTree::NodeList quasis;
  ESTree::NodeList expressions;
  if (!parseTemplateSpans(param, TemplateSpan::Expression, quasis, expressions))
    return None;

  return setLocation(
      start,
      advance(JSLexer::AllowDiv).End,
      new (context_) ESTree::TemplateLiteralNode(
          std::move(quasis), std::move(expressions)));
}

bool JSParserImpl::parseTemplateSpans(
    Param param,
    TemplateSpan span,
    ESTree::NodeList &quasis,
    ESTree::NodeList &substitutions) {
  /// Push the current TemplateElement onto quasis and advance the lexer.
  /// \param tail true if pushing the last element.
  /// \return false on failure.
  auto pushTemplateElement = [&quasis, &param, this](bool tail) -> bool {
    if (tok_->getTemplateLiteralContainsNotEscapes() &&
        !param.has(ParamTagged)) {
      error(
          tok_->getSourceRange(),
          "untagged template literal contains invalid escape sequence");
      return false;
    }
    auto *quasi = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::TemplateElementNode(
            tail, tok_->getTemplateValue(), tok_->getTemplateRawValue()));
    quasis.push_back(*quasi);
    return true;
  };

  // TemplateSpans
  while (
      !check(TokenKind::no_substitution_template, TokenKind::template_tail)) {
    // TemplateSpans
    // Alternate TemplateMiddle and Expression until TemplateTail.
    if (!check(TokenKind::template_head, TokenKind::template_middle)) {
      error(tok_->getSourceRange(), "expected template literal");
      return false;
    }

    // First, push the TemplateElement.
    if (!pushTemplateElement(false))
      return false;

    // Parse the next expression or type and add it to the substitutions.
    SMLoc subStart;
    Optional<ESTree::Node *> optSub;
#if HERMES_PARSE_TS
    if (span == TemplateSpan::TypeTS) {
      subStart = advance(JSLexer::GrammarContext::Type).Start;
      optSub = parseTypeAnnotationTS();
    } else
#endif
    {
      subStart = advance().Start;
      optSub = parseExpression(ParamIn);
    }
    if (!optSub)
      return false;
    substitutions.push_back(*optSub.getValue());

    if (!check(TokenKind::r_brace)) {
      errorExpected(
          TokenKind::r_brace,
          "at end of substition in template literal",
          "start of substitution",
          subStart);
      return false;
    }

    // The } at the end of the expression must be rescanned as a
    // TemplateMiddle or TemplateTail.
    lexer_.rescanRBraceInTemplateLiteral();
  }

  // TemplateTail or NoSubstitutionTemplate
  return pushTemplateElement(true);
}

Optional<ESTree::FunctionExpressionNode *>
JSParserImpl::parseFunctionExpression(bool forceEagerly) {
  auto optRes = parseFunctionHelper(Param{}, false, forceEagerly);
  if (!optRes)
    return None;
  return cast<ESTree::FunctionExpressionNode>(*optRes);
}

Optional<ESTree::Node *> JSParserImpl::parseOptionalExpressionExceptNew(
    IsConstructorCall isConstructorCall) {
  SMLoc startLoc = tok_->getStartLoc();

  ESTree::NodePtr expr;
  if (check(TokenKind::rw_super)) {
    // SuperProperty can be used the same way as PrimaryExpression, but
    // must not have a TemplateLiteral immediately after the `super` keyword.
    expr = setLocation(tok_, tok_, new (context_) ESTree::SuperNode());
    advance();
    if (isConstructorCall == IsConstructorCall::Yes) {
      if (check(TokenKind::l_paren)) {
        error(expr->getSourceRange(), "cannot use 'new' with 'super()'");
        return None;
      }
      if (!checkN(TokenKind::l_square, TokenKind::period)) {
        errorExpected(
            {TokenKind::l_square, TokenKind::period},
            "after 'super' keyword",
            "location of 'super'",
            startLoc);
        return None;
      }
    } else if (!checkN(
                   TokenKind::l_paren,
                   TokenKind::l_square,
                   TokenKind::period)) {
      errorExpected(
          {TokenKind::l_paren, TokenKind::l_square, TokenKind::period},
          "after 'super' keyword",
          "location of 'super'",
          startLoc);
      return None;
    }
  } else if (check(TokenKind::rw_import)) {
    SMRange importRange = advance();
    bool isMeta = checkAndEat(TokenKind::period);
    bool isDeferred = false;
#if HERMES_PARSE_TS
    if (isMeta && context_.getParseTS() && check(kw_.identDefer)) {
      // import . defer ( AssignmentExpression [, AssignmentExpression] )
      //          ^
      isDeferred = true;
      isMeta = false;
      advance();
    }
#endif
    if (isMeta) {
      // ImportMeta: import . meta
      //                      ^
      if (!check(metaIdent_)) {
        error(tok_->getSourceRange(), "'meta' expected in member expression");
        sm_.note(
            importRange.Start, "start of member expression", Subsystem::Parser);
        return None;
      }
      auto *meta = setLocation(
          importRange,
          importRange,
          new (context_) ESTree::IdentifierNode(importIdent_, nullptr, false));
      auto *prop = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::IdentifierNode(metaIdent_, nullptr, false));
      advance(JSLexer::AllowDiv);
      expr = setLocation(
          meta,
          getPrevTokenEndLoc(),
          new (context_) ESTree::MetaPropertyNode(meta, prop));
    } else if (isConstructorCall == IsConstructorCall::Yes) {
      if (isDeferred || check(TokenKind::l_paren)) {
        error(importRange, "cannot use 'new' with 'import()'");
      } else {
        errorExpected(
            TokenKind::period,
            "after 'import' keyword",
            "location of 'import'",
            startLoc);
      }
      return None;
    } else {
      // Guard against parseAssignmentExpression without parsePrimaryExpression.
      CHECK_RECURSION;

      // ImportCall must be a call with an AssignmentExpression as the
      // argument.
      if (!eat(
              TokenKind::l_paren,
              JSLexer::AllowRegExp,
              "in import call",
              "location of 'import'",
              startLoc))
        return None;

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
      llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
          resetTailCommas(activeCaseTailCommas_, nullptr);
#endif
      auto optSource = parseAssignmentExpression(ParamIn);
      if (!optSource)
        return None;
      ESTree::Node *source = *optSource;

      ESTree::Node *attributes = nullptr;
      if (checkAndEat(TokenKind::comma) && !check(TokenKind::r_paren)) {
        auto optAttributes = parseAssignmentExpression();
        if (!optAttributes)
          return None;
        attributes = *optAttributes;
        checkAndEat(TokenKind::comma);
      }

      SMLoc endLoc = tok_->getEndLoc();
      if (!eat(
              TokenKind::r_paren,
              JSLexer::AllowDiv,
              "in import call",
              "location of 'import'",
              startLoc))
        return None;

      expr = setLocation(
          startLoc,
          endLoc,
          new (context_) ESTree::ImportExpressionNode(source, attributes));
#if HERMES_PARSE_TS
      if (isDeferred) {
        expr = setLocation(
            startLoc,
            endLoc,
            new (context_) ESTree::TSDeferredImportNode(expr));
      }
#endif
    }
  } else {
    auto primExpr = parsePrimaryExpression();
    if (!primExpr)
      return None;
    expr = primExpr.getValue();
  }

  return parseOptionalExpressionExceptNew_tail(
      isConstructorCall, startLoc, expr);
}

Optional<ESTree::Node *> JSParserImpl::parseOptionalExpressionExceptNew_tail(
    IsConstructorCall isConstructorCall,
    SMLoc startLoc,
    ESTree::Node *expr) {
  SMLoc objectLoc = startLoc;
  bool seenOptionalChain = false;
  llvh::SaveAndRestore<unsigned> savedRecursionDepth{
      recursionDepth_, recursionDepth_};
  while (
      checkN(TokenKind::l_square, TokenKind::period, TokenKind::questiondot) ||
#if HERMES_PARSE_TS
      checkTSNonNull(expr) ||
#endif
      checkTemplateLiteral()) {
    ++recursionDepth_;
    if (LLVM_UNLIKELY(recursionDepthCheck())) {
      return None;
    }
    SMLoc nextObjectLoc = tok_->getStartLoc();
#if HERMES_PARSE_TS
    if (LLVM_UNLIKELY(check(TokenKind::exclaim))) {
      expr = parseTSNonNull(startLoc, expr);
      objectLoc = nextObjectLoc;
      continue;
    }
#endif
    if (checkN(
            TokenKind::l_square, TokenKind::period, TokenKind::questiondot)) {
      if (check(TokenKind::questiondot)) {
        seenOptionalChain = true;
        if (isConstructorCall == IsConstructorCall::Yes) {
          // Report the error here, but continue on because we can still parse
          // the rest of the file.
          error(
              tok_->getSourceRange(),
              "Constructor calls may not contain an optional chain");
        }
      }
      // MemberExpression [ Expression ]
      // MemberExpression . IdentifierName
      // MemberExpression OptionalChain
      auto msel =
          parseMemberSelect(startLoc, objectLoc, expr, seenOptionalChain);
      if (!msel)
        return None;
      objectLoc = nextObjectLoc;
      expr = msel.getValue();
    } else {
      assert(checkTemplateLiteral());
      if (isa<ESTree::SuperNode>(expr)) {
        error(
            expr->getSourceRange(),
            "invalid use of 'super' as a template literal tag");
        return None;
      }
      if (seenOptionalChain) {
        // This construction is allowed by the grammar but accounted for by
        // static semantics in order to prevent ASI from being used like this:
        // \code
        // a?.b
        // `abc`;
        // \endcode
        error(
            tok_->getSourceRange(),
            "invalid use of tagged template literal in optional chain");
        sm_.note(expr->getSourceRange(), "location of optional chain");
      }
      // MemberExpression TemplateLiteral
      auto optTemplate = parseTemplateLiteral(ParamTagged);
      if (!optTemplate)
        return None;
      expr = setLocation(
          startLoc,
          optTemplate.getValue(),
          nextObjectLoc,
          new (context_) ESTree::TaggedTemplateExpressionNode(
              expr, optTemplate.getValue()));
      objectLoc = nextObjectLoc;
    }
  }

  return expr;
}

bool JSParserImpl::parseArguments(ESTree::NodeList &argList, SMLoc &endLoc) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
  llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
      resetTailCommas(activeCaseTailCommas_, nullptr);
#endif
  assert(check(TokenKind::l_paren));
  SMLoc startLoc = advance().Start;
  if (!check(TokenKind::r_paren)) {
    for (;;) {
      SMLoc argStart = tok_->getStartLoc();
      bool isSpread = checkAndEat(TokenKind::dotdotdot);

      auto arg = parseAssignmentExpression();
      if (!arg)
        return false;

      if (isSpread) {
        argList.push_back(*setLocation(
            argStart,
            getPrevTokenEndLoc(),
            new (context_) ESTree::SpreadElementNode(arg.getValue())));
      } else {
        argList.push_back(*arg.getValue());
      }

      if (!checkAndEat(TokenKind::comma))
        break;

      // Check for ",)".
      if (check(TokenKind::r_paren)) {
        endLoc = tok_->getEndLoc();
        advance(JSLexer::AllowDiv);
        // Must be after the arguments now.
        // If we see `=>` and this was a spread element, that's an error
        // because this can only be an async arrow function's parameters,
        // and no commas are allowed after rest parameters.
        // We have to error here instead of during reparse because the fact that
        // there was a trailing comma isn't recorded anywhere.
        if (LLVM_UNLIKELY(isSpread) && check(TokenKind::equalgreater)) {
          error(
              argList.back().getEndLoc(),
              "Rest parameter must be last formal parameter");
        }
        return true;
      }
    }
  }
  endLoc = tok_->getEndLoc();
  if (!eat(
          TokenKind::r_paren,
          JSLexer::AllowDiv,
          "at end of function call",
          "location of '('",
          startLoc))
    return false;

  return true;
}

Optional<ESTree::Node *> JSParserImpl::parseMemberSelect(
    SMLoc startLoc,
    SMLoc objectLoc,
    ESTree::NodePtr expr,
    bool seenOptionalChain) {
  assert(
      checkN(TokenKind::l_square, TokenKind::period, TokenKind::questiondot));
  SMLoc puncLoc = tok_->getStartLoc();
  bool optional = checkAndEat(TokenKind::questiondot);
  if (checkAndEat(TokenKind::l_square)) {
    // Parsing another Expression directly without going through
    // PrimaryExpression. This can overflow, so check.
    CHECK_RECURSION;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
    llvh::SaveAndRestore<llvh::SmallVector<SpeculativeProbeKey, 8> *>
        resetTailCommas(activeCaseTailCommas_, nullptr);
#endif
    auto propExpr = parseExpression();
    if (!propExpr)
      return None;
    SMLoc endLoc = tok_->getEndLoc();
    if (!eat(
            TokenKind::r_square,
            JSLexer::AllowDiv,
            "at end of member expression '[...'",
            "location iof '['",
            puncLoc))
      return None;

    if (optional || seenOptionalChain) {
      return setLocation(
          startLoc,
          endLoc,
          puncLoc,
          new (context_) ESTree::OptionalMemberExpressionNode(
              expr, propExpr.getValue(), true, optional));
    }
    return setLocation(
        startLoc,
        endLoc,
        puncLoc,
        new (context_)
            ESTree::MemberExpressionNode(expr, propExpr.getValue(), true));
  } else if (
      (!optional && checkAndEat(TokenKind::period)) ||
      (optional &&
       !(check(TokenKind::l_paren) || checkOptionalCallTypeArguments()))) {
#if HERMES_PARSE_TS
    if (!checkTSPropertyAccess(expr, {puncLoc, getPrevTokenEndLoc()}))
      return None;
#endif
    if (!check(TokenKind::identifier, TokenKind::private_identifier) &&
        !tok_->isResWord()) {
      // Just use the pattern here, even though we know it will fail.
      if (!need(
              TokenKind::identifier,
              "after '.' or '?.' in member expression",
              "start of member expression",
              objectLoc))
        return None;
    }

    ESTree::Node *id = nullptr;
    if (check(TokenKind::private_identifier)) {
      auto optId = parsePrivateName();
      if (!optId)
        return None;
      id = *optId;
    } else {
      id = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::IdentifierNode(
              tok_->getResWordOrIdentifier(), nullptr, false));
      advance(JSLexer::AllowDiv);
    }

    if (optional || seenOptionalChain) {
      return setLocation(
          startLoc,
          id,
          puncLoc,
          new (context_)
              ESTree::OptionalMemberExpressionNode(expr, id, false, optional));
    }
    return setLocation(
        startLoc,
        id,
        puncLoc,
        new (context_) ESTree::MemberExpressionNode(expr, id, false));
  } else {
    assert(
        optional &&
        (check(TokenKind::l_paren) || checkOptionalCallTypeArguments()) &&
        "must be ?.() at this point");
    // ?. Arguments :
    // ?. ( ArgumentList )
    //      ^
    ESTree::NodePtr typeArgs = nullptr;
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow() && check(TokenKind::less)) {
      auto optTypeArgs = parseTypeArgsFlow();
      if (!optTypeArgs) {
        return None;
      }

      typeArgs = *optTypeArgs;

      if (!need(
              TokenKind::l_paren,
              "after type arguments in optional call",
              "start of optional call",
              objectLoc))
        return None;
    }
#endif
#if HERMES_PARSE_TS
    if (checkTSTypeArgumentsStart()) {
      if (check(TokenKind::lessless))
        lexer_.splitLessLess();
      auto optTypeArgs = parseTSTypeArguments();
      if (!optTypeArgs) {
        return None;
      }

      typeArgs = *optTypeArgs;

      if (!need(
              TokenKind::l_paren,
              "after type arguments in optional call",
              "start of optional call",
              objectLoc))
        return None;
    }
#endif

    SMLoc debugLoc = tok_->getStartLoc();
    ESTree::NodeList argList;
    SMLoc endLoc;
    if (!parseArguments(argList, endLoc))
      return None;

    return setLocation(
        startLoc,
        endLoc,
        debugLoc,
        new (context_) ESTree::OptionalCallExpressionNode(
            expr, typeArgs, std::move(argList), true));
  }

  llvm_unreachable("Invalid token in parseMemberSelect");
}

Optional<ESTree::Node *> JSParserImpl::parseCallExpression(
    SMLoc startLoc,
    ESTree::NodePtr expr,
    ESTree::NodePtr typeArgs,
    bool seenOptionalChain,
    bool optional) {
  SMLoc objectLoc = startLoc;

  for (;;) {
#if HERMES_PARSE_TS
    if (checkTSTypeArgumentsStart()) {
      assert(!typeArgs && "'<' can't follow type arguments");
      typeArgs = tryParseTSTypeArgumentsInExpression();
      if (typeArgs && !check(TokenKind::l_paren)) {
        expr = createTSInstantiationExpression(startLoc, expr, typeArgs);
        typeArgs = nullptr;
      }
    }
    if (checkTSNonNull(expr)) {
      expr = parseTSNonNull(startLoc, expr);
      continue;
    }
#endif
#if HERMES_PARSE_FLOW
    if (context_.getParseFlowAmbiguous() && !typeArgs &&
        check(TokenKind::less)) {
      JSLexer::SavePoint savePoint{&lexer_};
      uint64_t savedRecHits = recursionLimitHitCount_;
      // Each call in a chain may have type arguments.
      // As such, we must attempt to parse them upon encountering '<',
      // but roll back if it just ended up being a comparison operator.
      CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
      auto optTypeArgs = parseTypeArguments();
      if (optTypeArgs && !collect.hasErrors() && check(TokenKind::l_paren)) {
        // Call expression with type arguments.
        collect.setDiscardMessages(false);
        typeArgs = *optTypeArgs;
      } else {
        // Failed to parse a call expression with type arguments,
        // simply roll back and start again.
        savePoint.restore();
        recursionLimitHitCount_ = savedRecHits;
      }
    }
#endif
    if (check(TokenKind::l_paren)) {
      auto debugLoc = tok_->getStartLoc();
      ESTree::NodeList argList;
      SMLoc endLoc;

      // parseArguments can result in another call to parseCallExpression
      // without parsing another primary or declaration.
      CHECK_RECURSION;
      if (!parseArguments(argList, endLoc))
        return None;

      if (seenOptionalChain) {
        expr = setLocation(
            startLoc,
            endLoc,
            debugLoc,
            new (context_) ESTree::OptionalCallExpressionNode(
                expr, typeArgs, std::move(argList), optional));
      } else {
        expr = setLocation(
            startLoc,
            endLoc,
            debugLoc,
            new (context_)
                ESTree::CallExpressionNode(expr, typeArgs, std::move(argList)));
      }

      // typeArgs have been used, discard them so the next item in the call
      // chain can populate them if necessary.
      typeArgs = nullptr;
    } else if (checkN(
                   TokenKind::l_square,
                   TokenKind::period,
                   TokenKind::questiondot)) {
      if (check(TokenKind::questiondot)) {
        seenOptionalChain = true;
      }

      SMLoc nextObjectLoc = tok_->getStartLoc();
      auto msel =
          parseMemberSelect(startLoc, objectLoc, expr, seenOptionalChain);
      if (!msel)
        return None;
      objectLoc = nextObjectLoc;
      expr = msel.getValue();
    } else if (check(
                   TokenKind::no_substitution_template,
                   TokenKind::template_head)) {
      if (seenOptionalChain) {
        error(
            tok_->getSourceRange(),
            "invalid use of tagged template literal in optional chain");
        sm_.note(expr->getSourceRange(), "location of optional chain");
      }
      auto debugLoc = tok_->getStartLoc();
      auto optTemplate = parseTemplateLiteral(ParamTagged);
      if (!optTemplate)
        return None;
      expr = setLocation(
          startLoc,
          optTemplate.getValue(),
          debugLoc,
          new (context_) ESTree::TaggedTemplateExpressionNode(
              expr, optTemplate.getValue()));
    } else {
      break;
    }
  }

  return expr;
}

//  Parsing NewExpression, MemberExpression and CallExpression is tricky.
//
//  The key realizations are that NewExpression can be one or more
//  constructor calls without arguments (the s-expressions below represent
//  productions that have been recursively matched, not AST nodes):
//
//       new foo ->
//           (NewExpression (MemberExpression))
//       new new foo ->
//           (NewExpression (NewExpression (MemberExpression)))
//
//  MemberExpression can be one or more constructor calls with arguments:
//
//       new foo() ->
//           (MemberExpression (MemberExpression))
//       new new foo()()
//           (MemberExpression (MemberExpression (MemberExpression))
//
//  Call expression are formed from arguments that don't match up with a `new`:
//
//       foo() ->
//           (CallExpression (MemberExpression))
//       new foo()()
//           (CallExpression (MemberExpression (MemberExpression)))

Optional<ESTree::Node *> JSParserImpl::parseNewExpressionOrOptionalExpression(
    IsConstructorCall isConstructorCall) {
  if (!check(TokenKind::rw_new))
    return parseOptionalExpressionExceptNew(isConstructorCall);

  SMRange newRange = advance();

  if (checkAndEat(TokenKind::period)) {
    // NewTarget: new . target
    //                  ^
    if (!check(targetIdent_)) {
      error(tok_->getSourceRange(), "'target' expected in member expression");
      sm_.note(newRange.Start, "start of member expression");
      return None;
    }
    auto *meta = setLocation(
        newRange,
        newRange,
        new (context_) ESTree::IdentifierNode(newIdent_, nullptr, false));
    auto *prop = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::IdentifierNode(targetIdent_, nullptr, false));
    advance(JSLexer::GrammarContext::AllowDiv);
    auto *expr = setLocation(
        meta, prop, new (context_) ESTree::MetaPropertyNode(meta, prop));
    return parseOptionalExpressionExceptNew_tail(
        isConstructorCall, newRange.Start, expr);
  }

  CHECK_RECURSION;
#if HERMES_PARSE_TS
  SMLoc exprStartLoc = tok_->getStartLoc();
#endif
  auto optExpr = parseNewExpressionOrOptionalExpression(IsConstructorCall::Yes);
  if (!optExpr)
    return None;
  ESTree::NodePtr expr = optExpr.getValue();

  ESTree::Node *typeArgs = nullptr;
#if HERMES_PARSE_TS
  while (checkTSTypeArgumentsStart()) {
    typeArgs = tryParseTSTypeArgumentsInExpression();
    // Both continue the callee. `[` can only follow on a new line.
    // new a<T>`b`
    // new a<T>
    // [b]
    if (!typeArgs || !(checkTemplateLiteral() || check(TokenKind::l_square)))
      break;
    optExpr = parseOptionalExpressionExceptNew_tail(
        IsConstructorCall::Yes,
        exprStartLoc,
        createTSInstantiationExpression(exprStartLoc, expr, typeArgs));
    if (!optExpr)
      return None;
    expr = *optExpr;
    typeArgs = nullptr;
  }
#endif
#if HERMES_PARSE_FLOW
  if (context_.getParseFlowAmbiguous() && check(TokenKind::less)) {
    JSLexer::SavePoint savePoint{&lexer_};
    uint64_t savedRecHits = recursionLimitHitCount_;
    // Attempt to parse type args upon encountering '<',
    // but roll back if it just ended up being a comparison operator.
    CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
    auto optTypeArgs = parseTypeArguments();
    if (optTypeArgs && !collect.hasErrors()) {
      // New expression with type arguments.
      collect.setDiscardMessages(false);
      typeArgs = *optTypeArgs;
    } else {
      // Failed to parse a call expression with type arguments,
      // simply roll back and start again.
      savePoint.restore();
      recursionLimitHitCount_ = savedRecHits;
    }
  }
#endif

  // Do we have arguments to a child MemberExpression? If yes, then it really
  // was a 'new MemberExpression(args)', otherwise it is a NewExpression
  if (!check(TokenKind::l_paren)) {
    if (check(TokenKind::questiondot)) {
      // Only possible after type arguments.
      error(
          tok_->getSourceRange(),
          "Constructor calls may not contain an optional chain");
      return None;
    }
    return setLocation(
        newRange,
        getPrevTokenEndLoc(),
        new (context_)
            ESTree::NewExpressionNode(expr, typeArgs, ESTree::NodeList{}));
  }

  auto debugLoc = tok_->getStartLoc();
  ESTree::NodeList argList;
  SMLoc endLoc;
  if (!parseArguments(argList, endLoc))
    return None;

  expr = setLocation(
      newRange,
      endLoc,
      debugLoc,
      new (context_)
          ESTree::NewExpressionNode(expr, typeArgs, std::move(argList)));

  return parseOptionalExpressionExceptNew_tail(
      isConstructorCall, newRange.Start, expr);
}

Optional<ESTree::Node *> JSParserImpl::parseLeftHandSideExpression(
    IsClassHeritageArgument isClassHeritageArgument) {
  SMLoc startLoc = tok_->getStartLoc();

  auto optExpr = parseNewExpressionOrOptionalExpression(IsConstructorCall::No);
  if (!optExpr)
    return None;

  return parseLeftHandSideExpressionTail(
      startLoc, optExpr.getValue(), isClassHeritageArgument);
}

Optional<ESTree::Node *> JSParserImpl::parseLeftHandSideExpressionTail(
    SMLoc startLoc,
    ESTree::Node *expr,
    IsClassHeritageArgument isClassHeritageArgument) {
  // Most expressions end here. The '{' is for Flow records.
  if (!checkN(
          TokenKind::l_paren,
          TokenKind::less,
          TokenKind::lessless,
          TokenKind::l_brace,
          TokenKind::questiondot) &&
      !checkTemplateLiteral())
    return expr;

  bool optional = checkAndEat(TokenKind::questiondot);
  ESTree::Node *chain = expr;
#if HERMES_PARSE_TS
  // A '!' doesn't end the optional chain.
  while (chain->getParens() == 0 &&
         llvh::isa<ESTree::TSNonNullExpressionNode>(chain))
    chain = llvh::cast<ESTree::TSNonNullExpressionNode>(chain)->_expression;
#endif
  bool seenOptionalChain = optional ||
      (chain->getParens() == 0 &&
       (llvh::isa<ESTree::OptionalMemberExpressionNode>(chain) ||
        llvh::isa<ESTree::OptionalCallExpressionNode>(chain)));

  ESTree::Node *typeArgs = nullptr;
#if HERMES_PARSE_TS
  if (checkTSTypeArgumentsStart()) {
    typeArgs = tryParseTSTypeArgumentsInExpression();
    if (typeArgs && !check(TokenKind::l_paren)) {
      return parseCallExpression(
          startLoc,
          createTSInstantiationExpression(startLoc, expr, typeArgs),
          nullptr,
          seenOptionalChain,
          false);
    }
  }
#endif
#if HERMES_PARSE_FLOW
  // If the less than sign is immediately following a question dot then it
  // cannot be a binary expression and is unambiguously Flow type syntax.
  if ((optional ? context_.getParseFlow() : context_.getParseFlowAmbiguous()) &&
      check(TokenKind::less)) {
    JSLexer::SavePoint savePoint{&lexer_};
    uint64_t savedRecHits = recursionLimitHitCount_;
    CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
    auto optTypeArgs = parseTypeArguments();
    if (optTypeArgs && (optional || !collect.hasErrors()) &&
        (check(TokenKind::l_paren) ||
         (context_.getParseFlow() && context_.getParseFlowRecords() &&
          isClassHeritageArgument != IsClassHeritageArgument::Yes &&
          checkRecordExpressionFlow(expr)))) {
      // Call expression or Flow record expression with type arguments.
      collect.setDiscardMessages(false);
      typeArgs = *optTypeArgs;
    } else {
      // Failed to parse a call expression with type arguments,
      // simply roll back and start again.
      savePoint.restore();
      recursionLimitHitCount_ = savedRecHits;
    }
  }
#endif

  // Is this a CallExpression?
  if (checkN(
          TokenKind::l_paren,
          TokenKind::no_substitution_template,
          TokenKind::template_head)) {
    auto optCallExpr = parseCallExpression(
        startLoc, expr, typeArgs, seenOptionalChain, optional);
    if (!optCallExpr)
      return None;
    expr = optCallExpr.getValue();
  }
#if HERMES_PARSE_FLOW
  // Is this a RecordExpression?
  else if (
      context_.getParseFlow() && context_.getParseFlowRecords() &&
      isClassHeritageArgument != IsClassHeritageArgument::Yes &&
      checkRecordExpressionFlow(expr)) {
    auto optRecord = parseRecordExpressionFlow(startLoc, expr, typeArgs);
    if (!optRecord)
      return None;
    expr = optRecord.getValue();
  }
#endif

  return expr;
}

Optional<ESTree::Node *> JSParserImpl::parsePostfixExpression() {
  SMLoc startLoc = tok_->getStartLoc();
  auto optLHandExpr = parseLeftHandSideExpression(IsClassHeritageArgument::No);
  if (!optLHandExpr)
    return None;

  if (check(TokenKind::plusplus, TokenKind::minusminus) &&
      !lexer_.isNewLineBeforeCurrentToken()) {
    auto *res = setLocation(
        startLoc,
        tok_,
        tok_,
        new (context_) ESTree::UpdateExpressionNode(
            getTokenIdent(tok_->getKind()), optLHandExpr.getValue(), false));
    advance(JSLexer::AllowDiv);
    return res;
  } else {
    return optLHandExpr.getValue();
  }
}

Optional<ESTree::Node *> JSParserImpl::parseUnaryExpression() {
  SMLoc startLoc = tok_->getStartLoc();

  switch (tok_->getKind()) {
    case TokenKind::rw_delete:
    case TokenKind::rw_void:
    case TokenKind::rw_typeof:
    case TokenKind::plus:
    case TokenKind::minus:
    case TokenKind::tilde:
    case TokenKind::exclaim: {
      UniqueString *op = getTokenIdent(tok_->getKind());
      advance();
      CHECK_RECURSION;
      auto expr = parseUnaryExpression();
      if (!expr)
        return None;

      if (check(TokenKind::starstar)) {
        // ExponentiationExpression only allows UpdateExpressionNode on the
        // left. The simplest way to enforce that the left operand is not
        // an unparenthesized UnaryExpression is to check here.
        error(
            {startLoc, tok_->getEndLoc()},
            "Unary operator before ** must use parens to disambiguate");
      }

      return setLocation(
          startLoc,
          getPrevTokenEndLoc(),
          new (context_)
              ESTree::UnaryExpressionNode(op, expr.getValue(), true));
    }

    case TokenKind::plusplus:
    case TokenKind::minusminus: {
      UniqueString *op = getTokenIdent(tok_->getKind());
      advance();
      CHECK_RECURSION;
      auto expr = parseUnaryExpression();
      if (!expr)
        return None;
#if HERMES_PARSE_TS
      if (llvh::isa<ESTree::TSTypeAssertionNode>(*expr) &&
          !(*expr)->getParens()) {
        // This is only valid in parentheses. StripTS removes the assertion, so
        // Sema can't check it.
        error((*expr)->getSourceRange(), "invalid operand in update operation");
      }
#endif

      return setLocation(
          startLoc,
          getPrevTokenEndLoc(),
          new (context_)
              ESTree::UpdateExpressionNode(op, expr.getValue(), true));
    }

#if HERMES_PARSE_TS
    case TokenKind::less:
      if (context_.getParseTS() && !context_.getParseJSX()) {
        // TSTypeAssertions are only parsed if JSX is disabled,
        // so there's no backtracking necessary here.
        // < Type > UnaryExpression
        // ^
        advance(JSLexer::GrammarContext::Type);
        auto optType = parseTypeAnnotationTS();
        if (!optType)
          return None;
        if (!eat(
                TokenKind::greater,
                JSLexer::GrammarContext::AllowRegExp,
                "in type assertion",
                "start of assertion",
                startLoc))
          return None;
        CHECK_RECURSION;
        auto optExpr = parseUnaryExpression();
        if (!optExpr)
          return None;
        if (check(TokenKind::starstar)) {
          error(
              {startLoc, tok_->getEndLoc()},
              "Type assertion before ** must use parens to disambiguate");
        }
        return setLocation(
            startLoc,
            getPrevTokenEndLoc(),
            new (context_) ESTree::TSTypeAssertionNode(*optType, *optExpr));
      }
      break;
#endif

    case TokenKind::identifier:
      if (check(awaitIdent_) && paramAwait_) {
        advance();
        CHECK_RECURSION;
        auto optExpr = parseUnaryExpression();
        if (!optExpr)
          return None;
        return setLocation(
            startLoc,
            getPrevTokenEndLoc(),
            new (context_) ESTree::AwaitExpressionNode(optExpr.getValue()));
      }
      // Default for all other identifiers.
      break;

    default:
      break;
  }
  return parsePostfixExpression();
}

namespace {

/// Associates precedence levels with binary operators. Higher precedences are
/// represented by higher values.
/// \returns the precedence level starting from 1, or 0 if not a binop.
inline unsigned getPrecedence(TokenKind kind) {
  // Record the precedence of all binary operators.
  static const unsigned precedence[] = {
#define TOK(...) 0,
#define BINOP(name, str, precedence) precedence,
#define IDENT_OP(name, str, precedence) precedence,

// There are two reserved words that are binary operators.
#define RESWORD(name)                                       \
  (TokenKind::rw_##name == TokenKind::rw_in ||              \
           TokenKind::rw_##name == TokenKind::rw_instanceof \
       ? 8                                                  \
       : 0),
#include "hermes/Parser/TokenKinds.def"
  };

  return precedence[static_cast<unsigned>(kind)];
}

/// \return true if \p kind is left associative, false if right associative.
inline bool isLeftAssoc(TokenKind kind) {
  return kind != TokenKind::starstar;
}

/// Return the precedence of \p token unless it happens to be equal to \p
/// except, in which case return 0.
inline unsigned getPrecedenceExcept(const Token *token, TokenKind except) {
  const TokenKind kind = token->getKind();
  return LLVM_LIKELY(kind != except) ? getPrecedence(kind) : 0;
}
} // namespace

inline void JSParserImpl::convertIdentOpIfPossible() {
#if HERMES_PARSE_TS || HERMES_PARSE_FLOW
  if (LLVM_UNLIKELY(tok_->getKind() == TokenKind::identifier) &&
      context_.getParseTypes()) {
    // On a new line, it is the name that starts the next statement.
    if (lexer_.isNewLineBeforeCurrentToken())
      return;
    if (check(asIdent_))
      lexer_.convertCurTokenToIdentOp(TokenKind::as_operator);
#if HERMES_PARSE_TS
    else if (check(satisfiesIdent_) && context_.getParseTS())
      lexer_.convertCurTokenToIdentOp(TokenKind::satisfies_operator);
#endif
  }
#endif
};

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
bool JSParserImpl::reportEscapedTypeName() {
  if (!check(TokenKind::identifier))
    return false;
  UniqueString *id = tok_->getIdentifier();
  SMRange range = tok_->getSourceRange();
  if (LLVM_LIKELY(isUnescaped(id, range)))
    return false;
  bool isBuiltin = id == anyIdent_ || id == bigintIdent_ ||
      id == booleanIdent_ || id == neverIdent_ || id == numberIdent_ ||
      id == stringIdent_ || id == symbolIdent_ || id == undefinedIdent_ ||
      id == unknownIdent_;
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow()) {
    isBuiltin |= id == boolIdent_ || id == emptyIdent_ || id == mixedIdent_;
    // In Flow, a name before a type is parsed as a type first, for example the
    // one of a parameter. `is` can also follow it, on the same line. This
    // misses the branches of a conditional type.
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext &&
        (*optNext == TokenKind::colon || *optNext == TokenKind::question))
      return false;
    optNext = lexer_.lookahead1(None);
    if (optNext && *optNext == TokenKind::identifier)
      return false;
  }
#endif
  if (isBuiltin)
    error(range, "the name of a built-in type can't contain escapes");
  return isBuiltin;
}

void JSParserImpl::recordFailedAttempt(SMLoc loc, uint64_t savedRecHits) {
  // If it hit the limit for the nesting, it could succeed at a lower depth. But
  // trying that for every depth would take too long.
  failedAttempts_[makeAttemptKey(loc)] = recursionLimitHitCount_ == savedRecHits
      ? 0
      : recursionDepth_ - recursionDepth_ / 4;
  recursionLimitHitCount_ = savedRecHits;
}

void JSParserImpl::checkNumberInType() {
  if (!check(TokenKind::numeric_literal) || isStrictMode() ||
      !lexer_.isNewLineBeforeCurrentToken())
    return;
  llvh::StringRef text = tok_->inputStr();
  if (text.size() > 1 && text[0] == '0' && llvh::isDigit(text[1])) {
    bool isInteger = text.find_first_of(".eE") == llvh::StringRef::npos;
    error(
        tok_->getSourceRange(),
        isInteger
            ? "Octal literals must use '0o' in strict mode"
            : "Decimals with leading zeros are not allowed in strict mode");
  }
}

bool JSParserImpl::checkCastOfAsync() {
  assert(checkUnescaped(asyncIdent_));
  if (!context_.getParseTypes())
    return false;
  JSLexer::SavePoint savePoint{&lexer_};
  CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
  advance(JSLexer::GrammarContext::AllowDiv);
  convertIdentOpIfPossible();
  bool result = false;
  if (check(TokenKind::as_operator, TokenKind::satisfies_operator)) {
    advance(JSLexer::GrammarContext::Type);
    // In `async as => x`, it is the name of the parameter.
    result = !check(TokenKind::equalgreater);
  }
  savePoint.restore();
  return result;
}
#endif

Optional<ESTree::Node *> JSParserImpl::parseBinaryExpression(Param param) {
  // The stack can never go deeper than the number of precedence levels,
  // unless we have a right-associative operator.
  // We have 10 precedence levels.
  constexpr unsigned STACK_SIZE = 16;

  struct PrecedenceStackEntry {
    /// Left hand side expression.
    ESTree::NodePtr expr;
    // Operator for this expression.
    TokenKind opKind;
    // Start location for the left hand side expression.
    SMLoc exprStartLoc;

    PrecedenceStackEntry(
        ESTree::NodePtr expr,
        TokenKind opKind,
        SMLoc exprStartLoc)
        : expr(expr), opKind(opKind), exprStartLoc(exprStartLoc) {}
  };
  llvh::SmallVector<PrecedenceStackEntry, STACK_SIZE> stack{};

  // True upon encountering a '??' operator.
  bool hasNullish = false;
  // True upon encountering a '&&' or '||' operator.
  bool hasBoolean = false;

  /// Allocate a binary expression node with the specified children and
  /// operator.
  const auto newBinNode = [this, &hasNullish, &hasBoolean](
                              ESTree::NodePtr left,
                              TokenKind opKind,
                              ESTree::NodePtr right,
                              SMLoc startLoc,
                              SMLoc endLoc) -> ESTree::NodePtr {
    UniqueString *opIdent = getTokenIdent(opKind);
    if (opKind == TokenKind::ampamp || opKind == TokenKind::pipepipe ||
        opKind == TokenKind::questionquestion) {
      if ((hasNullish && opKind != TokenKind::questionquestion) ||
          (hasBoolean && opKind == TokenKind::questionquestion)) {
        // This error doesn't prevent parsing the rest of the binary expression,
        // because it's only there to avoid confusion from the JS author's
        // perspective. Report the error but continue parsing.
        // The question marks are escaped to avoid triggering a trigraph.
        error(
            {left->getStartLoc(), right->getEndLoc()},
            "Mixing '\?\?' with '&&' or '||' requires parentheses");
      }
      if (opKind == TokenKind::questionquestion) {
        hasNullish = true;
      } else {
        hasBoolean = true;
      }
      return setLocation(
          startLoc,
          endLoc,
          new (context_) ESTree::LogicalExpressionNode(left, right, opIdent));
    } else {
      return setLocation(
          startLoc,
          endLoc,
          new (context_) ESTree::BinaryExpressionNode(left, right, opIdent));
    }
  };

#if HERMES_PARSE_TS || HERMES_PARSE_FLOW
  /// Parse the rest of a cast after \p left, from the `as` or `satisfies`.
  /// \return the cast, or null if there was an error, which has been reported.
  const auto parseAsExpression =
      [this](ESTree::NodePtr left, SMLoc startLoc) -> ESTree::NodePtr {
    assert(check(TokenKind::as_operator, TokenKind::satisfies_operator));
#if HERMES_PARSE_TS
    const bool isSatisfies = check(TokenKind::satisfies_operator);
#endif
    advance(JSLexer::GrammarContext::Type);
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow() && check(TokenKind::rw_const)) {
      // This is no type, so nothing that follows it can belong to a type.
      // TypeScript reads `x as const | y` as a union type.
      return setLocation(
          startLoc,
          advance(JSLexer::GrammarContext::AllowDiv).End,
          new (context_) ESTree::AsConstExpressionNode(left));
    }
#endif
    auto optType = parseTypeAnnotation();
    if (!optType)
      return nullptr;
    SMLoc endLoc = getPrevTokenEndLoc();
    lexer_.rescanTokenAfterType();
#if HERMES_PARSE_TS
    if (isSatisfies) {
      return setLocation(
          startLoc,
          endLoc,
          new (context_) ESTree::TSSatisfiesExpressionNode(left, *optType));
    }
    if (context_.getParseTS()) {
      return setLocation(
          startLoc,
          endLoc,
          new (context_) ESTree::TSAsExpressionNode(left, *optType));
    }
#endif
#if HERMES_PARSE_FLOW
    return setLocation(
        startLoc,
        endLoc,
        new (context_) ESTree::AsExpressionNode(left, *optType));
#endif
    llvm_unreachable("Must be parsing types");
  };
#endif

  /// Parse a private identifier, which can only be used as LHS in an `in`.
  /// If it's not in a valid position, report an error.
  const auto consumePrivateIdentifier = [this, &stack]() -> ESTree::Node * {
    assert(check(TokenKind::private_identifier));
    ESTree::Node *name = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::PrivateNameNode(setLocation(
            tok_,
            tok_,
            new (context_) ESTree::IdentifierNode(
                tok_->getPrivateIdentifier(), nullptr, false))));
    advance(JSLexer::GrammarContext::AllowDiv);
    unsigned prevPrec = stack.empty() ? 0 : getPrecedence(stack.back().opKind);
    // Check the precedence of the previous operator on the stack if it exists.
    // If prevPrec is higher precedence than `in`, the private name will end
    // up as the RHS in an invalid binary expression, so report an error.
    if (!check(TokenKind::rw_in) || prevPrec >= getPrecedence(TokenKind::rw_in))
      error(
          name->getSourceRange(),
          "Private name can only be used as left-hand side of `in` expression");
    return name;
  };

  // Decide whether to recognize "in" as a binary operator.
  const TokenKind exceptKind =
      !param.has(ParamIn) ? TokenKind::rw_in : TokenKind::none;

  SMLoc topExprStartLoc = tok_->getStartLoc();
  ESTree::Node *topExpr = nullptr;
  if (LLVM_UNLIKELY(check(TokenKind::private_identifier))) {
    topExpr = consumePrivateIdentifier();
  } else {
    auto optExpr = parseUnaryExpression();
    if (!optExpr)
      return None;
    topExpr = optExpr.getValue();
  }
  SMLoc topExprEndLoc = getPrevTokenEndLoc();
  convertIdentOpIfPossible();

  // While the current token is a binary operator.
  while (unsigned precedence = getPrecedenceExcept(tok_, exceptKind)) {
    // If the next operator has no greater precedence than the operator on the
    // stack, pop the stack, creating a new binary expression.
    while (!stack.empty() && precedence <= getPrecedence(stack.back().opKind)) {
      if (precedence == getPrecedence(stack.back().opKind) &&
          !isLeftAssoc(stack.back().opKind)) {
        // If the precedences are equal, then we avoid popping for
        // right-associative operators to allow for the entire right-associative
        // expression to be built from the right.
        break;
      }
      topExpr = newBinNode(
          stack.back().expr,
          stack.back().opKind,
          topExpr,
          stack.back().exprStartLoc,
          topExprEndLoc);
      topExprStartLoc = topExpr->getStartLoc();
      stack.pop_back();
    }

#if HERMES_PARSE_TS || HERMES_PARSE_FLOW
    if (LLVM_UNLIKELY(
            check(TokenKind::as_operator, TokenKind::satisfies_operator))) {
      // The type can't be an operand of the next operator, even if that has a
      // higher precedence. So don't push `as`.
      topExpr = parseAsExpression(topExpr, topExprStartLoc);
      if (!topExpr)
        return None;
      topExprEndLoc = getPrevTokenEndLoc();
      convertIdentOpIfPossible();
      continue;
    }
#endif

    // The next operator has a higher precedence than the previous one (or there
    // is no previous one). The situation looks something like this:
    //    .... + topExpr * rightExpr ....
    //                     ^
    //                 We are here
    // Push topExpr and the '*', so we can parse rightExpr.
    stack.emplace_back(topExpr, tok_->getKind(), topExprStartLoc);

    advance();
    topExprStartLoc = tok_->getStartLoc();
    if (LLVM_UNLIKELY(check(TokenKind::private_identifier))) {
      topExpr = consumePrivateIdentifier();
    } else {
      auto optRightExpr = parseUnaryExpression();
      if (!optRightExpr)
        return None;
      topExpr = optRightExpr.getValue();
    }

    topExprEndLoc = getPrevTokenEndLoc();
    convertIdentOpIfPossible();
  }

  // We have consumed all binary operators. Pop the stack, creating expressions.
  while (!stack.empty()) {
    topExpr = newBinNode(
        stack.back().expr,
        stack.back().opKind,
        topExpr,
        stack.back().exprStartLoc,
        topExprEndLoc);
    stack.pop_back();
  }

  assert(
      stack.empty() &&
      "Stack must be empty when done parsing binary expression");

  return topExpr;
}

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
bool JSParserImpl::canContinueFlowCast() {
  if (!inFlowCastParen_ || !check(TokenKind::colon))
    return false;
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow()) {
    JSLexer::SavePoint sp{&lexer_};
    uint64_t savedRec = recursionLimitHitCount_;
    CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    auto optType = parseTypeAnnotationFlow(annotStart);
    bool isCast =
        optType.hasValue() && !collect.hasErrors() && check(TokenKind::r_paren);
    sp.restore();
    recursionLimitHitCount_ = savedRec;
    return isCast;
  }
#endif
  return false;
}
#endif

Optional<ESTree::Node *> JSParserImpl::parseConditionalExpression(
    Param param,
    CoverTypedParameters coverTypedParameters,
    AllowTypedArrowFunction allowTypedArrowFunction) {
  SMLoc startLoc = tok_->getStartLoc();
  auto optTest = parseBinaryExpression(param);
  if (!optTest)
    return None;
  ESTree::Node *test = *optTest;

  if (!check(TokenKind::question)) {
    // No '?', so this isn't a conditional expression.
    // If CoverTypedParameters::Yes, we still need to account for this
    // being formal parameters, so try that.
    // TS doesn't have type casts with this syntax, but we must still
    // cover the typed identifier node for when it turns into an arrow function.
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (context_.getParseTypes() &&
        coverTypedParameters == CoverTypedParameters::Yes) {
      auto optCover = tryParseCoverTypedIdentifierNode(test, false);
      if (!optCover)
        return None;
      if (*optCover)
        return *optCover;
    }
#endif

    // No CoverTypedParameters found, just return the LHS.
    return test;
  }

  ESTree::Node *consequent = nullptr;
  ESTree::Node *alternate = nullptr;
  SMRange questionRange = tok_->getSourceRange();
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  SpeculativeColonTracker *outerColonTracker = speculativeColonTracker_;
#endif

  auto parseColonAndAlternate = [&]() -> bool {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (isReservedOuterColon()) {
      ++reservedColonErrorCount_;
      return false;
    }
    const char *sepColonPtr = tok_->getStartLoc().getPointer();
#endif
    if (!eat(
            TokenKind::colon,
            JSLexer::AllowRegExp,
            "in conditional expression after '... ? ...'",
            "location of '?'",
            questionRange.Start))
      return false;

    // An inner conditional's separator or alternate can consume an enclosing
    // conditional/case's `:` (e.g. `x ? y ? z ? (a): T[] => 1 : (b) : c => 2 :
    // 3` or `switch (q) { case x ? (a): U => async(a) : b => b: break; }`).
    // Record both `sepColonPtr` and any speculative `:` positions in the
    // alternate into the active parent tracker even when the alternate fails.
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    SpeculativeColonTracker altTracker{};
    SpeculativeColonTracker *parentTracker = speculativeColonTracker_;
    recordSpeculativeSeparatorColon(parentTracker, sepColonPtr);
    llvh::SaveAndRestore<SpeculativeColonTracker *> saveAltTracker(
        speculativeColonTracker_, parentTracker ? &altTracker : nullptr);
#endif
    auto optAlternate = parseAssignmentExpression(
        param,
        /* eagerly */ false,
        allowTypedArrowFunction,
        CoverTypedParameters::No);
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    // Merge speculative `:` positions even when the alternate fails so an
    // enclosing conditional or switch `case` can exclude an ambiguous `:`
    // inside this alternate (e.g. `x ? (a): T[] => y ? z : (b.c) : c => 1`).
    appendSpeculativeColons(parentTracker, altTracker);
#endif
    if (!optAlternate)
      return false;
    alternate = *optAlternate;
    return true;
  };

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  CollectMessagesRAII::CollectedMessages pass1Errors;
  const char *pass1FailLoc = nullptr;
  bool pass1HitParamError = false;
  SpeculativeColonTracker pass1Tracker{};
  SpeculativeScope specScope{this, context_.getParseTypes()};
  bool triedPass1 = false;
  const char *questionLocPtr = questionRange.Start.getPointer();
  SpeculativeProbeKey usePass2Key{{nullptr, nullptr}, 0};
  SpeculativeProbeKey useAsyncKey{{nullptr, nullptr}, 0};
  SpeculativeProbeKey condFailFastKey{{nullptr, nullptr}, 0};
  uint64_t savedRecHits = recursionLimitHitCount_;
  bool cachedUsePass2 = false;
  bool cachedUseAsync = false;
  bool cachedFailFast = false;
  const char *cachedExcludeColon = nullptr;
  bool cachedExcludeFail = false;
  bool cachedExcludeReserve = false;
  bool cachedExcludeFirstAsync = false;
  llvh::Optional<JSLexer::SavePoint> questionSavePoint;
  bool allowConditionalSpeculative =
      allowTypedArrowFunction != AllowTypedArrowFunction::No &&
      allowTypedArrowFunction != AllowTypedArrowFunction::AsyncOnly;
  const AllowTypedArrowFunction speculative = context_.getParseTS()
      ? AllowTypedArrowFunction::BeforeColon
      : AllowTypedArrowFunction::Speculative;
  if (context_.getParseTypes() && allowConditionalSpeculative) {
    usePass2Key = makeSpeculativeProbeKey(
        SpeculativeProbeKind::ConditionalUsePass2,
        questionLocPtr,
        param,
        coverTypedParameters,
        allowTypedArrowFunction);
    useAsyncKey = makeSpeculativeProbeKey(
        SpeculativeProbeKind::ConditionalUseAsyncOnly,
        questionLocPtr,
        param,
        coverTypedParameters,
        allowTypedArrowFunction);
    condFailFastKey = makeSpeculativeProbeKey(
        SpeculativeProbeKind::ConditionalFailFast,
        questionLocPtr,
        param,
        coverTypedParameters,
        allowTypedArrowFunction);
    cachedFailFast = failedSpeculativeProbes_.count(condFailFastKey) != 0;
    cachedUsePass2 =
        !cachedFailFast && failedSpeculativeProbes_.count(usePass2Key) != 0;
    cachedUseAsync = !cachedFailFast && !cachedUsePass2 &&
        failedSpeculativeProbes_.count(useAsyncKey) != 0;
    if (!cachedFailFast && !cachedUsePass2 && !cachedUseAsync) {
      auto it = conditionalExcludeColon_.find(usePass2Key);
      if (it != conditionalExcludeColon_.end()) {
        cachedExcludeColon = it->second.colon;
        cachedExcludeFail = it->second.expectFail;
        cachedExcludeReserve = it->second.reserveOuter;
        cachedExcludeFirstAsync = it->second.firstWasAsync;
      }
    }
  }
  bool skipPass1FromCache =
      cachedUsePass2 || cachedUseAsync || cachedExcludeColon != nullptr;
  if (context_.getParseTypes() &&
      ((allowConditionalSpeculative && !skipPass1FromCache) ||
       coverTypedParameters == CoverTypedParameters::Yes)) {
    // Save here to save the question mark (we can only save on punctuators).
    // Check recursion before creating the discarding collector so a
    // recursion-limit diagnostic is never dropped, and construct the collector
    // before advancing past '?' so any lexer error on the first token of the
    // consequent is not emitted twice if Pass 1 rolls back to Pass 2.
    CHECK_RECURSION;
    questionSavePoint.emplace(&lexer_);
    CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
    advance();

    // If CoverTypedParameters::Yes, we still need to account for this
    // being formal parameters, so try that,
    // in which case the '?' was part of an optional parameter, not a
    // conditional expression.
    if (coverTypedParameters == CoverTypedParameters::Yes) {
      auto optCover = tryParseCoverTypedIdentifierNode(test, true);
      if (!optCover) {
        collect.setDiscardMessages(false);
        return None;
      }
      if (*optCover) {
        collect.setDiscardMessages(false);
        return *optCover;
      }
    }

    // It is also possible to have a '?' without ':' but not be a conditional
    // expression, in the case of typed arrow parameters that didn't have a type
    // annotation. For example:
    // (foo?) => 1
    //      ^
    // The tokens which can come here are limited to ',', '=', and ')'.
    if (coverTypedParameters == CoverTypedParameters::Yes &&
        checkN(TokenKind::comma, TokenKind::r_paren, TokenKind::equal)) {
      collect.setDiscardMessages(false);
      return setLocation(
          startLoc,
          questionRange,
          new (context_) ESTree::CoverTypedIdentifierNode(test, nullptr, true));
    }

    // Now we're in the real backtracking stage.
    // Skip Pass 1 if an enclosing conditional or switch `case` is already
    // retrying with AllowTypedArrowFunction::No or AsyncOnly, or if this
    // location's outcome was already memoized during the active speculative
    // parse.
    if (allowConditionalSpeculative && !skipPass1FromCache) {
      triedPass1 = !cachedFailFast;
      savedRecHits = recursionLimitHitCount_;
      uint64_t savedParamErrs = speculativeParamErrorCount_;
      Optional<ESTree::Node *> optConsequent;
      {
        llvh::SaveAndRestore<SpeculativeColonTracker *> saveTracker(
            speculativeColonTracker_, &pass1Tracker);
        llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
        optConsequent = parseAssignmentExpression(
            ParamIn,
            /* eagerly */ false,
            speculative,
            CoverTypedParameters::No);
      }
      if (optConsequent && check(TokenKind::colon) && !isReservedOuterColon()) {
        collect.setDiscardMessages(false);
        consequent = *optConsequent;
        // Propagate candidate speculative `:` positions up to enclosing
        // conditionals so chains like `x ? (x): T[] => y ? (a) : c => 2 : 3`
        // can exclude the colon that shifted the enclosing boundary.
        appendSpeculativeColons(speculativeColonTracker_, pass1Tracker);
      } else {
        if ((!optConsequent && recursionLimitHitCount_ != savedRecHits) ||
            cachedFailFast) {
          collect.setDiscardMessages(false);
          return None;
        }
        pass1HitParamError = speculativeParamErrorCount_ != savedParamErrs;
        if (!optConsequent && collect.hasErrors()) {
          pass1Errors = collect.takeMessages();
          pass1FailLoc = tok_->getStartLoc().getPointer();
        }
        // Parsing with typed arrow functions failed because we don't have a :,
        // so reset and try again below.
        questionSavePoint->restore();
      }
    } else {
      questionSavePoint->restore();
    }
  }
#endif

  // Calls to parseAssignmentExpression may recursively invoke
  // parseConditionalExpression.
  CHECK_RECURSION;

  // Only try AsyncOnly, Pass 2 (No), and candidate-colon exclusion when Pass 1
  // did not already succeed.
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if (!consequent && context_.getParseTypes() && cachedUseAsync) {
    advance(); // consume '?'
    Optional<ESTree::Node *> optAsync;
    {
      llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
      optAsync = parseAssignmentExpression(
          ParamIn,
          /* eagerly */ false,
          AllowTypedArrowFunction::AsyncOnly,
          CoverTypedParameters::No);
    }
    if (!optAsync)
      return None;
    consequent = *optAsync;
    if (!parseColonAndAlternate())
      return None;
  } else if (
      !consequent && context_.getParseTypes() &&
      cachedExcludeColon != nullptr) {
    advance(); // consume '?'
    Optional<ESTree::Node *> optExcl;
    {
      llvh::SaveAndRestore<SpeculativeColonTracker *> isolateTracker(
          speculativeColonTracker_, nullptr);
      llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
      llvh::SaveAndRestore<const char *> saveNoColon(
          noTypedArrowAtColon_, cachedExcludeColon);
      llvh::SaveAndRestore<bool> saveReserve(
          reserveOuterColon_, cachedExcludeReserve);
      llvh::SaveAndRestore<unsigned> saveExcludeDepth(
          colonExcludeDepth_, colonExcludeDepth_ + 1);
      optExcl = parseAssignmentExpression(
          ParamIn,
          /* eagerly */ false,
          speculative,
          CoverTypedParameters::No);
    }
    if (!optExcl || !check(TokenKind::colon) || isReservedOuterColon() ||
        isCoverOnlyExpression(*optExcl))
      return None;
    consequent = *optExcl;
    // Checking cachedExcludeFail is defensive here (the gates above already
    // reproduce cached failures) and mirrors the switch-case replay path.
    if (!parseColonAndAlternate() || cachedExcludeFail)
      return None;
    if (outerColonTracker && !outerColonTracker->seenAny) {
      outerColonTracker->seenAny = true;
      outerColonTracker->firstWasAsync = cachedExcludeFirstAsync;
    }
  } else if (
      !consequent && context_.getParseTypes() && !cachedUsePass2 &&
      allowConditionalSpeculative && questionSavePoint.hasValue()) {
    bool canTryAlternative = pass1Errors.messages.empty() ||
        pass1HitParamError || pass1Tracker.sawAsyncColon;
    auto isInPass1Colons = [&](const char *colonPtr) -> bool {
      return std::binary_search(
                 pass1Tracker.colons.begin(),
                 pass1Tracker.colons.end(),
                 colonPtr) ||
          std::binary_search(
                 pass1Tracker.separatorColons.begin(),
                 pass1Tracker.separatorColons.end(),
                 colonPtr);
    };
    auto hasUnexpectedTrailingColon = [&]() -> bool {
      if (!check(TokenKind::colon) || isReservedOuterColon())
        return false;
      if (allowTypedArrowFunction != AllowTypedArrowFunction::Yes &&
          !noTypedArrowAtColon_)
        return false;
      if (inFlowCastParen_) {
        if (!isInPass1Colons(tok_->getStartLoc().getPointer()) ||
            canContinueFlowCast())
          return false;
      }
      return true;
    };
    // When Pass 1's first speculative return-type `:` belonged to an async
    // arrow (e.g. `1 ? async (x): number => (x) : c => 2`,
    // `c ? x => async (y): T => (z) : z => 2`, or
    // `c ? async (x): T => async (y): U => (z) : z => 2`), try AsyncOnly before
    // Pass 2 — validating parseColonAndAlternate() before committing so
    // `x ? async(a) : c => (b): U[] => 1;` still falls through to Pass 2.
    bool asyncMatched = false;
    if (canTryAlternative && pass1Tracker.seenAny &&
        pass1Tracker.firstWasAsync) {
      uint64_t savedAsyncRecHits = recursionLimitHitCount_;
      CollectMessagesRAII asyncCollect{&sm_, /* discardMessages */ true};
      advance(); // consume '?'
      Optional<ESTree::Node *> optAsync;
      {
        llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
        optAsync = parseAssignmentExpression(
            ParamIn,
            /* eagerly */ false,
            AllowTypedArrowFunction::AsyncOnly,
            CoverTypedParameters::No);
      }
      if (optAsync && check(TokenKind::colon) && !isReservedOuterColon() &&
          !isCoverOnlyExpression(*optAsync)) {
        consequent = *optAsync;
        if (parseColonAndAlternate()) {
          asyncCollect.setDiscardMessages(false);
          if (triedPass1 && speculativeDepth_ > 1 &&
              recursionLimitHitCount_ == savedRecHits) {
            failedSpeculativeProbes_.insert(useAsyncKey);
          }
          asyncMatched = true;
        }
      }
      if (!asyncMatched) {
        if (recursionLimitHitCount_ != savedAsyncRecHits) {
          asyncCollect.setDiscardMessages(false);
          return None;
        }
        consequent = nullptr;
        alternate = nullptr;
        questionSavePoint->restore();
      }
    }
    if (!asyncMatched) {
      CollectMessagesRAII::CollectedMessages pass2Errors;
      const char *pass2FailLoc = nullptr;
      bool pass2Failed = false;
      bool pass2Provisional = false;
      bool pass2TrailingColon = false;
      bool pass2TrailingColonOnly = false;
      uint64_t savedPass2RecHits = recursionLimitHitCount_;
      {
        uint64_t savedPass2ParamErrs = arrowParamErrorCount_;
        CollectMessagesRAII pass2Collect{&sm_, /* discardMessages */ true};
        advance(); // consume '?'
        Optional<ESTree::Node *> optConsequent;
        {
          llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
          optConsequent = parseAssignmentExpression(
              ParamIn,
              /* eagerly */ false,
              AllowTypedArrowFunction::No,
              CoverTypedParameters::No);
        }
        if (!optConsequent) {
          pass2Failed = true;
        } else {
          consequent = *optConsequent;
          if (!parseColonAndAlternate()) {
            pass2Failed = true;
          }
        }
        if (pass2Failed && recursionLimitHitCount_ != savedPass2RecHits) {
          pass2Collect.setDiscardMessages(false);
          return None;
        }
        bool pass2HitParamErr = pass2Collect.hasErrors() &&
            arrowParamErrorCount_ != savedPass2ParamErrs;
        bool pass2CoverOnly = !pass2Failed && isCoverOnlyExpression(consequent);
        pass2TrailingColon = !pass2Failed && pass1Tracker.seenAny &&
            hasUnexpectedTrailingColon() &&
            isInPass1Colons(tok_->getStartLoc().getPointer());
        if (!pass2Failed &&
            !((pass2HitParamErr && pass1HitParamError) || pass2CoverOnly ||
              pass2TrailingColon)) {
          pass2Collect.setDiscardMessages(false);
          if (triedPass1 && speculativeDepth_ > 1 &&
              recursionLimitHitCount_ == savedRecHits) {
            failedSpeculativeProbes_.insert(usePass2Key);
          }
        } else {
          pass2Provisional = !pass2Failed &&
              ((pass2HitParamErr && pass1HitParamError) || pass2CoverOnly ||
               pass2TrailingColon);
          pass2TrailingColonOnly = pass2TrailingColon && !pass2CoverOnly &&
              !(pass2HitParamErr && pass1HitParamError);
          pass2FailLoc = tok_->getStartLoc().getPointer();
          pass2Errors = pass2Collect.takeMessages();
        }
      }

      if (pass2Failed || pass2Provisional) {
        bool excludeSucceeded = false;
        CollectMessagesRAII::CollectedMessages bestFailErrors;
        const char *bestFailLoc = nullptr;
        const char *bestFailColon = nullptr;
        bool bestFailReserve = false;
        unsigned maxExclDepth = pass2TrailingColonOnly
            ? kMaxColonExcludeDepth
            : kMaxMultiColonExcludeDepth;
        if (canTryAlternative && pass1Tracker.seenAny &&
            colonExcludeDepth_ < maxExclDepth && pass1Tracker.hasCandidates()) {
          // Both Pass 1 (Speculative) and Pass 2 (No) failed (or Pass 2 had a
          // provisional parameter, cover-only, or trailing-`:` issue).
          // Tier 1: annotation-only exclusion on arrow `:` positions (preserves
          // base ASTs for ambiguous expressions).
          // Tier 2: outer-separator reservation on arrow `:` positions.
          // Tier 3: outer-separator reservation on inner conditional separator
          // `:` positions.
          auto tryCondCandidates = [&](llvh::ArrayRef<const char *> cands,
                                       bool reserveOuter) -> bool {
            for (size_t i = cands.size(); i-- > 0;) {
              if (noTypedArrowAtColon_ && cands[i] >= noTypedArrowAtColon_)
                continue;
              questionSavePoint->restore();
              consequent = nullptr;
              alternate = nullptr;
              uint64_t savedExclParamErrs = arrowParamErrorCount_;
              uint64_t savedExclRecHits = recursionLimitHitCount_;
              uint64_t savedExclResErrs = reservedColonErrorCount_;
              CollectMessagesRAII excludeCollect{
                  &sm_, /* discardMessages */ true};
              advance(); // consume '?'
              Optional<ESTree::Node *> optExcl;
              {
                llvh::SaveAndRestore<SpeculativeColonTracker *> isolateTracker(
                    speculativeColonTracker_, nullptr);
                llvh::SaveAndRestore<bool> resetFlowCast(
                    inFlowCastParen_, false);
                llvh::SaveAndRestore<const char *> saveNoColon(
                    noTypedArrowAtColon_, cands[i]);
                llvh::SaveAndRestore<bool> saveReserve(
                    reserveOuterColon_, reserveOuter);
                llvh::SaveAndRestore<unsigned> saveExcludeDepth(
                    colonExcludeDepth_, colonExcludeDepth_ + 1);
                optExcl = parseAssignmentExpression(
                    ParamIn,
                    /* eagerly */ false,
                    speculative,
                    CoverTypedParameters::No);
              }
              if (optExcl && check(TokenKind::colon) &&
                  !isReservedOuterColon() && !isCoverOnlyExpression(*optExcl)) {
                consequent = *optExcl;
                bool altOk = false;
                {
                  // Isolate outerColonTracker during speculative alternate
                  // probes; only merge altTracker if this candidate wins.
                  SpeculativeColonTracker winAltTracker{};
                  llvh::SaveAndRestore<SpeculativeColonTracker *> saveWinAlt(
                      speculativeColonTracker_,
                      outerColonTracker ? &winAltTracker : nullptr);
                  altOk = parseColonAndAlternate();
                  bool strandedPass1Colon = altOk &&
                      hasUnexpectedTrailingColon() &&
                      isInPass1Colons(tok_->getStartLoc().getPointer());
                  if (altOk && !strandedPass1Colon &&
                      (pass2Failed ||
                       ((!pass2TrailingColon ||
                         tok_->getStartLoc().getPointer() > pass2FailLoc) &&
                        (!excludeCollect.hasErrors() ||
                         arrowParamErrorCount_ == savedExclParamErrs)))) {
                    if (outerColonTracker && pass1Tracker.seenAny &&
                        !outerColonTracker->seenAny) {
                      outerColonTracker->seenAny = true;
                      outerColonTracker->firstWasAsync =
                          pass1Tracker.firstWasAsync;
                    }
                    appendSpeculativeColons(outerColonTracker, winAltTracker);
                    excludeCollect.setDiscardMessages(false);
                    if (triedPass1 && speculativeDepth_ > 1 &&
                        recursionLimitHitCount_ == savedRecHits) {
                      conditionalExcludeColon_[usePass2Key] = {
                          cands[i],
                          false,
                          reserveOuter,
                          pass1Tracker.firstWasAsync};
                    }
                    excludeSucceeded = true;
                    return true;
                  }
                }
              }
              if (recursionLimitHitCount_ != savedExclRecHits) {
                excludeCollect.setDiscardMessages(false);
                return false;
              }
              if (excludeCollect.hasErrors() &&
                  reservedColonErrorCount_ == savedExclResErrs) {
                const char *failLoc = tok_->getStartLoc().getPointer();
                if (!bestFailLoc || failLoc > bestFailLoc) {
                  bestFailLoc = failLoc;
                  bestFailColon = cands[i];
                  bestFailReserve = reserveOuter;
                  bestFailErrors = excludeCollect.takeMessages();
                }
              }
            }
            return true;
          };
          if (pass2TrailingColonOnly) {
            const char *singleCand[1] = {pass2FailLoc};
            if (!tryCondCandidates(singleCand, /* reserveOuter */ true))
              return None;
          } else {
            if (!tryCondCandidates(
                    pass1Tracker.colons, /* reserveOuter */ false))
              return None;
            if (!excludeSucceeded &&
                !tryCondCandidates(
                    pass1Tracker.colons, /* reserveOuter */ true))
              return None;
            if (!excludeSucceeded &&
                !tryCondCandidates(
                    pass1Tracker.separatorColons, /* reserveOuter */ true))
              return None;
          }
        }
        if (!excludeSucceeded) {
          if (pass2Provisional) {
            if (triedPass1 && speculativeDepth_ > 1 &&
                recursionLimitHitCount_ == savedRecHits) {
              failedSpeculativeProbes_.insert(usePass2Key);
            }
            questionSavePoint->restore();
            consequent = nullptr;
            alternate = nullptr;
            advance();
            Optional<ESTree::Node *> optConsequent;
            {
              llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
              optConsequent = parseAssignmentExpression(
                  ParamIn,
                  /* eagerly */ false,
                  AllowTypedArrowFunction::No,
                  CoverTypedParameters::No);
            }
            if (!optConsequent)
              return None;
            consequent = *optConsequent;
            if (!parseColonAndAlternate())
              return None;
          } else {
            const char *winLoc = pass2FailLoc;
            CollectMessagesRAII::CollectedMessages *winErrors = &pass2Errors;
            enum { WinPass2, WinPass1, WinExcl } winner = WinPass2;
            if (!pass1Errors.messages.empty() && pass1FailLoc &&
                (!winLoc || pass1FailLoc > winLoc)) {
              winLoc = pass1FailLoc;
              winErrors = &pass1Errors;
              winner = WinPass1;
            }
            if (!bestFailErrors.messages.empty() && bestFailLoc &&
                (!winLoc || bestFailLoc > winLoc)) {
              winErrors = &bestFailErrors;
              winner = WinExcl;
            }
            if (triedPass1 && speculativeDepth_ > 1 &&
                recursionLimitHitCount_ == savedRecHits) {
              if (winner == WinPass2) {
                failedSpeculativeProbes_.insert(usePass2Key);
              } else if (winner == WinPass1) {
                failedSpeculativeProbes_.insert(condFailFastKey);
              } else if (bestFailColon != nullptr) {
                conditionalExcludeColon_[usePass2Key] = {
                    bestFailColon,
                    true,
                    bestFailReserve,
                    pass1Tracker.firstWasAsync};
              }
            }
            CollectMessagesRAII::replayMessages(sm_, std::move(*winErrors));
            return None;
          }
        }
      }
    }
  } else
#endif
  {
    if (!consequent) {
      // Consume the '?' (either for the first time or after
      // savePoint.restore()).
      advance();
      AllowTypedArrowFunction consAllow =
          allowTypedArrowFunction == AllowTypedArrowFunction::AsyncOnly
          ? AllowTypedArrowFunction::AsyncOnly
          : AllowTypedArrowFunction::No;
      Optional<ESTree::Node *> optConsequent;
      {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
        llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
#endif
        optConsequent = parseAssignmentExpression(
            ParamIn, /* eagerly */ false, consAllow, CoverTypedParameters::No);
      }
      if (!optConsequent)
        return None;
      consequent = *optConsequent;
    }
    if (!alternate && !parseColonAndAlternate())
      return None;
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_)
          ESTree::ConditionalExpressionNode(test, alternate, consequent));
}

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
Optional<ESTree::Node *> JSParserImpl::tryParseCoverTypedIdentifierNode(
    ESTree::Node *test,
    bool optional) {
  assert(context_.getParseTypes() && "must be parsing types");
  // In the case of flow types in arrow function parameters, we may have
  // optional parameters which look like:
  // Identifier ? : TypeAnnotation
  // Because the colon and the type annotation are optional, we check and
  // consume the colon here and return a CoverTypedIdentifierNode if it's
  // possible we are parsing typed arrow parameters.
  if (check(TokenKind::colon) && test->getParens() == 0) {
    if (isa<ESTree::IdentifierNode>(test) ||
        isa<ESTree::ObjectExpressionNode>(test) ||
        isa<ESTree::ArrayExpressionNode>(test)) {
      // Deliberately wrap the type annotation later when reparsing.
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optRet = parseTypeAnnotation(annotStart);
      if (!optRet)
        return None;
      ESTree::Node *type = *optRet;

      return setLocation(
          test,
          getPrevTokenEndLoc(),
          new (context_)
              ESTree::CoverTypedIdentifierNode(test, type, optional));
    }
    // The colon must indicate something another than the typeAnnotation for
    // the parameter. Continue as usual.
  }
  return nullptr;
}
#endif

Optional<ESTree::YieldExpressionNode *> JSParserImpl::parseYieldExpression(
    Param param,
    AllowTypedArrowFunction allowTypedArrowFunction) {
  assert(
      paramYield_ && check(TokenKind::rw_yield, TokenKind::identifier) &&
      tok_->getResWordOrIdentifier() == yieldIdent_ &&
      "yield expression must start with 'yield'");
  SMRange yieldLoc = advance();

  if (check(TokenKind::semi) ||
      checkEndAssignmentExpression(OfEndsAssignment::No)) {
    // 'of' doesn't end the assignment expression in a yield.
    //    yield of;
    //          ^
    // is a valid position here and should simply yield a variable called 'of'.
    return setLocation(
        yieldLoc,
        yieldLoc,
        new (context_) ESTree::YieldExpressionNode(nullptr, false));
  }

  bool delegate = checkAndEat(TokenKind::star);

  auto optArg = parseAssignmentExpression(
      param.get(ParamIn),
      /* eagerly */ false,
      allowTypedArrowFunction,
      CoverTypedParameters::No);
  if (!optArg)
    return None;

  return setLocation(
      yieldLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::YieldExpressionNode(optArg.getValue(), delegate));
}

bool JSParserImpl::parseDecoratorList(ESTree::NodeList &list) {
  assert(check(TokenKind::at));

  while (check(TokenKind::at)) {
    auto optDecorator = parseDecorator();
    if (!optDecorator)
      return false;
    list.push_back(**optDecorator);
  }

  return true;
}

Optional<ESTree::DecoratorNode *> JSParserImpl::parseDecorator() {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
#endif
  assert(check(TokenKind::at));

  SMLoc startLoc = advance().Start;
  ESTree::Node *expr = nullptr;

  if (check(TokenKind::l_paren)) {
    // DecoratorParenthesizedExpression:
    // ( Expression[+In, ?Yield, ?Await] )
    // ^
    SMLoc parenLoc = advance().Start;
    auto optExpr = parseExpression(ParamIn);
    if (!optExpr)
      return None;
    if (!eat(
            TokenKind::r_paren,
            JSLexer::AllowDiv,
            "at end of decorator expression",
            "location of '('",
            parenLoc))
      return None;
    expr = *optExpr;
  } else {
    // Must be identifier (start of DecoratorMemberExpression).
    if (!checkName()) {
      errorExpected(
          TokenKind::identifier, "in decorator", "location of '@'", startLoc);
      return None;
    }

    SMLoc exprLoc = tok_->getStartLoc();
    checkIdentifierReference(
        tok_->getSourceRange(), tok_->getResWordOrIdentifier());
    if (paramAwait_ && tok_->getResWordOrIdentifier() == awaitIdent_) {
      error(
          tok_->getSourceRange(),
          "Unexpected usage of 'await' as an identifier reference");
    }
    expr = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::IdentifierNode(
            tok_->getResWordOrIdentifier(), nullptr, false));
    advance(JSLexer::AllowDiv);

    // Nothing but the parts that TypeScript adds can follow a call.
    bool isCall = false;
    llvh::SaveAndRestore<unsigned> savedRecursionDepth{
        recursionDepth_, recursionDepth_};
    for (;;) {
      ++recursionDepth_;
      if (LLVM_UNLIKELY(recursionDepthCheck()))
        return None;
      if (!isCall && check(TokenKind::period)) {
        // DecoratorMemberExpression . IdentifierName
        //                           ^
#if HERMES_PARSE_TS
        if (!checkTSPropertyAccess(expr, tok_->getSourceRange()))
          return None;
#endif
        advance();
        ESTree::Node *property = nullptr;

        if (check(TokenKind::private_identifier)) {
          auto optPrivate = parsePrivateName();
          if (!optPrivate)
            return None;
          property = *optPrivate;
        } else if (check(TokenKind::identifier) || tok_->isResWord()) {
          property = setLocation(
              tok_,
              tok_,
              new (context_) ESTree::IdentifierNode(
                  tok_->getResWordOrIdentifier(), nullptr, false));
          advance(JSLexer::AllowDiv);
        } else {
          errorExpected(
              TokenKind::identifier,
              "after '.' in decorator",
              "location of '@'",
              startLoc);
          return None;
        }

        expr = setLocation(
            exprLoc,
            property,
            new (context_) ESTree::MemberExpressionNode(expr, property, false));
        continue;
      }

      ESTree::Node *typeArgs = nullptr;
#if HERMES_PARSE_TS
      if (checkTSNonNull(expr)) {
        expr = parseTSNonNull(exprLoc, expr);
        continue;
      }
      if (checkTSTypeArgumentsStart()) {
        typeArgs = tryParseTSTypeArgumentsInExpression();
        if (typeArgs && (isCall || !check(TokenKind::l_paren))) {
          expr = createTSInstantiationExpression(exprLoc, expr, typeArgs);
          continue;
        }
      }
#endif

      // DecoratorCallExpression:
      // DecoratorMemberExpression Arguments
      //                           ^
      if (isCall || !check(TokenKind::l_paren))
        break;
      ESTree::NodeList argList;
      SMLoc endLoc;
      if (!parseArguments(argList, endLoc))
        return None;
      expr = setLocation(
          exprLoc,
          endLoc,
          new (context_)
              ESTree::CallExpressionNode(expr, typeArgs, std::move(argList)));
      isCall = true;
    }
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::DecoratorNode(expr));
}

Optional<ESTree::Node *> JSParserImpl::parseDecoratedDeclaration(
    Param param,
    AllowImportExport allowExport) {
  assert(check(TokenKind::at));
  SMLoc startLoc = tok_->getStartLoc();
  ESTree::NodeList decorators{};
  {
    // The decorators are a part of the class, which is always strict mode code.
    ClassStrictModeRAII strictMode{this};
    if (!parseDecoratorList(decorators))
      return None;
  }

  // Add the decorators to the class in a declaration that has been parsed.
  auto addDecorators = [this, &decorators](ESTree::Node *decl) {
#if HERMES_PARSE_TS
    if (auto *ambient =
            llvh::dyn_cast_or_null<ESTree::TSAmbientDeclarationNode>(decl))
      decl = ambient->_declaration;
#endif
    auto *classDecl =
        llvh::dyn_cast_or_null<ESTree::ClassDeclarationNode>(decl);
    if (!classDecl) {
      error(
          decorators.front().getSourceRange(),
          "only a class can have decorators");
    } else if (!classDecl->_decorators.empty()) {
      error(
          classDecl->_decorators.front().getSourceRange(),
          "decorators can't be both before and after 'export'");
    } else {
      classDecl->_decorators = std::move(decorators);
    }
  };

  if (check(TokenKind::rw_export) && !param.has(ParamDefault)) {
    // @d export class A {}
    auto optExport = parseExportDeclaration();
    if (!optExport)
      return None;
    if (allowExport == AllowImportExport::No) {
      error(
          (*optExport)->getSourceRange(),
          "export declaration must be at top level of module");
    }
    ESTree::Node *decl = nullptr;
    if (auto *named = dyn_cast<ESTree::ExportNamedDeclarationNode>(*optExport))
      decl = named->_declaration;
    else if (
        auto *def = dyn_cast<ESTree::ExportDefaultDeclarationNode>(*optExport))
      decl = def->_declaration;
    addDecorators(decl);
    return *optExport;
  }

#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(kw_.identDeclare) &&
      !param.has(ParamDefault) && checkTSAmbientDeclaration()) {
    // @d declare class A {}
    auto optDecl = parseTSDeclaration();
    if (!optDecl)
      return None;
    addDecorators(*optDecl);
    (*optDecl)->setStartLoc(startLoc);
    return *optDecl;
  }
#endif

  return parseClassDeclaration(param, startLoc, std::move(decorators));
}

Optional<ESTree::Node *> JSParserImpl::parseClassDeclaration(
    Param param,
    SMLoc startLoc,
    ESTree::NodeList &&decorators) {
  // NOTE: Class definition is always strict mode code.
  ClassStrictModeRAII strictMode{this};

  // Only the type checker needs to know that the class is abstract.
  if (checkTSAbstractClass())
    advance();
  if (!eat(
          TokenKind::rw_class,
          JSLexer::GrammarContext::AllowRegExp,
          "in class",
          "start of class",
          startLoc)) {
    return None;
  }

  ESTree::Node *name = nullptr;
  ESTree::Node *typeParams = nullptr;

  if (checkClassName()) {
    auto optName = parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
    if (!optName) {
      errorExpected(
          TokenKind::identifier,
          "in class declaration",
          "location of 'class'",
          startLoc);
      return None;
    }
    name = *optName;
  } else if (!param.has(ParamDefault)) {
    // Identifier is required unless we have +Default parameter.
    errorExpected(
        TokenKind::identifier,
        "after 'class'",
        "location of 'class'",
        startLoc);
    return None;
  }

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(TokenKind::less)) {
    auto optParams = parseTypeParamsFlow();
    if (!optParams)
      return None;
    typeParams = *optParams;
  }
#endif
#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(TokenKind::less)) {
    auto optParams = parseTSTypeParameters();
    if (!optParams)
      return None;
    typeParams = *optParams;
  }
#endif

  return parseClassTail(
      startLoc,
      name,
      typeParams,
      ClassParseKind::Declaration,
      std::move(decorators));
}

Optional<ESTree::ClassExpressionNode *> JSParserImpl::parseClassExpression() {
  assert(
      check(TokenKind::at, TokenKind::rw_class) &&
      "class must start with '@' or 'class'");
  // NOTE: A class definition is always strict mode code.
  ClassStrictModeRAII strictMode{this};

  SMLoc start = tok_->getStartLoc();
  ESTree::NodeList decorators{};

  if (check(TokenKind::at)) {
    if (!parseDecoratorList(decorators))
      return None;

    if (!eat(
            TokenKind::rw_class,
            JSLexer::GrammarContext::AllowRegExp,
            "in class",
            "start of class",
            start)) {
      return None;
    }
  } else {
    // No decorators, eat the 'class' token.
    assert(check(TokenKind::rw_class));
    advance();
  }

  ESTree::Node *name = nullptr;
  ESTree::Node *typeParams = nullptr;

  if (!check(TokenKind::rw_extends, TokenKind::l_brace) &&
      !(context_.getParseTypes() &&
        (check(TokenKind::less) ||
         (check(TokenKind::rw_implements) && !checkClassName())))) {
    // Try to parse a BindingIdentifier if we did not see a ClassHeritage
    // or a '{'.
    auto optName = parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
    if (!optName) {
      errorExpected(
          TokenKind::identifier,
          "in class expression",
          "location of 'class'",
          start);
      return None;
    }
    name = *optName;
  }

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(TokenKind::less)) {
    auto optParams = parseTypeParamsFlow();
    if (!optParams)
      return None;
    typeParams = *optParams;
  }
#endif
#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(TokenKind::less)) {
    auto optParams = parseTSTypeParameters();
    if (!optParams)
      return None;
    typeParams = *optParams;
  }
#endif

  auto optClass = parseClassTail(
      start,
      name,
      typeParams,
      ClassParseKind::Expression,
      std::move(decorators));
  if (!optClass)
    return None;
  return llvh::cast<ESTree::ClassExpressionNode>(*optClass);
}

Optional<ESTree::Node *> JSParserImpl::parseClassTail(
    SMLoc startLoc,
    ESTree::Node *name,
    ESTree::Node *typeParams,
    ClassParseKind kind,
    ESTree::NodeList &&decorators) {
  ESTree::Node *superClass = nullptr;
  ESTree::Node *superTypeParams = nullptr;

  if (checkAndEat(TokenKind::rw_extends)) {
    // ClassHeritage[opt] { ClassBody[opt] }
    // ^
    auto optSuperClass =
        parseLeftHandSideExpression(IsClassHeritageArgument::Yes);
    if (!optSuperClass)
      return None;
    superClass = *optSuperClass;
#if HERMES_PARSE_TS
    if (auto *inst =
            llvh::dyn_cast<ESTree::TSInstantiationExpressionNode>(superClass);
        inst && inst->getParens() == 0) {
      superClass = inst->_expression;
      superTypeParams = inst->_typeParameters;
    }
#endif
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow() && check(TokenKind::less)) {
      auto optParams = parseTypeArgsFlow();
      if (!optParams)
        return None;
      superTypeParams = *optParams;
    }
#endif
#if HERMES_PARSE_TS
    if (!superTypeParams && checkTSTypeArgumentsStart()) {
      if (check(TokenKind::lessless))
        lexer_.splitLessLess();
      auto optParams = parseTSTypeArguments();
      if (!optParams)
        return None;
      superTypeParams = *optParams;
    }
#endif
  }

  ESTree::NodeList implements{};
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow()) {
    if (checkAndEat(TokenKind::rw_implements) ||
        checkAndEat(implementsIdent_)) {
      while (!check(TokenKind::l_brace)) {
        if (!need(
                TokenKind::identifier,
                "in class 'implements'",
                "start of class",
                startLoc))
          return None;
        auto optImpl = parseClassImplementsFlow();
        if (!optImpl)
          return None;
        implements.push_back(**optImpl);
        if (!checkAndEat(TokenKind::comma)) {
          break;
        }
      }
    }
  }
#endif
#if HERMES_PARSE_TS
  if (context_.getParseTS() &&
      (check(TokenKind::rw_implements) || check(implementsIdent_))) {
    if (!parseTSClassImplements(implements))
      return None;
  }
#endif

  if (!need(
          TokenKind::l_brace,
          "in class definition",
          "start of class",
          startLoc)) {
    return None;
  }

  // An operator can follow an expression, but not a declaration.
  auto optBody = parseClassBody(
      startLoc,
      kind == ClassParseKind::Declaration ? JSLexer::AllowRegExp
                                          : JSLexer::AllowDiv);
  if (!optBody)
    return None;

  if (kind == ClassParseKind::Declaration) {
    return setLocation(
        startLoc,
        *optBody,
        new (context_) ESTree::ClassDeclarationNode(
            name,
            typeParams,
            superClass,
            superTypeParams,
            std::move(implements),
            std::move(decorators),
            *optBody));
  }
  return setLocation(
      startLoc,
      *optBody,
      new (context_) ESTree::ClassExpressionNode(
          name,
          typeParams,
          superClass,
          superTypeParams,
          std::move(implements),
          std::move(decorators),
          *optBody));
}

Optional<ESTree::ClassBodyNode *> JSParserImpl::parseClassBody(
    SMLoc startLoc,
    JSLexer::GrammarContext grammarContext) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  llvh::SaveAndRestore<bool> resetFlowCast(inFlowCastParen_, false);
#endif
  assert(check(TokenKind::l_brace) && "class body must begin with '{'");
  SMLoc braceLoc = advance().Start;

  // It is a Syntax Error if PrototypePropertyNameList of ClassElementList
  // contains more than one occurrence of  "constructor".
  ESTree::Node *constructor = nullptr;
  ESTree::NodeList body{};
  while (!check(TokenKind::r_brace)) {
    auto optElem = parseClassBodyImpl(body, constructor, false);
    if (!optElem)
      return None;
  }

  if (!need(
          TokenKind::r_brace,
          "at end of class definition",
          "start of class",
          startLoc)) {
    return None;
  }

  // The class is strict, but the next token isn't a part of it.
  setStrictMode(outerStrictMode_);
  return setLocation(
      braceLoc,
      advance(grammarContext).End,
      new (context_) ESTree::ClassBodyNode(std::move(body)));
}

bool JSParserImpl::parseClassBodyImpl(
    ESTree::NodeList &body,
    ESTree::Node *&constructor,
    bool eagerly) {
  bool isStatic = false;
  SMRange staticRange;
  SMRange startRange = tok_->getSourceRange();

  ESTree::NodeList decorators{};
  if (check(TokenKind::at)) {
    if (!parseDecoratorList(decorators))
      return false;
  }

  bool declare = false;
  ESTree::Node *tsModifiers = nullptr;

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(declareIdent_)) {
    // Check for "declare" class properties.
    auto optNext = lexer_.lookahead1(llvh::None);
    if (optNext.hasValue() &&
        (*optNext == TokenKind::rw_static ||
         *optNext == TokenKind::identifier || *optNext == TokenKind::plus ||
         *optNext == TokenKind::private_identifier ||
         *optNext == TokenKind::minus)) {
      declare = true;
      advance();
    }
  }
#endif

#if HERMES_PARSE_TS
  if (context_.getParseTS())
    tsModifiers = parseTSClassMemberModifiers(isStatic, declare);
  llvh::SaveAndRestore<bool> saveAmbient{
      inTSAmbientContext_,
      inTSAmbientContext_ || (declare && context_.getParseTS())};
#endif

  switch (tok_->getKind()) {
    case TokenKind::semi:
      if (!decorators.empty()) {
        error(
            decorators.front().getSourceRange(),
            "a class member must follow a decorator");
      }
      advance();
      break;

    case TokenKind::rw_static:
      // In TypeScript, `static` is a name here.
      if (!context_.getParseTS()) {
        // static MethodDefinition
        // static FieldDefinition
        isStatic = true;
        staticRange = advance();
      }
      LLVM_FALLTHROUGH;
    default: {
      // ClassElement
      auto optElem = parseClassElement(
          isStatic,
          startRange,
          staticRange,
          declare,
          tsModifiers,
          std::move(decorators),
          eagerly);
      if (!optElem)
        return false;
#if HERMES_PARSE_TS
      if (tsModifiers &&
          cast<ESTree::TSModifiersNode>(tsModifiers)->_accessor &&
          !isa<ESTree::ClassPropertyNode>(*optElem) &&
          !isa<ESTree::ClassPrivatePropertyNode>(*optElem)) {
        error(startRange, "'accessor' is only allowed for a property");
      }
#endif
      if (auto *method = dyn_cast<ESTree::MethodDefinitionNode>(*optElem)) {
        if (method->_kind == constructorIdent_) {
          if (constructor) {
            // Cannot have duplicate constructors, but report the error
            // and move on to parse the rest of the class.
            error(method->getSourceRange(), "duplicate constructors in class");
            sm_.note(
                constructor->getSourceRange(),
                "first constructor definition",
                Subsystem::Parser);
          } else {
            constructor = method;
          }
        }
      } else if (auto *prop = dyn_cast<ESTree::ClassPropertyNode>(*optElem);
                 prop && !prop->_computed) {
        if (auto *propId = dyn_cast<ESTree::IdentifierNode>(prop->_key)) {
          if (propId->_name == constructorIdent_) {
            error(prop->getSourceRange(), "invalid class property name");
          }
        } else if (
            auto *propStr = dyn_cast<ESTree::StringLiteralNode>(prop->_key)) {
          if (propStr->_value == constructorIdent_) {
            error(prop->getSourceRange(), "invalid class property name");
          }
        }
      }

      body.push_back(**optElem);
    }
  }
  return true;
}

Optional<ESTree::Node *> JSParserImpl::parseClassElement(
    bool isStatic,
    SMRange startRange,
    SMRange staticRange,
    bool declare,
    ESTree::Node *tsModifiers,
    ESTree::NodeList &&decorators,
    bool eagerly) {
  SMLoc startLoc = tok_->getStartLoc();

#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(TokenKind::l_square) &&
      eatTSIndexSignatureStart()) {
    auto optSignature = parseTSIndexSignature(
        startRange.Start,
        llvh::cast<ESTree::TSModifiersNode>(tsModifiers)->_readonly,
        isStatic);
    if (!optSignature)
      return None;
    if (!checkAndEat(TokenKind::comma) && !eatSemi(true)) {
      errorExpected(
          TokenKind::semi,
          "after index signature",
          "start of index signature",
          startRange.Start);
      return None;
    }
    (*optSignature)->setEndLoc(getPrevTokenEndLoc());
    if (!decorators.empty()) {
      error(
          decorators.front().getSourceRange(),
          "an index signature can't have a decorator");
    }
    return *optSignature;
  }
#endif

  bool optional = false;
  bool isPrivate = false;

  enum class SpecialKind {
    None,
    Get,
    Set,
    Generator,
    Async,
    AsyncGenerator,
    ClassProperty,
  };

  // Indicates if this method is out of the ordinary.
  // In particular, indicates getters and setters.
  SpecialKind special = SpecialKind::None;

  // When true, call parsePropertyName.
  // Set to false if the identifiers 'get' or 'set' were already parsed as
  // function names instead of as getter/setter specifiers.
  bool doParsePropertyName = true;

  /// \return true when the current token indicates that `static` was actually
  /// the property name and not a modifier.
  /// e.g. `static() {}` returns true when the current tok is '(',
  /// but `static x;` returns false when the current tok is 'x'.
  /// When this returns `true`, we're done parsing the property name,
  /// and we might have to use `static` as the property name if it was given in.
  const auto staticIsPropertyName = [this]() -> bool {
    if (checkN(
            TokenKind::l_paren,
            TokenKind::equal,
            TokenKind::r_brace,
            TokenKind::semi,
            TokenKind::at)) {
      return true;
    }
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (context_.getParseTypes() && check(TokenKind::less, TokenKind::colon)) {
      return true;
    }
#endif
    return false;
  };

  ESTree::Node *prop = nullptr;
  if (check(getIdent_)) {
    SMRange range = advance();
    if (!checkN(
            TokenKind::less,
            TokenKind::l_paren,
            TokenKind::r_brace,
            TokenKind::equal,
            TokenKind::colon,
            TokenKind::semi,
            TokenKind::star,
            TokenKind::at) &&
        !checkTSNameEnd()) {
      // This was actually a getter.
      special = SpecialKind::Get;
    } else {
      prop = setLocation(
          range,
          range,
          new (context_) ESTree::IdentifierNode(getIdent_, nullptr, false));
      doParsePropertyName = false;
    }
  } else if (check(setIdent_)) {
    SMRange range = advance();
    if (!checkN(
            TokenKind::less,
            TokenKind::l_paren,
            TokenKind::r_brace,
            TokenKind::equal,
            TokenKind::colon,
            TokenKind::semi,
            TokenKind::star,
            TokenKind::at) &&
        !checkTSNameEnd()) {
      // If we don't see '(' then this was actually a setter.
      special = SpecialKind::Set;
    } else {
      prop = setLocation(
          range,
          range,
          new (context_) ESTree::IdentifierNode(setIdent_, nullptr, false));
      doParsePropertyName = false;
    }
  } else if (checkUnescaped(asyncIdent_)) {
    SMRange range = advance();
    if (!checkN(
            TokenKind::less,
            TokenKind::l_paren,
            TokenKind::r_brace,
            TokenKind::equal,
            TokenKind::colon,
            TokenKind::semi) &&
        !checkTSNameEnd() && !lexer_.isNewLineBeforeCurrentToken()) {
      // If we don't see '(' then this was actually an async method.
      // Async methods cannot have a newline between 'async' and the name.
      // These can be either Async or AsyncGenerator, so check for that.
      special = checkAndEat(TokenKind::star) ? SpecialKind::AsyncGenerator
                                             : SpecialKind::Async;
    } else {
      prop = setLocation(
          range,
          range,
          new (context_) ESTree::IdentifierNode(asyncIdent_, nullptr, false));
      doParsePropertyName = false;
    }
  } else if (checkAndEat(TokenKind::star)) {
    special = SpecialKind::Generator;
  } else if (isStatic && checkAndEat(TokenKind::l_brace)) {
    // This is a static block.
    // ES14.0 15.7
    // ClassStaticBlock :
    //   static { ClassStaticBlockBody }
    //          ^
    if (!decorators.empty()) {
      error(
          decorators.front().getSourceRange(),
          "a static block can't have a decorator");
    }
    // Unlike other members with `declare`, its code would run.
    bool hasModifier = declare;
#if HERMES_PARSE_TS
    if (context_.getParseTS()) {
      auto *modifiers = llvh::cast<ESTree::TSModifiersNode>(tsModifiers);
      hasModifier |= modifiers->_accessibility || modifiers->_readonly ||
          modifiers->_override || modifiers->_abstract;
    }
#endif
    if (hasModifier)
      error(startRange, "a static block can't have modifiers");
    SMLoc braceLoc = tok_->getStartLoc();
    ESTree::NodeList body;

    {
      // ClassStaticBlockStatementList :
      //   StatementList[~Yield, +Await, ~Return]opt
      //   ^
      SaveFunctionState saveFunctionState{this};
      llvh::SaveAndRestore oldParamYield{paramYield_, false};
      llvh::SaveAndRestore oldParamAwait{paramAwait_, true};
      if (!parseStatementList(
              Param{},
              TokenKind::r_brace,
              /* parseDirectives */ false,
              AllowImportExport::No,
              body)) {
        return None;
      }
    }
    if (!eat(
            TokenKind::r_brace,
            JSLexer::GrammarContext::AllowRegExp,
            "at end of static block",
            "static block starts here",
            braceLoc))
      return None;

    return setLocation(
        startRange,
        getPrevTokenEndLoc(),
        new (context_) ESTree::StaticBlockNode(std::move(body)));
  } else if (isStatic && staticIsPropertyName()) {
    // This is the name of the property/method.
    // We've already parsed 'static', but it must be used as the
    // PropertyName and not as an indicator for a static function.
    prop = setLocation(
        staticRange,
        staticRange,
        new (context_) ESTree::IdentifierNode(staticIdent_, nullptr, false));
    isStatic = false;
    doParsePropertyName = false;
  }

  ESTree::Node *variance = nullptr;
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(TokenKind::plus, TokenKind::minus)) {
    variance = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::VarianceNode(
            check(TokenKind::plus) ? plusIdent_ : minusIdent_));
    advance(JSLexer::GrammarContext::Type);
  } else if (
      context_.getParseFlow() && checkN(readonlyIdent_, writeonlyIdent_) &&
      canFollowVarianceKeywordFlow(lexer_.lookahead1(llvh::None))) {
    variance = setLocation(
        tok_, tok_, new (context_) ESTree::VarianceNode(tok_->getIdentifier()));
    advance(JSLexer::GrammarContext::Type);
  }
#endif

  bool computed = false;
  if (doParsePropertyName) {
    if (check(TokenKind::private_identifier)) {
      isPrivate = true;
      prop = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::IdentifierNode(
              tok_->getPrivateIdentifier(), nullptr, false));
      advance();
    } else {
      computed = check(TokenKind::l_square);
      auto optProp = parsePropertyName();
      if (!optProp)
        return None;
      prop = *optProp;
    }
  }

  // The key is a part of the code around the class, but the rest is a method or
  // the initializer of a field, which has its own state.
  SaveFunctionState saveFunctionState{this};

  // Store the propName for comparisons, used for SyntaxErrors.
  UniqueString *propName = nullptr;
  if (auto *id = dyn_cast<ESTree::IdentifierNode>(prop)) {
    propName = id->_name;
  } else if (auto *str = dyn_cast<ESTree::StringLiteralNode>(prop)) {
    propName = str->_value;
  }

#if HERMES_PARSE_TS
  bool isTSAbstract = false;
  if (tsModifiers) {
    auto *modifiers = llvh::cast<ESTree::TSModifiersNode>(tsModifiers);
    isTSAbstract = modifiers->_abstract;
    if (isPrivate) {
      if (modifiers->_accessibility) {
        error(
            startRange,
            "An accessibility modifier cannot be used with a private identifier");
      } else if (isTSAbstract || declare) {
        error(
            startRange,
            "'abstract' and 'declare' cannot be used with a private identifier");
      }
    }
  }
#endif

  bool isConstructor =
      !isStatic && !computed && propName && propName->str() == "constructor";

#if HERMES_PARSE_TS
  // `constructor` must be followed by its parameters.
  bool isConstructorName = !computed && !isPrivate &&
      propName == constructorIdent_ && llvh::isa<ESTree::IdentifierNode>(prop);
  if (special != SpecialKind::Get && special != SpecialKind::Set &&
      !isConstructorName && check(TokenKind::question) &&
      context_.getParseTS()) {
    optional = true;
    advance();
  }
#endif

  if (special == SpecialKind::None &&
      !check(TokenKind::less, TokenKind::l_paren)) {
    // Parse a class property, because this can't be a method definition.
    // Attempt ASI after the fact, and continue on, letting the next iteration
    // error if it wasn't actually a class property.
    // FieldDefinition ;
    //                 ^
    ESTree::Node *typeAnnotation = nullptr;
#if HERMES_PARSE_TS
    if (!optional && check(TokenKind::exclaim) && context_.getParseTS() &&
        !lexer_.isNewLineBeforeCurrentToken()) {
      // x!: T
      llvh::cast<ESTree::TSModifiersNode>(tsModifiers)->_definite = true;
      advance();
    }
#endif
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (context_.getParseTypes() && check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      auto optType = parseTypeAnnotation(annotStart);
      if (!optType)
        return None;
      typeAnnotation = *optType;
    }
#endif
    ESTree::Node *value = nullptr;
    if (checkAndEat(TokenKind::equal)) {
      // ClassElementName Initializer[opt]
      //                  ^
      // NOTE: This is technically non-compliant, but having yield/await in the
      // field initializer doesn't make sense.
      // See https://github.com/tc39/ecma262/issues/3333
      // Do [~Yield, +Await, ~Return] as suggested and error in resolution.
      llvh::SaveAndRestore<bool> saveParamYield{paramYield_, false};
      llvh::SaveAndRestore<bool> saveParamAwait{paramAwait_, true};
      auto optValue = parseAssignmentExpression();
      if (!optValue)
        return None;
      value = *optValue;
      if (declare && !context_.getParseTS()) {
        error(startRange, "Invalid 'declare' with initializer");
      }
#if HERMES_PARSE_TS
      if (isTSAbstract) {
        error(
            value->getSourceRange(),
            "an abstract property can't have an initializer");
      }
#endif
    }
    // ASI is allowed for separating class elements.
    if (!eatSemi(true) && (!typeAnnotation || context_.getParseTS())) {
      errorExpected(
          TokenKind::semi,
          "after class property",
          "start of class property",
          startRange.Start);
      return None;
    }
    if (isPrivate) {
      if (llvh::cast<ESTree::IdentifierNode>(prop)->_name ==
          constructorIdent_) {
        error(prop->getSourceRange(), "Private names cannot be '#constructor'");
      }
      return setLocation(
          startRange,
          getPrevTokenEndLoc(),
          new (context_) ESTree::ClassPrivatePropertyNode(
              prop,
              value,
              isStatic,
              std::move(decorators),
              declare,
              optional,
              variance,
              typeAnnotation,
              tsModifiers));
    }
    if (isStatic && !computed && propName == prototypeIdent_) {
      error(
          prop->getSourceRange(),
          "Static class properties cannot be named 'prototype'");
    }
    return setLocation(
        startRange,
        getPrevTokenEndLoc(),
        new (context_) ESTree::ClassPropertyNode(
            prop,
            value,
            computed,
            isStatic,
            std::move(decorators),
            declare,
            optional,
            variance,
            typeAnnotation,
            tsModifiers));
  }

  if (declare) {
    error(startRange, "Invalid 'declare' in class method");
  }

  SMLoc funcExprStartLoc = tok_->getStartLoc();

  ESTree::Node *typeParams = nullptr;
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(TokenKind::less)) {
    auto optTypeParams = parseTypeParamsFlow();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }
#endif
#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(TokenKind::less)) {
    auto optTypeParams = parseTSTypeParameters();
    if (!optTypeParams)
      return None;
    typeParams = *optTypeParams;
  }
#endif

  // (
  if (!need(
          TokenKind::l_paren,
          "in method definition",
          "start of method definition",
          startLoc))
    return None;
  ESTree::NodeList args{};

  llvh::SaveAndRestore<bool> saveArgsAndBodyParamYield(
      paramYield_,
      special == SpecialKind::Generator ||
          special == SpecialKind::AsyncGenerator);

  llvh::SaveAndRestore<bool> saveArgsAndBodyParamAwait(
      paramAwait_,
      special == SpecialKind::Async || special == SpecialKind::AsyncGenerator);

  if (!parseFormalParameters(Param{}, args, saveArgsAndBodyParamAwait.get()))
    return None;

  ESTree::Node *returnType = nullptr;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if (context_.getParseTypes() && check(TokenKind::colon)) {
    SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
    auto optRet = parseReturnTypeAnnotation(annotStart);
    if (!optRet)
      return None;
    returnType = *optRet;
  }
#endif

  // The FunctionExpression or, without a body, the TSDeclareFunction.
  ESTree::Node *func = nullptr;
  ESTree::NodeList *params = nullptr;
#if HERMES_PARSE_TS
  if (!check(TokenKind::l_brace) && context_.getParseTS() &&
      eatSemi(/* optional */ true)) {
    auto *declareFunc = setLocation(
        funcExprStartLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::TSDeclareFunctionNode(
            nullptr,
            std::move(args),
            typeParams,
            returnType,
            special == SpecialKind::Generator ||
                special == SpecialKind::AsyncGenerator,
            special == SpecialKind::Async ||
                special == SpecialKind::AsyncGenerator));
    func = declareFunc;
    params = &declareFunc->_params;
  }
#endif
  if (!func) {
    if (!need(
            TokenKind::l_brace,
            "in method definition",
            "start of method definition",
            startLoc))
      return None;

    auto optBody = parseFunctionBody(
        ParamReturn,
        eagerly,
        saveArgsAndBodyParamYield.get(),
        saveArgsAndBodyParamAwait.get(),
        JSLexer::AllowRegExp,
        true);
    if (!optBody)
      return None;

    auto *funcExpr = setLocation(
        funcExprStartLoc,
        optBody.getValue(),
        new (context_) ESTree::FunctionExpressionNode(
            nullptr,
            std::move(args),
            optBody.getValue(),
            typeParams,
            returnType,
            /* predicate */ nullptr,
            special == SpecialKind::Generator ||
                special == SpecialKind::AsyncGenerator,
            special == SpecialKind::Async ||
                special == SpecialKind::AsyncGenerator));
    assert(
        isStrictMode() && "parseClassElement should only be used for classes");
    funcExpr->isMethodDefinition = true;
    func = funcExpr;
    params = &funcExpr->_params;
#if HERMES_PARSE_TS
    if (isTSAbstract)
      error(startRange, "an abstract method can't have a body");
#endif
  }

  if (special == SpecialKind::Get && params->size() != 0) {
    error(
        {startLoc, func->getEndLoc()},
        Twine("getter method must no one formal arguments, found ") +
            Twine(params->size()));
  }

  if (special == SpecialKind::Set && params->size() != 1) {
    error(
        {startLoc, func->getEndLoc()},
        Twine("setter method must have exactly one formal argument, found ") +
            Twine(params->size()));
  } else if (special == SpecialKind::Set) {
    ESTree::Node *param = &params->front();
#if HERMES_PARSE_TS
    if (auto *decorated = dyn_cast<ESTree::TSDecoratedParameterNode>(param))
      param = decorated->_parameter;
    // StripTS removes `this`, and then no parameter would be left.
    auto *ident = dyn_cast<ESTree::IdentifierNode>(param);
    if (context_.getParseTS() && ident && ident->_name == thisIdent_) {
      error(
          param->getSourceRange(),
          "a setter must have another parameter than 'this'");
    }
#endif
    if (isa<ESTree::RestElementNode>(param)) {
      error(
          param->getSourceRange(),
          "the parameter of a setter can't be a rest parameter");
    }
  }

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if ((special == SpecialKind::Get || special == SpecialKind::Set) &&
      typeParams != nullptr) {
    error(
        {startLoc, func->getEndLoc()},
        "accessor method may not have type parameters");
  }
#endif

  if (isStatic && !isPrivate && !computed && propName == prototypeIdent_) {
    // ClassElement : static MethodDefinition
    // It is a Syntax Error if PropName of MethodDefinition is "prototype".
    error({startLoc, func->getEndLoc()}, "prototype method must not be static");
    return None;
  }

  if (isPrivate && propName == constructorIdent_) {
    // ClassElementName : PrivateIdentifier
    // It is a Syntax Error if the StringValue of PrivateIdentifier is
    // "#constructor".
    error(
        {startLoc, func->getEndLoc()},
        "constructor method must not be private");
    return None;
  }

  UniqueString *kind = methodIdent_;
  if (isConstructor) {
    if (special != SpecialKind::None) {
      // It is a Syntax Error if PropName of MethodDefinition is "constructor"
      // and SpecialMethod of MethodDefinition is true.
      // TODO: Account for generator methods in SpecialMethod here.
      error(
          {startLoc, func->getEndLoc()},
          "constructor method must not be a getter or setter");
      return None;
    }
    kind = constructorIdent_;
  } else if (special == SpecialKind::Get) {
    kind = getIdent_;
  } else if (special == SpecialKind::Set) {
    kind = setIdent_;
  }

  if (isPrivate) {
    prop =
        setLocation(prop, prop, new (context_) ESTree::PrivateNameNode(prop));
  }

  if (variance) {
    error(variance->getSourceRange(), "Unexpected variance sigil");
  }

#if HERMES_PARSE_TS
  if (llvh::isa<ESTree::TSDeclareFunctionNode>(func)) {
    return setLocation(
        startRange,
        func,
        new (context_) ESTree::TSDeclareMethodNode(
            prop,
            func,
            kind,
            computed,
            isStatic,
            optional,
            std::move(decorators),
            tsModifiers));
  }
#endif

  return setLocation(
      startRange,
      func,
      new (context_) ESTree::MethodDefinitionNode(
          prop, func, kind, computed, isStatic, std::move(decorators)));
}

bool JSParserImpl::reparseArrowParameters(
    ESTree::Node *node,
    bool hasNewLine,
    ESTree::NodeList &paramList,
    bool &isAsync) {
  // Empty argument list "()".
  if (node->getParens() == 0 && isa<ESTree::CoverEmptyArgsNode>(node))
    return true;

  // A single identifier without parens.
  if (node->getParens() == 0 && isa<ESTree::IdentifierNode>(node)) {
    paramList.push_back(*node);
    checkReparsedIdentifier(cast<ESTree::IdentifierNode>(node));
    return true;
  }

  ESTree::NodeList nodeList{};

  if (auto *callNode = dyn_cast<ESTree::CallExpressionNode>(node)) {
    // Async function parameters look like call expressions. For example:
    // async(x,y)
    // It must have no surrounding parens and the name must be 'async'.
    // It must also not already be `async`, because the CallExpression
    // determines whether it is `async`.
    // It must not have a newline between 'async' and the parameters.
    // Set `isAsync = true` to indicate that this was async.
    auto *callee = dyn_cast<ESTree::IdentifierNode>(callNode->_callee);
    if (!isAsync && callNode->getParens() == 0 && callee &&
        callee->_name == asyncIdent_ && callee->getParens() == 0 &&
        isUnescaped(callee->_name, callee->getSourceRange()) && !hasNewLine &&
        !callNode->_typeArguments) {
      nodeList = std::move(callNode->_arguments);
      isAsync = true;
    } else {
      error(node->getSourceRange(), "invalid arrow function parameter list");
      return false;
    }
  } else {
    if (node->getParens() != 1) {
      error(node->getSourceRange(), "invalid arrow function parameter list");
      return false;
    }

    if (auto *seqNode = dyn_cast<ESTree::SequenceExpressionNode>(node)) {
      nodeList = std::move(seqNode->_expressions);
    } else {
      node->clearParens();
      nodeList.push_back(*node);
    }
  }

  llvh::SaveAndRestore<bool> oldParamAwait(paramAwait_, paramAwait_ || isAsync);

  // If the node has 0 parentheses, return true, otherwise print an error and
  // return false.
  auto checkParens = [this](ESTree::Node *n) {
    if (n->getParens() == 0)
      return true;

    error(n->getSourceRange(), "parentheses are not allowed around parameters");
    return false;
  };

  for (auto it = nodeList.begin(), e = nodeList.end(); it != e;) {
    auto *expr = &*it;
    it = nodeList.erase(it);

    if (!checkParens(expr))
      continue;

    if (auto *CRE = dyn_cast<ESTree::CoverRestElementNode>(expr)) {
      if (it != e)
        error(expr->getSourceRange(), "rest parameter must be last");
      else {
        // It was parsed before it was known that `await` is reserved.
        checkBindingPattern(CRE->_rest);
        paramList.push_back(*CRE->_rest);
      }
      continue;
    }

    if (auto *spread = dyn_cast<ESTree::SpreadElementNode>(expr)) {
      // async arrow heads are initially parsed as CallExpression,
      // which means that Rest elements are parsed as SpreadElement.
      if (it != e) {
        error(expr->getSourceRange(), "rest parameter must be last");
        continue;
      }
      // The argument may be a pattern, e.g. `async (...[a, b]) => {}`.
      auto optRest = reparseAssignmentPattern(spread->_argument, true);
      if (!optRest)
        return false;
      paramList.push_back(*setLocation(
          spread, spread, new (context_) ESTree::RestElementNode(*optRest)));
      continue;
    }

    if (isa<ESTree::CoverTrailingCommaNode>(expr)) {
      assert(
          it == e &&
          "CoverTrailingCommaNode should have been only parsed last");
      // Just skip it.
      continue;
    }

    ESTree::AssignmentExpressionNode *asn = nullptr;
    ESTree::Node *init = nullptr;

    // If we encounter an initializer, unpack it.
    if ((asn = dyn_cast<ESTree::AssignmentExpressionNode>(expr))) {
      if (asn->_operator == getTokenIdent(TokenKind::equal)) {
        expr = asn->_left;
        init = asn->_right;

        if (!checkParens(expr))
          continue;
      }
    }

    auto optParam = reparseAssignmentPattern(expr, true);
    if (!optParam)
      continue;
    expr = *optParam;

    if (init) {
      expr = setLocation(
          asn, asn, new (context_) ESTree::AssignmentPatternNode(expr, init));
    }

    paramList.push_back(*expr);
  }

  return true;
}

Optional<ESTree::Node *> JSParserImpl::parseArrowFunctionExpression(
    Param param,
    bool forceEagerly,
    ESTree::Node *leftExpr,
    bool hasNewLine,
    ESTree::Node *typeParams,
    ESTree::Node *returnType,
    ESTree::Node *predicate,
    SMLoc startLoc,
    AllowTypedArrowFunction allowTypedArrowFunction,
    bool forceAsync) {
  // ArrowFunction : ArrowParameters [no line terminator] => ConciseBody.
  assert(
      check(TokenKind::equalgreater) && !lexer_.isNewLineBeforeCurrentToken() &&
      "ArrowFunctionExpression expects [no new line] '=>'");

  llvh::SaveAndRestore<bool> argsParamAwait(paramAwait_, forceAsync);

  if (!eat(
          TokenKind::equalgreater,
          JSLexer::GrammarContext::AllowRegExp,
          "in arrow function expression",
          "start of arrow function",
          startLoc))
    return None;

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  // Under BeforeColon and ValidParams, it can turn out not to be an arrow
  // function, unless the parameters can't be anything else. After `async` they
  // can be arguments: `async(x, ...y)`.
  const bool canReject = returnType &&
      canRejectTypedArrow(allowTypedArrowFunction) &&
      (forceAsync || !isCoverOnlyExpression(leftExpr));
  bool mustPrecedeColon = false;
  if (LLVM_UNLIKELY(
          allowTypedArrowFunction == AllowTypedArrowFunction::BeforeColon)) {
    // In the body of a function that TypeScript recognizes by its parameters,
    // it accepts return types without a ':' after them.
    if (!typeParams && startsLikeArrowParameters(leftExpr))
      allowTypedArrowFunction = AllowTypedArrowFunction::ValidParams;
    else
      mustPrecedeColon = canReject;
  }
#endif

  bool isAsync = forceAsync;
  ESTree::NodeList paramList;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  {
    CollectMessagesRAII paramCollect{&sm_, /* discardMessages */ false};
    bool ok = reparseArrowParameters(leftExpr, hasNewLine, paramList, isAsync);
    bool hasParamErr = paramCollect.hasErrors();
    if (!ok || hasParamErr) {
      if (canReject)
        return nullptr;
      ++arrowParamErrorCount_;
    }
    if ((returnType || predicate) &&
        allowTypedArrowFunction != AllowTypedArrowFunction::Yes) {
      if (!ok || hasParamErr) {
        ++speculativeParamErrorCount_;
        return None;
      }
    } else if (!ok) {
      return None;
    }
  }
#else
  if (!reparseArrowParameters(leftExpr, hasNewLine, paramList, isAsync)) {
    return None;
  }
#endif

  SaveFunctionState saveFunctionState{this, /* arrow */ true};

  ESTree::Node *body;
  bool expression;

  llvh::SaveAndRestore<bool> oldParamYield(paramYield_, false);
  llvh::SaveAndRestore<bool> bodyParamAwait(paramAwait_, isAsync);
  if (check(TokenKind::l_brace)) {
    // No operator can follow the '}'.
    auto optBody = parseFunctionBody(
        Param{},
        forceEagerly,
        oldParamYield.get(),
        argsParamAwait.get(),
        JSLexer::AllowRegExp,
        true);
    if (!optBody)
      return None;
    body = *optBody;
    expression = false;

    // Uses in the parameters count too, so this isn't known in
    // parseFunctionBody(). At the start itself, it is a parameter.
    if (pass_ == PreParse && lastArgumentsLoc_.isValid() &&
        lastArgumentsLoc_.getPointer() > startLoc.getPointer())
      preParsed_->functionInfo[body->getStartLoc()].mayUseOuterArguments = true;
  } else {
    // It's possible to recurse onto parseAssignmentExpression directly
    // and get stuck without a depth check if we don't have one here.
    CHECK_RECURSION;
    auto optConcise = parseAssignmentExpression(
        param.get(ParamIn),
        true,
        allowTypedArrowFunction,
        CoverTypedParameters::No,
        nullptr);
    if (!optConcise)
      return None;
    body = *optConcise;
    expression = true;
  }

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  if (mustPrecedeColon && !check(TokenKind::colon))
    return nullptr;
#endif

  auto *arrow = setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ArrowFunctionExpressionNode(
          std::move(paramList),
          body,
          typeParams,
          returnType,
          predicate,
          expression,
          isAsync));

  return arrow;
}

void JSParserImpl::checkBindingPattern(ESTree::Node *node) {
  if (auto *array = dyn_cast<ESTree::ArrayPatternNode>(node)) {
    for (ESTree::Node &element : array->_elements)
      checkBindingPattern(&element);
  } else if (auto *object = dyn_cast<ESTree::ObjectPatternNode>(node)) {
    for (ESTree::Node &property : object->_properties)
      checkBindingPattern(&property);
  } else if (auto *property = dyn_cast<ESTree::PropertyNode>(node)) {
    checkBindingPattern(property->_value);
  } else if (auto *rest = dyn_cast<ESTree::RestElementNode>(node)) {
    checkBindingPattern(rest->_argument);
  } else if (auto *assignment = dyn_cast<ESTree::AssignmentPatternNode>(node)) {
    checkBindingPattern(assignment->_left);
  } else if (isa<ESTree::IdentifierNode>(node) && !node->getParens()) {
    checkReparsedIdentifier(cast<ESTree::IdentifierNode>(node));
  } else if (!isa<ESTree::EmptyNode>(node)) {
    error(node->getSourceRange(), "identifier or pattern expected");
  }
}

Optional<ESTree::Node *> JSParserImpl::reparseAssignmentPattern(
    ESTree::Node *node,
    bool inDecl) {
  if (!node->getParens()) {
    if (auto *AEN = dyn_cast<ESTree::ArrayExpressionNode>(node)) {
      return reparseArrayAsignmentPattern(AEN, inDecl);
    }
    if (auto *OEN = dyn_cast<ESTree::ObjectExpressionNode>(node)) {
      return reparseObjectAssignmentPattern(OEN, inDecl);
    }
    if (auto *ident = dyn_cast<ESTree::IdentifierNode>(node)) {
      // Validate in this function to avoid validating in each branch of
      // the conditions within the other reparse functions.
      checkReparsedIdentifier(ident);
      return node;
    }
    if (isa<ESTree::PatternNode>(node)) {
      // `[x] = y` has been converted to an assignment pattern already.
      if (inDecl)
        checkBindingPattern(node);
      return node;
    }
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (auto *cover = dyn_cast<ESTree::CoverTypedIdentifierNode>(node)) {
      auto optAssn = reparseAssignmentPattern(cover->_left, inDecl);
      // type may be nullptr, but the patterns may have null typeAnnotation.
      auto *type = cover->_right;
      if (!optAssn)
        return None;
      if (auto *apn = dyn_cast<ESTree::ArrayPatternNode>(*optAssn)) {
        apn->_typeAnnotation = type;
        return setLocation(cover, cover, apn);
      }
      if (auto *opn = dyn_cast<ESTree::ObjectPatternNode>(*optAssn)) {
        opn->_typeAnnotation = type;
        return setLocation(cover, cover, opn);
      }
      if (auto *id = dyn_cast<ESTree::IdentifierNode>(*optAssn)) {
        id->_typeAnnotation = type;
        id->_optional = cover->_optional;
        return setLocation(cover, cover, id);
      }
    }
#endif
#if HERMES_PARSE_FLOW
    if (auto *typecast = dyn_cast<ESTree::TypeCastExpressionNode>(node)) {
      auto optAssn = reparseAssignmentPattern(typecast->_expression, inDecl);
      auto *type = typecast->_typeAnnotation;
      if (!optAssn)
        return None;
      if (auto *apn = dyn_cast<ESTree::ArrayPatternNode>(*optAssn)) {
        apn->_typeAnnotation = type;
        return setLocation(apn, type, apn);
      }
      if (auto *opn = dyn_cast<ESTree::ObjectPatternNode>(*optAssn)) {
        opn->_typeAnnotation = type;
        return setLocation(opn, type, opn);
      }
      if (auto *id = dyn_cast<ESTree::IdentifierNode>(*optAssn)) {
        id->_typeAnnotation = type;
        return setLocation(id, type, id);
      }
    }
#endif
  }

  if (inDecl) {
    error(node->getSourceRange(), "identifier or pattern expected");
    return None;
  }

  return node;
}

Optional<ESTree::Node *> JSParserImpl::reparsePatternElement(
    ESTree::Node *node,
    bool inDecl) {
#if HERMES_PARSE_TS
  if (LLVM_UNLIKELY(isa<ESTree::CoverTypedIdentifierNode>(node)) &&
      context_.getParseTS()) {
    error(
        node->getSourceRange(),
        "an element of a pattern can't have a type or a '?'");
    return None;
  }
#endif
  return reparseAssignmentPattern(node, inDecl);
}

Optional<ESTree::Node *> JSParserImpl::reparseArrayAsignmentPattern(
    ESTree::ArrayExpressionNode *AEN,
    bool inDecl) {
  ESTree::NodeList elements{};

  for (auto it = AEN->_elements.begin(), e = AEN->_elements.end(); it != e;) {
    ESTree::Node *elem = &*it++;
    AEN->_elements.remove(*elem);

    // Every element in the array assignment pattern is optional,
    // because we can parse the Elision production.
    if (isa<ESTree::EmptyNode>(elem)) {
      elements.push_back(*elem);
      continue;
    }

    if (auto *spread = dyn_cast<ESTree::SpreadElementNode>(elem)) {
      if (it != e || AEN->_trailingComma) {
        error(spread->getSourceRange(), "rest element must be last");
        continue;
      }

      auto optSubPattern = reparsePatternElement(spread->_argument, inDecl);
      if (!optSubPattern)
        continue;
      elem = setLocation(
          spread,
          spread,
          new (context_) ESTree::RestElementNode(*optSubPattern));
    } else {
      ESTree::AssignmentExpressionNode *asn = nullptr;
      ESTree::Node *init = nullptr;

      // If we encounter an initializer, unpack it.
      if (!elem->getParens()) {
        if ((asn = dyn_cast<ESTree::AssignmentExpressionNode>(elem))) {
          if (asn->_operator == getTokenIdent(TokenKind::equal)) {
            elem = asn->_left;
            init = asn->_right;
          }
        }
      }

      // Reparse {...} or [...]
      auto optSubPattern = reparsePatternElement(elem, inDecl);
      if (!optSubPattern)
        continue;
      elem = *optSubPattern;

      if (init) {
        elem = setLocation(
            asn, asn, new (context_) ESTree::AssignmentPatternNode(elem, init));
      }
    }

    elements.push_back(*elem);
  }

  return setLocation(
      AEN->getStartLoc(),
      AEN->getEndLoc(),
      new (context_) ESTree::ArrayPatternNode(std::move(elements), nullptr));
}

Optional<ESTree::Node *> JSParserImpl::reparseObjectAssignmentPattern(
    ESTree::ObjectExpressionNode *OEN,
    bool inDecl) {
  ESTree::NodeList elements{};

  for (auto it = OEN->_properties.begin(), e = OEN->_properties.end();
       it != e;) {
    auto *node = &*it++;
    OEN->_properties.remove(*node);

    if (auto *spread = dyn_cast<ESTree::SpreadElementNode>(node)) {
      if (it != e || spread->hasTrailingComma) {
        error(spread->getSourceRange(), "rest property must be last");
        continue;
      }

      // NOTE: the spec says that AssignmentRestProperty cannot be another
      // pattern (see
      // https://www.ecma-international.org/ecma-262/9.0/index.html#sec-destructuring-assignment-static-semantics-early-errors)
      // even though it would be logical.
#if 0
      auto optSubPattern = reparseAssignmentPattern(spread->_argument, inDecl);
      if (!optSubPattern)
        continue;
      node = *optSubPattern;
#else
      node = spread->_argument;
      ESTree::Node *target = node;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      // {...x: T}
      if (auto *cover = dyn_cast<ESTree::CoverTypedIdentifierNode>(node)) {
        if (context_.getParseTS()) {
          // This reports the type.
          reparsePatternElement(node, inDecl);
          continue;
        }
        target = cover->_left;
      }
#endif
      if (isa<ESTree::IdentifierNode>(target) && !target->getParens() &&
          !node->getParens()) {
        auto optIdent = reparseAssignmentPattern(node, inDecl);
        if (!optIdent)
          continue;
        node = *optIdent;
      } else if (inDecl) {
        error(node->getSourceRange(), "identifier expected in parameter list");
        continue;
      }
#endif
      node = setLocation(
          spread, spread, new (context_) ESTree::RestElementNode(node));
    } else {
      auto *propNode = cast<ESTree::PropertyNode>(node);

      if (propNode->_kind != initIdent_) {
        error(
            SourceErrorManager::combineIntoRange(
                propNode->getStartLoc(), propNode->_key->getStartLoc()),
            "invalid destructuring target");
        continue;
      }

      ESTree::Node *value = propNode->_value;
      ESTree::Node *init = nullptr;
      SMLoc endLoc = value->getEndLoc();

      // If we encounter an initializer, unpack it.
      if (auto *asn = dyn_cast<ESTree::AssignmentExpressionNode>(value)) {
        if (asn->_operator == getTokenIdent(TokenKind::equal) &&
            !asn->getParens()) {
          value = asn->_left;
          init = asn->_right;
        }
      } else if (
          auto *coverInitializer =
              dyn_cast<ESTree::CoverInitializerNode>(value)) {
        assert(
            isa<ESTree::IdentifierNode>(propNode->_key) &&
            "CoverInitializedName must start with an identifier");
        // Clone the key.
        auto *ident = cast<ESTree::IdentifierNode>(propNode->_key);
        value = new (context_) ESTree::IdentifierNode(
            ident->_name, ident->_typeAnnotation, ident->_optional);
        value->copyLocationFrom(propNode->_key);

        init = coverInitializer->_init;
      }

      // Reparse {...} or [...]
      auto optSubPattern = reparsePatternElement(value, inDecl);
      if (!optSubPattern)
        continue;
      value = *optSubPattern;

      // If we have an initializer, create an AssignmentPattern.
      if (init) {
        value = setLocation(
            value,
            endLoc,
            new (context_) ESTree::AssignmentPatternNode(value, init));
      }

      propNode->_value = value;
    }

    elements.push_back(*node);
  }

  auto *OP =
      new (context_) ESTree::ObjectPatternNode(std::move(elements), nullptr);
  OP->copyLocationFrom(OEN);
  return OP;
}

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
Optional<ESTree::Node *> JSParserImpl::tryParseTypedArrowFunction(
    Param param,
    bool forceEagerly,
    AllowTypedArrowFunction allowTypedArrowFunction,
    bool mustMatch,
    bool &matched) {
  matched = false;
  assert(context_.getParseTypes());
  const bool isAsync = checkUnescaped(asyncIdent_);
  assert(isAsync || (context_.getParseTS() && check(TokenKind::less)));
  JSLexer::SavePoint savePoint{&lexer_};
  SMLoc start = tok_->getStartLoc();

  ESTree::Node *leftExpr = nullptr;
  bool hasNewLine = false;
  ESTree::Node *typeParams = nullptr;
  ESTree::Node *returnType = nullptr;
  ESTree::Node *predicate = nullptr;
  {
    // Construct the collector before advancing past 'async' so a lexer error on
    // the next token is not emitted twice if the probe rolls back.
    uint64_t headerSavedRecHits = recursionLimitHitCount_;
    CollectMessagesRAII collect{&sm_, /* discardMessages */ true};
    // Return from a probe that hit the recursion limit, and report that.
    auto failAtLimit = [&]() -> Optional<ESTree::Node *> {
      collect.setDiscardMessages(false);
      matched = true;
      return None;
    };
    // Return from a failed probe. If it can only be an arrow function, report
    // the errors, or that \p expected is missing if there are none.
    auto fail = [&](TokenKind expected) -> Optional<ESTree::Node *> {
      if (mustMatch) {
        if (!collect.hasErrors()) {
          errorExpected(
              expected, "in arrow function", "start of arrow function", start);
        }
        collect.setDiscardMessages(false);
        matched = true;
      } else {
        savePoint.restore();
        recursionLimitHitCount_ = headerSavedRecHits;
      }
      return None;
    };

    if (isAsync)
      advance();
#if HERMES_PARSE_TS
    if (context_.getParseTS() && context_.getParseJSX() &&
        check(TokenKind::less)) {
      // In a file with JSX, TypeScript recognizes the function by its type
      // parameters. `async<T>(x)` is always a call. Without `async`, the caller
      // has checked them.
      if (isAsync && checkTSTypeParameters() != IsTSTypeParameters::Yes)
        return fail(TokenKind::greater);
      if (canRejectTypedArrow(allowTypedArrowFunction))
        allowTypedArrowFunction = AllowTypedArrowFunction::ValidParams;
    }
#endif
    if (check(TokenKind::less)) {
      auto optTypeParams = parseTypeParameters();
      if (!optTypeParams) {
        // TypeScript types can contain expressions, so parsing them again at
        // every level would take exponential time.
        if (context_.getParseTS() &&
            recursionLimitHitCount_ != headerSavedRecHits)
          return failAtLimit();
        return fail(TokenKind::greater);
      }
      typeParams = *optTypeParams;
    }

    if (!check(TokenKind::l_paren))
      return fail(TokenKind::l_paren);

    hasNewLine = lexer_.isNewLineBeforeCurrentToken();
    auto optLeftExpr =
        parseConditionalExpression(param, CoverTypedParameters::Yes);
    if (!optLeftExpr) {
      if (recursionLimitHitCount_ != headerSavedRecHits)
        return failAtLimit();
      return fail(TokenKind::r_paren);
    }
    leftExpr = *optLeftExpr;
    if (leftExpr->getParens() == 0 &&
        !llvh::isa<ESTree::CoverEmptyArgsNode>(leftExpr)) {
      return fail(TokenKind::equalgreater);
    }

    const char *colonPtr = nullptr;
    if (canParseTypedArrowColon(allowTypedArrowFunction, isAsync) &&
        check(TokenKind::colon)) {
      SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
      colonPtr = annotStart.getPointer();
      // Only Flow has predicates without a type.
      auto checkPredicate = [this]() {
#if HERMES_PARSE_FLOW
        return context_.getParseFlow() && check(checksIdent_);
#else
        return false;
#endif
      };
      if (!checkPredicate()) {
        auto optType =
            parseReturnTypeAnnotation(annotStart, AllowAnonFunctionType::No);
        if (!optType) {
          // Otherwise, the ':' can also belong to a conditional or a `case`.
          if (context_.getParseTS() &&
              allowTypedArrowFunction == AllowTypedArrowFunction::Yes &&
              recursionLimitHitCount_ != headerSavedRecHits)
            return failAtLimit();
          return fail(TokenKind::equalgreater);
        }
        returnType = *optType;
      }
#if HERMES_PARSE_FLOW
      if (checkPredicate()) {
        auto optPredicate = parsePredicateFlow();
        if (!optPredicate)
          return fail(TokenKind::equalgreater);
        predicate = *optPredicate;
      }
#endif
    }

    if (!check(TokenKind::equalgreater) ||
        lexer_.isNewLineBeforeCurrentToken()) {
      return fail(TokenKind::equalgreater);
    }

    if (colonPtr &&
        allowTypedArrowFunction == AllowTypedArrowFunction::Speculative) {
      recordSpeculativeColon(colonPtr, isAsync);
    }

    if (colonPtr && canRejectTypedArrow(allowTypedArrowFunction)) {
      auto optArrow = parseRejectableTypedArrow(colonPtr, isAsync, [&]() {
        return parseArrowFunctionExpression(
            param,
            forceEagerly,
            leftExpr,
            hasNewLine,
            typeParams,
            returnType,
            predicate,
            start,
            allowTypedArrowFunction,
            /* forceAsync */ isAsync);
      });
      if (optArrow && !*optArrow)
        return fail(TokenKind::colon);
      collect.setDiscardMessages(false);
      matched = true;
      return optArrow;
    }

    collect.setDiscardMessages(false);
  }

  matched = true;
  return parseArrowFunctionExpression(
      param,
      forceEagerly,
      leftExpr,
      hasNewLine,
      typeParams,
      returnType,
      predicate,
      start,
      allowTypedArrowFunction,
      /* forceAsync */ isAsync);
}
#endif

Optional<ESTree::Node *> JSParserImpl::parseAssignmentExpression(
    Param param,
    bool forceEagerly,
    AllowTypedArrowFunction allowTypedArrowFunction,
    CoverTypedParameters coverTypedParameters,
    ESTree::Node *typeParams,
    bool allowGenericArrow) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  // Delimited subexpressions (parentheses, blocks, call arguments, array and
  // object literals, etc.) enter with AllowTypedArrowFunction::Yes. Clear any
  // enclosing colon exclusion or speculative colon tracker so neither leaks
  // across delimited boundaries.
  llvh::SaveAndRestore<const char *> resetNoColon(
      noTypedArrowAtColon_,
      allowTypedArrowFunction == AllowTypedArrowFunction::Yes
          ? nullptr
          : noTypedArrowAtColon_);
  llvh::SaveAndRestore<bool> resetReserveOuter(
      reserveOuterColon_,
      allowTypedArrowFunction == AllowTypedArrowFunction::Yes
          ? false
          : reserveOuterColon_);
  llvh::SaveAndRestore<unsigned> resetExcludeDepth(
      colonExcludeDepth_,
      allowTypedArrowFunction == AllowTypedArrowFunction::Yes
          ? 0
          : colonExcludeDepth_);
  llvh::SaveAndRestore<SpeculativeColonTracker *> resetTracker(
      speculativeColonTracker_,
      allowTypedArrowFunction == AllowTypedArrowFunction::Yes
          ? nullptr
          : speculativeColonTracker_);
#endif
  struct State {
    SMLoc leftStartLoc = {};
    Optional<ESTree::Node *> optLeftExpr = llvh::None;
    /// Whether a new line follows the `async` at the start.
    bool asyncHasNewLine = false;
    UniqueString *op = nullptr;
    SMLoc debugLoc = {};

    explicit State() {}
  };

  auto parseHelper = [this, forceEagerly](
                         State &state,
                         Param param,
                         AllowTypedArrowFunction allowTypedArrowFunction,
                         CoverTypedParameters coverTypedParameters,
                         ESTree::Node *typeParams,
                         bool allowGenericArrow) -> Optional<ESTree::Node *> {
    // Check for yield, which may be lexed as a reserved word, but only in
    // strict mode.
    if (paramYield_ && (check(TokenKind::rw_yield) || check(yieldIdent_))) {
      auto optYieldExpr =
          parseYieldExpression(param.get(ParamIn), allowTypedArrowFunction);
      if (!optYieldExpr)
        return None;
      ESTree::YieldExpressionNode *yieldExpr = *optYieldExpr;
      if (yieldExpr->_argument && !checkEndAssignmentExpression()) {
        error(tok_->getStartLoc(), "unexpected token after yield expression");
        return None;
      }
      return yieldExpr;
    }

    SMLoc startLoc = tok_->getStartLoc();
    bool forceAsync = false;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    // Keep the speculative cache alive across both the arrow header probe and
    // the fallback parse when `async(...)` or `<T>(...)` is not an arrow,
    // avoiding exponential reparsing on nested `async(async(...))`.
    bool mayProbeArrow = false;
    bool mustBeArrow = false;
#endif
    if (checkUnescaped(asyncIdent_)) {
      OptValue<TokenKind> optNext;
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      if (!checkCastOfAsync())
#endif
        optNext = lexer_.lookahead1(TokenKind::identifier);
      if (optNext.hasValue() && *optNext == TokenKind::identifier) {
        forceAsync = true;
      }
      state.asyncHasNewLine = !optNext.hasValue();
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
      mayProbeArrow = context_.getParseTypes() && optNext.hasValue() &&
          (*optNext == TokenKind::less || *optNext == TokenKind::l_paren);
#endif
    }
#if HERMES_PARSE_TS
    if (LLVM_UNLIKELY(check(TokenKind::less)) && context_.getParseTS()) {
      IsTSTypeParameters isTypeParams = checkTSTypeParameters();
      mayProbeArrow = isTypeParams != IsTSTypeParameters::No;
      mustBeArrow = isTypeParams == IsTSTypeParameters::Yes;
    }
#endif
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    SpeculativeScope arrowSpecScope{this, mayProbeArrow};
    if (mayProbeArrow) {
      auto arrowProbeKey = makeSpeculativeProbeKey(
          SpeculativeProbeKind::TypedArrowHeader,
          startLoc.getPointer(),
          param,
          CoverTypedParameters::Yes,
          allowTypedArrowFunction);
      if (!failedSpeculativeProbes_.count(arrowProbeKey)) {
        uint64_t arrowSavedRecHits = recursionLimitHitCount_;
        bool matched = false;
        auto optArrow = tryParseTypedArrowFunction(
            param, forceEagerly, allowTypedArrowFunction, mustBeArrow, matched);
        if (matched) {
          return optArrow;
        }
        if (speculativeDepth_ > 1 &&
            recursionLimitHitCount_ == arrowSavedRecHits) {
          failedSpeculativeProbes_.insert(arrowProbeKey);
        }
      }
    }
#endif

#if HERMES_PARSE_FLOW
    if (LLVM_UNLIKELY(check(TokenKind::less)) && context_.getParseFlow() &&
        allowGenericArrow && !typeParams) {
      SpeculativeScope jsxSpecScope{this, true};
      const char *lessLocPtr = tok_->getStartLoc().getPointer();
      auto jsxUseTypeParamsKey = makeSpeculativeProbeKey(
          SpeculativeProbeKind::FlowJsxLessUseTypeParams,
          lessLocPtr,
          param,
          CoverTypedParameters::No,
          allowTypedArrowFunction);
      auto jsxFailFastKey = makeSpeculativeProbeKey(
          SpeculativeProbeKind::FlowJsxLessFailFast,
          lessLocPtr,
          param,
          CoverTypedParameters::No,
          allowTypedArrowFunction);
      bool cachedUseTypeParams =
          failedSpeculativeProbes_.count(jsxUseTypeParamsKey) != 0;
      if (!cachedUseTypeParams) {
        auto recIt = flowJsxRecLimitMinDepth_.find(jsxUseTypeParamsKey);
        if (recIt != flowJsxRecLimitMinDepth_.end() &&
            recursionDepth_ >= recIt->second) {
          cachedUseTypeParams = true;
        }
      }
      bool cachedJsxFailFast = !cachedUseTypeParams &&
          failedSpeculativeProbes_.count(jsxFailFastKey) != 0;

      unsigned jsxEntryDepth = recursionDepth_;
      uint64_t savedJsxRecHits = recursionLimitHitCount_;
      JSLexer::SavePoint savePoint{&lexer_};
      CollectMessagesRAII::CollectedMessages jsxErrors;
      if (!cachedUseTypeParams) {
        // Do as the flow parser does due to JSX ambiguities.
        // First try parsing without re-entering this generic-arrow branch
        // while preserving allowTypedArrowFunction for the rest of the
        // expression (e.g. `<div/> ? (a): T => 1 : 2`).
        CollectMessagesRAII jsxCollect{&sm_, /* discardMessages */ true};
        auto optAssign = parseAssignmentExpression(
            param,
            forceEagerly,
            allowTypedArrowFunction,
            CoverTypedParameters::No,
            nullptr,
            /* allowGenericArrow */ false);
        if (optAssign) {
          // That worked, so just return it directly.
          jsxCollect.setDiscardMessages(false);
          return *optAssign;
        }
        if (cachedJsxFailFast) {
          jsxCollect.setDiscardMessages(false);
          return None;
        }
        jsxErrors = jsxCollect.takeMessages();
        savePoint.restore();
      }
      bool replayJsxFail = false;
      {
        // JSX failed; try consuming Flow type parameters followed by '('.
        // Even if the discarded JSX probe hit the recursion limit (e.g. a
        // deeply nested `{(((...)))}` inside a trailing comment treated as JSX
        // text), still try Flow type parameters before giving up.
        uint64_t savedTypeParamsRecHits = recursionLimitHitCount_;
        CollectMessagesRAII typeParamsCollect{&sm_, /* discardMessages */ true};
        auto optTypeParams = parseTypeParamsFlow();
        if (!optTypeParams &&
            recursionLimitHitCount_ != savedTypeParamsRecHits) {
          typeParamsCollect.setDiscardMessages(false);
          return None;
        }
        // Type parameters must be followed by a '(' to be meaningful.
        if (optTypeParams && check(TokenKind::l_paren)) {
          typeParamsCollect.setDiscardMessages(false);
          typeParams = *optTypeParams;
          if (!cachedUseTypeParams && speculativeDepth_ > 1) {
            if (recursionLimitHitCount_ == savedJsxRecHits) {
              failedSpeculativeProbes_.insert(jsxUseTypeParamsKey);
            } else {
              auto res = flowJsxRecLimitMinDepth_.try_emplace(
                  jsxUseTypeParamsKey, jsxEntryDepth);
              if (!res.second && jsxEntryDepth < res.first->second)
                res.first->second = jsxEntryDepth;
            }
          }
          // Discard any recursion-limit bump from the abandoned JSX probe so
          // enclosing speculative parses do not mistake it for a real limit.
          recursionLimitHitCount_ = savedJsxRecHits;
        } else {
          // Invalid type params, and also invalid JSX. Replay the JSX attempt's
          // diagnostics after typeParamsCollect exits scope instead of falling
          // through and re-parsing JSX a second time.
          savePoint.restore();
          if (!cachedUseTypeParams) {
            if (speculativeDepth_ > 1 &&
                recursionLimitHitCount_ == savedJsxRecHits) {
              failedSpeculativeProbes_.insert(jsxFailFastKey);
            }
            replayJsxFail = true;
          }
        }
      }
      if (replayJsxFail) {
        CollectMessagesRAII::replayMessages(sm_, std::move(jsxErrors));
        return None;
      }
      if (typeParams) {
        return parseAssignmentExpression(
            param,
            forceEagerly,
            allowTypedArrowFunction,
            CoverTypedParameters::No,
            typeParams);
      }
    }
#endif

#if HERMES_PARSE_TS
    // If this can turn out not to be an arrow function with a return type, this
    // is where to start again in that case. It isn't set if that is known
    // already.
    llvh::Optional<JSLexer::SavePoint> typedArrowSavePoint;
    const auto typedArrowKey = [&]() {
      return makeSpeculativeProbeKey(
          SpeculativeProbeKind::ArrowBeforeColon,
          startLoc.getPointer(),
          param,
          coverTypedParameters,
          allowTypedArrowFunction);
    };
    if (LLVM_UNLIKELY(canRejectTypedArrow(allowTypedArrowFunction)) &&
        check(TokenKind::l_paren) &&
        !failedSpeculativeProbes_.count(typedArrowKey()))
      typedArrowSavePoint.emplace(&lexer_);
#endif

    state.leftStartLoc = tok_->getStartLoc();
    state.optLeftExpr = parseConditionalExpression(
        param, coverTypedParameters, allowTypedArrowFunction);
    if (!state.optLeftExpr)
      return None;

    ESTree::Node *returnType = nullptr;
    ESTree::Node *predicate = nullptr;
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow()) {
      if (canParseTypedArrowColon(
              allowTypedArrowFunction, /* isAsync */ false) &&
          ((*state.optLeftExpr)->getParens() != 0 ||
           isa<ESTree::CoverEmptyArgsNode>(*state.optLeftExpr)) &&
          check(TokenKind::colon)) {
        JSLexer::SavePoint savePoint{&lexer_};
        // Defer our decision on whether to show or suppress messages for this
        // next section.
        // If we are unsuccessful during the parse, it can mean that we need to
        // start parsing JSX children inside tags, instead of function type
        // parameters. We need to suppress lexer messages because the lexing
        // rules inside JSX are quite different from JS/Flow. For example: x ?
        // (1) : <tag>#{foo}</tag>;
        //         ^
        // and
        // x ? (1) : <tag>"</tag>;
        //         ^
        // must be able to handle the lexer errors that would occur if we lexed
        // the inside of the JSX tags as JS.
        CollectMessagesRAII collect{&sm_, true};
        SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
        bool startsWithPredicate = check(checksIdent_);
        auto optType = startsWithPredicate
            ? llvh::None
            : parseReturnTypeAnnotationFlow(
                  annotStart, AllowAnonFunctionType::No);
        if (optType)
          returnType = *optType;
        if (optType || startsWithPredicate) {
          if (check(TokenKind::equalgreater)) {
            assert(
                !startsWithPredicate && "no returnType if startsWithPredicate");
            // Done parsing the return type and predicate.
            // Successful parse, show any messages that the lexer emitted.
            collect.setDiscardMessages(false);
            if (!lexer_.isNewLineBeforeCurrentToken() &&
                allowTypedArrowFunction ==
                    AllowTypedArrowFunction::Speculative) {
              recordSpeculativeColon(
                  annotStart.getPointer(), /* isAsync */ false);
            }
          } else if (check(checksIdent_)) {
            auto optPred = parsePredicateFlow();
            if (optPred && check(TokenKind::equalgreater)) {
              // Done parsing the return type and predicate.
              predicate = *optPred;
              // Successful parse, show any messages that the lexer emitted.
              collect.setDiscardMessages(false);
              if (!lexer_.isNewLineBeforeCurrentToken() &&
                  allowTypedArrowFunction ==
                      AllowTypedArrowFunction::Speculative) {
                recordSpeculativeColon(
                    annotStart.getPointer(), /* isAsync */ false);
              }
            } else {
              savePoint.restore();
            }
          } else {
            savePoint.restore();
          }
        } else {
          savePoint.restore();
        }
      }
    }
#endif

#if HERMES_PARSE_TS
    if (context_.getParseTS()) {
      // Separate logic for TS parsing here, because the semantics don't
      // require as much complexity as Flow: a predicate is a part of the return
      // type.
      if ((typedArrowSavePoint ||
           !canRejectTypedArrow(allowTypedArrowFunction)) &&
          canParseTypedArrowColon(
              allowTypedArrowFunction, /* isAsync */ false) &&
          ((*state.optLeftExpr)->getParens() != 0 ||
           isa<ESTree::CoverEmptyArgsNode>(*state.optLeftExpr)) &&
          check(TokenKind::colon) && !hasAttemptFailed(tok_->getStartLoc())) {
        JSLexer::SavePoint savePoint{&lexer_};
        SMLoc colon = tok_->getStartLoc();
        // Defer our decision on whether to show or suppress messages for this
        // next section.
        // If we are unsuccessful during the parse, it can mean that we need to
        // start parsing JSX children inside tags, instead of function type
        // parameters. We need to suppress lexer messages because the lexing
        // rules inside JSX are quite different from TS. For example: x ? (1) :
        // <tag>#{foo}</tag>;
        //         ^
        // and
        // x ? (1) : <tag>"</tag>;
        //         ^
        // must be able to handle the lexer errors that would occur if we lexed
        // the inside of the JSX tags as JS.
        CollectMessagesRAII collect{&sm_, true};
        uint64_t savedRecHits = recursionLimitHitCount_;
        SMLoc annotStart = advance(JSLexer::GrammarContext::Type).Start;
        auto optType = parseReturnTypeAnnotationTS(annotStart);
        if (optType) {
          if (check(TokenKind::equalgreater)) {
            // Done parsing the return type.
            returnType = *optType;
            if (!lexer_.isNewLineBeforeCurrentToken() && typedArrowSavePoint) {
              auto optArrow = parseRejectableTypedArrow(
                  annotStart.getPointer(), /* isAsync */ false, [&]() {
                    return parseArrowFunctionExpression(
                        param,
                        forceEagerly,
                        *state.optLeftExpr,
                        state.asyncHasNewLine,
                        /* typeParams */ nullptr,
                        returnType,
                        /* predicate */ nullptr,
                        startLoc,
                        allowTypedArrowFunction,
                        forceAsync);
                  });
              if (!optArrow || *optArrow) {
                collect.setDiscardMessages(false);
                return optArrow;
              }
              // The ':' belongs to something else. The nodes of the operand
              // before it were reused for the parameters, so parse it again.
              // Its messages were reported the first time, so they are
              // discarded now.
              failedSpeculativeProbes_.insert(typedArrowKey());
              typedArrowSavePoint->restore();
              return parseConditionalExpression(
                  param, coverTypedParameters, allowTypedArrowFunction);
            }
            if (!lexer_.isNewLineBeforeCurrentToken() &&
                allowTypedArrowFunction ==
                    AllowTypedArrowFunction::Speculative) {
              recordSpeculativeColon(
                  annotStart.getPointer(), /* isAsync */ false);
            }
            // Successful parse, show any messages that the lexer emitted.
            collect.setDiscardMessages(false);
          } else {
            savePoint.restore();
            recordFailedAttempt(colon, savedRecHits);
          }
        } else {
          savePoint.restore();
          recordFailedAttempt(colon, savedRecHits);
        }
      }
    }

#endif

    // Check for ArrowFunction.
    //   ArrowFunction : ArrowParameters [no line terminator] => ConciseBody.
    //   AsyncArrowFunction :
    //   async [no line terminator] ArrowParameters [no line terminator] =>
    //   ConciseBody.
    if (check(TokenKind::equalgreater) &&
        !lexer_.isNewLineBeforeCurrentToken()) {
      return parseArrowFunctionExpression(
          param,
          forceEagerly,
          *state.optLeftExpr,
          state.asyncHasNewLine,
          typeParams,
          returnType,
          predicate,
          typeParams ? typeParams->getStartLoc() : startLoc,
          allowTypedArrowFunction,
          forceAsync);
    }

    if (forceAsync) {
      // async x
      //        ^
      errorExpected(
          TokenKind::equalgreater,
          "in async arrow function",
          "start of function",
          startLoc);
      return None;
    }

#if HERMES_PARSE_FLOW
    if (typeParams) {
      errorExpected(
          TokenKind::equalgreater,
          "in generic arrow function",
          "start of function",
          typeParams->getStartLoc());
      return None;
    }
#endif

    if (!checkAssign())
      return *state.optLeftExpr;

#if HERMES_PARSE_TS
    // This is only valid in parentheses. StripTS removes them, so Sema can't
    // check it.
    if ((isa<ESTree::TSAsExpressionNode>(*state.optLeftExpr) ||
         isa<ESTree::TSSatisfiesExpressionNode>(*state.optLeftExpr) ||
         isa<ESTree::TSTypeAssertionNode>(*state.optLeftExpr)) &&
        (*state.optLeftExpr)->getParens() == 0) {
      error(
          (*state.optLeftExpr)->getSourceRange(),
          "invalid assignment left-hand side");
    }
#endif

    // Check for destructuring assignment.
    if (check(TokenKind::equal) &&
        (isa<ESTree::ArrayExpressionNode>(*state.optLeftExpr) ||
         isa<ESTree::ObjectExpressionNode>(*state.optLeftExpr))) {
      state.optLeftExpr = reparseAssignmentPattern(*state.optLeftExpr, false);
      if (!state.optLeftExpr)
        return None;
    }

    state.op = getTokenIdent(tok_->getKind());
    state.debugLoc = advance().Start;
    return nullptr;
  };

  llvh::SmallVector<State, 2> stack;

  stack.emplace_back();
  auto optRes = parseHelper(
      stack.back(),
      param,
      allowTypedArrowFunction,
      coverTypedParameters,
      typeParams,
      allowGenericArrow);

  for (;;) {
    if (!optRes)
      return None;
    if (!stack.back().op) {
      stack.pop_back();
      break;
    }
    if (stack.size() > ESTree::MAX_NESTED_ASSIGNMENTS) {
      recursionDepthExceeded();
      return None;
    }
    stack.emplace_back();
    optRes = parseHelper(
        stack.back(),
        param,
        allowTypedArrowFunction,
        CoverTypedParameters::No,
        nullptr,
        /* allowGenericArrow */ true);
  }

  assert(optRes.getValue() != nullptr);

  while (!stack.empty()) {
    if (!checkEndAssignmentExpression()) {
      // Note: We don't assert the valid end of an AssignmentExpression here
      // because we do not know yet whether the entire file is well-formed.
      // This check errors here to ensure that we still catch missing elements
      // in `checkEndAssignmentExpression` while allowing us to avoid actually
      // asserting and crashing.
      error(
          tok_->getStartLoc(), "unexpected token after assignment expression");
      return None;
    }
    auto &top = stack.back();
    optRes = setLocation(
        top.leftStartLoc,
        getPrevTokenEndLoc(),
        top.debugLoc,
        new (context_) ESTree::AssignmentExpressionNode(
            top.op, top.optLeftExpr.getValue(), optRes.getValue()));
    stack.pop_back();
  }

  return optRes.getValue();
}

Optional<ESTree::Node *> JSParserImpl::parseExpression(
    Param param,
    CoverTypedParameters coverTypedParameters) {
  SMLoc startLoc = tok_->getStartLoc();
  auto optExpr = parseAssignmentExpression(
      param,
      /* eagerly */ false,
      AllowTypedArrowFunction::Yes,
      coverTypedParameters,
      nullptr);
  if (!optExpr)
    return None;

  if (!check(TokenKind::comma))
    return optExpr.getValue();

  ESTree::NodeList exprList;
  exprList.push_back(*optExpr.getValue());

  while (check(TokenKind::comma)) {
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
    if (LLVM_UNLIKELY(activeCaseTailCommas_ != nullptr)) {
      auto commaKey = makeSpeculativeProbeKey(
          SpeculativeProbeKind::SwitchCaseTailComma,
          tok_->getStartLoc().getPointer(),
          param,
          coverTypedParameters,
          AllowTypedArrowFunction::Yes);
      auto fit = failedCaseTailCommas_.find(commaKey);
      if (fit != failedCaseTailCommas_.end() &&
          (!caseTailSkipLimit_ || fit->second <= caseTailSkipLimit_)) {
        caseTailShortCircuitLoc_ = fit->second;
        return None;
      }
      activeCaseTailCommas_->push_back(commaKey);
    }
#endif
    // Eat the ",".
    auto commaRng = advance();

    // CoverParenthesizedExpressionAndArrowParameterList: (Expression ,)
    if (check(TokenKind::r_paren)) {
      auto *coverNode = setLocation(
          commaRng,
          tok_->getStartLoc(),
          new (context_) ESTree::CoverTrailingCommaNode());
      exprList.push_back(*coverNode);
      break;
    }

    ESTree::Node *expr2;

    if (check(TokenKind::dotdotdot)) {
      auto optRest = parseBindingRestElement(param);
      if (!optRest)
        return None;
      expr2 = setLocation(
          *optRest,
          *optRest,
          new (context_) ESTree::CoverRestElementNode(*optRest));
    } else {
      auto optExpr2 = parseAssignmentExpression(
          param,
          /* eagerly */ false,
          AllowTypedArrowFunction::Yes,
          coverTypedParameters,
          nullptr);
      if (!optExpr2)
        return None;
      expr2 = *optExpr2;
    }

    exprList.push_back(*expr2);
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::SequenceExpressionNode(std::move(exprList)));
}

Optional<ESTree::StringLiteralNode *> JSParserImpl::parseFromClause() {
  SMLoc startLoc = tok_->getStartLoc();

  if (!checkAndEat(fromIdent_)) {
    error(startLoc, "'from' expected");
    return None;
  }

  if (!need(
          TokenKind::string_literal,
          "after 'from'",
          "location of 'from'",
          startLoc)) {
    return None;
  }

  auto *source = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));

  advance();
  return source;
}

bool JSParserImpl::parseWithClause(ESTree::NodeList &attributes) {
  assert(check(TokenKind::rw_with));
  SMLoc start = advance().Start;

  // with { }
  // with { WithEntries ,[opt] }
  //      ^

  if (!eat(
          TokenKind::l_brace,
          JSLexer::GrammarContext::AllowRegExp,
          "in import attributes",
          "start of attributes",
          start))
    return false;

  llvh::SmallPtrSet<UniqueString *, 4> keyNames;
  while (!check(TokenKind::r_brace)) {
    // AttributeKey : IdentifierName | StringLiteral
    // ^
    ESTree::Node *key = nullptr;
    UniqueString *keyName = nullptr;
    if (check(TokenKind::string_literal)) {
      keyName = tok_->getStringLiteral();
      key = new (context_) ESTree::StringLiteralNode(keyName);
    } else {
      if (!tok_->isResWord() &&
          !need(
              TokenKind::identifier,
              "in import attributes",
              "start of attributes",
              start))
        return false;

      keyName = tok_->getResWordOrIdentifier();
      key = new (context_) ESTree::IdentifierNode(keyName, nullptr, false);
    }
    setLocation(tok_, tok_, key);
    if (!keyNames.insert(keyName).second)
      error(tok_->getSourceRange(), "duplicate key in import attributes");
    advance();

    if (!eat(
            TokenKind::colon,
            JSLexer::GrammarContext::AllowRegExp,
            "in import attributes",
            "start of attributes",
            start))
      return false;

    // AttributeKey : StringLiteral
    //                ^

    if (!need(
            TokenKind::string_literal,
            "in import attributes",
            "start of attributes",
            start))
      return false;

    ESTree::Node *value = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
    advance();
    attributes.push_back(*setLocation(
        key, value, new (context_) ESTree::ImportAttributeNode(key, value)));

    if (!checkAndEat(TokenKind::comma))
      break;
  }

  // with { WithEntries ,[opt] }
  //                           ^

  if (!eat(
          TokenKind::r_brace,
          JSLexer::GrammarContext::AllowRegExp,
          "in import attributes",
          "start of attributes",
          start))
    return false;

  return true;
}

Optional<ESTree::StringLiteralNode *> JSParserImpl::parseFromAndWithClause(
    ESTree::NodeList &attributes) {
  auto optSource = parseFromClause();
  if (!optSource)
    return None;
  if (check(TokenKind::rw_with) && !parseWithClause(attributes))
    return None;
  return optSource;
}

Optional<ESTree::Node *> JSParserImpl::parseImportDeclaration() {
  assert(
      check(TokenKind::rw_import) &&
      "import declaration must start with 'import'");
  SMLoc startLoc = advance().Start;

  if (check(TokenKind::string_literal)) {
    // import ModuleSpecifier ;
    // If the first token is a string literal, there are no specifiers,
    // so the import clause should not be parsed.
    auto *source = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
    advance();

    ESTree::NodeList attributes{};
    if (check(TokenKind::rw_with)) {
      if (!parseWithClause(attributes))
        return None;
    }

    if (!eatSemi()) {
      return None;
    }

    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::ImportDeclarationNode(
            {}, source, std::move(attributes), valueIdent_));
  }

#if HERMES_PARSE_TS
  // import defer * as ns from 'm'
  //        ^
  // Without the '*', `defer` is a name.
  bool isDeferred = false;
  if (context_.getParseTS() && check(kw_.identDefer)) {
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext && *optNext == TokenKind::star) {
      isDeferred = true;
      advance();
    }
  }
#endif

  ESTree::NodeList specifiers;
  auto optKind = parseImportClause(specifiers);
  if (!optKind)
    return None;
  UniqueString *kind = *optKind;

#if HERMES_PARSE_TS
  if (check(TokenKind::equal) && context_.getParseTS() &&
      specifiers.size() == 1 &&
      specifiers.front().getEndLoc() == getPrevTokenEndLoc()) {
    if (auto *specifier =
            dyn_cast<ESTree::ImportDefaultSpecifierNode>(&specifiers.front()))
      return parseTSImportEquals(startLoc, specifier->_local, kind);
  }
#endif

  ESTree::NodeList attributes{};
  auto optFromClause = parseFromAndWithClause(attributes);
  if (!optFromClause) {
    return None;
  }

  if (!eatSemi()) {
    return None;
  }

  ESTree::Node *decl = setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ImportDeclarationNode(
          std::move(specifiers), *optFromClause, std::move(attributes), kind));
#if HERMES_PARSE_TS
  if (isDeferred) {
    decl = setLocation(
        decl, decl, new (context_) ESTree::TSDeferredImportNode(decl));
  }
#endif
  return decl;
}

Optional<UniqueString *> JSParserImpl::parseImportClause(
    ESTree::NodeList &specifiers) {
  SMLoc startLoc = tok_->getStartLoc();

  UniqueString *kind = valueIdent_;
  SMRange kindRange{};
#if HERMES_PARSE_FLOW
  if (context_.getParseFlow()) {
    if (checkN(typeIdent_, TokenKind::rw_typeof)) {
      kind = tok_->getResWordOrIdentifier();
      kindRange = advance();
    }
  }
#endif
#if HERMES_PARSE_TS
  if (context_.getParseTS()) {
    if (checkN(typeIdent_)) {
      kind = tok_->getResWordOrIdentifier();
      kindRange = advance();
    }
  }
#endif

  // Not actually a type import, just import default with the name 'type':
  //   import type from 'm'
  //   import type, {x} from 'm'
  // Or in TypeScript:
  //   import type = require('m')
  // But in TypeScript, 'from' is the name here:
  //   import type from from 'm'
  //   import type from = require('m')
  bool isTypeName =
      kind == typeIdent_ && (check(fromIdent_) || check(TokenKind::comma));
#if HERMES_PARSE_TS
  if (isTypeName && context_.getParseTS() && check(fromIdent_)) {
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    isTypeName =
        !(optNext.hasValue() &&
          (*optNext == TokenKind::identifier || *optNext == TokenKind::equal));
  }
  if (kind == typeIdent_ && check(TokenKind::equal) && context_.getParseTS())
    isTypeName = true;
#endif

  if (isTypeName || checkName()) {
    if (isTypeName) {
      kind = valueIdent_;
      auto *defaultBinding = setLocation(
          kindRange,
          kindRange,
          new (context_) ESTree::IdentifierNode(typeIdent_, nullptr, false));
      specifiers.push_back(*setLocation(
          defaultBinding,
          defaultBinding,
          new (context_) ESTree::ImportDefaultSpecifierNode(defaultBinding)));
    } else {
      // ImportedDefaultBinding
      // ImportedDefaultBinding , NameSpaceImport
      // ImportedDefaultBinding , NamedImports
      auto optDefaultBinding =
          parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
      if (!optDefaultBinding) {
        errorExpected(
            TokenKind::identifier,
            "in import clause",
            "start of import clause",
            startLoc);
        return None;
      }
      ESTree::IdentifierNode *defaultBinding = *optDefaultBinding;
      specifiers.push_back(*setLocation(
          defaultBinding,
          defaultBinding,
          new (context_) ESTree::ImportDefaultSpecifierNode(defaultBinding)));
    }
    if (!checkAndEat(TokenKind::comma)) {
      // If there was no comma, there's no more bindings to parse,
      // so return immediately.
      return kind;
    }
  }

  // At this point, either:
  // - the ImportedDefaultBinding was parsed and had a comma after it
  // - there was no ImportedDefaultBinding and we simply continue

  if (check(TokenKind::star)) {
    // NameSpaceImport
    auto optNsImport = parseNameSpaceImport();
    if (!optNsImport) {
      return None;
    }
    specifiers.push_back(*optNsImport.getValue());
    return kind;
  }

  // NamedImports is the only remaining possibility.
  if (!need(
          TokenKind::l_brace,
          "in import specifier clause",
          "location of import specifiers",
          startLoc)) {
    return kind;
  }

  if (!parseNamedImports(specifiers))
    return None;
#if HERMES_PARSE_TS
  if (context_.getParseTS() && kind == typeIdent_)
    checkTSNoTypeSpecifiers(specifiers);
#endif
  return kind;
}

Optional<ESTree::Node *> JSParserImpl::parseNameSpaceImport() {
  assert(check(TokenKind::star) && "import namespace must start with *");

  SMLoc startLoc = advance().Start;
  if (!checkAndEat(asIdent_)) {
    error(tok_->getStartLoc(), "'as' expected");
    return None;
  }

  auto optLocal = parseBindingIdentifier(Param{}, AllowTypeAnnotation::No);
  if (!optLocal) {
    errorExpected(
        TokenKind::identifier,
        "in namespace import",
        "location of namespace import",
        startLoc);
    return None;
  }

  return setLocation(
      startLoc,
      *optLocal,
      new (context_) ESTree::ImportNamespaceSpecifierNode(*optLocal));
}

bool JSParserImpl::parseNamedImports(ESTree::NodeList &specifiers) {
  assert(check(TokenKind::l_brace) && "named imports must start with {");
  SMLoc startLoc = advance().Start;

  // BoundNames to check for duplicate entries in ImportDeclaration.
  // Values are the actual IdentifierNodes, used for error reporting.
  llvh::DenseMap<UniqueString *, ESTree::IdentifierNode *> boundNames{};

  while (!check(TokenKind::r_brace)) {
    auto optSpecifier = parseImportSpecifier(startLoc);
    if (!optSpecifier) {
      return false;
    }

    // Check if the bound name was duplicated.
    ESTree::IdentifierNode *localIdent =
        cast<ESTree::IdentifierNode>(optSpecifier.getValue()->_local);
    auto insertRes = boundNames.try_emplace(localIdent->_name, localIdent);
    if (insertRes.second) {
      specifiers.push_back(*optSpecifier.getValue());
    } else {
      // Report the error but continue parsing to see if there's any others.
      error(
          localIdent->getSourceRange(),
          "Duplicate entry in import declaration list");
      sm_.note(
          insertRes.first->second->getSourceRange(), "first usage of name");
    }

    if (!checkAndEat(TokenKind::comma)) {
      break;
    }
  }
  if (!eat(
          TokenKind::r_brace,
          JSLexer::AllowDiv,
          "at end of named imports",
          "location of '{'",
          startLoc)) {
    return false;
  }

  return true;
}

Optional<JSParserImpl::SpecifierNames> JSParserImpl::parseSpecifierNames(
    bool allowType,
    const char *where,
    const char *what,
    SMLoc whatLoc) {
  SpecifierNames res{};

  // Consume the current token and set name and kind to it. If it is not a name,
  // report an error and return false.
  auto parseName = [this, where, what, whatLoc](
                       ESTree::IdentifierNode *&name, TokenKind &kind) {
    if (!check(TokenKind::identifier) && !tok_->isResWord()) {
      errorExpected(TokenKind::identifier, where, what, whatLoc);
      return false;
    }
    name = setLocation(
        tok_,
        tok_,
        new (context_) ESTree::IdentifierNode(
            tok_->getResWordOrIdentifier(), nullptr, false));
    kind = tok_->getKind();
    advance();
    return true;
  };
  auto checkEnd = [this]() {
    return check(TokenKind::r_brace, TokenKind::comma);
  };

  bool startsWithType = allowType && check(typeIdent_);
  if (!parseName(res.name, res.nameKind))
    return None;

  if (startsWithType && !checkEnd()) {
    if (!check(asIdent_)) {
      // type IdentifierName
      // type IdentifierName as IdentifierName
      //      ^
      res.isType = true;
      if (!parseName(res.name, res.nameKind))
        return None;
    } else {
      // Either `as` can be a name.
      ESTree::IdentifierNode *firstAs;
      TokenKind firstAsKind;
      parseName(firstAs, firstAsKind);
      if (checkEnd()) {
        // type as
        //        ^
        res.isType = true;
        res.name = firstAs;
        res.nameKind = firstAsKind;
      } else if (!check(asIdent_)) {
        // type as IdentifierName
        //         ^
        if (!parseName(res.alias, res.aliasKind))
          return None;
        return res;
      } else {
        parseName(res.alias, res.aliasKind);
        if (context_.getParseTS() && checkEnd()) {
          // type as as
          //           ^
          // The name is `type`. Flow doesn't allow this.
          return res;
        }
        // type as as IdentifierName
        //            ^
        res.isType = true;
        res.name = firstAs;
        res.nameKind = firstAsKind;
        if (!parseName(res.alias, res.aliasKind))
          return None;
        return res;
      }
    }
  }

  if (checkAndEat(asIdent_)) {
    if (!parseName(res.alias, res.aliasKind))
      return None;
  } else {
    res.alias = res.name;
    res.aliasKind = res.nameKind;
  }
  return res;
}

Optional<ESTree::ImportSpecifierNode *> JSParserImpl::parseImportSpecifier(
    SMLoc importLoc) {
  // ImportSpecifier:
  //   ImportedBinding
  //   IdentifierName as ImportedBinding
  SMLoc startLoc = tok_->getStartLoc();

  UniqueString *kind = valueIdent_;

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && checkAndEat(TokenKind::rw_typeof)) {
    kind = typeofIdent_;
  }
#endif

  auto optNames = parseSpecifierNames(
      /* allowType */ context_.getParseTypes() && kind == valueIdent_,
      "in import specifier",
      "specifiers start",
      importLoc);
  if (!optNames)
    return None;
  if (optNames->isType)
    kind = typeIdent_;
  ESTree::IdentifierNode *local = optNames->alias;

  // Only the local name must be parsed as a binding identifier.
  // We need to check for 'as' before knowing what the local name is.
  // Thus, we need to validate the binding identifier for the local name
  // after the fact.
  if (!validateBindingIdentifier(
          Param{},
          local->getSourceRange(),
          local->_name,
          optNames->aliasKind)) {
    error(local->getSourceRange(), "Invalid local name for import");
  }

  return setLocation(
      startLoc,
      getPrevTokenEndLoc(),
      new (context_) ESTree::ImportSpecifierNode(optNames->name, local, kind));
}

Optional<ESTree::Node *> JSParserImpl::parseExportDeclaration() {
  assert(
      check(TokenKind::rw_export) &&
      "parseExportDeclaration requires 'export'");
  SMLoc startLoc = advance().Start;

#if HERMES_PARSE_FLOW
  if (context_.getParseFlow() && check(typeIdent_)) {
    return parseExportTypeDeclarationFlow(startLoc);
  }
#endif

  UniqueString *kind = valueIdent_;
#if HERMES_PARSE_TS
  if (context_.getParseTS() && check(typeIdent_)) {
    // export type * FromClause;
    // export type * as IdentifierName FromClause;
    // export type ExportClause FromClause;
    // export type ExportClause;
    // Everything else is the declaration of a type alias.
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    if (optNext.hasValue() &&
        (*optNext == TokenKind::star || *optNext == TokenKind::l_brace)) {
      kind = typeIdent_;
      advance();
    }
  }
  if (context_.getParseTS()) {
    if (check(TokenKind::equal))
      return parseTSExportAssignment(startLoc);
    if (check(asIdent_))
      return parseTSNamespaceExport(startLoc);
    if (check(TokenKind::rw_import)) {
      // export import x = ...
      auto optImport = parseImportDeclaration();
      if (!optImport)
        return None;
      if (!llvh::isa<ESTree::TSImportEqualsDeclarationNode>(*optImport)) {
        error(
            (*optImport)->getSourceRange(),
            "an import declaration can't be exported");
      }
      return setLocation(
          startLoc,
          *optImport,
          new (context_) ESTree::ExportNamedDeclarationNode(
              *optImport, {}, nullptr, {}, valueIdent_));
    }
  }
#endif

  if (checkAndEat(TokenKind::star)) {
    // export * FromClause WithClause[opt];
    // export * as IdentifierName FromClause WithClause[opt];
    ESTree::Node *exportAs = nullptr;
    if (checkAndEat(asIdent_)) {
      // export * as IdentifierName FromClause;
      //             ^
      if (!check(TokenKind::identifier) && !tok_->isResWord()) {
        errorExpected(
            TokenKind::identifier,
            "in export clause",
            "start of export",
            startLoc);
        return None;
      }
      exportAs = setLocation(
          tok_,
          tok_,
          new (context_) ESTree::IdentifierNode(
              tok_->getResWordOrIdentifier(), nullptr, false));
      advance();
    }
    ESTree::NodeList attributes{};
    auto optFromClause = parseFromAndWithClause(attributes);
    if (!optFromClause) {
      return None;
    }
    if (!eatSemi()) {
      return None;
    }
    if (exportAs) {
      ESTree::NodeList specifiers{};
      specifiers.push_back(*setLocation(
          startLoc,
          getPrevTokenEndLoc(),
          new (context_) ESTree::ExportNamespaceSpecifierNode(exportAs)));
      return setLocation(
          startLoc,
          getPrevTokenEndLoc(),
          new (context_) ESTree::ExportNamedDeclarationNode(
              nullptr,
              std::move(specifiers),
              *optFromClause,
              std::move(attributes),
              kind));
    }
    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::ExportAllDeclarationNode(
            *optFromClause, std::move(attributes), kind));
  } else if (checkAndEat(TokenKind::rw_default)) {
    CHECK_RECURSION;
    // export default
    if (check(TokenKind::rw_function) ||
        (checkUnescaped(asyncIdent_) && checkAsyncFunction())) {
      // export default HoistableDeclaration
      // Currently, the only hoistable declarations are functions.
      auto optFunDecl = parseFunctionDeclaration(ParamDefault);
      if (!optFunDecl) {
        return None;
      }
      return setLocation(
          startLoc,
          *optFunDecl,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optFunDecl));
    } else if (
        check(TokenKind::rw_class, TokenKind::at) || checkTSAbstractClass()) {
      auto optClassDecl = check(TokenKind::at)
          ? parseDecoratedDeclaration(ParamDefault, AllowImportExport::No)
          : parseClassDeclaration(ParamDefault, tok_->getStartLoc(), {});
      if (!optClassDecl) {
        return None;
      }
      return setLocation(
          startLoc,
          *optClassDecl,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optClassDecl));
#if HERMES_PARSE_FLOW
    } else if (
        context_.getParseFlow() && context_.getParseFlowComponentSyntax() &&
        checkUnescaped(asyncIdent_) && checkAsyncComponentFlow()) {
      SMLoc compStart = advance().Start;
      auto optComponent = parseComponentDeclarationFlow(
          compStart, /* declare */ false, /* isAsync */ true);
      if (!optComponent) {
        return None;
      }
      return setLocation(
          startLoc,
          *optComponent,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optComponent));
    } else if (
        context_.getParseFlow() && context_.getParseFlowComponentSyntax() &&
        checkComponentDeclarationFlow()) {
      auto optComponent = parseComponentDeclarationFlow(
          tok_->getStartLoc(), /* declare */ false);
      if (!optComponent) {
        return None;
      }
      return setLocation(
          startLoc,
          *optComponent,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optComponent));
    } else if (
        context_.getParseFlow() && context_.getParseFlowComponentSyntax() &&
        checkUnescaped(asyncIdent_) && checkAsyncHookFlow()) {
      SMLoc hookStart = advance().Start;
      auto optHook = parseHookDeclarationFlow(hookStart, /* isAsync */ true);
      if (!optHook) {
        return None;
      }
      return setLocation(
          startLoc,
          *optHook,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optHook));
    } else if (
        context_.getParseFlow() && context_.getParseFlowComponentSyntax() &&
        checkHookDeclarationFlow()) {
      auto optHook = parseHookDeclarationFlow(tok_->getStartLoc());
      if (!optHook) {
        return None;
      }
      return setLocation(
          startLoc,
          *optHook,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optHook));
    } else if (context_.getParseFlow() && check(TokenKind::rw_enum)) {
      auto optEnum =
          parseEnumDeclarationFlow(tok_->getStartLoc(), /* declare */ false);
      if (!optEnum) {
        return None;
      }
      return setLocation(
          startLoc,
          *optEnum,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optEnum));
    } else if (
        context_.getParseFlow() && context_.getParseFlowRecords() &&
        checkRecordDeclarationFlow()) {
      auto optRecord = parseRecordDeclarationFlow(tok_->getStartLoc());
      if (!optRecord) {
        return None;
      }
      return setLocation(
          startLoc,
          *optRecord,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optRecord));
#endif
#if HERMES_PARSE_TS
    } else if (
        context_.getParseTS() &&
        checkN(TokenKind::rw_interface, interfaceIdent_)) {
      auto optInterface = parseTSInterfaceDeclaration();
      if (!optInterface)
        return None;
      return setLocation(
          startLoc,
          *optInterface,
          new (context_) ESTree::ExportDefaultDeclarationNode(*optInterface));
#endif
    } else {
      // export default AssignmentExpression ;
      auto optExpr = parseAssignmentExpression(ParamIn);
      if (!optExpr) {
        return None;
      }
      if (!eatSemi()) {
        return None;
      }
      return setLocation(
          startLoc,
          getPrevTokenEndLoc(),
          new (context_) ESTree::ExportDefaultDeclarationNode(*optExpr));
    }
  } else if (check(TokenKind::l_brace)) {
    // export ExportClause FromClause WithClause[opt] ;
    // export ExportClause ;
    ESTree::NodeList specifiers{};
    llvh::SmallVector<SMRange, 2> invalids{};

    auto optExportClause = parseExportClause(specifiers, invalids);
    if (!optExportClause) {
      return None;
    }
#if HERMES_PARSE_TS
    if (context_.getParseTS() && kind == typeIdent_)
      checkTSNoTypeSpecifiers(specifiers);
#endif

    ESTree::Node *source = nullptr;
    ESTree::NodeList attributes{};
    if (check(fromIdent_)) {
      // export ExportClause FromClause WithClause[opt] ;
      auto optFromClause = parseFromAndWithClause(attributes);
      if (!optFromClause) {
        return None;
      }
      source = *optFromClause;
    } else {
      // export ExportClause ;
      // ES9.0 15.2.3.1
      // When there is no FromClause, any ranges added to invalids are actually
      // invalid, and should be reported as errors.
      for (const SMRange &range : invalids) {
        error(range, "Invalid exported name");
      }
    }

    if (!eatSemi()) {
      return None;
    }

    return setLocation(
        startLoc,
        getPrevTokenEndLoc(),
        new (context_) ESTree::ExportNamedDeclarationNode(
            nullptr,
            std::move(specifiers),
            source,
            std::move(attributes),
            kind));
  } else if (check(TokenKind::rw_var)) {
    // Could find another AssignmentExpression without hitting
    // PrimaryExpression.
    CHECK_RECURSION;
    // export VariableStatement
    auto optVar = parseVariableStatement(Param{});
    if (!optVar) {
      return None;
    }
    return setLocation(
        startLoc,
        *optVar,
        new (context_) ESTree::ExportNamedDeclarationNode(
            *optVar, {}, nullptr, {}, valueIdent_));
  }

  // export Declaration [~Yield]

  if (!checkDeclaration()) {
    error(tok_->getSourceRange(), "expected declaration in export");
    return None;
  }

  auto optDecl = parseDeclaration(Param{});
  if (!optDecl) {
    return None;
  }
  ESTree::Node *decl = *optDecl;

#if HERMES_PARSE_FLOW
  if (isa<ESTree::TypeAliasNode>(decl) || isa<ESTree::OpaqueTypeNode>(decl) ||
      isa<ESTree::DeclareTypeAliasNode>(decl) ||
      isa<ESTree::InterfaceDeclarationNode>(decl)) {
    kind = typeIdent_;
  }
#endif

  return setLocation(
      startLoc,
      decl,
      new (context_)
          ESTree::ExportNamedDeclarationNode(decl, {}, nullptr, {}, kind));
}

bool JSParserImpl::parseExportClause(
    ESTree::NodeList &specifiers,
    llvh::SmallVectorImpl<SMRange> &invalids) {
  // ExportClause:
  //   { }
  //   { ExportsList }
  //   { ExportsList , '}

  assert(check(TokenKind::l_brace) && "ExportClause requires '{'");
  SMLoc startLoc = advance().Start;

  while (!check(TokenKind::r_brace)) {
    // Read all the elements of the ExportsList.
    auto optSpecifier = parseExportSpecifier(startLoc, invalids);
    if (!optSpecifier) {
      return false;
    }
    specifiers.push_back(*optSpecifier.getValue());

    if (!checkAndEat(TokenKind::comma)) {
      break;
    }
  }

  return eat(
      TokenKind::r_brace,
      JSLexer::AllowDiv,
      "at end of export clause",
      "location of export",
      startLoc);
}

Optional<ESTree::Node *> JSParserImpl::parseExportSpecifier(
    SMLoc exportLoc,
    llvh::SmallVectorImpl<SMRange> &invalids) {
  // ExportSpecifier:
  //   IdentifierName
  //   IdentifierName as IdentifierName
  //   type IdentifierName                    (TypeScript)
  //   type IdentifierName as IdentifierName  (TypeScript)
  SMLoc startLoc = tok_->getStartLoc();

  auto optNames = parseSpecifierNames(
      /* allowType */ context_.getParseTS(),
      "in export clause",
      "location of export clause",
      exportLoc);
  if (!optNames)
    return None;
  ESTree::IdentifierNode *local = optNames->name;

  // ES9.0 15.2.3.1 Early errors for ReferencedBindings in ExportClause.
  // Add potentially error-raising identifier ranges to the invalids list here,
  // and the owner of the invalids list will report the ranges as errors if
  // necessary.
  if (!isNameKind(optNames->nameKind) ||
      (!inTSAmbientContext_ &&
       llvh::is_contained(
           {implementsIdent_,
            interfaceIdent_,
            letIdent_,
            packageIdent_,
            privateIdent_,
            protectedIdent_,
            publicIdent_,
            staticIdent_},
           local->_name))) {
    invalids.push_back(local->getSourceRange());
  }

  return setLocation(
      startLoc,
      optNames->alias,
      new (context_) ESTree::ExportSpecifierNode(
          optNames->alias, local, optNames->isType ? typeIdent_ : valueIdent_));
}

ESTree::ExpressionStatementNode *JSParserImpl::parseDirective(
    SMLoc prologueLoc) {
  // Is the current token a directive?
  if (!lexer_.isCurrentTokenADirective())
    return nullptr;

  // Allocate a StringLiteralNode for the string expression.
  auto *strLit = setLocation(
      tok_,
      tok_,
      new (context_) ESTree::StringLiteralNode(tok_->getStringLiteral()));
  auto endLoc = tok_->getEndLoc();

  // The directive is the raw input string excluding the quotes. We want to
  // avoid a second string "uniquing", so we only do it if there are escapes.
  UniqueString *rawDirective;
  if (LLVM_LIKELY(!tok_->getStringLiteralContainsEscapes())) {
    rawDirective = tok_->getStringLiteral();
  } else {
    auto rng = tok_->getSourceRange();
    rawDirective = lexer_.getIdentifier(
        llvh::StringRef(
            rng.Start.getPointer() + 1,
            rng.End.getPointer() - rng.Start.getPointer() - 2));
  }

  // The strings before "use strict" were scanned in loose mode, but must also
  // be valid in strict mode. The last escape can also be after the directive,
  // if the parser went back to a save point.
  if (rawDirective == useStrictIdent_ && !isStrictMode()) {
    SMLoc escapeLoc = lexer_.getLegacyEscapeLoc();
    if (escapeLoc.isValid() &&
        escapeLoc.getPointer() > prologueLoc.getPointer() &&
        escapeLoc.getPointer() < tok_->getStartLoc().getPointer())
      lexer_.legacyEscapeError(escapeLoc);
  }

  // Actually process the directive. Note that we want to do that before we
  // have consumed any more tokens - strictness can affect the interpretation
  // of tokens.
  processDirective(rawDirective);

  advance(JSLexer::AllowDiv);

  // Consume the optional semicolon.
  if (check(TokenKind::semi))
    endLoc = advance().End;

  // Allocate an ExpressionStatementNode for the directive.
  return setLocation(
      strLit,
      endLoc,
      new (context_) ESTree::ExpressionStatementNode(strLit, rawDirective));
}

namespace {
/// Upcast an Optional node type to a generic NodePtr, e.g.
/// \p Optional<FunctionExpressionNode> to \p Optional<NodePtr>.
template <typename T>
Optional<ESTree::NodePtr> castNode(Optional<T> node) {
  if (!node.hasValue())
    return None;
  return Optional<ESTree::NodePtr>(node.getValue());
}

class PreParser {
  AllocationScope scope_;

 public:
  JSParserImpl parser;

  explicit PreParser(Context &context, uint32_t bufferId)
      : scope_(context.getAllocator()), parser(context, bufferId, PreParse) {}
};

} // namespace

std::shared_ptr<JSParserImpl>
JSParserImpl::preParseBuffer(Context &context, uint32_t bufferId, bool strict) {
  PerfSection preparsing("Pre-Parsing JavaScript");
  auto preParser = std::make_shared<PreParser>(context, bufferId);
  preParser->parser.setStrictMode(strict);
  auto result = preParser->parser.parse();
  if (!result.hasValue())
    return nullptr;

  // Return a pointer only to JSParserImpl, while aliasing and maintaining
  // ownership of the entire PreParser object.
  return std::shared_ptr<JSParserImpl>(preParser, &preParser->parser);
}

Optional<ESTree::NodePtr> JSParserImpl::parseLazyFunction(
    ESTree::NodeKind kind,
    bool paramYield,
    bool paramAwait,
    SMLoc start) {
  seek(start);

  paramYield_ = paramYield;
  paramAwait_ = paramAwait;

  switch (kind) {
    case ESTree::NodeKind::FunctionExpression:
      return castNode(parseFunctionExpression(true));

    case ESTree::NodeKind::FunctionDeclaration:
      return castNode(parseFunctionDeclaration(ParamReturn, true));

    case ESTree::NodeKind::ArrowFunctionExpression:
      return castNode(parseAssignmentExpression(ParamIn, true));

    case ESTree::NodeKind::Property: {
      auto node = parsePropertyAssignment(true);
      assert(node && "Reparsing of property assignment failed");
      if (auto *prop = dyn_cast<ESTree::PropertyNode>(*node)) {
        return prop->_value;
      } else {
        // This isn't technically (llvm_)unreachable, since it'll happen if you
        // fudge the source buffer during execution. Assert and fail instead.
        assert(false && "Expected a getter/setter function");
        return None;
      }
    }

    case ESTree::NodeKind::MethodDefinition: {
      ESTree::Node *constructor = nullptr;
      ESTree::NodeList body{};
      bool success = parseClassBodyImpl(body, constructor, true);
      (void)success;
      assert(
          success && body.size() == 1 &&
          "Unexpected parseClassBodyImpl result");
      auto *node = &*body.begin();
      if (auto *prop = dyn_cast<ESTree::MethodDefinitionNode>(node)) {
        return prop->_value;
      }
      assert(false && "Expected MethodDefinitionNode");
      return None;
    }

    default:
      llvm_unreachable("Asked to parse unexpected node type");
  }
}
} // namespace detail
} // namespace parser
} // namespace hermes
