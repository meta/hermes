/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "ESTreeIRGen.h"

#include <limits>
#include <utility>

namespace hermes {
namespace irgen {

/// \return the IR type of a JavaScript value of the integer type \p kind.
static Type irTypeOfInteger(flow::TypeKind kind) {
  return kind == flow::TypeKind::Int32 ? Type::createInt32()
                                       : Type::createUint32();
}

/// \return \p node if it is `-` with one operand, and null otherwise.
static ESTree::UnaryExpressionNode *asNegation(
    const Keywords &kw,
    ESTree::Node *node) {
  auto *unary = llvh::dyn_cast<ESTree::UnaryExpressionNode>(node);
  return unary && unary->_operator == kw.identMinus ? unary : nullptr;
}

OptValue<flow::TypeKind> ESTreeIRGen::integerKindOfSlowPath(flow::Type *type) {
  if (!type)
    return llvh::None;
  if (flow::isIntegerKind(type->info->getKind()))
    return type->info->getKind();
  auto *unionType = llvh::dyn_cast<flow::UnionType>(type->info);
  if (!unionType)
    return llvh::None;

  OptValue<flow::TypeKind> result{};
  for (flow::Type *arm : unionType->getTypes()) {
    flow::TypeKind kind = arm->info->getKind();
    if (flow::isIntegerKind(kind)) {
      // The type is the same one twice, or both, if the checker inferred a type
      // parameter in the union.
      if (result && *result != kind)
        return llvh::None;
      result = kind;
    }
  }
  if (!result)
    return llvh::None;
  TypeContext &tc = getTypeContext();
  for (flow::Type *arm : unionType->getTypes()) {
    if (!flow::isIntegerKind(arm->info->getKind()) &&
        tc.canBeNumber(flowTypeToIRType(arm)))
      return llvh::None;
  }
  return result;
}

MaybeRawValue ESTreeIRGen::withIntegersOf(sema::Decl *decl, Value *value) {
  if (!getTypeContext().canBeBits32(value->getType()))
    return value;
  return {value, *integerKindOf(flowContext_.findDeclType(decl))};
}

Value *ESTreeIRGen::genExpressionSlowPath(
    ESTree::Node *expr,
    Identifier nameHint) {
  return toJS(genMaybeRawExpressionSlowPath(expr, nameHint, llvh::None));
}

bool ESTreeIRGen::onlyHasIntegersOf(flow::Type *type, flow::TypeKind kind) {
  auto partOnlyHas = [this, kind](flow::Type *part) {
    if (part->info->getKind() == kind)
      return true;
    if (auto *literal = llvh::dyn_cast<flow::NumberLiteralType>(part->info))
      return flow::integerKindContains(kind, literal->getValue());
    return !getTypeContext().canBeNumber(flowTypeToIRType(part));
  };
  if (auto *unionType = llvh::dyn_cast<flow::UnionType>(type->info))
    return llvh::all_of(unionType->getTypes(), partOnlyHas);
  return partOnlyHas(type);
}

bool ESTreeIRGen::isLiteralInSource(ESTree::Node *node) {
  llvh::SmallVector<ESTree::Node *, 4> worklist{node};
  while (!worklist.empty()) {
    ESTree::Node *n = worklist.pop_back_val();
    if (auto *negation = asNegation(kw_, n)) {
      worklist.push_back(negation->_argument);
    } else if (auto *c = llvh::dyn_cast<ESTree::ConditionalExpressionNode>(n)) {
      worklist.push_back(c->_consequent);
      worklist.push_back(c->_alternate);
    } else if (auto *seq = llvh::dyn_cast<ESTree::SequenceExpressionNode>(n)) {
      worklist.push_back(&seq->_expressions.back());
    } else if (!llvh::isa<ESTree::NumericLiteralNode>(n)) {
      return false;
    }
  }
  return true;
}

bool ESTreeIRGen::isIntegerOperand(ESTree::Node *node, flow::TypeKind kind) {
  flow::Type *type = flowContext_.getNodeTypeOrAny(node);
  Type irType = flowTypeToIRType(type);
  return irType.isNumberType() &&
      (getTypeContext().isSubsetOf(irType, irTypeOfInteger(kind)) ||
       (onlyHasIntegersOf(type, kind) && isLiteralInSource(node)));
}

void ESTreeIRGen::emitThrowTypeErrorIf(
    Value *condition,
    llvh::StringRef message) {
  Function *function = Builder.getFunction();
  BasicBlock *throwBlock = Builder.createBasicBlock(function);
  BasicBlock *continueBlock = Builder.createBasicBlock(function);
  Builder.createCondBranchInst(condition, throwBlock, continueBlock);
  Builder.setInsertionBlock(throwBlock);
  Builder.createThrowTypeErrorInst(Builder.getLiteralString(message));
  Builder.setInsertionBlock(continueBlock);
}

MaybeRawValue ESTreeIRGen::castToInteger(
    MaybeRawValue value,
    Type target,
    flow::TypeKind kind) {
  /// The message of CheckedTypeCastInst.
  static constexpr llvh::StringLiteral kCastFailed{"Checked cast failed"};

  TypeContext &tc = getTypeContext();
  const Type integerType = irTypeOfInteger(kind);

  if (!value.isRaw()) {
    Type type = value.getValue()->getType();
    if (tc.isSubsetOf(type, target))
      return value;
    // If its numbers are such integers, only the other parts are checked.
    if (tc.canBeNumber(type) &&
        tc.isSubsetOf(tc.intersectTy(type, Type::createNumber()), integerType))
      value = {toRaw(value), kind};
  }

  if (value.isRaw()) {
    Value *raw = value.getValue();
    if (value.getRawKind() == kind) {
      Type rawTarget = tc.numberToBits32(target);
      if (!tc.isSubsetOf(raw->getType(), rawTarget))
        raw = Builder.createCheckedTypeCastInst(raw, rawTarget);
      return {raw, kind};
    }
    if (raw->getType().isBits32Type()) {
      // From i32 to u32 or the reverse. The bits stay, and the highest one is
      // set exactly for the values that are not in the range of both.
      emitThrowTypeErrorIf(
          Builder.createBitsCompareInst(
              ValueKind::SLessInstKind, raw, Builder.getLiteralBits32(0)),
          kCastFailed);
      return {raw, kind};
    }
  }

  // An integer is checked by converting it to the integer type and back. The IR
  // cannot cast to an integer type, so check everything else before that.
  Value *number = toJS(value);
  Type wideTarget = tc.widenToNumber(target);
  if (!tc.isSubsetOf(number->getType(), wideTarget))
    number = Builder.createCheckedTypeCastInst(number, wideTarget);
  Value *result = rawToJS(Builder.createNumberToBits(number), kind);
  Value *differs;
  if (number->getType().isNumberType()) {
    differs = Builder.createFCompareInst(
        ValueKind::FNotEqualInstKind, result, number);
  } else {
    // Every other value is equal to itself.
    auto *compare = Builder.createBinaryOperatorInst(
        result, number, ValueKind::BinaryStrictlyNotEqualInstKind);
    compare->setType(Type::createBoolean());
    differs = compare;
  }
  emitThrowTypeErrorIf(differs, kCastFailed);
  return result;
}

Value *ESTreeIRGen::toCheckedRaw(MaybeRawValue value, flow::TypeKind kind) {
  if (value.isRaw())
    return value.getValue();
  if (auto *literal = llvh::dyn_cast<LiteralNumber>(value.getValue())) {
    if (flow::integerKindContains(kind, literal->getValue()))
      return toRaw(value);
  }
  TypeContext &tc = getTypeContext();
  Type type = value.getValue()->getType();
  Type target = tc.unionTy(
      tc.subtractTy(type, Type::createNumber()), irTypeOfInteger(kind));
  return toRaw(castToInteger(value, target, kind));
}

MaybeRawValue ESTreeIRGen::emitCheckedCast(
    MaybeRawValue value,
    flow::Type *type) {
  Type target = flowTypeToIRType(type);
  if (OptValue<flow::TypeKind> kind = integerKindOf(type))
    return castToInteger(value, target, *kind);
  return Builder.createCheckedTypeCastInst(toJS(value), target);
}

MaybeRawValue ESTreeIRGen::genCheckedCast(
    ESTree::Node *node,
    ESTree::Node *argument,
    Identifier nameHint) {
  flow::Type *type = flowContext_.getNodeTypeOrAny(node);
  OptValue<flow::TypeKind> kind = integerKindOf(type);
  if (!kind) {
    return Builder.createCheckedTypeCastInst(
        genExpression(argument, nameHint), flowTypeToIRType(type));
  }
  if (!onlyHasIntegersOf(flowContext_.getNodeTypeOrAny(argument), *kind))
    return emitCheckedCast(genMaybeRawExpression(argument, nameHint), type);
  // The number literals in the argument only have to be converted.
  return emitCheckedCast(
      {genRawExpression(argument, *kind, nameHint), *kind}, type);
}

Value *ESTreeIRGen::emitRawCondition(Value *value, flow::TypeKind rawKind) {
  // Do not test a union with raw integers itself: they would be compared like
  // the doubles with the same bits, which can all be treated as 0.
  if (!value->getType().isBits32Type())
    return rawToJS(value, rawKind);
  return Builder.createBitsCompareInst(
      ValueKind::BNeqInstKind, value, Builder.getLiteralBits32(0));
}

Value *ESTreeIRGen::emitRawShortCircuit(
    LogicalAssignmentOp op,
    Value *left,
    flow::TypeKind rawKind,
    BasicBlock *evalRightBlock,
    BasicBlock *continueBlock,
    BasicBlock *&leftBlock) {
  leftBlock = Builder.getInsertionBlock();
  if (op == LogicalAssignmentOp::ShortCircuitAndKind) {
    Builder.createCondBranchInst(
        emitRawCondition(left, rawKind), evalRightBlock, continueBlock);
    return left;
  }

  // The left operand is not selected if it is null or undefined.
  Type definedType =
      getTypeContext().subtractTy(left->getType(), Type::createNullOrUndef());
  if (definedType.isNoType()) {
    Builder.createBranchInst(evalRightBlock);
    return nullptr;
  }
  BasicBlock *selectLeftBlock = continueBlock;
  if (definedType != left->getType())
    selectLeftBlock = Builder.createBasicBlock(Builder.getFunction());

  if (op == LogicalAssignmentOp::ShortCircuitOrKind) {
    Builder.createCondBranchInst(
        emitRawCondition(left, rawKind), selectLeftBlock, evalRightBlock);
  } else {
    // Use == instead of === to account for both values at once.
    auto *isNullish = Builder.createBinaryOperatorInst(
        left, Builder.getLiteralNull(), ValueKind::BinaryEqualInstKind);
    isNullish->setType(Type::createBoolean());
    Builder.createCondBranchInst(isNullish, evalRightBlock, selectLeftBlock);
  }
  if (selectLeftBlock == continueBlock)
    return left;

  Builder.setInsertionBlock(selectLeftBlock);
  Value *defined = Builder.createUnionNarrowTrustedInst(left, definedType);
  Builder.createBranchInst(continueBlock);
  leftBlock = selectLeftBlock;
  return defined;
}

Value *ESTreeIRGen::genRawLogicalOperation(
    LogicalAssignmentOp op,
    Value *left,
    ESTree::Node *right,
    LReference *assignTo,
    flow::TypeKind rawKind) {
  BasicBlock *evalRightBlock = Builder.createBasicBlock(Builder.getFunction());
  BasicBlock *continueBlock = Builder.createBasicBlock(Builder.getFunction());
  PhiInst::ValueListType values;
  PhiInst::BasicBlockListType blocks;

  BasicBlock *leftBlock;
  if (Value *selected = emitRawShortCircuit(
          op, left, rawKind, evalRightBlock, continueBlock, leftBlock)) {
    values.push_back(selected);
    blocks.push_back(leftBlock);
  }

  Builder.setInsertionBlock(evalRightBlock);
  Value *rightValue = genRawExpression(right, rawKind);
  if (assignTo)
    assignTo->emitStore({rightValue, rawKind});
  values.push_back(rightValue);
  blocks.push_back(Builder.getInsertionBlock());
  Builder.createBranchInst(continueBlock);

  Builder.setInsertionBlock(continueBlock);
  return Builder.createPhiInst(values, blocks);
}

Value *ESTreeIRGen::genRawLogicalExpression(
    ESTree::LogicalExpressionNode *logical,
    flow::TypeKind rawKind) {
  UniqueString *oper = logical->_operator;
  LogicalAssignmentOp op = oper == kw_.identLogicalAnd
      ? LogicalAssignmentOp::ShortCircuitAndKind
      : oper == kw_.identLogicalOr ? LogicalAssignmentOp::ShortCircuitOrKind
                                   : LogicalAssignmentOp::NullishCoalesceKind;
  return genRawLogicalOperation(
      op,
      genRawExpression(logical->_left, rawKind),
      logical->_right,
      /* assignTo */ nullptr,
      rawKind);
}

//===----------------------------------------------------------------------===//
// Operators

void ESTreeIRGen::checkIntegerOverflow(
    Value *result,
    Value *exact,
    flow::TypeKind kind) {
  emitThrowTypeErrorIf(
      Builder.createFCompareInst(
          ValueKind::FNotEqualInstKind, rawToJS(result, kind), exact),
      "Integer overflow");
}

/// \return the instruction that does \p op, which is `+`, `-` or `*` of
///   BinaryOperatorInst, on raw integers, and the one that does it on numbers.
static std::pair<ValueKind, ValueKind> getArithmeticKinds(ValueKind op) {
  switch (op) {
    case ValueKind::BinaryAddInstKind:
      return {ValueKind::BAddInstKind, ValueKind::FAddInstKind};
    case ValueKind::BinarySubtractInstKind:
      return {ValueKind::BSubInstKind, ValueKind::FSubtractInstKind};
    case ValueKind::BinaryMultiplyInstKind:
      return {ValueKind::BMulInstKind, ValueKind::FMultiplyInstKind};
    default:
      llvm_unreachable("invalid operator");
  }
}

Value *ESTreeIRGen::emitIntegerArithmetic(
    ValueKind op,
    Value *left,
    Value *right,
    flow::TypeKind kind) {
  auto [rawOp, numberOp] = getArithmeticKinds(op);
  Value *result = Builder.createBitsBinaryInst(rawOp, left, right);
  if (Mod->getContext().getCodeGenerationSettings().checkIntegerOverflow) {
    // If the product needs more than 53 bits, it is rounded, but still not in
    // the range.
    Value *leftNumber = rawToJS(left, kind);
    checkIntegerOverflow(
        result,
        Builder.createFBinaryMathInst(
            numberOp, leftNumber, rawToJS(right, kind)),
        kind);
  }
  return result;
}

Value *ESTreeIRGen::emitIntegerNegation(Value *value, flow::TypeKind kind) {
  Value *result = Builder.createBitsBinaryInst(
      ValueKind::BSubInstKind, Builder.getLiteralBits32(0), value);
  if (Mod->getContext().getCodeGenerationSettings().checkIntegerOverflow) {
    checkIntegerOverflow(
        result,
        Builder.createFUnaryMathInst(
            ValueKind::FNegateKind, rawToJS(value, kind)),
        kind);
  }
  return result;
}

bool isBitOperation(ValueKind kind) {
  switch (kind) {
    case ValueKind::BinaryLeftShiftInstKind:
    case ValueKind::BinaryRightShiftInstKind:
    case ValueKind::BinaryUnsignedRightShiftInstKind:
    case ValueKind::BinaryOrInstKind:
    case ValueKind::BinaryXorInstKind:
    case ValueKind::BinaryAndInstKind:
      return true;
    default:
      return false;
  }
}

/// \return the operation on raw integers for \p op, a bit operation of
///   BinaryOperatorInst.
static ValueKind getRawBitOperation(ValueKind op) {
  switch (op) {
    case ValueKind::BinaryLeftShiftInstKind:
      return ValueKind::BShlInstKind;
    case ValueKind::BinaryRightShiftInstKind:
      return ValueKind::SShrInstKind;
    case ValueKind::BinaryUnsignedRightShiftInstKind:
      return ValueKind::UShrInstKind;
    case ValueKind::BinaryOrInstKind:
      return ValueKind::BOrInstKind;
    case ValueKind::BinaryXorInstKind:
      return ValueKind::BXorInstKind;
    case ValueKind::BinaryAndInstKind:
      return ValueKind::BAndInstKind;
    default:
      llvm_unreachable("invalid bit operation");
  }
}

MaybeRawValue ESTreeIRGen::tryGenIntegerBinary(
    ESTree::BinaryExpressionNode *bin,
    OptValue<flow::TypeKind> rawKind) {
  // `#name in object`.
  if (llvh::isa<ESTree::PrivateNameNode>(bin->_left))
    return nullptr;
  if (bin->_operator == kw_.identPlus || bin->_operator == kw_.identMinus)
    return genIntegerChain(ESTree::linearizeLeft(bin, {"+", "-"}), rawKind);

  ValueKind op = BinaryOperatorInst::parseOperator(bin->_operator->str());
  if (rawKind) {
    return genIntegerOperation(
        op, bin->_left, /* loadedLeft */ nullptr, bin->_right, *rawKind);
  }
  if (isBitOperation(op)) {
    Value *left = genNumberBitOperand(bin->_left);
    return Builder.createBinaryOperatorInst(
        left, genNumberBitOperand(bin->_right), op);
  }
  return tryGenRawComparison(op, bin->_left, bin->_right);
}

MaybeRawValue ESTreeIRGen::genIntegerOperation(
    ValueKind op,
    ESTree::Node *left,
    const MaybeRawValue *loadedLeft,
    ESTree::Node *right,
    flow::TypeKind kind) {
  switch (op) {
    case ValueKind::BinaryAddInstKind:
    case ValueKind::BinarySubtractInstKind:
    case ValueKind::BinaryMultiplyInstKind: {
      Value *l = loadedLeft ? toCheckedRaw(*loadedLeft, kind)
                            : genRawExpression(left, kind);
      Value *r = genRawExpression(right, kind);
      return {emitIntegerArithmetic(op, l, r, kind), kind};
    }
    case ValueKind::BinaryModuloInstKind: {
      Value *l = loadedLeft ? toCheckedRaw(*loadedLeft, kind)
                            : genRawExpression(left, kind);
      // The divisor has the type of a literal, but can be any number if it does
      // not come from the source.
      Value *divisor = genExpression(right);
      if (auto *literal = llvh::dyn_cast<LiteralNumber>(divisor)) {
        assert(
            literal->getValue() != 0 &&
            flow::integerKindContains(kind, literal->getValue()) &&
            "the literal does not have its type");
        return {
            Builder.createBitsBinaryInst(
                ValueKind::UModInstKind,
                l,
                Builder.getLiteralBits32(
                    static_cast<uint32_t>(literal->getValue()))),
            kind};
      }
      Value *result = Builder.createFBinaryMathInst(
          ValueKind::FModuloInstKind, rawToJS(l, kind), divisor);
      return castToInteger(result, irTypeOfInteger(kind), kind);
    }
    default:
      break;
  }

  // The type of the result in JavaScript.
  const flow::TypeKind jsKind =
      op == ValueKind::BinaryUnsignedRightShiftInstKind ? flow::TypeKind::UInt32
                                                        : flow::TypeKind::Int32;
  auto isNumber = [this](ESTree::Node *node) {
    return flowTypeToIRType(flowContext_.getNodeTypeOrAny(node)).isNumberType();
  };
  Value *result;
  if (isNumber(left) && isNumber(right)) {
    Value *l = loadedLeft ? toRaw(*loadedLeft) : genRawBitOperand(left);
    result = Builder.createBitsBinaryInst(
        getRawBitOperation(op), l, genRawBitOperand(right));
  } else {
    // An operand of type `any` can be an object, whose conversion runs code, or
    // a BigInt, for which the operation throws.
    Value *l = loadedLeft ? toJS(*loadedLeft) : genNumberBitOperand(left);
    result = toRaw(Builder.createUnionNarrowTrustedInst(
        Builder.createBinaryOperatorInst(l, genNumberBitOperand(right), op),
        irTypeOfInteger(jsKind)));
  }
  // The checker chose the other type if a literal keeps the result in the range
  // of both types: the mask of `&`, or the count of `>>>`.
  auto isLiteralFrom = [this](ESTree::Node *node, int32_t min) {
    if (!isLiteralInSource(node))
      return false;
    return flow::isNumberLiteralWhere(
        flowContext_.getNodeTypeOrAny(node), [min](double value) {
          return value >= min && value <= std::numeric_limits<int32_t>::max();
        });
  };
  if (kind == jsKind ||
      (op == ValueKind::BinaryAndInstKind
           ? isLiteralFrom(left, 0) || isLiteralFrom(right, 0)
           : isLiteralFrom(right, 1)))
    return {result, kind};
  return castToInteger({result, jsKind}, irTypeOfInteger(kind), kind);
}

MaybeRawValue ESTreeIRGen::genIntegerChain(
    llvh::ArrayRef<ESTree::BinaryExpressionNode *> chain,
    OptValue<flow::TypeKind> rawKind) {
  auto getRawKind = [this, chain, rawKind](ESTree::BinaryExpressionNode *e) {
    return e == chain.back() ? rawKind
                             : integerKindOf(flowContext_.findNodeType(e));
  };

  MaybeRawValue result = genMaybeRawExpression(
      chain[0]->_left, Identifier{}, getRawKind(chain[0]));
  for (ESTree::BinaryExpressionNode *e : chain) {
    OptValue<flow::TypeKind> kind = getRawKind(e);
    MaybeRawValue right = genMaybeRawExpression(e->_right, Identifier{}, kind);
    Builder.setLocation(e->getDebugLoc());
    ValueKind op = BinaryOperatorInst::parseOperator(e->_operator->str());
    if (kind) {
      Value *l = toCheckedRaw(result, *kind);
      Value *r = toCheckedRaw(right, *kind);
      result = {emitIntegerArithmetic(op, l, r, *kind), *kind};
    } else {
      Value *left = toJS(result);
      result = Builder.createBinaryOperatorInst(left, toJS(right), op);
    }
  }
  return result;
}

Value *ESTreeIRGen::tryGenRawComparison(
    ValueKind op,
    ESTree::Node *left,
    ESTree::Node *right) {
  if (op < ValueKind::BinaryEqualInstKind ||
      op > ValueKind::BinaryGreaterThanOrEqualInstKind)
    return nullptr;
  flow::Type *leftType = flowContext_.findNodeType(left);
  flow::Type *rightType = flowContext_.findNodeType(right);
  if (!leftType || !rightType)
    return nullptr;
  OptValue<flow::TypeKind> kind = integerKindOf(leftType);
  if (!kind)
    kind = integerKindOf(rightType);
  if (!kind)
    return nullptr;

  TypeContext &tc = getTypeContext();
  auto isNullish = [this, &tc](flow::Type *type) {
    return tc.isSubsetOf(flowTypeToIRType(type), Type::createNullOrUndef());
  };
  if (op <= ValueKind::BinaryStrictlyNotEqualInstKind &&
      (isNullish(leftType) || isNullish(rightType))) {
    // This only looks at the tag.
    Value *l = genMaybeRawExpression(left).getValue();
    Value *r = genMaybeRawExpression(right).getValue();
    auto *result = Builder.createBinaryOperatorInst(l, r, op);
    result->setType(Type::createBoolean());
    return result;
  }

  if (!isIntegerOperand(left, *kind) || !isIntegerOperand(right, *kind))
    return nullptr;

  Value *l = genRawExpression(left, *kind);
  Value *r = genRawExpression(right, *kind);
  const bool isSigned = *kind == flow::TypeKind::Int32;
  const ValueKind less =
      isSigned ? ValueKind::SLessInstKind : ValueKind::ULessInstKind;
  const ValueKind lessEq =
      isSigned ? ValueKind::SLessEqInstKind : ValueKind::ULessEqInstKind;
  switch (op) {
    case ValueKind::BinaryEqualInstKind:
    case ValueKind::BinaryStrictlyEqualInstKind:
      return Builder.createBitsCompareInst(ValueKind::BEqInstKind, l, r);
    case ValueKind::BinaryNotEqualInstKind:
    case ValueKind::BinaryStrictlyNotEqualInstKind:
      return Builder.createBitsCompareInst(ValueKind::BNeqInstKind, l, r);
    case ValueKind::BinaryLessThanInstKind:
      return Builder.createBitsCompareInst(less, l, r);
    case ValueKind::BinaryLessThanOrEqualInstKind:
      return Builder.createBitsCompareInst(lessEq, l, r);
    case ValueKind::BinaryGreaterThanInstKind:
      return Builder.createBitsCompareInst(less, r, l);
    case ValueKind::BinaryGreaterThanOrEqualInstKind:
      return Builder.createBitsCompareInst(lessEq, r, l);
    default:
      llvm_unreachable("invalid comparison");
  }
}

//===----------------------------------------------------------------------===//
// Operands of bit operations

/// \return \p node if it is `+`, `-` or `*` with two operands, and null
///   otherwise.
static ESTree::BinaryExpressionNode *asArithmetic(
    const Keywords &kw,
    ESTree::Node *node) {
  auto *binary = llvh::dyn_cast<ESTree::BinaryExpressionNode>(node);
  return binary &&
          (binary->_operator == kw.identPlus ||
           binary->_operator == kw.identMinus ||
           binary->_operator == kw.identStar)
      ? binary
      : nullptr;
}

/// \return the operations that compute \p node, `+`, `-` or `*`, along its left
///   operands. The first one has the leftmost operand, and the result of each
///   is the left operand of the next. This handles long chains without
///   recursion.
static llvh::SmallVector<ESTree::BinaryExpressionNode *, 1> getChain(
    ESTree::BinaryExpressionNode *node) {
  return ESTree::linearizeLeft(node, {"+", "-", "*"});
}

IntegerBound ESTreeIRGen::getIntegerBound(ESTree::Node *node) {
  if (auto *negation = asNegation(kw_, node))
    return getIntegerBound(negation->_argument);
  if (auto *arithmetic = asArithmetic(kw_, node)) {
    auto chain = getChain(arithmetic);
    IntegerBound bound = getIntegerBound(chain[0]->_left);
    for (ESTree::BinaryExpressionNode *e : chain) {
      if (!bound)
        return {};
      IntegerBound rightBound = getIntegerBound(e->_right);
      bound = e->_operator == kw_.identStar
          ? IntegerBound::product(bound, rightBound)
          : IntegerBound::sum(bound, rightBound);
    }
    return bound;
  }

  flow::Type *type = flowContext_.getNodeTypeOrAny(node);
  if (OptValue<flow::TypeKind> kind = integerKindOf(type)) {
    return IntegerBound{
        *kind == flow::TypeKind::Int32 ? uint64_t{1} << 31
                                       : (uint64_t{1} << 32) - 1};
  }
  // The largest of the number literals.
  auto getLiteralBound = [](flow::Type *part) {
    auto *literal = llvh::dyn_cast<flow::NumberLiteralType>(part->info);
    return literal ? IntegerBound::of(literal->getValue()) : IntegerBound{};
  };
  if (!isLiteralInSource(node))
    return {};
  auto *unionType = llvh::dyn_cast<flow::UnionType>(type->info);
  if (!unionType)
    return getLiteralBound(type);
  IntegerBound result{0};
  for (flow::Type *arm : unionType->getTypes()) {
    IntegerBound bound = getLiteralBound(arm);
    if (!bound)
      return {};
    if (bound.getMagnitude() > result.getMagnitude())
      result = bound;
  }
  return result;
}

Value *ESTreeIRGen::genRawBitOperand(ESTree::Node *operand) {
  // Raw integers only have the low bits of a sum, so either the operand is
  // computed on them, or no part of it: `((a + b) * c) | 0` needs the whole sum
  // if the product is rounded. If the result has a bound, so have its parts.
  if ((asNegation(kw_, operand) || asArithmetic(kw_, operand)) &&
      !getIntegerBound(operand))
    return toRaw(genDoubleArithmetic(operand));
  return genWrappingArithmetic(operand);
}

Value *ESTreeIRGen::genWrappingArithmetic(ESTree::Node *node) {
  if (auto *negation = asNegation(kw_, node)) {
    Value *argument = genWrappingArithmetic(negation->_argument);
    return Builder.createBitsBinaryInst(
        ValueKind::BSubInstKind, Builder.getLiteralBits32(0), argument);
  }
  auto *arithmetic = asArithmetic(kw_, node);
  if (!arithmetic) {
    // If the node selects one of several number literals, they are raw too.
    for (flow::TypeKind kind :
         {flow::TypeKind::Int32, flow::TypeKind::UInt32}) {
      if (isIntegerOperand(node, kind))
        return genRawExpression(node, kind);
    }
    return toRaw(genMaybeRawExpression(node));
  }

  auto chain = getChain(arithmetic);
  Value *result = genWrappingArithmetic(chain[0]->_left);
  for (ESTree::BinaryExpressionNode *e : chain) {
    Value *right = genWrappingArithmetic(e->_right);
    ValueKind op = BinaryOperatorInst::parseOperator(e->_operator->str());
    result = Builder.createBitsBinaryInst(
        getArithmeticKinds(op).first, result, right);
  }
  return result;
}

/// \return whether \p operand, an operand of a bit operation, computes a value
///   of an integer type.
static bool hasIntegerArithmetic(
    const Keywords &kw,
    flow::FlowContext &flowContext,
    ESTree::Node *operand) {
  llvh::SmallVector<ESTree::Node *, 4> worklist{operand};
  while (!worklist.empty()) {
    ESTree::Node *node = worklist.pop_back_val();
    auto *negation = asNegation(kw, node);
    auto *arithmetic = asArithmetic(kw, node);
    if (!negation && !arithmetic)
      continue;
    flow::Type *type = flowContext.findNodeType(node);
    // Untyped code has no integer types.
    if (!type)
      return false;
    if (flow::isIntegerKind(type->info->getKind()))
      return true;
    if (negation) {
      worklist.push_back(negation->_argument);
    } else {
      worklist.push_back(arithmetic->_left);
      worklist.push_back(arithmetic->_right);
    }
  }
  return false;
}

Value *ESTreeIRGen::genNumberBitOperand(ESTree::Node *operand) {
  return hasIntegerTypes_ && hasIntegerArithmetic(kw_, flowContext_, operand)
      ? genDoubleArithmetic(operand)
      : genExpression(operand);
}

Value *ESTreeIRGen::genDoubleArithmetic(ESTree::Node *node) {
  if (auto *negation = asNegation(kw_, node)) {
    Value *argument = genDoubleArithmetic(negation->_argument);
    if (argument->getType().isNumberType())
      return Builder.createFUnaryMathInst(ValueKind::FNegateKind, argument);
    return enforceExprType(
        Builder.createUnaryOperatorInst(
            argument, ValueKind::UnaryMinusInstKind),
        node);
  }
  auto *arithmetic = asArithmetic(kw_, node);
  if (!arithmetic)
    return genExpression(node);

  auto chain = getChain(arithmetic);
  Value *result = genDoubleArithmetic(chain[0]->_left);
  for (ESTree::BinaryExpressionNode *e : chain) {
    Value *right = genDoubleArithmetic(e->_right);
    ValueKind op = BinaryOperatorInst::parseOperator(e->_operator->str());
    if (result->getType().isNumberType() && right->getType().isNumberType()) {
      result = Builder.createFBinaryMathInst(
          getArithmeticKinds(op).second, result, right);
    } else {
      result = enforceExprType(
          Builder.createBinaryOperatorInst(result, right, op), e);
    }
  }
  return result;
}

} // namespace irgen
} // namespace hermes
