/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of what InstSimplify does with raw integers, the values of type
/// bits32.

#include "RawIntegersModule.h"

#include "hermes/IR/IREval.h"
#include "hermes/Support/Conversions.h"

#include "gtest/gtest.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/raw_ostream.h"

#include <cmath>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

using namespace hermes;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kTwo31 = 2147483648.0;
constexpr double kTwo32 = 4294967296.0;

/// Integers for operands, as bits.
const uint32_t kIntegers[] = {
    0,
    1,
    2,
    5,
    31,
    32,
    33,
    0x7fffffff,
    0x80000000,
    0x80000001,
    0xfffffffe,
    0xffffffff,
    0x12345678,
};

/// \return the name of \p kind without "Inst" at the end.
std::string kindName(ValueKind kind) {
  llvh::StringRef name;
  switch (kind) {
#define DEF_VALUE(CLASS, PARENT) \
  case ValueKind::CLASS##Kind:   \
    name = #CLASS;               \
    break;
#define DEF_TAG(NAME, PARENT) \
  case ValueKind::NAME##Kind: \
    name = #NAME;             \
    break;
#include "hermes/IR/ValueKinds.def"
    default:
      break;
  }
  name.consume_back("Inst");
  return name.str();
}

/// Run InstSimplify once on \p F.
/// \return whether it says that it changed something.
bool runInstSimplify(Function *F) {
  std::unique_ptr<Pass> pass{createInstSimplify()};
  return llvh::cast<FunctionPass>(pass.get())->runOnFunction(F);
}

/// A module for one test case, with a value that is simplified. The members are
/// values that InstSimplify cannot change.
class Folds : public RawIntegersModule {
  /// The names of the values that are members.
  llvh::DenseMap<const Value *, const char *> names_{};

  /// Give \p value the name \p name.
  template <typename T>
  T *named(T *value, const char *name) {
    names_[value] = name;
    return value;
  }

  /// \return a value of type \p t, loaded from a variable.
  Instruction *load(Type t) {
    return builder.createLoadFrameInst(
        scope,
        builder.createVariable(scope->getVariableScope(), "v", t, false));
  }

 public:
  /// The scope of the variables of the function.
  CreateScopeInst *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr),
      builder.getEmptySentinel());

  /// Raw integers.
  Instruction *a = named(load(bits32), "a");
  Instruction *b = named(load(bits32), "b");
  /// A raw integer or a string.
  Instruction *orString = named(load(either(bits32, string)), "orString");
  /// A raw integer or undefined.
  Instruction *orUndef =
      named(load(either(bits32, Type::createUndefined())), "orUndef");
  /// A number.
  Instruction *n = named(load(number), "n");
  /// Numbers with integer types.
  Instruction *i = named(load(int32), "i");
  Instruction *u = named(load(uint32), "u");
  /// A string.
  Instruction *s = named(load(string), "s");
  /// null.
  Instruction *nullValue = named(load(null), "null");
  /// A boolean.
  Instruction *cond = named(load(Type::createBoolean()), "cond");

  /// Add a conversion of \p value without simplifying it, which IRBuilder does.
  /// \param kind the kind of the conversion.
  /// \param type the type of the result, or no type for the one that follows
  ///   from that of \p value.
  Instruction *
  convert(ValueKind kind, Value *value, Type type = Type::createNoType()) {
    Value *res;
    Type resType = type;
    if (kind == ValueKind::NumberToBitsInstKind) {
      res = builder.createNumberToBits(n);
      if (type.isNoType())
        resType = tc.numberToBits32(value->getType());
    } else if (kind == ValueKind::SBitsToNumberInstKind) {
      res = builder.createSBitsToNumber(a);
      if (type.isNoType())
        resType = tc.bits32ToNumber(value->getType(), int32);
    } else {
      res = builder.createUBitsToNumber(a);
      if (type.isNoType())
        resType = tc.bits32ToNumber(value->getType(), uint32);
    }
    auto *inst = llvh::cast<Instruction>(res);
    inst->setOperand(value, 0);
    inst->setType(resType);
    return inst;
  }
  /// Add a conversion as convert() does.
  Instruction *toBits(Value *value) {
    return convert(ValueKind::NumberToBitsInstKind, value);
  }
  Instruction *fromSigned(Value *value) {
    return convert(ValueKind::SBitsToNumberInstKind, value);
  }
  Instruction *fromUnsigned(Value *value) {
    return convert(ValueKind::UBitsToNumberInstKind, value);
  }

  /// \return the literal \p value.
  LiteralBits32 *raw(uint32_t value) {
    return builder.getLiteralBits32(value);
  }
  LiteralNumber *num(double value) {
    return builder.getLiteralNumber(value);
  }

  /// End the current block with a branch on \c cond to two new blocks, which
  /// both go to a third one. Add instructions there.
  /// \return the first two blocks.
  std::pair<BasicBlock *, BasicBlock *> diamond() {
    BasicBlock *left = builder.createBasicBlock(F);
    BasicBlock *right = builder.createBasicBlock(F);
    BasicBlock *join = builder.createBasicBlock(F);
    builder.createCondBranchInst(cond, left, right);
    builder.setInsertionBlock(left);
    builder.createBranchInst(join);
    builder.setInsertionBlock(right);
    builder.createBranchInst(join);
    builder.setInsertionBlock(join);
    return {left, right};
  }

  /// \return a phi of \p left and \p right in a new block.
  PhiInst *phi(Value *left, Value *right) {
    auto [leftBlock, rightBlock] = diamond();
    return builder.createPhiInst({left, right}, {leftBlock, rightBlock});
  }

  /// Keep \p value from being removed. The user accepts every value of the type
  /// that \p value has now.
  StoreFrameInst *useAny(Value *value) {
    return builder.createStoreFrameInst(
        scope,
        value,
        builder.createVariable(
            scope->getVariableScope(), "used", value->getType(), false));
  }

  /// \return \p value as an expression of literals and members, for example
  ///   `BAdd(a, 5)`. A literal of type bits32 ends with `b`. An instruction
  ///   that depends on itself is printed as `...` there.
  std::string expr(const Value *value) {
    auto it = names_.find(value);
    if (it != names_.end())
      return it->second;
    std::string text;
    llvh::raw_string_ostream os(text);
    if (auto *literal = llvh::dyn_cast<LiteralBits32>(value)) {
      os << static_cast<int32_t>(literal->getData()) << "b";
    } else if (auto *number = llvh::dyn_cast<LiteralNumber>(value)) {
      os << llvh::format("%.12g", number->getValue());
    } else if (auto *boolean = llvh::dyn_cast<LiteralBool>(value)) {
      os << (boolean->getValue() ? "true" : "false");
    } else if (auto *string = llvh::dyn_cast<LiteralString>(value)) {
      os << '"' << string->getValue().str() << '"';
    } else if (auto *type = llvh::dyn_cast<LiteralIRType>(value)) {
      os << tc.fmt(type->getData());
    } else if (auto *types = llvh::dyn_cast<LiteralTypeOfIsTypes>(value)) {
      os << "types:" << types->getData().getRaw();
    } else if (auto *inst = llvh::dyn_cast<Instruction>(value)) {
      os << kindName(inst->getKind()) << "(";
      names_[inst] = "...";
      bool first = true;
      for (unsigned i = 0, e = inst->getNumOperands(); i < e; ++i) {
        // The blocks of a phi.
        if (llvh::isa<BasicBlock>(inst->getOperand(i)))
          continue;
        os << (first ? "" : ", ") << expr(inst->getOperand(i));
        first = false;
      }
      names_.erase(inst);
      os << ")";
    } else {
      os << kindName(value->getKind());
    }
    return os.str();
  }
};

/// Builds a value of a test case.
using Build = llvh::function_ref<Value *(Folds &)>;

/// Simplify the value that \p build returns and check the result.
/// \param expected the simplified value, as Folds::expr() prints it.
/// \param type the type of the simplified value, as it is printed, or empty to
///   not check it.
/// \param line the line of the test case.
void checkFold(const char *expected, const char *type, int line, Build build) {
  SCOPED_TRACE("line " + std::to_string(line));
  Folds f;
  Value *value = build(f);
  StoreFrameInst *user = f.useAny(value);
  std::string before = f.expr(value);
  f.finish();

  bool changed = runInstSimplify(f.F);
  EXPECT_TRUE(verifyModule(f.M, &llvh::errs()));
  std::string after = f.expr(user->getValue());
  EXPECT_EQ(after, expected) << "from " << before;
  EXPECT_EQ(changed, after != before) << "from " << before;
  if (*type)
    EXPECT_EQ(f.str(user->getValue()->getType()), type);

  // Nothing is left to do.
  EXPECT_FALSE(runInstSimplify(f.F)) << before << " and again " << after;
  EXPECT_EQ(f.expr(user->getValue()), after);
}

/// Check that \p EXPR, in which `f` is a Folds, is simplified to \p EXPECTED.
#define EXPECT_FOLD(EXPECTED, EXPR) \
  checkFold(EXPECTED, "", __LINE__, [&](Folds &f) -> Value * { return EXPR; })
/// The same, and check that the result has the type \p TYPE.
#define EXPECT_TYPED_FOLD(EXPECTED, TYPE, EXPR) \
  checkFold(EXPECTED, TYPE, __LINE__, [&](Folds &f) -> Value * { return EXPR; })
/// Check that \p EXPR stays as it is, which is \p EXPECTED.
#define EXPECT_NO_FOLD(EXPECTED, EXPR) EXPECT_FOLD(EXPECTED, EXPR)

/// All kinds of operations and comparisons.
std::vector<ValueKind> binaryKinds() {
  std::vector<ValueKind> kinds;
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BitsBinaryInst); ++i)
    kinds.push_back(HERMES_IR_OFFSET_TO_KIND(BitsBinaryInst, i));
  return kinds;
}
std::vector<ValueKind> compareKinds() {
  std::vector<ValueKind> kinds;
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BitsCompareInst); ++i)
    kinds.push_back(HERMES_IR_OFFSET_TO_KIND(BitsCompareInst, i));
  return kinds;
}

/// \return \p bits read as a signed integer.
int64_t asSigned(uint32_t bits) {
  return bits < kTwo31 ? int64_t(bits) : int64_t(bits) - (int64_t(1) << 32);
}

/// \return the result of the operation \p kind, computed with integers of 64
///   bits.
uint32_t expectedBinary(ValueKind kind, uint32_t left, uint32_t right) {
  const uint64_t l = left;
  const uint64_t r = right;
  uint64_t power = 1;
  for (unsigned i = 0; i < right % 32; ++i)
    power *= 2;
  switch (kind) {
    case ValueKind::BAddInstKind:
      return l + r;
    case ValueKind::BSubInstKind:
      return l - r;
    case ValueKind::BMulInstKind:
      return l * r;
    case ValueKind::BAndInstKind:
      return l & r;
    case ValueKind::BOrInstKind:
      return l | r;
    case ValueKind::BXorInstKind:
      return l ^ r;
    case ValueKind::BShlInstKind:
      return l * power;
    case ValueKind::SShrInstKind:
      return static_cast<int64_t>(
          std::floor(double(asSigned(left)) / double(power)));
    case ValueKind::UShrInstKind:
      return l / power;
    case ValueKind::UModInstKind:
      return l % r;
    default:
      ADD_FAILURE();
      return 0;
  }
}

/// \return the result of the comparison \p kind, computed with integers of 64
///   bits.
bool expectedCompare(ValueKind kind, uint32_t left, uint32_t right) {
  switch (kind) {
    case ValueKind::BEqInstKind:
      return left == right;
    case ValueKind::BNeqInstKind:
      return left != right;
    case ValueKind::SLessInstKind:
      return asSigned(left) < asSigned(right);
    case ValueKind::SLessEqInstKind:
      return asSigned(left) <= asSigned(right);
    case ValueKind::ULessInstKind:
      return int64_t(left) < int64_t(right);
    case ValueKind::ULessEqInstKind:
      return int64_t(left) <= int64_t(right);
    default:
      ADD_FAILURE();
      return false;
  }
}

/// Operations and comparisons of literals are computed.
TEST(InstSimplifyBits32Test, Literals) {
  for (uint32_t left : kIntegers) {
    for (uint32_t right : kIntegers) {
      for (ValueKind kind : binaryKinds()) {
        if (kind == ValueKind::UModInstKind && right == 0)
          continue;
        const uint32_t expected = expectedBinary(kind, left, right);
        EXPECT_EQ(evalBitsBinary(kind, left, right), expected)
            << kindName(kind) << " " << left << " " << right;
        std::string text = std::to_string(static_cast<int32_t>(expected)) + "b";
        EXPECT_FOLD(
            text.c_str(),
            f.builder.createBitsBinaryInst(kind, f.raw(left), f.raw(right)));
      }
      for (ValueKind kind : compareKinds()) {
        const bool expected = expectedCompare(kind, left, right);
        EXPECT_EQ(evalBitsCompare(kind, left, right), expected)
            << kindName(kind) << " " << left << " " << right;
        EXPECT_FOLD(
            expected ? "true" : "false",
            f.builder.createBitsCompareInst(kind, f.raw(left), f.raw(right)));
      }
    }
  }
}

/// A raw integer has the same relation to itself as every other one.
TEST(InstSimplifyBits32Test, CompareWithItself) {
  for (ValueKind kind : compareKinds()) {
    EXPECT_FOLD(
        expectedCompare(kind, 1, 1) ? "true" : "false",
        f.builder.createBitsCompareInst(kind, f.a, f.a));
    EXPECT_NO_FOLD(
        (kindName(kind) + "(a, b)").c_str(),
        f.builder.createBitsCompareInst(kind, f.a, f.b));
  }
}

/// Whether a result is negative, if its highest bit is masked or shifted out.
TEST(InstSimplifyBits32Test, CompareWithZero) {
  /// \return `op(a, literal) < 0` for signed integers.
  auto isNegative = [](Folds &f, ValueKind op, int32_t literal) {
    return f.builder.createBitsCompareInst(
        ValueKind::SLessInstKind,
        f.builder.createBitsBinaryInst(op, f.a, f.raw(literal)),
        f.raw(0));
  };
  for (int32_t mask : {0x7fffffff, 255, 1})
    EXPECT_FOLD("false", isNegative(f, ValueKind::BAndInstKind, mask));
  EXPECT_FOLD(
      "false",
      f.builder.createBitsCompareInst(
          ValueKind::SLessInstKind,
          f.builder.createBitsBinaryInst(
              ValueKind::BAndInstKind, f.raw(255), f.a),
          f.raw(0)));
  EXPECT_NO_FOLD(
      "SLess(BAnd(a, -256b), 0b)",
      isNegative(f, ValueKind::BAndInstKind, -256));
  for (int32_t count : {1, 31, 33})
    EXPECT_FOLD("false", isNegative(f, ValueKind::UShrInstKind, count));
  // The highest bit of these can be that of `a`.
  EXPECT_NO_FOLD(
      "SLess(SShr(a, 1b), 0b)", isNegative(f, ValueKind::SShrInstKind, 1));
  EXPECT_NO_FOLD(
      "SLess(BOr(a, 1b), 0b)", isNegative(f, ValueKind::BOrInstKind, 1));
  // Other comparisons with 0, and one with another literal.
  EXPECT_NO_FOLD(
      "SLessEq(BAnd(a, 255b), 0b)",
      f.builder.createBitsCompareInst(
          ValueKind::SLessEqInstKind,
          f.builder.createBitsBinaryInst(
              ValueKind::BAndInstKind, f.a, f.raw(255)),
          f.raw(0)));
  EXPECT_NO_FOLD(
      "SLess(BAnd(a, 255b), 1b)",
      f.builder.createBitsCompareInst(
          ValueKind::SLessInstKind,
          f.builder.createBitsBinaryInst(
              ValueKind::BAndInstKind, f.a, f.raw(255)),
          f.raw(1)));
}

/// Conversions that undo each other, and those of literals.
TEST(InstSimplifyBits32Test, Conversions) {
  EXPECT_FOLD("a", f.toBits(f.fromSigned(f.a)));
  EXPECT_FOLD("a", f.toBits(f.fromUnsigned(f.a)));
  EXPECT_FOLD("orString", f.toBits(f.fromSigned(f.orString)));
  EXPECT_FOLD("orString", f.toBits(f.fromUnsigned(f.orString)));
  EXPECT_FOLD("-1b", f.toBits(f.num(-1)));
  EXPECT_FOLD("-1b", f.toBits(f.num(kTwo32 - 1)));
  EXPECT_NO_FOLD("NumberToBits(n)", f.toBits(f.n));

  EXPECT_FOLD("i", f.fromSigned(f.toBits(f.i)));
  EXPECT_FOLD("u", f.fromUnsigned(f.toBits(f.u)));
  EXPECT_FOLD("-1", f.fromSigned(f.raw(-1)));
  EXPECT_FOLD("4294967295", f.fromUnsigned(f.raw(-1)));
  // The other sign, and a number that need not be an integer.
  EXPECT_NO_FOLD(
      "UBitsToNumber(NumberToBits(i))", f.fromUnsigned(f.toBits(f.i)));
  EXPECT_NO_FOLD("SBitsToNumber(NumberToBits(u))", f.fromSigned(f.toBits(f.u)));
  EXPECT_NO_FOLD("SBitsToNumber(NumberToBits(n))", f.fromSigned(f.toBits(f.n)));
}

/// A conversion of a value without a number or raw integer is that value. In
/// code that is never reached, its type can be another one, on which its users
/// rely.
TEST(InstSimplifyBits32Test, NothingToConvert) {
  EXPECT_FOLD("s", f.toBits(f.s));
  EXPECT_FOLD("s", f.fromSigned(f.s));
  EXPECT_FOLD("s", f.fromUnsigned(f.s));
  EXPECT_FOLD(
      "s",
      f.convert(
          ValueKind::NumberToBitsInstKind, f.s, f.either(f.bits32, f.string)));

  const ValueKind fromSigned = ValueKind::SBitsToNumberInstKind;
  const ValueKind fromUnsigned = ValueKind::UBitsToNumberInstKind;
  EXPECT_FOLD(
      "FAdd(UnionNarrowTrusted(s), 1)",
      f.builder.createFBinaryMathInst(
          ValueKind::FAddInstKind,
          f.convert(fromSigned, f.s, f.int32),
          f.num(1)));
  EXPECT_FOLD(
      "FAdd(UnionNarrowTrusted(null), 1)",
      f.builder.createFBinaryMathInst(
          ValueKind::FAddInstKind,
          f.convert(fromUnsigned, f.nullValue, f.uint32),
          f.num(1)));
}

/// Operations with a literal that do nothing.
TEST(InstSimplifyBits32Test, NeutralLiterals) {
  auto op = [](Folds &f, ValueKind kind, Value *left, Value *right) {
    return f.builder.createBitsBinaryInst(kind, left, right);
  };
  /// An operation, a literal with which it does nothing, and one with which it
  /// does something.
  struct Case {
    ValueKind kind;
    uint32_t neutral;
    uint32_t other;
  };
  const Case commutative[] = {
      {ValueKind::BAddInstKind, 0, 1},
      {ValueKind::BMulInstKind, 1, 2},
      {ValueKind::BAndInstKind, 0xffffffff, 0xfffffffe},
      {ValueKind::BOrInstKind, 0, 1},
      {ValueKind::BXorInstKind, 0, 0xffffffff},
  };
  for (const Case &c : commutative) {
    std::string name = kindName(c.kind);
    std::string literal = std::to_string(static_cast<int32_t>(c.other)) + "b";
    EXPECT_FOLD("a", op(f, c.kind, f.a, f.raw(c.neutral)));
    EXPECT_FOLD("a", op(f, c.kind, f.raw(c.neutral), f.a));
    EXPECT_NO_FOLD(
        (name + "(a, " + literal + ")").c_str(),
        op(f, c.kind, f.a, f.raw(c.other)));
    EXPECT_NO_FOLD(
        (name + "(" + literal + ", a)").c_str(),
        op(f, c.kind, f.raw(c.other), f.a));
  }
  const Case others[] = {
      {ValueKind::BSubInstKind, 0, 1},
      {ValueKind::BShlInstKind, 0, 1},
      {ValueKind::BShlInstKind, 32, 31},
      {ValueKind::SShrInstKind, 0, 1},
      {ValueKind::SShrInstKind, 64, 33},
      {ValueKind::SShrInstKind, 32, 16},
      {ValueKind::UShrInstKind, 0, 1},
      {ValueKind::UShrInstKind, 0xffffffe0, 0xffffffff},
  };
  for (const Case &c : others) {
    std::string name = kindName(c.kind);
    std::string literal = std::to_string(static_cast<int32_t>(c.other)) + "b";
    std::string neutral = std::to_string(static_cast<int32_t>(c.neutral)) + "b";
    EXPECT_FOLD("a", op(f, c.kind, f.a, f.raw(c.neutral)));
    EXPECT_NO_FOLD(
        (name + "(a, " + literal + ")").c_str(),
        op(f, c.kind, f.a, f.raw(c.other)));
    // As the first operand, the literal is not neutral.
    EXPECT_NO_FOLD(
        (name + "(" + neutral + ", a)").c_str(),
        op(f, c.kind, f.raw(c.neutral), f.a));
  }
  EXPECT_NO_FOLD("UMod(a, 1b)", op(f, ValueKind::UModInstKind, f.a, f.raw(1)));
}

/// Two operations of the same kind with literals become one.
TEST(InstSimplifyBits32Test, Reassociate) {
  auto op = [](Folds &f, ValueKind kind, Value *left, Value *right) {
    return f.builder.createBitsBinaryInst(kind, left, right);
  };
  for (ValueKind kind : binaryKinds()) {
    std::string name = kindName(kind);
    const uint32_t c1 = 0x90000035;
    const uint32_t c2 = 0x80000053;
    std::string c1Str = std::to_string(static_cast<int32_t>(c1)) + "b";
    std::string c2Str = std::to_string(static_cast<int32_t>(c2)) + "b";
    if (kind == ValueKind::BAddInstKind || kind == ValueKind::BMulInstKind ||
        kind == ValueKind::BAndInstKind || kind == ValueKind::BOrInstKind ||
        kind == ValueKind::BXorInstKind) {
      std::string expected = name + "(a, " +
          std::to_string(static_cast<int32_t>(expectedBinary(kind, c1, c2))) +
          "b)";
      EXPECT_FOLD(
          expected.c_str(),
          op(f, kind, op(f, kind, f.a, f.raw(c1)), f.raw(c2)));
      EXPECT_FOLD(
          expected.c_str(),
          op(f, kind, op(f, kind, f.raw(c1), f.a), f.raw(c2)));
      EXPECT_FOLD(
          expected.c_str(),
          op(f, kind, f.raw(c2), op(f, kind, f.a, f.raw(c1))));
    } else {
      EXPECT_NO_FOLD(
          (name + "(" + name + "(a, " + c1Str + "), " + c2Str + ")").c_str(),
          op(f, kind, op(f, kind, f.a, f.raw(c1)), f.raw(c2)));
    }
  }
  const ValueKind add = ValueKind::BAddInstKind;
  const ValueKind mul = ValueKind::BMulInstKind;
  // Three literals, and a sum which does nothing.
  EXPECT_FOLD(
      "BAdd(a, 6b)",
      op(f, add, op(f, add, op(f, add, f.a, f.raw(1)), f.raw(2)), f.raw(3)));
  EXPECT_FOLD("a", op(f, add, op(f, add, f.a, f.raw(5)), f.raw(-5)));
  // Different operations, and only one literal.
  EXPECT_NO_FOLD(
      "BMul(BAdd(a, 5b), 6b)", op(f, mul, op(f, add, f.a, f.raw(5)), f.raw(6)));
  EXPECT_NO_FOLD(
      "BAdd(BAdd(a, b), 5b)", op(f, add, op(f, add, f.a, f.b), f.raw(5)));
  EXPECT_NO_FOLD(
      "BAdd(BAdd(a, 5b), b)", op(f, add, op(f, add, f.a, f.raw(5)), f.b));
}

/// A bit operation on numbers is one on bits, if all its operands came from
/// bits or are literals. Its result is converted to a number where that is
/// needed.
TEST(InstSimplifyBits32Test, BitOperationsOnNumbers) {
  struct Case {
    ValueKind onNumbers;
    const char *onBits;
  };
  const Case cases[] = {
      {ValueKind::BinaryOrInstKind, "BOr"},
      {ValueKind::BinaryAndInstKind, "BAnd"},
      {ValueKind::BinaryXorInstKind, "BXor"},
      {ValueKind::BinaryLeftShiftInstKind, "BShl"},
      {ValueKind::BinaryRightShiftInstKind, "SShr"},
      {ValueKind::BinaryUnsignedRightShiftInstKind, "UShr"},
      {ValueKind::ImulInstKind, "BMul"},
  };
  for (const Case &c : cases) {
    std::string name = c.onBits;
    std::string oldName = kindName(c.onNumbers);
    const bool isUnsigned =
        c.onNumbers == ValueKind::BinaryUnsignedRightShiftInstKind;
    std::string conversion = isUnsigned ? "UBitsToNumber" : "SBitsToNumber";
    auto op = [&c](Folds &f, Value *left, Value *right) -> Instruction * {
      if (c.onNumbers == ValueKind::ImulInstKind)
        return f.builder.createImulInst(left, right);
      return f.builder.createBinaryOperatorInst(left, right, c.onNumbers);
    };
    EXPECT_TYPED_FOLD(
        (conversion + "(" + name + "(a, b))").c_str(),
        isUnsigned ? "uint32" : "int32",
        op(f, f.fromSigned(f.a), f.fromUnsigned(f.b)));
    EXPECT_FOLD(
        (name + "(a, b)").c_str(),
        f.toBits(op(f, f.fromSigned(f.a), f.fromUnsigned(f.b))));
    // Literals are converted by ToInt32, also those that are no integers.
    EXPECT_FOLD(
        (conversion + "(" + name + "(a, 5b))").c_str(),
        op(f, f.fromUnsigned(f.a), f.num(kTwo32 + 5.5)));
    EXPECT_FOLD(
        (conversion + "(" + name + "(-3b, a))").c_str(),
        op(f, f.num(-3), f.fromSigned(f.a)));
    // One other number, a string or a union is enough to keep it.
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), n)").c_str(),
        op(f, f.fromSigned(f.a), f.n));
    EXPECT_NO_FOLD(
        (oldName + "(n, SBitsToNumber(a))").c_str(),
        op(f, f.n, f.fromSigned(f.a)));
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), \"5\")").c_str(),
        op(f, f.fromSigned(f.a), f.builder.getLiteralString("5")));
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), SBitsToNumber(orString))").c_str(),
        op(f, f.fromSigned(f.a), f.fromSigned(f.orString)));
    // Nothing came from bits.
    EXPECT_NO_FOLD((oldName + "(n, 5)").c_str(), op(f, f.n, f.num(5)));
  }

  // A literal does not have to be a number either.
  EXPECT_FOLD(
      "SBitsToNumber(BAnd(a, 1b))",
      f.builder.createBinaryOperatorInst(
          f.fromSigned(f.a),
          f.builder.getLiteralBool(true),
          ValueKind::BinaryAndInstKind));
  // The result can have a type that says more.
  EXPECT_TYPED_FOLD("UBitsToNumber(UShr(a, 1b))", "uint31", ([&f]() {
                      auto *inst = f.builder.createBinaryOperatorInst(
                          f.fromSigned(f.a),
                          f.num(1),
                          ValueKind::BinaryUnsignedRightShiftInstKind);
                      inst->setType(Type::createUInt31());
                      return inst;
                    })());
  // In code that is never reached, it can be an unrelated one.
  EXPECT_TYPED_FOLD(
      "UnionNarrowTrusted(BOr(a, 1b))", "bigint", ([&f]() {
        auto *inst = f.builder.createBinaryOperatorInst(
            f.fromSigned(f.a), f.num(1), ValueKind::BinaryOrInstKind);
        inst->setType(Type::createBigInt());
        return inst;
      })());

  auto tilde = [](Folds &f, Value *value) {
    return f.builder.createUnaryOperatorInst(
        value, ValueKind::UnaryTildeInstKind);
  };
  EXPECT_TYPED_FOLD(
      "SBitsToNumber(BXor(a, -1b))", "int32", tilde(f, f.fromUnsigned(f.a)));
  EXPECT_NO_FOLD("UnaryTilde(n)", tilde(f, f.n));
  EXPECT_NO_FOLD(
      "UnaryTilde(SBitsToNumber(orString))",
      tilde(f, f.fromSigned(f.orString)));

  // x | 0 and x >>> 0 only change how the bits are read.
  EXPECT_TYPED_FOLD(
      "SBitsToNumber(a)",
      "int32",
      f.builder.createAsInt32Inst(f.fromUnsigned(f.a)));
  EXPECT_TYPED_FOLD(
      "UBitsToNumber(a)",
      "uint32",
      f.builder.createAsUint32Inst(f.fromSigned(f.a)));
  EXPECT_NO_FOLD("AsInt32(n)", f.builder.createAsInt32Inst(f.n));
  EXPECT_NO_FOLD("AsUint32(n)", f.builder.createAsUint32Inst(f.n));

  // Other operations are not exact, or need the whole number.
  EXPECT_NO_FOLD(
      "NumberToBits(FAdd(SBitsToNumber(a), SBitsToNumber(b)))",
      f.toBits(f.builder.createFBinaryMathInst(
          ValueKind::FAddInstKind, f.fromSigned(f.a), f.fromSigned(f.b))));
}

/// A comparison of numbers that came from bits compares the bits, if both have
/// the same sign or are literals in the range.
TEST(InstSimplifyBits32Test, Compare) {
  struct Case {
    ValueKind onNumbers;
    const char *signedName;
    const char *unsignedName;
    bool swap;
  };
  const Case cases[] = {
      {ValueKind::FEqualInstKind, "BEq", "BEq", false},
      {ValueKind::FNotEqualInstKind, "BNeq", "BNeq", false},
      {ValueKind::FLessThanInstKind, "SLess", "ULess", false},
      {ValueKind::FLessThanOrEqualInstKind, "SLessEq", "ULessEq", false},
      {ValueKind::FGreaterThanInstKind, "SLess", "ULess", true},
      {ValueKind::FGreaterThanOrEqualInstKind, "SLessEq", "ULessEq", true},
  };
  for (const Case &c : cases) {
    std::string oldName = kindName(c.onNumbers);
    std::string sName = c.signedName;
    std::string uName = c.unsignedName;
    auto args = [&c](const char *left, const char *right) {
      return std::string("(") + (c.swap ? right : left) + ", " +
          (c.swap ? left : right) + ")";
    };
    auto cmp = [&c](Folds &f, Value *left, Value *right) {
      return f.builder.createFCompareInst(c.onNumbers, left, right);
    };
    EXPECT_FOLD(
        (sName + args("a", "b")).c_str(),
        cmp(f, f.fromSigned(f.a), f.fromSigned(f.b)));
    EXPECT_FOLD(
        (uName + args("a", "b")).c_str(),
        cmp(f, f.fromUnsigned(f.a), f.fromUnsigned(f.b)));
    // The ends of the ranges.
    EXPECT_FOLD(
        (sName + args("a", "-2147483648b")).c_str(),
        cmp(f, f.fromSigned(f.a), f.num(-kTwo31)));
    EXPECT_FOLD(
        (sName + args("2147483647b", "a")).c_str(),
        cmp(f, f.num(kTwo31 - 1), f.fromSigned(f.a)));
    EXPECT_FOLD(
        (uName + args("a", "0b")).c_str(),
        cmp(f, f.fromUnsigned(f.a), f.num(0)));
    EXPECT_FOLD(
        (uName + args("-1b", "a")).c_str(),
        cmp(f, f.num(kTwo32 - 1), f.fromUnsigned(f.a)));
    // Different signs: -1 and 4294967295 have the same bits.
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), UBitsToNumber(b))").c_str(),
        cmp(f, f.fromSigned(f.a), f.fromUnsigned(f.b)));
    // Literals that are not in the range.
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), 2147483648)").c_str(),
        cmp(f, f.fromSigned(f.a), f.num(kTwo31)));
    EXPECT_NO_FOLD(
        (oldName + "(UBitsToNumber(a), -1)").c_str(),
        cmp(f, f.fromUnsigned(f.a), f.num(-1)));
    EXPECT_NO_FOLD(
        (oldName + "(UBitsToNumber(a), 0.5)").c_str(),
        cmp(f, f.fromUnsigned(f.a), f.num(0.5)));
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), -0)").c_str(),
        cmp(f, f.fromSigned(f.a), f.num(-0.0)));
    // Another number.
    EXPECT_NO_FOLD(
        (oldName + "(SBitsToNumber(a), i)").c_str(),
        cmp(f, f.fromSigned(f.a), f.i));
    EXPECT_NO_FOLD(
        (oldName + "(u, UBitsToNumber(a))").c_str(),
        cmp(f, f.u, f.fromUnsigned(f.a)));
  }
}

/// A comparison of numbers in its generic form is simplified to one of bits
/// too.
TEST(InstSimplifyBits32Test, GenericCompare) {
  EXPECT_FOLD(
      "BNeq(a, 5b)",
      f.builder.createBinaryOperatorInst(
          f.fromSigned(f.a),
          f.num(5),
          ValueKind::BinaryStrictlyNotEqualInstKind));
  EXPECT_FOLD(
      "ULess(b, a)",
      f.builder.createBinaryOperatorInst(
          f.fromUnsigned(f.a),
          f.fromUnsigned(f.b),
          ValueKind::BinaryGreaterThanInstKind));
}

/// A phi of numbers that came from bits is one of bits.
TEST(InstSimplifyBits32Test, Phis) {
  EXPECT_TYPED_FOLD(
      "SBitsToNumber(Phi(a, b))",
      "int32",
      f.phi(f.fromSigned(f.a), f.fromSigned(f.b)));
  EXPECT_TYPED_FOLD(
      "UBitsToNumber(Phi(a, b))",
      "uint32",
      f.phi(f.fromUnsigned(f.a), f.fromUnsigned(f.b)));
  // Literals in the range.
  EXPECT_FOLD(
      "SBitsToNumber(Phi(a, -2147483648b))",
      f.phi(f.fromSigned(f.a), f.num(-kTwo31)));
  EXPECT_FOLD(
      "UBitsToNumber(Phi(-1b, a))",
      f.phi(f.num(kTwo32 - 1), f.fromUnsigned(f.a)));
  // Values that are no numbers, and unions.
  EXPECT_TYPED_FOLD(
      "SBitsToNumber(Phi(a, s))",
      "string|int32",
      f.phi(f.fromSigned(f.a), f.s));
  EXPECT_TYPED_FOLD(
      "UBitsToNumber(Phi(orUndef, orString))",
      "undefined|string|uint32",
      f.phi(f.fromUnsigned(f.orUndef), f.fromUnsigned(f.orString)));
  // The conversion keeps a type that says more than the bits do.
  EXPECT_TYPED_FOLD(
      "UBitsToNumber(Phi(a, 5b))",
      "uint31",
      f.phi(
          f.convert(
              ValueKind::UBitsToNumberInstKind, f.a, Type::createUInt31()),
          f.num(5)));

  // Different signs, and numbers that did not come from bits.
  EXPECT_NO_FOLD(
      "Phi(SBitsToNumber(a), UBitsToNumber(b))",
      f.phi(f.fromSigned(f.a), f.fromUnsigned(f.b)));
  EXPECT_NO_FOLD("Phi(SBitsToNumber(a), i)", f.phi(f.fromSigned(f.a), f.i));
  EXPECT_NO_FOLD("Phi(u, UBitsToNumber(a))", f.phi(f.u, f.fromUnsigned(f.a)));
  EXPECT_NO_FOLD(
      "Phi(SBitsToNumber(a), 2147483648)",
      f.phi(f.fromSigned(f.a), f.num(kTwo31)));
  EXPECT_NO_FOLD(
      "Phi(UBitsToNumber(a), -1)", f.phi(f.fromUnsigned(f.a), f.num(-1)));
  EXPECT_NO_FOLD(
      "Phi(UBitsToNumber(a), -0)", f.phi(f.fromUnsigned(f.a), f.num(-0.0)));
  EXPECT_NO_FOLD(
      "Phi(SBitsToNumber(a), nan)", f.phi(f.fromSigned(f.a), f.num(kNaN)));
  // Nothing came from bits.
  EXPECT_NO_FOLD("Phi(1, 5)", f.phi(f.num(1), f.num(5)));
  EXPECT_NO_FOLD("Phi(1, s)", f.phi(f.num(1), f.s));
  // There is no union of raw integers and these.
  EXPECT_NO_FOLD(
      "Phi(SBitsToNumber(a), LiteralEmpty)",
      f.phi(f.fromSigned(f.a), f.builder.getLiteralEmpty()));
  EXPECT_NO_FOLD(
      "Phi(LiteralUninit, SBitsToNumber(a))",
      f.phi(f.builder.getLiteralUninit(), f.fromSigned(f.a)));
}

/// In code that is never reached, a conversion of a phi can have nothing to
/// convert, or a type without numbers. The phi keeps its type, which its users
/// need.
TEST(InstSimplifyBits32Test, PhisWithContradictoryTypes) {
  /// Simplify a loop with a phi of null and the value that \p build adds to the
  /// loop.
  /// \param type the type of the phi.
  auto check = [](Type type, Build build) {
    Folds f;
    IRBuilder &builder = f.builder;
    BasicBlock *entry = builder.getInsertionBlock();
    BasicBlock *loop = builder.createBasicBlock(f.F);
    BasicBlock *exit = builder.createBasicBlock(f.F);
    builder.createBranchInst(loop);
    builder.setInsertionBlock(loop);
    auto *phi = builder.createPhiInst({f.nullValue}, {entry});
    phi->addEntry(build(f), loop);
    EXPECT_EQ(phi->getType(), f.tc.unionTy(type, f.null));
    StoreFrameInst *user = f.useAny(phi);
    builder.createCondBranchInst(f.cond, loop, exit);
    builder.setInsertionBlock(exit);
    f.finish();
    // The loop is simplified after the phi.
    for (int i = 0; i < 3; ++i) {
      runInstSimplify(f.F);
      EXPECT_TRUE(verifyModule(f.M, &llvh::errs()));
      EXPECT_TRUE(f.tc.isSubsetOf(
          user->getValue()->getType(), f.tc.unionTy(type, f.null)));
    }
    EXPECT_FALSE(runInstSimplify(f.F));
  };
  static constexpr ValueKind kind = ValueKind::SBitsToNumberInstKind;
  check(Type::createInt32(), [](Folds &f) {
    return f.convert(kind, f.s, f.int32);
  });
  check(Type::createString(), [](Folds &f) {
    return f.convert(kind, f.a, f.string);
  });
  EXPECT_NO_FOLD(
      "Phi(SBitsToNumber(a), SBitsToNumber(b))",
      f.phi(f.convert(kind, f.a, f.string), f.convert(kind, f.b, f.string)));
}

/// In code that is never reached, the type of each value can be anything that
/// the verifier accepts. The IR stays valid, no value gets a type that its
/// users do not expect, and the pass ends.
TEST(InstSimplifyBits32Test, ContradictoryTypes) {
  /// Creates an instruction which uses \p operand, a value from a conversion.
  using Creator = Instruction *(*)(Folds & f, Value * operand);
  const Creator creators[] = {
      [](Folds &f, Value *V) { return f.toBits(V); },
      [](Folds &f, Value *V) { return f.fromSigned(V); },
      [](Folds &f, Value *V) -> Instruction * {
        return f.builder.createBinaryOperatorInst(
            V, f.num(5), ValueKind::BinaryAndInstKind);
      },
      [](Folds &f, Value *V) -> Instruction * {
        return f.builder.createAsUint32Inst(V);
      },
      [](Folds &f, Value *V) -> Instruction * {
        // The type of the phi is set later.
        auto *phi = f.phi(f.nullValue, f.nullValue);
        phi->setOperand(V, 0);
        return phi;
      },
      [](Folds &f, Value *V) -> Instruction * {
        return f.builder.createCheckedTypeCastInst(
            V, f.either(f.number, f.null));
      },
      [](Folds &f, Value *V) -> Instruction * {
        return f.builder.createCheckedTypeCastInst(
            V, f.either(f.bits32, f.null));
      },
      [](Folds &f, Value *V) -> Instruction * {
        return f.builder.createUnionNarrowTrustedInst(V, f.any);
      },
      [](Folds &f, Value *V) -> Instruction * {
        return f.builder.createThrowIfInst(V, Type::createUninit());
      },
  };
  const unsigned numTypes = 9;
  unsigned numValid = 0;
  for (unsigned source = 0; source < 3; ++source) {
    for (Creator create : creators) {
      for (unsigned types = 0; types < numTypes * numTypes; ++types) {
        Folds f;
        const Type all[numTypes] = {
            f.bits32,
            f.number,
            f.int32,
            f.uint32,
            f.null,
            f.string,
            f.either(f.bits32, f.null),
            f.either(f.uint32, f.null),
            f.either(f.string, f.null)};
        Instruction *conversion = source == 0 ? f.fromUnsigned(f.orUndef)
            : source == 1                     ? f.fromSigned(f.a)
                                              : f.toBits(f.n);
        conversion->setType(all[types % numTypes]);
        Instruction *inst = create(f, conversion);
        inst->setType(all[types / numTypes]);
        StoreFrameInst *user = f.useAny(inst);
        f.builder.createReturnInst(f.builder.getLiteralUndefined());
        if (!verifyModule(f.M))
          continue;
        ++numValid;
        std::string text = f.expr(inst) + " " + f.str(conversion->getType()) +
            " " + f.str(inst->getType());
        for (int i = 0; i < 4; ++i)
          runInstSimplify(f.F);
        EXPECT_FALSE(runInstSimplify(f.F)) << text;
        EXPECT_TRUE(verifyModule(f.M, &llvh::errs()))
            << text << " became " << f.expr(user->getValue());
      }
    }
  }
  EXPECT_GT(numValid, 300u);
}

/// The loop `i = 0; do { use(i); i = i + 1 } while (cond)` on numbers that are
/// converted for the addition has only raw integers after it, except for the
/// use. The conversion comes after all phis of the block.
TEST(InstSimplifyBits32Test, PhisOfLoop) {
  Folds f;
  IRBuilder &builder = f.builder;
  BasicBlock *entry = builder.getInsertionBlock();
  BasicBlock *loop = builder.createBasicBlock(f.F);
  BasicBlock *exit = builder.createBasicBlock(f.F);
  builder.createBranchInst(loop);
  builder.setInsertionBlock(loop);
  auto *i = builder.createPhiInst({f.num(0)}, {entry});
  auto *other = builder.createPhiInst({f.s, f.nullValue}, {entry, loop});
  auto *next = builder.createBitsBinaryInst(
      ValueKind::BAddInstKind, f.toBits(i), f.raw(1));
  i->addEntry(builder.createSBitsToNumber(next), loop);
  StoreFrameInst *useOfI = f.useAny(i);
  StoreFrameInst *useOfOther = f.useAny(other);
  builder.createCondBranchInst(f.cond, loop, exit);
  builder.setInsertionBlock(exit);
  f.finish();

  EXPECT_TRUE(runInstSimplify(f.F));
  EXPECT_TRUE(verifyModule(f.M, &llvh::errs()));
  EXPECT_EQ(
      f.expr(useOfI->getValue()), "SBitsToNumber(Phi(0b, BAdd(..., 1b)))");
  EXPECT_EQ(useOfOther->getValue(), other);
  EXPECT_FALSE(runInstSimplify(f.F));
}

/// A branch on a number that came from bits compares them with 0.
TEST(InstSimplifyBits32Test, Branches) {
  /// Branch on the value that \p build returns.
  /// \return the condition afterwards.
  auto condition = [](Build build) {
    Folds f;
    BasicBlock *left = f.builder.createBasicBlock(f.F);
    BasicBlock *right = f.builder.createBasicBlock(f.F);
    auto *branch = f.builder.createCondBranchInst(build(f), left, right);
    f.builder.setInsertionBlock(left);
    f.builder.createReturnInst(f.builder.getLiteralUndefined());
    f.builder.setInsertionBlock(right);
    f.finish();
    bool changed = runInstSimplify(f.F);
    EXPECT_TRUE(verifyModule(f.M, &llvh::errs()));
    std::string text = f.expr(branch->getCondition());
    EXPECT_EQ(changed, text.find("BNeq") != std::string::npos);
    EXPECT_FALSE(runInstSimplify(f.F));
    EXPECT_EQ(f.expr(branch->getCondition()), text);
    return text;
  };
  std::string ofSigned = condition([](Folds &f) { return f.fromSigned(f.a); });
  EXPECT_EQ(ofSigned, "BNeq(a, 0b)");
  std::string ofUnsigned =
      condition([](Folds &f) { return f.fromUnsigned(f.a); });
  EXPECT_EQ(ofUnsigned, "BNeq(a, 0b)");
  // A union can be an empty string, or undefined.
  std::string ofUnion =
      condition([](Folds &f) { return f.fromSigned(f.orString); });
  EXPECT_EQ(ofUnion, "SBitsToNumber(orString)");
  std::string ofNumber = condition([](Folds &f) { return f.n; });
  EXPECT_EQ(ofNumber, "n");
}

/// A cast or narrow of a union that came from one with a raw integer comes
/// before the conversion.
TEST(InstSimplifyBits32Test, Casts) {
  // These need a type that is wider than the operand, or it is only a cast to
  // the type which the operand has already.
  EXPECT_TYPED_FOLD(
      "UBitsToNumber(CheckedTypeCast(orString, bits32))",
      "uint32",
      f.builder.createCheckedTypeCastInst(
          f.fromUnsigned(f.orString), f.number));
  EXPECT_TYPED_FOLD(
      "SBitsToNumber(CheckedTypeCast(orUndef, string|bits32))",
      "int32",
      f.builder.createCheckedTypeCastInst(
          f.fromSigned(f.orUndef), f.either(f.string, f.number)));
  // Nothing is left to convert.
  EXPECT_TYPED_FOLD(
      "CheckedTypeCast(orString, string)",
      "string",
      f.builder.createCheckedTypeCastInst(
          f.fromUnsigned(f.orString), f.string));
  EXPECT_NO_FOLD(
      "CheckedTypeCast(n, string)",
      f.builder.createCheckedTypeCastInst(f.n, f.string));
  // There is no union of a raw integer and these.
  EXPECT_NO_FOLD(
      "CheckedTypeCast(UBitsToNumber(orString), empty|number)",
      f.builder.createCheckedTypeCastInst(
          f.fromUnsigned(f.orString), f.either(f.number, Type::createEmpty())));
  // A cast that always fails.
  EXPECT_NO_FOLD(
      "CheckedTypeCast(SBitsToNumber(a), string)",
      f.builder.createCheckedTypeCastInst(f.fromSigned(f.a), f.string));

  EXPECT_TYPED_FOLD(
      "SBitsToNumber(UnionNarrowTrusted(orString))",
      "int32",
      f.builder.createUnionNarrowTrustedInst(
          f.fromSigned(f.orString), f.number));
  EXPECT_TYPED_FOLD(
      "UnionNarrowTrusted(orString)",
      "string",
      f.builder.createUnionNarrowTrustedInst(
          f.fromUnsigned(f.orString), f.string));
  // Which numbers it can be is only known for the result of the narrow.
  EXPECT_TYPED_FOLD(
      "UnionNarrowTrusted(UBitsToNumber(UnionNarrowTrusted(orString)))",
      "uint31",
      f.builder.createUnionNarrowTrustedInst(
          f.fromUnsigned(f.orString), Type::createUInt31()));
  EXPECT_NO_FOLD(
      "UnionNarrowTrusted(UBitsToNumber(a))",
      f.builder.createUnionNarrowTrustedInst(
          f.fromUnsigned(f.a), Type::createUInt31()));
  // There is no union of a raw integer and uninit.
  EXPECT_NO_FOLD(
      "UnionNarrowTrusted(UBitsToNumber(orString))",
      f.builder.createUnionNarrowTrustedInst(
          f.fromUnsigned(f.orString),
          f.either(f.number, Type::createUninit())));
  // In code that is never reached.
  EXPECT_TYPED_FOLD(
      "UnionNarrowTrusted(a)",
      "string",
      f.builder.createUnionNarrowTrustedInst(f.fromUnsigned(f.a), f.string));
  // A check for a value that a raw integer cannot be.
  EXPECT_FOLD(
      "SBitsToNumber(orString)",
      f.builder.createThrowIfInst(
          f.fromSigned(f.orString), Type::createEmpty()));
}

/// Equal conversions are merged and can be moved to where the value is not
/// checked. So if a narrow or cast knows more about a number than its
/// conversion did, that is only true for its own result.
TEST(InstSimplifyBits32Test, NumbersKnownInOnePlace) {
  for (bool isUnion : {false, true}) {
    for (bool isCast : {false, true}) {
      // The operand has nothing to check for a cast without a union.
      if (isCast && !isUnion)
        continue;
      SCOPED_TRACE(
          std::string(isUnion ? "union" : "integer") +
          (isCast ? ", cast" : ", narrow"));
      Folds f;
      Value *number = f.fromSigned(isUnion ? f.orString : f.a);
      // Check or narrow the number, and return it with the type t.
      auto restrict = [&f, isCast](Value *value, Type t) {
        Instruction *res;
        if (isCast)
          res = f.builder.createCheckedTypeCastInst(value, f.number);
        else
          res = f.builder.createUnionNarrowTrustedInst(value, t);
        res->setType(t);
        return res;
      };
      // Here it can be negative.
      StoreFrameInst *before =
          f.useAny(isUnion ? restrict(number, f.int32) : number);
      auto [left, right] = f.diamond();
      f.finish();
      f.builder.setInsertionPoint(left->getTerminator());
      StoreFrameInst *inside = f.useAny(restrict(number, Type::createUInt31()));
      ASSERT_TRUE(verifyModule(f.M, &llvh::errs()));

      f.run([](PassManager &PM) {
        for (int i = 0; i < 2; ++i) {
          PM.addInstSimplify();
          PM.addCSE();
          PM.addCodeMotion();
        }
      });
      EXPECT_EQ("int32", f.str(before->getValue()->getType()));
      EXPECT_EQ("uint31", f.str(inside->getValue()->getType()));
      for (BasicBlock &BB : *f.F) {
        for (Instruction &I : BB) {
          if (llvh::isa<BitsToNumberInst>(I)) {
            EXPECT_TRUE(f.tc.isSubsetOf(f.int32, I.getType()))
                << f.expr(&I) << " has the type " << f.str(I.getType());
          }
        }
      }
    }
  }
}

/// The error of a cast still has the location of the cast.
TEST(InstSimplifyBits32Test, CastLocation) {
  Folds f;
  const char source[] = "x";
  auto loc = SMLoc::getFromPointer(source);
  Value *value = f.fromUnsigned(f.orString);
  f.builder.setLocation(loc);
  auto *old = f.builder.createCheckedTypeCastInst(value, f.number);
  f.builder.setLocation({});
  StoreFrameInst *user = f.useAny(old);
  f.finish();
  EXPECT_TRUE(runInstSimplify(f.F));
  auto *conversion = llvh::dyn_cast<BitsToNumberInst>(user->getValue());
  ASSERT_NE(conversion, nullptr);
  auto *cast =
      llvh::dyn_cast<CheckedTypeCastInst>(conversion->getSingleOperand());
  ASSERT_NE(cast, nullptr);
  EXPECT_EQ(cast->getLocation(), loc);
}

/// Tests of the tag do not need the number.
TEST(InstSimplifyBits32Test, TagTests) {
  const TypeOfIsTypes isString = TypeOfIsTypes{}.withString(true);
  const TypeOfIsTypes isNullish =
      TypeOfIsTypes{}.withNull(true).withUndefined(true);
  const std::string stringArg = "types:" + std::to_string(isString.getRaw());
  const std::string nullishArg = "types:" + std::to_string(isNullish.getRaw());
  const std::string notNullishArg =
      "types:" + std::to_string(isNullish.invert().getRaw());

  EXPECT_FOLD("\"number\"", f.builder.createTypeOfInst(f.a));
  EXPECT_FOLD("\"number\"", f.builder.createTypeOfInst(f.fromSigned(f.a)));
  EXPECT_NO_FOLD("TypeOf(orString)", f.builder.createTypeOfInst(f.orString));
  EXPECT_FOLD(
      "TypeOf(orString)",
      f.builder.createTypeOfInst(f.fromUnsigned(f.orString)));
  // The type of the converted value was not up to date.
  EXPECT_FOLD(
      "\"number\"",
      f.builder.createTypeOfInst(f.convert(
          ValueKind::SBitsToNumberInstKind, f.a, f.either(f.int32, f.string))));

  auto typeOfIs = [](Folds &f, Value *value, TypeOfIsTypes types) {
    return f.builder.createTypeOfIsInst(
        value, f.builder.getLiteralTypeOfIsTypes(types));
  };
  EXPECT_FOLD(
      ("TypeOfIs(orString, " + stringArg + ")").c_str(),
      typeOfIs(f, f.fromSigned(f.orString), isString));
  EXPECT_FOLD("false", typeOfIs(f, f.fromSigned(f.orString), isNullish));
  EXPECT_FOLD("false", typeOfIs(f, f.a, isNullish));

  // Comparisons with null and undefined.
  auto compare = [](Folds &f, ValueKind kind, Value *left, Value *right) {
    return f.builder.createBinaryOperatorInst(left, right, kind);
  };
  for (ValueKind kind :
       {ValueKind::BinaryStrictlyEqualInstKind,
        ValueKind::BinaryStrictlyNotEqualInstKind}) {
    std::string name = kindName(kind);
    EXPECT_FOLD(
        (name + "(orUndef, LiteralUndefined)").c_str(),
        compare(
            f,
            kind,
            f.fromUnsigned(f.orUndef),
            f.builder.getLiteralUndefined()));
    EXPECT_FOLD(
        (name + "(LiteralUndefined, orUndef)").c_str(),
        compare(
            f, kind, f.builder.getLiteralUndefined(), f.fromSigned(f.orUndef)));
    // The type of the converted value was not up to date.
    EXPECT_FOLD(
        kind == ValueKind::BinaryStrictlyEqualInstKind ? "false" : "true",
        compare(
            f,
            kind,
            f.convert(
                ValueKind::SBitsToNumberInstKind,
                f.a,
                f.either(f.int32, Type::createUndefined())),
            f.builder.getLiteralUndefined()));
    // A raw integer cannot be compared with these.
    EXPECT_NO_FOLD(
        (name + "(SBitsToNumber(orString), s)").c_str(),
        compare(f, kind, f.fromSigned(f.orString), f.s));
    EXPECT_NO_FOLD(
        (name + "(SBitsToNumber(orUndef), UBitsToNumber(orUndef))").c_str(),
        compare(f, kind, f.fromSigned(f.orUndef), f.fromUnsigned(f.orUndef)));
  }
  EXPECT_FOLD(
      ("TypeOfIs(orUndef, " + nullishArg + ")").c_str(),
      compare(
          f,
          ValueKind::BinaryEqualInstKind,
          f.fromUnsigned(f.orUndef),
          f.builder.getLiteralNull()));
  EXPECT_FOLD(
      ("TypeOfIs(orUndef, " + notNullishArg + ")").c_str(),
      compare(
          f,
          ValueKind::BinaryNotEqualInstKind,
          f.builder.getLiteralNull(),
          f.fromUnsigned(f.orUndef)));
}

/// The check of a cast from a number to an integer type,
/// `n = bits(x); number(n) !== x`, goes away if it cannot fail.
TEST(InstSimplifyBits32Test, ChecksThatCannotFail) {
  /// Check a cast of \p x.
  /// \param conversionKind the conversion of the type that it is cast to.
  auto check = [](Folds &f, ValueKind conversionKind, Value *x) -> Value * {
    Instruction *n = f.toBits(x);
    f.useAny(n);
    return f.builder.createBinaryOperatorInst(
        f.convert(conversionKind, n),
        x,
        ValueKind::BinaryStrictlyNotEqualInstKind);
  };
  const ValueKind fromSigned = ValueKind::SBitsToNumberInstKind;
  const ValueKind fromUnsigned = ValueKind::UBitsToNumberInstKind;
  // A number of that type, also in a union.
  EXPECT_FOLD("false", check(f, fromSigned, f.i));
  EXPECT_FOLD("false", check(f, fromUnsigned, f.u));
  EXPECT_FOLD("false", check(f, fromSigned, f.phi(f.i, f.s)));
  // An integer that became a number.
  EXPECT_FOLD("false", check(f, fromSigned, f.fromSigned(f.a)));
  EXPECT_FOLD("false", check(f, fromUnsigned, f.fromUnsigned(f.a)));
  // Math.imul, and an operation on numbers.
  EXPECT_FOLD(
      "false",
      check(
          f,
          fromSigned,
          f.builder.createImulInst(f.fromSigned(f.a), f.fromSigned(f.b))));
  EXPECT_FOLD(
      "false",
      check(f, fromSigned, f.builder.createAsInt32Inst(f.fromUnsigned(f.a))));
  // These can fail.
  EXPECT_NO_FOLD(
      "FNotEqual(UBitsToNumber(NumberToBits(i)), i)",
      f.builder.createFCompareInst(
          ValueKind::FNotEqualInstKind, f.fromUnsigned(f.toBits(f.i)), f.i));
  EXPECT_NO_FOLD(
      "FNotEqual(SBitsToNumber(NumberToBits(n)), n)",
      f.builder.createFCompareInst(
          ValueKind::FNotEqualInstKind, f.fromSigned(f.toBits(f.n)), f.n));
  EXPECT_FOLD(
      "FNotEqual(UBitsToNumber(BMul(a, b)), SBitsToNumber(BMul(a, b)))",
      check(
          f,
          fromUnsigned,
          f.builder.createImulInst(f.fromSigned(f.a), f.fromSigned(f.b))));
}

/// The values of the variables of a Folds, as evaluate() returns them.
using VariableValues = std::unordered_map<const Value *, double>;

/// Random expressions of the numbers and raw integers of a Folds and of
/// literals. Operands are conversions more often than not, because those are
/// what InstSimplify looks for.
class RandomExpression {
  /// The random numbers.
  std::mt19937 rng_;
  /// The numbers so far, which can be used again.
  std::vector<Value *> numbers_{};

  /// \return a random number less than \p limit.
  unsigned random(unsigned limit) {
    return rng_() % limit;
  }

  /// \return a random integer.
  uint32_t randomInteger() {
    return random(2) ? rng_()
                     : kIntegers[random(llvh::array_lengthof(kIntegers))];
  }

  /// \return a random kind of the class that starts with \p first.
  ValueKind randomKind(ValueKind first, unsigned length) {
    return static_cast<ValueKind>(static_cast<int>(first) + random(length));
  }

  /// \return a new expression of type bits32.
  /// \param depth how many instructions can depend on each other.
  Value *bits(Folds &f, unsigned depth) {
    if (depth == 0 || random(6) == 0) {
      Value *leaves[] = {f.a, f.b, f.raw(randomInteger())};
      return leaves[random(3)];
    }
    if (random(2))
      return f.toBits(number(f, depth - 1));
    ValueKind kind = randomKind(
        ValueKind::BAddInstKind, HERMES_IR_CLASS_LENGTH(BitsBinaryInst));
    Value *left = bits(f, depth - 1);
    Value *right = kind == ValueKind::UModInstKind ? f.raw(rng_() | 1)
                                                   : bits(f, depth - 1);
    return f.builder.createBitsBinaryInst(kind, left, right);
  }

  /// \return a new expression that is a number.
  Value *number(Folds &f, unsigned depth) {
    if (!numbers_.empty() && random(8) == 0)
      return numbers_[random(numbers_.size())];
    numbers_.push_back(newNumber(f, depth));
    return numbers_.back();
  }

  /// \return as number(), but never one of the numbers so far.
  Value *newNumber(Folds &f, unsigned depth) {
    if (depth == 0 || random(6) == 0) {
      Value *leaves[] = {f.n, f.i, f.u, f.num(randomNumber())};
      return leaves[random(4)];
    }
    if (random(3)) {
      ValueKind kind = randomKind(
          ValueKind::SBitsToNumberInstKind,
          HERMES_IR_CLASS_LENGTH(BitsToNumberInst));
      return f.convert(kind, bits(f, depth - 1));
    }
    Value *left = number(f, depth - 1);
    const ValueKind kinds[] = {
        ValueKind::BinaryOrInstKind,
        ValueKind::BinaryAndInstKind,
        ValueKind::BinaryXorInstKind,
        ValueKind::BinaryLeftShiftInstKind,
        ValueKind::BinaryRightShiftInstKind,
        ValueKind::BinaryUnsignedRightShiftInstKind};
    Instruction *res;
    switch (random(8)) {
      case 0:
        return f.builder.createAsInt32Inst(left);
      case 1:
        return f.builder.createAsUint32Inst(left);
      case 2:
        return f.builder.createImulInst(left, number(f, depth - 1));
      case 3:
        res = f.builder.createUnaryOperatorInst(
            left, ValueKind::UnaryTildeInstKind);
        break;
      default:
        res = f.builder.createBinaryOperatorInst(
            left,
            number(f, depth - 1),
            kinds[random(llvh::array_lengthof(kinds))]);
        break;
    }
    res->setType(
        res->getKind() == ValueKind::BinaryUnsignedRightShiftInstKind
            ? f.uint32
            : f.int32);
    return res;
  }

 public:
  explicit RandomExpression(uint32_t seed) : rng_(seed) {}

  /// \return a random number.
  double randomNumber() {
    static const double others[] = {-0.0, 0.5, -1.5, kTwo32, 1e10, kNaN};
    switch (random(3)) {
      case 0:
        return static_cast<int32_t>(randomInteger());
      case 1:
        return randomInteger();
      default:
        return others[random(llvh::array_lengthof(others))];
    }
  }

  /// \return a new expression for \p f.
  Value *create(Folds &f) {
    const unsigned depth = 5;
    switch (random(3)) {
      case 0:
        return number(f, depth);
      case 1: {
        ValueKind kind = randomKind(
            ValueKind::BEqInstKind, HERMES_IR_CLASS_LENGTH(BitsCompareInst));
        Value *left = bits(f, depth);
        return f.builder.createBitsCompareInst(kind, left, bits(f, depth));
      }
      default: {
        ValueKind kind = randomKind(
            ValueKind::FEqualInstKind, HERMES_IR_CLASS_LENGTH(FCompareInst));
        Value *left = number(f, depth);
        return f.builder.createFCompareInst(kind, left, number(f, depth));
      }
    }
  }

  /// \return random values for the variables of \p f.
  VariableValues variables(Folds &f) {
    return {
        {f.a, randomInteger()},
        {f.b, randomInteger()},
        {f.n, randomNumber()},
        {f.i, static_cast<int32_t>(randomInteger())},
        {f.u, randomInteger()}};
  }
};

/// \return the value of the expression \p value: a number, a raw integer read
///   as unsigned, or 0 or 1 for a boolean.
/// \param variables the values of the variables in it.
double evaluate(const Value *value, const VariableValues &variables) {
  auto it = variables.find(value);
  if (it != variables.end())
    return it->second;
  if (auto *literal = llvh::dyn_cast<LiteralNumber>(value))
    return literal->getValue();
  if (auto *literal = llvh::dyn_cast<LiteralBits32>(value))
    return literal->getData();
  if (auto *literal = llvh::dyn_cast<LiteralBool>(value))
    return literal->getValue();

  auto *inst = llvh::cast<Instruction>(value);
  const ValueKind kind = inst->getKind();
  const double left = evaluate(inst->getOperand(0), variables);
  const double right =
      inst->getNumOperands() > 1 ? evaluate(inst->getOperand(1), variables) : 0;
  const uint32_t leftBits = truncateToUInt32(left);
  const uint32_t rightBits = truncateToUInt32(right);
  if (llvh::isa<BitsBinaryInst>(inst))
    return expectedBinary(kind, leftBits, rightBits);
  if (llvh::isa<BitsCompareInst>(inst))
    return expectedCompare(kind, leftBits, rightBits);
  switch (kind) {
    case ValueKind::NumberToBitsInstKind:
    case ValueKind::UBitsToNumberInstKind:
    case ValueKind::AsUint32InstKind:
      return leftBits;
    case ValueKind::SBitsToNumberInstKind:
    case ValueKind::AsInt32InstKind:
      return asSigned(leftBits);
    case ValueKind::BinaryOrInstKind:
      return asSigned(leftBits | rightBits);
    case ValueKind::BinaryAndInstKind:
      return asSigned(leftBits & rightBits);
    case ValueKind::BinaryXorInstKind:
      return asSigned(leftBits ^ rightBits);
    case ValueKind::BinaryLeftShiftInstKind:
      return asSigned(leftBits << (rightBits % 32));
    case ValueKind::BinaryRightShiftInstKind:
      return asSigned(
          expectedBinary(ValueKind::SShrInstKind, leftBits, rightBits));
    case ValueKind::BinaryUnsignedRightShiftInstKind:
      return leftBits >> (rightBits % 32);
    case ValueKind::ImulInstKind:
      return asSigned(leftBits * rightBits);
    case ValueKind::UnaryTildeInstKind:
      return asSigned(~leftBits);
    case ValueKind::FEqualInstKind:
      return left == right;
    case ValueKind::FNotEqualInstKind:
      return left != right;
    case ValueKind::FLessThanInstKind:
      return left < right;
    case ValueKind::FLessThanOrEqualInstKind:
      return left <= right;
    case ValueKind::FGreaterThanInstKind:
      return left > right;
    case ValueKind::FGreaterThanOrEqualInstKind:
      return left >= right;
    default:
      ADD_FAILURE() << "unknown instruction " << kindName(kind);
      return 0;
  }
}

/// Random expressions have the same value before and after the pass, which is
/// in their type, and a second run changes nothing.
TEST(InstSimplifyBits32Test, RandomExpressions) {
  for (uint32_t seed = 0; seed < 3000; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    RandomExpression random(seed);
    Folds f;
    StoreFrameInst *user = f.useAny(random.create(f));
    std::string text = f.expr(user->getValue());
    f.finish();

    std::vector<VariableValues> variables;
    std::vector<double> before;
    for (int i = 0; i < 20; ++i) {
      variables.push_back(random.variables(f));
      before.push_back(evaluate(user->getValue(), variables.back()));
    }
    runInstSimplify(f.F);
    EXPECT_TRUE(verifyModule(f.M, &llvh::errs()));
    text += "\nbecame " + f.expr(user->getValue());
    for (int i = 0; i < 20; ++i) {
      double after = evaluate(user->getValue(), variables[i]);
      // The sign of zero counts.
      EXPECT_TRUE(
          std::isnan(after) ? std::isnan(before[i])
                            : after == before[i] &&
                  std::signbit(after) == std::signbit(before[i]))
          << text << "\n"
          << before[i] << " " << after;
      if (user->getValue()->getType().isNumberType()) {
        EXPECT_TRUE(f.tc.isSubsetOf(
            f.num(after)->getType(), user->getValue()->getType()))
            << text << "\n"
            << after;
      }
    }
    EXPECT_FALSE(runInstSimplify(f.F)) << text;
    if (HasFailure())
      return;
  }
}

} // namespace
