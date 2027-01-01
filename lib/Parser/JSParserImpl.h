/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_PARSER_JSPARSERIMPL_H
#define HERMES_PARSER_JSPARSERIMPL_H

#include "hermes/AST/Config.h"
#include "hermes/AST/Context.h"
#include "hermes/AST/ESTree.h"
#include "hermes/Parser/JSLexer.h"
#include "hermes/Parser/JSParser.h"
#include "hermes/Parser/PreParser.h"
#include "hermes/Support/Compiler.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/Support/DataTypes.h"
#include "llvh/Support/SaveAndRestore.h"

#include <algorithm>
#include <utility>

namespace hermes {
namespace parser {
namespace detail {

using llvh::ArrayRef;
using llvh::None;
using llvh::Optional;

/// A convenience class to encapsulate passing multiple boolean parameters
/// between parser functions.
class Param {
  unsigned flags_;

 public:
  constexpr Param() : flags_(0) {}
  constexpr explicit Param(unsigned f) : flags_(f) {}

  constexpr Param operator+(Param b) const {
    return Param{flags_ | b.flags_};
  }
  constexpr Param operator-(Param b) const {
    return Param{flags_ & ~(b.flags_)};
  }

  /// \return true if any of the flags in \p p are set in this instance.
  bool has(Param p) const {
    return flags_ & p.flags_;
  }

  /// \return true if all of the flags in \p p are set in this instance.
  bool hasAll(Param p) const {
    return (flags_ & p.flags_) == p.flags_;
  }

  /// \return \p p if at least on of its bits is set in this instance,
  ///   otherwise returns an empty param.
  constexpr Param get(Param p) const {
    return Param{flags_ & p.flags_};
  }

  template <typename... T>
  constexpr Param get(Param p, T... tail) const {
    return Param{get(p).flags_ | get(tail...).flags_};
  }
};

/// If set, "in" is recognized as a binary operator in RelationalExpression.
static constexpr Param ParamIn{1 << 0};
static constexpr Param ParamReturn{1 << 1};
static constexpr Param ParamDefault{1 << 2};
static constexpr Param ParamTagged{1 << 3};

/// An EcmaScript 5.1 parser.
/// It is a standard recursive descent LL(1) parser with no tricks. The only
/// complication, is the need to communicate information to the lexer whether
/// a regexp is allowed or not.
/// We go to some effort to avoid the need for more than one token lookahead
/// for performance. Some things (like recognizing a label) would have been
/// simplified with larger lookahead.
class JSParserImpl {
 public:
  explicit JSParserImpl(
      Context &context,
      std::unique_ptr<llvh::MemoryBuffer> input);

  explicit JSParserImpl(Context &context, uint32_t bufferId, ParserPass pass);

  JSParserImpl(Context &context, llvh::StringRef input)
      : JSParserImpl(
            context,
            llvh::MemoryBuffer::getMemBuffer(input, "JavaScript")) {}

  JSParserImpl(Context &context, llvh::MemoryBufferRef input)
      : JSParserImpl(context, llvh::MemoryBuffer::getMemBuffer(input)) {}

  Context &getContext() {
    return context_;
  }

  JSLexer &getLexer() {
    return lexer_;
  }

  bool isStrictMode() const {
    return lexer_.isStrictMode();
  }

  void setStrictMode(bool mode) {
    lexer_.setStrictMode(mode);
  }

  llvh::SmallVector<UniqueString *, 1> &getSeenDirectives() {
    return seenDirectives_;
  }

  /// \return copies of the directives of the current function, to be stored in
  /// \c PreParsedFunctionInfo safely.
  llvh::SmallVector<llvh::SmallString<24>, 1> copySeenDirectives() const;

  Optional<ESTree::ProgramNode *> parse();

  void seek(SMLoc startPos) {
    lexer_.seek(startPos);
    tok_ = lexer_.advance();
  }

  /// Parse the given buffer id, indexing all functions and storing them in the
  /// \p Context. On failure returns nullptr.
  /// On success, returns a pointer to the \c JSParserImpl object that can be
  /// queried for various attributes of the just pre-parsed file, e.g. static
  /// builtins or magic URLs.
  static std::shared_ptr<JSParserImpl>
  preParseBuffer(Context &context, uint32_t bufferId, bool strict);

  /// Parse the AST of a specified function type at a given starting point.
  /// This is used for lazy compilation to parse and compile the function on
  /// the first call.
  /// \pre the strict mode is that of the code around the function. A method
  ///   starts with its key, which isn't strict if only the method is.
  Optional<ESTree::NodePtr> parseLazyFunction(
      ESTree::NodeKind kind,
      bool paramYield,
      bool paramAwait,
      SMLoc start);

  /// Return true if the parser detected 'use static builtin' directive from the
  /// source.
  bool getUseStaticBuiltin() const {
    return useStaticBuiltin_;
  }

 private:
  /// Called when the parser detects 'use static builtin' directive from the
  /// source.
  void setUseStaticBuiltin() {
    useStaticBuiltin_ = true;
  }

  /// Called during construction to initialize Identifiers used for parsing,
  /// such as "var". The lexer and parser uses these to avoid passing strings
  /// around.
  void initializeIdentifiers();

  /// Current compilation context.
  Context &context_;
  /// The Keywords created by the Context.
  const Keywords &kw_;
  /// Source error and buffer manager.
  SourceErrorManager &sm_;
  /// Source code lexer.
  JSLexer lexer_;
  /// Current token.
  const Token *tok_{};
  /// The current parser mode (see \p ParserPass).
  ParserPass pass_{FullParse};
  /// Function offsets. PreParse mode fills it in, LazyParse mode uses it
  /// to skip spans while parsing.
  PreParsedBufferInfo *preParsed_{nullptr};

  /// Track the parser recursion depth to avoid stack overflow.
  /// We don't have to track it precisely as long as we increment it once in
  /// every possible recursion cycle.
  unsigned recursionDepth_{0};

  /// Self-explanatory: the maximum depth of parser recursion.
  static constexpr unsigned MAX_RECURSION_DEPTH =
#ifdef HERMES_LIMIT_STACK_DEPTH
      128
#elif defined(_MSC_VER) && defined(HERMES_SLOW_DEBUG)
      128
#elif defined(_MSC_VER) && defined(__clang__) && !defined(NDEBUG)
      128
#elif defined(_MSC_VER)
      512
#else
      1024
#endif
      ;

  /// Set when the parser sees the 'use static builtin' directive in any scope.
  bool useStaticBuiltin_{false};

  /// Whether the code around the current function or class is strict. The token
  /// after its `}` must be scanned in that mode, and a lazy function must be
  /// parsed again in it. Only set by SaveFunctionState and ClassStrictModeRAII.
  bool outerStrictMode_{false};

  /// Set when the parser is inside a generator function.
  /// This is used when checking if `yield` is a valid Identifier name.
  bool paramYield_{false};

  /// Set when the parser is inside an async function.
  /// This is used when checking if `await` is a valid Identifier name.
  bool paramAwait_{false};

#if HERMES_PARSE_TS
  /// Whether this is part of a TypeScript declaration or class member with
  /// `declare`. There, for example, a constant needs no initializer, and the
  /// words that are only reserved in strict mode can be names.
  bool inTSAmbientContext_{false};
#else
  static constexpr bool inTSAmbientContext_ = false;
#endif

  /// Appended when the parser has seen an directive being visited in the
  /// current function scope (It's intended to be used with
  /// `SaveFunctionState`).
  /// This is used to store directives for lazy functions in the preParse pass,
  /// so we can recover directive nodes back in the lazyParse pass.
  llvh::SmallVector<UniqueString *, 1> seenDirectives_{};
  /// Index in seenDirectives_ of the first directive of the current function.
  /// Those before it belong to the functions around it.
  unsigned firstFunctionDirective_{0};

  /// Whether the current function is an arrow function.
  /// Only set/restored by SaveFunctionState when entering/exiting a new
  /// function.
  bool isArrowFunction_ = false;

  /// Whether the nearest enclosing non-arrow function contains an arrow
  /// function.
  /// Used only in PreParse phase to send information to SemanticResolver for
  /// from the LazyParse phase.
  /// Only updated by SaveFunctionState.
  ///   * Set to true when entering an arrow function.
  ///   * Set to false when entering a non-arrow function.
  ///   * Unchanged when leaving an arrow function.
  ///   * Restored to previous value when leaving a non-arrow function.
  bool containsArrowFunctions_ = false;

  /// Where `arguments` was last used as an expression, or an invalid location.
  /// An arrow function may use it if this is after the start of the function.
  /// A flag for that would come too late for the parameters: they are parsed
  /// before it is known that they belong to an arrow function.
  /// Used only in PreParse phase to send information to SemanticResolver.
  ///   * Unchanged when leaving an arrow function.
  ///   * Restored to previous value after the parameters and after the body of
  ///     a non-arrow function, which has its own `arguments`.
  ///   * Sometimes set although the arrow function doesn't use the object. That
  ///     only costs an allocation. It happens for a parameter, a variable or a
  ///     label with this name, for an expression in a type or in a declaration
  ///     that has no code, for the predicate of a Flow function in it
  ///     (`%checks(arguments)`), and for uses after the arrow function, because
  ///     this isn't restored when the parser returns to a SavePoint.
  ///   * Not set in four places where Hermes can't use the object: the name of
  ///     a JSX element (`<arguments.X />`), the start of a decorator
  ///     (`@arguments.x`), a pattern of `match`, and the target in
  ///     `({arguments = x} = y)`.
  SMLoc lastArgumentsLoc_{};

#if HERMES_PARSE_JSX
  /// Incremented when inside a JSX tag and decremented when leaving it.
  /// Used to know whether to lex JS values or JSX text.
  uint32_t jsxDepth_{0};

  /// How to scan the token after the outermost JSX element.
  JSLexer::GrammarContext contextAfterJSX_{JSLexer::GrammarContext::AllowDiv};
#endif

#if HERMES_PARSE_FLOW
  bool allowAnonFunctionType_{false};
  Optional<UniqueString *> parseRenderTypeOperator();
#endif
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  bool allowConditionalType_{false};
#endif

  // Certain known identifiers which we need to use when constructing the
  // ESTree or when parsing;
  UniqueString *getIdent_;
  UniqueString *setIdent_;
  UniqueString *initIdent_;
  UniqueString *useStrictIdent_;
  UniqueString *showSourceIdent_;
  UniqueString *hideSourceIdent_;
  UniqueString *sensitiveIdent_;
  UniqueString *useStaticBuiltinIdent_;
  UniqueString *letIdent_;
  UniqueString *ofIdent_;
  UniqueString *fromIdent_;
  UniqueString *asIdent_;
  UniqueString *implementsIdent_;
  UniqueString *interfaceIdent_;
  UniqueString *packageIdent_;
  UniqueString *privateIdent_;
  UniqueString *protectedIdent_;
  UniqueString *prototypeIdent_;
  UniqueString *publicIdent_;
  UniqueString *staticIdent_;
  UniqueString *methodIdent_;
  UniqueString *constructorIdent_;
  UniqueString *yieldIdent_;
  UniqueString *newIdent_;
  UniqueString *importIdent_;
  UniqueString *targetIdent_;
  UniqueString *metaIdent_;
  UniqueString *valueIdent_;
  UniqueString *typeIdent_;
  UniqueString *asyncIdent_;
  UniqueString *argumentsIdent_;
  UniqueString *awaitIdent_;

#if HERMES_PARSE_FLOW

  UniqueString *typeofIdent_;
  UniqueString *declareIdent_;
  UniqueString *protoIdent_;
  UniqueString *opaqueIdent_;
  UniqueString *plusIdent_;
  UniqueString *minusIdent_;
  UniqueString *moduleIdent_;
  UniqueString *exportsIdent_;
  UniqueString *esIdent_;
  UniqueString *commonJSIdent_;
  UniqueString *mixinsIdent_;

  UniqueString *mixedIdent_;
  UniqueString *emptyIdent_;
  UniqueString *boolIdent_;
  UniqueString *voidIdent_;
  UniqueString *nullIdent_;

  UniqueString *mappedTypeOptionalIdent_;
  UniqueString *mappedTypePlusOptionalIdent_;
  UniqueString *mappedTypeMinusOptionalIdent_;

  UniqueString *checksIdent_;
  UniqueString *impliesIdent_;

  UniqueString *componentIdent_;
  UniqueString *hookIdent_;
  UniqueString *rendersIdent_;
  UniqueString *rendersMaybeOperator_;
  UniqueString *rendersStarOperator_;

  UniqueString *matchIdent_;
  UniqueString *underscoreIdent_;

  UniqueString *recordIdent_;
  UniqueString *writeonlyIdent_;
#endif

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  UniqueString *thisIdent_;
  UniqueString *anyIdent_;
  UniqueString *booleanIdent_;
  UniqueString *numberIdent_;
  UniqueString *stringIdent_;
  UniqueString *symbolIdent_;
  UniqueString *bigintIdent_;
  UniqueString *keyofIdent_;
  UniqueString *readonlyIdent_;
  UniqueString *namespaceIdent_;
  UniqueString *isIdent_;
  UniqueString *inferIdent_;
  UniqueString *assertsIdent_;
  UniqueString *outIdent_;
  UniqueString *constIdent_;
  UniqueString *neverIdent_;
  UniqueString *undefinedIdent_;
  UniqueString *unknownIdent_;
#endif
#if HERMES_PARSE_TS
  UniqueString *uniqueIdent_;
  UniqueString *satisfiesIdent_;
#endif

  /// String representation of all tokens.
  UniqueString *tokenIdent_[NUM_JS_TOKENS];

  UniqueString *getTokenIdent(TokenKind kind) const {
    return tokenIdent_[(unsigned)kind];
  }

  /// Allocate an ESTree node of a certain type with supplied location and
  /// construction arguments. All nodes are allocated using the supplied
  /// allocator.
  template <class Node, class StartLoc, class EndLoc>
  Node *setLocation(StartLoc start, EndLoc end, Node *node) {
    node->setStartLoc(getStartLoc(start));
    node->setEndLoc(getEndLoc(end));
    node->setDebugLoc(getStartLoc(start));
    return node;
  }

  /// Sets staart, end and debug lcoations of an ast node.
  template <class Node, class StartLoc, class EndLoc, class DebugLoc>
  Node *setLocation(StartLoc start, EndLoc end, DebugLoc debugLoc, Node *node) {
    node->setStartLoc(getStartLoc(start));
    node->setEndLoc(getEndLoc(end));
    node->setDebugLoc(getStartLoc(debugLoc));
    return node;
  }

  // A group of overrides to extract the start and end location of various
  // objects. The purpose is to allow flexibility when passing the location
  // information to setLocation(). We could pass existing nodes, locations,
  // tokens, or a combination of them.

  static SMLoc getStartLoc(const Token *tok) {
    return tok->getStartLoc();
  }
  static SMLoc getStartLoc(const ESTree::Node *from) {
    return from->getStartLoc();
  }
  static SMLoc getStartLoc(SMLoc loc) {
    return loc;
  }
  static SMLoc getStartLoc(const SMRange &rng) {
    return rng.Start;
  }

  static SMLoc getEndLoc(const Token *tok) {
    return tok->getEndLoc();
  }
  static SMLoc getEndLoc(const ESTree::Node *from) {
    return from->getEndLoc();
  }
  static SMLoc getEndLoc(SMLoc loc) {
    return loc;
  }
  static SMLoc getEndLoc(const SMRange &rng) {
    return rng.End;
  }

  SMLoc getPrevTokenEndLoc() const {
    return lexer_.getPrevTokenEndLoc();
  }

  /// Obtain the next token from the lexer and store it in tok_.
  /// \param grammarContext enable recognizing either "/" and "/=", or a regexp.
  /// \return the source location of the just consumed (previous) token.
  SMRange advance(
      JSLexer::GrammarContext grammarContext = JSLexer::AllowRegExp) {
    SMRange loc = tok_->getSourceRange();
    tok_ = lexer_.advance(grammarContext);
    return loc;
  }

  /// Report an error that one of the specified tokens was expected at the
  /// location of the current token.
  /// \param where (optional) If non-null, it is appended to the error message,
  ///           and is intended to explain the context in which these tokens
  ///           were expected (e.g. "after 'if'")
  /// \param what (optional) If not null, showen as an additional hint about the
  ///           error at the location specified by whatLoc. If whatLoc and the
  ///           current token are on the same line, `what` is not displayed but
  ///           the entire region between the location is emphasized.
  void errorExpected(
      ArrayRef<TokenKind> toks,
      const char *where,
      const char *what,
      SMLoc whatLoc);

  /// Convenience wrapper around errorExpected().
  void errorExpected(
      TokenKind k1,
      const char *where,
      const char *what,
      SMLoc whatLoc) {
    errorExpected(ArrayRef<TokenKind>(k1), where, what, whatLoc);
  }

  /// Convenience wrapper around errorExpected().
  void errorExpected(
      TokenKind k1,
      TokenKind k2,
      const char *where,
      const char *what,
      SMLoc whatLoc) {
    TokenKind toks[] = {k1, k2};
    errorExpected(ArrayRef<TokenKind>(toks, 2), where, what, whatLoc);
  };

  /// Check whether the current token is the specified one and report an error
  /// if it isn't. \returns false if it reported an error.
  /// The extra params \p where, \p what and \p whatLoc are optional and are
  /// documented in errorExpected().
  bool need(TokenKind kind, const char *where, const char *what, SMLoc whatLoc);

  /// Report an error to the SourceErrorManager.
  void error(SMLoc loc, const llvh::Twine &message) {
    sm_.error(loc, message, Subsystem::Parser);
  }

  /// Report an error to the SourceErrorManager.
  void error(SMRange range, const llvh::Twine &message) {
    sm_.error(range, message, Subsystem::Parser);
  }

  /// Report an error using the current token's location.
  void error(const llvh::Twine &msg) {
    error(tok_->getSourceRange(), msg);
  }

  /// Emit an error at the specified source location and range. If the maximum
  /// number of errors has been reached, return false and move the scanning
  /// pointer to EOF.
  /// \return false if too many errors have been emitted and we need to abort.
  bool error(SMLoc loc, SMRange range, const llvh::Twine &msg);

  /// Check whether the current token is the specified one and if it is, consume
  /// it, otherwise an report an error. \returns false if it reported an error.
  /// \param grammarContext enable recognizing either "/" and "/=", or a regexp
  ///     when consuming the next token.
  /// The extra params \p where, \p what and \p whatLoc are optional and are
  /// documented in errorExpected().
  bool eat(
      TokenKind kind,
      JSLexer::GrammarContext grammarContext,
      const char *where,
      const char *what,
      SMLoc whatLoc);

  /// Check whether the current token is the specified one and consume it if so.
  /// \returns true if the token matched.
  bool checkAndEat(
      TokenKind kind,
      JSLexer::GrammarContext grammarContext =
          JSLexer::GrammarContext::AllowRegExp);
  /// Check whether the current token is the specified identifier and consume it
  /// if so. \returns true if the token matched.
  bool checkAndEat(
      UniqueString *ident,
      JSLexer::GrammarContext grammarContext =
          JSLexer::GrammarContext::AllowRegExp);
  /// Check whether the current token is the specified one. \returns true if it
  /// is.
  bool check(TokenKind kind) const {
    return tok_->getKind() == kind;
  }
  /// \return true if the current token is the specified contextual keyword,
  /// which can't contain escapes.
  bool check(UniqueString *ident) const {
    return checkUnescaped(ident);
  }
  /// \return whether \p kind is a word that is only reserved in strict mode.
  /// `let` is one too, but is scanned as an identifier.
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
  /// \return whether a token of the kind \p kind can be a name here. That is an
  /// identifier or, in a `declare`, a word that is only reserved in strict
  /// mode.
  bool isNameKind(TokenKind kind) const {
    return kind == TokenKind::identifier ||
        (inTSAmbientContext_ && isStrictModeReservedWord(kind));
  }
  /// \return whether the current token can be a name here, see isNameKind().
  bool checkName() const {
    return isNameKind(tok_->getKind());
  }
  /// \return whether the current token, which follows `class`, is the name of
  /// the class.
  bool checkClassName() {
    if (!checkName() || !check(TokenKind::rw_implements))
      return checkName();
    // In a `declare`, this can be the name or start the interfaces of a class
    // without a name.
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(llvh::None);
    return optNext &&
        (*optNext == TokenKind::l_brace || *optNext == TokenKind::less);
  }
  /// \param range is the source range of the \p ident, must be valid.
  /// \return true if the \p ident is unescaped.
  static bool isUnescaped(UniqueString *ident, SMRange range) {
    assert(range.isValid() && "range must be valid");
    // Unescaped identifier is the same as the length of the identifier,
    // because the escapes add extra characters.
    size_t tokLen = range.End.getPointer() - range.Start.getPointer();
    return tokLen == ident->str().size();
  }
#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// If the current token is the name of a built-in type like `number`, but has
  /// escapes, report an error.
  /// \return true if it did.
  bool reportEscapedTypeName();
#endif
  /// \return true if the current token is the specified identifier
  /// without any escapes. It checks this by calling isUnescaped().
  bool checkUnescaped(UniqueString *ident) const {
    if (tok_->getKind() != TokenKind::identifier ||
        tok_->getIdentifier() != ident)
      return false;
    return isUnescaped(ident, tok_->getSourceRange());
  }
  /// Check whether the current token is one of the specified ones. \returns
  /// true if it is.
  bool check(TokenKind kind1, TokenKind kind2) const {
    return tok_->getKind() == kind1 || tok_->getKind() == kind2;
  }

  template <typename T>
  inline bool checkN(T t) const {
    return check(t);
  }
  /// Convenience function to compare against more than 2 token kinds. We still
  /// use check() for 2 or 1 kinds because it is more typesafe.
  template <typename Head, typename... Tail>
  inline bool checkN(Head h, Tail... tail) const {
    return check(h) || checkN(tail...);
  }

  /// Check whether the current token is an assignment operator.
  bool checkAssign() const;

  /// The functions for a lookahead ignore errors, and advance() reports them.
  /// At the error limit, the lexer goes to the end of the source, except in a
  /// comment. Then the token that the lookahead has seen doesn't follow.
  /// \return whether the limit has been reached. The parser should stop.
  bool isAtErrorLimit() const {
    return sm_.isErrorLimitReached();
  }

  /// Check whether the current token begins a Declaration.
  bool checkDeclaration() {
    if (checkN(
            TokenKind::rw_function,
            TokenKind::rw_const,
            TokenKind::rw_class,
            TokenKind::at) ||
        (checkUnescaped(asyncIdent_) && checkAsyncFunction()) ||
        checkTSAbstractClass()) {
      return true;
    }

    if (checkUnescaped(letIdent_)) {
      if (isStrictMode()) {
        return true;
      }
      // In loose mode, 'let' requires more work to check.
      // let Identifier
      // let [
      // let {
      // are all starts of 'let' declarations.
      // But 'let' can also be an Identifier in loose mode.
      return lexer_.isLetFollowedByDeclStart();
    }

    if (checkUnescaped(kw_.identUsing)) {
      return lexer_.isUsingFollowedByIdentifier(kw_);
    }

    if (paramAwait_ && checkUnescaped(awaitIdent_) &&
        lexer_.isAwaitUsingFollowedByIdentifier(kw_)) {
      return true;
    }

#if HERMES_PARSE_FLOW
    if (context_.getParseFlow()) {
      if (context_.getParseFlowComponentSyntax() &&
          (checkComponentDeclarationFlow() ||
           (checkUnescaped(asyncIdent_) && checkAsyncComponentFlow()))) {
        return true;
      }
      if (context_.getParseFlowComponentSyntax() &&
          (checkHookDeclarationFlow() ||
           (checkUnescaped(asyncIdent_) && checkAsyncHookFlow()))) {
        return true;
      }
      if (checkRecordDeclarationFlow()) {
        return true;
      }
      if (check(opaqueIdent_)) {
        auto optNext = lexer_.lookahead1(llvh::None);
        return optNext.hasValue() && (*optNext == TokenKind::identifier);
      }
      if (checkN(typeIdent_, interfaceIdent_)) {
        auto optNext = lexer_.lookahead1(llvh::None);
        return optNext.hasValue() && *optNext == TokenKind::identifier;
      }
      if (check(TokenKind::rw_interface)) {
        return true;
      }
      if (check(TokenKind::rw_enum)) {
        return true;
      }
    }
#endif

#if HERMES_PARSE_TS
    if (context_.getParseTS()) {
      if (checkN(
              typeIdent_, interfaceIdent_, namespaceIdent_, kw_.identModule)) {
        auto optNext = lexer_.lookahead1(llvh::None);
        return optNext.hasValue() &&
            (isNameKind(*optNext) ||
             (*optNext == TokenKind::string_literal && check(kw_.identModule)));
      }
      if (check(kw_.identGlobal)) {
        auto optNext = lexer_.lookahead1<false>(llvh::None);
        return optNext.hasValue() && *optNext == TokenKind::l_brace;
      }
      if (check(kw_.identDeclare))
        return checkTSAmbientDeclaration();
      if (check(TokenKind::rw_interface)) {
        return true;
      }
      if (check(TokenKind::rw_enum)) {
        return true;
      }
    }
#endif

    return false;
  }

  /// \return whether the current token shows that `get`, `set` or `async`
  ///   before it is the name of a class member, only for the tokens that
  ///   TypeScript allows there: `get?: T`, `get!: T`.
  bool checkTSNameEnd() const {
#if HERMES_PARSE_TS
    return check(TokenKind::question, TokenKind::exclaim) &&
        context_.getParseTS();
#else
    return false;
#endif
  }

  /// \return whether an abstract class starts at the current token.
  bool checkTSAbstractClass() {
#if HERMES_PARSE_TS
    if (checkUnescaped(kw_.identAbstract) && context_.getParseTS()) {
      OptValue<TokenKind> optNext = lexer_.lookahead1(None);
      return optNext && *optNext == TokenKind::rw_class;
    }
#endif
    return false;
  }

  bool checkDeclareType() {
#if HERMES_PARSE_FLOW
    if (check(declareIdent_)) {
      auto optNext = lexer_.lookahead1(llvh::None);
      if (!optNext)
        return false;
      TokenKind next = *optNext;
      return next == TokenKind::identifier || next == TokenKind::rw_interface ||
          next == TokenKind::rw_var || next == TokenKind::rw_const ||
          next == TokenKind::rw_function || next == TokenKind::rw_class ||
          next == TokenKind::rw_export || next == TokenKind::rw_enum;
    }
#endif
    return false;
  }

  /// Check whether the current token begins a template literal.
  bool checkTemplateLiteral() const {
    return check(TokenKind::no_substitution_template, TokenKind::template_head);
  }

  /// Whether to include the 'of' identifier when checking the end of an
  /// AssignmentExpression.
  enum class OfEndsAssignment { No, Yes };

  /// Check whether the current token can be the token after the end of an
  /// AssignmentExpression.
  /// \param ofEndsAssignment needed because 'of' isn't reserved and can be used
  /// outside a for loop:
  ///    yield of();
  bool checkEndAssignmentExpression(
      OfEndsAssignment ofEndsAssignment = OfEndsAssignment::Yes) const;

  /// Check whether we match 'async [no LineTerminator here] function'.
  /// \pre the current token is 'async'.
  bool checkAsyncFunction();

  /// Performs automatic semicolon insertion and optionally reports an error
  /// if a semicolon is missing and cannot be inserted.
  /// \param optional if set to true, an error will not be reported.
  /// \return false if a semi was not found and it could not be inserted.
  bool eatSemi(bool optional = false);

  /// Process a directive by updating internal flags appropriately. Currently
  /// we only care about "use strict".
  void processDirective(UniqueString *directive);

  /// Check whether the recursion depth has been exceeded, and if so generate
  /// and error and return true.
  /// If the depth has not been exceeded return false.
  /// NOTE: This is intended to stay inline to avoid a function call unless the
  /// depth was actually exceeded.
  inline bool recursionDepthCheck() {
    if (LLVM_LIKELY(recursionDepth_ < MAX_RECURSION_DEPTH)) {
      return false;
    }
    return recursionDepthExceeded();
  }

  /// Generate an error and return true.
  bool recursionDepthExceeded();

  // Parser functions. All of these correspond more or less directly to grammar
  // productions, except in cases where the grammar is ambiguous, but even then
  // the name should be self-explanatory.

  Optional<ESTree::ProgramNode *> parseProgram();
  /// Parse a function declaration, and optionally force an eager parse.
  /// Otherwise, the function will be skipped in lazy mode and a dummy returned.
  /// \param param [Yield]
  /// \return a FunctionDeclarationNode, or in TypeScript a
  ///   TSDeclareFunctionNode if there is no body.
  Optional<ESTree::Node *> parseFunctionDeclaration(
      Param param,
      bool forceEagerly = false);

  /// Parse a function declaration or expression, and optionally force an eager
  /// parse. Otherwise, the function will be skipped in lazy mode and a dummy
  /// returned.
  /// \param param [Yield, Default]
  Optional<ESTree::Node *> parseFunctionHelper(
      Param param,
      bool isDeclaration,
      bool forceEagerly = false);

  /// Parse FormalParameters or UniqueFormalParameters with the leading '(' and
  /// the trailing ')'.
  /// \pre the current token must be '('.
  /// \param[out] paramList populated with the FormalParameters.
  /// \param outerParamAwait the value of paramAwait_ around the function. The
  ///   decorators of the parameters are evaluated there. Only TypeScript has
  ///   them.
  /// \return true on success, false on failure.
  bool parseFormalParameters(
      Param param,
      ESTree::NodeList &paramList,
      bool outerParamAwait = false);

  /// \param param [Yield, Return]
  Optional<ESTree::Node *> parseStatement(Param param);

  enum class AllowImportExport {
    No,
    Yes,
  };

  /// Parse a statement list.
  /// \param param [Yield]
  /// \param until stop parsing when this token is enountered
  /// \param parseDirectives if true, recognize directives in the beginning of
  ///   the block. Specifically, it will recognize "use strict" and enable
  ///   strict mode.
  /// \return a dummy value for consistency.
  template <typename... Tail>
  Optional<bool> parseStatementList(
      Param param,
      TokenKind until,
      bool parseDirectives,
      AllowImportExport allowImportExport,
      ESTree::NodeList &stmtList,
      Tail... otherUntil);

  bool parseStatementListItem(
      Param param,
      AllowImportExport allowImportExport,
      ESTree::NodeList &stmtList);

  /// Parse a statement block.
  /// \param param [Yield, Return]
  /// \param grammarContext context to be used when consuming the closing brace.
  /// \param parseDirectives if true, recognize directives in the beginning of
  ///   the block. Specifically, it will recognize "use strict" and enable
  ///   strict mode.
  /// \param isFunctionBody whether this is the body of a function. If so, go
  ///   back to the mode of the code around it before scanning the token after
  ///   the block.
  Optional<ESTree::BlockStatementNode *> parseBlock(
      Param param,
      JSLexer::GrammarContext grammarContext = JSLexer::AllowRegExp,
      bool parseDirectives = false,
      bool isFunctionBody = false);

  /// Parse a function body. This is a wrapper around parseBlock for the
  /// purposes of lazy parsing.
  /// \param paramYield the value of paramYield at the start of the function,
  ///   used for lazy compilation.
  /// \param paramAwait the value of paramAwait at the start of the function,
  ///   used for lazy compilation.
  /// \param param [Yield]
  Optional<ESTree::BlockStatementNode *> parseFunctionBody(
      Param param,
      bool eagerly,
      bool paramYield,
      bool paramAwait,
      JSLexer::GrammarContext grammarContext = JSLexer::AllowRegExp,
      bool parseDirectives = false);

  /// Parse a declaration.
  /// \param param [Yield]
  /// \param allowExport whether an `export` is allowed after decorators.
  Optional<ESTree::Node *> parseDeclaration(
      Param param,
      AllowImportExport allowExport = AllowImportExport::No);

  /// Report an error if an identifier can't be a reference to a variable here,
  /// because it is `yield` or `let` and reserved.
  /// `await` in an async function is only checked in Sema.
  /// \param range the source range of the identifier.
  /// \param id the name, which was not scanned as a reserved word.
  void checkIdentifierReference(SMRange range, UniqueString *id) {
    if (LLVM_UNLIKELY(id == yieldIdent_ || id == letIdent_))
      checkReservedReference(range, id);
  }
  /// The same, if \p id is one of these words.
  void checkReservedReference(SMRange range, UniqueString *id);

  /// Report an error if \p ident, which was parsed as an expression, can't be a
  /// name in a pattern or a parameter. `yield` and `let` were checked when it
  /// was parsed. But it was not known then that `await` is reserved in the
  /// parameters of an async arrow function.
  void checkReparsedIdentifier(ESTree::IdentifierNode *ident);

  /// Check if the provided string is a valid binding identifier.
  /// Can be used to validate identifiers after we've passed lexing them.
  /// The caller must report any errors if this function returns false.
  /// \param param [Yield]
  /// \param range the source range of the identifier to validate.
  /// \param id the string to be validated.
  /// \param kind the TokenKind provided when the string was lexed.
  /// \return true if \p id is a valid binding identifier.
  bool validateBindingIdentifier(
      Param param,
      SMRange range,
      UniqueString *id,
      TokenKind kind);

  /// Whether a binding pattern includes the type annotation that follows it.
  /// YesOrOptional also allows a `?` before the ':' in TypeScript.
  enum class AllowTypeAnnotation { No, Yes, YesOrOptional };

  /// \param allowTypeAnnotation the value for a binding pattern.
  /// \return the value for the elements of that pattern. They can only have a
  ///   type in Flow.
  AllowTypeAnnotation allowPatternElementType(
      AllowTypeAnnotation allowTypeAnnotation) const {
    return allowTypeAnnotation == AllowTypeAnnotation::No ||
            context_.getParseTS()
        ? AllowTypeAnnotation::No
        : AllowTypeAnnotation::Yes;
  }

  /// ES 2015 12.1
  /// Does not generate an error. It is expected that the caller will do it.
  /// \param param [Yield]
  /// \param allowTypeAnnotation whether a type can follow. `Yes` also allows a
  ///   `?` here.
  Optional<ESTree::IdentifierNode *> parseBindingIdentifier(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation = AllowTypeAnnotation::Yes);
  /// Parse a VariableStatement or LexicalDeclaration.
  /// \param param [In, Yield]
  Optional<ESTree::VariableDeclarationNode *> parseLexicalDeclaration(
      Param param);
  /// Parse a 'using' or 'await using' declaration.
  /// \param param [In, Yield]
  Optional<ESTree::VariableDeclarationNode *> parseUsingDeclaration(
      Param param);
  /// Parse a VariableStatement or LexicalDeclaration.
  /// \param param [Yield]
  Optional<ESTree::VariableDeclarationNode *> parseVariableStatement(
      Param param);

  /// Parse a PrivateName starting with the '#'.
  Optional<ESTree::PrivateNameNode *> parsePrivateName();

  /// Whether to allow binding patterns in the variable declaration.
  enum class VariableDeclAllowPattern { No, Yes };

  /// Parse a list of variable declarations.
  /// \return true on success, false on error.
  /// \param param [In, Yield]
  /// \param declLoc is the location of the `rw_var` token and is used for error
  /// display.
  bool parseVariableDeclarationList(
      Param param,
      ESTree::NodeList &declList,
      SMLoc declLoc,
      VariableDeclAllowPattern allowPattern = VariableDeclAllowPattern::Yes);

  /// \param param [In, Yield]
  /// \param declLoc is the location of the let/var/const token and is used for
  /// error display.
  Optional<ESTree::VariableDeclaratorNode *> parseVariableDeclaration(
      Param param,
      SMLoc declLoc,
      VariableDeclAllowPattern allowPattern);

  /// Ensure that all destructuring declarations in the specified declaration
  /// node are initialized and report errors if they are not.
  void ensureDestructuringInitialized(
      ESTree::VariableDeclarationNode *declNode);

  Optional<ESTree::Node *> parseBindingPattern(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation = AllowTypeAnnotation::Yes);
  Optional<ESTree::ArrayPatternNode *> parseArrayBindingPattern(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation);
  Optional<ESTree::Node *> parseBindingElement(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation = AllowTypeAnnotation::Yes);
  Optional<ESTree::Node *> parseBindingRestElement(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation = AllowTypeAnnotation::Yes);
  /// Parse "'=' Initializer" in a binding pattern.
  Optional<ESTree::AssignmentPatternNode *> parseBindingInitializer(
      Param param,
      ESTree::Node *left);
  Optional<ESTree::ObjectPatternNode *> parseObjectBindingPattern(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation);
  Optional<ESTree::PropertyNode *> parseBindingProperty(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation);
  Optional<ESTree::Node *> parseBindingRestProperty(
      Param param,
      AllowTypeAnnotation allowTypeAnnotation);

  Optional<ESTree::EmptyStatementNode *> parseEmptyStatement();
  /// \param param [Yield, Return]
  Optional<ESTree::Node *> parseExpressionOrLabelledStatement(Param param);
  /// \param param [Yield, Return]
  Optional<ESTree::IfStatementNode *> parseIfStatement(Param param);
  /// \param param [Yield, Return]
  Optional<ESTree::WhileStatementNode *> parseWhileStatement(Param param);
  /// \param param [Yield, Return]
  Optional<ESTree::DoWhileStatementNode *> parseDoWhileStatement(Param param);
  /// \param param [Yield, Return]
  Optional<ESTree::Node *> parseForStatement(Param param);
  Optional<ESTree::ContinueStatementNode *> parseContinueStatement();
  Optional<ESTree::BreakStatementNode *> parseBreakStatement();
  Optional<ESTree::ReturnStatementNode *> parseReturnStatement();
  /// \param param [Yield, Return]
  Optional<ESTree::WithStatementNode *> parseWithStatement(Param param);
  /// \param param [Yield, Return]
  Optional<ESTree::SwitchStatementNode *> parseSwitchStatement(Param param);
  /// \param param [Yield]
  Optional<ESTree::ThrowStatementNode *> parseThrowStatement(Param param);
  /// \param param [Yield, Return]
  Optional<ESTree::TryStatementNode *> parseTryStatement(Param param);
  Optional<ESTree::DebuggerStatementNode *> parseDebuggerStatement();

  Optional<ESTree::Node *> parsePrimaryExpression();
  Optional<ESTree::ArrayExpressionNode *> parseArrayLiteral();
  /// Inner loop of parsing the object property elements.
  /// \param elemList is the output list of object property element nodes.
  /// \return false if there was an error.
  bool parseObjectProperties(ESTree::NodeList &elemList);
  Optional<ESTree::ObjectExpressionNode *> parseObjectLiteral();
  Optional<ESTree::Node *> parseSpreadElement();
  Optional<ESTree::Node *> parsePropertyAssignment(bool eagerly);

  /// Parse a property key which is a string, number or identifier. If it is
  /// neither, reports an error.
  /// \param grammarContext the context for the token after the key.
  Optional<ESTree::Node *> parsePropertyName(
      JSLexer::GrammarContext grammarContext =
          JSLexer::GrammarContext::AllowRegExp);

  /// Parse a template literal starting at either TemplateHead or
  /// NoSubstitutionTemplate.
  /// \param param [Yield, Tagged]
  Optional<ESTree::Node *> parseTemplateLiteral(Param param);

  /// What the substitutions of a template are.
  enum class TemplateSpan { Expression, TypeTS };

  /// Parse the parts of a template, up to its last element, which is still the
  /// current token afterwards.
  /// \param param [Tagged]
  /// \param[out] quasis the elements between the substitutions.
  /// \param[out] substitutions the expressions or types.
  /// \return false if there was an error, which has been reported.
  bool parseTemplateSpans(
      Param param,
      TemplateSpan span,
      ESTree::NodeList &quasis,
      ESTree::NodeList &substitutions);

  Optional<ESTree::FunctionExpressionNode *> parseFunctionExpression(
      bool forceEagerly = false);

  /// Indicates whether we are parsing the callee of a `new` expression.
  /// `new` disallows `?.` optional chains as well as `super(...)` and
  /// `import(...)` callees.
  enum class IsConstructorCall { No, Yes };

  /// Parse OptionalExpression except the MemberExpression production starting
  /// with "new".
  Optional<ESTree::Node *> parseOptionalExpressionExceptNew(
      IsConstructorCall isConstructorCall);

  /// The "tail" of \c parseOptionalExpressionExceptNew(). It parses the
  /// optional MemberExpression following the base PrimaryExpression. It is
  /// ordinarily called by \c parseOptionalExpressionExceptNew(), and also after
  /// parsing "new.target" and "new MemberExpression(args)".
  Optional<ESTree::Node *> parseOptionalExpressionExceptNew_tail(
      IsConstructorCall isConstructorCall,
      SMLoc startLoc,
      ESTree::Node *expr);

  /// \return false on error.
  bool parseArguments(ESTree::NodeList &argList, SMLoc &endLoc);

  /// \param startLoc the start location of the expression
  /// \param objectLoc the location of the object part of the expression and is
  ///     used for error display.
  /// \param seenOptionalChain true if there was a ?. leading up to the
  ///     member select (set by parseOptionalExpressionExceptNew)
  Optional<ESTree::Node *> parseMemberSelect(
      SMLoc startLoc,
      SMLoc objectLoc,
      ESTree::NodePtr expr,
      bool seenOptionalChain);

  /// \param startLoc the start location of the expression, used for error
  ///     display.
  /// \param typeArgs the optional type arguments parsed before the '('.
  /// \param seenOptionalChain true when `?.` is used in the chain leading
  ///     to this call expression
  /// \param optional true when `?.` is used immediately prior to the Arguments.
  Optional<ESTree::Node *> parseCallExpression(
      SMLoc startLoc,
      ESTree::NodePtr expr,
      ESTree::NodePtr typeArgs,
      bool seenOptionalChain,
      bool optional);

  /// Parse a \c NewExpression or a \c OptionalExpression.
  /// After we have recognized "new", there is an apparent ambiguity in the
  /// grammar between \c NewExpression and \c MemberExpression:
  ///
  /// \code
  ///     NewExpression:
  ///         MemberExpression
  ///         new NewExpression
  ///
  ///     MemberExpression:
  ///         new MemberExpression Arguments
  /// \endcode
  ///
  /// The difference is that in the first case there are no arguments to the
  /// constructor.
  /// \param isConstructorCall is Yes when we have already recognized a "new".
  ///     This is used because "new" disallows `?.` before constructor call
  ///     arguments (e.g. `new a?.b()`) as well as `super(...)` and
  ///     `import(...)` callees (which are CallExpressions, not
  ///     MemberExpressions).
  Optional<ESTree::Node *> parseNewExpressionOrOptionalExpression(
      IsConstructorCall isConstructorCall);
  /// Indicates whether we are parsing the argument to a class `extends`.
  enum class IsClassHeritageArgument { No, Yes };
  /// Parse a LHS expression.
  /// \param isClassHeritageArgument is Yes if we are parsing a class `extends`
  /// argument.
  Optional<ESTree::Node *> parseLeftHandSideExpression(
      IsClassHeritageArgument isClassHeritageArgument);
  /// Parse the remainder of a LHS expression after parsing a "new or optional
  /// expression". Includes parsing the type args and call args.
  /// \param isClassHeritageArgument is Yes if we are parsing a class `extends`
  /// argument.
  Optional<ESTree::Node *> parseLeftHandSideExpressionTail(
      SMLoc startLoc,
      ESTree::Node *expr,
      IsClassHeritageArgument isClassHeritageArgument);
  Optional<ESTree::Node *> parsePostfixExpression();
  Optional<ESTree::Node *> parseUnaryExpression();

  /// Convert identifiers to the operator they represent.
  /// Called after each parseUnaryExpression to change identifiers that might be
  /// operators into their corresponding IDENT_OP tokens.
  inline void convertIdentOpIfPossible();

  /// \return whether type arguments start at the current token, after `?.`.
  bool checkOptionalCallTypeArguments() const {
#if HERMES_PARSE_TS
    // It can be `<<`.
    if (checkTSTypeArgumentsStart())
      return true;
#endif
    return check(TokenKind::less) && context_.getParseTypes();
  }

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// \pre the current token is `async`.
  /// \return whether a cast like `async as T` starts here.
  bool checkCastOfAsync();
#endif

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// Count of `recursionDepthExceeded()` hits. Speculative failure memoization
  /// never caches a non-depth-qualified decision if this count changed during
  /// the probe; most speculative/retry passes stop immediately when it changes,
  /// while the Flow+JSX `<` probe still tries `parseTypeParamsFlow()` after a
  /// discarded JSX limit hit and restores this count if type parameters commit.
  /// Probes for type arguments, for TypeScript return types, for typed arrow
  /// functions and for Flow's `infer A extends` and `match` restore it when
  /// they roll back, so in TypeScript a change means that the limit was
  /// reported.
  uint64_t recursionLimitHitCount_{0};

  /// Depth of active speculative parses (`parseConditionalExpression`,
  /// `parseSwitchStatement` `case`, and `parseAssignmentExpression`'s
  /// `async(...)`, TypeScript `<T>(...)` and Flow `<` JSX-vs-generic-arrow
  /// probes). When this returns to 0,
  /// all speculative caches are cleared so entries never outlive a single
  /// top-level speculative construct.
  unsigned speculativeDepth_{0};

  /// Discriminator for failedSpeculativeProbes_ keys (4 bits: values 0..10).
  enum class SpeculativeProbeKind : unsigned {
    ConditionalUsePass2 = 0,
    ConditionalUseAsyncOnly = 1,
    SwitchCasePass1 = 2,
    SwitchCaseCommaNo = 3,
    TypedArrowHeader = 4,
    SwitchCaseFailFast = 5,
    ConditionalFailFast = 6,
    FlowJsxLessUseTypeParams = 7,
    FlowJsxLessFailFast = 8,
    SwitchCaseTailComma = 9,
    ArrowBeforeColon = 10,
  };

  /// Composite key `((locPtr, effectiveExcludeColon), kindAndContextFlags)` for
  /// speculative probe memoization. Encoding the active excluded colon pointer,
  /// outer-reservation flag, and exclusion depth directly in the key lets inner
  /// probes stay memoized even inside an active candidate-colon exclusion.
  using SpeculativeProbeKey =
      std::pair<std::pair<const char *, const char *>, unsigned>;

  /// Key for the result of an attempt to parse something: the location, and the
  /// flags that decide how it is parsed. The parser can read the same location
  /// in different contexts, for example as the body of an async function first
  /// and then as the one of a normal function.
  using AttemptKey = std::pair<const char *, unsigned>;
  /// \return the key of \p loc for the current context.
  AttemptKey makeAttemptKey(SMLoc loc) const {
    unsigned flags = (paramAwait_ ? 1 : 0) | (paramYield_ ? 2 : 0) |
        (isStrictMode() ? 4 : 0);
#if HERMES_PARSE_FLOW
    flags |= allowAnonFunctionType_ ? 8 : 0;
#endif
#if HERMES_PARSE_TS
    flags |= inExtendsTypeTS_ ? 16 : 0;
#endif
    return {loc.getPointer(), flags};
  }

  /// Locations where an attempt to parse something else failed, with the lowest
  /// recursion depth at which it isn't tried again. These constructs can
  /// contain each other, so trying them again at every level would take
  /// exponential time. The locations are those of:
  /// - TypeScript: a '<' that doesn't start type arguments, and a ':' that
  ///   doesn't start a return type.
  /// - Flow: an `extends` after `infer A` that belongs to a conditional type,
  ///   and a `match` that doesn't start a statement.
  llvh::DenseMap<AttemptKey, unsigned> failedAttempts_{};
  /// \return whether an attempt at \p loc has failed before in this context.
  bool hasAttemptFailed(SMLoc loc) const {
    auto it = failedAttempts_.find(makeAttemptKey(loc));
    return it != failedAttempts_.end() && recursionDepth_ >= it->second;
  }
  /// Record that an attempt at \p loc failed in this context.
  /// \param savedRecHits the value of recursionLimitHitCount_ before it. This
  ///   restores it.
  void recordFailedAttempt(SMLoc loc, uint64_t savedRecHits);

  /// Keys for speculative probes whose outcome is already known during the
  /// active speculative parse (without hitting recursion limits).
  llvh::DenseSet<SpeculativeProbeKey> failedSpeculativeProbes_{};

  /// Cached candidate-colon exclusion outcome for a conditional expression.
  struct CachedConditionalExclude {
    /// Excluded `:` token location in the lexer buffer.
    const char *colon;
    /// True when the winning candidate failed (deepest diagnostic) and replay
    /// must still return `None`.
    bool expectFail;
    /// True when `colon` must also be reserved against inner conditionals.
    bool reserveOuter;
    /// True when the first speculative arrow colon seen in Pass 1 was `async`.
    bool firstWasAsync;
  };

  /// Cached candidate-colon exclusion outcome for a switch `case` clause.
  struct CachedCaseExclude {
    /// Excluded `:` token location in the lexer buffer.
    const char *colon;
    /// First comma element index to which `colon` exclusion applies.
    size_t elemIdx;
    /// True when the winning candidate failed (deepest diagnostic) and replay
    /// must still return `None`.
    bool expectFail;
    /// True when `colon` must also be reserved against inner conditionals.
    bool reserveOuter;
  };

  /// Maps a conditional probe key to the `:` excluded when candidate-colon
  /// exclusion won (either succeeded or produced the deepest failure).
  llvh::DenseMap<SpeculativeProbeKey, CachedConditionalExclude>
      conditionalExcludeColon_{};

  /// Maps a switch-case probe key to `{colonPtr, elemIdx, expectFail,
  /// reserveOuter}` when candidate-colon exclusion won.
  llvh::DenseMap<SpeculativeProbeKey, CachedCaseExclude>
      switchCaseExcludeColon_{};

  /// When non-null during `parseSwitchStatement`'s discarding `commaPoints` or
  /// suffix-exclusion `parseColonAndBody()` probe, collects undelimited
  /// statement-level comma keys traversed by `parseExpression` (reset inside
  /// nested blocks, functions, parens, brackets, and templates).
  llvh::SmallVector<SpeculativeProbeKey, 8> *activeCaseTailCommas_{nullptr};

  /// Maps a comma key to the leaf source location where its remaining `case`
  /// body tail failed during a discarding switch-case retry.
  llvh::DenseMap<SpeculativeProbeKey, const char *> failedCaseTailCommas_{};

  /// When non-null (during suffix exclusion), `parseExpression` only
  /// short-circuits on a `failedCaseTailCommas_` entry whose recorded failure
  /// location is `<= caseTailSkipLimit_` (`bestFailLoc`), so a deeper real
  /// error is never dropped or misplaced. When null (`commaPoints` retry), any
  /// cached failure short-circuits immediately (returning `None` with no
  /// diagnostic and `tok_` left on the comma).
  const char *caseTailSkipLimit_{nullptr};

  /// When `parseExpression` short-circuits on a cached comma, holds that
  /// comma's recorded leaf failure location so outer probes propagate the true
  /// failure position rather than the intermediate comma token.
  const char *caseTailShortCircuitLoc_{nullptr};

  /// Minimum `recursionDepth_` at which a Flow+JSX `<` probe's discarded JSX
  /// attempt hit the recursion limit before `parseTypeParamsFlow()` succeeded.
  /// Any later re-entry at `recursionDepth_ >= minDepth` is expected to hit
  /// the same limit and skips directly to `parseTypeParamsFlow()`, while a
  /// shallower re-entry still probes JSX honestly.
  llvh::DenseMap<SpeculativeProbeKey, unsigned> flowJsxRecLimitMinDepth_{};

  /// RAII guard for speculativeDepth_ that clears speculative caches when the
  /// outermost speculative parse finishes.
  class SpeculativeScope {
    JSParserImpl *const parser_;
    bool const active_;

   public:
    explicit SpeculativeScope(JSParserImpl *parser, bool active)
        : parser_(parser), active_(active) {
      if (active_)
        ++parser_->speculativeDepth_;
    }
    ~SpeculativeScope() {
      if (active_ && --parser_->speculativeDepth_ == 0) {
        parser_->failedSpeculativeProbes_.clear();
        parser_->conditionalExcludeColon_.clear();
        parser_->switchCaseExcludeColon_.clear();
        parser_->flowJsxRecLimitMinDepth_.clear();
        parser_->failedCaseTailCommas_.clear();
      }
    }
  };
#endif

  /// Parse a binary expression using a precedence table, in order to decrease
  /// recursion depth.
  Optional<ESTree::Node *> parseBinaryExpression(Param param);

  /// Whether to allow parsing typed arrow functions (with a return type or
  /// predicate). `Speculative` is used on Pass 1 of a conditional consequent or
  /// switch `case` so an invalid parameter list on a return-typed/predicate
  /// arrow fails cleanly instead of committing a broken arrow over the
  /// enclosing `:`. `AsyncOnly` is used before Pass 2 (`No`) when Pass 1's
  /// first speculative return-type `:` belonged to an `async` arrow — it
  /// allows return-type `:` on `async` arrows while disallowing it on
  /// non-async arrows. `BeforeColon` replaces `Speculative` in a conditional
  /// consequent in TypeScript: `(x): T => y` is an arrow function with a return
  /// type only if a `:` follows it. Otherwise its own `:` is the one of the
  /// conditional. `ValidParams` is used in the body of such a function if it
  /// can't be anything else: no `:` has to follow, but the parameters must be
  /// valid. Delimited subexpressions (e.g. `(...)`) reset to `Yes`.
  enum class AllowTypedArrowFunction {
    No,
    Yes,
    Speculative,
    AsyncOnly,
    BeforeColon,
    ValidParams,
  };

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// Monotonic count of speculative return-typed/predicate arrow parameter
  /// failures in parseArrowFunctionExpression().
  uint64_t speculativeParamErrorCount_{0};

  /// Monotonic count of any reparseArrowParameters() errors inside
  /// parseArrowFunctionExpression(). Distinguishes non-fatal parameter errors
  /// from unrelated body errors during Pass 2 recovery.
  uint64_t arrowParamErrorCount_{0};

  /// Tracks speculative return-type/predicate `:` annotations consumed during a
  /// Speculative probe so the enclosing conditional or `case` can either try
  /// AsyncOnly (when the first speculative `:` belonged to an async arrow)
  /// or walk candidate `:` positions right-to-left via `noTypedArrowAtColon_`
  /// when both Pass 1 and Pass 2 fail.
  struct SpeculativeColonTracker {
    bool seenAny = false;
    bool firstWasAsync = false;
    bool sawAsyncColon = false;
    /// Candidate `:` positions consumed as arrow return-type annotations
    /// (tried first during exclusion).
    llvh::SmallVector<const char *, 8> colons{};
    /// Candidate `:` positions consumed as inner conditional separators
    /// (tried second, only when excluding arrow return-type colons fails).
    llvh::SmallVector<const char *, 4> separatorColons{};
    bool hasCandidates() const {
      return !colons.empty() || !separatorColons.empty();
    }
  };

  /// Active tracker for the current Speculative probe, if any.
  SpeculativeColonTracker *speculativeColonTracker_{nullptr};

  /// Maximum nesting depth of multi-candidate colon exclusions (`0..2`) and
  /// single-candidate trailing-colon exclusions (`0..3`) across unparenthesized
  /// conditionals and switch `case` tests.
  static constexpr unsigned kMaxMultiColonExcludeDepth = 2;
  static constexpr unsigned kMaxColonExcludeDepth = 3;

  /// When non-null, forbids consuming this specific `:` token as an arrow
  /// return-type/predicate annotation. When `reserveOuterColon_` is also true,
  /// inner conditionals may not consume it as their own `:` separator either,
  /// reserving it for the enclosing conditional or `case`.
  const char *noTypedArrowAtColon_{nullptr};

  /// True when `noTypedArrowAtColon_` is reserved as the enclosing construct's
  /// own separator (Tier 2/3 exclusion) rather than only excluded as an arrow
  /// return-type annotation (Tier 1 exclusion).
  bool reserveOuterColon_{false};

  /// Current nesting depth of active candidate-colon exclusions (0..3).
  unsigned colonExcludeDepth_{0};

  /// Monotonic count of internal bookkeeping failures caused by hitting a
  /// reserved outer `:` in `parseColonAndAlternate()`. Probes that increment
  /// this counter are never selected as `bestFailLoc` diagnostics.
  uint64_t reservedColonErrorCount_{0};

  /// True while directly parsing the top-level expression inside a
  /// parenthesized expression under Flow (`(expr : Type)`), where a trailing
  /// `:` after a conditional expression may begin a `TypeCastExpression`.
  bool inFlowCastParen_{false};

  /// Return true if the current token is the exact `:` reserved by an
  /// enclosing conditional or `case` candidate-colon exclusion.
  bool isReservedOuterColon() const {
    return reserveOuterColon_ && noTypedArrowAtColon_ &&
        tok_->getStartLoc().getPointer() == noTypedArrowAtColon_;
  }

  /// Return true when `inFlowCastParen_` is active and the current `:` begins a
  /// valid Flow `TypeCastExpression` (`: Type )`). Restores the lexer without
  /// emitting diagnostics or altering `recursionLimitHitCount_`.
  bool canContinueFlowCast();

  /// Return true if \p node is an unresolved arrow-parameter cover node (e.g.
  /// `()`, `(...a)`, `(a,)`, or a TS parameter annotation) that cannot validly
  /// appear in expression position, or has one in a trailing expression slot or
  /// on the left side of an assignment, like `(x: T = 1)`.
  static bool isCoverOnlyExpression(ESTree::Node *root) {
    if (!root)
      return false;
    llvh::SmallVector<ESTree::Node *, 8> worklist;
    worklist.push_back(root);
    while (!worklist.empty()) {
      ESTree::Node *node = worklist.pop_back_val();
      if (!node)
        continue;
      if (llvh::isa<ESTree::CoverEmptyArgsNode>(node) ||
          llvh::isa<ESTree::CoverRestElementNode>(node) ||
          llvh::isa<ESTree::CoverTrailingCommaNode>(node) ||
          llvh::isa<ESTree::CoverTypedIdentifierNode>(node)) {
        return true;
      }
      if (auto *seq = llvh::dyn_cast<ESTree::SequenceExpressionNode>(node)) {
        for (auto &elem : seq->_expressions)
          worklist.push_back(&elem);
      } else if (
          auto *assign =
              llvh::dyn_cast<ESTree::AssignmentExpressionNode>(node)) {
        worklist.push_back(assign->_left);
        worklist.push_back(assign->_right);
      } else if (
          auto *yieldExpr = llvh::dyn_cast<ESTree::YieldExpressionNode>(node)) {
        worklist.push_back(yieldExpr->_argument);
      } else if (
          auto *arrow =
              llvh::dyn_cast<ESTree::ArrowFunctionExpressionNode>(node)) {
        worklist.push_back(arrow->_body);
      } else if (
          auto *cond =
              llvh::dyn_cast<ESTree::ConditionalExpressionNode>(node)) {
        worklist.push_back(cond->_consequent);
        worklist.push_back(cond->_alternate);
#if HERMES_PARSE_TS
      } else if (
          auto *cast = llvh::dyn_cast<ESTree::TSTypeAssertionNode>(node)) {
        worklist.push_back(cast->_expression);
#endif
      }
    }
    return false;
  }

  /// Return true if a `:` that looks like the start of the return type of an
  /// arrow function under \p allow can still turn out to be something else when
  /// parseArrowFunctionExpression() checks the parameters or parses the body.
  static bool canRejectTypedArrow(AllowTypedArrowFunction allow) {
    return allow == AllowTypedArrowFunction::BeforeColon ||
        allow == AllowTypedArrowFunction::ValidParams;
  }

  /// Return true if TypeScript takes \p leftExpr for the parameters of an arrow
  /// function without looking at what follows it. It only checks the first
  /// parameter: `()`, `(...x)`, `(x: T)` and `(x?)`, but not `(x, y: T)`.
  static bool startsLikeArrowParameters(ESTree::Node *leftExpr) {
    if (auto *seq = llvh::dyn_cast<ESTree::SequenceExpressionNode>(leftExpr))
      leftExpr = &seq->_expressions.front();
    if (auto *assign =
            llvh::dyn_cast<ESTree::AssignmentExpressionNode>(leftExpr))
      leftExpr = assign->_left;
    if (auto *typed =
            llvh::dyn_cast<ESTree::CoverTypedIdentifierNode>(leftExpr))
      return llvh::isa<ESTree::IdentifierNode>(typed->_left);
    return llvh::isa<ESTree::CoverEmptyArgsNode>(leftExpr) ||
        llvh::isa<ESTree::CoverRestElementNode>(leftExpr);
  }

  /// Return true if the current `:` token may start an arrow return-type or
  /// predicate annotation under \p allow and \p isAsync.
  bool canParseTypedArrowColon(AllowTypedArrowFunction allow, bool isAsync)
      const {
    if (allow == AllowTypedArrowFunction::No)
      return false;
    if (allow == AllowTypedArrowFunction::AsyncOnly && !isAsync)
      return false;
    if (noTypedArrowAtColon_ &&
        tok_->getStartLoc().getPointer() == noTypedArrowAtColon_)
      return false;
    return true;
  }

  /// Record a committed speculative return-type/predicate `:` into the active
  /// SpeculativeColonTracker, if any.
  void recordSpeculativeColon(const char *colonPtr, bool isAsync) {
    if (!speculativeColonTracker_)
      return;
    if (!speculativeColonTracker_->seenAny) {
      speculativeColonTracker_->seenAny = true;
      speculativeColonTracker_->firstWasAsync = isAsync;
    }
    if (isAsync)
      speculativeColonTracker_->sawAsyncColon = true;
    auto it = std::lower_bound(
        speculativeColonTracker_->colons.begin(),
        speculativeColonTracker_->colons.end(),
        colonPtr);
    if (it == speculativeColonTracker_->colons.end() || *it != colonPtr)
      speculativeColonTracker_->colons.insert(it, colonPtr);
  }

  /// Record a `:` consumed as an inner conditional separator into \p dst in
  /// source order without altering `seenAny`/`firstWasAsync`/`sawAsyncColon`,
  /// so an enclosing conditional or `case` can reserve that `:` if needed.
  static void recordSpeculativeSeparatorColon(
      SpeculativeColonTracker *dst,
      const char *colonPtr) {
    if (!dst || !colonPtr)
      return;
    auto it = std::lower_bound(
        dst->separatorColons.begin(), dst->separatorColons.end(), colonPtr);
    if (it == dst->separatorColons.end() || *it != colonPtr)
      dst->separatorColons.insert(it, colonPtr);
  }

  /// Merge candidate `:` positions from a child tracker into \p dst in source
  /// order.
  static void appendSpeculativeColons(
      SpeculativeColonTracker *dst,
      const SpeculativeColonTracker &src) {
    if (!dst || !src.hasCandidates())
      return;
    if (src.seenAny && !dst->seenAny) {
      dst->seenAny = true;
      dst->firstWasAsync = src.firstWasAsync;
    }
    if (src.sawAsyncColon)
      dst->sawAsyncColon = true;
    for (const char *c : src.colons) {
      auto it = std::lower_bound(dst->colons.begin(), dst->colons.end(), c);
      if (it == dst->colons.end() || *it != c)
        dst->colons.insert(it, c);
    }
    for (const char *c : src.separatorColons) {
      auto it = std::lower_bound(
          dst->separatorColons.begin(), dst->separatorColons.end(), c);
      if (it == dst->separatorColons.end() || *it != c)
        dst->separatorColons.insert(it, c);
    }
  }
#endif

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// Call \p parse, which parses an arrow function with parameters and a return
  /// type that have been parsed already, and returns nullptr if it turns out
  /// not to be one. In that case the speculative `:` positions in it are
  /// forgotten.
  /// \param colonPtr the `:` before the return type.
  template <typename ParseFn>
  Optional<ESTree::Node *>
  parseRejectableTypedArrow(const char *colonPtr, bool isAsync, ParseFn parse) {
    SpeculativeColonTracker *outer = speculativeColonTracker_;
    SpeculativeColonTracker tracker{};
    Optional<ESTree::Node *> optArrow;
    {
      llvh::SaveAndRestore<SpeculativeColonTracker *> saveTracker(
          speculativeColonTracker_, outer ? &tracker : nullptr);
      recordSpeculativeColon(colonPtr, isAsync);
      optArrow = parse();
    }
    if (!optArrow || *optArrow)
      appendSpeculativeColons(outer, tracker);
    return optArrow;
  }
#endif

  /// Whether to parse CoverTypedIdentifier nodes when seeing a `:`.
  /// These can only be used as typed parameters in certain contexts.
  enum class CoverTypedParameters { No, Yes };

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// Pack a speculative probe key from its kind (bits 0..3), lexer buffer
  /// pointer, effective active excluded colon pointer, and all parser context
  /// flags that can affect the probe's result (bits 4..17, zero overlap).
  SpeculativeProbeKey makeSpeculativeProbeKey(
      SpeculativeProbeKind kind,
      const char *locPtr,
      Param param,
      CoverTypedParameters cover,
      AllowTypedArrowFunction allow) const {
    const char *effExclude =
        (noTypedArrowAtColon_ && locPtr <= noTypedArrowAtColon_)
        ? noTypedArrowAtColon_
        : nullptr;
    bool effReserve = effExclude != nullptr && reserveOuterColon_;
    unsigned flags = static_cast<unsigned>(kind) |
        (param.has(ParamIn) ? (1u << 4) : 0u) | (paramYield_ ? (1u << 5) : 0u) |
        (paramAwait_ ? (1u << 6) : 0u) | (static_cast<unsigned>(cover) << 7) |
        (static_cast<unsigned>(allow) << 8) |
        (isStrictMode() ? (1u << 11) : 0u) | (effReserve ? (1u << 12) : 0u) |
        (inFlowCastParen_ ? (1u << 13) : 0u) |
        ((colonExcludeDepth_ & 3u) << 14) |
        (noTypedArrowAtColon_ ? (1u << 16) : 0u);
#if HERMES_PARSE_TS
    flags |= inExtendsTypeTS_ ? (1u << 17) : 0u;
#endif
    return {{locPtr, effExclude}, flags};
  }
#endif

  Optional<ESTree::Node *> parseConditionalExpression(
      Param param = ParamIn,
      CoverTypedParameters coverTypedParameters = CoverTypedParameters::Yes,
      AllowTypedArrowFunction allowTypedArrowFunction =
          AllowTypedArrowFunction::Yes);
  Optional<ESTree::YieldExpressionNode *> parseYieldExpression(
      Param param = ParamIn,
      AllowTypedArrowFunction allowTypedArrowFunction =
          AllowTypedArrowFunction::Yes);

  bool parseDecoratorList(ESTree::NodeList &list);
  Optional<ESTree::DecoratorNode *> parseDecorator();

  /// Parse a class declaration that starts with decorators. They can also be
  /// before an `export`, or before a `declare` in TypeScript.
  /// \param param [Default], which allows only a class after the decorators.
  /// \param allowExport whether an `export` is allowed here.
  Optional<ESTree::Node *> parseDecoratedDeclaration(
      Param param,
      AllowImportExport allowExport);

  /// Parse a class declaration after its decorators.
  /// \param param [Default]
  /// \param startLoc the start of the declaration, with the decorators.
  Optional<ESTree::Node *> parseClassDeclaration(
      Param param,
      SMLoc startLoc,
      ESTree::NodeList &&decorators);
  Optional<ESTree::ClassExpressionNode *> parseClassExpression();

  enum class ClassParseKind { Declaration, Expression };

  /// Parse the class starting after the name (which is optional).
  /// \param name the name if provided, nullptr if otherwise.
  /// \param if the name is provided, the type params if provided, nullptr
  /// otherwise.
  /// \param kind whether the class is a declaration or expression.
  /// \param decorators the decorator list, empty if no decorators.
  Optional<ESTree::Node *> parseClassTail(
      SMLoc startLoc,
      ESTree::Node *name,
      ESTree::Node *typeParams,
      ClassParseKind kind,
      ESTree::NodeList &&decorators);

  /// Parse the body of a class.
  /// \param startLoc the start of the class, for errors.
  /// \param grammarContext context to use when consuming the closing brace.
  Optional<ESTree::ClassBodyNode *> parseClassBody(
      SMLoc startLoc,
      JSLexer::GrammarContext grammarContext);

  /// Inner loop of parsing the class body.
  /// \param body is the output list of class element nodes.
  /// \param[in/out] constructor is the constructor node that has been parsed
  ///  already, or nullptr if there's none.
  /// \param eagerly force non-lazy parsing.
  /// \return false if there was an error.
  bool parseClassBodyImpl(
      ESTree::NodeList &body,
      ESTree::Node *&constructor,
      bool eagerly);

  /// \param startRange the first token of the element, or its modifiers.
  /// \param staticRange the token `static`, if it is the last one before the
  ///   current token, and can therefore be the name. In TypeScript, it isn't.
  /// \param tsModifiers a \c TSModifiersNode in TypeScript, otherwise null.
  Optional<ESTree::Node *> parseClassElement(
      bool isStatic,
      SMRange startRange,
      SMRange staticRange,
      bool declare,
      ESTree::Node *tsModifiers,
      ESTree::NodeList &&decorators,
      bool eagerly = false);

  /// Reparse the specified node as arrow function parameter list and store the
  /// parameter list in \p paramList. Print an error and return false on error,
  /// otherwise return true.
  /// \param hasNewLine whether there is a newline between `async` and the
  /// parameters. Only used if \p node starts with `async`.
  /// \param[in/out] isAsync the arrow function is async. The caller may already
  /// know this prior to calling this function, in which case `true` should be
  /// passed. Otherwise, this function will try to reparse a call expression
  /// into an async arrow function.
  bool reparseArrowParameters(
      ESTree::Node *node,
      bool hasNewLine,
      ESTree::NodeList &paramList,
      bool &isAsync);

  /// \param hasNewLine whether there is a newline between `async` and the
  ///   parameters. Only used if \p leftExpr starts with `async`.
  /// \param forceAsync set to true when it is already known that the arrow
  ///   function expression is 'async'. This occurs when there are no parens
  ///   around the argument list.
  /// \param forceEagerly force any arrow functions to be eagerly parsed.
  /// \return nullptr if it isn't an arrow function after all. This happens only
  ///   if canRejectTypedArrow() and \p returnType is set. The caller must
  ///   discard the messages then.
  Optional<ESTree::Node *> parseArrowFunctionExpression(
      Param param,
      bool forceEagerly,
      ESTree::Node *leftExpr,
      bool hasNewLine,
      ESTree::Node *typeParams,
      ESTree::Node *returnType,
      ESTree::Node *predicate,
      SMLoc startLoc,
      AllowTypedArrowFunction allowTypedArrowFunction,
      bool forceAsync);

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// Try to parse a typed arrow function starting at `async`, or in TypeScript
  /// also at the `<` of its type parameters, forwarding \p forceEagerly and
  /// \p allowTypedArrowFunction to parseArrowFunctionExpression().
  /// Return-type/predicate `:` annotations are parsed only when
  /// \p allowTypedArrowFunction != No; generic `<T>` headers remain enabled so
  /// Pass 2 preserves type parameters.
  /// \param mustMatch whether it can only be an arrow function, so that all
  ///   errors are reported.
  /// Sets \p matched to true once committed to the arrow parse, so a None
  /// return is a real parse error rather than a failed probe.
  Optional<ESTree::Node *> tryParseTypedArrowFunction(
      Param param,
      bool forceEagerly,
      AllowTypedArrowFunction allowTypedArrowFunction,
      bool mustMatch,
      bool &matched);
#endif

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  /// Attempt to parse a CoverTypedIdentifierNode which consists of a
  /// node which may be an arrow parameter, a colon, and a type.
  /// \param test the LHS of the potential CoverTypedIdentifierNode.
  /// \param optional whether the potential CoverTypedIdentifierNode is
  /// optional, meaning there was a question mark preceding the type annotation
  /// \return nullptr if there was no error but attempting to parse the
  ///   node is not possible because \p test can't be a formal parameter,
  ///   or there wasn't a colon in the first place, None on error.
  Optional<ESTree::Node *> tryParseCoverTypedIdentifierNode(
      ESTree::Node *test,
      bool optional);
#endif

  /// Reparse an element of an array or object pattern, without its initializer.
  /// \param inDecl whether this is a declaration context or assignment.
  Optional<ESTree::Node *> reparsePatternElement(
      ESTree::Node *node,
      bool inDecl);

  /// Reparse an ArrayExpression into an ArrayPattern.
  /// \param inDecl whether this is a declaration context or assignment.
  Optional<ESTree::Node *> reparseArrayAsignmentPattern(
      ESTree::ArrayExpressionNode *AEN,
      bool inDecl);

  /// Reparse an ObjectExpression into an ObjectPattern.
  /// \param inDecl whether this is a declaration context or assignment.
  Optional<ESTree::Node *> reparseObjectAssignmentPattern(
      ESTree::ObjectExpressionNode *OEN,
      bool inDecl);

  /// Report an error if an element of the pattern \p node can't be declared.
  /// It was converted as the target of an assignment, like `[(x), y.z] = 1`,
  /// where other elements are allowed than in the parameters of an arrow
  /// function. A pattern that was parsed as a binding pattern is only checked
  /// for `await`.
  void checkBindingPattern(ESTree::Node *node);

  /// Reparse an ArrayExpression or ObjectExpression into ArrayPattern or
  /// ObjectPattern.
  /// \param inDecl whether this is a declaration context or assignment.
  Optional<ESTree::Node *> reparseAssignmentPattern(
      ESTree::Node *node,
      bool inDecl);

  /// \param forceEagerly force any arrow functions to be eagerly parsed.
  /// \param allowGenericArrow false only during the Flow JSX probe on `<` so
  ///   it does not re-enter the generic-arrow branch while preserving \p
  ///   allowTypedArrowFunction for the rest of the expression.
  Optional<ESTree::Node *> parseAssignmentExpression(
      Param param = ParamIn,
      bool forceEagerly = false,
      AllowTypedArrowFunction allowTypedArrowFunction =
          AllowTypedArrowFunction::Yes,
      CoverTypedParameters coverTypedParameters = CoverTypedParameters::Yes,
      ESTree::Node *typeParams = nullptr,
      bool allowGenericArrow = true);

  /// Parse a comma-separated Expression.
  Optional<ESTree::Node *> parseExpression(
      Param param = ParamIn,
      CoverTypedParameters coverTypedParameters = CoverTypedParameters::Yes);

  /// Parse a FromClause and return the string literal representing the source.
  Optional<ESTree::StringLiteralNode *> parseFromClause();

  bool parseWithClause(ESTree::NodeList &attributes);

  /// Parse a FromClause, and the WithClause after it if there is one.
  /// \param[out] attributes the nodes of the attributes in the WithClause.
  /// \return the string literal representing the source.
  Optional<ESTree::StringLiteralNode *> parseFromAndWithClause(
      ESTree::NodeList &attributes);

  Optional<ESTree::Node *> parseImportDeclaration();

  /// \return the kind of the import.
  Optional<UniqueString *> parseImportClause(ESTree::NodeList &specifiers);

  Optional<ESTree::Node *> parseNameSpaceImport();
  bool parseNamedImports(ESTree::NodeList &specifiers);
  Optional<ESTree::ImportSpecifierNode *> parseImportSpecifier(SMLoc importLoc);

  /// The names in an import or export specifier.
  struct SpecifierNames {
    /// Whether the specifier starts with the modifier `type`.
    bool isType;
    /// The first name.
    ESTree::IdentifierNode *name;
    /// The kind of the token of name.
    TokenKind nameKind;
    /// The name after `as`, or name if there is none.
    ESTree::IdentifierNode *alias;
    /// The kind of the token of alias.
    TokenKind aliasKind;
  };

  /// Parse the names in an import or export specifier.
  /// \param allowType whether `type` can be a modifier.
  /// \param where, what, whatLoc describe the specifier in error messages, as
  ///   in errorExpected().
  Optional<SpecifierNames> parseSpecifierNames(
      bool allowType,
      const char *where,
      const char *what,
      SMLoc whatLoc);

  Optional<ESTree::Node *> parseExportDeclaration();

  /// \param[out] specifiers the list of parsed specifiers.
  /// \param[out] invalids ranges of potentially invalid exported symbols,
  ///             only if the clause is eventually followed by a FromClause.
  bool parseExportClause(
      ESTree::NodeList &specifiers,
      llvh::SmallVectorImpl<SMRange> &invalids);

  /// \param[out] invalids ranges of potentially invalid exported symbols,
  ///             only if the clause is eventually followed by a FromClause.
  ///             Appended to if an exported name may be invalid.
  Optional<ESTree::Node *> parseExportSpecifier(
      SMLoc exportLoc,
      llvh::SmallVectorImpl<SMRange> &invalids);

  /// If the current token can be recognised as a directive (ES5.1 14.1),
  /// process the directive and return the allocated directive statement.
  /// Note that this function never needs to returns an error.
  /// \param prologueLoc the start of the first directive.
  /// \return the allocated directive statement if this is a directive, or
  ///    null if it isn't.
  ESTree::ExpressionStatementNode *parseDirective(SMLoc prologueLoc);

#if HERMES_PARSE_JSX
  /// Parse a JSX element or fragment that isn't a child of another one.
  /// \param grammarContext how to scan the token after it.
  Optional<ESTree::Node *> parseJSX(
      JSLexer::GrammarContext grammarContext =
          JSLexer::GrammarContext::AllowDiv);
  Optional<ESTree::Node *> parseJSXElement(SMLoc start);
  Optional<ESTree::Node *> parseJSXFragment(SMLoc start);

  Optional<ESTree::JSXOpeningElementNode *> parseJSXOpeningElement(SMLoc start);
  Optional<ESTree::Node *> parseJSXSpreadAttribute();
  Optional<ESTree::Node *> parseJSXAttribute();

  /// \param children populated with the JSX children.
  /// \return the JSXClosingElement or JSXClosingFragment.
  Optional<ESTree::Node *> parseJSXChildren(ESTree::NodeList &children);
  Optional<ESTree::Node *> parseJSXChildExpression(SMLoc start);

  /// Consume the `>` at the end of an element or fragment.
  void advanceAfterJSXElement();

  /// Parse JSXClosingElement or JSXClosingFragment.
  Optional<ESTree::Node *> parseJSXClosing(SMLoc start);

  enum class AllowJSXMemberExpression { No, Yes };

  /// \param allowMemberExpression whether JSXMemberExpression (foo.bar) is a
  /// valid parse of the JSXElementName.
  Optional<ESTree::Node *> parseJSXElementName(
      AllowJSXMemberExpression allowJSXMemberExpression);
#endif

#if HERMES_PARSE_FLOW || HERMES_PARSE_TS
  enum class AllowAnonFunctionType { No, Yes };

  /// The current token is a part of a type. Report it if it is a number like
  /// `010`. The lexer only does that if the number doesn't start a line,
  /// because it could be the next statement.
  void checkNumberInType();

  Optional<ESTree::Node *> parseTypeAnnotation(
      Optional<SMLoc> wrappedStart = None,
      AllowAnonFunctionType allowAnonFunctionType =
          AllowAnonFunctionType::Yes) {
    assert(context_.getParseFlow() || context_.getParseTS());
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow())
      return parseTypeAnnotationFlow(wrappedStart, allowAnonFunctionType);
#endif
#if HERMES_PARSE_TS
    return parseTypeAnnotationTS(wrappedStart);
#endif
    llvm_unreachable("Must be parsing types");
  }

  Optional<ESTree::Node *> parseReturnTypeAnnotation(
      Optional<SMLoc> wrappedStart = None,
      AllowAnonFunctionType allowAnonFunctionType =
          AllowAnonFunctionType::Yes) {
    assert(context_.getParseFlow() || context_.getParseTS());
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow())
      return parseReturnTypeAnnotationFlow(wrappedStart, allowAnonFunctionType);
#endif
#if HERMES_PARSE_TS
    return parseReturnTypeAnnotationTS(wrappedStart);
#endif
    llvm_unreachable("Must be parsing types");
  }

  Optional<ESTree::Node *> parseTypeArguments() {
    assert(context_.getParseFlow() || context_.getParseTS());
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow())
      return parseTypeArgsFlow();
#endif
#if HERMES_PARSE_TS
    return parseTSTypeArguments();
#endif
    llvm_unreachable("Must be parsing types");
  }

  Optional<ESTree::Node *> parseTypeParameters() {
    assert(context_.getParseFlow() || context_.getParseTS());
#if HERMES_PARSE_FLOW
    if (context_.getParseFlow())
      return parseTypeParamsFlow();
#endif
#if HERMES_PARSE_TS
    return parseTSTypeParameters();
#endif
    llvm_unreachable("Must be parsing types");
  }
#endif

#if HERMES_PARSE_FLOW
  enum class AllowReservedName { No, Yes };

  /// Allow parsing the initial part of an identifier + type annotation pair.
  /// Used for the following syntax structure:
  ///   IdentifierName: TypeAnnotation
  ///   IdentifierName?: TypeAnnotation
  ///   TypeAnnotation
  ///   ^
  /// The words that start a type, like `component`, can also be the name:
  ///   type T = (component()) => void;
  ///             ^
  ///   type T = (component: component()) => void;
  ///             ^
  /// Then it isn't a valid type, so this looks for the colon first.
  /// \param allowReservedName whether the name can be `interface`, `typeof` or
  ///   `void`. That isn't so for the parameters of a function type.
  /// \return the type. The one of a name is a type that
  ///   reparseTypeAnnotationAsIdentifierFlow() can convert.
  Optional<ESTree::Node *> parseTypeAnnotationBeforeColonFlow(
      AllowReservedName allowReservedName);
  /// \return whether the current token is `component`, `hook` or `renders`, and
  ///   these start a type.
  bool checkComponentTypeWordFlow();
  /// \return whether the word `hook` starts a type like `hook () => A`. If not,
  ///   it is the name of a type.
  /// \pre the current token is `hook`.
  bool checkHookTypeFlow();
  /// Consume a word that is or starts a type, like `true` or `component`, as a
  /// name.
  /// \return a type for reparseTypeAnnotationAsIdentifierFlow().
  ESTree::Node *parseTypeOperatorAsNameFlow();
  /// \param wrappedStart if set, the type annotation should be wrapped in a
  /// TypeAnnotationNode starting at this location. If not set, the type
  /// annotation should not be wrapped in a TypeAnnotationNode.
  Optional<ESTree::Node *> parseTypeAnnotationFlow(
      Optional<SMLoc> wrappedStart = None,
      AllowAnonFunctionType allowAnonFunctionType = AllowAnonFunctionType::Yes);
  /// \param wrappedStart if set, the type annotation should be wrapped in a
  /// TypeAnnotationNode starting at this location. If not set, the type
  /// annotation should not be wrapped in a TypeAnnotationNode.
  Optional<ESTree::Node *> parseReturnTypeAnnotationFlow(
      Optional<SMLoc> wrappedStart = None,
      AllowAnonFunctionType allowAnonFunctionType = AllowAnonFunctionType::Yes);

  Optional<ESTree::Node *> parseFlowDeclaration();
  Optional<ESTree::Node *> parseDeclareFLow(SMLoc start);
  bool checkComponentDeclarationFlow();
  bool checkAsyncComponentFlow();
  Optional<ESTree::Node *> parseComponentDeclarationFlow(
      SMLoc start,
      bool declare,
      bool isAsync = false);
  bool checkHookDeclarationFlow();
  bool checkAsyncHookFlow();
  Optional<ESTree::Node *> parseHookDeclarationFlow(
      SMLoc start,
      bool isAsync = false);

  /// This is for parsing the `renders` clause that comes after component
  /// declarations, declared components, and component types, but not for
  /// standalone render types. It assumes that you've already checked that there
  /// is a `renders` clause.
  Optional<ESTree::Node *> parseComponentRenderTypeFlow(bool componentType);

  /// Parse ComponentParameters with the leading '(' and the trailing ')'.
  /// \pre the current token must be '('. \param[out] paramList populated
  /// with the ComponentParameters. \return true on success, false on failure.
  bool parseComponentParametersFlow(Param param, ESTree::NodeList &paramList);
  Optional<ESTree::Node *> parseComponentParameterFlow(Param param);

  Optional<ESTree::Node *> parseComponentTypeAnnotationFlow();
  /// Parse ComponentTypeParameters with the leading '(' and the trailing ')'.
  /// \pre the current token must be '('. \param[out] paramList populated
  /// with the ComponentTypeParameters.
  /// \return the rest parameter if it exists, nullptr otherwise. None still
  /// indicates an error.
  Optional<ESTree::Node *> parseComponentTypeParametersFlow(
      Param param,
      ESTree::NodeList &paramList);
  Optional<ESTree::Node *> parseComponentTypeRestParameterFlow(Param param);
  Optional<ESTree::Node *> parseComponentTypeParameterFlow(Param param);

  /// Checks if we are *maybe* at the start of a Flow match expression or
  /// statement: `match` [no LineTerminator here]  `(`
  bool checkMaybeFlowMatch() {
    if (!check(matchIdent_))
      return false;
    return checkMaybeFlowMatchSlowPath();
  }
  bool checkMaybeFlowMatchSlowPath();
  /// Validate and process an argument list into a sequence expression for
  /// use as the argument to a match statement or expression.
  ESTree::Node *reparseArgumentsAsMatchArgumentFlow(
      SMRange range,
      ESTree::NodeList &&argList);
  /// Attempt to parse a 'match' statement. Rollback if not successful.
  /// \pre `checkMaybeFlowMatch()` is true, meaning the current token and
  /// following token are: `match` [no LineTerminator here]  `(`
  /// \return nullptr if there was no error but attempting to parse the match
  /// statement is not possible as `match` followed by Arguments, `match (...)`,
  /// was not followed by a curly brace: [no LineTerminator here]  `{`.
  /// None on error.
  Optional<ESTree::Node *> tryParseMatchStatementFlow(Param param);
  /// Parse either a 'match' expression, or a call to an identifier
  /// of the name 'match'.
  Optional<ESTree::Node *> parseMatchCallOrMatchExpressionFlow();
  Optional<ESTree::Node *> parseMatchExpressionFlow(
      SMLoc start,
      ESTree::Node *argument);
  Optional<ESTree::Node *> parseMatchCaseGuardFlow();
  Optional<ESTree::Node *> parseMatchPatternFlow();
  Optional<ESTree::Node *> parseMatchSubpatternFlow();
  Optional<ESTree::IdentifierNode *> parseMatchBindingIdentifierFlow();
  Optional<ESTree::MatchBindingPatternNode *> parseMatchBindingPatternFlow();
  Optional<ESTree::Node *> parseMatchRestPatternFlow();
  Optional<ESTree::Node *> parseMatchObjectPatternFlow();
  Optional<ESTree::Node *> parseMatchInstanceObjectPatternFlow();
  /// Helper to parse the common structure of properties and rest for both
  /// parseMatchObjectPatternFlow and parseMatchInstanceObjectPatternFlow.
  /// \param[out] properties populated with the parsed properties.
  /// \param[out] rest populated with the optional rest pattern.
  /// \return true on success, false on error.
  bool parseMatchObjectPatternPropertiesFlow(
      SMLoc start,
      ESTree::NodeList &properties,
      ESTree::Node *&rest);
  Optional<ESTree::Node *> parseMatchArrayPatternFlow();

  /// Checks if we are at the start of a Flow record declaration:
  /// `record` [no LineTerminator here] <Identifier>
  bool checkRecordDeclarationFlow();
  Optional<ESTree::Node *> parseRecordDeclarationFlow(SMLoc start);
  Optional<ESTree::RecordDeclarationImplementsNode *>
  parseRecordDeclarationImplementsFlow();

  /// Checks if we are at the start of a Flow record declaration.
  /// \param expr the potential constructor of the record
  bool checkRecordExpressionFlow(ESTree::NodePtr expr);
  /// Parse a RecordExpression: MyRecord<TypeArgs>? { properties }
  /// \param startLoc the start location of the expression
  /// \param constructor the record constructor identifier (e.g., MyRecord)
  /// \param typeArgs optional type arguments parsed before the '{'
  Optional<ESTree::Node *> parseRecordExpressionFlow(
      SMLoc startLoc,
      ESTree::NodePtr constructor,
      ESTree::NodePtr typeArgs);

  enum class TypeAliasKind { None, Declare, Opaque, DeclareOpaque };
  Optional<ESTree::Node *> parseTypeAliasFlow(SMLoc start, TypeAliasKind kind);

  /// \param declareStart if set, parse a DeclareInterfaceNode starting at
  /// this location. If not set, parse an InterfaceDeclarationNode.
  Optional<ESTree::Node *> parseInterfaceDeclarationFlow(
      Optional<SMLoc> declareStart = None);

  /// What an object type is the end of. The token after it is scanned as a part
  /// of a type or of the next statement, in the mode of the code around it.
  enum class ObjectTypeEnds { Type, Statement, DeclareClass };

  /// \pre current token is 'extends' or '{'.
  /// \param[out] extends the super-interfaces for the parsed interface.
  /// \param ends Type for an interface type, Statement for a declaration.
  /// \return the body of the interface
  Optional<ESTree::Node *> parseInterfaceTailFlow(
      SMLoc start,
      ESTree::NodeList &extends,
      ObjectTypeEnds ends = ObjectTypeEnds::Type);
  bool parseInterfaceExtends(SMLoc start, ESTree::NodeList &extends);

  Optional<ESTree::Node *> parseDeclareFunctionFlow(SMLoc start);
  Optional<ESTree::Node *> parseDeclareHookFlow(SMLoc start);
  Optional<ESTree::Node *> parseDeclareFunctionOrHookFlow(
      SMLoc start,
      bool hook);
  Optional<ESTree::Node *> parseDeclareClassFlow(SMLoc start);
  Optional<ESTree::Node *> parseDeclareExportFlow(SMLoc start);
  Optional<ESTree::Node *> parseDeclareModuleFlow(SMLoc start);
  Optional<ESTree::Node *> parseDeclareNamespaceFlow(SMLoc start);

  Optional<ESTree::Node *> parseExportTypeDeclarationFlow(SMLoc start);

  Optional<ESTree::Node *> parseConditionalTypeAnnotationFlow();
  Optional<ESTree::Node *> parseUnionTypeAnnotationFlow();
  Optional<ESTree::Node *> parseIntersectionTypeAnnotationFlow();
  Optional<ESTree::Node *> parseAnonFunctionWithoutParensTypeAnnotationFlow();
  Optional<ESTree::Node *> parsePrefixTypeAnnotationFlow();
  Optional<ESTree::Node *> parsePostfixTypeAnnotationFlow();
  Optional<ESTree::Node *> parsePrimaryTypeAnnotationFlow();
  Optional<ESTree::Node *> parseTypeofTypeAnnotationFlow();
  Optional<ESTree::Node *> parseTupleTypeAnnotationFlow();
  // \param startsWithDotDotDot whether the element started with '...'
  Optional<ESTree::Node *> parseTupleElementFlow(
      SMLoc startLoc,
      bool startsWithDotDotDot);
  Optional<ESTree::Node *> parseFunctionTypeAnnotationFlow();
  Optional<ESTree::Node *> parseHookTypeAnnotationFlow();
  Optional<ESTree::Node *> parseFunctionOrHookTypeAnnotationFlow(bool hook);
  Optional<ESTree::Node *> parseFunctionTypeAnnotationWithParamsFlow(
      SMLoc start,
      ESTree::NodeList &&params,
      ESTree::Node *thisConstraint,
      ESTree::Node *rest,
      ESTree::Node *typeParams,
      bool hook);
  Optional<ESTree::Node *> parseFunctionOrGroupTypeAnnotationFlow();

  /// Whether to allow 'proto' properties in an object type annotation.
  enum class AllowProtoProperty { No, Yes };

  /// Whether to allow 'static' properties in an object type annotation.
  enum class AllowStaticProperty { No, Yes };

  /// Whether to allow spread properties in an object type annotation.
  enum class AllowSpreadProperty { No, Yes };

  Optional<ESTree::Node *> parseObjectTypeAnnotationFlow(
      AllowProtoProperty allowProtoProperty,
      AllowStaticProperty allowStaticProperty,
      AllowSpreadProperty allowSpreadProperty,
      ObjectTypeEnds ends = ObjectTypeEnds::Type);
  bool parseObjectTypePropertiesFlow(
      AllowProtoProperty allowProtoProperty,
      AllowStaticProperty allowStaticProperty,
      AllowSpreadProperty allowSpreadProperty,
      ESTree::NodeList &properties,
      ESTree::NodeList &indexers,
      ESTree::NodeList &callProperties,
      ESTree::NodeList &internalSlots,
      bool &inexact);
  bool parsePropertyTypeAnnotationFlow(
      AllowProtoProperty allowProtoProperty,
      AllowStaticProperty allowStaticProperty,
      ESTree::NodeList &properties,
      ESTree::NodeList &indexers,
      ESTree::NodeList &callProperties,
      ESTree::NodeList &internalSlots);

  /// Current token must be immediately after the left token e.g. '[T'
  Optional<ESTree::Node *> parseTypeMappedTypePropertyFlow(
      SMLoc start,
      ESTree::Node *left,
      ESTree::Node *variance);
  /// Current token must be immediately after the left token e.g. '[T'
  Optional<ESTree::Node *> parseTypeIndexerPropertyFlow(
      SMLoc start,
      ESTree::Node *left,
      ESTree::Node *variance,
      bool isStatic);

  Optional<ESTree::Node *> parseTypePropertyFlow(
      SMLoc start,
      ESTree::Node *variance,
      bool isStatic,
      bool proto,
      ESTree::Node *key);
  Optional<ESTree::Node *>
  parseMethodTypePropertyFlow(SMLoc start, bool isStatic, ESTree::Node *key);
  Optional<ESTree::Node *> parseGetOrSetTypePropertyFlow(
      SMLoc start,
      bool isStatic,
      bool isGetter,
      ESTree::Node *key);

  Optional<ESTree::Node *> parseTypeParamsFlow();
  Optional<ESTree::Node *> parseTypeParamFlow();

  /// \param trailingGrammarContext the grammar context to use to advance past
  /// the final '>' in type arguments. Used to disambiguate between
  /// JSX-initiated type arguments and Flow-based type arguments, because JSX
  /// must allow for JSX identifiers immediately after the closing '>'.
  Optional<ESTree::Node *> parseTypeArgsFlow(
      JSLexer::GrammarContext trailingGrammarContext =
          JSLexer::GrammarContext::Type);

  /// \param[out] params the parameters, populated by reference.
  /// \param[out] thisConstraint the type annotation for 'this'.
  /// \return the rest parameter if it exists, nullptr otherwise. None still
  /// indicates an error.
  Optional<ESTree::FunctionTypeParamNode *>
  parseFunctionTypeAnnotationParamsFlow(
      ESTree::NodeList &params,
      ESTree::NodePtr &thisConstraint,
      bool hook);
  Optional<ESTree::FunctionTypeParamNode *> parseHookTypeAnnotationParamFlow();
  Optional<ESTree::FunctionTypeParamNode *>
  parseFunctionTypeAnnotationParamFlow();

  Optional<ESTree::Node *> parseTypeCallPropertyFlow(
      SMLoc start,
      bool isStatic);

  Optional<ESTree::GenericTypeAnnotationNode *> parseGenericTypeFlow();

  Optional<ESTree::ClassImplementsNode *> parseClassImplementsFlow();

  /// Parse a property which looks like a method, starting at the opening '('.
  /// \param typeParams (optional) type params between '<' and '>' before '('.
  Optional<ESTree::FunctionTypeAnnotationNode *>
  parseMethodishTypeAnnotationFlow(SMLoc start, ESTree::Node *typeParams);

  Optional<ESTree::Node *> parsePredicateFlow();

  /// Process a TypeAnnotation node and validate it matches the parsing rules
  /// for an identifier.
  /// \return identifier name equivalent of the passed TypeAnnotation node. None
  /// indicates an error.
  Optional<UniqueString *> reparseTypeAnnotationAsIdFlow(
      ESTree::Node *typeAnnotation);
  /// Process a TypeAnnotation node into a valid Identifier node.
  /// \return identifier name equivalent of the passed TypeAnnotation node. None
  /// indicates an error.
  Optional<ESTree::IdentifierNode *> reparseTypeAnnotationAsIdentifierFlow(
      ESTree::Node *typeAnnotation);

  enum class EnumKind {
    String,
    Number,
    BigInt,
    Boolean,
    Symbol,
  };

  static llvh::StringRef enumKindStrFlow(EnumKind kind) {
    switch (kind) {
      case EnumKind::String:
        return "string";
      case EnumKind::Number:
        return "number";
      case EnumKind::BigInt:
        return "bigint";
      case EnumKind::Boolean:
        return "boolean";
      case EnumKind::Symbol:
        return "symbol";
    }
    llvm_unreachable("No other kind of enum");
  }

  static OptValue<EnumKind> getMemberEnumKindFlow(ESTree::Node *member) {
    switch (member->getKind()) {
      case ESTree::NodeKind::EnumStringMember:
        return EnumKind::String;
      case ESTree::NodeKind::EnumNumberMember:
        return EnumKind::Number;
      case ESTree::NodeKind::EnumBigIntMember:
        return EnumKind::BigInt;
      case ESTree::NodeKind::EnumBooleanMember:
        return EnumKind::Boolean;
      default:
        return None;
    }
  }

  /// \param declare whether this is 'declare enum'
  Optional<ESTree::Node *> parseEnumDeclarationFlow(SMLoc start, bool declare);
  Optional<ESTree::Node *> parseEnumBodyFlow(
      OptValue<EnumKind> optKind,
      Optional<SMLoc> explicitTypeStart);
  Optional<ESTree::Node *> parseEnumMemberFlow();
#endif

#if HERMES_PARSE_TS
  /// Whether a TS function type is a constructor.
  enum class IsConstructorType { No, Yes };

  Optional<ESTree::Node *> parseTypeAnnotationTS(
      Optional<SMLoc> wrappedStart = None);

  Optional<ESTree::Node *> parseTSDeclaration();
  /// \return whether the current `declare` starts a declaration.
  bool checkTSAmbientDeclaration();
  /// \return whether the current `const` starts an enum.
  bool checkTSConstEnum() {
    assert(check(TokenKind::rw_const));
    if (!context_.getParseTS())
      return false;
    OptValue<TokenKind> optNext = lexer_.lookahead1<false>(None);
    return optNext && *optNext == TokenKind::rw_enum;
  }
  Optional<ESTree::Node *> parseTSTypeAliasDeclaration(SMLoc start);
  Optional<ESTree::Node *> parseTSInterfaceDeclaration();
  /// Report an error for every import or export specifier in \p specifiers with
  /// `type`. This is for a declaration that starts with `type` itself.
  void checkTSNoTypeSpecifiers(ESTree::NodeList &specifiers);
  /// Parse a type in the 'extends' clause of an interface or in the
  /// 'implements' clause of a class.
  /// \tparam HeritageNode the type of the node to create for it.
  /// \param where, what, whatLoc describe the clause in error messages, as in
  ///   errorExpected().
  template <typename HeritageNode>
  Optional<ESTree::Node *>
  parseTSHeritage(const char *where, const char *what, SMLoc whatLoc);
  /// Parse the 'implements' clause of a class, and add its types to
  /// \p implements.
  bool parseTSClassImplements(ESTree::NodeList &implements);
  Optional<ESTree::Node *> parseTSEnumDeclaration();
  Optional<ESTree::Node *> parseTSEnumMember();
  /// Parse a declaration with `namespace`, `module` or `global`.
  Optional<ESTree::Node *> parseTSModuleDeclaration();
  /// Parse the rest of `import id = ...`, from the '='.
  Optional<ESTree::Node *>
  parseTSImportEquals(SMLoc start, ESTree::Node *id, UniqueString *kind);
  /// Parse the rest of `export = x`, from the '='.
  Optional<ESTree::Node *> parseTSExportAssignment(SMLoc start);
  /// Parse the rest of `export as namespace A`, from the `as`.
  Optional<ESTree::Node *> parseTSNamespaceExport(SMLoc start);

  Optional<ESTree::Node *> parseTSTypeParameters();
  /// \return whether the current '<' starts the type parameters of an arrow
  ///   function. Maybe if it can also start a type assertion. With JSX there
  ///   are no assertions, but No means that it starts an element.
  enum class IsTSTypeParameters { No, Maybe, Yes };
  IsTSTypeParameters checkTSTypeParameters();
  Optional<ESTree::Node *> parseTSTypeParameter();

  /// Whether the type after the `extends` of a conditional type or of
  /// `infer U` is being parsed. Another conditional type is only allowed there
  /// inside of some other type, e.g. in parentheses.
  bool inExtendsTypeTS_{false};
  /// The type after an `extends` that has been parsed as the constraint of
  /// `infer U`, but turned out to belong to a conditional type.
  /// parseTypeAnnotationTS() continues with it, before anything else is parsed.
  ESTree::Node *parsedExtendsTypeTS_{nullptr};
  /// \return the end of a type whose last part is \p last and has just been
  ///   parsed. It is not the end of the previous token if that belongs to
  ///   \c parsedExtendsTypeTS_.
  SMLoc getTypeEndLocTS(ESTree::Node *last) const {
    return parsedExtendsTypeTS_ ? last->getEndLoc() : getPrevTokenEndLoc();
  }

  /// Parse the return type of a function, which can be a type predicate like
  /// `x is T`.
  /// \param wrappedStart if set, the type is wrapped in a TSTypeAnnotationNode
  ///   that starts there.
  Optional<ESTree::Node *> parseReturnTypeAnnotationTS(
      Optional<SMLoc> wrappedStart = None);
  /// Parse a type predicate from the `is`, which must be the current token
  /// unless \p asserts is set.
  /// \param start the start of the predicate.
  /// \param name the parameter.
  /// \param asserts whether it starts with `asserts`.
  Optional<ESTree::Node *>
  parseTSTypePredicate(SMLoc start, ESTree::Node *name, bool asserts);

  Optional<ESTree::Node *> parseTSUnionType();
  Optional<ESTree::Node *> parseTSIntersectionType();
  /// Parse a type that can start with `keyof`, `readonly`, `unique` or `infer`.
  Optional<ESTree::Node *> parseTSTypeOperator();
  /// Parse `infer U` or `infer U extends T`.
  Optional<ESTree::Node *> parseTSInferType();
  Optional<ESTree::Node *> parseTSTupleType();
  Optional<ESTree::Node *> parseTSTupleElement();
  /// \return whether the current token is the name of a tuple element, that is,
  ///   whether `:` or `?:` follows it.
  bool checkTSTupleElementName();
  /// Parse the parameters and the return type of a function or constructor
  /// type.
  /// \param start the start of the type.
  /// \param typeParams the type parameters, or null.
  /// \param isAbstract whether there is an `abstract` before the `new`.
  Optional<ESTree::Node *> parseTSFunctionType(
      SMLoc start,
      ESTree::Node *typeParams,
      IsConstructorType isConstructorType,
      bool isAbstract = false);
  /// \return whether the current '(' starts the parameters of a function type.
  ///   If not, it starts a type in parentheses. None if the first parameter is
  ///   nested too deeply, which has been reported then.
  Optional<bool> checkTSFunctionType();
  /// Results of checkTSFunctionType(), by the location of the '(' and the
  /// context, if a pattern follows it. An initializer in the pattern can
  /// contain function types too, so checking them again each time takes
  /// exponential time.
  llvh::DenseMap<AttemptKey, bool> tsFunctionTypeWithPattern_{};
  /// Parse the parameters of a function type or of the signature of a method,
  /// from the '(' to the ')'. The first one can be `this`, and the last one can
  /// be a rest parameter.
  /// \param start the start of the type or signature.
  /// \param[out] params the parameters.
  /// \return false if there was an error, which has been reported.
  bool parseTSFunctionTypeParams(SMLoc start, ESTree::NodeList &params);
  /// \return whether the current token is a modifier, and not a parameter name.
  bool checkTSParameterModifier();
  /// Parse a parameter of a function or of a function type. It can have
  /// modifiers.
  Optional<ESTree::Node *> parseTSParameter(Param param);
  /// Parse a parameter that starts with decorators. It can be a rest parameter.
  /// \param outerParamAwait see parseFormalParameters().
  Optional<ESTree::TSDecoratedParameterNode *> parseTSDecoratedParameter(
      Param param,
      bool outerParamAwait);

  Optional<ESTree::Node *> parseTSObjectType();
  /// \return whether the current '{' starts a mapped type.
  bool checkTSMappedType();
  /// Parse a mapped type from the '{' to the '}'.
  Optional<ESTree::Node *> parseTSMappedType();
  /// Parse the members of an object type or an interface, from the '{' to the
  /// '}', and add them to \p members.
  /// \param trailingGrammarContext the context for the token after the '}'.
  /// \return false if there was an error, which has been reported.
  bool parseTSObjectTypeMembers(
      ESTree::NodeList &members,
      JSLexer::GrammarContext trailingGrammarContext);
  Optional<ESTree::Node *> parseTSObjectTypeMember();
  /// \pre the current token is `readonly`, `get` or `set`.
  /// \return whether the name of a property follows it. Otherwise it is a name
  ///   itself.
  bool checkTSPropertyNameAfterModifier();
  /// Parse a call or construct signature from the '<' or '(', and create a
  /// \p SignatureNode for it.
  /// \param start the start of the signature.
  template <typename SignatureNode>
  Optional<ESTree::Node *> parseTSSignature(SMLoc start);
  /// Parse the optional type parameters, the parameters and the optional return
  /// type of any signature in an object type.
  /// \param start the start of the signature.
  /// \return false if there was an error, which has been reported.
  bool parseTSSignatureTypes(
      SMLoc start,
      ESTree::Node *&typeParams,
      ESTree::NodeList &params,
      ESTree::Node *&returnType);
  /// Report an error if \p accessor, a `get` or `set` in an object type, has
  /// the wrong number of parameters or other parts that aren't allowed there.
  void checkTSAccessorSignature(ESTree::TSMethodSignatureNode *accessor);
  /// If the current '[' starts an index signature, consume it.
  /// \return whether it does.
  bool eatTSIndexSignatureStart();
  /// Parse an index signature after its '['.
  /// \param start the start of the signature.
  /// \param readonly, isStatic whether it has these modifiers.
  Optional<ESTree::Node *>
  parseTSIndexSignature(SMLoc start, bool readonly, bool isStatic);

  Optional<ESTree::Node *> parseTSPostfixType();
  Optional<ESTree::Node *> parseTSPrimaryType();
  Optional<ESTree::TSTypeReferenceNode *> parseTSTypeReference();
  /// Parse a name like `a.b.c`.
  /// \param allowReservedWords whether any reserved word can follow a '.', and
  ///   not only those of strict mode.
  Optional<ESTree::Node *> parseTSQualifiedName(bool allowReservedWords = true);
  Optional<ESTree::Node *> parseTSTypeQuery();
  Optional<ESTree::Node *> parseTSImportType();
  Optional<ESTree::Node *> parseTSTemplateLiteralType();
  /// \param trailingGrammarContext how to scan the token after the `>`.
  Optional<ESTree::Node *> parseTSTypeArguments(
      JSLexer::GrammarContext trailingGrammarContext =
          JSLexer::GrammarContext::Type);
  /// Parse the type arguments after an expression, if there are any. If the
  /// '<' is a comparison, don't consume it.
  /// \return the type arguments or null.
  ESTree::Node *tryParseTSTypeArgumentsInExpression();
  /// \return whether type arguments can start at the current token. It is `<<`
  ///   in `f<<T>() => T>(x)`.
  bool checkTSTypeArgumentsStart() const {
    return check(TokenKind::less, TokenKind::lessless) && context_.getParseTS();
  }
  /// \return whether the current token can follow type arguments that belong to
  ///   an expression. If not, the '<' and '>' around them are comparisons.
  bool canFollowTSTypeArgumentsInExpression();
  /// \return whether the current '!' belongs to \p expr, which precedes it.
  bool checkTSNonNull(ESTree::Node *expr) const {
    return LLVM_UNLIKELY(check(TokenKind::exclaim)) && context_.getParseTS() &&
        !lexer_.isNewLineBeforeCurrentToken() &&
        !llvh::isa<ESTree::SuperNode>(expr);
  }
  /// Parse the '!' after \p expr, which starts at \p startLoc.
  ESTree::Node *parseTSNonNull(SMLoc startLoc, ESTree::Node *expr);
  /// Report an error if a property of \p expr is accessed, but it ends with
  /// type arguments, like `f<T>.x`.
  /// \param range the source range of the `.` or `?.`.
  /// \return false if there was an error.
  bool checkTSPropertyAccess(ESTree::Node *expr, SMRange range) {
    if (LLVM_LIKELY(
            !llvh::isa<ESTree::TSInstantiationExpressionNode>(expr) ||
            expr->getParens() != 0))
      return true;
    error(range, "a property access is not allowed after type arguments");
    return false;
  }
  /// \return \p expr with the type arguments \p typeArgs, which have just been
  ///   parsed. \p expr starts at \p startLoc.
  ESTree::Node *createTSInstantiationExpression(
      SMLoc startLoc,
      ESTree::Node *expr,
      ESTree::Node *typeArgs);

  /// Parse the modifiers of a class member, which can have any order. All of
  /// them can also be the name of the member, and `static` the start of a
  /// static block.
  /// \param[out] isStatic set to true if `static` is one of them.
  /// \param[out] declare set to true if `declare` is one of them.
  /// \return the other modifiers.
  ESTree::TSModifiersNode *parseTSClassMemberModifiers(
      bool &isStatic,
      bool &declare);
#endif

  /// Check if the given token kind can follow a contextual variance keyword
  /// (\c readonly or \c writeonly) in Flow mode. Used to disambiguate the
  /// keyword as a variance annotation from the keyword used as a property name.
  static bool canFollowVarianceKeywordFlow(OptValue<TokenKind> optTokenKind) {
    if (!optTokenKind.hasValue()) {
      return false;
    }
    // Reserved words (e.g. `with`, `enum`, `default`, `new`) are valid
    // property names, so `readonly <reservedWord>:` should be parsed as a
    // variance modifier on a reserved-word property — the same way
    // `+<reservedWord>:` already is.
    if (*optTokenKind > TokenKind::_first_resword &&
        *optTokenKind < TokenKind::_last_resword) {
      return true;
    }
    switch (*optTokenKind) {
      case TokenKind::identifier:
      case TokenKind::private_identifier:
      case TokenKind::string_literal:
      case TokenKind::numeric_literal:
      case TokenKind::bigint_literal:
      case TokenKind::l_square:
        return true;
      default:
        return false;
    }
  }

  /// RAII for a class. All of it is strict mode code, but except for the
  /// methods, initializers and static blocks, it is a part of the function
  /// around it.
  class ClassStrictModeRAII {
    JSParserImpl *const parser_;
    const bool oldStrictMode_;
    const bool oldOuterStrictMode_;

   public:
    explicit ClassStrictModeRAII(JSParserImpl *parser)
        : parser_(parser),
          oldStrictMode_(parser->isStrictMode()),
          oldOuterStrictMode_(parser->outerStrictMode_) {
      parser->outerStrictMode_ = oldStrictMode_;
      parser->setStrictMode(true);
    }
    ~ClassStrictModeRAII() {
      parser_->setStrictMode(oldStrictMode_);
      parser_->outerStrictMode_ = oldOuterStrictMode_;
    }
  };

  /// RAII to save and restore the current setting of fields that are used on a
  /// per-function basis.
  /// Handles arrow functions differently than non-arrow functions because they
  /// shouldn't restore the information about nested arrow functions (that info
  /// needs to be sent to the nearest non-arrow function).
  /// Sets containsArrowFunctions_ to false if we're entering a non-arrow
  /// function.
  /// Sets isArrowFunction_ based on the constructor.
  class SaveFunctionState {
    JSParserImpl *const parser_;
    const bool oldStrictMode_;
    const bool oldOuterStrictMode_;
    const unsigned oldSeenDirectiveSize_;
    const unsigned oldFirstFunctionDirective_;
    const bool oldIsArrowFunction_;
    const bool oldContainsArrowFunctions_;

   public:
    /// \param isArrowFunction whether we're about to enter an arrow function.
    explicit SaveFunctionState(
        JSParserImpl *parser,
        bool isArrowFunction = false)
        : parser_(parser),
          oldStrictMode_(parser->isStrictMode()),
          oldOuterStrictMode_(parser->outerStrictMode_),
          oldSeenDirectiveSize_(parser->getSeenDirectives().size()),
          oldFirstFunctionDirective_(parser->firstFunctionDirective_),
          oldIsArrowFunction_(parser->isArrowFunction_),
          oldContainsArrowFunctions_(parser->containsArrowFunctions_) {
      parser->firstFunctionDirective_ = oldSeenDirectiveSize_;
      parser->outerStrictMode_ = oldStrictMode_;
      parser->isArrowFunction_ = isArrowFunction;
      if (isArrowFunction) {
        parser->containsArrowFunctions_ = true;
      } else {
        // Set the flag to false when entering non-arrow functions.
        parser->containsArrowFunctions_ = false;
      }
    }
    ~SaveFunctionState() {
      parser_->setStrictMode(oldStrictMode_);
      parser_->outerStrictMode_ = oldOuterStrictMode_;
      parser_->getSeenDirectives().resize(oldSeenDirectiveSize_);
      parser_->firstFunctionDirective_ = oldFirstFunctionDirective_;
      if (!parser_->isArrowFunction_) {
        // Restore the state when leaving non-arrow functions,
        // but this information must be propagated for arrow functions.
        parser_->containsArrowFunctions_ = oldContainsArrowFunctions_;
      }
      parser_->isArrowFunction_ = oldIsArrowFunction_;
    }
  };

  /// RAII to track the recursion depth.
  class TrackRecursion {
    JSParserImpl *const parser_;

   public:
    TrackRecursion(JSParserImpl *parser) : parser_(parser) {
      ++parser_->recursionDepth_;
    }
    ~TrackRecursion() {
      --parser_->recursionDepth_;
    }
  };

/// Declare a RAII recursion tracker. Check whether the recursion limit has
/// been exceeded, and if so generate an error and return an empty
/// llvh::Optional<>.
/// The macro only works from inside JSParserImpl methods.
#define CHECK_RECURSION                \
  TrackRecursion trackRecursion{this}; \
  if (recursionDepthCheck())           \
    return llvh::None;
};

} // namespace detail
} // namespace parser
} // namespace hermes

#endif // HERMES_PARSER_JSPARSERIMPL_H
