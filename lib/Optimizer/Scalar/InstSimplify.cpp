/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// Perform simple peephole optimizations.
///
/// The function \c simplifyInstruction is used to handle the actual
/// optimization of any given instruction.
/// Neither \c simplifyInstruction nor any function it calls should directly
/// erase the instruction they wish to replace - instead, they should be
/// returning the optional Value to InstSimplify::run, which will handle any
/// user replacement and destruction.
/// This allows the core loop to pass the newly simplified instruction to
/// simplifyInstruction again, if it can be further simplified.
//===----------------------------------------------------------------------===//

#define DEBUG_TYPE "instsimplify"

#include "hermes/IR/Analysis.h"
#include "hermes/IR/CFG.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IREval.h"
#include "hermes/IR/IRUtils.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/Pass.h"
#include "hermes/Optimizer/Scalar/Utils.h"
#include "hermes/Support/Statistic.h"

#include "llvh/ADT/DenseSet.h"

using namespace hermes;

STATISTIC(NumSimp, "Number of instructions simplified");

namespace {

const Type kNullOrUndef = Type::createNullOrUndef();

class InstSimplifyImpl {
 public:
  InstSimplifyImpl(Function *F)
      : F_(F),
        builder_(F_),
        typeCtx_(builder_.getTypeContext()),
        hasRawIntegers_(F->getParent()->hasRawIntegers()) {}

  bool run() {
    bool changed = false;
    IRBuilder::InstructionDestroyer destroyer;

    // For all reachable blocks in the function, in RPO order.
    auto PO = postOrderAnalysis(F_);
    for (BasicBlock *BB : llvh::reverse(PO)) {
      // For all instructions:
      for (auto instIter = BB->begin(), e = BB->end(); instIter != e;) {
        Instruction *II = &*instIter;

        /// When optimizing instructions, the new instruction is inserted after
        /// the instruction to be optimized. This allows the main loop over the
        /// instructions to pick up the new instruction and potentially optimize
        /// it further.
        builder_.setInsertionPointAfter(II);
        builder_.setLocation(II->getLocation());

        auto optNewVal = simplifyInstruction(II);

        // Increment iterator after simplifyInstruction to make sure we step to
        // a newly created instruction.
        ++instIter;
        if (optNewVal.hasValue()) {
          auto newVal = optNewVal.getValue();
          if (!newVal)
            continue;

          changed = true;
          NumSimp++;

          // Instruction changed inplace.
          if (II == newVal)
            continue;

          // We have a better and simpler instruction. Replace the original
          // instruction and mark it for deletion. In code that is never
          // reached, its operands can contradict its type, and so can newVal.
          // The inputs of a phi are always within its type, so it needs no
          // narrow.
          II->replaceAllUsesWith(
              llvh::isa<PhiInst>(II) ? newVal
                                     : narrowForUsers(builder_, II, newVal));
        } else {
          changed = true;
          NumSimp++;
        }
        destroyer.add(II);
        // II was the only user of these. DCE would keep them, because they can
        // throw. Users must be destroyed first.
        for (Instruction *merged : mergedInstructions_)
          destroyer.add(merged);
        mergedInstructions_.clear();
      }
    }

    return changed;
  }

 private:
  template <typename T>
  Value *reduceAsNumberLike(T *asNumber) {
    auto *op = asNumber->getSingleOperand();

    // If operand is a literal, try to evaluate ToNumber(operand).
    if (auto *lit = llvh::dyn_cast<Literal>(op)) {
      if (auto *result = evalToNumber(builder_, lit)) {
        return result;
      }
    }

    // No need to convert if the value is a number already.
    if (op->getType().isNumberType()) {
      return op;
    }

    // If it can't be converted, return the original instruction.
    return asNumber;
  }

  Value *reduceAsNumber(AsNumberInst *asNumber) {
    return reduceAsNumberLike(asNumber);
  }

  Value *reduceAsNumeric(AsNumericInst *asNumeric) {
    auto *op = asNumeric->getSingleOperand();
    if (op->getType().isBigIntType()) {
      return op;
    }

    return reduceAsNumberLike(asNumeric);
  }

  Value *reduceAsInt32(AsInt32Inst *asInt32) {
    auto *op = asInt32->getSingleOperand();

    // If operand is a literal, try to evaluate ToNumber(operand).
    if (auto *lit = llvh::dyn_cast<Literal>(op)) {
      if (auto *result = evalToInt32(builder_, lit)) {
        return result;
      }
    }

    // The integer types do not contain -0, so the conversion of such a value
    // is the value itself.
    if (typeCtx_.isSubsetOf(op->getType(), Type::createInt32()))
      return op;

    // Nothing can be done to simplify, return it as-is.
    return asInt32;
  }

  Value *reduceAsUint32(AsUint32Inst *asUint32) {
    auto *op = asUint32->getSingleOperand();

    // If operand is a literal, try to evaluate ToNumber(operand) then ToUint32.
    if (auto *lit = llvh::dyn_cast<Literal>(op)) {
      if (auto *result = evalToUint32(builder_, lit)) {
        return result;
      }
    }

    // The integer types do not contain -0, so the conversion of such a value
    // is the value itself.
    if (typeCtx_.isSubsetOf(op->getType(), Type::createUint32()))
      return op;

    // Nothing can be done to simplify, return it as-is.
    return asUint32;
  }

  /// Attempt to simplify \p unary and return a typed instruction if possible.
  /// \return the new instruction, nullptr if it can't be simplified.
  Instruction *simplifyTypedUnaryExpression(UnaryOperatorInst *unary) {
    auto kind = unary->getKind();
    auto *op = unary->getSingleOperand();
    Type t = op->getType();

    if (t.isNumberType()) {
      switch (kind) {
        case ValueKind::UnaryMinusInstKind:
          return builder_.createFUnaryMathInst(ValueKind::FNegateKind, op);
        case ValueKind::UnaryIncInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FAddInstKind, op, builder_.getLiteralNumber(1));
        case ValueKind::UnaryDecInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FSubtractInstKind, op, builder_.getLiteralNumber(1));
        default:
          break;
      }
    }

    return nullptr;
  }

  // Conversions between numbers and raw integers.
  //
  // A conversion to a number is moved down to the instructions that need the
  // number, and never up:
  // - An instruction that can take the raw integer instead gets it: a
  //   comparison, a branch, a test of the tag.
  // - A bit operation, a phi and a cast do the same with raw integers, and
  //   their result is converted instead.
  // So the form without the conversion, or with it later, is final. Nothing
  // here makes an operation on numbers, so this ends if the pass is repeated
  // until nothing changes.

  /// If operand \p index of \p I is a number that was converted from a raw
  /// integer, or a union with one, let \p I use the value from before that
  /// conversion.
  /// \param I an instruction which only looks at the tag, that is the same for
  ///   numbers and raw integers.
  /// \return whether the operand was changed.
  bool useUnconverted(Instruction *I, unsigned index) {
    auto *conversion = llvh::dyn_cast<BitsToNumberInst>(I->getOperand(index));
    if (!conversion)
      return false;
    I->setOperand(conversion->getSingleOperand(), index);
    return true;
  }

  /// \return the raw integer that ToInt32 makes of \p value, if that is known
  ///   without another conversion: for a literal, and a number that was
  ///   converted from a raw integer. Otherwise null.
  Value *getBits(Value *value) {
    if (auto *conversion = llvh::dyn_cast<BitsToNumberInst>(value)) {
      Value *bits = conversion->getSingleOperand();
      return bits->getType().isBits32Type() ? bits : nullptr;
    }
    if (auto *literal = llvh::dyn_cast<Literal>(value)) {
      if (LiteralNumber *number = evalToInt32(builder_, literal))
        return builder_.getLiteralBits32(number->truncateToUInt32());
    }
    return nullptr;
  }

  /// \return the raw integer, or union with one, that a conversion of kind
  ///   \p conversionKind makes a number equal to \p value, if it is known: for
  ///   the result of such a conversion, and a literal in its range. Otherwise
  ///   null.
  /// \param conversionKind the kind of the BitsToNumberInst.
  Value *getBitsBefore(ValueKind conversionKind, Value *value) {
    if (value->getKind() == conversionKind)
      return llvh::cast<BitsToNumberInst>(value)->getSingleOperand();
    // -0 is not in the range.
    auto *literal = llvh::dyn_cast<LiteralNumber>(value);
    if (literal &&
        (conversionKind == ValueKind::SBitsToNumberInstKind
             ? literal->isInt32Representible()
             : literal->isUInt32Representible()))
      return builder_.getLiteralBits32(literal->truncateToUInt32());
    return nullptr;
  }

  /// \return whether a narrow or cast of a converted number to \p type can be
  ///   done before the conversion, to that type with a raw integer instead of
  ///   the number. There is no such type for empty and uninit (see
  ///   Type::createBits32()). In code that is never reached, \p type can have a
  ///   raw integer already.
  bool canConvertTypeToBits(Type type) const {
    return !typeCtx_.canBeEmpty(type) && !typeCtx_.canBeUninit(type) &&
        !typeCtx_.canBeBits32(type);
  }

  /// Convert \p value to a number.
  /// \param conversionKind the kind of the BitsToNumberInst.
  /// \param value a new instruction that can return a raw integer or a union
  ///   with one, but does not have to.
  /// \param type a type that contains the result. It can say more than the
  ///   type of \p value does.
  /// \return the result of the conversion, or \p value if it cannot be a raw
  ///   integer. It has a type within \p type.
  Value *
  createBitsToNumber(ValueKind conversionKind, Instruction *value, Type type) {
    Value *number = builder_.createBitsToNumber(conversionKind, value);
    if (number == value)
      return value;
    // The result of intersectTy() is always within the first type.
    Type resType = typeCtx_.intersectTy(type, number->getType());
    // In code that is never reached, no value has the type of the result.
    if (resType.isNoType())
      return builder_.createUnionNarrowTrustedInst(number, type);
    number->setType(resType);
    return number;
  }

  /// Convert \p value to a number in the same way as \p conversion did, whose
  /// operand it is after a narrow or cast.
  ///
  /// The narrow or cast of the number can have known more about it than
  /// \p conversion did. The type of the result does not say that. It is only
  /// true in this place, but the new conversion can be merged with an equal one
  /// or be moved out of a branch.
  /// \return the number, or \p value if it cannot be a raw integer.
  Value *convertAsBefore(BitsToNumberInst *conversion, Instruction *value) {
    Value *number = builder_.createBitsToNumber(conversion->getKind(), value);
    if (number == value)
      return value;
    Type type = typeCtx_.intersectTy(number->getType(), conversion->getType());
    // In code that is never reached, there can be nothing left.
    if (!type.isNoType())
      number->setType(type);
    return number;
  }

  /// Do \p inst, a bit operation on numbers, on raw integers instead, if each
  /// operand was converted from one or is a literal, and at least one was
  /// converted. Then only the result has to be converted. `x | 0`, `x >>> 0`
  /// and Math.imul are such operations too.
  /// \return the result as a number, or nullptr.
  Value *simplifyOperationOnBits(Instruction *inst) {
    if (!hasRawIntegers_)
      return nullptr;
    ValueKind kind;
    ValueKind conversionKind = ValueKind::SBitsToNumberInstKind;
    // The second operand, if the instruction has only one.
    Value *right = nullptr;
    switch (inst->getKind()) {
      case ValueKind::BinaryOrInstKind:
        kind = ValueKind::BOrInstKind;
        break;
      case ValueKind::BinaryAndInstKind:
        kind = ValueKind::BAndInstKind;
        break;
      case ValueKind::BinaryXorInstKind:
        kind = ValueKind::BXorInstKind;
        break;
      case ValueKind::BinaryLeftShiftInstKind:
        kind = ValueKind::BShlInstKind;
        break;
      case ValueKind::BinaryRightShiftInstKind:
        kind = ValueKind::SShrInstKind;
        break;
      case ValueKind::BinaryUnsignedRightShiftInstKind:
        kind = ValueKind::UShrInstKind;
        conversionKind = ValueKind::UBitsToNumberInstKind;
        break;
      case ValueKind::ImulInstKind:
        kind = ValueKind::BMulInstKind;
        break;
      case ValueKind::UnaryTildeInstKind:
        kind = ValueKind::BXorInstKind;
        right = builder_.getLiteralBits32(-1);
        break;
      case ValueKind::AsUint32InstKind:
        conversionKind = ValueKind::UBitsToNumberInstKind;
        LLVM_FALLTHROUGH;
      case ValueKind::AsInt32InstKind:
        // The bits stay the same.
        kind = ValueKind::BOrInstKind;
        right = builder_.getLiteralBits32(0);
        break;
      default:
        return nullptr;
    }

    if (!llvh::isa<BitsToNumberInst>(inst->getOperand(0)) &&
        (right || !llvh::isa<BitsToNumberInst>(inst->getOperand(1))))
      return nullptr;
    Value *left = getBits(inst->getOperand(0));
    if (!right)
      right = getBits(inst->getOperand(1));
    if (!left || !right)
      return nullptr;
    return createBitsToNumber(
        conversionKind,
        builder_.createBitsBinaryInst(kind, left, right),
        inst->getType());
  }

  /// Try to simplify BitsBinaryInst, for example if an operand is a literal.
  /// \return the value that replaces it, or nullptr.
  Value *simplifyBitsBinary(BitsBinaryInst *inst) {
    ValueKind kind = inst->getKind();
    Value *left = inst->getLeft();
    Value *right = inst->getRight();
    auto *leftLiteral = llvh::dyn_cast<LiteralBits32>(left);
    auto *rightLiteral = llvh::dyn_cast<LiteralBits32>(right);
    if (leftLiteral && rightLiteral) {
      return builder_.getLiteralBits32(evalBitsBinary(
          kind, leftLiteral->getData(), rightLiteral->getData()));
    }

    // The value of a literal for which the operation returns the other operand.
    uint32_t neutral;
    switch (kind) {
      case ValueKind::BSubInstKind:
        return rightLiteral && rightLiteral->getData() == 0 ? left : nullptr;
      case ValueKind::BShlInstKind:
      case ValueKind::SShrInstKind:
      case ValueKind::UShrInstKind:
        return rightLiteral && rightLiteral->getData() % 32 == 0 ? left
                                                                 : nullptr;
      case ValueKind::BAddInstKind:
      case ValueKind::BOrInstKind:
      case ValueKind::BXorInstKind:
        neutral = 0;
        break;
      case ValueKind::BMulInstKind:
        neutral = 1;
        break;
      case ValueKind::BAndInstKind:
        neutral = -1;
        break;
      default:
        return nullptr;
    }
    // The other operations are commutative and associative.
    LiteralBits32 *literal = rightLiteral ? rightLiteral : leftLiteral;
    Value *other = rightLiteral ? left : right;
    if (!literal)
      return nullptr;
    if (literal->getData() == neutral)
      return other;

    // Compute (x + literal1) + literal2 as x + (literal1 + literal2).
    if (other->getKind() != kind)
      return nullptr;
    auto *inner = llvh::cast<BitsBinaryInst>(other);
    auto *innerLiteral = llvh::dyn_cast<LiteralBits32>(inner->getRight());
    Value *innerOther = inner->getLeft();
    if (!innerLiteral) {
      innerLiteral = llvh::dyn_cast<LiteralBits32>(inner->getLeft());
      innerOther = inner->getRight();
    }
    if (!innerLiteral)
      return nullptr;
    return builder_.createBitsBinaryInst(
        kind,
        innerOther,
        builder_.getLiteralBits32(
            evalBitsBinary(kind, innerLiteral->getData(), literal->getData())));
  }

  /// Try to simplify BitsCompareInst.
  /// \return the result of the comparison if it is known, or nullptr.
  Value *simplifyBitsCompare(BitsCompareInst *inst) {
    ValueKind kind = inst->getKind();
    auto *left = llvh::dyn_cast<LiteralBits32>(inst->getLeft());
    auto *right = llvh::dyn_cast<LiteralBits32>(inst->getRight());
    if (left && right) {
      return builder_.getLiteralBool(
          evalBitsCompare(kind, left->getData(), right->getData()));
    }
    // Two equal integers compare like any others.
    if (inst->getLeft() == inst->getRight())
      return builder_.getLiteralBool(evalBitsCompare(kind, 0, 0));
    // The check of an i32 in a cast to u32, or the reverse.
    if (kind == ValueKind::SLessInstKind && right && right->getData() == 0 &&
        isHighestBitZero(inst->getLeft()))
      return builder_.getLiteralBool(false);
    return nullptr;
  }

  /// \return whether the highest bit of the raw integer \p value is known to be
  ///   0, because it was masked or shifted out.
  static bool isHighestBitZero(Value *value) {
    auto *binary = llvh::dyn_cast<BitsBinaryInst>(value);
    if (!binary)
      return false;
    auto *left = llvh::dyn_cast<LiteralBits32>(binary->getLeft());
    auto *right = llvh::dyn_cast<LiteralBits32>(binary->getRight());
    switch (binary->getKind()) {
      case ValueKind::BAndInstKind:
        return (left && static_cast<int32_t>(left->getData()) >= 0) ||
            (right && static_cast<int32_t>(right->getData()) >= 0);
      case ValueKind::UShrInstKind:
        return right && (right->getData() & 31) != 0;
      default:
        return false;
    }
  }

  /// Compare raw integers instead of the numbers that they were converted to.
  /// \return the new comparison, or null if \p inst does not compare such a
  ///   number with another one, or a literal, of the same range.
  Value *simplifyCompareOfBits(FCompareInst *inst) {
    auto *conversion = llvh::dyn_cast<BitsToNumberInst>(inst->getLeft());
    if (!conversion)
      conversion = llvh::dyn_cast<BitsToNumberInst>(inst->getRight());
    if (!conversion)
      return nullptr;
    ValueKind conversionKind = conversion->getKind();
    Value *left = getBitsBefore(conversionKind, inst->getLeft());
    Value *right = getBitsBefore(conversionKind, inst->getRight());
    if (!left || !right || !left->getType().isBits32Type() ||
        !right->getType().isBits32Type())
      return nullptr;

    const bool isSigned = conversionKind == ValueKind::SBitsToNumberInstKind;
    const ValueKind less =
        isSigned ? ValueKind::SLessInstKind : ValueKind::ULessInstKind;
    const ValueKind lessEq =
        isSigned ? ValueKind::SLessEqInstKind : ValueKind::ULessEqInstKind;
    switch (inst->getKind()) {
      case ValueKind::FEqualInstKind:
        return builder_.createBitsCompareInst(
            ValueKind::BEqInstKind, left, right);
      case ValueKind::FNotEqualInstKind:
        return builder_.createBitsCompareInst(
            ValueKind::BNeqInstKind, left, right);
      case ValueKind::FLessThanInstKind:
        return builder_.createBitsCompareInst(less, left, right);
      case ValueKind::FLessThanOrEqualInstKind:
        return builder_.createBitsCompareInst(lessEq, left, right);
      case ValueKind::FGreaterThanInstKind:
        return builder_.createBitsCompareInst(less, right, left);
      case ValueKind::FGreaterThanOrEqualInstKind:
        return builder_.createBitsCompareInst(lessEq, right, left);
      default:
        hermes_fatal("invalid FCompareInst");
    }
  }

  /// Make \p P a phi of raw integers if all its numbers were converted from
  /// raw integers in the same way, or are literals in the same range. Its
  /// other inputs, which are no numbers, stay as they are.
  /// \return the new phi, converted to a number, or null.
  Value *simplifyPhiOfBits(PhiInst *P) {
    BitsToNumberInst *conversion = nullptr;
    for (unsigned i = 0, e = P->getNumEntries(); i < e && !conversion; ++i)
      conversion = llvh::dyn_cast<BitsToNumberInst>(P->getEntry(i).first);
    if (!conversion)
      return nullptr;
    ValueKind conversionKind = conversion->getKind();

    PhiInst::ValueListType values;
    PhiInst::BasicBlockListType blocks;
    for (unsigned i = 0, e = P->getNumEntries(); i < e; ++i) {
      auto [value, block] = P->getEntry(i);
      Type type = value->getType();
      Value *bits = getBitsBefore(conversionKind, value);
      if (bits) {
        // In code that is never reached, there can be nothing to convert.
        if (!typeCtx_.canBeBits32(bits->getType()) ||
            !typeCtx_.canBeNumber(type))
          return nullptr;
      } else {
        // A phi of raw integers cannot be empty or uninit (see
        // Type::createBits32()).
        if (typeCtx_.canBeNumber(type) || typeCtx_.canBeEmpty(type) ||
            typeCtx_.canBeUninit(type))
          return nullptr;
        bits = value;
      }
      values.push_back(bits);
      blocks.push_back(block);
    }

    PhiInst *phi = builder_.createPhiInst(values, blocks);
    movePastFirstInBlock(builder_, P->getParent());
    return createBitsToNumber(conversionKind, phi, P->getType());
  }

  Value *simplifyTypeOf(TypeOfInst *typeOf) {
    // This only looks at the tag.
    bool changed = hasRawIntegers_ && useUnconverted(typeOf, 0);
    auto *op = typeOf->getArgument();
    Type t = op->getType();
    const Keywords &kw = builder_.getModule()->getContext().keywords();
    if (t.isNullType() || llvh::isa<GlobalObject>(op)) {
      return builder_.getLiteralString(
          Identifier::getFromPointer(kw.identObject));
    }
    if (t.isNumberType() || t.isBits32Type()) {
      return builder_.getLiteralString(
          Identifier::getFromPointer(kw.identNumber));
    }
    if (t.isUndefinedType()) {
      return builder_.getLiteralString(
          Identifier::getFromPointer(kw.identUndefined));
    }
    if (t.isBooleanType()) {
      return builder_.getLiteralString(
          Identifier::getFromPointer(kw.identBoolean));
    }
    if (t.isStringType()) {
      return builder_.getLiteralString(
          Identifier::getFromPointer(kw.identString));
    }
    if (t.isSymbolType()) {
      return builder_.getLiteralString(
          Identifier::getFromPointer(kw.identSymbol));
    }
    // Type is either multiple things or object. We cannot distinguish object
    // from closure yet, so give up.
    return changed ? typeOf : nullptr;
  }

  Value *simplifyUnOp(UnaryOperatorInst *unary) {
    auto kind = unary->getKind();
    auto *op = unary->getSingleOperand();

    // If the operand is a literal, try to evaluate the expression.
    if (auto *lit = llvh::dyn_cast<Literal>(op)) {
      if (auto result = evalUnaryOperator(kind, builder_, lit)) {
        return result;
      }
    }

    // Try to simplify based on type information.
    switch (kind) {
      case ValueKind::UnaryBangInstKind:
        if (typeCtx_.isSubsetOf(op->getType(), kNullOrUndef)) {
          return builder_.getLiteralBool(true);
        }
        break;

      default:
        break;
    }

    if (Instruction *typed = simplifyTypedUnaryExpression(unary))
      return typed;

    return simplifyOperationOnBits(unary);
  }

  /// Attempt to simplify \p binary and return a typed instruction if possible.
  /// \return the new instruction, nullptr if it can't be simplified.
  Instruction *simplifyTypedBinaryExpression(BinaryOperatorInst *binary) {
    Value *lhs = binary->getLeftHandSide();
    Value *rhs = binary->getRightHandSide();
    auto kind = binary->getKind();

    bool bothNumber =
        lhs->getType().isNumberType() && rhs->getType().isNumberType();

    if (bothNumber) {
      switch (kind) {
        // Double math.
        case ValueKind::BinaryAddInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FAddInstKind, lhs, rhs);
        case ValueKind::BinarySubtractInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FSubtractInstKind, lhs, rhs);
        case ValueKind::BinaryMultiplyInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FMultiplyInstKind, lhs, rhs);
        case ValueKind::BinaryDivideInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FDivideInstKind, lhs, rhs);
        case ValueKind::BinaryModuloInstKind:
          return builder_.createFBinaryMathInst(
              ValueKind::FModuloInstKind, lhs, rhs);

        // Double comparisons.
        case ValueKind::BinaryEqualInstKind:
        case ValueKind::BinaryStrictlyEqualInstKind:
          return builder_.createFCompareInst(
              ValueKind::FEqualInstKind, lhs, rhs);
        case ValueKind::BinaryNotEqualInstKind:
        case ValueKind::BinaryStrictlyNotEqualInstKind:
          return builder_.createFCompareInst(
              ValueKind::FNotEqualInstKind, lhs, rhs);
        case ValueKind::BinaryLessThanInstKind:
          return builder_.createFCompareInst(
              ValueKind::FLessThanInstKind, lhs, rhs);
        case ValueKind::BinaryLessThanOrEqualInstKind:
          return builder_.createFCompareInst(
              ValueKind::FLessThanOrEqualInstKind, lhs, rhs);
        case ValueKind::BinaryGreaterThanInstKind:
          return builder_.createFCompareInst(
              ValueKind::FGreaterThanInstKind, lhs, rhs);
        case ValueKind::BinaryGreaterThanOrEqualInstKind:
          return builder_.createFCompareInst(
              ValueKind::FGreaterThanOrEqualInstKind, lhs, rhs);

        default:
          break;
      }
    }

    bool bothString =
        lhs->getType().isStringType() && rhs->getType().isStringType();

    // Check for operations on two strings.
    if (bothString) {
      switch (kind) {
        case ValueKind::BinaryAddInstKind:
          // Addition of two strings is just concatenation.
          return builder_.createStringConcatInst({lhs, rhs});
        default:
          break;
      }
    }

    return nullptr;
  }

  /// Simplify an equality/inequality comparison between a typeof and a string.
  /// \param strLit the string to compare the typeof result with.
  /// \param typeofInst the typeof instruction to run.
  /// \param invert whether to check for inequality instead of equality.
  /// \return a TypeOfIsInst that replaces the strict equality/inequality.
  Value *simplifyTypeOfCheck(
      LiteralString *strLit,
      TypeOfInst *typeofInst,
      bool invert) {
    TypeOfIsTypes types;
    UniqueString *str = strLit->getValue().getUnderlyingPointer();
    const Keywords &kw = builder_.getModule()->getContext().keywords();
    if (str == kw.identUndefined) {
      types = TypeOfIsTypes{}.withUndefined(true);
    } else if (str == kw.identObject) {
      // TypeOfIs supports null and object separately.
      // typeof null is "object", so we have to put both.
      types = TypeOfIsTypes{}.withNull(true).withObject(true);
    } else if (str == kw.identString) {
      types = TypeOfIsTypes{}.withString(true);
    } else if (str == kw.identSymbol) {
      types = TypeOfIsTypes{}.withSymbol(true);
    } else if (str == kw.identBoolean) {
      types = TypeOfIsTypes{}.withBoolean(true);
    } else if (str == kw.identNumber) {
      types = TypeOfIsTypes{}.withNumber(true);
    } else if (str == kw.identBigint) {
      types = TypeOfIsTypes{}.withBigint(true);
    } else if (str == kw.identFunction) {
      types = TypeOfIsTypes{}.withFunction(true);
    } else {
      // All other strings are not going to be returned by typeof.
      // true if the operator is !==, false if it is ===.
      return builder_.getLiteralBool(invert);
    }

    if (invert) {
      types = types.invert();
    }

    return builder_.createTypeOfIsInst(
        typeofInst->getArgument(), builder_.getLiteralTypeOfIsTypes(types));
  }

  /// Fold a TypeOfIs check for exactly null|undefined, or its inverse, when
  /// the argument's type is known to be entirely inside or entirely outside
  /// null|undefined. Other type sets are not folded.
  Value *simplifyTypeOfIs(TypeOfIsInst *typeOfIs) {
    TypeOfIsTypes nullOrUndef =
        TypeOfIsTypes{}.withNull(true).withUndefined(true);
    TypeOfIsTypes types = typeOfIs->getTypes()->getData();
    bool invert;
    if (types.getRaw() == nullOrUndef.getRaw())
      invert = false;
    else if (types.getRaw() == nullOrUndef.invert().getRaw())
      invert = true;
    else
      return nullptr;

    Type argTy = typeOfIs->getArgument()->getType();
    if (typeCtx_.isSubsetOf(argTy, kNullOrUndef))
      return builder_.getLiteralBool(!invert);
    if (typeCtx_.intersectTy(argTy, kNullOrUndef).isNoType())
      return builder_.getLiteralBool(invert);
    return nullptr;
  }

  /// As simplifyTypeOfIs(), and also let \p typeOfIs test a raw integer before
  /// it is converted to a number.
  Value *simplifyTypeOfIsWithBits(TypeOfIsInst *typeOfIs) {
    bool changed =
        hasRawIntegers_ && useUnconverted(typeOfIs, TypeOfIsInst::ArgumentIdx);
    Value *res = simplifyTypeOfIs(typeOfIs);
    return res || !changed ? res : typeOfIs;
  }

  /// Simplify a loose equality/inequality comparison where one of the operands
  /// is known to be null or undefined. Such a comparison only checks whether
  /// the other operand is null or undefined (Hermes has no [[IsHTMLDDA]]
  /// objects), which is a TypeOfIs check.
  /// \param invert whether the comparison is != instead of ==.
  /// \return a TypeOfIsInst that replaces the comparison, or nullptr.
  Value *simplifyLooseNullCheck(Value *lhs, Value *rhs, bool invert) {
    Value *other;
    if (typeCtx_.isSubsetOf(rhs->getType(), kNullOrUndef))
      other = lhs;
    else if (typeCtx_.isSubsetOf(lhs->getType(), kNullOrUndef))
      other = rhs;
    else
      return nullptr;

    TypeOfIsTypes types = TypeOfIsTypes{}.withNull(true).withUndefined(true);
    if (invert)
      types = types.invert();
    return builder_.createTypeOfIsInst(
        other, builder_.getLiteralTypeOfIsTypes(types));
  }

  /// If \p binary, a strict comparison, compares a value that was converted
  /// from a union with a raw integer to null or undefined, compare the value
  /// from before the conversion.
  /// \param invert whether the comparison is !== instead of ===.
  /// \return \p binary if it was changed, its result if that is known now, or
  ///   nullptr.
  Value *simplifyStrictNullCheckOfBits(
      BinaryOperatorInst *binary,
      bool invert) {
    Value *lhs = binary->getLeftHandSide();
    Value *rhs = binary->getRightHandSide();
    bool changed = false;
    if (typeCtx_.isSubsetOf(rhs->getType(), kNullOrUndef))
      changed = useUnconverted(binary, BinaryOperatorInst::LeftHandSideIdx);
    else if (typeCtx_.isSubsetOf(lhs->getType(), kNullOrUndef))
      changed = useUnconverted(binary, BinaryOperatorInst::RightHandSideIdx);
    if (!changed)
      return nullptr;
    // The type can say more than that of the number did.
    if (typeCtx_.areDisjoint(
            binary->getLeftHandSide()->getType(),
            binary->getRightHandSide()->getType()))
      return builder_.getLiteralBool(invert);
    return binary;
  }

  /// Replace the operator of \p binary by \p kind, which gives the same result
  /// for its operands.
  /// \return the new instruction. It has the type of \p binary, because other
  /// types may have been inferred from that.
  Instruction *changeOperator(BinaryOperatorInst *binary, ValueKind kind) {
    auto *res = builder_.createBinaryOperatorInst(
        binary->getLeftHandSide(), binary->getRightHandSide(), kind);
    res->setType(binary->getType());
    return res;
  }

  Value *simplifyBinOp(BinaryOperatorInst *binary) {
    const Keywords &kw = builder_.getModule()->getContext().keywords();
    Value *lhs = binary->getLeftHandSide();
    Value *rhs = binary->getRightHandSide();
    auto kind = binary->getKind();

    // Try simplifying without replacing the instruction.
    auto *litLhs = llvh::dyn_cast<Literal>(lhs);
    auto *litRhs = llvh::dyn_cast<Literal>(rhs);
    if (litLhs && litRhs) {
      if (auto result = evalBinaryOperator(kind, builder_, litLhs, litRhs)) {
        return result;
      }
    }

    // In some cases, the instruction can be replaced with a faster version
    // or type information can be used to simplify some non-constant
    // expressions.
    Type leftTy = lhs->getType();
    Type rightTy = rhs->getType();
    const bool primitiveTypes =
        typeCtx_.isPrimitive(leftTy) && typeCtx_.isPrimitive(rightTy);

    // This flag helps to simplify equality comparisons (==, ===, !=, !===).
    // Indicate that the operands are the same value which has a primitive type
    // and always compares equal to itself when the comparison does NOT perform
    // any conversions.
    // NaN is never equal to itself, and comparisons between non-primitive types
    // have side effects and can't be predicted.
    const bool identicalForEquality =
        primitiveTypes && lhs == rhs && notNaN(lhs);

    // This flag helps to simplify relational comparisons (<, <=, >, >=).
    // In additional to the equality checks, it also checks that the operands
    // will not be converted to NaN when the relational comparison invokes
    // toNumeric().
    // We know the identical operand is a primitive, and the only primitive
    // types that can be converted to NaN by toNumeric() are string and
    // undefined. However, if the operands are strings, the comparison is
    // performed before toNumeric(). So the only case that for NaN that remains
    // is "undefined".
    // toNumeric() throws if the operand is a symbol.
    bool identicalForRelational = identicalForEquality &&
        !typeCtx_.canBeUndefined(leftTy) && !typeCtx_.canBeSymbol(leftTy);

    switch (kind) {
      case ValueKind::BinaryEqualInstKind: // ==
        // Identical operands must be equal.
        if (identicalForEquality) {
          return builder_.getLiteralBool(true);
        }

        // Promote equality to strict equality if we know that the types are
        // identical primitive types.
        if (typeCtx_.isKnownPrimitiveType(leftTy) && rightTy == leftTy) {
          return changeOperator(binary, ValueKind::BinaryStrictlyEqualInstKind);
        }

        // ~(null|undefined) == null|undefined is always false.
        if ((typeCtx_.intersectTy(leftTy, kNullOrUndef).isNoType() &&
             typeCtx_.isSubsetOf(rightTy, kNullOrUndef)) ||
            (typeCtx_.intersectTy(rightTy, kNullOrUndef).isNoType() &&
             typeCtx_.isSubsetOf(leftTy, kNullOrUndef))) {
          return builder_.getLiteralBool(false);
        }

        // x == null|undefined only checks whether x is null or undefined.
        if (Value *res = simplifyLooseNullCheck(lhs, rhs, false))
          return res;
        break;

      case ValueKind::BinaryNotEqualInstKind: // !=
        // Identical operands can't be non-equal.
        if (identicalForEquality) {
          return builder_.getLiteralBool(false);
        }

        // Promote inequality to strict inequality if we know that the types are
        // identical primitive types.
        if (typeCtx_.isKnownPrimitiveType(leftTy) && rightTy == leftTy) {
          return changeOperator(
              binary, ValueKind::BinaryStrictlyNotEqualInstKind);
        }

        // ~(null|undefined) != null|undefined is always true.
        if ((typeCtx_.intersectTy(leftTy, kNullOrUndef).isNoType() &&
             typeCtx_.isSubsetOf(rightTy, kNullOrUndef)) ||
            (typeCtx_.intersectTy(rightTy, kNullOrUndef).isNoType() &&
             typeCtx_.isSubsetOf(leftTy, kNullOrUndef))) {
          return builder_.getLiteralBool(true);
        }

        // x != null|undefined only checks whether x is not null or undefined.
        if (Value *res = simplifyLooseNullCheck(lhs, rhs, true))
          return res;
        break;

      case ValueKind::BinaryStrictlyEqualInstKind: // ===
        // Identical operand must be strictly equal.
        if (identicalForEquality) {
          return builder_.getLiteralBool(true);
        }

        // Operands whose value sets are disjoint can't be strictly equal.
        // areDisjoint is conservative for refined types (D5): two distinct
        // structural types (e.g. two function types with different
        // signatures) are not disjoint, because one runtime value can have
        // both (subtyping / variance / an over-narrowed cast such as
        // new.target), so they are not folded. It stays exact for the
        // primitive / unrelated-class cases this fold targets.
        if (typeCtx_.areDisjoint(leftTy, rightTy)) {
          return builder_.getLiteralBool(false);
        }
        if (hasRawIntegers_) {
          if (Value *res = simplifyStrictNullCheckOfBits(binary, false))
            return res;
        }
        break;

      case ValueKind::BinaryStrictlyNotEqualInstKind: // !===
        // Identical operands can't be non-equal.
        if (identicalForEquality) {
          return builder_.getLiteralBool(false);
        }
        // Operands whose value sets are disjoint are always strictly unequal.
        // See the note on areDisjoint in the === case above.
        if (typeCtx_.areDisjoint(leftTy, rightTy)) {
          return builder_.getLiteralBool(true);
        }
        if (hasRawIntegers_) {
          if (Value *res = simplifyStrictNullCheckOfBits(binary, true))
            return res;
        }
        break;

      case ValueKind::BinaryLessThanInstKind: // <
        if (identicalForRelational) {
          return builder_.getLiteralBool(false);
        }
        break;

      case ValueKind::BinaryLessThanOrEqualInstKind: // <=
        // Handle comparison to self:
        if (identicalForRelational) {
          return builder_.getLiteralBool(true);
        }
        break;

      case ValueKind::BinaryGreaterThanInstKind: // >
        // Handle comparison to self:
        if (identicalForRelational) {
          return builder_.getLiteralBool(false);
        }
        break;

      case ValueKind::BinaryGreaterThanOrEqualInstKind: // >=
        // Handle comparison to self:
        if (identicalForRelational) {
          return builder_.getLiteralBool(true);
        }
        break;

      case ValueKind::BinaryAddInstKind:
        // Convert ("" + x) or (x + "") as AsString(x).
        if (llvh::isa<LiteralString>(lhs) &&
            cast<LiteralString>(lhs)->getValue().getUnderlyingPointer() ==
                kw.identEmptyString) {
          return builder_.createAddEmptyStringInst(rhs);
        } else if (
            llvh::isa<LiteralString>(rhs) &&
            cast<LiteralString>(rhs)->getValue().getUnderlyingPointer() ==
                kw.identEmptyString) {
          return builder_.createAddEmptyStringInst(lhs);
        }
        break;

      case ValueKind::BinaryOrInstKind: { // |
        // Convert (x | 0) of (0 | x) to AsInt32.
        Value *nonzeroOp = nullptr;
        if (llvh::isa<LiteralNumber>(lhs) &&
            cast<LiteralNumber>(lhs)->getValue() == 0) {
          nonzeroOp = rhs;
        } else if (
            llvh::isa<LiteralNumber>(rhs) &&
            cast<LiteralNumber>(rhs)->getValue() == 0) {
          nonzeroOp = lhs;
        }
        if (nonzeroOp) {
          return reduceAsInt32(builder_.createAsInt32Inst(nonzeroOp));
        }
        break;
      }
      case ValueKind::BinaryUnsignedRightShiftInstKind: { // >>>
        // Convert (x >>> 0) to AsUint32.
        if (llvh::isa<LiteralNumber>(rhs) &&
            llvh::cast<LiteralNumber>(rhs)->getValue() == 0) {
          return reduceAsUint32(builder_.createAsUint32Inst(lhs));
        }
        break;
      }

      default:
        break;
    }

    // If the typeof is one side of an (in)equality and the other side is a
    // string literal, we can use TypeOfIs directly.
    bool isEquality = kind == ValueKind::BinaryEqualInstKind ||
        kind == ValueKind::BinaryStrictlyEqualInstKind;
    bool isInequality = kind == ValueKind::BinaryNotEqualInstKind ||
        kind == ValueKind::BinaryStrictlyNotEqualInstKind;
    if (isEquality || isInequality) {
      if (llvh::isa<TypeOfInst>(lhs) && llvh::isa<LiteralString>(rhs)) {
        return simplifyTypeOfCheck(
            llvh::cast<LiteralString>(rhs),
            llvh::cast<TypeOfInst>(lhs),
            isInequality);
      }
      if (llvh::isa<TypeOfInst>(rhs) && llvh::isa<LiteralString>(lhs)) {
        return simplifyTypeOfCheck(
            llvh::cast<LiteralString>(lhs),
            llvh::cast<TypeOfInst>(rhs),
            isInequality);
      }
    }

    if (Instruction *typed = simplifyTypedBinaryExpression(binary))
      return typed;

    return simplifyOperationOnBits(binary);
  }

  Value *simplifyPhiInst(PhiInst *P) {
    // Optimize PHI nodes where all incoming values that are not self-edges are
    // the same, by replacing them with that single source value. Note that Phis
    // that have no inputs, or where all inputs are self-edges, must be dead,
    // and will be left untouched.
    if (Value *single = getSinglePhiValue(P))
      return single;
    return hasRawIntegers_ ? simplifyPhiOfBits(P) : nullptr;
  }

  Value *simplifyCondBranchInst(CondBranchInst *CBI) {
    bool changed = false;
    auto *cond = CBI->getCondition();

    // Replace branches where the condition is negation of some expr with the
    // expr itself. Example:
    //
    // %1 = NOT %0
    // COND_BR %1, %BB1, %BB2
    //
    // into:
    //
    // %1 = NOT %0
    // COND_BR %0, %BB2, %BB1
    //
    if (auto *U = llvh::dyn_cast<UnaryOperatorInst>(cond)) {
      if (U->getSideEffect().mayReadOrWorse() &&
          U->getKind() == ValueKind::UnaryBangInstKind) {
        // Strip the negation.
        CBI->setOperand(U->getSingleOperand(), 0);
        // Swap the destination blocks:
        Value *BB1 = CBI->getOperand(1);
        Value *BB2 = CBI->getOperand(2);
        CBI->setOperand(BB1, 2);
        CBI->setOperand(BB2, 1);
        cond = CBI->getCondition();
        changed = true;
      }
    }

    // A number that was converted from a raw integer is true if it is not 0.
    if (auto *conversion = llvh::dyn_cast<BitsToNumberInst>(cond)) {
      Value *bits = conversion->getSingleOperand();
      if (bits->getType().isBits32Type()) {
        builder_.setInsertionPoint(CBI);
        CBI->setOperand(
            builder_.createBitsCompareInst(
                ValueKind::BNeqInstKind, bits, builder_.getLiteralBits32(0)),
            CondBranchInst::ConditionIdx);
        changed = true;
      }
    }
    return changed ? CBI : nullptr;
  }

  /// \return the one possible return value for the function \p F
  /// for callsite \p callSite, or nullptr if none found.
  Value *getKnownReturnValue(Function *F, CallInst *callSite) {
    llvh::DenseSet<Value *> returnValues;

    for (auto &BB : F->getBasicBlockList()) {
      auto *term = BB.getTerminator();
      auto *ret = llvh::dyn_cast<ReturnInst>(term);
      if (!ret)
        continue;

      returnValues.insert(ret->getValue());
    }

    // Found too many return values, or not enough. Notice that
    // in some cases the function may not return anything and just
    // throw and stay in an infinite loop, and this code is legal.
    if (returnValues.size() != 1)
      return nullptr;

    Value *v = *returnValues.begin();

    // The function always returns a single literal.
    if (llvh::isa<Literal>(v))
      return v;

    // The function returns a parameter, let's inspect the call
    // site and find the value.
    if (auto *LPI = llvh::dyn_cast<LoadParamInst>(v)) {
      uint32_t idx = LPI->getParam()->getIndexInParamList();

      // Returning unpassed parameter results in undef.
      if (idx >= callSite->getNumArguments())
        return builder_.getLiteralUndefined();

      // return the argument that the user passed in (ignore the
      // 'this' argument).
      return callSite->getArgument(idx);
    }

    // Returning some locally computed value.
    return nullptr;
  }

  Value *simplifyCallInst(CallInst *CI) {
    bool changed = false;
    if (Function *F = llvh::dyn_cast<Function>(CI->getTarget())) {
      if (CI->hasUsers()) {
        if (Value *V = getKnownReturnValue(F, CI)) {
          CI->replaceAllUsesWith(narrowForUsers(builder_, CI, V));
          changed = true;
        }
      }

      // Check if the function uses the supplied new.target. Note that we have
      // to leave new.target intact for functions that have restrictions on how
      // they are called, since it is used to generate the runtime error.
      if (!F->getNewTargetParam()->hasUsers() &&
          !llvh::isa<LiteralUndefined>(CI->getNewTarget()) &&
          F->getProhibitInvoke() == Function::ProhibitInvoke::ProhibitNone) {
        // The function does not use the supplied new.target param, replace it
        // with undefined. This has two advantages:
        // 1. It removes a usage of the closure, making it easier to analyze and
        // potentially eliminate in the future.
        // 2. It turns constructor calls into the same form as ordinary calls,
        // potentially allowing for better codegen. This is particularly true
        // for super() calls, where the callee and new.target are not the same.
        CI->setNewTarget(builder_.getLiteralUndefined());
        changed = true;
      }

      // Check if the function uses the supplied scope operand. If it does not,
      // remove it, to eliminate a user of the scope.
      if (!F->getParentScopeParam()->hasUsers() &&
          !llvh::isa<EmptySentinel>(CI->getEnvironment())) {
        CI->setEnvironment(builder_.getEmptySentinel());
        changed = true;
      }
    }

    return changed ? CI : nullptr;
  }

  Value *simplifyGetConstructedObjectInst(GetConstructedObjectInst *GCOI) {
    // If we can statically determine whether the return value of the
    // constructor will be an object, we can eliminate this instruction.
    auto opTy = GCOI->getConstructorReturnValue()->getType();
    if (typeCtx_.isSubsetOf(opTy, Type::createObject()))
      return GCOI->getConstructorReturnValue();
    // Ideally, all we would need to check is that opTy cannot be an object.
    // However, there might be cases where we have inferred the return type of
    // ConstructorReturnValue, and have not yet inferred that ThisValue is an
    // object. In that case, it would be invalid to replace
    // GetConstructedObject, which is of type object, with ThisValue, which is
    // not of type object.
    if (!typeCtx_.canBeObject(opTy) &&
        typeCtx_.isSubsetOf(
            GCOI->getThisValue()->getType(), Type::createObject()))
      return GCOI->getThisValue();
    return nullptr;
  }

  Value *simplifyAsNumber(AsNumberInst *asNumber) {
    Value *reduced = reduceAsNumber(asNumber);
    return reduced == asNumber ? nullptr : reduced;
  }

  bool isUnaryIncOrDec(Value *value) {
    if (auto *unOp = llvh::dyn_cast<UnaryOperatorInst>(value)) {
      switch (unOp->getKind()) {
        default:
          break;
        case ValueKind::UnaryIncInstKind:
        case ValueKind::UnaryDecInstKind:
          return true;
      }
    }

    return false;
  }

  Value *simplifyAsNumeric(AsNumericInst *asNumeric) {
    // reduced == asNumeric means that it wasn't possible to optimize asNumeric.
    Value *reduced = asNumeric;

    if (asNumeric->hasOneUser()) {
      if (isUnaryIncOrDec(*asNumeric->users_begin())) {
        // Single-use ToNumeric that feeds Inc/Dec can be optimized out as
        // Inc/Dec will perform ToNumeric internally.
        reduced = asNumeric->getSingleOperand();
      }
    }

    if (reduced == asNumeric) {
      // asNumeric can be optimized out if its (single) argument is provably
      // numeric.
      reduced = reduceAsNumeric(asNumeric);
    }

    return reduced == asNumeric ? nullptr : reduced;
  }

  Value *simplifyAsInt32(AsInt32Inst *asInt32) {
    Value *reduced = reduceAsInt32(asInt32);
    return (reduced == asInt32) ? simplifyOperationOnBits(asInt32) : reduced;
  }
  Value *simplifyAsUint32(AsUint32Inst *asUint32) {
    Value *reduced = reduceAsUint32(asUint32);
    return (reduced == asUint32) ? simplifyOperationOnBits(asUint32) : reduced;
  }

  /// Math.imul on two literals is a pure 32-bit multiply, so evaluate it
  /// here. Both operands must be literals that evalToInt32 can convert, and
  /// it converts only literals whose ToInt32 runs nothing and cannot throw:
  /// numbers, booleans, null and undefined (not yet strings). It refuses
  /// BigInt, whose ToInt32 throws a TypeError, so that instruction is left
  /// alone to throw at run time. Getting this wrong would be silent -- the
  /// driver destroys the instruction as soon as we hand back a replacement, so
  /// a coercion we skipped is a coercion nobody performs.
  Value *simplifyImul(ImulInst *imul) {
    auto *left = llvh::dyn_cast<Literal>(imul->getLeft());
    auto *right = llvh::dyn_cast<Literal>(imul->getRight());
    if (!left || !right)
      return simplifyOperationOnBits(imul);

    LiteralNumber *leftInt = evalToInt32(builder_, left);
    LiteralNumber *rightInt = evalToInt32(builder_, right);
    if (!leftInt || !rightInt)
      return nullptr;

    // Multiply as unsigned to avoid signed overflow UB, then reinterpret the
    // result as signed: that is the product modulo 2^32 that Math.imul is
    // defined to return.
    uint32_t product = static_cast<uint32_t>(leftInt->truncateToInt32()) *
        static_cast<uint32_t>(rightInt->truncateToInt32());
    return builder_.getLiteralNumber(static_cast<int32_t>(product));
  }

  Value *simplifyAddEmptyString(AddEmptyStringInst *AES) {
    auto *op = AES->getSingleOperand();

    // If operand is a literal, try to evaluate ToString(operand).
    if (auto *lit = llvh::dyn_cast<Literal>(op)) {
      if (auto *result = evalToString(builder_, lit)) {
        return result;
      }
    }

    // No need to convert if the value is a string already.
    if (op->getType().isStringType()) {
      return op;
    }

    return nullptr;
  }

  Value *simplifyToPropertyKey(ToPropertyKeyInst *TPK) {
    auto *op = TPK->getSingleOperand();

    // ToPropertyKey is an identity operation for strings and symbols.
    if (op->getType().isStringType() || op->getType().isSymbolType()) {
      return op;
    }

    return nullptr;
  }

  Value *simplifyCoerceThisNS(CoerceThisNSInst *coerce) {
    auto *operand = coerce->getSingleOperand();

    // null or undefined produce global scope.
    if (typeCtx_.isSubsetOf(operand->getType(), kNullOrUndef)) {
      return builder_.getGlobalObject();
    }

    // Objects are unchanged.
    if (typeCtx_.isSubsetOf(operand->getType(), Type::createObject()))
      return operand;

    return nullptr;
  }

  /// Try to simplify ThrowIfInst
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - the instruction itself, if it was changed inplace.
  ///   - a new instruction to replace the original one
  ///   - llvh::None if the instruction should be deleted.
  OptValue<Value *> simplifyThrowIf(ThrowIfInst *TIE) {
    // If the operand does not contain the "poison" type, it can be safely
    // eliminated.
    const Type invalidTypes = TIE->getInvalidTypes()->getData();

    // The subset of invalid types that the operand could actually be.
    Type invalidSubset =
        typeCtx_.intersectTy(invalidTypes, TIE->getCheckedValue()->getType());
    // If all invalid types are possible, there is nothing we can optimize.
    if (invalidSubset == invalidTypes)
      return nullptr;
    // If the operand does not contain any invalid type, it can be safely
    // eliminated.
    if (invalidSubset.isNoType())
      return TIE->getCheckedValue();
    // Make the throwIf invalid types narrower.
    TIE->setInvalidTypes(builder_.getLiteralIRType(invalidSubset));
    return nullptr;
  }

  /// Try to simplify FUnaryMath
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - the instruction itself, if it was changed inplace.
  ///   - a new instruction to replace the original one
  ///   - llvh::None if the instruction should be deleted.
  OptValue<Value *> simplifyFUnaryMath(FUnaryMathInst *inst) {
    // If the arg is a literal, try to evaluate the expression.
    if (auto *lit = llvh::dyn_cast<LiteralNumber>(inst->getArg())) {
      switch (inst->getKind()) {
        case ValueKind::FNegateKind:
          return builder_.getLiteralNumber(-lit->getValue());
        default:
          break;
      }
    }

    return nullptr;
  }
  /// Try to simplify FBinaryMath
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - the instruction itself, if it was changed inplace.
  ///   - a new instruction to replace the original one
  ///   - llvh::None if the instruction should be deleted.
  OptValue<Value *> simplifyFBinaryMath(FBinaryMathInst *inst) {
    // If the arg is a literal, try to evaluate the expression.
    if (auto *l = llvh::dyn_cast<LiteralNumber>(inst->getLeft())) {
      if (auto *r = llvh::dyn_cast<LiteralNumber>(inst->getRight())) {
        switch (inst->getKind()) {
          case ValueKind::FAddInstKind:
            return builder_.getLiteralNumber(l->getValue() + r->getValue());
          case ValueKind::FSubtractInstKind:
            return builder_.getLiteralNumber(l->getValue() - r->getValue());
          case ValueKind::FMultiplyInstKind:
            return builder_.getLiteralNumber(l->getValue() * r->getValue());
          case ValueKind::FDivideInstKind:
            return builder_.getLiteralNumber(l->getValue() / r->getValue());
          case ValueKind::FModuloInstKind:
            return builder_.getLiteralNumber(
                std::fmod(l->getValue(), r->getValue()));
          default:
            break;
        }
      }
    }

    return nullptr;
  }

  /// Try to simplify FCompare
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - the instruction itself, if it was changed inplace.
  ///   - a new instruction to replace the original one
  ///   - llvh::None if the instruction should be deleted.
  OptValue<Value *> simplifyFCompare(FCompareInst *inst) {
    // If the arg is a literal, try to evaluate the expression.
    if (auto *l = llvh::dyn_cast<LiteralNumber>(inst->getLeft())) {
      if (auto *r = llvh::dyn_cast<LiteralNumber>(inst->getRight())) {
        switch (inst->getKind()) {
          case ValueKind::FEqualInstKind:
            return builder_.getLiteralBool(l->getValue() == r->getValue());
          case ValueKind::FNotEqualInstKind:
            return builder_.getLiteralBool(l->getValue() != r->getValue());
          case ValueKind::FLessThanInstKind:
            return builder_.getLiteralBool(l->getValue() < r->getValue());
          case ValueKind::FLessThanOrEqualInstKind:
            return builder_.getLiteralBool(l->getValue() <= r->getValue());
          case ValueKind::FGreaterThanInstKind:
            return builder_.getLiteralBool(l->getValue() > r->getValue());
          case ValueKind::FGreaterThanOrEqualInstKind:
            return builder_.getLiteralBool(l->getValue() >= r->getValue());
          default:
            break;
        }
      }
    }

    // A number is equal to itself unless it is NaN.
    if (inst->getLeft() == inst->getRight() && notNaN(inst->getLeft())) {
      switch (inst->getKind()) {
        case ValueKind::FEqualInstKind:
        case ValueKind::FLessThanOrEqualInstKind:
        case ValueKind::FGreaterThanOrEqualInstKind:
          return builder_.getLiteralBool(true);
        default:
          return builder_.getLiteralBool(false);
      }
    }

    return hasRawIntegers_ ? simplifyCompareOfBits(inst) : nullptr;
  }

  /// Try to simplify StringConcat.
  /// Either evaluate the concatenation at compile time, or flatten a
  /// concat of multiple concats into a single StringConcat.
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - the instruction itself, if it was changed inplace.
  ///   - a new instruction to replace the original one
  ///   - llvh::None if the instruction should be deleted.
  OptValue<Value *> simplifyStringConcat(StringConcatInst *inst) {
    // We can simplify the concatenation if:
    // * There are consecutive LiteralString operands.
    // * There are StringConat operands unused outside of this instruction, in
    //   the same try. If a string gets too large, the exception then happens
    //   here instead of at the operand, or not at all if this instruction is
    //   not reached. So what is executed between them has already happened, but
    //   the exception still reaches the right catch handler. This is on
    //   purpose: not merging across calls would make expressions like
    //   `a + f() + b + g()` much slower.

    // Eagerly try to simplify, and keep track of whether we changed anything in
    // the 'changed' flag.
    bool changed = false;

    llvh::SmallVector<Value *, 8> newOperands{};
    unsigned i = 0;
    unsigned e = inst->getNumOperands();
    while (i < e) {
      // Check for at least 2 consecutive LiteralStrings that can be joined.
      if (llvh::isa<LiteralString>(inst->getOperand(i)) && i < e - 1 &&
          llvh::isa<LiteralString>(inst->getOperand(i + 1))) {
        llvh::SmallString<256> result;
        // Inner loop appends all consecutive strings into a single literal.
        while (i < e && llvh::isa<LiteralString>(inst->getOperand(i))) {
          result.append(
              llvh::cast<LiteralString>(inst->getOperand(i))->getValue().str());
          ++i;
        }
        newOperands.push_back(builder_.getLiteralString(result.str()));
        // Go to next operand directly.
        changed = true;
        continue;
      }

      // Check for StringConcat that can be flattened because it has one user.
      if (auto *concatOperand =
              llvh::dyn_cast<StringConcatInst>(inst->getOperand(i));
          concatOperand && concatOperand->hasOneUser() &&
          inSameTry(concatOperand->getParent(), inst->getParent())) {
        for (unsigned j = 0, f = concatOperand->getNumOperands(); j < f; ++j) {
          newOperands.push_back(concatOperand->getOperand(j));
        }
        mergedInstructions_.push_back(concatOperand);
        ++i;
        changed = true;
        continue;
      }

      // Nothing to do for this operand.
      newOperands.push_back(inst->getOperand(i));
      ++i;
    }

    assert(i == e && "Did not consume all operands.");
    assert(!newOperands.empty() && "Expected at least one operand.");

    if (!changed)
      return nullptr;

    // Only one operand left, no need for a no-op StringConcat.
    // e.g. this is a LiteralString that we've now evaluated at compile time.
    if (newOperands.size() == 1)
      return newOperands.front();

    return builder_.createStringConcatInst(newOperands);
  }

  /// Try to simplify UnionNarrowTrustedInst
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - a new value to replace the original one
  OptValue<Value *> simplifyUnionNarrowTrusted(UnionNarrowTrustedInst *UNT) {
    Value *value = UNT->getSingleOperand();
    Type type = UNT->getType();
    if (typeCtx_.isSubsetOf(value->getType(), type))
      return value;
    // Narrow a raw integer before it is converted to a number, if that leaves
    // out anything but numbers.
    if (auto *conversion = llvh::dyn_cast<BitsToNumberInst>(value)) {
      Value *bits = conversion->getSingleOperand();
      if (canConvertTypeToBits(type) &&
          !typeCtx_.isSubsetOf(
              bits->getType(), typeCtx_.numberToBits32(type))) {
        auto *narrow = builder_.createUnionNarrowTrustedInst(
            bits, typeCtx_.numberToBits32(type));
        return convertAsBefore(conversion, narrow);
      }
    }
    return nullptr;
  }

  /// Try to simplify CheckedTypeCastInst
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - a new value to replace the original one
  OptValue<Value *> simplifyCheckedTypeCast(CheckedTypeCastInst *ctc) {
    Type resType =
        typeCtx_.intersectTy(ctc->getType(), ctc->getCheckedValue()->getType());
    // This is a cast that always fails. Do nothing.
    if (resType.isNoType())
      return nullptr;

    // A widening checked cast is pointless.
    if (typeCtx_.isSubsetOf(ctc->getCheckedValue()->getType(), ctc->getType()))
      return ctc->getCheckedValue();

    // If the result type is wider than necessary, narrow it.
    if (ctc->getType() != resType)
      ctc->setType(resType);

    // Check a raw integer before it is converted to a number.
    if (auto *conversion =
            llvh::dyn_cast<BitsToNumberInst>(ctc->getCheckedValue())) {
      Type specified = ctc->getSpecifiedType()->getData();
      if (canConvertTypeToBits(specified)) {
        auto *cast = builder_.createCheckedTypeCastInst(
            conversion->getSingleOperand(), typeCtx_.numberToBits32(specified));
        return convertAsBefore(conversion, cast);
      }
    }

    // Casting a cast is pointless. Use the first cast's operand as operand.
    if (auto *inputCast =
            llvh::dyn_cast<CheckedTypeCastInst>(ctc->getCheckedValue())) {
      // But a number would pass a cast to a raw integer, which has the same
      // tag, and the reverse.
      Type from = inputCast->getCheckedValue()->getType();
      Type to = ctc->getSpecifiedType()->getData();
      if (!(typeCtx_.canBeNumber(from) && typeCtx_.canBeBits32(to)) &&
          !(typeCtx_.canBeBits32(from) && typeCtx_.canBeNumber(to)))
        ctc->setOperand(inputCast->getCheckedValue(), 0);
    }
    return nullptr;
  }

  OptValue<Value *> simplifyResolveScopeInst(ResolveScopeInst *RSI) {
    auto [inst, varScope] = getResolveScopeStart(
        RSI->getStartScope(), RSI->getStartVarScope(), RSI->getVariableScope());

    // If we got to the target scope, replace this instruction with it.
    if (varScope == RSI->getVariableScope())
      return inst;

    // If we were able to walk some amount up the chain, replace the starting
    // operand with the new one.
    if (varScope != RSI->getStartVarScope()) {
      RSI->setStartScope(varScope, inst);
      return RSI;
    }

    // The resulting scope is the same as the input, nothing changes.
    return nullptr;
  }

  Value *simplifyLoadProperty(LoadPropertyInst *load) {
    // The property 'prototype' of the result of functionToClass is read-only,
    // so its value is the second argument.
    auto *builtin = llvh::dyn_cast<CallBuiltinInst>(load->getObject());
    auto *name = llvh::dyn_cast<LiteralString>(load->getProperty());
    if (builtin && name &&
        builtin->getBuiltinIndex() ==
            BuiltinMethod::HermesBuiltin_functionToClass &&
        name->getValue().getUnderlyingPointer() ==
            builder_.getModule()->getContext().keywords().identPrototype) {
      return builtin->getArgument(2);
    }
    return nullptr;
  }

  OptValue<Value *> simplifyCreateThisInst(CreateThisInst *CTI) {
    auto *F = llvh::dyn_cast<Function>(CTI->getFunctionCode());
    if (!F)
      return nullptr;
    // If we know we are calling a legacy class constructor, we can replace all
    // the users with undefined.
    if (F->getDefinitionKind() ==
            Function::DefinitionKind::ES6BaseConstructor ||
        F->getDefinitionKind() ==
            Function::DefinitionKind::ES6DerivedConstructor) {
      return builder_.getLiteralUndefined();
    }
    // We know we are calling a constructor that expects to receive a this
    // object allocated by the caller. Emit the instructions to do that
    // directly.
    // Note that CreateThisInst does not currently test for whether the callee
    // can be called as a constructor, so it is semantically equivalent to
    // replace it even in cases where the callee cannot be called as a
    // constructor.
    builder_.setInsertionPoint(CTI);
    const Keywords &kw = builder_.getModule()->getContext().keywords();
    auto *proto = builder_.createLoadPropertyInst(
        CTI->getClosure(),
        builder_.getLiteralString(
            Identifier::getFromPointer(kw.identPrototype)));
    return builder_.createAllocObjectLiteralInst({}, proto);
  }

  /// Try to simplify the instruction \p I.
  /// \returns one of:
  ///   - nullptr if the instruction cannot be simplified.
  ///   - the instruction itself, if it was changed inplace.
  ///   - a new instruction to replace the original one
  ///   - llvh::None if the instruction should be deleted.
  OptValue<Value *> simplifyInstruction(Instruction *I) {
    // Dispatch the different simplification kinds:
    if (llvh::isa<UnaryOperatorInst>(I))
      return simplifyUnOp(llvh::cast<UnaryOperatorInst>(I));
    if (llvh::isa<BinaryOperatorInst>(I))
      return simplifyBinOp(llvh::cast<BinaryOperatorInst>(I));
    if (llvh::isa<FUnaryMathInst>(I))
      return simplifyFUnaryMath(llvh::cast<FUnaryMathInst>(I));
    if (llvh::isa<FBinaryMathInst>(I))
      return simplifyFBinaryMath(llvh::cast<FBinaryMathInst>(I));
    if (llvh::isa<FCompareInst>(I))
      return simplifyFCompare(llvh::cast<FCompareInst>(I));
    if (llvh::isa<StringConcatInst>(I))
      return simplifyStringConcat(llvh::cast<StringConcatInst>(I));
    switch (I->getKind()) {
      case ValueKind::AsNumberInstKind:
        return simplifyAsNumber(cast<AsNumberInst>(I));
      case ValueKind::AsNumericInstKind:
        return simplifyAsNumeric(cast<AsNumericInst>(I));
      case ValueKind::AsInt32InstKind:
        return simplifyAsInt32(cast<AsInt32Inst>(I));
      case ValueKind::AsUint32InstKind:
        return simplifyAsUint32(cast<AsUint32Inst>(I));
      case ValueKind::ImulInstKind:
        return simplifyImul(cast<ImulInst>(I));
      case ValueKind::AddEmptyStringInstKind:
        return simplifyAddEmptyString(cast<AddEmptyStringInst>(I));
      case ValueKind::ToPropertyKeyInstKind:
        return simplifyToPropertyKey(cast<ToPropertyKeyInst>(I));
      case ValueKind::PhiInstKind:
        return simplifyPhiInst(cast<PhiInst>(I));
      case ValueKind::CondBranchInstKind:
        return simplifyCondBranchInst(cast<CondBranchInst>(I));
      case ValueKind::CallInstKind:
        return simplifyCallInst(cast<CallInst>(I));
      case ValueKind::GetConstructedObjectInstKind:
        return simplifyGetConstructedObjectInst(
            cast<GetConstructedObjectInst>(I));
      case ValueKind::CoerceThisNSInstKind:
        return simplifyCoerceThisNS(cast<CoerceThisNSInst>(I));
      case ValueKind::ThrowIfInstKind:
        return simplifyThrowIf(cast<ThrowIfInst>(I));
      case ValueKind::UnionNarrowTrustedInstKind:
        return simplifyUnionNarrowTrusted(cast<UnionNarrowTrustedInst>(I));
      case ValueKind::CheckedTypeCastInstKind:
        return simplifyCheckedTypeCast(cast<CheckedTypeCastInst>(I));
      case ValueKind::ResolveScopeInstKind:
        return simplifyResolveScopeInst(cast<ResolveScopeInst>(I));
      case ValueKind::TypeOfInstKind:
        return simplifyTypeOf(cast<TypeOfInst>(I));
      case ValueKind::TypeOfIsInstKind:
        return simplifyTypeOfIsWithBits(cast<TypeOfIsInst>(I));
      case ValueKind::LoadPropertyInstKind:
        return simplifyLoadProperty(cast<LoadPropertyInst>(I));
      case ValueKind::CreateThisInstKind:
        return simplifyCreateThisInst(cast<CreateThisInst>(I));
      case ValueKind::NumberToBitsInstKind:
        return builder_.foldNumberToBits(I->getOperand(0));
      case ValueKind::SBitsToNumberInstKind:
      case ValueKind::UBitsToNumberInstKind:
        return builder_.foldBitsToNumber(I->getKind(), I->getOperand(0));

      default:
        if (hasRawIntegers_) {
          if (auto *binary = llvh::dyn_cast<BitsBinaryInst>(I))
            return simplifyBitsBinary(binary);
          if (auto *compare = llvh::dyn_cast<BitsCompareInst>(I))
            return simplifyBitsCompare(compare);
        }
        // TODO: handle other kinds of instructions.
        return nullptr;
    }
  }

 private:
  /// \return true if an exception in \p BB1 and one in \p BB2 reach the same
  /// catch handler, or none in this function.
  bool inSameTry(BasicBlock *BB1, BasicBlock *BB2) {
    if (BB1 == BB2)
      return true;
    if (!enclosingTrys_) {
      enclosingTrys_ = findEnclosingTrysPerBlock(F_).getValueOr(
          llvh::DenseMap<BasicBlock *, TryStartInst *>{});
    }
    return enclosingTrys_->lookup(BB1) == enclosingTrys_->lookup(BB2);
  }

  /// \return true if the value is known to not be NaN. Note that it may still
  ///    be convertible to NaN.
  bool notNaN(Value *value) {
    // Only numbers can be NaN.
    if (!typeCtx_.canBeNumber(value->getType())) {
      return true;
    }

    // If it is a literal, we can simply check.
    if (auto *literalNumber = llvh::dyn_cast<LiteralNumber>(value)) {
      return !std::isnan(literalNumber->getValue());
    }

    // An integer is not NaN. Any other number could be.
    return typeCtx_.isSubsetOf(
        typeCtx_.intersectTy(value->getType(), Type::createNumber()),
        typeCtx_.unionTy(Type::createInt32(), Type::createUint32()));
  }

  /// The function being optimized.
  Function *F_;

  /// Shared builder used for creating the optimized instructions.
  IRBuilder builder_;

  /// IR type context for the module being optimized.
  TypeContext &typeCtx_;

  /// Whether the function can contain raw integers.
  const bool hasRawIntegers_;

  /// Instructions that were merged into the replacement of the instruction that
  /// is being simplified, which was their only user.
  llvh::SmallVector<Instruction *, 4> mergedInstructions_{};

  /// The innermost try enclosing every basic block. Computed when first needed.
  llvh::Optional<llvh::DenseMap<BasicBlock *, TryStartInst *>> enclosingTrys_;
};

} // namespace

Pass *hermes::createInstSimplify() {
  class InstSimplify : public FunctionPass {
   public:
    explicit InstSimplify() : FunctionPass("InstSimplify") {}
    ~InstSimplify() override = default;

    bool runOnFunction(Function *F) override {
      return InstSimplifyImpl(F).run();
    }
  };
  return new InstSimplify();
}

#undef DEBUG_TYPE
