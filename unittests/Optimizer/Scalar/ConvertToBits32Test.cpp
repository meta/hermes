/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of ConvertToBits32, which computes on raw integers instead of numbers.

#include "RawIntegersModule.h"

#include "hermes/AST/Context.h"
#include "hermes/IR/CFG.h"

#include "gtest/gtest.h"

#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallVector.h"

#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace hermes;

namespace {

using Webs = Bits32Costs::Webs;

/// \return settings for the optimizer in which the pass converts \p webs, with
///   the default costs.
OptimizationSettings settingsFor(Webs webs) {
  Bits32Costs costs{};
  costs.webs = webs;
  OptimizationSettings settings{};
  settings.bits32Costs = costs;
  return settings;
}

/// A module for one test case. By default, everything that can be computed on
/// raw integers is, so that a test only depends on whether it can.
class Program : public RawIntegersExpressions {
 public:
  explicit Program(OptimizationSettings settings = settingsFor(Webs::All))
      : RawIntegersExpressions(settings) {}
  explicit Program(Webs webs) : Program(settingsFor(webs)) {}

  /// The integers that are in the range of both types.
  const Type uint31 = tc.intersectTy(int32, uint32);

  /// More numbers with integer types.
  Instruction *j = named(load(int32), "j");
  Instruction *v = named(load(uint32), "v");
  /// A number in the range of both integer types.
  Instruction *small = named(load(uint31), "small");
  /// An integer in the range of one of the two, but not known which.
  Instruction *eitherInt = named(load(either(int32, uint32)), "eitherInt");
  /// A number or null.
  Instruction *orNull = named(load(either(number, null)), "orNull");
  /// Any value.
  Instruction *anything = named(load(any), "any");

  /// \return a new operation on \p left and \p right.
  /// \param type its type.
  Instruction *binary(ValueKind kind, Value *left, Value *right, Type type) {
    auto *inst = builder.createBinaryOperatorInst(left, right, kind);
    inst->setType(type);
    return inst;
  }
  /// \return new operations with the type that TypeInference gives them.
  Instruction *add(Value *left, Value *right) {
    return binary(ValueKind::BinaryAddInstKind, left, right, number);
  }
  Instruction *mul(Value *left, Value *right) {
    return binary(ValueKind::BinaryMultiplyInstKind, left, right, number);
  }
  Instruction *bitOr(Value *left, Value *right) {
    return binary(ValueKind::BinaryOrInstKind, left, right, int32);
  }
  Instruction *bitXor(Value *left, Value *right) {
    return binary(ValueKind::BinaryXorInstKind, left, right, int32);
  }
  Instruction *shiftRight(Value *left, Value *right) {
    return binary(
        ValueKind::BinaryUnsignedRightShiftInstKind, left, right, uint32);
  }
  Instruction *modulo(Value *left, Value *right, Type type) {
    return binary(ValueKind::BinaryModuloInstKind, left, right, type);
  }
  Instruction *less(Value *left, Value *right) {
    return binary(
        ValueKind::BinaryLessThanInstKind, left, right, Type::createBoolean());
  }
  /// \return a new unary operation.
  Instruction *unary(ValueKind kind, Value *value, Type type) {
    auto *inst = builder.createUnaryOperatorInst(value, kind);
    inst->setType(type);
    return inst;
  }

  /// Run the pass on the current function.
  /// \return whether it says that it changed something.
  bool convert() {
    std::unique_ptr<Pass> pass{createConvertToBits32()};
    bool changed = llvh::cast<FunctionPass>(pass.get())->runOnFunction(F);
    EXPECT_TRUE(verifyModule(M, &llvh::errs()));
    return changed;
  }

  /// End the current function and run the pass on it.
  bool finishAndConvert() {
    finish();
    return convert();
  }

  /// \return the instructions of kind \p T in the current function.
  template <typename T>
  std::vector<T *> find() const {
    std::vector<T *> res;
    for (BasicBlock &BB : *F) {
      for (Instruction &I : BB) {
        if (auto *inst = llvh::dyn_cast<T>(&I))
          res.push_back(inst);
      }
    }
    return res;
  }
};

/// Builds the value of a test case.
using Build = llvh::function_ref<Value *(Program &)>;

/// Convert the value that \p build returns and check the result.
/// \param expected the value after the pass, as Program::expr() prints it.
/// \param line the line of the test case.
void checkConverted(const std::string &expected, int line, Build build) {
  SCOPED_TRACE("line " + std::to_string(line));
  Program p;
  StoreFrameInst *user = p.useAny(build(p));
  p.finishAndConvert();
  EXPECT_EQ(expected, p.expr(user->getValue()));
}

/// Check that nothing in the value that \p build returns is converted.
void checkUnchanged(int line, Build build) {
  SCOPED_TRACE("line " + std::to_string(line));
  Program p;
  Value *value = build(p);
  std::string before = p.expr(value);
  StoreFrameInst *user = p.useAny(value);
  EXPECT_FALSE(p.finishAndConvert());
  EXPECT_EQ(before, p.expr(user->getValue()));
}

/// Check the conversion of an expression, in which `p` is the Program.
#define EXPECT_CONVERTED(expected, ...) \
  checkConverted(                       \
      expected, __LINE__, [&](Program &p) -> Value * { return __VA_ARGS__; })
#define EXPECT_UNCHANGED(...) \
  checkUnchanged(__LINE__, [&](Program &p) -> Value * { return __VA_ARGS__; })

/// Every operation has a raw form. Operations on numbers can come as an
/// instruction that takes any values or as one that only takes numbers.
TEST(ConvertToBits32Test, BitOperations) {
  const std::pair<ValueKind, const char *> signedResult[] = {
      {ValueKind::BinaryOrInstKind, "BOr"},
      {ValueKind::BinaryAndInstKind, "BAnd"},
      {ValueKind::BinaryXorInstKind, "BXor"},
      {ValueKind::BinaryLeftShiftInstKind, "BShl"},
      {ValueKind::BinaryRightShiftInstKind, "SShr"},
  };
  for (const auto &entry : signedResult) {
    const ValueKind kind = entry.first;
    std::string expected = "SBitsToNumber(" + std::string(entry.second) +
        "(NumberToBits(n), NumberToBits(i)))";
    EXPECT_CONVERTED(expected, p.binary(kind, p.n, p.i, p.int32));
  }
  EXPECT_CONVERTED(
      "UBitsToNumber(UShr(NumberToBits(n), NumberToBits(i)))",
      p.shiftRight(p.n, p.i));
  EXPECT_CONVERTED(
      "SBitsToNumber(BXor(NumberToBits(n), -1b))",
      p.unary(ValueKind::UnaryTildeInstKind, p.n, p.int32));
  EXPECT_CONVERTED(
      "SBitsToNumber(BMul(NumberToBits(n), 31b))",
      p.builder.createImulInst(p.n, p.num(31)));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(n))", p.builder.createAsInt32Inst(p.n));
  EXPECT_CONVERTED(
      "UBitsToNumber(NumberToBits(n))", p.builder.createAsUint32Inst(p.n));
  // Literals are converted as ToInt32 does it.
  EXPECT_CONVERTED(
      "SBitsToNumber(BAnd(NumberToBits(n), -1b))",
      p.binary(ValueKind::BinaryAndInstKind, p.n, p.num(4294967295), p.int32));
  EXPECT_CONVERTED(
      "SBitsToNumber(BAnd(-1b, NumberToBits(n)))",
      p.binary(ValueKind::BinaryAndInstKind, p.num(-1.5), p.n, p.int32));
  EXPECT_CONVERTED("5", p.builder.createAsInt32Inst(p.num(5.5)));
}

/// Operations that take more than numbers stay, because they can run code or
/// throw.
TEST(ConvertToBits32Test, OperandsThatAreNoNumbers) {
  EXPECT_UNCHANGED(p.bitOr(p.anything, p.i));
  EXPECT_UNCHANGED(p.bitOr(p.i, p.anything));
  EXPECT_UNCHANGED(p.bitOr(p.i, p.orNull));
  EXPECT_UNCHANGED(p.unary(ValueKind::UnaryTildeInstKind, p.s, p.int32));
  EXPECT_UNCHANGED(p.builder.createAsInt32Inst(p.anything));
  EXPECT_UNCHANGED(p.builder.createAsUint32Inst(p.orNull));
  EXPECT_UNCHANGED(p.builder.createImulInst(p.orNull, p.i));
  EXPECT_UNCHANGED(p.builder.createImulInst(p.i, p.orNull));
  EXPECT_UNCHANGED(p.modulo(p.orNull, p.num(7), p.number));
  EXPECT_UNCHANGED(p.builder.createNumberToBits(p.orNull));
  // In code that is never reached, the type can be one that is not possible for
  // the operands.
  EXPECT_UNCHANGED(
      p.binary(ValueKind::BinaryOrInstKind, p.n, p.i, Type::createBigInt()));
  // An addition with one can be a concatenation. The other operation needs all
  // of its result.
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryAdd(i, null)))",
      p.builder.createAsInt32Inst(p.add(p.i, p.nullValue)));
}

/// `u % d` is an operation on integers if `d` is a nonzero literal that fits.
TEST(ConvertToBits32Test, Modulo) {
  EXPECT_CONVERTED(
      "UBitsToNumber(UMod(NumberToBits(u), 7b))",
      p.modulo(p.u, p.num(7), p.uint32));
  EXPECT_CONVERTED(
      "UBitsToNumber(UMod(NumberToBits(small), 7b))",
      p.modulo(p.small, p.num(7), p.uint32));
  EXPECT_CONVERTED(
      "UBitsToNumber(UMod(NumberToBits(u), 7b))",
      p.builder.createFBinaryMathInst(
          ValueKind::FModuloInstKind, p.u, p.num(7)));
  // The result has the sign of the dividend.
  EXPECT_CONVERTED(
      "UBitsToNumber(UMod(NumberToBits(u), 7b))",
      p.modulo(p.u, p.num(-7), p.uint32));
  EXPECT_CONVERTED(
      "UBitsToNumber(UMod(NumberToBits(u), -1b))",
      p.modulo(p.u, p.num(4294967295), p.uint32));
  EXPECT_CONVERTED(
      "UBitsToNumber(UMod(NumberToBits(u), -1b))",
      p.modulo(p.u, p.num(-4294967295), p.uint32));
  for (double divisor :
       {0.0,
        -0.0,
        0.5,
        7.5,
        4294967296.0,
        -4294967296.0,
        std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN()}) {
    EXPECT_UNCHANGED(p.modulo(p.u, p.num(divisor), p.number));
  }
  EXPECT_UNCHANGED(p.modulo(p.u, p.v, p.number));
  // The result can be -0.
  EXPECT_UNCHANGED(p.modulo(p.i, p.num(7), p.number));
  EXPECT_UNCHANGED(p.modulo(p.eitherInt, p.num(7), p.number));
  EXPECT_UNCHANGED(p.modulo(p.num(7), p.u, p.number));
}

/// \return a phi of \p left and \p right in \p p with the type \p type.
PhiInst *typedPhi(Program &p, Value *left, Value *right, Type type) {
  PhiInst *phi = p.phi(left, right);
  phi->setType(type);
  return phi;
}

/// A phi of integers is a raw one if its type says what the bits mean.
TEST(ConvertToBits32Test, Phis) {
  EXPECT_CONVERTED(
      "SBitsToNumber(Phi(NumberToBits(i), NumberToBits(j)))",
      typedPhi(p, p.i, p.j, p.int32));
  EXPECT_CONVERTED(
      "UBitsToNumber(Phi(NumberToBits(u), -1b))",
      typedPhi(p, p.u, p.num(4294967295), p.uint32));
  EXPECT_CONVERTED(
      "SBitsToNumber(Phi(NumberToBits(small), 5b))",
      typedPhi(p, p.small, p.num(5), p.uint31));
  EXPECT_UNCHANGED(typedPhi(p, p.i, p.u, p.either(p.int32, p.uint32)));
  EXPECT_UNCHANGED(typedPhi(p, p.i, p.n, p.number));
  EXPECT_UNCHANGED(typedPhi(p, p.i, p.nullValue, p.either(p.int32, p.null)));
  // In code that is never executed, the types can contradict each other.
  EXPECT_UNCHANGED(typedPhi(p, p.i, p.nullValue, p.int32));
}

/// Comparisons are done on raw integers if both operands are signed or both are
/// unsigned.
TEST(ConvertToBits32Test, Comparisons) {
  struct Case {
    /// The instructions that compare numbers.
    std::vector<ValueKind> kinds;
    /// The raw comparison for signed and for unsigned integers.
    const char *ifSigned;
    const char *ifUnsigned;
    /// Whether the operands of the raw one are swapped.
    bool swap;
  };
  const Case cases[] = {
      {{ValueKind::FEqualInstKind,
        ValueKind::BinaryEqualInstKind,
        ValueKind::BinaryStrictlyEqualInstKind},
       "BEq",
       "BEq",
       false},
      {{ValueKind::FNotEqualInstKind,
        ValueKind::BinaryNotEqualInstKind,
        ValueKind::BinaryStrictlyNotEqualInstKind},
       "BNeq",
       "BNeq",
       false},
      {{ValueKind::FLessThanInstKind, ValueKind::BinaryLessThanInstKind},
       "SLess",
       "ULess",
       false},
      {{ValueKind::FLessThanOrEqualInstKind,
        ValueKind::BinaryLessThanOrEqualInstKind},
       "SLessEq",
       "ULessEq",
       false},
      {{ValueKind::FGreaterThanInstKind, ValueKind::BinaryGreaterThanInstKind},
       "SLess",
       "ULess",
       true},
      {{ValueKind::FGreaterThanOrEqualInstKind,
        ValueKind::BinaryGreaterThanOrEqualInstKind},
       "SLessEq",
       "ULessEq",
       true},
  };
  /// \return a comparison of \p left and \p right.
  auto compare =
      [](Program &p, ValueKind kind, Value *left, Value *right) -> Value * {
    if (HERMES_IR_KIND_IN_CLASS(kind, FCompareInst))
      return p.builder.createFCompareInst(kind, left, right);
    return p.binary(kind, left, right, Type::createBoolean());
  };
  const std::string ij = "(NumberToBits(i), NumberToBits(j))";
  for (const Case &c : cases) {
    /// Check that a comparison is converted to one with the name \p name.
    /// \param left,right the raw operands, in the order of the original.
    auto expectRaw = [&c](
                         const char *name,
                         std::string left,
                         std::string right,
                         int line,
                         Build build) {
      if (c.swap)
        std::swap(left, right);
      checkConverted(
          std::string(name) + "(" + left + ", " + right + ")", line, build);
    };
    for (ValueKind kind : c.kinds) {
      SCOPED_TRACE(kindName(kind));
      expectRaw(c.ifSigned, "BXor" + ij, "5b", __LINE__, [&](Program &p) {
        return compare(p, kind, p.bitXor(p.i, p.j), p.num(5));
      });
      expectRaw(c.ifUnsigned, "UShr" + ij, "5b", __LINE__, [&](Program &p) {
        return compare(p, kind, p.shiftRight(p.i, p.j), p.num(5));
      });
      // One operand is enough, and it can be the right one.
      expectRaw(
          c.ifSigned,
          "NumberToBits(i)",
          "BXor" + ij,
          __LINE__,
          [&](Program &p) {
            return compare(p, kind, p.i, p.bitXor(p.i, p.j));
          });
      // -1 and 4294967295 have the same bits.
      EXPECT_CONVERTED(
          kindName(kind) + "(SBitsToNumber(BXor" + ij + "), u)",
          compare(p, kind, p.bitXor(p.i, p.j), p.u));
      EXPECT_CONVERTED(
          kindName(kind) + "(UBitsToNumber(UShr" + ij + "), -1)",
          compare(p, kind, p.shiftRight(p.i, p.j), p.num(-1)));
      EXPECT_CONVERTED(
          kindName(kind) + "(SBitsToNumber(BXor" + ij + "), 0.5)",
          compare(p, kind, p.bitXor(p.i, p.j), p.num(0.5)));
      // Two other numbers have nothing to gain.
      EXPECT_UNCHANGED(compare(p, kind, p.i, p.j));
      EXPECT_UNCHANGED(compare(p, kind, p.u, p.num(5)));
      if (!HERMES_IR_KIND_IN_CLASS(kind, FCompareInst)) {
        EXPECT_CONVERTED(
            kindName(kind) + "(SBitsToNumber(BXor" + ij + "), null)",
            compare(p, kind, p.bitXor(p.i, p.j), p.nullValue));
      }
    }
  }
}

/// Arithmetic can be done on raw integers if only the low 32 bits of the result
/// are used.
TEST(ConvertToBits32Test, Arithmetic) {
  const std::string ij = "(NumberToBits(i), NumberToBits(j))";
  const std::pair<ValueKind, std::string> binary[] = {
      {ValueKind::BinaryAddInstKind, "BAdd" + ij},
      {ValueKind::BinarySubtractInstKind, "BSub" + ij},
      {ValueKind::FAddInstKind, "BAdd" + ij},
      {ValueKind::FSubtractInstKind, "BSub" + ij},
  };
  for (const auto &entry : binary) {
    const ValueKind kind = entry.first;
    EXPECT_CONVERTED(
        "SBitsToNumber(" + entry.second + ")",
        p.builder.createAsInt32Inst(
            HERMES_IR_KIND_IN_CLASS(kind, FBinaryMathInst)
                ? p.builder.createFBinaryMathInst(kind, p.i, p.j)
                : p.binary(kind, p.i, p.j, p.number)));
  }
  for (ValueKind kind :
       {ValueKind::BinaryMultiplyInstKind, ValueKind::FMultiplyInstKind}) {
    EXPECT_CONVERTED(
        "SBitsToNumber(BMul(NumberToBits(i), 31b))",
        p.builder.createAsInt32Inst(
            kind == ValueKind::FMultiplyInstKind
                ? p.builder.createFBinaryMathInst(kind, p.i, p.num(31))
                : p.binary(kind, p.i, p.num(31), p.number)));
  }
  EXPECT_CONVERTED(
      "SBitsToNumber(BAdd(NumberToBits(i), 1b))",
      p.builder.createAsInt32Inst(
          p.unary(ValueKind::UnaryIncInstKind, p.i, p.number)));
  EXPECT_CONVERTED(
      "SBitsToNumber(BSub(NumberToBits(i), 1b))",
      p.builder.createAsInt32Inst(
          p.unary(ValueKind::UnaryDecInstKind, p.i, p.number)));
  EXPECT_CONVERTED(
      "SBitsToNumber(BSub(0b, NumberToBits(i)))",
      p.builder.createAsInt32Inst(
          p.unary(ValueKind::UnaryMinusInstKind, p.i, p.number)));
  EXPECT_CONVERTED(
      "SBitsToNumber(BSub(0b, NumberToBits(i)))",
      p.builder.createAsInt32Inst(
          p.builder.createFUnaryMathInst(ValueKind::FNegateKind, p.i)));
  // In the other users that take the low bits too.
  EXPECT_CONVERTED(
      "UBitsToNumber(BAdd" + ij + ")",
      p.builder.createAsUint32Inst(p.add(p.i, p.j)));
  EXPECT_CONVERTED("BAdd" + ij, p.builder.createNumberToBits(p.add(p.i, p.j)));
  EXPECT_CONVERTED(
      "UBitsToNumber(UShr(BAdd" + ij + ", BAdd" + ij + "))",
      p.shiftRight(p.add(p.i, p.j), p.add(p.i, p.j)));
}

/// A raw operation wraps, so the number must be exact: not larger than 2^53.
TEST(ConvertToBits32Test, Bounds) {
  /// \return `value | 0`.
  auto low = [](Program &p, Value *value) {
    return p.builder.createAsInt32Inst(value);
  };
  // -2^31 * -2^22 is 2^53.
  EXPECT_CONVERTED(
      "SBitsToNumber(BMul(NumberToBits(i), -4194304b))",
      low(p, p.mul(p.i, p.num(-4194304))));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryMultiply(i, -4194305)))",
      low(p, p.mul(p.i, p.num(-4194305))));
  // The multiplication is exact, but not the addition, so the first is only
  // used as a number.
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryAdd(BinaryMultiply(i, -4194304), 1)))",
      low(p, p.add(p.mul(p.i, p.num(-4194304)), p.num(1))));
  for (ValueKind kind :
       {ValueKind::UnaryIncInstKind, ValueKind::UnaryDecInstKind}) {
    EXPECT_CONVERTED(
        "SBitsToNumber(NumberToBits(" + kindName(kind) +
            "(BinaryMultiply(i, -4194304))))",
        low(p, p.unary(kind, p.mul(p.i, p.num(-4194304)), p.number)));
  }
  EXPECT_CONVERTED(
      "SBitsToNumber(BSub(0b, BMul(NumberToBits(i), -4194304b)))",
      low(p,
          p.unary(
              ValueKind::UnaryMinusInstKind,
              p.mul(p.i, p.num(-4194304)),
              p.number)));
  // 2^53 - 2^31 and 2^31.
  EXPECT_CONVERTED(
      "SBitsToNumber(BAdd(BMul(NumberToBits(i), -4194303b), NumberToBits(j)))",
      low(p, p.add(p.mul(p.i, p.num(-4194303)), p.j)));
  // The bound of an unsigned integer is 2^32 - 1, also if it is not known
  // whether the integer is signed.
  EXPECT_CONVERTED(
      "SBitsToNumber(BMul(NumberToBits(u), 2097152b))",
      low(p, p.mul(p.u, p.num(2097152))));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryMultiply(u, 2097153)))",
      low(p, p.mul(p.u, p.num(2097153))));
  EXPECT_CONVERTED(
      "SBitsToNumber(BAdd(BMul(NumberToBits(u), 2097152b), 2097152b))",
      low(p, p.add(p.mul(p.u, p.num(2097152)), p.num(2097152))));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits("
      "BinaryAdd(BinaryMultiply(u, 2097152), 2097153)))",
      low(p, p.add(p.mul(p.u, p.num(2097152)), p.num(2097153))));
  EXPECT_CONVERTED(
      "SBitsToNumber(BMul(NumberToBits(eitherInt), 2097152b))",
      low(p, p.mul(p.eitherInt, p.num(2097152))));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryMultiply(eitherInt, 2097153)))",
      low(p, p.mul(p.eitherInt, p.num(2097153))));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryMultiply(i, j)))",
      low(p, p.mul(p.i, p.j)));
  // The product of the bounds is 2^106, which is 0 in 64 bits.
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryMultiply(BinaryMultiply(i, -4194304), "
      "BinaryMultiply(j, -4194304))))",
      low(p, p.mul(p.mul(p.i, p.num(-4194304)), p.mul(p.j, p.num(-4194304)))));
  // Literals.
  EXPECT_CONVERTED(
      "SBitsToNumber(BMul(NumberToBits(small), 0b))",
      low(p, p.mul(p.small, p.num(0))));
  EXPECT_CONVERTED(
      "SBitsToNumber(BSub(0b, 0b))",
      low(p,
          p.binary(
              ValueKind::BinarySubtractInstKind,
              p.num(9007199254740992.0),
              p.num(0),
              p.number)));
  const std::pair<double, const char *> notExact[] = {
      {0.5, "0.5"},
      {9007199254740994.0, "9.00719925474e+15"},
      {std::numeric_limits<double>::infinity(), "inf"},
      {std::numeric_limits<double>::quiet_NaN(), "nan"},
  };
  for (const auto &entry : notExact) {
    const double value = entry.first;
    EXPECT_CONVERTED(
        "SBitsToNumber(NumberToBits(BinaryAdd(" + std::string(entry.second) +
            ", 0)))",
        low(p, p.add(p.num(value), p.num(0))));
  }
  // A number that can be anything has no bound, also in a product with 0,
  // which can be NaN.
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryAdd(n, 1)))",
      low(p, p.add(p.n, p.num(1))));
  EXPECT_CONVERTED(
      "SBitsToNumber(NumberToBits(BinaryMultiply(n, 0)))",
      low(p, p.mul(p.n, p.num(0))));
  // The result of a bit operation has one.
  EXPECT_CONVERTED(
      "SBitsToNumber(BAdd(BXor(NumberToBits(n), 1b), 1b))",
      low(p, p.add(p.bitXor(p.n, p.num(1)), p.num(1))));
}

/// The bits of an arithmetic result do not say which number it was, so it stays
/// a number if anything uses it as one.
TEST(ConvertToBits32Test, ArithmeticUsedAsNumber) {
  /// Uses the value of a test case in another way.
  using Use = llvh::function_ref<void(Program &, Value *)>;
  /// Check what becomes of `(t + 1) | 0`, where t is `i + j` and has a second
  /// user.
  auto check = [](const char *expected, int line, Use use) {
    checkConverted(expected, line, [use](Program &p) {
      Value *t = p.add(p.i, p.j);
      use(p, t);
      return p.builder.createAsInt32Inst(p.add(t, p.num(1)));
    });
  };
  const char *isRaw =
      "SBitsToNumber(BAdd(BAdd(NumberToBits(i), NumberToBits(j)), 1b))";
  // The bound of t is still known.
  const char *isNumber =
      "SBitsToNumber(BAdd(NumberToBits(BinaryAdd(i, j)), 1b))";
  check(isRaw, __LINE__, [](Program &, Value *) {});
  check(isRaw, __LINE__, [](Program &p, Value *t) { p.use(p.bitOr(t, p.i)); });
  check(isRaw, __LINE__, [](Program &p, Value *t) {
    p.use(p.bitOr(p.mul(t, p.num(3)), p.i));
  });
  check(isNumber, __LINE__, [](Program &p, Value *t) { p.use(t); });
  check(isNumber, __LINE__, [](Program &p, Value *t) {
    // This addition stays, so t is needed as a number.
    p.use(p.add(t, p.num(2)));
  });
  check(isNumber, __LINE__, [](Program &p, Value *t) {
    // The type of the other operand is not known.
    p.use(p.bitOr(t, p.anything));
  });
  check(
      isNumber, __LINE__, [](Program &p, Value *t) { p.use(p.less(t, p.i)); });
  check(isNumber, __LINE__, [](Program &p, Value *t) {
    p.use(typedPhi(p, t, p.i, p.number));
  });
  check(isNumber, __LINE__, [](Program &p, Value *t) {
    // Not exact.
    p.use(p.bitOr(p.mul(t, p.j), p.i));
  });
  // Not if it is known that the result fits either.
  EXPECT_CONVERTED(
      "SLess(NumberToBits(BinaryAdd(i, 1)), BXor(NumberToBits(i), 1b))",
      p.less(
          p.binary(ValueKind::BinaryAddInstKind, p.i, p.num(1), p.int32),
          p.bitXor(p.i, p.num(1))));
  // In code that is never executed, the type of the phi can be wrong.
  check(isNumber, __LINE__, [](Program &p, Value *t) {
    p.use(typedPhi(p, t, p.i, p.int32));
  });
}

/// Two members of a web can use the same bits and be different numbers.
TEST(ConvertToBits32Test, NumbersOfOneRawInteger) {
  Program p;
  Value *shift = p.shiftRight(p.i, p.num(0));
  Value *signedShift = p.builder.createAsInt32Inst(shift);
  StoreFrameInst *users[] = {
      p.useAny(shift), p.useAny(signedShift), p.useAny(shift)};
  EXPECT_TRUE(p.finishAndConvert());
  EXPECT_EQ(
      "UBitsToNumber(UShr(NumberToBits(i), 0b))", p.expr(users[0]->getValue()));
  EXPECT_EQ(
      "SBitsToNumber(UShr(NumberToBits(i), 0b))", p.expr(users[1]->getValue()));
  // Each member is converted back once, for all users.
  EXPECT_EQ(users[0]->getValue(), users[2]->getValue());
  EXPECT_EQ(2u, p.find<BitsToNumberInst>().size());
}

/// The numbers keep the type of the operation that they come from.
TEST(ConvertToBits32Test, ResultTypes) {
  Program p;
  Value *masked =
      p.binary(ValueKind::BinaryAndInstKind, p.n, p.num(255), p.uint31);
  StoreFrameInst *user = p.useAny(masked);
  EXPECT_TRUE(p.finishAndConvert());
  EXPECT_EQ(p.str(p.uint31), p.str(user->getValue()->getType()));
}

/// A number that comes from a raw integer needs no conversion. If it was a
/// value of a union, the raw operation still gets a raw integer.
TEST(ConvertToBits32Test, NumbersFromRawIntegers) {
  EXPECT_CONVERTED(
      "SBitsToNumber(BXor(a, NumberToBits(i)))",
      p.bitXor(p.builder.createSBitsToNumber(p.a), p.i));
  EXPECT_CONVERTED(
      "SBitsToNumber(BXor(UnionNarrowTrusted(orUndef), NumberToBits(i)))",
      p.bitXor(
          [&p] {
            // Known to be a number, for example after a check.
            auto *number = llvh::cast<Instruction>(
                p.builder.createSBitsToNumber(p.orUndef));
            number->setType(p.int32);
            return number;
          }(),
          p.i));
}

/// Phis that depend on each other. The number of a phi is converted back after
/// the last phi of the block.
TEST(ConvertToBits32Test, PhisOfEachOther) {
  Program p;
  BasicBlock *entry = p.builder.getInsertionBlock();
  BasicBlock *loop = p.builder.createBasicBlock(p.F);
  BasicBlock *exit = p.builder.createBasicBlock(p.F);
  p.builder.createBranchInst(loop);
  p.builder.setInsertionBlock(loop);
  // They are swapped in each iteration.
  PhiInst *first = p.builder.createPhiInst();
  PhiInst *second = p.builder.createPhiInst();
  first->addEntry(p.num(1), entry);
  first->addEntry(second, loop);
  second->addEntry(p.num(2), entry);
  second->addEntry(first, loop);
  for (PhiInst *phi : {first, second})
    phi->setType(p.uint31);
  p.useAny(first);
  p.builder.createCondBranchInst(p.cond, loop, exit);
  p.builder.setInsertionBlock(exit);
  EXPECT_TRUE(p.finishAndConvert());

  auto phis = p.find<PhiInst>();
  ASSERT_EQ(2u, phis.size());
  EXPECT_TRUE(phis[0]->getType().isBits32Type());
  EXPECT_TRUE(phis[1]->getType().isBits32Type());
  EXPECT_EQ(phis[1], phis[0]->getEntry(1).first);
  EXPECT_EQ(phis[0], phis[1]->getEntry(1).first);
  EXPECT_EQ(p.raw(1), phis[0]->getEntry(0).first);
  EXPECT_EQ(p.raw(2), phis[1]->getEntry(0).first);
  auto conversions = p.find<BitsToNumberInst>();
  ASSERT_EQ(1u, conversions.size());
  EXPECT_EQ(phis[0], conversions[0]->getSingleOperand());
  EXPECT_EQ(phis[1], conversions[0]->getPrevNode());
}

/// Costs that can be told apart in a sum. The first is a multiple of the weight
/// of a loop.
constexpr unsigned kExact = 800;
constexpr unsigned kChecked = 10000;
constexpr unsigned kBitwise = 1000000;
constexpr unsigned kModulo = 10000000;

/// Builds a web in a program.
using BuildWeb = llvh::function_ref<void(Program &)>;

/// \return how much cheaper the web that \p build adds is on raw integers,
///   divided by the cost of the additional operations there. This is found by
///   looking for the cost of an operation with which it is not cheaper any
///   more.
unsigned getSaving(BuildWeb build) {
  auto isConverted = [build](unsigned operationCost) {
    Bits32Costs costs{};
    costs.operation = operationCost;
    costs.exactConversion = kExact;
    costs.checkedConversion = kChecked;
    costs.numberBitwise = kBitwise;
    costs.numberModulo = kModulo;
    OptimizationSettings settings{};
    settings.bits32Costs = costs;
    Program p(settings);
    build(p);
    return p.finishAndConvert();
  };
  // It is converted below low, and not from high on.
  unsigned low = 0;
  unsigned high = 1u << 30;
  EXPECT_FALSE(isConverted(high));
  while (low < high) {
    unsigned middle = low + (high - low) / 2;
    if (isConverted(middle))
      low = middle + 1;
    else
      high = middle;
  }
  return low;
}

/// The costs of a web outside of loops.
TEST(ConvertToBits32Test, Costs) {
  // Both conversions are needed in both forms.
  EXPECT_EQ(kBitwise, getSaving([](Program &p) { p.use(p.bitXor(p.n, p.i)); }));
  EXPECT_EQ(
      kBitwise, getSaving([](Program &p) { p.use(p.bitXor(p.n, p.num(1))); }));
  // One conversion instead of two.
  EXPECT_EQ(kBitwise + kChecked, getSaving([](Program &p) {
              p.use(p.bitXor(p.n, p.n));
            }));
  EXPECT_EQ(kBitwise + kExact, getSaving([](Program &p) {
              p.use(p.bitXor(p.i, p.i));
            }));
  EXPECT_EQ(kBitwise + kExact, getSaving([](Program &p) {
              p.use(p.bitXor(p.u, p.u));
            }));
  EXPECT_EQ(kBitwise + kChecked, getSaving([](Program &p) {
              p.use(p.bitXor(p.eitherInt, p.eitherInt));
            }));
  // The conversion of the first result to a number and back is gone.
  EXPECT_EQ((2 * kBitwise + 2 * kExact) / 2, getSaving([](Program &p) {
              p.use(p.bitXor(p.bitXor(p.n, p.num(1)), p.num(2)));
            }));
  // The result is a boolean.
  EXPECT_EQ(kBitwise + kExact, getSaving([](Program &p) {
              p.use(p.less(p.bitXor(p.n, p.num(1)), p.num(2)));
            }));
  // The result is converted back once.
  EXPECT_EQ(kBitwise, getSaving([](Program &p) {
              Value *value = p.bitXor(p.n, p.num(1));
              p.use(value);
              p.use(value);
            }));
  EXPECT_EQ(kModulo - 2 * kExact, getSaving([](Program &p) {
              p.use(p.modulo(p.u, p.num(7), p.uint32));
            }));
  // The sum needs a checked conversion, its operands two exact ones.
  EXPECT_EQ(kBitwise + kChecked - 2 * kExact, getSaving([](Program &p) {
              p.use(p.bitOr(p.add(p.i, p.j), p.num(1)));
            }));
  // A phi costs nothing.
  EXPECT_EQ(kBitwise - kExact, getSaving([](Program &p) {
              Value *value = p.bitXor(p.i, p.num(1));
              p.use(typedPhi(p, value, p.j, p.int32));
            }));
  // x | 0 is nothing but its conversions.
  EXPECT_EQ(0u, getSaving([](Program &p) {
              p.use(p.builder.createAsInt32Inst(p.n));
            }));
  EXPECT_EQ(0u, getSaving([](Program &p) {
              p.use(p.builder.createAsUint32Inst(p.n));
            }));
}

/// Conversions that are there before the pass, because of declared integers.
TEST(ConvertToBits32Test, CostsOfExistingConversions) {
  // The raw integer is still there, and its conversion is not needed any more.
  EXPECT_EQ(kBitwise + 2 * kExact, getSaving([](Program &p) {
              p.use(p.bitXor(p.builder.createSBitsToNumber(p.a), p.i));
            }));
  // The conversion stays for another user.
  EXPECT_EQ(kBitwise + kExact, getSaving([](Program &p) {
              Value *number = p.builder.createSBitsToNumber(p.a);
              p.use(number);
              p.use(p.bitXor(number, p.i));
            }));
  // It is counted once.
  EXPECT_EQ(kBitwise + 3 * kExact, getSaving([](Program &p) {
              Value *number = p.builder.createSBitsToNumber(p.a);
              p.use(p.bitXor(number, number));
            }));
  // The result is used as a raw integer.
  EXPECT_EQ(kBitwise + 2 * kExact, getSaving([](Program &p) {
              p.use(p.less(
                  p.builder.createSBitsToNumber(p.builder.createBitsBinaryInst(
                      ValueKind::BAddInstKind,
                      p.builder.createNumberToBits(p.bitXor(p.n, p.num(1))),
                      p.a)),
                  p.n));
            }));
  // A conversion alone is not worth it.
  EXPECT_EQ(0u, getSaving([](Program &p) {
              p.useAny(p.builder.createNumberToBits(p.i));
            }));
}

/// The pass does not look at functions without conversions. Each instruction
/// that has some is enough.
TEST(ConvertToBits32Test, OneInstructionWithConversions) {
  auto check = [](int line, Build build) {
    SCOPED_TRACE("line " + std::to_string(line));
    Program p(Webs::IfCheaper);
    Value *value = build(p);
    if (value->getType().isBits32Type())
      p.useAny(value);
    else
      p.use(value);
    EXPECT_TRUE(p.finishAndConvert());
  };
  for (ValueKind kind :
       {ValueKind::BinaryOrInstKind,
        ValueKind::BinaryAndInstKind,
        ValueKind::BinaryXorInstKind,
        ValueKind::BinaryLeftShiftInstKind,
        ValueKind::BinaryRightShiftInstKind,
        ValueKind::BinaryUnsignedRightShiftInstKind}) {
    SCOPED_TRACE(kindName(kind));
    check(__LINE__, [kind](Program &p) {
      return p.binary(kind, p.n, p.i, p.number);
    });
  }
  check(__LINE__, [](Program &p) {
    return p.unary(ValueKind::UnaryTildeInstKind, p.n, p.int32);
  });
  check(
      __LINE__, [](Program &p) { return p.builder.createImulInst(p.n, p.i); });
  check(__LINE__, [](Program &p) { return p.modulo(p.u, p.num(7), p.uint32); });
  check(__LINE__, [](Program &p) {
    return p.builder.createFBinaryMathInst(
        ValueKind::FModuloInstKind, p.u, p.num(7));
  });
  check(__LINE__, [](Program &p) {
    return p.builder.createAsInt32Inst(p.add(p.i, p.j));
  });
  check(__LINE__, [](Program &p) {
    return p.builder.createAsUint32Inst(p.add(p.i, p.j));
  });
  check(__LINE__, [](Program &p) {
    return p.builder.createNumberToBits(p.add(p.i, p.j));
  });
}

/// A web without a bit operation can have conversions too, if the numbers were
/// made from raw integers.
TEST(ConvertToBits32Test, WebsWithoutBitOperations) {
  for (bool fromBits : {false, true}) {
    Program p(Webs::IfCheaper);
    auto makeNumber = [&p, fromBits](Instruction *bits, Instruction *number) {
      return fromBits ? p.builder.createSBitsToNumber(bits) : number;
    };
    Value *phi =
        typedPhi(p, makeNumber(p.a, p.i), makeNumber(p.b, p.j), p.int32);
    p.use(p.less(phi, p.num(5)));
    EXPECT_EQ(fromBits, p.finishAndConvert());
  }
}

/// A phi of declared integers stays a number if one of its inputs comes from
/// outside, for example from a parameter. In a loop, this pass makes it a raw
/// one, and only the conversion of the parameter is left, before the loop.
TEST(ConvertToBits32Test, PhiOfDeclaredInteger) {
  Program p(Webs::IfCheaper);
  // for (let i: u32 = 0; ...; ++i) s += (i < limit ? i : limit);
  BasicBlock *entry = p.builder.getInsertionBlock();
  BasicBlock *loop = p.builder.createBasicBlock(p.F);
  BasicBlock *exit = p.builder.createBasicBlock(p.F);
  p.builder.createBranchInst(loop);
  p.builder.setInsertionBlock(loop);
  PhiInst *counter = p.builder.createPhiInst();
  PhiInst *sum = p.builder.createPhiInst();
  for (PhiInst *phi : {counter, sum}) {
    phi->setType(p.bits32);
    phi->addEntry(p.raw(0), entry);
  }
  Value *number = p.builder.createUBitsToNumber(counter);
  PhiInst *smaller = typedPhi(p, number, p.u, p.uint32);
  BasicBlock *latch = p.builder.getInsertionBlock();
  sum->addEntry(
      p.builder.createBitsBinaryInst(
          ValueKind::BAddInstKind, sum, p.builder.createNumberToBits(smaller)),
      latch);
  counter->addEntry(
      p.builder.createBitsBinaryInst(
          ValueKind::BAddInstKind, counter, p.raw(1)),
      latch);
  p.builder.createCondBranchInst(p.cond, loop, exit);
  p.builder.setInsertionBlock(exit);
  p.useAny(sum);
  p.finish();
  p.run([](PassManager &PM) {
    PM.addConvertToBits32();
    PM.addDCE();
    PM.addCodeMotion();
  });
  EXPECT_TRUE(p.find<BitsToNumberInst>().empty());
  auto conversions = p.find<NumberToBitsInst>();
  ASSERT_EQ(1u, conversions.size());
  EXPECT_EQ(p.u, conversions[0]->getSingleOperand());
  EXPECT_EQ(entry, conversions[0]->getParent());
}

/// Two webs that use the same number are decided on their own.
TEST(ConvertToBits32Test, WebsAreIndependent) {
  Bits32Costs costs{};
  costs.numberBitwise = 1;
  costs.operation = 1;
  OptimizationSettings settings{};
  settings.bits32Costs = costs;
  Program p(settings);
  // The first costs the same in both forms, the second gets cheaper.
  StoreFrameInst *same = p.useAny(p.bitXor(p.n, p.num(1)));
  StoreFrameInst *cheaper =
      p.useAny(p.bitXor(p.bitXor(p.n, p.num(1)), p.num(2)));
  // Both are operands of an operation that is not converted.
  p.useAny(p.add(same->getValue(), cheaper->getValue()));
  EXPECT_TRUE(p.finishAndConvert());
  EXPECT_EQ("BinaryXor(n, 1)", p.expr(same->getValue()));
  EXPECT_EQ(
      "SBitsToNumber(BXor(BXor(NumberToBits(n), 1b), 2b))",
      p.expr(cheaper->getValue()));
}

/// Build a loop with an operation in it, and leave it.
/// \param withPreheader whether a single block comes before the loop.
/// \param makeOperand returns the operand of the operation. It is called in the
///   loop.
void buildLoop(
    Program &p,
    bool withPreheader,
    llvh::function_ref<Value *(Program &)> makeOperand) {
  BasicBlock *loop = p.builder.createBasicBlock(p.F);
  BasicBlock *exit = p.builder.createBasicBlock(p.F);
  if (withPreheader) {
    p.builder.createBranchInst(loop);
  } else {
    BasicBlock *left = p.builder.createBasicBlock(p.F);
    BasicBlock *right = p.builder.createBasicBlock(p.F);
    p.builder.createCondBranchInst(p.cond, left, right);
    for (BasicBlock *BB : {left, right}) {
      p.builder.setInsertionBlock(BB);
      p.builder.createBranchInst(loop);
    }
  }
  p.builder.setInsertionBlock(loop);
  p.use(p.bitXor(makeOperand(p), p.num(1)));
  p.builder.createCondBranchInst(p.cond, loop, exit);
  p.builder.setInsertionBlock(exit);
}

/// What is in a loop counts eight times, unless CodeMotion can move it out.
TEST(ConvertToBits32Test, CostsInLoops) {
  // The operand comes from outside, so its conversion is moved out.
  EXPECT_EQ(kBitwise + kExact - kExact / 8, getSaving([](Program &p) {
              buildLoop(p, true, [](Program &p) { return p.i; });
            }));
  // There is no place to move it to.
  EXPECT_EQ(kBitwise, getSaving([](Program &p) {
              buildLoop(p, false, [](Program &p) { return p.i; });
            }));
  // The operand is new in each iteration.
  EXPECT_EQ(kBitwise, getSaving([](Program &p) {
              buildLoop(p, true, [](Program &p) { return p.load(p.int32); });
            }));
  // The conversion to a number outside of the loop is not needed any more.
  EXPECT_EQ(kBitwise + kExact + kExact / 8, getSaving([](Program &p) {
              Value *number = p.builder.createSBitsToNumber(p.a);
              buildLoop(p, true, [number](Program &) { return number; });
            }));
  // A phi uses its inputs in the blocks before the loop, here two.
  EXPECT_EQ(kBitwise + kExact - 2 * (kExact / 8), getSaving([](Program &p) {
              buildLoop(p, false, [](Program &p) {
                BasicBlock *loop = p.builder.getInsertionBlock();
                PhiInst *phi = p.builder.createPhiInst();
                phi->setType(p.int32);
                for (BasicBlock *before : predecessors(loop))
                  phi->addEntry(p.i, before);
                phi->addEntry(phi, loop);
                return phi;
              });
            }));
  // An operation in the loop, and one outside of it.
  EXPECT_EQ((9 * kBitwise + kExact + 8 * kExact) / 9, getSaving([](Program &p) {
              Value *outside = p.bitXor(p.i, p.num(1));
              buildLoop(p, true, [outside](Program &) { return outside; });
            }));
}

/// In a loop inside of another, a conversion can be moved out of both.
TEST(ConvertToBits32Test, CostsInNestedLoops) {
  auto getSavingInNested = [](bool fromOuterLoop) {
    return getSaving([fromOuterLoop](Program &p) {
      BasicBlock *outer = p.builder.createBasicBlock(p.F);
      BasicBlock *inner = p.builder.createBasicBlock(p.F);
      BasicBlock *latch = p.builder.createBasicBlock(p.F);
      BasicBlock *exit = p.builder.createBasicBlock(p.F);
      p.builder.createBranchInst(outer);
      p.builder.setInsertionBlock(outer);
      Value *operand = fromOuterLoop ? p.load(p.int32) : p.i;
      p.builder.createBranchInst(inner);
      p.builder.setInsertionBlock(inner);
      p.use(p.bitXor(operand, p.num(1)));
      p.builder.createCondBranchInst(p.cond, inner, latch);
      p.builder.setInsertionBlock(latch);
      p.builder.createCondBranchInst(p.cond, outer, exit);
      p.builder.setInsertionBlock(exit);
    });
  };
  EXPECT_EQ(kBitwise + kExact - kExact / 8, getSavingInNested(false));
  EXPECT_EQ(kBitwise, getSavingInNested(true));
}

/// After the pass, InstSimplify and the other passes neither undo it nor add
/// conversions to what is cheaper on numbers.
TEST(ConvertToBits32Test, InstSimplifyAfterPass) {
  for (Webs webs : {Webs::All, Webs::None}) {
    Program p(webs);
    // A loop with a phi, a bit operation, arithmetic and a comparison.
    BasicBlock *entry = p.builder.getInsertionBlock();
    BasicBlock *loop = p.builder.createBasicBlock(p.F);
    BasicBlock *exit = p.builder.createBasicBlock(p.F);
    p.builder.createBranchInst(loop);
    p.builder.setInsertionBlock(loop);
    PhiInst *phi = p.builder.createPhiInst();
    Value *next = p.bitOr(p.add(phi, p.i), p.num(0));
    phi->addEntry(p.num(1), entry);
    phi->addEntry(next, loop);
    p.use(next);
    p.builder.createCondBranchInst(p.less(next, p.j), loop, exit);
    p.builder.setInsertionBlock(exit);
    p.finish();
    p.run([](PassManager &PM) {
      PM.addTypeInference();
      PM.addConvertToBits32();
    });
    const size_t numToBits = p.find<NumberToBitsInst>().size();
    const size_t numToNumber = p.find<BitsToNumberInst>().size();
    EXPECT_EQ(webs == Webs::All ? 2u : 0u, numToBits);
    EXPECT_EQ(webs == Webs::All ? 1u : 0u, numToNumber);
    p.run([](PassManager &PM) {
      PM.addCSE();
      PM.addInstSimplify();
      PM.addDCE();
      PM.addTypeInference();
      PM.addInstSimplify();
    });
    EXPECT_EQ(numToBits, p.find<NumberToBitsInst>().size());
    EXPECT_EQ(numToNumber, p.find<BitsToNumberInst>().size());
    EXPECT_FALSE(p.convert());
  }
}

/// The pass says in the module that there are raw integers now. Without costs
/// from the backend it does nothing.
TEST(ConvertToBits32Test, ModuleHasRawIntegers) {
  for (int variant = 0; variant < 4; ++variant) {
    SCOPED_TRACE("variant " + std::to_string(variant));
    Program p(
        variant == 0       ? OptimizationSettings{}
            : variant == 1 ? settingsFor(Webs::None)
                           : settingsFor(Webs::All));
    // The members of the module are raw integers in variables.
    p.startFunction("g");
    p.M.setHasRawIntegers(false);
    Value *left = p.param(p.number);
    if (variant == 2) {
      // Nothing to convert.
      p.use(p.add(left, p.num(1)));
    } else {
      p.use(p.bitXor(left, p.num(1)));
    }
    p.builder.createReturnInst(p.builder.getLiteralUndefined());
    std::unique_ptr<Pass> pass{createConvertToBits32()};
    EXPECT_EQ(
        variant == 3, llvh::cast<FunctionPass>(pass.get())->runOnFunction(p.F));
    EXPECT_EQ(variant == 3, p.M.hasRawIntegers());
  }
}

} // namespace
