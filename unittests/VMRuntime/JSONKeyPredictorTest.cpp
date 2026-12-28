/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "VMRuntimeTestHelpers.h"

#include "hermes/VM/JSLib/JSONKeyPredictor.h"
#include "hermes/VM/JSLib/RuntimeJSONParse.h"

#include <algorithm>
#include <memory>
#include <string>

using namespace hermes::vm;

namespace {

using JSONKeyPredictorTest = RuntimeTestFixture;

/// \return \p s widened to the code unit type \p CharT.
template <typename CharT>
std::basic_string<CharT> widen(const std::string &s) {
  return std::basic_string<CharT>(s.begin(), s.end());
}

/// Look up the key at the start of \p input in slot (\p depth, \p pos) of
/// \p pred. \return the code units consumed, and set \p sym on a hit.
template <typename CharT>
uint32_t lookupIn(
    JSONKeyPredictor<CharT> &pred,
    uint32_t depth,
    uint32_t pos,
    const std::basic_string<CharT> &input,
    SymbolID *sym) {
  return pred.lookup(
      depth, pos, input.data(), input.data() + input.size(), sym);
}

/// Record `ab` at (1, 0) in a predictor over \p CharT code units, then check
/// that only an exact `"ab"` at that slot hits.
template <typename CharT>
void checkHitAndMiss(Runtime &runtime) {
  JSONKeyPredictor<CharT> pred;
  struct : public Locals {
    PinnedValue<SymbolID> sym;
    PinnedValue<ArrayStorage> symbols;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  pred.enable(lv.symbols);
  ASSERT_TRUE(pred.isEnabled());
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 1));
  auto symRes = getSymbolHandleForTest(runtime, createASCIIRef("ab"), lv.sym);
  ASSERT_NE(ExecutionStatus::EXCEPTION, symRes.getStatus());

  // The recorded key lives in its own buffer: a hit compares contents.
  const std::basic_string<CharT> recorded = widen<CharT>("ab");
  pred.record(runtime, 1, 0, recorded.data(), recorded.size(), *lv.sym);

  SymbolID found;
  EXPECT_EQ(4u, lookupIn(pred, 1, 0, widen<CharT>("\"ab\":1"), &found));
  EXPECT_EQ(*lv.sym, found);

  found = SymbolID{};
  // Same length, different code unit.
  EXPECT_EQ(0u, lookupIn(pred, 1, 0, widen<CharT>("\"ac\":1"), &found));
  // The recorded key is a prefix of the input key.
  EXPECT_EQ(0u, lookupIn(pred, 1, 0, widen<CharT>("\"abc\":1"), &found));
  // The input key is a prefix of the recorded key.
  EXPECT_EQ(0u, lookupIn(pred, 1, 0, widen<CharT>("\"a\":1"), &found));
  // No leading quote.
  EXPECT_EQ(0u, lookupIn(pred, 1, 0, widen<CharT>("ab\":1"), &found));
  // A slot nothing was recorded in.
  EXPECT_EQ(0u, lookupIn(pred, 1, 1, widen<CharT>("\"ab\":1"), &found));
  EXPECT_TRUE(found.isInvalid());

  EXPECT_EQ(1u, pred.stats().hits);
  EXPECT_EQ(5u, pred.stats().misses);
}

TEST_F(JSONKeyPredictorTest, HitAndMiss) {
  {
    SCOPED_TRACE("char");
    checkHitAndMiss<char>(runtime);
  }
  {
    SCOPED_TRACE("char16_t");
    checkHitAndMiss<char16_t>(runtime);
  }
}

/// Look up \p text at (1, 0) of \p pred, from a heap buffer allocated to
/// exactly the length of \p text, so ASan reports any read at or past its end.
/// \return the code units consumed, and set \p sym on a hit.
template <typename CharT>
uint32_t lookupExact(
    JSONKeyPredictor<CharT> &pred,
    const std::string &text,
    SymbolID *sym) {
  const std::basic_string<CharT> wide = widen<CharT>(text);
  std::unique_ptr<CharT[]> buf(new CharT[wide.size()]);
  std::copy(wide.begin(), wide.end(), buf.get());
  return pred.lookup(1, 0, buf.get(), buf.get() + wide.size(), sym);
}

/// Record `abc` at (1, 0) in a predictor over \p CharT code units, then look
/// it up in inputs that end exactly where the key, or a part of it, ends.
template <typename CharT>
void checkExactLengthEnd(Runtime &runtime) {
  JSONKeyPredictor<CharT> pred;
  struct : public Locals {
    PinnedValue<SymbolID> sym;
    PinnedValue<ArrayStorage> symbols;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  pred.enable(lv.symbols);
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 1));
  auto symRes = getSymbolHandleForTest(runtime, createASCIIRef("abc"), lv.sym);
  ASSERT_NE(ExecutionStatus::EXCEPTION, symRes.getStatus());
  const std::basic_string<CharT> recorded = widen<CharT>("abc");
  pred.record(runtime, 1, 0, recorded.data(), recorded.size(), *lv.sym);

  // The input ends inside the key: a miss, with no read past the end.
  for (const char *text : {"\"abc", "\"ab"}) {
    SCOPED_TRACE(text);
    SymbolID found;
    EXPECT_EQ(0u, lookupExact(pred, text, &found));
    EXPECT_TRUE(found.isInvalid());
  }
  // The input ends right after the closing quote: exactly n + 2 code units
  // remain, which is enough for a hit.
  SymbolID found;
  EXPECT_EQ(5u, lookupExact(pred, "\"abc\"", &found));
  EXPECT_EQ(*lv.sym, found);

  EXPECT_EQ(1u, pred.stats().hits);
  EXPECT_EQ(2u, pred.stats().misses);
}

TEST_F(JSONKeyPredictorTest, ExactLengthEnd) {
  {
    SCOPED_TRACE("char");
    checkExactLengthEnd<char>(runtime);
  }
  {
    SCOPED_TRACE("char16_t");
    checkExactLengthEnd<char16_t>(runtime);
  }
}

TEST_F(JSONKeyPredictorTest, Bounds) {
  using P = JSONKeyPredictor<char>;
  EXPECT_TRUE(P::inBounds(1, 0));
  EXPECT_TRUE(P::inBounds(16, 31));
  EXPECT_FALSE(P::inBounds(0, 0));
  EXPECT_FALSE(P::inBounds(17, 0));
  EXPECT_FALSE(P::inBounds(1, 32));
}

TEST_F(JSONKeyPredictorTest, RowsOnDemand) {
  JSONKeyPredictor<char> pred;
  struct : public Locals {
    PinnedValue<ArrayStorage> symbols;
  } roots;
  LocalsRAII rootsRAII(runtime, &roots);
  EXPECT_FALSE(pred.isEnabled());
  pred.enable(roots.symbols);
  EXPECT_EQ(0u, pred.stats().rows);

  // A lookup at a depth without a row is a miss and creates no row.
  SymbolID found;
  EXPECT_EQ(0u, lookupIn(pred, 1, 0, std::string("\"ab\":1"), &found));
  EXPECT_EQ(1u, pred.stats().misses);
  EXPECT_EQ(0u, pred.stats().rows);

  // One row per depth, created once.
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 1));
  EXPECT_EQ(1u, pred.stats().rows);
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 2));
  EXPECT_EQ(2u, pred.stats().rows);
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 1));
  EXPECT_EQ(2u, pred.stats().rows);
}

TEST_F(JSONKeyPredictorTest, MissingRow) {
  JSONKeyPredictor<char> pred;
  struct : public Locals {
    PinnedValue<SymbolID> sym;
    PinnedValue<ArrayStorage> symbols;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  pred.enable(lv.symbols);
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 2));
  auto symRes = getSymbolHandleForTest(runtime, createASCIIRef("ab"), lv.sym);
  ASSERT_NE(ExecutionStatus::EXCEPTION, symRes.getStatus());
  const std::string recorded = "ab";
  pred.record(runtime, 2, 0, recorded.data(), recorded.size(), *lv.sym);

  // The same key text at depth 3, which has no row: a miss, no row created.
  SymbolID found;
  EXPECT_EQ(0u, lookupIn(pred, 3, 0, std::string("\"ab\":1"), &found));
  EXPECT_TRUE(found.isInvalid());
  EXPECT_EQ(1u, pred.stats().rows);
  // Depth 2 still hits.
  EXPECT_EQ(4u, lookupIn(pred, 2, 0, std::string("\"ab\":1"), &found));
  EXPECT_EQ(*lv.sym, found);
  EXPECT_EQ(1u, pred.stats().hits);
  EXPECT_EQ(1u, pred.stats().misses);
}

/// Intern \p key, record it at (\p depth, 0) of \p pred and store its symbol
/// in \p sym, keeping no root of it: afterwards only the predictor
/// references the symbol.
void recordUnrooted(
    Runtime &runtime,
    JSONKeyPredictor<char> &pred,
    uint32_t depth,
    const std::string &key,
    SymbolID *sym) {
  struct : public Locals {
    PinnedValue<SymbolID> sym;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto symRes =
      getSymbolHandleForTest(runtime, createASCIIRef(key.c_str()), lv.sym);
  ASSERT_NE(ExecutionStatus::EXCEPTION, symRes.getStatus());
  *sym = *lv.sym;
  pred.record(runtime, depth, 0, key.data(), key.size(), *sym);
}

/// Check that \p sym is live, names \p key, and is what \p pred finds for
/// \p key at (\p depth, 0).
void expectRecordedSymbol(
    Runtime &runtime,
    JSONKeyPredictor<char> &pred,
    uint32_t depth,
    const std::string &key,
    SymbolID sym) {
  // Only the HERMES_SLOW_DEBUG check fails cleanly if the symbol was freed;
  // the reads after it would touch a free identifier table slot.
#ifdef HERMES_SLOW_DEBUG
  ASSERT_TRUE(runtime.isSymbolLive(sym));
#endif
  StringPrimitive *str = runtime.getStringPrimFromSymbolID(sym);
  ASSERT_TRUE(str->isASCII());
  auto ref = str->getStringRef<char>();
  EXPECT_EQ(key, std::string(ref.data(), ref.size()));
  SymbolID found;
  EXPECT_EQ(
      key.size() + 2, lookupIn(pred, depth, 0, "\"" + key + "\":1", &found));
  EXPECT_EQ(sym, found);
}

TEST_F(JSONKeyPredictorTest, RowGrowthKeepsSymbols) {
  JSONKeyPredictor<char> pred;
  struct : public Locals {
    PinnedValue<ArrayStorage> symbols;
  } roots;
  LocalsRAII rootsRAII(runtime, &roots);
  pred.enable(roots.symbols);
  // Keys no other test or runtime structure interns.
  const std::string key1 = "jsonKeyPredictorTestRowOneKey";
  const std::string key2 = "jsonKeyPredictorTestRowTwoKey";
  SymbolID sym1, sym2;

  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 1));
  recordUnrooted(runtime, pred, 1, key1, &sym1);
  // The storage, created for exactly one row, is full: the second row
  // replaces it, and row 1's symbol must be copied into the new one.
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 2));
  recordUnrooted(runtime, pred, 2, key2, &sym2);
  EXPECT_EQ(2u, pred.stats().rows);

  // A full collection frees every non-lazy symbol nothing marks.
  runtime.collect("test");

  {
    SCOPED_TRACE("row 1");
    expectRecordedSymbol(runtime, pred, 1, key1, sym1);
  }
  {
    SCOPED_TRACE("row 2");
    expectRecordedSymbol(runtime, pred, 2, key2, sym2);
  }
}

TEST_F(JSONKeyPredictorTest, SymbolStaysLive) {
  JSONKeyPredictor<char> pred;
  struct : public Locals {
    PinnedValue<ArrayStorage> symbols;
  } roots;
  LocalsRAII rootsRAII(runtime, &roots);
  pred.enable(roots.symbols);
  ASSERT_EQ(ExecutionStatus::RETURNED, pred.ensureRow(runtime, 1));

  // A key no other test or runtime structure interns, so after the root below
  // goes away only the predictor references its symbol.
  const std::string key = "jsonKeyPredictorTestLiveKey";
  SymbolID sym;
  {
    struct : public Locals {
      PinnedValue<SymbolID> sym;
    } lv;
    LocalsRAII lraii(runtime, &lv);
    auto symRes =
        getSymbolHandleForTest(runtime, createASCIIRef(key.c_str()), lv.sym);
    ASSERT_NE(ExecutionStatus::EXCEPTION, symRes.getStatus());
    sym = *lv.sym;
    pred.record(runtime, 1, 0, key.data(), key.size(), sym);
  }

  // A full collection frees every non-lazy symbol nothing marks.
  runtime.collect("test");

  // Only the HERMES_SLOW_DEBUG check below fails cleanly if the symbol was
  // freed. Without it, the reads after it touch a free identifier table slot:
  // an assert in Debug builds, undefined behaviour in Release builds.
#ifdef HERMES_SLOW_DEBUG
  ASSERT_TRUE(runtime.isSymbolLive(sym));
#endif
  StringPrimitive *str = runtime.getStringPrimFromSymbolID(sym);
  ASSERT_TRUE(str->isASCII());
  auto ref = str->getStringRef<char>();
  EXPECT_EQ(key, std::string(ref.data(), ref.size()));

  SymbolID found;
  EXPECT_EQ(key.size() + 2, lookupIn(pred, 1, 0, "\"" + key + "\":1", &found));
  EXPECT_EQ(sym, found);
}

/// Parse \p text with runtimeJSONParseForTest and store the key prediction
/// counters in \p stats.
template <typename Ref>
void parseRefForStats(
    Runtime &runtime,
    Ref text,
    JSONKeyPredictionStats *stats) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  createNoThrowForTest(runtime, text, lv.str);
  auto res = runtimeJSONParseForTest(runtime, lv.str, stats);
  ASSERT_NE(ExecutionStatus::EXCEPTION, res.getStatus());
}

/// Parse the ASCII \p text (the ASCII lexer) and store the key prediction
/// counters in \p stats.
void parseForStats(
    Runtime &runtime,
    const std::string &text,
    JSONKeyPredictionStats *stats) {
  parseRefForStats(runtime, llvh::StringRef(text), stats);
}

/// Parse \p text, which holds a non-ASCII code unit (the UTF-16 lexer), and
/// store the key prediction counters in \p stats.
void parseForStats(
    Runtime &runtime,
    const std::u16string &text,
    JSONKeyPredictionStats *stats) {
  parseRefForStats(runtime, UTF16Ref(text.data(), text.size()), stats);
}

/// \return \p text padded with trailing spaces to at least
/// JSONKeyPredictor::kMinInputLength (256) code units, so prediction runs.
template <typename String>
String padded(String text) {
  constexpr size_t kMin = JSONKeyPredictor<char>::kMinInputLength;
  if (text.size() < kMin)
    text.append(kMin - text.size(), ' ');
  return text;
}

/// \return \p text padded with trailing spaces to exactly \p len code units.
template <typename String>
String paddedTo(String text, size_t len) {
  assert(text.size() <= len && "text longer than the padded length");
  text.append(len - text.size(), ' ');
  return text;
}

/// Check that \p stats holds \p hits, \p misses and \p rows.
void expectStats(
    const JSONKeyPredictionStats &stats,
    uint32_t hits,
    uint32_t misses,
    uint32_t rows) {
  EXPECT_EQ(hits, stats.hits);
  EXPECT_EQ(misses, stats.misses);
  EXPECT_EQ(rows, stats.rows);
}

/// \return \p rec repeated \p n times, separated by commas.
std::string repeat(const std::string &rec, unsigned n) {
  std::string res;
  for (unsigned i = 0; i < n; ++i)
    res += (i ? "," : "") + rec;
  return res;
}

/// \return four records of three keys, 81 code units.
std::string flatRecords() {
  return "[" + repeat("{\"a\":1,\"b\":2,\"c\":3}", 4) + "]";
}

// Inputs are padded to 256 code units where prediction is meant to run.
// Prediction becomes eligible when an object closes through the parser's
// hidden-class cache: when its keys equal, in order and count, those of the
// last non-empty, non-dictionary object completed at its depth. So each
// fixture starts with a warm-up, two records of one shape (the second closes
// through the cache), then a record that records the keys under test.
// Records in a top-level array have their keys at depth 2: the first key of
// an object at contexts.size() + 1, with contexts holding the root (1);
// later keys at contexts.size(), with the array's context pushed too (2).
// Keys at one depth share one row.

TEST_F(JSONKeyPredictorTest, FlatRecords) {
  // Records 1 and 2 run before prediction is eligible: no counts. Record 2
  // closes through the cache and enables it. Record 3 creates the depth-2
  // row and misses its 3 keys, recording them; record 4 hits all 3: 3 hits,
  // 3 misses, 1 row.
  JSONKeyPredictionStats stats;
  parseForStats(runtime, padded(flatRecords()), &stats);
  expectStats(stats, 3, 3, 1);
}

TEST_F(JSONKeyPredictorTest, ReorderedAndVarying) {
  // Slots (2, 0), (2, 1), (2, 2); "rec" records the key in the slot.
  // W1, W2 {a,b}: the warm-up, no counts; W2 enables.
  // R1 {a,b}: (2,0) empty: miss, rec a; (2,1) empty: miss, rec b. M2.
  // R2 {b,a}: (2,0) a vs b: miss, rec b; (2,1) b vs a: miss, rec a. M4.
  // R3 {a}: (2,0) b vs a: miss, rec a. M5.
  // R4 {a,b,c}: (2,0) a: hit (H1); (2,1) a vs b: miss, rec b (M6); (2,2)
  //   empty: miss, rec c (M7).
  // R5 {ab}: (2,0) a, input extends it: miss, rec ab. M8.
  // R6 {a}: (2,0) ab, input is a prefix of it: miss, rec a. M9.
  // R7 {a,b,c}: (2,0) a, (2,1) b, (2,2) c: three hits. H4.
  // One row (depth 2).
  JSONKeyPredictionStats stats;
  parseForStats(
      runtime,
      padded(
          std::string(
              "[{\"a\":1,\"b\":2},{\"a\":1,\"b\":2},"
              "{\"a\":1,\"b\":2},{\"b\":1,\"a\":2},"
              "{\"a\":1},{\"a\":1,\"b\":2,\"c\":3},{\"ab\":1},{\"a\":1},"
              "{\"a\":1,\"b\":2,\"c\":3}]")),
      &stats);
  expectStats(stats, 4, 9, 1);
}

TEST_F(JSONKeyPredictorTest, EscapedKeys) {
  // All keys at (2, 0); the warm-up {"x":0},{"x":0} enables prediction.
  {
    // Raw a: miss (row created), recorded. Escaped a: miss, not recorded.
    // Raw a: hit on the raw a still in the slot. 1 hit, 2 misses, 1 row.
    SCOPED_TRACE("raw, escaped, raw");
    JSONKeyPredictionStats stats;
    parseForStats(
        runtime,
        padded(
            std::string(
                "[{\"x\":0},{\"x\":0},{\"a\":1},{\"\\u0061\":2},{\"a\":3}]")),
        &stats);
    expectStats(stats, 1, 2, 1);
  }
  {
    // Escaped a: miss (row created), not recorded; the slot stays empty.
    // Raw a: miss, recorded. Raw a: hit. 1 hit, 2 misses, 1 row.
    SCOPED_TRACE("escaped, raw, raw");
    JSONKeyPredictionStats stats;
    parseForStats(
        runtime,
        padded(
            std::string(
                "[{\"x\":0},{\"x\":0},{\"\\u0061\":1},{\"a\":2},{\"a\":3}]")),
        &stats);
    expectStats(stats, 1, 2, 1);
  }
}

TEST_F(JSONKeyPredictorTest, SlotBounds) {
  // Records {"a":1,"b":2} x4 inside k arrays: the first key at
  // contexts.size() + 1 = k + 1 (the root and k - 1 arrays are in contexts),
  // the second at contexts.size() = k + 1 (the k-th array pushed too).
  // Records 1 and 2 are the warm-up, record 3 records, record 4 repeats.
  {
    // k = 15: depth 16. Record 3 misses both keys, record 4 hits both.
    SCOPED_TRACE("depth 16");
    JSONKeyPredictionStats stats;
    std::string text = std::string(15, '[') + repeat("{\"a\":1,\"b\":2}", 4) +
        std::string(15, ']');
    parseForStats(runtime, padded(text), &stats);
    expectStats(stats, 2, 2, 1);
  }
  {
    // k = 16: depth 17, outside the slots: no counts and no row.
    SCOPED_TRACE("depth 17");
    JSONKeyPredictionStats stats;
    std::string text = std::string(16, '[') + repeat("{\"a\":1,\"b\":2}", 4) +
        std::string(16, ']');
    parseForStats(runtime, padded(text), &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    // 33 keys k0..k32 at depth 2, positions 0..32, x4. Record 3 misses
    // positions 0..31 (32 misses) and position 32 counts neither; record 4
    // hits positions 0..31 (32 hits). One row.
    SCOPED_TRACE("33 keys");
    std::string rec = "{";
    for (unsigned i = 0; i < 33; ++i)
      rec +=
          (i ? ",\"k" : "\"k") + std::to_string(i) + "\":" + std::to_string(i);
    rec += "}";
    JSONKeyPredictionStats stats;
    std::string text = "[" + repeat(rec, 4) + "]";
    parseForStats(runtime, padded(text), &stats);
    expectStats(stats, 32, 32, 1);
  }
}

TEST_F(JSONKeyPredictorTest, SingleObject) {
  {
    // One object of each shape: no close goes through the cache. Padded, so
    // only eligibility stops prediction.
    JSONKeyPredictionStats stats;
    parseForStats(
        runtime, padded(std::string("{\"a\":1,\"b\":{\"c\":2}}")), &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    // No object at all.
    JSONKeyPredictionStats stats;
    parseForStats(runtime, padded(std::string("[1,[2]]")), &stats);
    expectStats(stats, 0, 0, 0);
  }
}

TEST_F(JSONKeyPredictorTest, NestedEnablesEarly) {
  // Records {"m":{"x":1},"a":1} x4: m at (2, 0), x at (3, 0) (the record's
  // context is pushed), a at (2, 1). The warm-up is the nested {"x":1}:
  // R1's closes through the slow path, R2's through the cache.
  // R1: no counts. R2: m before the enabling close; {"x":1} closes and
  //   enables; a: miss (depth-2 row created), rec. M1.
  // R3: m: miss, rec (M2); x: miss (depth-3 row created), rec (M3); a: hit
  //   (H1).
  // R4: m, x, a: hits (H4). Two rows.
  // Were prediction enabled only at R2's own close, R3 would miss and record
  // m, x and a, and R4 hit them: 3 hits, 3 misses, 2 rows.
  JSONKeyPredictionStats stats;
  parseForStats(
      runtime,
      padded("[" + repeat("{\"m\":{\"x\":1},\"a\":1}", 4) + "]"),
      &stats);
  expectStats(stats, 4, 3, 2);
}

TEST_F(JSONKeyPredictorTest, EmptyObjectDoesNotEnable) {
  // {} completes an object without the cache and does not replace the cached
  // class; {"a":1} closes through the slow path; {"a":2} closes through the
  // cache and enables prediction, but no key follows. No counts, no rows.
  JSONKeyPredictionStats stats;
  parseForStats(
      runtime, padded(std::string("[{},{\"a\":1},{\"a\":2}]")), &stats);
  expectStats(stats, 0, 0, 0);
}

TEST_F(JSONKeyPredictorTest, CachedClassPredicate) {
  {
    // {"a":1} caches class {a}; {} does not replace it; {"a":2} closes
    // through the cache and enables prediction; {"a":3} creates the row,
    // misses and records a; {"a":4} hits. 1 hit, 1 miss, 1 row.
    SCOPED_TRACE("empty object between");
    JSONKeyPredictionStats stats;
    parseForStats(
        runtime,
        padded(std::string("[{\"a\":1},{},{\"a\":2},{\"a\":3},{\"a\":4}]")),
        &stats);
    expectStats(stats, 1, 1, 1);
  }
  {
    // An object with a duplicate key has more keys (2) than properties (1):
    // it never matches the cached class. No counts, no rows.
    SCOPED_TRACE("duplicate keys");
    JSONKeyPredictionStats stats;
    parseForStats(
        runtime, padded("[" + repeat("{\"a\":1,\"a\":2}", 4) + "]"), &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    // Records of 70 keys exceed HiddenClass::kDictionaryThreshold (64): they
    // are in dictionary mode and never cached. No counts, no rows.
    SCOPED_TRACE("dictionary mode");
    std::string rec = "{";
    for (unsigned i = 0; i < 70; ++i)
      rec +=
          (i ? ",\"k" : "\"k") + std::to_string(i) + "\":" + std::to_string(i);
    rec += "}";
    JSONKeyPredictionStats stats;
    parseForStats(runtime, padded("[" + repeat(rec, 4) + "]"), &stats);
    expectStats(stats, 0, 0, 0);
  }
}

TEST_F(JSONKeyPredictorTest, NoRepeatNoRows) {
  {
    // Records whose keys differ from every earlier record's: no close goes
    // through the cache. No counts, no rows.
    SCOPED_TRACE("unique-key records");
    std::string text = "[";
    for (unsigned r = 0; r < 8; ++r) {
      std::string k = "\"k" + std::to_string(r) + "_";
      text += (r ? ",{" : "{") + k + "0\":1," + k + "1\":2}";
    }
    text += "]";
    JSONKeyPredictionStats stats;
    parseForStats(runtime, padded(text), &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    // A nested message: one object of each shape. No counts, no rows.
    SCOPED_TRACE("nested message");
    JSONKeyPredictionStats stats;
    parseForStats(
        runtime,
        padded(
            std::string("{\"type\":\"evt\",\"payload\":{\"id\":1},\"seq\":3}")),
        &stats);
    expectStats(stats, 0, 0, 0);
  }
}

TEST_F(JSONKeyPredictorTest, EscapedFirstKeyCreatesRow) {
  // After the warm-up {"seed":0},{"seed":0}, the first key has an escape: it
  // creates the depth-2 row, misses, and records nothing, so the raw a after
  // it at the same slot misses too. 0 hits, 2 misses, 1 row.
  JSONKeyPredictionStats stats;
  parseForStats(
      runtime,
      padded(
          std::string("[{\"seed\":0},{\"seed\":0},{\"\\u0061\":1},{\"a\":2}]")),
      &stats);
  expectStats(stats, 0, 2, 1);
}

TEST_F(JSONKeyPredictorTest, UTF16Records) {
  // A non-ASCII key makes the text UTF-16. Records 1 and 2 are the warm-up;
  // record 3 misses its 2 keys, record 4 hits them; one row.
  JSONKeyPredictionStats stats;
  parseForStats(
      runtime,
      padded(
          std::u16string(
              u"[{\"\u00e9\":1,\"b\":2},{\"\u00e9\":1,\"b\":2},"
              u"{\"\u00e9\":1,\"b\":2},{\"\u00e9\":1,\"b\":2}]")),
      &stats);
  expectStats(stats, 2, 2, 1);
}

TEST_F(JSONKeyPredictorTest, SmallInputs) {
  // Below 256 code units prediction never runs: no counts, no rows, even for
  // the flat records, which predict once padded (as FlatRecords).
  const std::string twoRecords = "[{\"a\":1,\"b\":2},{\"a\":3,\"b\":4}]";
  const std::string nested = "{\"a\":{\"b\":1},\"c\":2}";
  for (const std::string &text : {twoRecords, nested, flatRecords()}) {
    SCOPED_TRACE(text);
    ASSERT_LT(text.size(), 256u);
    JSONKeyPredictionStats stats;
    parseForStats(runtime, text, &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    SCOPED_TRACE("flat records, padded");
    JSONKeyPredictionStats stats;
    parseForStats(runtime, padded(flatRecords()), &stats);
    expectStats(stats, 3, 3, 1);
  }
}

TEST_F(JSONKeyPredictorTest, ThresholdBoundary) {
  // Records {"a":...} x4: once predicting, records 1 and 2 are the warm-up,
  // record 3 misses (row created) and record 4 hits: 1 hit, 1 miss, 1 row.
  // The length counts code units, not bytes.
  const std::string ascii = "[{\"a\":1},{\"a\":2},{\"a\":3},{\"a\":4}]";
  // A raw non-ASCII character in a string value makes the input UTF-16.
  const std::u16string utf16 =
      u"[{\"a\":\"\u00e9\"},{\"a\":2},{\"a\":3},{\"a\":4}]";
  {
    SCOPED_TRACE("ASCII 255");
    JSONKeyPredictionStats stats;
    parseForStats(runtime, paddedTo(ascii, 255), &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    SCOPED_TRACE("ASCII 256");
    JSONKeyPredictionStats stats;
    parseForStats(runtime, paddedTo(ascii, 256), &stats);
    expectStats(stats, 1, 1, 1);
  }
  {
    SCOPED_TRACE("UTF-16 255");
    JSONKeyPredictionStats stats;
    parseForStats(runtime, paddedTo(utf16, 255), &stats);
    expectStats(stats, 0, 0, 0);
  }
  {
    SCOPED_TRACE("UTF-16 256");
    JSONKeyPredictionStats stats;
    parseForStats(runtime, paddedTo(utf16, 256), &stats);
    expectStats(stats, 1, 1, 1);
  }
}

} // namespace
