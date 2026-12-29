/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// Replace raw integers with numbers. A bits32 becomes the int32 with the same
/// bits, also in variables, stack locations and unions, and an operation on raw
/// integers becomes one on numbers that converts its result to an int32.
///
/// The types and literals of a function are changed before its instructions
/// are. So the types of all operands are those of numbers when an instruction
/// is replaced, and a phi whose type is computed again never joins raw integers
/// and numbers, which have no union.
//===----------------------------------------------------------------------===//

#include "hermes/BCGen/HBC/Passes/LowerBits32.h"

#include "hermes/IR/Analysis.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IRUtils.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/Pass.h"
#include "hermes/Optimizer/Scalar/Utils.h"

#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallVector.h"

#include <iterator>

namespace hermes {
namespace hbc {
namespace {

/// Types of numbers.
constexpr Type kInt32 = Type::createInt32();
constexpr Type kUint32 = Type::createUint32();
constexpr Type kUInt31 = Type::createUInt31();
constexpr Type kNumber = Type::createNumber();

/// Replaces the raw integers of one function.
class LowerBits32 {
  /// The function.
  Function *const F_;
  /// Inserts the new instructions.
  IRBuilder builder_;
  /// The types of the module.
  TypeContext &typeCtx_;
  /// The conversions to int32 that were added.
  llvh::SmallVector<AsInt32Inst *, 16> conversions_{};

 public:
  explicit LowerBits32(Function *F)
      : F_(F), builder_(F), typeCtx_(builder_.getTypeContext()) {}

  /// Replace the raw integers of the function. The types of the variables must
  /// have been changed before.
  void run() {
    // The order below only contains the blocks that are reachable.
    deleteUnreachableBasicBlocks(F_);

    // Conversions of unions with a number, which split their block, and the
    // other instructions to replace.
    llvh::SmallVector<Instruction *, 16> unionConversions;
    llvh::SmallVector<Instruction *, 16> rawInsts;
    auto PO = postOrderAnalysis(F_);
    for (BasicBlock *BB : llvh::reverse(PO)) {
      for (Instruction &I : *BB) {
        changeTypes(&I);
        if (isRaw(&I))
          (splitsBlock(&I) ? unionConversions : rawInsts).push_back(&I);
      }
    }

    // A split moves the rest of the block. Starting with the last one, no
    // instruction is moved more than once.
    for (Instruction *I : llvh::reverse(unionConversions))
      replace(I);
    for (Instruction *I : rawInsts)
      replace(I);

    // The users of a conversion can all have taken its operand instead, see
    // toInteger().
    for (AsInt32Inst *conversion : conversions_) {
      if (!conversion->hasUsers())
        conversion->eraseFromParent();
    }
  }

 private:
  /// Change the literals among the operands of \p I, and its type.
  void changeTypes(Instruction *I) {
    for (unsigned i = 0, e = I->getNumOperands(); i < e; ++i) {
      auto *literal = llvh::dyn_cast<LiteralBits32>(I->getOperand(i));
      if (!literal)
        continue;
      const uint32_t bits = literal->getData();
      double number = static_cast<int32_t>(bits);
      // This one reads both operands as unsigned.
      if (I->getKind() == ValueKind::UModInstKind)
        number = bits;
      // For a phi, this does not compute the type again, which is not possible
      // while other operands are still raw integers.
      I->setOperand(builder_.getLiteralNumber(number), i);
    }

    if (auto *cast = llvh::dyn_cast<CheckedTypeCastInst>(I)) {
      // A cast tests whether the value is a number. The type of its result also
      // says that it is an int32, which cannot be tested.
      Type specified = cast->getSpecifiedType()->getData();
      if (typeCtx_.canBeBits32(specified)) {
        cast->setOperand(
            builder_.getLiteralIRType(
                typeCtx_.bits32ToNumber(specified, kNumber)),
            CheckedTypeCastInst::SpecifiedTypeIdx);
      }
    }

    if (typeCtx_.canBeBits32(I->getType()))
      I->setType(typeCtx_.bits32ToNumber(I->getType(), kInt32));
  }

  /// \return whether \p I has to be replaced.
  bool isRaw(Instruction *I) const {
    // TypeInference uses this type again, and it cannot be changed.
    if (auto *narrow = llvh::dyn_cast<UnionNarrowTrustedInst>(I))
      return typeCtx_.canBeBits32(narrow->getSavedResultType());
    return llvh::isa<NumberToBitsInst>(I) || llvh::isa<BitsToNumberInst>(I) ||
        llvh::isa<BitsBinaryInst>(I) || llvh::isa<BitsCompareInst>(I);
  }

  /// \return whether every number in \p type is a \p numberType. There can be
  ///   none, in code that is never reached.
  bool numbersFit(Type type, Type numberType) {
    return typeCtx_.isSubsetOf(typeCtx_.intersectTy(type, kNumber), numberType);
  }

  /// \return whether lowerConversion() splits the block of \p I, whose operands
  ///   have the types of numbers already.
  bool splitsBlock(Instruction *I) {
    const bool toBits = I->getKind() == ValueKind::NumberToBitsInstKind;
    if (!toBits && I->getKind() != ValueKind::UBitsToNumberInstKind)
      return false;
    Type type = I->getOperand(0)->getType();
    return !type.isNumberType() && !numbersFit(type, toBits ? kInt32 : kUint32);
  }

  /// Replace \p I, for which isRaw() is true.
  void replace(Instruction *I) {
    builder_.setInsertionPoint(I);
    builder_.setLocation(I->getLocation());
    Value *number = lower(I);
    I->replaceAllUsesWith(narrowForUsers(builder_, I, number));
    I->eraseFromParent();
  }

  /// \return a value on numbers that can replace \p I. New instructions are
  ///   inserted before \p I. The type of the result can be one that is not
  ///   within that of \p I.
  Value *lower(Instruction *I) {
    if (auto *binary = llvh::dyn_cast<BitsBinaryInst>(I))
      return lowerBinary(binary);
    if (auto *compare = llvh::dyn_cast<BitsCompareInst>(I)) {
      return isBranchOnNumber(compare) ? compare->getLeft()
                                       : lowerCompare(compare);
    }
    Value *value = I->getOperand(0);
    switch (I->getKind()) {
      case ValueKind::NumberToBitsInstKind:
        return lowerConversion(I, value, kInt32);
      case ValueKind::SBitsToNumberInstKind:
        return value;
      case ValueKind::UBitsToNumberInstKind:
        return lowerConversion(I, value, kUint32);
      case ValueKind::UnionNarrowTrustedInstKind: {
        auto *narrow = llvh::cast<UnionNarrowTrustedInst>(I);
        auto *res = builder_.createUnionNarrowTrustedInst(
            value,
            typeCtx_.bits32ToNumber(narrow->getSavedResultType(), kInt32));
        res->setType(narrow->getType());
        return res;
      }
      default:
        llvm_unreachable("not an instruction for raw integers");
    }
  }

  /// \return the result of ToInt32 or ToUint32 for \p number, a number, with as
  ///   few conversions as possible: no other pass removes them.
  /// \param type int32 or uint32.
  Value *toInteger(Value *number, Type type) {
    for (;;) {
      // The integer types do not contain -0, so the conversion of such a value
      // is the value itself.
      if (typeCtx_.isSubsetOf(number->getType(), type))
        return number;
      // Both conversions keep the low 32 bits, so the first of two makes no
      // difference, except if it converts something else than a number.
      if (!llvh::isa<AsInt32Inst>(number) && !llvh::isa<AsUint32Inst>(number))
        break;
      Value *operand = llvh::cast<Instruction>(number)->getOperand(0);
      if (!operand->getType().isNumberType())
        break;
      number = operand;
    }
    if (type == kInt32) {
      auto *conversion = builder_.createAsInt32Inst(number);
      conversions_.push_back(conversion);
      return conversion;
    }
    if (auto *literal = llvh::dyn_cast<LiteralNumber>(number))
      return builder_.getLiteralNumber(literal->truncateToUInt32());
    return builder_.createAsUint32Inst(number);
  }

  /// Convert the operand \p value of \p I, a conversion, by toInteger() if it
  /// is a number. It was a union with either numbers or raw integers, so every
  /// number in it now is one that \p I converts.
  ///
  /// If \p value can also be something else, this splits the block before \p I,
  /// except if no number in it needs a conversion.
  /// \param numberType int32 or uint32.
  /// \return the result, or \p value if it is something else.
  Value *lowerConversion(Instruction *I, Value *value, Type numberType) {
    Type type = value->getType();
    if (type.isNumberType())
      return toInteger(value, numberType);
    if (numbersFit(type, numberType))
      return value;

    BasicBlock *BB = I->getParent();
    BasicBlock *next = splitBasicBlock(BB, I->getIterator());
    // A block that starts a try has to stay before those in the try, because
    // LowerGeneratorFunction, which can come later, relies on that order.
    auto &blocks = F_->getBasicBlockList();
    blocks.splice(std::next(BB->getIterator()), blocks, next->getIterator());
    BasicBlock *numberBB = builder_.createBasicBlock(F_);
    BasicBlock *otherBB = builder_.createBasicBlock(F_);

    builder_.setInsertionBlock(BB);
    auto *isNumber = builder_.createTypeOfIsInst(
        value,
        builder_.getLiteralTypeOfIsTypes(TypeOfIsTypes{}.withNumber(true)));
    builder_.createCondBranchInst(isNumber, numberBB, otherBB);

    builder_.setInsertionBlock(numberBB);
    Value *number = toInteger(
        builder_.createUnionNarrowTrustedInst(
            value, typeCtx_.intersectTy(type, kNumber)),
        numberType);
    builder_.createBranchInst(next);

    builder_.setInsertionBlock(otherBB);
    Value *other = builder_.createUnionNarrowTrustedInst(
        value, typeCtx_.subtractTy(type, kNumber));
    builder_.createBranchInst(next);

    builder_.setInsertionPoint(I);
    return builder_.createPhiInst({number, other}, {numberBB, otherBB});
  }

  /// \return the result of the JS operator \p kind for the numbers \p left and
  ///   \p right.
  /// \param type the type of the result.
  Value *createOperator(ValueKind kind, Value *left, Value *right, Type type) {
    auto *res = builder_.createBinaryOperatorInst(left, right, kind);
    res->setType(type);
    return res;
  }

  /// \return the int32 with the bits of the result of \p I.
  Value *lowerBinary(BitsBinaryInst *I) {
    Value *left = I->getLeft();
    Value *right = I->getRight();
    switch (I->getKind()) {
      case ValueKind::BAddInstKind:
        return toInteger(
            builder_.createFBinaryMathInst(
                ValueKind::FAddInstKind, left, right),
            kInt32);
      case ValueKind::BSubInstKind:
        return toInteger(
            builder_.createFBinaryMathInst(
                ValueKind::FSubtractInstKind, left, right),
            kInt32);
      case ValueKind::BMulInstKind:
        // A double cannot hold every product of two int32.
        return builder_.createImulInst(left, right);
      case ValueKind::BAndInstKind: {
        // The highest bit of the result is 0 if it is 0 in one operand.
        const bool isPositive = typeCtx_.isSubsetOf(left->getType(), kUInt31) ||
            typeCtx_.isSubsetOf(right->getType(), kUInt31);
        return createOperator(
            ValueKind::BinaryAndInstKind,
            left,
            right,
            isPositive ? kUInt31 : kInt32);
      }
      case ValueKind::BOrInstKind:
        return createOperator(ValueKind::BinaryOrInstKind, left, right, kInt32);
      case ValueKind::BXorInstKind:
        return createOperator(
            ValueKind::BinaryXorInstKind, left, right, kInt32);
      case ValueKind::BShlInstKind:
        return createOperator(
            ValueKind::BinaryLeftShiftInstKind, left, right, kInt32);
      case ValueKind::SShrInstKind:
        return createOperator(
            ValueKind::BinaryRightShiftInstKind, left, right, kInt32);
      case ValueKind::UShrInstKind: {
        // The highest bit of the result is 0 if at least one is shifted out.
        // Then it is an int32 without a conversion.
        auto *count = llvh::dyn_cast<LiteralNumber>(right);
        const bool isPositive = count && count->truncateToUInt32() % 32 != 0;
        return toInteger(
            createOperator(
                ValueKind::BinaryUnsignedRightShiftInstKind,
                left,
                right,
                isPositive ? kUInt31 : kUint32),
            kInt32);
      }
      case ValueKind::UModInstKind:
        return toInteger(
            builder_.createFBinaryMathInst(
                ValueKind::FModuloInstKind, toInteger(left, kUint32), right),
            kInt32);
      default:
        llvm_unreachable("invalid BitsBinaryInst");
    }
  }

  /// \return whether \p I is `x !== 0`, and only the branch directly after it
  ///   uses it. That can test the number itself.
  bool isBranchOnNumber(BitsCompareInst *I) {
    return I->getKind() == ValueKind::BNeqInstKind &&
        I->getRight() == builder_.getLiteralPositiveZero() && I->hasOneUser() &&
        *I->users_begin() == I->getNextNode() &&
        llvh::isa<CondBranchInst>(I->getNextNode());
  }

  /// \return the result of \p I, a comparison, for the operands as numbers.
  Value *lowerCompare(BitsCompareInst *I) {
    const ValueKind kind = I->getKind();
    Value *left = I->getLeft();
    Value *right = I->getRight();
    if (kind == ValueKind::ULessInstKind ||
        kind == ValueKind::ULessEqInstKind) {
      left = toInteger(left, kUint32);
      right = toInteger(right, kUint32);
    }
    switch (kind) {
      case ValueKind::BEqInstKind:
        return builder_.createFCompareInst(
            ValueKind::FEqualInstKind, left, right);
      case ValueKind::BNeqInstKind:
        return builder_.createFCompareInst(
            ValueKind::FNotEqualInstKind, left, right);
      case ValueKind::SLessInstKind:
      case ValueKind::ULessInstKind:
        return builder_.createFCompareInst(
            ValueKind::FLessThanInstKind, left, right);
      case ValueKind::SLessEqInstKind:
      case ValueKind::ULessEqInstKind:
        return builder_.createFCompareInst(
            ValueKind::FLessThanOrEqualInstKind, left, right);
      default:
        llvm_unreachable("invalid BitsCompareInst");
    }
  }
};

} // namespace

Pass *createLowerBits32() {
  class ThisPass : public ModulePass {
   public:
    explicit ThisPass() : ModulePass("LowerBits32") {}

    bool runOnModule(Module *M) override {
      if (!M->hasRawIntegers())
        return false;

      // The type of a variable is also that of its loads in all functions.
      TypeContext &typeCtx = M->getTypeContext();
      for (VariableScope &scope : M->getVariableScopes()) {
        for (Variable *var : scope.getVariables()) {
          var->setType(typeCtx.bits32ToNumber(var->getType(), kInt32));
        }
      }
      for (Function &F : *M)
        LowerBits32(&F).run();

      // The verifier reports every raw integer that is left.
      M->setHasRawIntegers(false);
      return true;
    }
  };
  return new ThisPass();
}

} // namespace hbc
} // namespace hermes
