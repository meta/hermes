/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of the integer number types of the IR: uint31, int32 and uint32.

#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/PassManager.h"

#include "gtest/gtest.h"

#include "llvh/ADT/Optional.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/raw_ostream.h"

#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace hermes;

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kTwo31 = 2147483648.0;
constexpr double kTwo32 = 4294967296.0;

/// The values on both sides of each boundary of an integer type, and some
/// others that make an operator leave its operands' types.
const double kValues[] = {
    0.0,
    -0.0,
    1,
    -1,
    2,
    -2,
    7,
    0.5,
    -0.5,
    5.5,
    kTwo31 - 1,
    kTwo31,
    -kTwo31,
    -kTwo31 - 1,
    kTwo32 - 1,
    kTwo32,
    1099511627776.0,
    kNaN,
    kInf,
    -kInf,
};

/// Print \p t for a failure message.
std::string typeStr(const TypeContext &tc, Type t) {
  std::string s;
  llvh::raw_string_ostream os(s);
  os << tc.fmt(t);
  return os.str();
}

/// \return the types that contain only numbers.
std::vector<Type> numberTypes(TypeContext &tc) {
  return {
      Type::createUInt31(),
      Type::createInt32(),
      Type::createUint32(),
      tc.unionTy(Type::createInt32(), Type::createUint32()),
      Type::createNumber()};
}

/// \return whether \p v is an integer in [\p min, \p max] and not -0.
bool isIntegerIn(double v, double min, double max) {
  return v >= min && v <= max && std::trunc(v) == v &&
      !(v == 0 && std::signbit(v));
}

/// \return whether the number \p v is in \p t. The definitions of the integer
///   types are written out, so that they do not depend on the compiler's.
bool contains(TypeContext &tc, Type t, double v) {
  for (Type arm : tc.arms(t)) {
    switch (tc.getKind(arm)) {
      case TypeKind::Number:
        return true;
      case TypeKind::Int32:
        if (isIntegerIn(v, -kTwo31, kTwo31 - 1))
          return true;
        break;
      case TypeKind::Uint32:
        if (isIntegerIn(v, 0, kTwo32 - 1))
          return true;
        break;
      case TypeKind::UInt31:
        if (isIntegerIn(v, 0, kTwo31 - 1))
          return true;
        break;
      default:
        break;
    }
  }
  return false;
}

/// ToUint32 of ECMA-262.
uint32_t toUint32(double v) {
  if (!std::isfinite(v))
    return 0;
  double m = std::fmod(std::trunc(v), kTwo32);
  return (uint32_t)(m < 0 ? m + kTwo32 : m);
}

/// ToInt32 of ECMA-262.
int32_t toInt32(double v) {
  double m = toUint32(v);
  return (int32_t)(m >= kTwo31 ? m - kTwo32 : m);
}

/// \return the result of an instruction of kind \p kind by the definitions of
///   ECMA-262, or None if there is no case for it here.
/// \param l the value of the first operand, a number.
/// \param r the value of the second operand, if the instruction has two.
llvh::Optional<double> evaluate(ValueKind kind, double l, double r) {
  switch (kind) {
    case ValueKind::BinaryLeftShiftInstKind:
      return toInt32((double)toUint32(l) * std::exp2(toUint32(r) % 32));
    case ValueKind::BinaryRightShiftInstKind:
      return std::floor((double)toInt32(l) / std::exp2(toUint32(r) % 32));
    case ValueKind::BinaryUnsignedRightShiftInstKind:
      return std::floor((double)toUint32(l) / std::exp2(toUint32(r) % 32));
    case ValueKind::BinaryAddInstKind:
      return l + r;
    case ValueKind::BinarySubtractInstKind:
      return l - r;
    case ValueKind::BinaryMultiplyInstKind:
      return l * r;
    case ValueKind::BinaryDivideInstKind:
      return l / r;
    case ValueKind::BinaryModuloInstKind:
    case ValueKind::FModuloInstKind:
      return std::fmod(l, r);
    case ValueKind::BinaryExponentiationInstKind:
      // C returns 1 for these.
      if (std::isnan(r) || (std::fabs(l) == 1 && std::isinf(r)))
        return kNaN;
      return std::pow(l, r);
    case ValueKind::BinaryOrInstKind:
      return toInt32(toUint32(l) | toUint32(r));
    case ValueKind::BinaryXorInstKind:
      return toInt32(toUint32(l) ^ toUint32(r));
    case ValueKind::BinaryAndInstKind:
      return toInt32(toUint32(l) & toUint32(r));
    case ValueKind::ImulInstKind:
      return toInt32((double)(uint32_t)(toUint32(l) * toUint32(r)));
    case ValueKind::UnaryMinusInstKind:
      return -l;
    case ValueKind::UnaryTildeInstKind:
      return -(double)toInt32(l) - 1;
    case ValueKind::UnaryIncInstKind:
      return l + 1;
    case ValueKind::UnaryDecInstKind:
      return l - 1;
    case ValueKind::AsNumberInstKind:
    case ValueKind::AsNumericInstKind:
      return l;
    case ValueKind::AsInt32InstKind:
      return toInt32(l);
    case ValueKind::AsUint32InstKind:
      return toUint32(l);
    default:
      return llvh::None;
  }
}

/// \return whether an operator of kind \p kind never returns a number.
bool returnsNoNumber(ValueKind kind) {
  switch (kind) {
    case ValueKind::BinaryEqualInstKind:
    case ValueKind::BinaryNotEqualInstKind:
    case ValueKind::BinaryStrictlyEqualInstKind:
    case ValueKind::BinaryStrictlyNotEqualInstKind:
    case ValueKind::BinaryLessThanInstKind:
    case ValueKind::BinaryLessThanOrEqualInstKind:
    case ValueKind::BinaryGreaterThanInstKind:
    case ValueKind::BinaryGreaterThanOrEqualInstKind:
    case ValueKind::BinaryInInstKind:
    case ValueKind::BinaryPrivateInInstKind:
    case ValueKind::BinaryInstanceOfInstKind:
    case ValueKind::UnaryBangInstKind:
    case ValueKind::UnaryVoidInstKind:
      return true;
    default:
      return false;
  }
}

/// A module with functions of the form `return x OP y`, where x and y have
/// given types.
class ProducerModule {
  /// The context of the module.
  std::shared_ptr<Context> context_ = std::make_shared<Context>();

 public:
  /// The module.
  Module M{context_};
  /// Adds instructions to the current function.
  IRBuilder builder{&M};

  /// Start a function whose instructions can use the result of param().
  void startFunction() {
    // Its callers are not known, so inference lets each parameter keep the type
    // it has.
    F_ = builder.createFunction(
        "f", Function::DefinitionKind::ES5Function, true);
    builder.setInsertionBlock(builder.createBasicBlock(F_));
  }

  /// \return a value of type \p t in the current function.
  Value *param(Type t) {
    auto *P = builder.createJSDynamicParam(F_, "p");
    P->setType(t);
    return builder.createLoadParamInst(P);
  }

  /// Add an instruction of kind \p kind to the current function. \p r is not
  /// used if it has one operand.
  Instruction *create(ValueKind kind, Value *l, Value *r) {
    if (HERMES_IR_KIND_IN_CLASS(kind, BinaryOperatorInst))
      return builder.createBinaryOperatorInst(l, r, kind);
    if (HERMES_IR_KIND_IN_CLASS(kind, UnaryOperatorInst))
      return builder.createUnaryOperatorInst(l, kind);
    if (HERMES_IR_KIND_IN_CLASS(kind, FBinaryMathInst))
      return builder.createFBinaryMathInst(kind, l, r);
    switch (kind) {
      case ValueKind::ImulInstKind:
        return builder.createImulInst(l, r);
      case ValueKind::AsNumberInstKind:
        return builder.createAsNumberInst(l);
      case ValueKind::AsNumericInstKind:
        return builder.createAsNumericInst(l);
      case ValueKind::AsInt32InstKind:
        return builder.createAsInt32Inst(l);
      case ValueKind::AsUint32InstKind:
        return builder.createAsUint32Inst(l);
      default:
        llvm_unreachable("instruction not supported by this test");
    }
  }

  /// Run type inference on the module.
  void inferTypes() {
    PassManager PM("IntegerTypesTest");
    PM.addTypeInference();
    PM.run(&M);
  }

 private:
  /// The current function.
  Function *F_ = nullptr;
};

TEST(IntegerTypesTest, Literals) {
  const Type uint31 = Type::createUInt31();
  const Type int32 = Type::createInt32();
  const Type uint32 = Type::createUint32();
  const Type number = Type::createNumber();
  const std::pair<double, Type> cases[] = {
      {0.0, uint31},
      {-0.0, number},
      {1, uint31},
      {-1, int32},
      {2147483647, uint31},
      {2147483648, uint32},
      {-2147483648.0, int32},
      {-2147483649.0, number},
      {4294967295, uint32},
      {4294967296, number},
      {0.5, number},
      {kNaN, number},
      {kInf, number},
      {-kInf, number},
  };

  ProducerModule PM;
  for (auto [value, type] : cases) {
    Type actual = PM.builder.getLiteralNumber(value)->getType();
    EXPECT_EQ(actual, type)
        << value << " has type " << typeStr(PM.M.getTypeContext(), actual);
  }
}

/// The type inferred for each instruction that returns a number must contain
/// its result, whatever the types of the operands say about their values.
TEST(IntegerTypesTest, ProducersContainTheirResults) {
  llvh::SmallVector<ValueKind, 32> kinds{
      ValueKind::FModuloInstKind,
      ValueKind::ImulInstKind,
      ValueKind::AsNumberInstKind,
      ValueKind::AsNumericInstKind,
      ValueKind::AsInt32InstKind,
      ValueKind::AsUint32InstKind};
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BinaryOperatorInst); ++i)
    kinds.push_back(HERMES_IR_OFFSET_TO_KIND(BinaryOperatorInst, i));
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(UnaryOperatorInst); ++i)
    kinds.push_back(HERMES_IR_OFFSET_TO_KIND(UnaryOperatorInst, i));

  /// An instruction and the operands it was created with.
  struct Case {
    Instruction *inst;
    Type leftType;
    Type rightType;
    /// The value of the right operand if it is a literal.
    llvh::Optional<double> rightLiteral;
  };
  std::vector<Case> cases{};

  ProducerModule PM;
  TypeContext &tc = PM.M.getTypeContext();
  for (ValueKind kind : kinds) {
    if (returnsNoNumber(kind))
      continue;
    for (Type leftType : numberTypes(tc)) {
      for (Type rightType : numberTypes(tc)) {
        PM.startFunction();
        Value *left = PM.param(leftType);
        Value *right = PM.param(rightType);
        cases.push_back(
            {PM.create(kind, left, right), leftType, rightType, llvh::None});
        PM.builder.createReturnInst(cases.back().inst);
      }
      for (double value : kValues) {
        PM.startFunction();
        Value *left = PM.param(leftType);
        Value *right = PM.builder.getLiteralNumber(value);
        cases.push_back(
            {PM.create(kind, left, right), leftType, right->getType(), value});
        PM.builder.createReturnInst(cases.back().inst);
      }
    }
  }
  PM.inferTypes();

  for (const Case &c : cases) {
    ASSERT_EQ(c.inst->getOperand(0)->getType(), c.leftType)
        << "inference changed the type of the operand";
    const Type type = c.inst->getType();
    EXPECT_TRUE(type.isNumberType())
        << c.inst->getName().str() << " has type " << typeStr(tc, type);
    for (double l : kValues) {
      if (!contains(tc, c.leftType, l))
        continue;
      for (double r : kValues) {
        if (c.rightLiteral) {
          // Take each literal once. There are two zeros, and NaN != NaN.
          if (llvh::DoubleToBits(r) != llvh::DoubleToBits(*c.rightLiteral))
            continue;
        }
        if (!contains(tc, c.rightType, r))
          continue;
        llvh::Optional<double> result = evaluate(c.inst->getKind(), l, r);
        ASSERT_TRUE(result.hasValue())
            << "no result known for " << c.inst->getName().str();
        EXPECT_TRUE(contains(tc, type, *result))
            << c.inst->getName().str() << " of " << l << ": "
            << typeStr(tc, c.leftType) << " and " << r << ": "
            << typeStr(tc, c.rightType) << " is " << *result
            << ", but has type " << typeStr(tc, type);
      }
    }
  }
}

/// The exact type of `%`, for both of its forms.
TEST(IntegerTypesTest, Modulo) {
  ProducerModule PM;
  TypeContext &tc = PM.M.getTypeContext();
  const Type uint31 = Type::createUInt31();
  const Type int32 = Type::createInt32();
  const Type uint32 = Type::createUint32();
  const Type number = Type::createNumber();

  /// The expected type for a divisor, by the type of the dividend. It is number
  /// for the other three types of dividend.
  struct Case {
    double divisor;
    Type forUInt31;
    Type forUint32;
  };
  const Case cases[] = {
      {16, uint31, uint31},
      {-16, uint31, uint31},
      {2147483648.0, uint31, uint31},
      {-2147483648.0, uint31, uint31},
      {2147483649.0, uint31, uint32},
      {-2147483649.0, uint31, uint32},
      {1099511627776.0, uint31, uint32},
      {0.0, number, number},
      {-0.0, number, number},
      {2.5, number, number},
      {kNaN, number, number},
      {kInf, number, number},
      {-kInf, number, number},
  };

  /// Instructions with their expected type.
  std::vector<std::pair<Instruction *, Type>> expected{};
  /// Add `x % divisor` in both forms, where x has type \p dividendTy.
  auto add = [&](Type dividendTy, Value *divisor, Type type) {
    Value *dividend = PM.param(dividendTy);
    expected.emplace_back(
        PM.create(ValueKind::BinaryModuloInstKind, dividend, divisor), type);
    Instruction *mod = PM.create(ValueKind::FModuloInstKind, dividend, divisor);
    // The constructor gives it this type already.
    EXPECT_EQ(mod->getType(), type)
        << "new FModuloInst of " << typeStr(tc, dividendTy);
    expected.emplace_back(mod, type);
    // Inference narrows an FModuloInst that was created before the type of its
    // dividend was known.
    Instruction *wideMod =
        PM.create(ValueKind::FModuloInstKind, dividend, divisor);
    wideMod->setType(number);
    expected.emplace_back(wideMod, type);
  };

  PM.startFunction();
  for (const Case &c : cases) {
    Value *divisor = PM.builder.getLiteralNumber(c.divisor);
    add(uint31, divisor, c.forUInt31);
    add(uint32, divisor, c.forUint32);
    add(int32, divisor, number);
    add(tc.unionTy(int32, uint32), divisor, number);
    add(number, divisor, number);
  }
  // A divisor that is not a literal can be zero.
  for (Type dividendTy : numberTypes(tc)) {
    for (Type divisorTy : numberTypes(tc))
      add(dividendTy, PM.param(divisorTy), number);
  }
  PM.builder.createReturnInst(PM.builder.getLiteralUndefined());
  PM.inferTypes();

  for (auto [inst, type] : expected) {
    std::string divisor = "a variable";
    if (auto *L = llvh::dyn_cast<LiteralNumber>(inst->getOperand(1)))
      divisor = std::to_string(L->getValue());
    EXPECT_EQ(inst->getType(), type)
        << inst->getName().str() << " of "
        << typeStr(tc, inst->getOperand(0)->getType()) << " and " << divisor
        << " has type " << typeStr(tc, inst->getType());
  }
}

/// Two FModuloInsts with the same operands are the same instruction, even if
/// one of them has not been narrowed. The one that is left has the smaller
/// type, on which the users of the other one can rely.
TEST(IntegerTypesTest, IdenticalModulosInCSE) {
  for (bool narrowFirst : {true, false}) {
    ProducerModule PM;
    IRBuilder &builder = PM.builder;
    PM.startFunction();
    Value *dividend = PM.param(Type::createUint32());
    Value *divisor = builder.getLiteralNumber(16);
    auto *first = PM.create(ValueKind::FModuloInstKind, dividend, divisor);
    auto *second = PM.create(ValueKind::FModuloInstKind, dividend, divisor);
    ASSERT_EQ(first->getType(), Type::createUInt31());
    (narrowFirst ? second : first)->setType(Type::createNumber());
    auto *sum =
        builder.createFBinaryMathInst(ValueKind::FAddInstKind, first, second);
    builder.createReturnInst(sum);

    PassManager passes("IntegerTypesTest");
    passes.addCSE();
    passes.run(&PM.M);

    EXPECT_EQ(sum->getLeft(), first) << "narrowFirst = " << narrowFirst;
    EXPECT_EQ(sum->getRight(), first) << "narrowFirst = " << narrowFirst;
    EXPECT_EQ(first->getType(), Type::createUInt31())
        << "narrowFirst = " << narrowFirst;
  }
}

/// As IdenticalModulosInCSE, when the two are on both sides of a branch and one
/// is hoisted in place of both.
TEST(IntegerTypesTest, IdenticalModulosInCodeMotion) {
  for (bool narrowTrueSide : {true, false}) {
    ProducerModule PM;
    IRBuilder &builder = PM.builder;
    PM.startFunction();
    BasicBlock *entry = builder.getInsertionBlock();
    Value *condition = PM.param(Type::createBoolean());
    Value *dividend = PM.param(Type::createUint32());
    Value *divisor = builder.getLiteralNumber(16);
    BasicBlock *trueBlock = builder.createBasicBlock(entry->getParent());
    BasicBlock *falseBlock = builder.createBasicBlock(entry->getParent());
    builder.createCondBranchInst(condition, trueBlock, falseBlock);

    ReturnInst *returns[2];
    BasicBlock *blocks[] = {trueBlock, falseBlock};
    for (int i = 0; i < 2; ++i) {
      builder.setInsertionBlock(blocks[i]);
      auto *mod = PM.create(ValueKind::FModuloInstKind, dividend, divisor);
      ASSERT_EQ(mod->getType(), Type::createUInt31());
      if (narrowTrueSide != (i == 0))
        mod->setType(Type::createNumber());
      returns[i] = builder.createReturnInst(mod);
    }

    PassManager passes("IntegerTypesTest");
    passes.addCodeMotion();
    passes.run(&PM.M);

    Value *mod = returns[0]->getValue();
    EXPECT_EQ(returns[1]->getValue(), mod)
        << "narrowTrueSide = " << narrowTrueSide;
    ASSERT_TRUE(llvh::isa<Instruction>(mod));
    EXPECT_EQ(llvh::cast<Instruction>(mod)->getParent(), entry)
        << "narrowTrueSide = " << narrowTrueSide;
    EXPECT_EQ(mod->getType(), Type::createUInt31())
        << "narrowTrueSide = " << narrowTrueSide;
  }
}

/// Types that differ in more than numbers keep two instructions apart. Each of
/// these is only true where the instruction is.
TEST(IntegerTypesTest, DifferentNarrowsInCSE) {
  ProducerModule PM;
  TypeContext &tc = PM.M.getTypeContext();
  IRBuilder &builder = PM.builder;
  PM.startFunction();
  Value *value = PM.param(Type::createAnyType());
  auto *first = builder.createUnionNarrowTrustedInst(
      value, tc.unionTy(Type::createNumber(), Type::createString()));
  auto *second = builder.createUnionNarrowTrustedInst(
      value, tc.unionTy(Type::createUndefined(), Type::createNumber()));
  auto *sum = builder.createBinaryOperatorInst(
      first, second, ValueKind::BinaryAddInstKind);
  builder.createReturnInst(sum);

  PassManager passes("IntegerTypesTest");
  passes.addCSE();
  passes.run(&PM.M);

  EXPECT_EQ(sum->getLeftHandSide(), first);
  EXPECT_EQ(sum->getRightHandSide(), second);
}

/// A conversion of a number is its operand if the type of the operand has only
/// integers that the conversion returns unchanged.
TEST(IntegerTypesTest, SimplifyConversions) {
  ProducerModule PM;
  TypeContext &tc = PM.M.getTypeContext();
  IRBuilder &builder = PM.builder;
  const Type uint31 = Type::createUInt31();
  const Type int32 = Type::createInt32();
  const Type uint32 = Type::createUint32();

  /// A function that returns a conversion, and whether its result must be the
  /// operand.
  struct Case {
    ValueKind kind;
    Value *operand;
    ReturnInst *ret;
    bool isOperand;
  };
  std::vector<Case> cases{};
  for (ValueKind kind :
       {ValueKind::AsInt32InstKind, ValueKind::AsUint32InstKind}) {
    for (Type type : numberTypes(tc)) {
      PM.startFunction();
      Value *operand = PM.param(type);
      Instruction *conversion = PM.create(kind, operand, nullptr);
      bool isOperand = type == uint31 ||
          type == (kind == ValueKind::AsInt32InstKind ? int32 : uint32);
      cases.push_back(
          {kind, operand, builder.createReturnInst(conversion), isOperand});
    }
  }

  PassManager passes("IntegerTypesTest");
  passes.addInstSimplify();
  passes.run(&PM.M);

  for (const Case &c : cases) {
    Value *result = c.ret->getValue();
    std::string operandType = typeStr(tc, c.operand->getType());
    if (c.isOperand) {
      EXPECT_EQ(result, c.operand) << "conversion of " << operandType;
    } else {
      EXPECT_EQ(result->getKind(), c.kind) << "conversion of " << operandType;
    }
  }
}

/// An integer is equal to itself. Any other number can be NaN, which is not.
TEST(IntegerTypesTest, CompareWithItself) {
  ProducerModule PM;
  TypeContext &tc = PM.M.getTypeContext();
  IRBuilder &builder = PM.builder;
  const Type number = Type::createNumber();

  /// A comparison and its result for two equal numbers.
  struct Comparison {
    ValueKind kind;
    bool result;
  };
  const Comparison typed[] = {
      {ValueKind::FEqualInstKind, true},
      {ValueKind::FNotEqualInstKind, false},
      {ValueKind::FLessThanInstKind, false},
      {ValueKind::FLessThanOrEqualInstKind, true},
      {ValueKind::FGreaterThanInstKind, false},
      {ValueKind::FGreaterThanOrEqualInstKind, true}};
  const Comparison generic[] = {
      {ValueKind::BinaryStrictlyEqualInstKind, true},
      {ValueKind::BinaryStrictlyNotEqualInstKind, false},
      {ValueKind::BinaryEqualInstKind, true},
      {ValueKind::BinaryNotEqualInstKind, false},
      {ValueKind::BinaryLessThanInstKind, false},
      {ValueKind::BinaryLessThanOrEqualInstKind, true},
      {ValueKind::BinaryGreaterThanInstKind, false},
      {ValueKind::BinaryGreaterThanOrEqualInstKind, true}};

  /// A function that returns a comparison of a parameter with itself, or with
  /// another one of the same type.
  struct Case {
    Comparison comparison;
    Type type;
    bool withItself;
    ReturnInst *ret;
  };
  std::vector<Case> cases{};
  for (bool withItself : {true, false}) {
    for (Type type : numberTypes(tc)) {
      for (const Comparison &c : typed) {
        PM.startFunction();
        Value *x = PM.param(type);
        Value *y = withItself ? x : PM.param(type);
        cases.push_back(
            {c,
             type,
             withItself,
             builder.createReturnInst(
                 builder.createFCompareInst(c.kind, x, y))});
      }
      // The number is only a part of the type.
      Type orString = tc.unionTy(type, Type::createString());
      for (const Comparison &c : generic) {
        PM.startFunction();
        Value *x = PM.param(orString);
        Value *y = withItself ? x : PM.param(orString);
        cases.push_back(
            {c,
             orString,
             withItself,
             builder.createReturnInst(
                 builder.createBinaryOperatorInst(x, y, c.kind))});
      }
    }
  }

  PassManager passes("IntegerTypesTest");
  passes.addInstSimplify();
  passes.run(&PM.M);

  for (const Case &c : cases) {
    auto *result = llvh::dyn_cast<LiteralBool>(c.ret->getValue());
    const bool isInteger = !tc.isSubsetOf(number, c.type);
    EXPECT_EQ(result != nullptr, c.withItself && isInteger)
        << "comparison " << (&c - cases.data()) << " of "
        << typeStr(tc, c.type);
    if (result)
      EXPECT_EQ(result->getValue(), c.comparison.result);
  }
}

/// A conversion of a number has no side effects. Any other operand can be an
/// object, or throws.
TEST(IntegerTypesTest, SideEffectsOfConversions) {
  ProducerModule PM;
  TypeContext &tc = PM.M.getTypeContext();
  PM.startFunction();
  const Type otherTypes[] = {
      Type::createAnyType(),
      tc.unionTy(Type::createNumber(), Type::createString()),
      tc.unionTy(Type::createInt32(), Type::createUndefined()),
      Type::createNumeric(),
      Type::createBigInt(),
      Type::createObject()};
  for (ValueKind kind :
       {ValueKind::AsInt32InstKind, ValueKind::AsUint32InstKind}) {
    for (Type type : numberTypes(tc)) {
      Instruction *inst = PM.create(kind, PM.param(type), nullptr);
      EXPECT_TRUE(inst->getSideEffect().isPure())
          << inst->getName().str() << " of " << typeStr(tc, type);
      EXPECT_TRUE(inst->getSideEffect().getIdempotent())
          << inst->getName().str() << " of " << typeStr(tc, type);
    }
    for (Type type : otherTypes) {
      Instruction *inst = PM.create(kind, PM.param(type), nullptr);
      EXPECT_TRUE(inst->getSideEffect().getExecuteJS())
          << inst->getName().str() << " of " << typeStr(tc, type);
      EXPECT_TRUE(inst->getSideEffect().getThrow())
          << inst->getName().str() << " of " << typeStr(tc, type);
    }
  }
}

} // namespace
