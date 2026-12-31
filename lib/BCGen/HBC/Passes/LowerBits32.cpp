/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// Two passes, for bytecode without raw integers and for bytecode with them.
///
/// LowerBits32 replaces raw integers with numbers. A bits32 becomes the int32
/// with the same bits, also in variables, stack locations and unions, and an
/// operation on raw integers becomes one on numbers that converts its result to
/// an int32.
///
/// The types and literals of a function are changed before its instructions
/// are. So the types of all operands are those of numbers when an instruction
/// is replaced, and a phi whose type is computed again never joins raw integers
/// and numbers, which have no union.
///
/// LegalizeBits32 replaces only what has no bytecode instruction: conversions
/// of unions, comparisons whose result is a value, and the remainder. Before
/// that, it removes conversions that InstSimplify cannot remove.
//===----------------------------------------------------------------------===//

#include "hermes/BCGen/HBC/Passes/LowerBits32.h"

#include "hermes/IR/Analysis.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IRUtils.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/Pass.h"
#include "hermes/Optimizer/Scalar/Utils.h"

#include "llvh/ADT/Optional.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallPtrSet.h"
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

/// \return the kind of FCompareInst that corresponds to \p kind, a kind of
///   BitsCompareInst.
ValueKind toFCompareKind(ValueKind kind) {
  switch (kind) {
    case ValueKind::BEqInstKind:
      return ValueKind::FEqualInstKind;
    case ValueKind::BNeqInstKind:
      return ValueKind::FNotEqualInstKind;
    case ValueKind::SLessInstKind:
    case ValueKind::ULessInstKind:
      return ValueKind::FLessThanInstKind;
    case ValueKind::SLessEqInstKind:
    case ValueKind::ULessEqInstKind:
      return ValueKind::FLessThanOrEqualInstKind;
    default:
      llvm_unreachable("invalid BitsCompareInst");
  }
}

/// \return whether \p kind, a kind of BitsCompareInst, reads its operands as
///   unsigned.
bool isUnsignedCompare(ValueKind kind) {
  return kind == ValueKind::ULessInstKind || kind == ValueKind::ULessEqInstKind;
}

/// Convert only the numbers or raw integers in \p value, whose type is a union,
/// with a branch on the tag. This splits the block before \p I, the
/// conversion that is replaced.
/// \param part number, or bits32 if the numbers in the union are raw.
/// \param convert creates the conversion of a value that is no union.
/// \return the result, which is \p value if it is something else.
Value *convertPart(
    IRBuilder &builder,
    Instruction *I,
    Value *value,
    Type part,
    llvh::function_ref<Value *(Value *)> convert) {
  TypeContext &typeCtx = builder.getTypeContext();
  const Type type = value->getType();
  Function *F = I->getFunction();
  BasicBlock *BB = I->getParent();
  BasicBlock *next = splitBasicBlock(BB, I->getIterator());
  // A block that starts a try has to stay before those in the try, because
  // LowerGeneratorFunction, which can come later, relies on that order.
  auto &blocks = F->getBasicBlockList();
  blocks.splice(std::next(BB->getIterator()), blocks, next->getIterator());
  BasicBlock *numberBB = builder.createBasicBlock(F);
  BasicBlock *otherBB = builder.createBasicBlock(F);

  builder.setInsertionBlock(BB);
  auto *isNumber = builder.createTypeOfIsInst(
      value, builder.getLiteralTypeOfIsTypes(TypeOfIsTypes{}.withNumber(true)));
  builder.createCondBranchInst(isNumber, numberBB, otherBB);

  builder.setInsertionBlock(numberBB);
  Value *converted = convert(builder.createUnionNarrowTrustedInst(
      value, typeCtx.intersectTy(type, part)));
  builder.createBranchInst(next);

  builder.setInsertionBlock(otherBB);
  Value *other = builder.createUnionNarrowTrustedInst(
      value, typeCtx.subtractTy(type, part));
  builder.createBranchInst(next);

  builder.setInsertionPoint(I);
  return builder.createPhiInst({converted, other}, {numberBB, otherBB});
}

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

    return convertPart(builder_, I, value, kNumber, [&](Value *number) {
      return toInteger(number, numberType);
    });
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
    Value *left = I->getLeft();
    Value *right = I->getRight();
    if (isUnsignedCompare(I->getKind())) {
      left = toInteger(left, kUint32);
      right = toInteger(right, kUint32);
    }
    return builder_.createFCompareInst(
        toFCompareKind(I->getKind()), left, right);
  }
};

/// Replaces the operations on raw integers in one function that have no
/// bytecode instruction.
class LegalizeBits32 {
  /// The function.
  Function *const F_;
  /// Inserts the new instructions.
  IRBuilder builder_;
  /// The types of the module.
  TypeContext &typeCtx_;
  /// Computed when it is first needed. It is only used by replacePhis(), which
  /// adds no blocks.
  llvh::Optional<DominanceInfo> dominance_{};

 public:
  explicit LegalizeBits32(Function *F)
      : F_(F), builder_(F), typeCtx_(builder_.getTypeContext()) {}

  /// \return whether something was replaced.
  bool run() {
    const bool changed = replacePhis();
    llvh::SmallVector<Instruction *, 16> insts;
    for (BasicBlock &BB : *F_) {
      for (Instruction &I : BB) {
        if (!isLegal(&I))
          insts.push_back(&I);
      }
    }
    // A conversion of a union moves the rest of the block. Starting with the
    // last one, no instruction is moved more than once.
    for (Instruction *I : llvh::reverse(insts)) {
      builder_.setInsertionPoint(I);
      builder_.setLocation(I->getLocation());
      if (auto *compare = llvh::dyn_cast<BitsCompareInst>(I))
        replaceComparison(compare);
      else if (I->getKind() == ValueKind::UModInstKind)
        replaceRemainder(I);
      else
        replaceConversion(I);
    }
    return changed || !insts.empty();
  }

 private:
  /// Replace the phis of raw integers that are better phis of numbers.
  /// \return whether there is one.
  bool replacePhis() {
    llvh::SmallVector<PhiInst *, 8> phis;
    // Successors come first, because a phi that is replaced can leave another
    // one before it with nothing but a conversion.
    for (BasicBlock *BB : postOrderAnalysis(F_)) {
      for (Instruction &I : *BB) {
        if (auto *phi = llvh::dyn_cast<PhiInst>(&I))
          phis.push_back(phi);
      }
    }
    bool changed = false;
    for (PhiInst *phi : phis)
      changed |= replacePhi(phi);
    return changed;
  }

  /// Make \p phi a phi of numbers if it is only converted to a number, and all
  /// of its inputs but at most one are known as that number. An example is the
  /// result of `n < 2 ? n : f(n)`, where `n` is a parameter. So at most one
  /// conversion is added, and only if the number is needed in the block of the
  /// phi. Otherwise CodeMotion can move the conversion that is there out of a
  /// loop, or to the only path that needs it, but not the new one.
  ///
  /// InstSimplify does the reverse, so it cannot run after this.
  /// \return whether \p phi was replaced.
  bool replacePhi(PhiInst *phi) {
    if (!phi->getType().isBits32Type() || !phi->hasUsers())
      return false;
    const ValueKind kind = (*phi->users_begin())->getKind();
    if (!llvh::all_of(phi->getUsers(), [phi, kind](Instruction *user) {
          return llvh::isa<BitsToNumberInst>(user) && user->getKind() == kind &&
              user->getParent() == phi->getParent();
        }))
      return false;

    PhiInst::ValueListType numbers;
    PhiInst::BasicBlockListType blocks;
    llvh::Optional<unsigned> unknown;
    for (unsigned i = 0, e = phi->getNumEntries(); i < e; ++i) {
      auto [bits, BB] = phi->getEntry(i);
      Value *number = findNumber(kind, bits, BB);
      if (!number) {
        if (unknown || BB->getTerminator()->getNumSuccessors() != 1)
          return false;
        unknown = i;
      }
      numbers.push_back(number);
      blocks.push_back(BB);
    }
    if (unknown) {
      if (numbers.size() == 1 ||
          llvh::none_of(phi->getUsers(), isNeededInBlock))
        return false;
      builder_.setInsertionPoint(blocks[*unknown]->getTerminator());
      builder_.setLocation((*phi->users_begin())->getLocation());
      numbers[*unknown] =
          builder_.createBitsToNumber(kind, phi->getEntry(*unknown).first);
    }

    builder_.setInsertionPoint(phi);
    builder_.setLocation(phi->getLocation());
    PhiInst *numberPhi = builder_.createPhiInst(numbers, blocks);
    llvh::SmallVector<Instruction *, 4> conversions{
        phi->getUsers().begin(), phi->getUsers().end()};
    for (Instruction *conversion : conversions) {
      builder_.setInsertionPoint(conversion);
      conversion->replaceAllUsesWith(
          narrowForUsers(builder_, conversion, numberPhi));
      conversion->eraseFromParent();
    }
    phi->eraseFromParent();
    return true;
  }

  /// \return whether \p I, which has no side effects, has to stay in its block
  ///   because something else there needs its result. If not, CodeMotion can
  ///   move it to where it is needed, together with its users.
  static bool isNeededInBlock(Instruction *I) {
    // Many paths can lead to the same user, so visit each one only once.
    llvh::SmallPtrSet<Instruction *, 8> visited{I};
    llvh::SmallVector<Instruction *, 8> worklist{I};
    while (!worklist.empty()) {
      for (Instruction *user : worklist.pop_back_val()->getUsers()) {
        // A phi uses its input at the end of another block.
        if (user->getParent() != I->getParent() || llvh::isa<PhiInst>(user))
          continue;
        if (llvh::isa<TerminatorInst>(user) || !user->getSideEffect().isPure())
          return true;
        if (visited.insert(user).second)
          worklist.push_back(user);
      }
    }
    return false;
  }

  /// \return the number that a conversion of kind \p kind makes of \p bits, if
  ///   it is there at the end of \p BB without another conversion, or null.
  Value *findNumber(ValueKind kind, Value *bits, BasicBlock *BB) {
    if (Value *number = builder_.foldBitsToNumber(kind, bits))
      return number;
    for (Instruction *user : bits->getUsers()) {
      // With another user, one that is not needed there could not be moved to
      // the only path that needs it.
      if (user->getKind() != kind || !isNeededInBlock(user))
        continue;
      if (!dominance_)
        dominance_.emplace(F_);
      if (dominance_->dominates(user->getParent(), BB))
        return user;
    }
    return nullptr;
  }

  /// \return whether there is a bytecode instruction for \p I, if it is an
  ///   operation on raw integers.
  static bool isLegal(Instruction *I) {
    if (llvh::isa<NumberToBitsInst>(I))
      return I->getOperand(0)->getType().isNumberType();
    if (llvh::isa<BitsToNumberInst>(I))
      return I->getOperand(0)->getType().isBits32Type();
    // LowerCondBranch makes one instruction of a comparison and its branch.
    if (llvh::isa<BitsCompareInst>(I))
      return llvh::all_of(I->getUsers(), llvh::isa<CondBranchInst, Value *>);
    return I->getKind() != ValueKind::UModInstKind;
  }

  /// Replace \p I, a conversion of a value that need not be a number, by one of
  /// only the numbers.
  void replaceConversion(Instruction *I) {
    Value *value = I->getOperand(0);
    const bool toBits = llvh::isa<NumberToBitsInst>(I);
    const Type part = toBits ? kNumber : Type::createBits32();
    // Without a number, there is nothing to convert.
    if (!typeCtx_.intersectTy(value->getType(), part).isNoType()) {
      value = convertPart(builder_, I, value, part, [&](Value *number) {
        return toBits ? builder_.createNumberToBits(number)
                      : builder_.createBitsToNumber(I->getKind(), number);
      });
    }
    I->replaceAllUsesWith(narrowForUsers(builder_, I, value));
    I->eraseFromParent();
  }

  /// Replace \p I, a UModInst, by the remainder of two numbers.
  void replaceRemainder(Instruction *I) {
    Value *left = toNumber(I->getOperand(0), /* isUnsigned */ true);
    Value *right = toNumber(I->getOperand(1), /* isUnsigned */ true);
    Value *remainder =
        builder_.createFBinaryMathInst(ValueKind::FModuloInstKind, left, right);
    // A user that only converts the raw integer to this number again is not
    // needed.
    llvh::SmallVector<Instruction *, 4> users{
        I->getUsers().begin(), I->getUsers().end()};
    for (Instruction *user : users) {
      if (!llvh::isa<BitsToNumberInst>(user) ||
          !typeCtx_.isSubsetOf(
              remainder->getType(),
              BitsToNumberInst::getNumberType(user->getKind())))
        continue;
      builder_.setInsertionPoint(user);
      user->replaceAllUsesWith(narrowForUsers(builder_, user, remainder));
      user->eraseFromParent();
    }
    if (I->hasUsers()) {
      builder_.setInsertionPoint(I);
      I->replaceAllUsesWith(builder_.createNumberToBits(remainder));
    }
    I->eraseFromParent();
  }

  /// Give the users of \p I the result of a comparison of numbers, except for
  /// the branches.
  void replaceComparison(BitsCompareInst *I) {
    const bool isUnsigned = isUnsignedCompare(I->getKind());
    Value *left = toNumber(I->getLeft(), isUnsigned);
    Value *right = toNumber(I->getRight(), isUnsigned);
    auto *compare =
        builder_.createFCompareInst(toFCompareKind(I->getKind()), left, right);
    llvh::SmallVector<Instruction *, 4> users{
        I->getUsers().begin(), I->getUsers().end()};
    for (Instruction *user : users) {
      if (llvh::isa<CondBranchInst>(user))
        continue;
      for (unsigned i = 0, e = user->getNumOperands(); i < e; ++i) {
        if (user->getOperand(i) == I)
          user->setOperand(compare, i);
      }
    }
    if (!I->hasUsers())
      I->eraseFromParent();
  }

  /// \return the number for \p bits, a raw integer.
  Value *toNumber(Value *bits, bool isUnsigned) {
    return builder_.createBitsToNumber(
        isUnsigned ? ValueKind::UBitsToNumberInstKind
                   : ValueKind::SBitsToNumberInstKind,
        bits);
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

Pass *createLegalizeBits32() {
  class ThisPass : public FunctionPass {
   public:
    explicit ThisPass() : FunctionPass("LegalizeBits32") {}

    bool runOnFunction(Function *F) override {
      return F->getParent()->hasRawIntegers() && LegalizeBits32(F).run();
    }
  };
  return new ThisPass();
}

} // namespace hbc
} // namespace hermes
