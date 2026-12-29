/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "ESTreeIRGen.h"

namespace hermes {
namespace irgen {

/// \return the IR type of a JavaScript value of the integer type \p kind.
static Type irTypeOfInteger(flow::TypeKind kind) {
  return kind == flow::TypeKind::Int32 ? Type::createInt32()
                                       : Type::createUint32();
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

} // namespace irgen
} // namespace hermes
