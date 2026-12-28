/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_PARSER_JSONLEXER_H
#define HERMES_PARSER_JSONLEXER_H

#include "hermes/Support/UTF16Stream.h"
#include "hermes/VM/IdentifierTable.h"
#include "hermes/VM/JSLib/JSONKeyPredictor.h"
#include "hermes/VM/Runtime.h"
#include "hermes/VM/StringPrimitive.h"
#include "hermes/VM/TwineChar16.h"

namespace hermes {
namespace vm {

class Runtime;

enum class JSONTokenKind : uint8_t {
  String,
  Number,
  True,
  False,
  Null,
  Comma,
  Colon,
  LBrace,
  RBrace,
  LSquare,
  RSquare,
  // Whitespace and error are never returned from a call to advancing the lexer,
  // they're only used internally by the lexer.
  Error,
  Whitespace,
  Eof,
  None,
};

/// Encapsulates the information contained in the current token.
/// We only ever create one of these, but it is cleaner to keep the data
/// in a separate class.
class JSONToken {
  JSONTokenKind kind_{JSONTokenKind::None};
  double numberValue_{};

  /// The starting character of this token.
  char16_t firstChar_{};

  JSONToken(const JSONToken &) = delete;
  const JSONToken &operator=(const JSONToken &) = delete;

  struct : public Locals {
    PinnedValue<StringPrimitive> stringValue;
    PinnedValue<SymbolID> symbolValue;
  } lv_;
  LocalsRAII lraii_;

 public:
  explicit JSONToken(Runtime &runtime) : lraii_(runtime, &lv_) {}

  JSONTokenKind getKind() const {
    return kind_;
  }

  double getNumber() const {
    assert(getKind() == JSONTokenKind::Number);
    return numberValue_;
  }

  Handle<StringPrimitive> getStrAsPrim() const {
    assert(getKind() == JSONTokenKind::String);
    return lv_.stringValue;
  }

  Handle<SymbolID> getStrAsSymbol() const {
    assert(getKind() == JSONTokenKind::String);
    return lv_.symbolValue;
  }

  char16_t getFirstChar() const {
    return firstChar_;
  }
  void setFirstChar(char16_t firstChar) {
    firstChar_ = firstChar;
  }

  void setPunctuator(JSONTokenKind kind) {
    kind_ = kind;
  }
  void setEof() {
    kind_ = JSONTokenKind::Eof;
    firstChar_ = 0;
  }
  void invalidate() {
    kind_ = JSONTokenKind::None;
  }

  void setNumber(double number) {
    kind_ = JSONTokenKind::Number;
    numberValue_ = number;
  }
  void setString(StringPrimitive *str) {
    kind_ = JSONTokenKind::String;
    lv_.stringValue = str;
  }
  void setSymbol(SymbolID sym) {
    kind_ = JSONTokenKind::String;
    lv_.symbolValue = sym;
  }
};

/// These are all the different input encodings that JSONLexer supports.
enum class EncodingKind { ASCII, UTF16, UTF8 };

/// EncodingTraits contains the information that the lexer needs in order to
/// iterate through the encoded input.
template <EncodingKind>
struct EncodingTraits;

/// ASCII specialization
template <>
struct EncodingTraits<EncodingKind::ASCII> {
  using CharT = char;
  static constexpr bool UsesRawPtr = true;
  struct Iterator {
    const CharT *cur;
    const CharT *end;
  };
};

/// UTF16 specialization
template <>
struct EncodingTraits<EncodingKind::UTF16> {
  using CharT = char16_t;
  static constexpr bool UsesRawPtr = true;
  struct Iterator {
    const CharT *cur;
    const CharT *end;
  };
};

/// UTF8 specialization
template <>
struct EncodingTraits<EncodingKind::UTF8> {
  /// Even though the underlying storage is char8_t, the API that
  /// UTF16Stream exposes is char16_t.
  using CharT = char16_t;
  static constexpr bool UsesRawPtr = false;
  struct Iterator {
    /// UTF16Stream is capable of converting UTF8 input data to a stream of
    /// UTF16 values.
    UTF16Stream cur;
  };
};

template <EncodingKind Kind>
class JSONLexer {
 private:
  using Traits = EncodingTraits<Kind>;
  using CharT = typename Traits::CharT;
  using StrAsSymbol = std::true_type;
  using StrAsValue = std::false_type;

  /// The key prediction state of a lexer that reads through raw pointers.
  class KeyPrediction {
   public:
    /// Set up for an input of \p inputLength code units. Allocates nothing.
    explicit KeyPrediction(size_t inputLength)
        : longInput(inputLength >= JSONKeyPredictor<CharT>::kMinInputLength) {}

    /// Predicts each key from the previous key at the same slot.
    JSONKeyPredictor<CharT> predictor;
    /// Whether the input is long enough for prediction to run; if not,
    /// prediction is never enabled.
    bool longInput;
    /// Set by scanString<StrAsSymbol> when the string it scanned had an
    /// escape; advancePredictedKey clears it before the scan.
    bool keyHadEscape = false;
  };

  /// Stands in for KeyPrediction in a lexer that does not predict keys.
  class NoKeyPrediction {
   public:
    /// Nothing to set up.
    NoKeyPrediction() = default;
  };

  /// It's important to keep the iterator fields at the very beginning of the
  /// layout. There was a consistent, measureable perf regression when the
  /// cursor pointer was not located at offset 0.
  typename EncodingTraits<Kind>::Iterator iter_;
  Runtime &runtime_;
  JSONToken token_;
  /// Key prediction, for lexers over raw pointers only.
  std::conditional_t<Traits::UsesRawPtr, KeyPrediction, NoKeyPrediction> keys_;

 public:
  /// Constructor for when we can work directly with raw pointers.
  template <typename U = Traits, typename = std::enable_if_t<U::UsesRawPtr>>
  JSONLexer(Runtime &runtime, llvh::ArrayRef<CharT> str)
      : iter_{str.begin(), str.end()},
        runtime_(runtime),
        token_(runtime),
        keys_(str.size()) {}

  /// Constructor for when we *cannot* work directly with raw pointers.
  template <typename U = Traits, typename = std::enable_if_t<!U::UsesRawPtr>>
  JSONLexer(Runtime &runtime, UTF16Stream &&jsonString)
      : iter_{std::move(jsonString)}, runtime_(runtime), token_(runtime) {}

  /// \return the current token.
  const JSONToken *getCurToken() const {
    assert(
        token_.getKind() != JSONTokenKind::None &&
        "Obtaining an invalid token");
    return &token_;
  }

  /// Scan the next token, and store it in token_.
  /// \return Exception if error occurs.
  /// All whitespace is skipped before the new token.
  LLVM_NODISCARD ExecutionStatus advance();

  /// Same as advance, except if a string is encountered, it will parse it into
  /// the current token's symbol field.
  LLVM_NODISCARD ExecutionStatus advanceStrAsSymbol();

  /// Same as advanceStrAsSymbol, for a token where the parser expects an
  /// object key, at slot (\p depth, \p pos) as JSONKeyPredictor defines it.
  /// Once prediction is enabled, a key at an in-bounds slot is looked up in
  /// the predictor first; a key that misses is scanned as by
  /// advanceStrAsSymbol and, if it has no escape, recorded in the slot. The
  /// UTF-8 lexer does not predict. The test that skips prediction is inline;
  /// the rest is in advancePredictedKey.
  LLVM_NODISCARD ExecutionStatus advanceKey(uint32_t depth, uint32_t pos) {
    if constexpr (Traits::UsesRawPtr) {
      // Unlikely only for layout: the depth and position computations then
      // stay off the path of a parse that never predicts.
      if (LLVM_UNLIKELY(keys_.predictor.isEnabled()) &&
          JSONKeyPredictor<CharT>::inBounds(depth, pos))
        return advancePredictedKey(depth, pos);
    }
    return advanceStrAsSymbol();
  }

  /// Make key prediction eligible for the rest of the parse, if the input is
  /// long enough, keeping the predicted keys' SymbolIDs in \p symbols (see
  /// JSONKeyPredictor::enable). The parser calls it whenever an object closes
  /// through its hidden-class cache. Does nothing in the UTF-8 lexer.
  void enableKeyPrediction(MutableHandle<ArrayStorage> symbols) {
    if constexpr (Traits::UsesRawPtr) {
      if (keys_.longInput)
        keys_.predictor.enable(symbols);
    } else {
      (void)symbols;
    }
  }

  /// \return the key prediction counters, or null in the UTF-8 lexer.
  const JSONKeyPredictionStats *keyPredictionStats() const {
    if constexpr (Traits::UsesRawPtr)
      return &keys_.predictor.stats();
    else
      return nullptr;
  }

  /// Raise a JSON parse exception with message \p msg.
  /// token_ will also be invalidated.
  LLVM_NODISCARD ExecutionStatus error(const TwineChar16 &msg) {
    token_.invalidate();
    return runtime_.raiseSyntaxError(
        TwineChar16("JSON Parse error: ").concat(msg));
  }

  /// Report a JSON parse exception with message \p msg,
  /// at the character \p ch.
  LLVM_NODISCARD ExecutionStatus
  errorWithChar(const TwineChar16 &msg, char16_t ch) {
    return error(msg.concat(UTF16Ref(&ch, 1)));
  }

  /// Raise a JSON parse unexpected character error.
  LLVM_NODISCARD ExecutionStatus errorUnexpectedChar() {
    if (token_.getKind() == JSONTokenKind::Eof) {
      return error("Unexpected end of input");
    }
    return errorWithChar(
        u"Unexpected character: ", getCurToken()->getFirstChar());
  }

 private:
  /// \return true if there is more input left for the lexer to consume.
  inline bool hasChar() {
    if constexpr (Traits::UsesRawPtr) {
      return iter_.cur < iter_.end;
    } else {
      return iter_.cur.hasChar();
    }
  }

  /// The part of advanceKey that predicts: requires a lexer over raw
  /// pointers, prediction enabled and an in-bounds slot (\p depth, \p pos).
  LLVM_NODISCARD ExecutionStatus
  advancePredictedKey(uint32_t depth, uint32_t pos);

  /// Advance the lexer by a single token. The parameter forKey determines how
  /// strings are stored in the lexer.
  template <typename ForKey>
  LLVM_NODISCARD ExecutionStatus advanceHelper();

  /// Parse a JSONNumber.
  LLVM_NODISCARD ExecutionStatus scanNumber();

  /// Parse a JSONString. If ForKey is std::true_type, then the string will be
  /// parsed into a symbol. If ForKey is std::false_type, the scanned string
  /// will be turned into a new StringPrimitive. In a lexer over raw pointers,
  /// a symbol scan that meets an escape sets keys_.keyHadEscape.
  template <typename ForKey>
  LLVM_NODISCARD ExecutionStatus scanString();

  /// Parse a reserved keyword.
  LLVM_NODISCARD ExecutionStatus scanWord(const char *word);

  /// Parse `true`
  LLVM_NODISCARD ExecutionStatus scanTrue() {
    return scanWord("true");
  }

  /// Parse `false`
  LLVM_NODISCARD ExecutionStatus scanFalse() {
    return scanWord("false");
  }

  /// Parse `null`
  LLVM_NODISCARD ExecutionStatus scanNull() {
    return scanWord("null");
  }

  /// Move the iterator forward one character.
  LLVM_NODISCARD ExecutionStatus bumpIterator() {
    ++iter_.cur;
    return ExecutionStatus::RETURNED;
  }

  LLVM_NODISCARD ExecutionStatus handleError() {
    return errorWithChar(u"Unexpected character: ", *iter_.cur);
  }

  /// Parse a unicode code point and \return the char16 value.
  /// On error, \return llvh::None.
  CallResult<char16_t> consumeUnicode();
};

} // namespace vm
} // namespace hermes

#endif // HERMES_PARSER_JSONLEXER_H
