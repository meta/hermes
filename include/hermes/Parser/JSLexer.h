/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_PARSER_JSLEXER_H
#define HERMES_PARSER_JSLEXER_H

#include "hermes/AST/Config.h"
#include "hermes/AST/Context.h"
#include "hermes/Support/Allocator.h"
#include "hermes/Support/OptValue.h"
#include "hermes/Support/SourceErrorManager.h"
#include "hermes/Support/StringTable.h"
#include "hermes/Support/UTF8.h"

#include "llvh/ADT/Optional.h"
#include "llvh/ADT/SmallString.h"
#include "llvh/ADT/StringRef.h"

#include <functional>
#include <utility>

namespace hermes {
namespace parser {

using llvh::SMLoc;
using llvh::SMRange;

class Token;
class JSLexer;

enum class TokenKind {
#define TOK(name, str) name,
#include "TokenKinds.def"
};

inline constexpr int ord(TokenKind kind) {
  return static_cast<int>(kind);
}

#ifndef NDEBUG
/// \return true if \p kind is a punctuator token.
inline bool isPunctuatorDbg(TokenKind kind) {
  switch (kind) {
#define PUNCTUATOR(name, str) \
  case TokenKind::name:       \
    return true;
#include "TokenKinds.def"
    default:
      return false;
  }
}
#endif

const unsigned NUM_JS_TOKENS = ord(TokenKind::_last_token) + 1;
const char *tokenKindStr(TokenKind kind);

class RegExpLiteral {
  UniqueString *body_;
  UniqueString *flags_;

 public:
  RegExpLiteral(UniqueString *body, UniqueString *flags)
      : body_(body), flags_(flags) {}

  UniqueString *getBody() const {
    return body_;
  }
  UniqueString *getFlags() const {
    return flags_;
  }
};

/// Encapsulates the information contained in the current token.
/// We only ever create one of these, but it is cleaner to keep the data
/// in a separate class.
class Token {
  TokenKind kind_{TokenKind::none};
  SMRange range_{};
  double numeric_{};
  UniqueString *ident_{nullptr};

  /// Representation of the string literal for tokens that are strings.
  /// If the current token is part of a template literal, this is null
  /// when it contains a NotEscapeSequence. This is necessary for syntax errors
  /// for NotEscapeSequence in untagged string literals.
  UniqueString *stringLiteral_{nullptr};

  RegExpLiteral *regExpLiteral_{nullptr};

  /// Representation of one these depending on the TokenKind:
  /// - The Template Raw Value (TRV) associated with the token if it represents
  /// a part or whole of a template literal.
  /// - The raw string of a JSXText.
  UniqueString *rawString_{nullptr};

  /// If the current token is a string literal, this flag indicates whether it
  /// contains any escapes or new line continuations. We need this in order to
  /// detect directives.
  bool stringLiteralContainsEscapes_ = false;

  Token(const Token &) = delete;
  const Token &operator=(const Token &) = delete;

 public:
  Token() = default;
  ~Token() = default;

  TokenKind getKind() const {
    return kind_;
  }
  bool isResWord() const {
    return kind_ > TokenKind::_first_resword &&
        kind_ < TokenKind::_last_resword;
  }
  bool isTemplateLiteral() const {
    return getKind() == TokenKind::no_substitution_template ||
        getKind() == TokenKind::template_head ||
        getKind() == TokenKind::template_middle ||
        getKind() == TokenKind::template_tail;
  }

  SMLoc getStartLoc() const {
    return range_.Start;
  }
  SMLoc getEndLoc() const {
    return range_.End;
  }
  SMRange getSourceRange() const {
    return range_;
  }

  llvh::StringRef inputStr() const {
    return llvh::StringRef(
        range_.Start.getPointer(),
        range_.End.getPointer() - range_.Start.getPointer());
  }

  double getNumericLiteral() const {
    assert(getKind() == TokenKind::numeric_literal);
    return numeric_;
  }

  UniqueString *getIdentifier() const {
    assert(getKind() == TokenKind::identifier);
    return ident_;
  }
  UniqueString *getPrivateIdentifier() const {
    assert(getKind() == TokenKind::private_identifier);
    return ident_;
  }
  UniqueString *getResWordIdentifier() const {
    assert(isResWord());
    return ident_;
  }
  UniqueString *getResWordOrIdentifier() const {
    assert(getKind() == TokenKind::identifier || isResWord());
    return ident_;
  }

  UniqueString *getStringLiteral() const {
    assert(getKind() == TokenKind::string_literal);
    return stringLiteral_;
  }
  UniqueString *getStringLiteralRawValue() const {
    assert(getKind() == TokenKind::string_literal);
    return rawString_;
  }
  bool getStringLiteralContainsEscapes() const {
    assert(getKind() == TokenKind::string_literal);
    return stringLiteralContainsEscapes_;
  }

  /// \return whether the template literal token contains a NotEscapeSequence,
  /// as defined in the ES9.0 spec:
  /// http://ecma-international.org/ecma-262/9.0/#prod-NotEscapeSequence
  bool getTemplateLiteralContainsNotEscapes() const {
    assert(isTemplateLiteral());
    return stringLiteral_ == nullptr;
  }

  UniqueString *getTemplateValue() const {
    assert(isTemplateLiteral());
    return stringLiteral_;
  }

  UniqueString *getTemplateRawValue() const {
    assert(isTemplateLiteral());
    return rawString_;
  }

  UniqueString *getBigIntLiteral() const {
    assert(getKind() == TokenKind::bigint_literal);
    return stringLiteral_;
  }

  UniqueString *getBigIntLiteralRawValue() const {
    assert(getKind() == TokenKind::bigint_literal);
    return rawString_;
  }

  RegExpLiteral *getRegExpLiteral() const {
    assert(getKind() == TokenKind::regexp_literal);
    return regExpLiteral_;
  }

  UniqueString *getJSXTextValue() const {
    assert(getKind() == TokenKind::jsx_text);
    return stringLiteral_;
  }

  UniqueString *getJSXTextRaw() const {
    assert(getKind() == TokenKind::jsx_text);
    return rawString_;
  }

  /// For certain identifier-like syntactic forms, like Flow's
  /// `renders? number`, we need to check that the `?` comes immediately after
  /// `renders` with no whitespace. It is expensive to turn something like this
  /// into a token, where identifiers have highly-optimized lexing performance.
  /// Instead, we use this function to detect the `?`, and then we consume the
  /// token using the normal advance or eat methods.
  ///
  /// \return true iff the character directly after the current token matches
  /// the provided character.
  bool checkFollowingCharacter(char c) const {
    // The next character could be end of file \0 or could be the start of utf-8
    // sequence, but it is always present.
    assert((unsigned)c < 128 && "test character must be ASCII");
    return *getEndLoc().getPointer() == c;
  }

 private:
  void setStart(const char *start) {
    range_.Start = SMLoc::getFromPointer(start);
  }
  void setEnd(const char *end) {
    range_.End = SMLoc::getFromPointer(end);
  }

  void setRange(SMRange range) {
    range_ = range;
  }

  void setPunctuator(TokenKind kind) {
    kind_ = kind;
  }
  /// Set the TokenKind to a given IDENT_OP token.
  /// Used when converting identifiers to the corresponding ident op token.
  void setIdentOp(TokenKind kind) {
    kind_ = kind;
  }
  void setEof() {
    kind_ = TokenKind::eof;
  }

  void setBigIntLiteral(UniqueString *bigint, UniqueString *raw) {
    kind_ = TokenKind::bigint_literal;
    stringLiteral_ = bigint;
    rawString_ = raw;
  }
  void setNumericLiteral(double literal) {
    kind_ = TokenKind::numeric_literal;
    numeric_ = literal;
  }
  void setIdentifier(UniqueString *ident) {
    kind_ = TokenKind::identifier;
    ident_ = ident;
  }
  void setPrivateIdentifier(UniqueString *ident) {
    kind_ = TokenKind::private_identifier;
    ident_ = ident;
  }
  void setStringLiteral(UniqueString *literal, bool containsEscapes) {
    kind_ = TokenKind::string_literal;
    stringLiteral_ = literal;
    stringLiteralContainsEscapes_ = containsEscapes;
  }
  void setJSXStringLiteral(UniqueString *literal, UniqueString *raw) {
    kind_ = TokenKind::string_literal;
    stringLiteral_ = literal;
    rawString_ = raw;
    stringLiteralContainsEscapes_ = false;
  }
  void setRegExpLiteral(RegExpLiteral *literal) {
    kind_ = TokenKind::regexp_literal;
    regExpLiteral_ = literal;
  }
  void setResWord(TokenKind kind, UniqueString *ident) {
    assert(kind > TokenKind::_first_resword && kind < TokenKind::_last_resword);
    kind_ = kind;
    ident_ = ident;
  }

  void
  setTemplateLiteral(TokenKind kind, UniqueString *cooked, UniqueString *raw) {
    assert(
        kind == TokenKind::no_substitution_template ||
        kind == TokenKind::template_head ||
        kind == TokenKind::template_middle || kind == TokenKind::template_tail);
    kind_ = kind;
    stringLiteral_ = cooked;
    rawString_ = raw;
  }

  void setJSXText(UniqueString *value, UniqueString *raw) {
    kind_ = TokenKind::jsx_text;
    stringLiteral_ = value;
    rawString_ = raw;
  }

  friend class JSLexer;
};

/// Represents a comment stored while lexing the file.
class StoredComment {
 public:
  /// The kind of the stored comment.
  enum class Kind {
    /// Comment that begins with "//".
    Line,
    /// Comment that is delimited by "/*" and "*/".
    Block,
    /// Comment that begins with "#!" and starts at the first byte of the file
    Hashbang,
  };

  StoredComment(Kind kind, SMRange range) : kind_(kind), range_(range) {}

  Kind getKind() const {
    return kind_;
  }

  /// \return the comment with delimiters (//, /*, */, #!) stripped,
  /// as a llvh::StringRef which points into the source buffer.
  llvh::StringRef getString() const {
    // Ignore opening delimiter.
    const char *start = range_.Start.getPointer() + 2;
    // Conditionally ignore closing delimiter.
    const char *end = kind_ == Kind::Block ? range_.End.getPointer() - 2
                                           : range_.End.getPointer();
    assert(end >= start && "invalid comment range");
    return llvh::StringRef{start, (size_t)(end - start)};
  }

  /// \return the comment with delimiters (//, /*, */, #!) included,
  /// as a llvh::StringRef which points into the source buffer.
  llvh::StringRef getFullString() const {
    return llvh::StringRef{
        range_.Start.getPointer(),
        (size_t)(range_.End.getPointer() - range_.Start.getPointer())};
  }

  SMRange getSourceRange() const {
    return range_;
  }

 private:
  /// Kind of the stored comment.
  Kind kind_;

  /// Source range of the stored comment.
  SMRange range_;
};

/// Stored token when lexing.
class StoredToken {
 public:
  StoredToken(TokenKind kind, SMRange range) : kind_(kind), range_(range) {}

  TokenKind getKind() const {
    return kind_;
  }

  SMRange getSourceRange() const {
    return range_;
  }

 private:
  /// Kind of the token.
  TokenKind kind_;

  /// Source range of the token.
  SMRange range_;
};

class JSLexer {
 public:
  using Allocator = hermes::BumpPtrAllocator;

 private:
  SourceErrorManager &sm_;
  Allocator &allocator_;

  /// ID of the buffer in the SourceErrorManager.
  uint32_t bufId_;

  /// When operating without an external StringTable, store own own copy
  /// here.
  std::unique_ptr<StringTable> ownStrTab_;

  StringTable &strTab_;

#if HERMES_PARSE_JSX
  /// Table of HTML entity names to their corresponding unicode code point.
  const llvh::DenseMap<llvh::StringRef, uint32_t> &htmlEntities_;
#endif

  bool strictMode_;

  /// Whether to scan names in types and the text of JSX elements like Flow.
  bool isFlow_{true};

  /// Whether to store the comments instead of skipping them.
  bool storeComments_{false};

  /// Whether to store the tokens as we lex.
  bool storeTokens_{false};

  /// If true, when a surrogate pair sequence is encountered in a string literal
  /// in the source, convert that string literal to its canonical UTF-8
  /// sequence.
  bool convertSurrogates_;

  Token token_;

  /// The ending source location for the previous token produced by the lexer.
  SMLoc prevTokenEndLoc_;

  const char *bufferStart_;
  const char *curCharPtr_;
  const char *bufferEnd_;

  bool newLineBeforeCurrentToken_ = false;

  /// The last escape in a string that strict code can't contain, if any.
  SMLoc legacyEscapeLoc_{};

  llvh::SmallString<256> tmpStorage_;

  /// Storage used for the Template Raw Value when scanning template literals.
  llvh::SmallString<256> rawStorage_;

  /// Pre-allocated identifiers for all reserved words.
  UniqueString *resWordIdent_
      [ord(TokenKind::_last_resword) - ord(TokenKind::_first_resword) + 1];

  UniqueString *&resWordIdent(TokenKind kind) {
    assert(
        kind >= TokenKind::_first_resword && kind <= TokenKind::_last_resword);
    return resWordIdent_[ord(kind) - ord(TokenKind::_first_resword)];
  }

  /// Source URL from magic comment.
  llvh::StringRef sourceURL_{};
  /// Source mapping URL from magic comment.
  llvh::StringRef sourceMappingURL_{};

  /// Storage for comments we store when storedComments_ == true.
  /// Elements of commentStorage_ are pointers into the file buffer
  /// and have the same lifetime as pointers such as bufferStart_ and
  /// bufferEnd_.
  std::vector<StoredComment> commentStorage_{};

  /// Storage for tokens we store when storeTokens_ == true.
  std::vector<StoredToken> tokenStorage_{};

 public:
  /// \param convertSurrogates See member variable \p convertSurrogates_.
  explicit JSLexer(
      std::unique_ptr<llvh::MemoryBuffer> input,
      SourceErrorManager &sm,
      Allocator &allocator,
      StringTable *strTab = nullptr,
      bool strictMode = true,
      bool convertSurrogates = false);

  /// \param convertSurrogates See member variable \p convertSurrogates_.
  explicit JSLexer(
      uint32_t bufId,
      SourceErrorManager &sm,
      Allocator &allocator,
      StringTable *strTab = nullptr,
      bool strictMode = true,
      bool convertSurrogates = false);

  /// \param convertSurrogates See member variable \p convertSurrogates_.
  JSLexer(
      llvh::StringRef input,
      SourceErrorManager &sm,
      Allocator &allocator,
      StringTable *strTab = nullptr,
      bool strictMode = true,
      bool convertSurrogates = false)
      : JSLexer(
            llvh::MemoryBuffer::getMemBuffer(input, "JavaScript"),
            sm,
            allocator,
            strTab,
            strictMode,
            convertSurrogates) {}

  /// \param convertSurrogates See member variable \p convertSurrogates_.
  JSLexer(
      llvh::MemoryBufferRef input,
      SourceErrorManager &sm,
      Allocator &allocator,
      StringTable *strTab = nullptr,
      bool strictMode = true,
      bool convertSurrogates = false)
      : JSLexer(
            llvh::MemoryBuffer::getMemBuffer(input),
            sm,
            allocator,
            strTab,
            strictMode,
            convertSurrogates) {}

  SourceErrorManager &getSourceMgr() {
    return sm_;
  }

  Allocator &getAllocator() {
    return allocator_;
  }
  StringTable &getStringTable() {
    return strTab_;
  }

  bool isStrictMode() const {
    return strictMode_;
  }

  void setStrictMode(bool strictMode) {
    strictMode_ = strictMode;
  }

  /// Set whether to scan names in types and the text of JSX elements like Flow.
  /// In a type, a name can contain a `@` or be `%checks` then. A text can
  /// contain `>` and `}`.
  void setIsFlow(bool isFlow) {
    isFlow_ = isFlow;
  }

  bool getStoreComments() const {
    return storeComments_;
  }

  void setStoreComments(bool storeComments) {
    storeComments_ = storeComments;
  }

  bool getStoreTokens() const {
    return storeTokens_;
  }

  void setStoreTokens(bool storeTokens) {
    storeTokens_ = storeTokens;
  }

  /// Unconditionally store the current token in the tokenStorage_.
  void storeCurrentToken() {
    assert(storeTokens_ && "Tokens shouldn't be stored unless the flag is set");
    tokenStorage_.emplace_back(token_.getKind(), token_.getSourceRange());
  }

  /// \return true if a line terminator was consumed before the current token.
  ///
  /// The caller can use that information to make decisions about inserting
  /// missing semicolons.
  bool isNewLineBeforeCurrentToken() const {
    return newLineBeforeCurrentToken_;
  }

  /// \return the location of the last escape in a string that strict code can't
  /// contain: an octal one, `\8` or `\9`. It is invalid if there was none.
  SMLoc getLegacyEscapeLoc() const {
    return legacyEscapeLoc_;
  }

  /// Report that an escape at \p loc isn't allowed in strict mode.
  /// \return false if too many errors were reported.
  bool legacyEscapeError(SMLoc loc) {
    return error(
        loc, "octal escapes, '\\8' and '\\9' are not allowed in strict mode");
  }

  /// \return the current token.
  const Token *getCurToken() const {
    return &token_;
  }

  /// \return the current char pointer location.
  SMLoc getCurLoc() const {
    return SMLoc::getFromPointer(curCharPtr_);
  }

  /// \return the end location of the previous token.
  SMLoc getPrevTokenEndLoc() const {
    return prevTokenEndLoc_;
  }

  /// Set the end location of the previous token.
  void setPrevTokenEndLoc(SMLoc loc) {
    prevTokenEndLoc_ = loc;
  }

  /// Check whether the current 'let' is a declaration.
  /// \pre the current token is the 'let' identifier.
  /// Does not advance the current token,
  /// but will skip some ASCII non-newline whitespaces.
  /// Calling advance() after this function is intended.
  /// \return true when the current 'let' must be a declaration,
  ///   based on the next token ('[', '{', or identifier).
  bool isLetFollowedByDeclStart();

  /// Check whether the current 'using' starts a using declaration.
  /// \pre the current token is 'using'.
  /// Does not advance the current token.
  /// \return true when 'using' is followed by an Identifier with no
  ///   LineTerminator between them.
  bool isUsingFollowedByIdentifier(const Keywords &kw);

  /// Check whether the current 'await' starts an 'await using' declaration.
  /// \pre the current token is 'await'.
  /// Does not advance the current token.
  /// \return true when 'await using Identifier' follows with no LineTerminator
  ///   between tokens.
  bool isAwaitUsingFollowedByIdentifier(const Keywords &kw);

  /// Force an EOF at the next token.
  void forceEOF() {
    curCharPtr_ = bufferEnd_;
  }

  /// Grammar context to be passed to advance().
  /// - AllowRegExp: RegExp can follow
  /// - AllowDiv: "/" can follow
  /// - AllowJSXIdentifier: "/" can follow, "-" is part of identifiers,
  ///     ">" is scanned as its own token.
  /// - Type: "/" can follow and ">>" scans as two separate ">" tokens.
  enum GrammarContext { AllowRegExp, AllowDiv, AllowJSXIdentifier, Type };

  /// Consume the current token and scan the next one, which becomes the new
  /// current token. All whitespace is skipped befire the new token and if
  /// a line terminator was encountered, the newLineBefireCurrentToken_ flag is
  /// set.
  /// \param grammarContext determines "/", "/=", regexp, and JSX identifiers.
  const Token *advance(GrammarContext grammarContext = AllowRegExp);

#if HERMES_PARSE_JSX
  /// Consume the current token and scan a new one inside a JSX child.
  /// This scans JSXText or one of the punctuators { and <. It reports > and },
  /// except in Flow.
  const Token *advanceInJSXChild();
#endif

  /// Check whether the current token is a directive, in other words is it a
  /// string literal that is a statement of its own. It can be followed by a
  /// semicolon, a right brace, EOF, or a new line and a token that can't
  /// continue the expression. This doesn't move the input pointer, so what
  /// follows will be consumed normally by the next \c advance() call.
  ///
  /// \return true if the token can be interpreted as a directive.
  bool isCurrentTokenADirective();

  /// Rescan the } token as a TemplateMiddle or TemplateTail.
  /// Should be called in the middle of parsing a template literal.
  const Token *rescanRBraceInTemplateLiteral();

  /// Scan the current token again as part of an expression. Call it if the
  /// token follows a type, and was therefore scanned with GrammarContext::Type,
  /// where for example `??` is two tokens.
  /// \param grammarContext AllowDiv if the expression before the type can go
  ///   on, or AllowRegExp if a new one starts.
  const Token *rescanTokenAfterType(
      GrammarContext grammarContext = GrammarContext::AllowDiv);

  /// Replace the current token `<<` with its first character. This can be
  /// undone with a SavePoint.
  void splitLessLess() {
    assert(token_.getKind() == TokenKind::lessless && "the token must be '<<'");
    curCharPtr_ = token_.getStartLoc().getPointer() + 1;
    token_.setPunctuator(TokenKind::less);
    token_.setEnd(curCharPtr_);
    if (LLVM_UNLIKELY(storeTokens_)) {
      tokenStorage_.pop_back();
      storeCurrentToken();
    }
  }

  /// Skip over any whitespace and return the kind of the next token.
  /// Does not report any error messages during lookahead, unless the next token
  /// is \p expectedToken.
  /// For example, this is used to determine whether we're in the
  ///   async [no LineTerminator here] function
  ///         ^
  /// or the
  ///   async [no LineTerminator here] ArrowFormalParameters
  ///         ^
  /// case for parsing async functions and arrow functions.
  /// \pre current token is an identifier or reserved word.
  /// \param RequireNoNewLine if true, then return llvh::None when there is a
  ///   newline before the token seen by lookahead.
  /// \param expectedToken if not None, then if the next token is expectedToken,
  ///   it becomes the current token.
  /// \return the kind of next token if available, otherwise return None.
  template <bool RequireNoNewLine = true>
  OptValue<TokenKind> lookahead1(OptValue<TokenKind> expectedToken);

  /// Skip over an expected identifier and return the kind of the next token.
  /// Does not report any error messages during lookahead.
  /// This is used for two-token lookahead, e.g., to determine whether we're in
  ///   await using Identifier
  ///   ^
  /// where we need to look past 'using' to see if an identifier follows.
  ///
  /// If we start in this state:
  ///   curTok skipTok resultTok
  ///   ^
  ///
  /// Then we'll skip over skipTok if it's an identifier that matches \p
  /// expectedIdent and we'll return the type of resultTok.
  ///
  /// \pre curTok is an identifier or reserved word.
  /// \param RequireNoNewLine if true, then return llvh::None when there is a
  ///   newline before either token seen by lookahead.
  /// \param expectedIdent the expected identifier for skipTok. If the
  ///   first token doesn't match, returns None.
  /// \return the kind of resultTok if available, otherwise return None.
  ///   Always restores the lexer state (never keeps the lookahead tokens).
  template <bool RequireNoNewLine = true>
  OptValue<TokenKind> lookahead2(UniqueString *expectedIdent);

  UniqueString *getIdentifier(llvh::StringRef name) {
    return strTab_.getString(name);
  }

  UniqueString *getStringLiteral(llvh::StringRef str) {
    if (LLVM_UNLIKELY(convertSurrogates_)) {
      return convertSurrogatesInString(str);
    }
    return strTab_.getString(str);
  }

  /// Move the lexer to the specific spot. Any future \p advance calls
  /// will start from this position (the current token is not updated until
  /// such a call).
  void seek(SMLoc loc) {
    curCharPtr_ = loc.getPointer();
  }

  /// Get the source buffer id we're currently parsing.
  uint32_t getBufferId() {
    return bufId_;
  }

  /// \return a pointer to the beginning of the buffer.
  const char *getBufferStart() const {
    return bufferStart_;
  }

  /// \return a pointer to the end of the buffer.
  const char *getBufferEnd() const {
    return bufferEnd_;
  }

  /// \return the source URL from the magic comment, or an empty string if there
  /// was no magic comment.
  llvh::StringRef getSourceURL() const {
    return sourceURL_;
  }

  /// \return the source mapping URL from the magic comment, or an empty string
  /// if there was no magic comment.
  llvh::StringRef getSourceMappingURL() const {
    return sourceMappingURL_;
  }

  /// \return any stored comments to this point, moving them out of storage
  /// in the lexer and clearing the storage.
  std::vector<StoredComment> moveStoredComments() {
    std::vector<StoredComment> result{};
    std::swap(result, commentStorage_);
    return result;
  }

  /// \return any stored comments to this point.
  llvh::ArrayRef<StoredComment> getStoredComments() const {
    return commentStorage_;
  }

  /// \return any stored comments to this point.
  llvh::ArrayRef<StoredToken> getStoredTokens() const {
    return tokenStorage_;
  }

  /// Store state of the lexer and allow rescanning from that point.
  /// Can only save state when the current token is a punctuator, an identifier
  /// or a reserved word.
  class SavePoint {
    JSLexer *const lexer_;

    /// Saved token kind (punctuator, identifier, or reserved word).
    TokenKind kind_;

    /// Saved identifier, nullptr if kind_ != identifier.
    UniqueString *ident_;

    /// Saved curCharPtr_ from the lexer.
    SMLoc loc_;

    /// Saved token range from the lexer.
    SMRange range_;

    // Saved previous token end location from the lexer.
    SMLoc prevTokenEndLoc_;

    /// Saved newLineBeforeCurrentToken_ flag from the lexer.
    bool newLineBeforeCurrentToken_;

    /// Saved size of comment storage within the lexer. If we restore this save
    /// point, comments past this index should be removed from the lexer.
    size_t commentStorageSize_;

    /// Stored token storage size.
    /// If we backtrack, we must also delete the previously stored tokens.
    size_t tokenStorageSize_;

   public:
    SavePoint(JSLexer *lexer)
        : lexer_(lexer),
          kind_(lexer_->getCurToken()->getKind()),
          ident_(
              kind_ == TokenKind::identifier ||
                      lexer_->getCurToken()->isResWord()
                  ? lexer_->getCurToken()->getResWordOrIdentifier()
                  : nullptr),
          loc_(lexer_->getCurLoc()),
          range_(lexer_->getCurToken()->getSourceRange()),
          prevTokenEndLoc_(lexer->getPrevTokenEndLoc()),
          newLineBeforeCurrentToken_(lexer->isNewLineBeforeCurrentToken()),
          commentStorageSize_(lexer->getStoredComments().size()),
          tokenStorageSize_(lexer_->getStoredTokens().size()) {
      assert(
          (isPunctuatorDbg(kind_) || kind_ == TokenKind::identifier ||
           lexer_->getCurToken()->isResWord()) &&
          "SavePoint can only be used for punctuators and names");
    }

    /// Restore the state of the lexer to the originally saved state.
    void restore() {
      if (kind_ == TokenKind::identifier) {
        lexer_->unsafeSetIdentifier(ident_, loc_, range_);
      } else if (
          kind_ > TokenKind::_first_resword &&
          kind_ < TokenKind::_last_resword) {
        lexer_->unsafeSetReservedWord(kind_, ident_, loc_, range_);
      } else {
        lexer_->unsafeSetPunctuator(kind_, loc_, range_);
      }

      lexer_->prevTokenEndLoc_ = prevTokenEndLoc_;
      lexer_->newLineBeforeCurrentToken_ = newLineBeforeCurrentToken_;

      if (lexer_->storeComments_ &&
          commentStorageSize_ < lexer_->commentStorage_.size()) {
        lexer_->commentStorage_.erase(
            lexer_->commentStorage_.begin() + commentStorageSize_,
            lexer_->commentStorage_.end());
      }

      if (LLVM_UNLIKELY(lexer_->getStoreTokens()) &&
          tokenStorageSize_ < lexer_->tokenStorage_.size()) {
        lexer_->tokenStorage_.erase(
            lexer_->tokenStorage_.begin() + tokenStorageSize_,
            lexer_->tokenStorage_.end());
      }
      // splitLessLess() can have changed the current token.
      if (LLVM_UNLIKELY(lexer_->getStoreTokens()) &&
          !lexer_->tokenStorage_.empty())
        lexer_->tokenStorage_.back() = StoredToken(kind_, range_);
    }
  };

  /// Convert the current token to an identifier-operator token.
  /// Identifiers for new TokenKinds can be added here.
  /// \pre the current token is an identifier which is an IDENT_OP operator.
  /// \param the IDENT_OP token kind to convert to.
  void convertCurTokenToIdentOp(TokenKind kind) {
    assert(token_.getKind() == TokenKind::identifier);
    assert(token_.getIdentifier()->str() == tokenKindStr(kind));
    token_.setIdentOp(kind);
  }

 private:
  /// Skip over whitespace that doesn't need to modify any flags in the JSLexer.
  /// Does not skip over newlines due to newLineBeforeCurrentToken_.
  /// Does not skip over comments.
  /// Used to avoid lookahead.
  /// \return the character at curCharPtr_ at the end.
  char optimisticSkipWhitespace();

  /// Initialize the storage with the characters between \p begin and \p end.
  inline void initStorageWith(const char *begin, const char *end);

  /// Encode a Unicode codepoint into a UTF8 sequence and append it to \p
  /// storage. Code points above 0xFFFF are encoded into UTF16, and the
  /// resulting surrogate pair values are encoded individually into UTF8.
  static inline void appendUnicodeToStorage(
      uint32_t cp,
      llvh::SmallVectorImpl<char> &storage);

  /// Encode a Unicode codepoint into a UTF8 sequence and append it to \ref
  /// tmpStorage_. Code points above 0xFFFF are encoded into UTF16, and the
  /// resulting surrogate pair values are encoded individually into UTF8.
  inline void appendUnicodeToStorage(uint32_t cp) {
    appendUnicodeToStorage(cp, tmpStorage_);
  }

  /// Decode a UTF8 sequence, advancing the current pointer and reporting
  /// errors.
  inline uint32_t decodeUTF8();

  /// Decode a UTF8 sequence when it is already known that it is not ASCII.
  /// In other words, isUTF8Start(*at) == true
  /// \param at points to the sequence and is incremented past it.
  inline uint32_t _decodeUTF8SlowPath(const char *&at);

  /// Decode a UTF8 sequence at the specified address \p at without
  /// reporting errors.
  ///
  /// The caller must have already ensured that the first byte is not ASCII.
  /// The caller can verify the decoded value and optionally update the current
  /// pointer.
  ///
  /// \return the decoded value and the incremented pointer
  inline std::pair<uint32_t, const char *> _peekUTF8(const char *at) const;

  /// Decode a UTF8 sequence without advancing the current pointer and without
  /// reporting errors.
  ///
  /// The caller must have already ensured that the first byte is not ASCII.
  /// The caller can verify the decoded value and optionally update the current
  /// pointer.
  ///
  /// \return the decoded value and the incremented current pointer
  inline std::pair<uint32_t, const char *> _peekUTF8() const;

  /// Decode a unicode escape sequence in the form "\uXXXX".
  ///
  /// \ref curCharPtr_  must point to the backslash of the escape. It will be
  /// updated to point to the first character after the escape.
  uint32_t consumeUnicodeEscape();

  /// Decode a unicode escape sequence in the form "\uXXXX".
  /// Does not report any errors.
  ///
  /// \ref curCharPtr_  must point to the backslash of the escape. It will be
  /// updated to point to the first character after the escape.
  /// On failure, curCharPtr_ will be reset to where it was when the function
  /// was called.
  /// \return the resultant code point on success, None on error.
  llvh::Optional<uint32_t> consumeUnicodeEscapeOptional();

  /// Specify the types of identifiers which should be allowed when consuming
  /// identifiers.
  enum class IdentifierMode {
    /// Standard JavaScript identifiers only.
    JS,
    /// JavaScript identifiers and '-'.
    JSX,
    /// JavaScript identifiers and identifiers which begin with '@'.
    Flow,
  };

  /// Decode an IdentifierStart production per ES5.1 7.6.
  /// \return whether an IdentifierStart was successfully decoded.
  bool consumeIdentifierStart();

  /// Decode a sequence (possibly empty) of IdentifierPart.
  template <IdentifierMode Mode>
  void consumeIdentifierParts();

  /// Decode an IdentifierPart per ES5.1 7.6 that does not begin with a
  /// backslash.
  /// \return true if an IdentifierPart was decoded, false if the current
  /// character was a backslash or not an IdentifierPart.
  template <IdentifierMode Mode>
  bool consumeOneIdentifierPartNoEscape();

  /// Record the escape at the current character, which follows the backslash,
  /// in legacyEscapeLoc_, and report an error in strict mode.
  /// \return false if too many errors were reported.
  bool recordLegacyEscape();

  /// Scan an octal number after the first character has been recognized
  /// (but not consumed yet). \p maxLen is the maximum length including the
  /// first character.
  unsigned char consumeOctal(unsigned maxLen);

  /// Scan a hex number after the first character has been recognized but not
  /// consumed.
  /// \param requiredLen is the number of digits in the hex literal.
  /// \param errorOnFail if true, report an error on failing to recognize a hex
  ///   number.
  llvh::Optional<uint32_t> consumeHex(
      unsigned requiredLen,
      bool errorOnFail = true);

  /// Scan a hex number inside the braces in \u{CodePoint}.
  /// \param errorOnFail whether to report error on failure.
  /// \ref curCharPtr_ must point to the opening { of the escape, and will
  /// be updated to point after the closing }.
  /// \return the resultant number on success, None on failure.
  llvh::Optional<uint32_t> consumeBracedCodePoint(bool errorOnFail = true);

#if HERMES_PARSE_JSX
  /// Decode an HTML entity in the form "&NAME;", "&#NUMBER;", or "&xHEX;".
  ///
  /// \ref curCharPtr_  must point to the ampersand at the start of the entity.
  /// It will be updated to point to the first character after the semicolon. On
  /// failure, curCharPtr_ will be reset to where it was when the function was
  /// called.
  ///
  /// \return the resultant code point on success, None on failure if the
  /// ampersand is not the start of an HTML entity.
  llvh::Optional<uint32_t> consumeHTMLEntityOptional();
#endif

  /// Consume a line comment starting with from \p start and \return the comment
  /// excluding the line terminator. Update curCharPtr_ to point after the line
  /// terminator.
  llvh::StringRef lineCommentHelper(const char *start);

  /// Consume a line comment starting with from \p start. Optionally store the
  /// comment in comment storage. Update curCharPtr_ to point after the line
  /// terminator.
  /// Process magic comments.
  void scanLineComment(const char *start);

  /// Skip until after the end of the block comment.
  /// \return the updated source pointer.
  const char *skipBlockComment(const char *start);

  /// \return whether the token at \p ptr continues an expression that ends in a
  /// line before it, so that there is no automatic semicolon between them.
  /// \pre \p ptr isn't at a `/`, which can also start a comment.
  bool continuesExpression(const char *ptr);

  void scanNumber(GrammarContext grammarContext);

  /// \return whether a number is certainly a part of a type, which can't have
  ///   legacy numbers like `010`. On a new line, it can also start the next
  ///   statement.
  bool isNumberInType(GrammarContext grammarContext) const {
    return grammarContext == GrammarContext::Type &&
        !newLineBeforeCurrentToken_;
  }

  /// Recognise a reserved word depending on the mode (strict vs non-strict).
  /// \return \c TokenKind::identifier if the word wasn't recognized, or the
  ///   \c TokenKind of the word otherwise.
  TokenKind scanReservedWord(const char *start, unsigned length);

  /// \return whether names are scanned like in a Flow type, where they can
  ///   contain an `@` and `%checks` is one too.
  bool isFlowType(GrammarContext grammarContext) const {
    return HERMES_PARSE_FLOW && grammarContext == GrammarContext::Type &&
        isFlow_;
  }

  /// Attempt to scan an identifier with the assumption that there are no
  /// Unicode escapes or UTF-8 characters, meaning that there is no neet to copy
  /// it into a temporary buffer. If an escape or UTF-8 character is
  /// encountered, add the currently scanned part to the storage and continue by
  /// invoking the slow path scanIdentifierParts().
  template <IdentifierMode Mode>
  void scanIdentifierFastPath(const char *start);
  void scanIdentifierFastPathInContext(
      const char *start,
      GrammarContext grammarContext) {
    if (HERMES_PARSE_JSX &&
        LLVM_UNLIKELY(grammarContext == GrammarContext::AllowJSXIdentifier)) {
      scanIdentifierFastPath<IdentifierMode::JSX>(start);
    } else if (LLVM_UNLIKELY(isFlowType(grammarContext))) {
      scanIdentifierFastPath<IdentifierMode::Flow>(start);
    } else {
      scanIdentifierFastPath<IdentifierMode::JS>(start);
    }
  }

  template <IdentifierMode Mode>
  void scanIdentifierParts();
  void scanIdentifierPartsInContext(GrammarContext grammarContext) {
    if (HERMES_PARSE_JSX &&
        LLVM_UNLIKELY(grammarContext == GrammarContext::AllowJSXIdentifier)) {
      scanIdentifierParts<IdentifierMode::JSX>();
    } else if (LLVM_UNLIKELY(isFlowType(grammarContext))) {
      scanIdentifierParts<IdentifierMode::Flow>();
    } else {
      scanIdentifierParts<IdentifierMode::JS>();
    }
  }

  /// Scan a private identifier.
  /// \pre curCharPtr_ is on the '#'.
  /// \return true on success, false on error.
  bool scanPrivateIdentifier();

  template <bool JSX>
  void scanString();
  void scanStringInContext(GrammarContext grammarContext) {
#if HERMES_PARSE_JSX
    LLVM_UNLIKELY(grammarContext == GrammarContext::AllowJSXIdentifier)
    ? scanString<true>() :
#endif
    scanString<false>();
  }

  void scanRegExp();

  /// Attempt to scan a template literal starting at ` or at }.
  void scanTemplateLiteral();

  /// Convert the surrogates into \p str into a valid UTF-8 sequence, and unique
  /// it into the string table.
  UniqueString *convertSurrogatesInString(llvh::StringRef str);

  /// Set the current token kind to \p kind without any checks and seek to
  /// \p loc.
  /// Should only be used for save point use-cases.
  void unsafeSetPunctuator(TokenKind kind, SMLoc loc, SMRange range) {
    assert(isPunctuatorDbg(kind) && "must set a punctuator");
    token_.setPunctuator(kind);
    token_.setRange(range);
    seek(loc);
  }

  /// Set the current token kind to \p kind without any checks and seek to
  /// \p loc.
  /// Should only be used for save point use-cases.
  void unsafeSetIdentifier(UniqueString *ident, SMLoc loc, SMRange range) {
    token_.setIdentifier(ident);
    token_.setRange(range);
    seek(loc);
  }

  /// Set the current token kind to \p kind without any checks and seek to
  /// \p loc.
  /// Should only be used for save point use-cases.
  void unsafeSetReservedWord(
      TokenKind kind,
      UniqueString *ident,
      SMLoc loc,
      SMRange range) {
    token_.setResWord(kind, ident);
    token_.setRange(range);
    seek(loc);
  }

  /// Finish a new token, setting the new token's end location.
  /// Save the previous token's end location in prevTokenEndLoc_.
  /// Store the current token in the storage if storeTokens_ is set.
  inline void finishToken(const char *end) {
    prevTokenEndLoc_ = token_.getEndLoc();
    token_.setEnd(end);
    if (LLVM_UNLIKELY(storeTokens_)) {
      storeCurrentToken();
    }
  }

  /// Initialize the parser for a given source buffer id.
  void initializeWithBufferId(uint32_t bufId);

  /// Create/lookup identifiers for all reserved words used during parsing.
  void initializeReservedIdentifiers();

  /// Report an error for the range from startLoc to curCharPtr.
  bool errorRange(SMLoc startLoc, const llvh::Twine &msg) {
    return error({startLoc, SMLoc::getFromPointer(curCharPtr_)}, msg);
  }

  /// Report an error using the current token's location.
  bool error(const llvh::Twine &msg) {
    return error(token_.getSourceRange(), msg);
  }

  /// Emit an error at the specified source location. If the maximum number of
  /// errors has been reached, return false and move the scanning pointer to
  /// EOF.
  /// \return false if too many errors have been emitted and we need to abort.
  bool error(SMLoc loc, const llvh::Twine &msg);

  /// Emit an error at the specified source range. If the maximum number of
  /// errors has been reached, return false and move the scanning pointer to
  /// EOF.
  /// \return false if too many errors have been emitted and we need to abort.
  bool error(SMRange range, const llvh::Twine &msg);

  /// Emit an error at the specified source location and range. If the maximum
  /// number of errors has been reached, return false and move the scanning
  /// pointer to EOF.
  /// \return false if too many errors have been emitted and we need to abort.
  bool error(SMLoc loc, SMRange range, const llvh::Twine &msg);
};

inline void JSLexer::initStorageWith(const char *begin, const char *end) {
  tmpStorage_.clear();
  tmpStorage_.append(begin, end);
}

inline void JSLexer::appendUnicodeToStorage(
    uint32_t cp,
    llvh::SmallVectorImpl<char> &storage) {
  // Sized to allow for two 16-bit values to be encoded.
  // A 16-bit value takes up to three bytes encoded in UTF-8.
  char buf[8];
  char *d = buf;
  // We need to normalize code points which would be encoded with a surrogate
  // pair. Note that this produces technically invalid UTF-8.
  if (LLVM_LIKELY(cp < 0x10000)) {
    hermes::encodeUTF8(d, cp);
  } else {
    assert(cp <= UNICODE_MAX_VALUE && "invalid Unicode value");
    cp -= 0x10000;
    hermes::encodeUTF8(d, UTF16_HIGH_SURROGATE + ((cp >> 10) & 0x3FF));
    hermes::encodeUTF8(d, UTF16_LOW_SURROGATE + (cp & 0x3FF));
  }
  storage.append(buf, d);
}

inline uint32_t JSLexer::decodeUTF8() {
  const char *saveStart = curCharPtr_;
  return hermes::decodeUTF8<false>(
      curCharPtr_, [this, saveStart](const Twine &msg) {
        error(SMLoc::getFromPointer(saveStart), msg);
      });
}

inline uint32_t JSLexer::_decodeUTF8SlowPath(const char *&at) {
  return hermes::_decodeUTF8SlowPath<false>(at, [this, at](const Twine &msg) {
    error(SMLoc::getFromPointer(at), msg);
  });
}

inline std::pair<uint32_t, const char *> JSLexer::_peekUTF8(
    const char *at) const {
  uint32_t ch =
      hermes::_decodeUTF8SlowPath<false>(at, [](const llvh::Twine &) {});
  return std::make_pair(ch, at);
}

inline std::pair<uint32_t, const char *> JSLexer::_peekUTF8() const {
  return _peekUTF8(curCharPtr_);
}

} // namespace parser
} // namespace hermes

#endif // HERMES_PARSER_JSLEXER_H
