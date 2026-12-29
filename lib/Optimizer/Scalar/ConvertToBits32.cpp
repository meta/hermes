/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// Compute on raw integers instead of numbers where that is cheaper.
///
/// 1. Find the operations that give the same result on raw integers: the
///    candidates. An operation on integers whose result can be larger than 32
///    bits, like `a + b`, is only one if nothing but the low 32 bits of the
///    result is used.
/// 2. Candidates that use each other form a web. All of it is converted or
///    nothing, so that the webs do not depend on each other.
/// 3. Find out where a web needs conversions between numbers and raw integers.
/// 4. Convert the web if it then costs less than now. The costs come from the
///    backend.
//===----------------------------------------------------------------------===//

#define DEBUG_TYPE "converttobits32"

#include "hermes/AST/Context.h"
#include "hermes/IR/Analysis.h"
#include "hermes/IR/CFG.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"
#include "hermes/IR/IntegerBound.h"
#include "hermes/Optimizer/PassManager/Pass.h"
#include "hermes/Support/Statistic.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallPtrSet.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

using namespace hermes;

STATISTIC(NumConverted, "Number of webs converted to raw integers");
STATISTIC(NumRejected, "Number of webs that are cheaper on numbers");

namespace {

/// An operation on numbers, described by the one on raw integers that can
/// replace it.
struct Operation {
  /// What the operation needs from its operands and users.
  enum class Group : uint8_t {
    Phi,
    /// AsInt32Inst, AsUint32Inst or NumberToBitsInst. On raw integers, nothing
    /// is left of it.
    Conversion,
    /// Another operation that converts its operands with ToInt32.
    Bitwise,
    /// The remainder of an unsigned integer and a literal.
    Modulo,
    Comparison,
    /// An operation whose result can have more than 32 bits.
    Arithmetic,
  };
  Group group;
  /// The kind of the raw instruction, unless this is a phi or conversion.
  ValueKind kind{};
  /// The operands of the raw instruction, as numbers. A phi has none here, and
  /// a conversion only the left one.
  Value *left = nullptr;
  Value *right = nullptr;
  /// How the result is converted back to the number that it was.
  ValueKind conversionKind = ValueKind::SBitsToNumberInstKind;
  /// Whether the result is a number. If not, it is the boolean of a comparison
  /// or already a raw integer, so it needs no conversion.
  bool returnsNumber = true;
};

/// An instruction that can be computed on raw integers.
struct Candidate {
  Instruction *inst;
  Operation operation;
  /// Whether it turned out that a user needs the whole number.
  bool removed = false;
  /// The index of another candidate of the same web, or of this one. After
  /// collectWebs(), it is the same for all members of a web.
  unsigned parent;
  /// The raw value that replaces it, once the web is being converted.
  Value *rawValue = nullptr;
};

/// Where a web needs conversions.
struct WebConversions {
  /// The numbers that come into the web, and the blocks that convert them.
  llvh::DenseSet<std::pair<Value *, BasicBlock *>> inputs{};
  /// The members that are also used as numbers.
  std::vector<unsigned> results{};
  /// The conversions to numbers that nothing uses any more after this.
  llvh::SmallPtrSet<BitsToNumberInst *, 4> unused{};
};

/// Converts the operations of one function.
class ConvertToBits32Impl {
  Function *const F_;
  IRBuilder builder_;
  TypeContext &typeCtx_;
  const Bits32Costs &costs_;

  /// The blocks in post order.
  std::vector<BasicBlock *> postOrder_{};
  /// The candidates, in reverse post order of their blocks.
  std::vector<Candidate> candidates_{};
  /// The index of each candidate. Those that have been replaced stay here. A
  /// new instruction can get the address of one, but none is ever looked up: it
  /// is not an operand or user of the webs that are left.
  llvh::DenseMap<const Value *, unsigned> candidateIndex_{};
  /// The bounds of the arithmetic operations that have one.
  llvh::DenseMap<const Value *, IntegerBound> bounds_{};
  /// The dominator tree and the loops, if there are any loops. Most webs can be
  /// decided without them, so findLoops() is only called when they are needed.
  llvh::Optional<DominanceInfo> dominance_{};
  llvh::Optional<LoopAnalysis> loops_{};
  bool hasFoundLoops_ = false;

 public:
  ConvertToBits32Impl(Function *F, const Bits32Costs &costs)
      : F_(F),
        builder_(F),
        typeCtx_(builder_.getTypeContext()),
        costs_(costs) {}

  /// Convert each web for which that is cheaper.
  /// \return whether there is one.
  bool run();

 private:
  /// \return whether all numbers of type \p type are in the range of a signed
  ///   or of an unsigned integer.
  bool isInteger(Type type) const {
    return typeCtx_.isSubsetOf(type, Type::createInt32()) ||
        typeCtx_.isSubsetOf(type, Type::createUint32());
  }

  /// \return the operation on raw integers for \p inst, if it is an operation
  ///   on numbers that has one. This does not look at other instructions.
  llvh::Optional<Operation> getOperation(Instruction *inst);

  /// \return the bound of \p value, if it is an integer that has one.
  IntegerBound getBound(Value *value) const;

  /// \return the bound of the result of \p op, an arithmetic operation.
  IntegerBound getArithmeticBound(const Operation &op) const {
    IntegerBound left = getBound(op.left);
    IntegerBound right = getBound(op.right);
    return op.kind == ValueKind::BMulInstKind
        ? IntegerBound::product(left, right)
        : IntegerBound::sum(left, right);
  }

  /// \return whether \p inst converts numbers, inside or as a conversion, so
  ///   that a web with it can be cheaper on raw integers. No other web can.
  bool hasConversions(Instruction *inst);

  /// Find the candidates by what is known from their operands.
  void collectCandidates();

  /// Remove the arithmetic operations of which more than the low 32 bits are
  /// used.
  void removeArithmetic();

  /// \return the index of \p value in \c candidates_, or none if it is no
  ///   candidate.
  llvh::Optional<unsigned> getCandidate(const Value *value) const {
    auto it = candidateIndex_.find(value);
    if (it == candidateIndex_.end() || candidates_[it->second].removed)
      return llvh::None;
    return it->second;
  }

  /// \return the number of operands that candidate \p index has as an
  ///   operation on raw integers.
  unsigned getNumOperands(unsigned index) const;

  /// \return operand \p operand of candidate \p index, as a number.
  Value *getOperand(unsigned index, unsigned operand) const;

  /// \return the candidate that stands for the web of candidate \p index.
  unsigned findWeb(unsigned index);

  /// \return the webs, as indices of their members in ascending order.
  std::vector<std::vector<unsigned>> collectWebs();

  /// Find out where \p web needs conversions.
  WebConversions planConversions(llvh::ArrayRef<unsigned> web) const;

  /// Fill \c dominance_ and \c loops_ if there is a loop.
  void findLoops();

  /// \return how often a cost in \p BB counts.
  int getWeight(const BasicBlock *BB) const {
    return loops_ && loops_->isBlockInLoop(BB) ? 8 : 1;
  }

  /// \return the block that \p number, which is used in \p BB, is converted in
  ///   if CodeMotion moves the conversion out of as many loops as it can.
  const BasicBlock *getBlockAfterHoisting(
      const Value *number,
      const BasicBlock *BB) const;

  /// \return the cost of the conversion of \p number to a raw integer.
  int getConversionCost(const Value *number) const {
    return isInteger(number->getType()) ? costs_.exactConversion
                                        : costs_.checkedConversion;
  }

  /// \return the cost of candidate \p index on numbers, without a loop.
  int getCostOnNumbers(unsigned index) const;

  /// \return whether \p web is cheaper on raw integers, with \p conversions.
  bool isCheaperOnBits(
      llvh::ArrayRef<unsigned> web,
      const WebConversions &conversions);

  /// \return \p number, a number, as a raw integer. A new conversion is
  ///   inserted at the current position.
  Value *toBits(Value *number);

  /// Compute \p web on raw integers. Every use of a number that comes into it
  /// gets a conversion of its own. CSE removes those that another one
  /// dominates.
  void convert(llvh::ArrayRef<unsigned> web, const WebConversions &conversions);
};

llvh::Optional<Operation> ConvertToBits32Impl::getOperation(Instruction *inst) {
  using Group = Operation::Group;

  auto isNumber = [inst](unsigned index) {
    return inst->getOperand(index)->getType().isNumberType();
  };
  /// \return the operation for an instruction with one operand and a literal.
  auto unary = [&](Group group,
                   ValueKind kind,
                   double right) -> llvh::Optional<Operation> {
    if (!isNumber(0))
      return llvh::None;
    return Operation{
        group, kind, inst->getOperand(0), builder_.getLiteralNumber(right)};
  };
  /// \return the operation for an instruction with two operands.
  auto binary = [&](Group group,
                    ValueKind kind,
                    bool swap = false) -> llvh::Optional<Operation> {
    if (!isNumber(0) || !isNumber(1))
      return llvh::None;
    return Operation{
        group, kind, inst->getOperand(swap), inst->getOperand(!swap)};
  };
  /// \return \p operation with a result that is an unsigned integer.
  auto withUnsignedResult = [](llvh::Optional<Operation> operation) {
    if (operation)
      operation->conversionKind = ValueKind::UBitsToNumberInstKind;
    return operation;
  };
  /// \return the operation for a comparison. The kind depends on whether the
  ///   operands are signed or unsigned.
  auto compare = [&](ValueKind ifSigned,
                     ValueKind ifUnsigned,
                     bool swap = false) -> llvh::Optional<Operation> {
    Type left = inst->getOperand(0)->getType();
    Type right = inst->getOperand(1)->getType();
    auto areWithin = [&](Type type) {
      return typeCtx_.isSubsetOf(left, type) &&
          typeCtx_.isSubsetOf(right, type);
    };
    if (!isNumber(0) || !isNumber(1))
      return llvh::None;
    llvh::Optional<Operation> operation;
    if (areWithin(Type::createInt32()))
      operation = binary(Group::Comparison, ifSigned, swap);
    else if (areWithin(Type::createUint32()))
      operation = binary(Group::Comparison, ifUnsigned, swap);
    if (operation)
      operation->returnsNumber = false;
    return operation;
  };

  switch (inst->getKind()) {
    case ValueKind::PhiInstKind: {
      auto *phi = llvh::cast<PhiInst>(inst);
      if (!phi->getType().isNumberType() || !isInteger(phi->getType()))
        return llvh::None;
      for (unsigned i = 0, e = phi->getNumEntries(); i < e; ++i) {
        // In code that is never executed, the types can contradict each other.
        if (!phi->getEntry(i).first->getType().isNumberType())
          return llvh::None;
      }
      Operation operation{Group::Phi};
      if (!typeCtx_.isSubsetOf(phi->getType(), Type::createInt32()))
        operation.conversionKind = ValueKind::UBitsToNumberInstKind;
      return operation;
    }

    case ValueKind::AsInt32InstKind:
    case ValueKind::AsUint32InstKind:
    case ValueKind::NumberToBitsInstKind: {
      if (!isNumber(0))
        return llvh::None;
      Operation operation{Group::Conversion};
      operation.left = inst->getOperand(0);
      if (inst->getKind() == ValueKind::AsUint32InstKind)
        operation.conversionKind = ValueKind::UBitsToNumberInstKind;
      operation.returnsNumber = !llvh::isa<NumberToBitsInst>(inst);
      return operation;
    }

    case ValueKind::UnaryTildeInstKind:
      return unary(Group::Bitwise, ValueKind::BXorInstKind, -1);
    case ValueKind::BinaryOrInstKind:
      return binary(Group::Bitwise, ValueKind::BOrInstKind);
    case ValueKind::BinaryAndInstKind:
      return binary(Group::Bitwise, ValueKind::BAndInstKind);
    case ValueKind::BinaryXorInstKind:
      return binary(Group::Bitwise, ValueKind::BXorInstKind);
    case ValueKind::BinaryLeftShiftInstKind:
      return binary(Group::Bitwise, ValueKind::BShlInstKind);
    case ValueKind::BinaryRightShiftInstKind:
      return binary(Group::Bitwise, ValueKind::SShrInstKind);
    case ValueKind::BinaryUnsignedRightShiftInstKind:
      return withUnsignedResult(
          binary(Group::Bitwise, ValueKind::UShrInstKind));
    case ValueKind::ImulInstKind:
      return binary(Group::Bitwise, ValueKind::BMulInstKind);

    case ValueKind::FModuloInstKind:
    case ValueKind::BinaryModuloInstKind: {
      Value *left = inst->getOperand(0);
      auto *divisor = llvh::dyn_cast<LiteralNumber>(inst->getOperand(1));
      if (!divisor || !left->getType().isNumberType() ||
          !typeCtx_.isSubsetOf(left->getType(), Type::createUint32()))
        return llvh::None;
      // The sign of the result is that of the dividend, so that of the divisor
      // does not matter.
      LiteralNumber *magnitude =
          builder_.getLiteralNumber(std::fabs(divisor->getValue()));
      if (!magnitude->isUInt32Representible() || magnitude->getValue() == 0)
        return llvh::None;
      return withUnsignedResult(
          Operation{Group::Modulo, ValueKind::UModInstKind, left, magnitude});
    }

    case ValueKind::FAddInstKind:
    case ValueKind::BinaryAddInstKind:
      return binary(Group::Arithmetic, ValueKind::BAddInstKind);
    case ValueKind::FSubtractInstKind:
    case ValueKind::BinarySubtractInstKind:
      return binary(Group::Arithmetic, ValueKind::BSubInstKind);
    case ValueKind::FMultiplyInstKind:
    case ValueKind::BinaryMultiplyInstKind:
      return binary(Group::Arithmetic, ValueKind::BMulInstKind);
    case ValueKind::UnaryIncInstKind:
      return unary(Group::Arithmetic, ValueKind::BAddInstKind, 1);
    case ValueKind::UnaryDecInstKind:
      return unary(Group::Arithmetic, ValueKind::BSubInstKind, 1);
    case ValueKind::FNegateKind:
    case ValueKind::UnaryMinusInstKind: {
      // 0 - x.
      auto operation = unary(Group::Arithmetic, ValueKind::BSubInstKind, 0);
      if (operation)
        std::swap(operation->left, operation->right);
      return operation;
    }

    case ValueKind::FEqualInstKind:
    case ValueKind::BinaryEqualInstKind:
    case ValueKind::BinaryStrictlyEqualInstKind:
      return compare(ValueKind::BEqInstKind, ValueKind::BEqInstKind);
    case ValueKind::FNotEqualInstKind:
    case ValueKind::BinaryNotEqualInstKind:
    case ValueKind::BinaryStrictlyNotEqualInstKind:
      return compare(ValueKind::BNeqInstKind, ValueKind::BNeqInstKind);
    case ValueKind::FLessThanInstKind:
    case ValueKind::BinaryLessThanInstKind:
      return compare(ValueKind::SLessInstKind, ValueKind::ULessInstKind);
    case ValueKind::FLessThanOrEqualInstKind:
    case ValueKind::BinaryLessThanOrEqualInstKind:
      return compare(ValueKind::SLessEqInstKind, ValueKind::ULessEqInstKind);
    case ValueKind::FGreaterThanInstKind:
    case ValueKind::BinaryGreaterThanInstKind:
      return compare(ValueKind::SLessInstKind, ValueKind::ULessInstKind, true);
    case ValueKind::FGreaterThanOrEqualInstKind:
    case ValueKind::BinaryGreaterThanOrEqualInstKind:
      return compare(
          ValueKind::SLessEqInstKind, ValueKind::ULessEqInstKind, true);

    default:
      return llvh::None;
  }
}

IntegerBound ConvertToBits32Impl::getBound(Value *value) const {
  if (auto *literal = llvh::dyn_cast<LiteralNumber>(value))
    return IntegerBound::of(literal->getValue());
  if (typeCtx_.isSubsetOf(value->getType(), Type::createInt32()))
    return IntegerBound{uint64_t(1) << 31};
  if (typeCtx_.isSubsetOf(
          value->getType(),
          typeCtx_.unionTy(Type::createInt32(), Type::createUint32())))
    return IntegerBound{std::numeric_limits<uint32_t>::max()};
  return bounds_.lookup(value);
}

bool ConvertToBits32Impl::hasConversions(Instruction *inst) {
  switch (inst->getKind()) {
    case ValueKind::SBitsToNumberInstKind:
    case ValueKind::UBitsToNumberInstKind:
      return true;
    // The groups Conversion, Bitwise and Modulo. Testing for the kind first
    // makes this faster for all others.
    case ValueKind::AsInt32InstKind:
    case ValueKind::AsUint32InstKind:
    case ValueKind::NumberToBitsInstKind:
    case ValueKind::UnaryTildeInstKind:
    case ValueKind::BinaryOrInstKind:
    case ValueKind::BinaryAndInstKind:
    case ValueKind::BinaryXorInstKind:
    case ValueKind::BinaryLeftShiftInstKind:
    case ValueKind::BinaryRightShiftInstKind:
    case ValueKind::BinaryUnsignedRightShiftInstKind:
    case ValueKind::ImulInstKind:
    case ValueKind::FModuloInstKind:
    case ValueKind::BinaryModuloInstKind:
      return getOperation(inst).hasValue();
    default:
      return false;
  }
}

void ConvertToBits32Impl::findLoops() {
  llvh::SmallPtrSet<const BasicBlock *, 16> visited;
  for (BasicBlock *BB : postOrder_) {
    // In post order, all successors of a block come before it, except for the
    // edges that close a loop.
    if (llvh::any_of(successors(BB), [&visited](const BasicBlock *successor) {
          return !visited.count(successor);
        })) {
      dominance_.emplace(F_);
      loops_.emplace(F_, *dominance_);
      return;
    }
    visited.insert(BB);
  }
}

void ConvertToBits32Impl::collectCandidates() {
  // In reverse post order, every operand of an instruction comes before it,
  // unless the instruction is a phi, which needs nothing from its operands.
  for (BasicBlock *BB : llvh::reverse(postOrder_)) {
    for (Instruction &inst : *BB) {
      llvh::Optional<Operation> op = getOperation(&inst);
      if (!op)
        continue;
      // In code that is never reached, the type can be one that is not possible
      // for the operands, and the users rely on it.
      if (op->returnsNumber && !typeCtx_.canBeNumber(inst.getType()))
        continue;
      if (op->group == Operation::Group::Arithmetic) {
        // The number is exact, so that its low bits are those of the raw
        // integer.
        IntegerBound bound = getArithmeticBound(*op);
        if (!bound)
          continue;
        bounds_.try_emplace(&inst, bound);
      } else if (op->group == Operation::Group::Comparison) {
        // A comparison of two other numbers has nothing to gain.
        if (!getCandidate(op->left) && !getCandidate(op->right))
          continue;
      }
      const unsigned index = candidates_.size();
      candidateIndex_.try_emplace(&inst, index);
      candidates_.push_back({&inst, *op, false, index});
    }
  }
}

void ConvertToBits32Impl::removeArithmetic() {
  using Group = Operation::Group;
  /// \return whether \p user only uses the low 32 bits of its operands.
  auto usesLowBits = [this](const Instruction *user) {
    auto index = getCandidate(user);
    if (!index)
      return false;
    Group group = candidates_[*index].operation.group;
    return group == Group::Arithmetic || group == Group::Bitwise ||
        group == Group::Conversion;
  };
  // Go backwards, so that it is known about the users which of them are
  // removed. Only a phi can come before its operand, and it uses the number.
  for (Candidate &candidate : llvh::reverse(candidates_)) {
    if (candidate.operation.group == Group::Arithmetic &&
        !llvh::all_of(candidate.inst->getUsers(), usesLowBits))
      candidate.removed = true;
  }
}

unsigned ConvertToBits32Impl::getNumOperands(unsigned index) const {
  const Candidate &candidate = candidates_[index];
  switch (candidate.operation.group) {
    case Operation::Group::Phi:
      return llvh::cast<PhiInst>(candidate.inst)->getNumEntries();
    case Operation::Group::Conversion:
      return 1;
    default:
      return 2;
  }
}

Value *ConvertToBits32Impl::getOperand(unsigned index, unsigned operand) const {
  const Candidate &candidate = candidates_[index];
  if (candidate.operation.group == Operation::Group::Phi)
    return llvh::cast<PhiInst>(candidate.inst)->getEntry(operand).first;
  return operand == 0 ? candidate.operation.left : candidate.operation.right;
}

unsigned ConvertToBits32Impl::findWeb(unsigned index) {
  while (candidates_[index].parent != index) {
    unsigned &parent = candidates_[index].parent;
    parent = candidates_[parent].parent;
    index = parent;
  }
  return index;
}

std::vector<std::vector<unsigned>> ConvertToBits32Impl::collectWebs() {
  for (unsigned i = 0, e = candidates_.size(); i < e; ++i) {
    if (candidates_[i].removed)
      continue;
    for (unsigned op = 0, numOps = getNumOperands(i); op < numOps; ++op) {
      if (auto other = getCandidate(getOperand(i, op)))
        candidates_[findWeb(i)].parent = findWeb(*other);
    }
  }

  std::vector<std::vector<unsigned>> webs;
  /// The index in webs for each candidate that stands for a web.
  llvh::DenseMap<unsigned, unsigned> webIndex;
  for (unsigned i = 0, e = candidates_.size(); i < e; ++i) {
    if (candidates_[i].removed)
      continue;
    const unsigned web = findWeb(i);
    // From now on, equal parents mean the same web.
    candidates_[i].parent = web;
    auto [it, isNew] = webIndex.try_emplace(web, webs.size());
    if (isNew)
      webs.emplace_back();
    webs[it->second].push_back(i);
  }
  return webs;
}

WebConversions ConvertToBits32Impl::planConversions(
    llvh::ArrayRef<unsigned> web) const {
  WebConversions res{};
  const unsigned webParent = candidates_[web.front()].parent;
  /// \return whether \p user is not in the web.
  auto isOutside = [this, webParent](const Instruction *user) {
    auto index = getCandidate(user);
    return !index || candidates_[*index].parent != webParent;
  };

  for (unsigned index : web) {
    Instruction *inst = candidates_[index].inst;
    auto *phi = llvh::dyn_cast<PhiInst>(inst);
    for (unsigned op = 0, e = getNumOperands(index); op < e; ++op) {
      Value *number = getOperand(index, op);
      if (llvh::isa<LiteralNumber>(number) || getCandidate(number))
        continue;
      // A phi uses its input at the end of the predecessor.
      BasicBlock *BB = phi ? phi->getEntry(op).second : inst->getParent();
      if (!res.inputs.insert({number, BB}).second)
        continue;
      if (auto *conversion = llvh::dyn_cast<BitsToNumberInst>(number);
          conversion && llvh::none_of(conversion->getUsers(), isOutside))
        res.unused.insert(conversion);
    }

    if (candidates_[index].operation.returnsNumber &&
        llvh::any_of(inst->getUsers(), isOutside))
      res.results.push_back(index);
  }
  return res;
}

const BasicBlock *ConvertToBits32Impl::getBlockAfterHoisting(
    const Value *number,
    const BasicBlock *BB) const {
  if (!loops_)
    return BB;
  const auto *inst = llvh::dyn_cast<Instruction>(number);
  while (const BasicBlock *preheader = loops_->getLoopPreheader(BB)) {
    if (inst && !dominance_->dominates(inst->getParent(), preheader))
      break;
    BB = preheader;
  }
  return BB;
}

int ConvertToBits32Impl::getCostOnNumbers(unsigned index) const {
  const Operation &op = candidates_[index].operation;
  int cost = 0;
  switch (op.group) {
    case Operation::Group::Phi:
      return 0;
    case Operation::Group::Modulo:
      return costs_.numberModulo;
    case Operation::Group::Comparison:
    case Operation::Group::Arithmetic:
      return costs_.operation;
    case Operation::Group::Bitwise:
      cost = costs_.numberBitwise;
      break;
    case Operation::Group::Conversion:
      break;
  }
  // It converts its operands to integers, and the result back.
  for (unsigned i = 0, e = getNumOperands(index); i < e; ++i) {
    Value *number = getOperand(index, i);
    if (!llvh::isa<LiteralNumber>(number))
      cost += getConversionCost(number);
  }
  if (op.returnsNumber)
    cost += costs_.exactConversion;
  return cost;
}

bool ConvertToBits32Impl::isCheaperOnBits(
    llvh::ArrayRef<unsigned> web,
    const WebConversions &conversions) {
  /// What each block costs less on raw integers.
  llvh::SmallDenseMap<const BasicBlock *, int64_t, 4> savings;
  for (unsigned index : web) {
    const Candidate &candidate = candidates_[index];
    int64_t &saving = savings[candidate.inst->getParent()];
    saving += getCostOnNumbers(index);
    if (candidate.operation.group != Operation::Group::Phi &&
        candidate.operation.group != Operation::Group::Conversion)
      saving -= costs_.operation;
  }
  for (const BitsToNumberInst *conversion : conversions.unused)
    savings[conversion->getParent()] += costs_.exactConversion;
  for (unsigned index : conversions.results)
    savings[candidates_[index].inst->getParent()] -= costs_.exactConversion;
  for (auto [number, BB] : conversions.inputs) {
    // The raw integer that a number was converted from is still there.
    if (!llvh::isa<BitsToNumberInst>(number))
      savings[BB] -= getConversionCost(number);
  }

  // If no block gets more expensive, it does not matter which ones are in a
  // loop. Moving conversions out of it can only make the web cheaper.
  bool isAnyCheaper = false;
  bool isAnyMoreExpensive = false;
  for (const auto &entry : savings) {
    isAnyCheaper |= entry.second > 0;
    isAnyMoreExpensive |= entry.second < 0;
  }
  if (isAnyCheaper && !isAnyMoreExpensive)
    return true;

  if (!hasFoundLoops_) {
    findLoops();
    hasFoundLoops_ = true;
  }
  int64_t sum = 0;
  for (const auto &entry : savings)
    sum += entry.second * getWeight(entry.first);
  for (auto [number, BB] : conversions.inputs) {
    if (!llvh::isa<BitsToNumberInst>(number)) {
      sum += getConversionCost(number) *
          (getWeight(BB) - getWeight(getBlockAfterHoisting(number, BB)));
    }
  }
  return sum > 0;
}

Value *ConvertToBits32Impl::toBits(Value *number) {
  Value *bits = builder_.createNumberToBits(number);
  // The operand of an existing conversion can be a union, of which the other
  // values are known not to occur.
  return bits->getType().isBits32Type()
      ? bits
      : builder_.createUnionNarrowTrustedInst(bits, Type::createBits32());
}

void ConvertToBits32Impl::convert(
    llvh::ArrayRef<unsigned> web,
    const WebConversions &conversions) {
  /// \return operand \p op of member \p index as a raw integer. This can insert
  ///   a conversion at the current position.
  auto getRawOperand = [&](unsigned index, unsigned op) -> Value * {
    Value *number = getOperand(index, op);
    if (llvh::isa<LiteralNumber>(number))
      return builder_.createNumberToBits(number);
    if (auto member = getCandidate(number))
      return candidates_[*member].rawValue;
    return toBits(number);
  };

  // First the phis, which can use each other and what comes after them.
  for (unsigned index : web) {
    if (auto *phi = llvh::dyn_cast<PhiInst>(candidates_[index].inst)) {
      builder_.setInsertionPoint(phi);
      PhiInst *rawPhi = builder_.createPhiInst();
      rawPhi->setType(Type::createBits32());
      candidates_[index].rawValue = rawPhi;
    }
  }
  for (unsigned index : web) {
    Candidate &candidate = candidates_[index];
    const Operation &op = candidate.operation;
    builder_.setInsertionPoint(candidate.inst);
    switch (op.group) {
      case Operation::Group::Phi:
        break;
      case Operation::Group::Conversion:
        candidate.rawValue = getRawOperand(index, 0);
        break;
      case Operation::Group::Comparison:
        candidate.rawValue = builder_.createBitsCompareInst(
            op.kind, getRawOperand(index, 0), getRawOperand(index, 1));
        break;
      default:
        candidate.rawValue = builder_.createBitsBinaryInst(
            op.kind, getRawOperand(index, 0), getRawOperand(index, 1));
        break;
    }
  }
  for (unsigned index : web) {
    if (auto *phi = llvh::dyn_cast<PhiInst>(candidates_[index].inst)) {
      auto *rawPhi = llvh::cast<PhiInst>(candidates_[index].rawValue);
      for (unsigned i = 0, e = phi->getNumEntries(); i < e; ++i) {
        BasicBlock *pred = phi->getEntry(i).second;
        builder_.setInsertionPoint(pred->getTerminator());
        rawPhi->addEntry(getRawOperand(index, i), pred);
      }
    }
  }

  // The numbers for all other users.
  std::vector<std::pair<Instruction *, Value *>> replacements;
  /// The first instruction after the phis of a block. There can be many phis,
  /// so this looks for it only once.
  llvh::SmallDenseMap<BasicBlock *, Instruction *, 4> afterPhis;
  for (unsigned index : conversions.results) {
    const Candidate &candidate = candidates_[index];
    if (candidate.operation.group == Operation::Group::Phi) {
      Instruction *&after = afterPhis[candidate.inst->getParent()];
      if (!after) {
        after = candidate.inst;
        while (after->getSideEffect().getFirstInBlock())
          after = after->getNextNode();
      }
      builder_.setInsertionPoint(after);
    } else {
      builder_.setInsertionPointAfter(candidate.inst);
    }
    Value *number = builder_.createBitsToNumber(
        candidate.operation.conversionKind, candidate.rawValue);
    // The type can say more than the conversion does.
    if (llvh::isa<BitsToNumberInst>(number)) {
      number->setType(
          typeCtx_.intersectTy(candidate.inst->getType(), number->getType()));
    }
    replacements.emplace_back(candidate.inst, number);
  }
  for (unsigned index : web) {
    const Candidate &candidate = candidates_[index];
    if (!candidate.operation.returnsNumber)
      replacements.emplace_back(candidate.inst, candidate.rawValue);
  }

  // The members can use each other in circles.
  for (unsigned index : web) {
    Instruction *inst = candidates_[index].inst;
    for (unsigned i = 0, e = inst->getNumOperands(); i < e; ++i)
      inst->setOperand(nullptr, i);
  }
  for (auto [inst, value] : replacements)
    inst->replaceAllUsesWith(value);
  for (unsigned index : web) {
    Instruction *inst = candidates_[index].inst;
    assert(!inst->hasUsers() && "a user outside of the web needs a conversion");
    inst->eraseFromParent();
  }
}

bool ConvertToBits32Impl::run() {
  if (costs_.webs == Bits32Costs::Webs::None)
    return false;
  const bool onlyIfCheaper = costs_.webs == Bits32Costs::Webs::IfCheaper;
  // Most functions have nothing to gain. Find that out first, because the
  // analyses take more time than this.
  if (onlyIfCheaper && llvh::none_of(*F_, [this](BasicBlock &BB) {
        return llvh::any_of(
            BB, [this](Instruction &inst) { return hasConversions(&inst); });
      }))
    return false;

  postOrder_ = postOrderAnalysis(F_);
  collectCandidates();
  removeArithmetic();
  std::vector<std::vector<unsigned>> webs = collectWebs();
  if (webs.empty())
    return false;

  bool changed = false;
  for (llvh::ArrayRef<unsigned> web : webs) {
    // This would only replace a conversion by the same one.
    if (web.size() == 1 &&
        llvh::isa<NumberToBitsInst>(candidates_[web.front()].inst))
      continue;
    WebConversions conversions = planConversions(web);
    if (onlyIfCheaper && !isCheaperOnBits(web, conversions)) {
      ++NumRejected;
      continue;
    }
    convert(web, conversions);
    ++NumConverted;
    changed = true;
  }
  if (changed)
    F_->getParent()->setHasRawIntegers(true);
  return changed;
}

} // namespace

Pass *hermes::createConvertToBits32() {
  class ThisPass : public FunctionPass {
   public:
    explicit ThisPass() : FunctionPass("ConvertToBits32") {}
    ~ThisPass() override = default;

    bool runOnFunction(Function *F) override {
      const auto &costs = F->getContext().getOptimizationSettings().bits32Costs;
      return costs && ConvertToBits32Impl(F, *costs).run();
    }
  };
  return new ThisPass();
}

#undef DEBUG_TYPE
