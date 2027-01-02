/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
///
/// This optimization performs type inference for instructions that do not have
/// isTyped() == true.
/// It infers types for variables and function return types as well,
/// and propagates them through the IR.
///
/// Steps:
/// 1. Partition the functions into groups that use each others variables or
/// call each other. This allows us to process all the instructions that could
/// possibly influence each others' types together. If we were to visit
/// functions one at a time, we might visit the use of a variable prior to its
/// assignment in another function, and be unable to infer its type correctly.
/// 2. Clear the type information from all instructions in the group. This
/// allows us to expand the types to the smallest valid type for each value
/// instead of starting with types that are too loose prior to the pass and not
/// be able to narrow them properly.
/// 3. Infer the type of every instruction, function, and variable in the group.
/// Iterate until no more changes are made. This always ends, because the types
/// of phis, variables, stack slots, parameters and return types only grow
/// during the iteration (see TypeInferenceImpl::growTy).
/// A cast, narrow or TDZ check that no value of its operand's type can pass has
/// no type to infer. It waits, since the type of its operand may still grow. So
/// does any other instruction whose inferred type has no value in common with
/// its type from before the pass. When nothing else changes any more, all of
/// them get the latter type (see TypeInferenceImpl::waiting_). At the very end,
/// so does everything else that still has no type (see restoreMissingTypes()).
///
/// The pass never widens the type of any value except a phi, because it
/// intersects the result types with the types prior to the pass before setting
/// them.
//===----------------------------------------------------------------------===//

#define DEBUG_TYPE "typeinference"

#include "hermes/Optimizer/Scalar/TypeInference.h"

#include "hermes/IR/Analysis.h"
#include "hermes/IR/CFG.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/Scalar/Utils.h"
#include "hermes/Support/Statistic.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/EquivalenceClasses.h"
#include "llvh/ADT/MapVector.h"
#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/Support/Debug.h"

using namespace hermes;
using llvh::dbgs;

STATISTIC(NumTI, "Number of instructions type inferred");

namespace {

/// \return if the given \p type is a BigInt|Object, which used to determine if
/// unary/binary operations may have a BigInt result.
static bool isBigIntOrObject(TypeContext &tc, Type type) {
  return tc.canBeBigInt(type) || tc.canBeObject(type);
}

static Type inferUnaryArith(
    TypeContext &tc,
    UnaryOperatorInst *UOI,
    Type numberResultType) {
  Value *op = UOI->getSingleOperand();

  if (op->getType().isNumberType()) {
    return numberResultType;
  }

  if (op->getType().isBigIntType()) {
    return Type::createBigInt();
  }

  Type mayBeBigInt = isBigIntOrObject(tc, op->getType()) ? Type::createBigInt()
                                                         : Type::createNoType();

  // - ?? => Number|?BigInt. BigInt is only possible if op.Type is
  // BigInt|Object.
  return tc.unionTy(numberResultType, mayBeBigInt);
}

static Type inferUnaryArithDefault(TypeContext &tc, UnaryOperatorInst *UOI) {
  // - Number => Number
  // - BigInt => BigInt
  // - ?? => Number|BigInt
  return inferUnaryArith(tc, UOI, Type::createNumber());
}

static Type inferTilde(TypeContext &tc, UnaryOperatorInst *UOI) {
  // ~ Number => Int32
  // ~ BigInt => BigInt
  // ~ ?? => Int32|BigInt
  return inferUnaryArith(tc, UOI, Type::createInt32());
}

/// Try to infer the type of the value that's stored into \p addr. \p addr is
/// either a stack location or a variable.
static Type inferMemoryLocationType(TypeContext &tc, Value *addr) {
  Type T = addr->getType();

  for (auto *U : addr->getUsers()) {
    Value *storedVal = nullptr;

    switch (U->getKind()) {
      case ValueKind::StoreFrameInstKind: {
        auto *SF = cast<StoreFrameInst>(U);
        storedVal = SF->getValue();
        break;
      }

      case ValueKind::StoreStackInstKind: {
        auto *SS = cast<StoreStackInst>(U);
        storedVal = SS->getValue();
        break;
      }

      // Loads do not change the type of the memory location.
      case ValueKind::LoadFrameInstKind:
      case ValueKind::LoadStackInstKind:
        continue;

      default:
        // Other instructions that may write to alloc stack thwart our analysis.
        return Type::createAnyType();
    }

    if (!storedVal)
      continue;

    Type storedType = storedVal->getType();

    T = tc.unionTy(T, storedType);
  }

  return T;
}

/// \return the type of the result of \p BOI, an operator that returns a BigInt
/// for two BigInts, a number of type \p numberType for two numbers, and throws
/// for a mix of the two. An object operand can convert to either.
static Type inferBinaryArith(
    TypeContext &tc,
    BinaryOperatorInst *BOI,
    Type numberType = Type::createNumber()) {
  Type LeftTy = BOI->getLeftHandSide()->getType();
  Type RightTy = BOI->getRightHandSide()->getType();

  // Number - Number => Number
  if (LeftTy.isNumberType() && RightTy.isNumberType()) {
    return numberType;
  }

  // BigInt - BigInt => BigInt
  if (LeftTy.isBigIntType() && RightTy.isBigIntType()) {
    return Type::createBigInt();
  }

  Type mayBeBigInt =
      (isBigIntOrObject(tc, LeftTy) && isBigIntOrObject(tc, RightTy))
      ? Type::createBigInt()
      : Type::createNoType();

  // ?? - ?? => Number|?BigInt. BigInt is only possible if both operands are
  // BigInt|Object due to the no automatic BigInt conversion.
  return tc.unionTy(numberType, mayBeBigInt);
}

static Type inferBinaryInst(TypeContext &tc, BinaryOperatorInst *BOI) {
  switch (BOI->getKind()) {
    // The following operations always return a boolean result.
    // They may throw, they may read/write memory, but the result of the
    // operation must be a boolean.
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
      // Notice that the spec says that comparison of NaN should return
      // "Undefined" but all VMs return 'false'. We decided to conform to the
      // current implementation and not to the spec.
      return Type::createBoolean();

    // These arithmetic operations always return a number or bigint:
    // https://262.ecma-international.org/#sec-multiplicative-operators
    case ValueKind::BinaryDivideInstKind:
    case ValueKind::BinaryMultiplyInstKind:
    // https://262.ecma-international.org/#sec-exp-operator
    case ValueKind::BinaryExponentiationInstKind:
    // https://tc39.es/ecma262/#sec-subtraction-operator-minus
    case ValueKind::BinarySubtractInstKind:
      return inferBinaryArith(tc, BOI);

    // https://tc39.es/ecma262/#sec-left-shift-operator
    case ValueKind::BinaryLeftShiftInstKind:
    // https://tc39.es/ecma262/#sec-signed-right-shift-operator
    case ValueKind::BinaryRightShiftInstKind:
      return inferBinaryArith(tc, BOI, Type::createInt32());

    case ValueKind::BinaryModuloInstKind:
      return inferBinaryArith(
          tc,
          BOI,
          getModuloResultType(
              BOI->getLeftHandSide()->getType(), BOI->getRightHandSide()));

    // https://es5.github.io/#x11.7.3
    case ValueKind::BinaryUnsignedRightShiftInstKind:
      return Type::createUint32();

    // The Add operator is special:
    // https://262.ecma-international.org/#sec-addition-operator-plus
    case ValueKind::BinaryAddInstKind: {
      Type LeftTy = BOI->getLeftHandSide()->getType();
      Type RightTy = BOI->getRightHandSide()->getType();
      // String + String -> String. It is enough for one of the operands to be
      // a string to force the result to be a string.
      if (LeftTy.isStringType() || RightTy.isStringType()) {
        return Type::createString();
      }

      // Number + Number -> Number.
      if (LeftTy.isNumberType() && RightTy.isNumberType()) {
        return Type::createNumber();
      }

      // BigInt + BigInt -> BigInt.
      if (LeftTy.isBigIntType() && RightTy.isBigIntType()) {
        return Type::createBigInt();
      }

      // ?BigInt + ?BigInt => ?BigInt. Both operands need to "may be a BigInt"
      // for a possible BigInt result from this operator. This is true because
      // there's no automative BigInt type conversion.
      Type mayBeBigInt =
          (isBigIntOrObject(tc, LeftTy) && isBigIntOrObject(tc, RightTy))
          ? Type::createBigInt()
          : Type::createNoType();

      // handy alias for number|maybe(BigInt).
      Type numeric = tc.unionTy(Type::createNumber(), mayBeBigInt);

      // If both sides of the binary operand are known and both sides are known
      // to be non-string (and can't be converted to strings) then the result
      // must be of a numeric type.
      if (tc.isPrimitive(LeftTy) && tc.isPrimitive(RightTy) &&
          !tc.canBeString(LeftTy) && !tc.canBeString(RightTy)) {
        return numeric;
      }

      // The plus operator always returns a number, bigint, or a string.
      return tc.unionTy(numeric, Type::createString());
    }

    // https://tc39.es/ecma262/#sec-binary-bitwise-operators
    case ValueKind::BinaryAndInstKind:
    case ValueKind::BinaryOrInstKind:
    case ValueKind::BinaryXorInstKind:
      return inferBinaryArith(tc, BOI, Type::createInt32());

    default:
      LLVM_DEBUG(
          dbgs() << "Unknown binary operator in TypeInference: "
                 << BOI->getOperatorStr() << '\n');
      return Type::createAnyType();
  }
}

/// Actual implementation of type inference pass.
/// Contains the ability to infer types per-instruction.
///
/// Prior to inferring the type of the instructions, the result type of
/// each instruction is cleared out (set to "NoType"), and the inference
/// is run from first principles on each of the instructions.
///
/// Each of the "inferXXXInst" functions returns a Type.
/// An instruction that has an output is allowed to return NoType from its infer
/// implementation only while a type that it depends on is not known yet, or if
/// it is one of the checks described at \c waiting_.
/// Each of these infer functions for Instructions do NOT themselves have to
/// check if the newly inferred type is _different_ - that will be done
/// by the dispatch function. However, other infer functions that are called
/// directly by \c runOnFunction must return false if they aren't changing the
/// type.
///
/// Importantly, the Phi instruction is handled separately from the usual
/// dispatch mechanism.
class TypeInferenceImpl {
  /// The module being analyzed.
  Module *M_;

  /// Map from various values to their types prior to the pass.
  /// Store types for Instruction (except LoadFrameInst and LoadStackInst),
  /// Parameter, Variable.
  /// Store return type for Function.
  llvh::DenseMap<Value *, Type> prePassTypes_{};

  /// IR type context for the module being analyzed. Bound to M_ at
  /// construction.
  TypeContext &typeCtx_;

  /// The checks that cannot succeed according to the types inferred so far, as
  /// found by the current sweep. A "check" is a CheckedTypeCastInst, a
  /// UnionNarrowTrustedInst or a ThrowIfInst. It cannot succeed if no value of
  /// its operand's type passes it, or if the type that the check had before the
  /// pass contains none of those that do. A check in this list has no type, as
  /// if its operand had none, because the type of the operand can still grow.
  /// Any other instruction waits here too if the type inferred for it and the
  /// type it had before the pass have no value in common.
  llvh::SmallVector<Instruction *, 8> waiting_{};

  /// The instructions that were still waiting when no type changed any more,
  /// and those found by restoreMissingTypes(). Their result never exists, e.g.
  /// because a check never succeeds or a call never returns, unless a cast from
  /// `any` that is not checked was wrong. NoType would say so, but then the
  /// verifier and every user of a value would have to accept NoType
  /// (T134361858). Any other type is right as well. A check in this set has the
  /// one from before the pass, because every use of the result was valid with
  /// it, and so does any other instruction for which no type can be inferred.
  llvh::SmallPtrSet<Value *, 8> impossible_{};

  /// Whether the current sweep has come across a call of a function without a
  /// return type, or an instruction with an operand that has no type. If not,
  /// and if nothing is waiting, all instructions with an output have a type: a
  /// stack slot without one has users, a phi without one has an input without
  /// one that is not a phi, and all others get one if their operands have one.
  bool foundMissingType_ = false;

 public:
  explicit TypeInferenceImpl(Module *M)
      : M_(M), typeCtx_(M->getTypeContext()) {}

  /// Run type inference on every instruction in the module.
  /// \return true when some types were changed.
  bool runOnModule();

 private:
  /// Decide whether the type of a phi, variable, stack slot, parameter or
  /// return type changes. A type can depend on itself only through one of these
  /// five, and their types only grow while types are inferred. That makes the
  /// inference loop end: each is a union of leaf types that exist when the pass
  /// starts, and all other types follow from these.
  /// To grow is to get a new value. A different id is not enough, because equal
  /// types can have different ids.
  /// \return \p newTy if it has a value that \p oldTy lacks, else \p oldTy.
  Type growTy(Type oldTy, Type newTy) const {
    return newTy == oldTy || typeCtx_.isSubsetOf(newTy, oldTy) ? oldTy : newTy;
  }

  /// Infer the type of \p inst, one of the checks described at waiting_.
  /// \param passingTy a type that contains the values of its operand that can
  ///   pass it, and no others that are in the type it had before the pass.
  /// \return the type of the result. If it is NoType, \p inst is added to
  ///   waiting_.
  Type inferCheck(Instruction *inst, Type passingTy) {
    auto it = prePassTypes_.find(inst);
    assert(it != prePassTypes_.end() && "Missing pre-pass type.");
    Type prePassTy = it->second;
    if (LLVM_UNLIKELY(impossible_.count(inst)))
      return prePassTy;
    Type resultTy = typeCtx_.intersectTy(prePassTy, passingTy);
    if (LLVM_UNLIKELY(resultTy.isNoType()))
      waiting_.push_back(inst);
    return resultTy;
  }

  /// Run type inference on an instruction.
  /// This just does a case-based dispatch.
  /// \return true when another iteration will be required to fully infer the
  ///   type of this instruction (either the type has changed or it hasn't been
  ///   fully resolved yet).
  bool inferInstruction(Instruction *inst) {
    if (inst->isTyped()) {
      // Typed instructions are excluded from TypeInference.
      return false;
    }

    Type originalTy = inst->getType();

    // Handle Phi instructions separately by invoking inferPhi directly.
    // Phi instructions can have a NoType operand (e.g. in a loop) that would
    // be unresolvable due to a cycle if we didn't visit it anyway.
    // If we didn't special-case this, we would have a cycle that would cause
    // an infinite loop due to always returning true from this function (below).
    if (auto *phi = llvh::dyn_cast<PhiInst>(inst)) {
      return inferPhi(phi);
    }

    // If one of the operands hasn't had its type inferred yet,
    // skip it and come back later - we'll be back if anything else gets its
    // type set (which might allow us to infer the type of this instruction).
    for (unsigned int i = 0, e = inst->getNumOperands(); i < e; ++i) {
      Value *operand = inst->getOperand(i);
      if (operand->getType().isNoType()) {
        LLVM_DEBUG(
            dbgs() << llvh::format("Missing type for operand %u of ", i)
                   << inst->getName() << "(" << operand->getKindStr() << ")\n");
        foundMissingType_ = true;
        return false;
      }
    }

    Type inferredTy = Type::createAnyType();

    // Attempt inference for the given instruction.
    // It's possible that inference will result in the same type being
    // assigned.
    switch (inst->getKind()) {
#define DEF_VALUE(CLASS, PARENT)                  \
  case ValueKind::CLASS##Kind:                    \
    inferredTy = infer##CLASS(cast<CLASS>(inst)); \
    break;
#define DEF_TAG(NAME, PARENT)                       \
  case ValueKind::NAME##Kind:                       \
    inferredTy = infer##PARENT(cast<PARENT>(inst)); \
    break;
#include "hermes/IR/Instrs.def"
      default:
        llvm_unreachable("Invalid kind");
    }

    // The current type is within the pre-pass type, so there is nothing to do
    // if it was inferred again.
    if (inferredTy == originalTy)
      return false;

    // Only return true if the type actually changed.
    inst->setType(inferredTy);
    bool clamped = checkAndSetPrePassType(inst);
    if (llvh::isa<AllocStackInst>(inst))
      inst->setType(growTy(originalTy, inst->getType()));
    // There is no type if the clamp has left nothing, or if none was inferred.
    // Testing for these two first is cheaper.
    if (LLVM_UNLIKELY(
            (clamped || inferredTy.isNoType()) && inst->getType().isNoType())) {
      if (impossible_.count(inst))
        inst->setType(prePassTypes_.find(inst)->second);
      else if (!inferredTy.isNoType())
        waiting_.push_back(inst);
    }
    inferredTy = inst->getType();
    bool changed = inferredTy != originalTy;

    // For debugging, only output if things changed.
    if (changed) {
      ++NumTI;
      LLVM_DEBUG(
          dbgs() << "Inferred " << inst->getName() << ": "
                 << typeCtx_.fmt(inst->getType()) << "\n");
    }

    return changed;
  }

  /// Phi instructions are to be treated specially by the inference algorithm,
  /// so we put the logic for handling them directly in this function.
  /// If the type of \p inst changes, the new type is also added to the phis
  /// that use it, and so on. A function can have long chains of phis, one for
  /// every loop or branch that changes a variable. Without this, a type could
  /// take one iteration of inference for every phi on its way through a chain.
  /// \return true if the type changed or we need another iteration of
  ///   inference.
  bool inferPhi(PhiInst *inst) {
    Type originalTy = inst->getType();
    Type newTy = originalTy;

    // Union all possible incoming values into this phi:
    for (unsigned i = 0, e = inst->getNumEntries(); i < e; ++i)
      newTy = typeCtx_.unionTy(inst->getEntry(i).first->getType(), newTy);

    newTy = growTy(originalTy, newTy);
    if (newTy == originalTy)
      return false;
    inst->setType(newTy);

    // Phis with a new type that their users may not have yet. The type of a phi
    // only grows, so each one is added a small number of times. Only add the
    // new type to a user, since a phi can have a large number of other entries.
    llvh::SmallVector<PhiInst *, 8> worklist{inst};
    while (!worklist.empty()) {
      PhiInst *phi = worklist.pop_back_val();
      for (Instruction *user : phi->getUsers()) {
        auto *userPhi = llvh::dyn_cast<PhiInst>(user);
        if (!userPhi || userPhi->isTyped())
          continue;
        Type userTy = userPhi->getType();
        Type newUserTy =
            growTy(userTy, typeCtx_.unionTy(phi->getType(), userTy));
        if (newUserTy == userTy)
          continue;
        userPhi->setType(newUserTy);
        worklist.push_back(userPhi);
      }
    }
    return true;
  }

  /// Run type inference on a the provided set of functions and variables to a
  /// fixed point.
  bool runOnFunctionsAndVars(
      llvh::ArrayRef<Function *> functions,
      llvh::ArrayRef<Variable *> vars);

  Type inferSingleOperandInst(SingleOperandInst *inst) {
    hermes_fatal("This is not a concrete instruction");
  }
  Type inferAddEmptyStringInst(AddEmptyStringInst *inst) {
    return *inst->getInherentType();
  }
  Type inferToPropertyKeyInst(ToPropertyKeyInst *inst) {
    Type t = inst->getSingleOperand()->getType();
    if (t.isSymbolType()) {
      return Type::createSymbol();
    }
    if (typeCtx_.isPrimitive(t) && !typeCtx_.canBeSymbol(t)) {
      return Type::createString();
    }
    return Type::createStringOrSymbol();
  }
  Type inferCreatePrivateNameInst(CreatePrivateNameInst *inst) {
    return *inst->getInherentType();
  }
  Type inferAsNumberInst(AsNumberInst *inst) {
    return *inst->getInherentType();
  }
  Type inferAsNumericInst(AsNumericInst *inst) {
    if (inst->getSingleOperand()->getType().isNumberType()) {
      return Type::createNumber();
    }
    if (inst->getSingleOperand()->getType().isBigIntType()) {
      return Type::createBigInt();
    }
    return Type::createNumeric();
  }
  Type inferAsInt32Inst(AsInt32Inst *inst) {
    return *inst->getInherentType();
  }
  Type inferAsUint32Inst(AsUint32Inst *inst) {
    return *inst->getInherentType();
  }
  Type inferLoadStackInst(LoadStackInst *inst) {
    return inst->getSingleOperand()->getType();
  }
  Type inferMovInst(MovInst *inst) {
    Type srcType = inst->getSingleOperand()->getType();
    return srcType;
  }
  Type inferImplicitMovInst(ImplicitMovInst *inst) {
    Type srcType = inst->getSingleOperand()->getType();
    return srcType;
  }
  Type inferCoerceThisNSInst(CoerceThisNSInst *inst) {
    return *inst->getInherentType();
  }
  Type inferUnaryOperatorInst(UnaryOperatorInst *inst) {
    switch (inst->getKind()) {
      case ValueKind::UnaryVoidInstKind: // void
        return Type::createUndefined();
      // https://tc39.es/ecma262/#sec-prefix-increment-operator
      // https://tc39.es/ecma262/#sec-postfix-increment-operator
      case ValueKind::UnaryIncInstKind: // ++
      // https://tc39.es/ecma262/#sec-prefix-decrement-operator
      // https://tc39.es/ecma262/#sec-postfix-decrement-operator
      case ValueKind::UnaryDecInstKind: // --
      // https://tc39.es/ecma262/#sec-unary-minus-operator
      case ValueKind::UnaryMinusInstKind: // -
        return inferUnaryArithDefault(typeCtx_, inst);
      // https://tc39.es/ecma262/#sec-bitwise-not-operator
      case ValueKind::UnaryTildeInstKind: // ~
        return inferTilde(typeCtx_, inst);
      case ValueKind::UnaryBangInstKind: // !
        return Type::createBoolean();
      default:
        hermes_fatal("Invalid unary operator");
    }
  }
  Type inferDirectEvalInst(DirectEvalInst *inst) {
    return Type::createAnyType();
  }
  Type inferDeclareGlobalVarInst(DeclareGlobalVarInst *inst) {
    return Type::createNoType();
  }
  Type inferLoadFrameInst(LoadFrameInst *inst) {
    Type T = inst->getLoadVariable()->getType();
    return T;
  }
  Type inferLIRLoadConstInst(LIRLoadConstInst *inst) {
    return inst->getSingleOperand()->getType();
  }
  Type inferLoadParamInst(LoadParamInst *inst) {
    // Return the type that has been inferred for the parameter.
    return inst->getParam()->getType();
  }
  Type inferHBCResolveParentEnvironmentInst(
      HBCResolveParentEnvironmentInst *inst) {
    return *inst->getInherentType();
  }
  Type inferLIRGetArgumentsLengthInst(LIRGetArgumentsLengthInst *inst) {
    return Type::createAnyType();
  }
  Type inferHBCReifyArgumentsInst(HBCReifyArgumentsInst *inst) {
    hermes_fatal("This is not a concrete instruction");
  }
  Type inferLIRReifyArgumentsLooseInst(LIRReifyArgumentsLooseInst *inst) {
    // Does not return a value, uses a lazy register instead.
    return Type::createNoType();
  }
  Type inferLIRReifyArgumentsStrictInst(LIRReifyArgumentsStrictInst *inst) {
    // Does not return a value, uses a lazy register instead.
    return Type::createNoType();
  }
  Type inferLIRSpillMovInst(LIRSpillMovInst *inst) {
    return inst->getSingleOperand()->getType();
  }

  Type inferPhiInst(PhiInst *inst) {
    // This is a dummy function that shouldn't be called.
    hermes_fatal("Phis are to be handled specially by inferPhi()");
  }
  Type inferBinaryOperatorInst(BinaryOperatorInst *inst) {
    return inferBinaryInst(typeCtx_, inst);
  }
  Type inferImulInst(ImulInst *inst) {
    return *inst->getInherentType();
  }
  Type inferStorePropertyWithReceiverInst(StorePropertyWithReceiverInst *inst) {
    return Type::createNoType();
  }
  Type inferStorePropertyLooseInst(StorePropertyLooseInst *inst) {
    return Type::createNoType();
  }
  Type inferStorePropertyStrictInst(StorePropertyStrictInst *inst) {
    return Type::createNoType();
  }
  Type inferTryStoreGlobalPropertyLooseInst(
      TryStoreGlobalPropertyLooseInst *inst) {
    return Type::createNoType();
  }
  Type inferTryStoreGlobalPropertyStrictInst(
      TryStoreGlobalPropertyStrictInst *inst) {
    return Type::createNoType();
  }

  Type inferDefineOwnPropertyInst(DefineOwnPropertyInst *inst) {
    return Type::createNoType();
  }
  Type inferDefineOwnInDenseArrayInst(DefineOwnInDenseArrayInst *inst) {
    return Type::createNoType();
  }
  Type inferStoreOwnPrivateFieldInst(StoreOwnPrivateFieldInst *inst) {
    return Type::createNoType();
  }
  Type inferAddOwnPrivateFieldInst(AddOwnPrivateFieldInst *inst) {
    return Type::createNoType();
  }
  Type inferPrivateBrandCheckInst(PrivateBrandCheckInst *inst) {
    return Type::createNoType();
  }

  Type inferDefineOwnGetterSetterInst(DefineOwnGetterSetterInst *inst) {
    return Type::createNoType();
  }
  Type inferDeletePropertyLooseInst(DeletePropertyLooseInst *inst) {
    return *inst->getInherentType();
  }
  Type inferDeletePropertyStrictInst(DeletePropertyStrictInst *inst) {
    return *inst->getInherentType();
  }
  Type inferLoadPropertyInst(LoadPropertyInst *inst) {
    return Type::createAnyType();
  }
  Type inferLoadPropertyWithReceiverInst(LoadPropertyWithReceiverInst *inst) {
    return Type::createAnyType();
  }
  Type inferLoadOwnPrivateFieldInst(LoadOwnPrivateFieldInst *inst) {
    return Type::createAnyType();
  }
  Type inferTryLoadGlobalPropertyInst(TryLoadGlobalPropertyInst *inst) {
    return Type::createAnyType();
  }
  Type inferStoreStackInst(StoreStackInst *inst) {
    return Type::createNoType();
  }
  Type inferStoreFrameInst(StoreFrameInst *inst) {
    return Type::createNoType();
  }
  Type inferAllocStackInst(AllocStackInst *inst) {
    // AllocStackInst is an exceptional case, since as a convenience we have
    // decided that it assumes the type of the allocated value (instead if
    // "pointer to the type of the allocated value"). So, if it is never used,
    // we can't infer anything, ending up with "notype". But we can't allow an
    // instruction with an output to have type "notype". So, if there are no
    // users, just assume the type is "any" as a convenience.
    return inst->hasUsers() ? inferMemoryLocationType(typeCtx_, inst)
                            : Type::createAnyType();
  }
  Type inferAllocArrayInst(AllocArrayInst *inst) {
    return *inst->getInherentType();
  }
  Type inferAllocFastArrayInst(AllocFastArrayInst *inst) {
    return *inst->getInherentType();
  }
  Type inferGetTemplateObjectInst(GetTemplateObjectInst *inst) {
    return *inst->getInherentType();
  }
  Type inferAllocObjectLiteralInst(AllocObjectLiteralInst *inst) {
    return *inst->getInherentType();
  }
  Type inferAllocTypedObjectInst(AllocTypedObjectInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferAllocTypedNonEnumObjectInst(AllocTypedNonEnumObjectInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferCreateArgumentsLooseInst(CreateArgumentsLooseInst *inst) {
    return *inst->getInherentType();
  }
  Type inferCreateArgumentsStrictInst(CreateArgumentsStrictInst *inst) {
    return *inst->getInherentType();
  }
  Type inferCatchInst(CatchInst *inst) {
    return Type::createAnyType();
  }
  Type inferDebuggerInst(DebuggerInst *inst) {
    return Type::createNoType();
  }
  Type inferCreateRegExpInst(CreateRegExpInst *inst) {
    return *inst->getInherentType();
  }
  Type inferTryEndInst(TryEndInst *inst) {
    return Type::createNoType();
  }
  Type inferBranchIfBuiltinInst(BranchIfBuiltinInst *inst) {
    return Type::createNoType();
  }
  Type inferGetNewTargetInst(GetNewTargetInst *inst) {
    return inst->getOperand(GetNewTargetInst::GetNewTargetParamIdx)->getType();
  }
  Type inferTypeOfInst(TypeOfInst *inst) {
    return *inst->getInherentType();
  }
  Type inferTypeOfIsInst(TypeOfIsInst *inst) {
    return *inst->getInherentType();
  }
  Type inferThrowIfInst(ThrowIfInst *inst) {
    Type type = inst->getCheckedValue()->getType();
    assert(!type.isNoType() && "input to throwIfEmpty cannot be NoType");

    // The invalid types do not have to be subtracted here. The pre-pass type,
    // with which inferCheck() intersects this one, never contains them (see
    // Verifier::visitThrowIfInst()).
    return inferCheck(inst, type);
  }
  Type inferThrowIfThisInitializedInst(ThrowIfThisInitializedInst *inst) {
    return Type::createNoType();
  }
  Type inferIteratorBeginInst(IteratorBeginInst *inst) {
    return Type::createAnyType();
  }
  Type inferIteratorNextInst(IteratorNextInst *inst) {
    return Type::createAnyType();
  }
  Type inferIteratorCloseInst(IteratorCloseInst *inst) {
    return Type::createAnyType();
  }
  Type inferUnreachableInst(UnreachableInst *inst) {
    return Type::createNoType();
  }

  Type inferCreateFunctionInst(CreateFunctionInst *inst) {
    // The closure's type is its code's closure type (the class constructor
    // type, the signature, or untypedFunction if untyped), so it survives
    // inference instead of being reset to the generic object inherent.
    // It must not depend on a type inferred for the code, e.g. its return type:
    // the code can be in another group (see partitionFunctionsAndVars).
    return inst->getFunctionCode()->getFunctionType();
  }
  Type inferCreateGeneratorInst(CreateGeneratorInst *inst) {
    return *inst->getInherentType();
  }

  Type inferCreateClassInst(CreateClassInst *inst) {
    // The constructor's closure type, as in inferCreateFunctionInst.
    return inst->getFunctionCode()->getFunctionType();
  }

  Type inferTerminatorInst(TerminatorInst *inst) {
    hermes_fatal("This is not a concrete instruction");
  }
  Type inferBranchInst(BranchInst *inst) {
    return Type::createNoType();
  }
  Type inferReturnInst(ReturnInst *inst) {
    return Type::createNoType();
  }
  Type inferThrowInst(ThrowInst *inst) {
    return Type::createNoType();
  }
  Type inferThrowTypeErrorInst(ThrowTypeErrorInst *inst) {
    return Type::createNoType();
  }
  Type inferSwitchInst(SwitchInst *inst) {
    return Type::createNoType();
  }
  Type inferCondBranchInst(CondBranchInst *inst) {
    return Type::createNoType();
  }
  Type inferGetPNamesInst(GetPNamesInst *inst) {
    return Type::createNoType();
  }
  Type inferGetNextPNameInst(GetNextPNameInst *inst) {
    return Type::createNoType();
  }
  Type inferTryStartInst(TryStartInst *inst) {
    return Type::createNoType();
  }
  Type inferHBCCompareBranchInst(HBCCompareBranchInst *inst) {
    return Type::createNoType();
  }
  Type inferHBCCmpBrTypeOfIsInst(HBCCmpBrTypeOfIsInst *inst) {
    return Type::createNoType();
  }
  Type inferSwitchImmInst(BaseSwitchImmInst *inst) {
    hermes_fatal("This is not a concrete instruction");
  }
  Type inferUIntSwitchImmInst(UIntSwitchImmInst *inst) {
    return Type::createNoType();
  }
  Type inferStringSwitchImmInst(StringSwitchImmInst *inst) {
    return Type::createNoType();
  }
  Type inferSaveAndYieldInst(SaveAndYieldInst *inst) {
    return Type::createNoType();
  }

  /// \return the type of a call of \p F.
  Type inferKnownCall(Function *F) {
    if (LLVM_UNLIKELY(F->getReturnType().isNoType()))
      foundMissingType_ = true;
    return F->getReturnType();
  }
  Type inferCallInst(CallInst *inst) {
    // If the target of this call is known, propagate its return type.
    if (auto *F = llvh::dyn_cast<Function>(inst->getTarget()))
      return inferKnownCall(F);
    return Type::createAnyType();
  }
  Type inferHBCCallWithArgCountInst(HBCCallWithArgCountInst *inst) {
    // If the target of this call is known, propagate its return type.
    if (auto *F = llvh::dyn_cast<Function>(inst->getTarget()))
      return inferKnownCall(F);
    return Type::createAnyType();
  }
  Type inferCallBuiltinInst(CallBuiltinInst *inst) {
    switch (inst->getBuiltinIndex()) {
      case BuiltinMethod::Math_abs:
      case BuiltinMethod::Math_acos:
      case BuiltinMethod::Math_acosh:
      case BuiltinMethod::Math_asin:
      case BuiltinMethod::Math_asinh:
      case BuiltinMethod::Math_atan:
      case BuiltinMethod::Math_atanh:
      case BuiltinMethod::Math_atan2:
      case BuiltinMethod::Math_cbrt:
      case BuiltinMethod::Math_ceil:
      case BuiltinMethod::Math_cos:
      case BuiltinMethod::Math_cosh:
      case BuiltinMethod::Math_exp:
      case BuiltinMethod::Math_expm1:
      case BuiltinMethod::Math_floor:
      case BuiltinMethod::Math_hypot:
      case BuiltinMethod::Math_imul:
      case BuiltinMethod::Math_log:
      case BuiltinMethod::Math_log10:
      case BuiltinMethod::Math_log1p:
      case BuiltinMethod::Math_log2:
      case BuiltinMethod::Math_max:
      case BuiltinMethod::Math_min:
      case BuiltinMethod::Math_pow:
      case BuiltinMethod::Math_round:
      case BuiltinMethod::Math_sin:
      case BuiltinMethod::Math_sinh:
      case BuiltinMethod::Math_sqrt:
      case BuiltinMethod::Math_tan:
      case BuiltinMethod::Math_tanh:
      case BuiltinMethod::Math_trunc:
        return Type::createNumber();
      case BuiltinMethod::HermesBuiltin_objectKeys:
      case BuiltinMethod::HermesBuiltin_objectValues:
      case BuiltinMethod::HermesBuiltin_objectEntries:
        return Type::createObject();
      default:
        return Type::createAnyType();
    }
  }
  Type inferHBCCallNInst(HBCCallNInst *inst) {
    // unimplemented
    return Type::createAnyType();
  }

  Type inferGetBuiltinClosureInst(GetBuiltinClosureInst *inst) {
    return *inst->getInherentType();
  }
  Type inferResumeGeneratorInst(ResumeGeneratorInst *inst) {
    // Result of ResumeGeneratorInst is whatever the user passes to .next()
    // or .throw() to resume the generator, which we don't yet support
    // understanding the types of.
    return Type::createAnyType();
  }

  Type inferGetParentScopeInst(GetParentScopeInst *inst) {
    return *inst->getInherentType();
  }
  Type inferCreateScopeInst(CreateScopeInst *inst) {
    return *inst->getInherentType();
  }
  Type inferResolveScopeInst(ResolveScopeInst *inst) {
    return *inst->getInherentType();
  }
  Type inferLIRResolveScopeInst(LIRResolveScopeInst *inst) {
    return *inst->getInherentType();
  }
  Type inferGetClosureScopeInst(GetClosureScopeInst *inst) {
    return *inst->getInherentType();
  }

  // These are target dependent instructions:

  Type inferLIRGetGlobalObjectInst(LIRGetGlobalObjectInst *inst) {
    return *inst->getInherentType();
  }
  Type inferHBCCreateFunctionEnvironmentInst(
      HBCCreateFunctionEnvironmentInst *inst) {
    return *inst->getInherentType();
  }
  Type inferLIRGetThisNSInst(LIRGetThisNSInst *inst) {
    return *inst->getInherentType();
  }
  Type inferCreateThisInst(CreateThisInst *inst) {
    return Type::createObjectOrUndef();
  }
  Type inferHBCGetArgumentsPropByValInst(HBCGetArgumentsPropByValInst *inst) {
    hermes_fatal("This is not a concrete instruction");
  }
  Type inferLIRGetArgumentsPropByValLooseInst(
      LIRGetArgumentsPropByValLooseInst *inst) {
    return Type::createAnyType();
  }
  Type inferLIRGetArgumentsPropByValStrictInst(
      LIRGetArgumentsPropByValStrictInst *inst) {
    return Type::createAnyType();
  }
  Type inferGetConstructedObjectInst(GetConstructedObjectInst *inst) {
    return *inst->getInherentType();
  }
  Type inferLIRAllocObjectFromBufferInst(LIRAllocObjectFromBufferInst *inst) {
    return *inst->getInherentType();
  }
  Type inferLIRAllocTypedObjectFromBufferInst(
      LIRAllocTypedObjectFromBufferInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferLIRAllocTypedNonEnumObjectFromBufferInst(
      LIRAllocTypedNonEnumObjectFromBufferInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferHBCProfilePointInst(HBCProfilePointInst *inst) {
    return Type::createNoType();
  }
  Type inferLoadParentNoTrapsInst(LoadParentNoTrapsInst *inst) {
    return *inst->getInherentType();
  }
  Type inferPrLoadInst(PrLoadInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferPrStoreInst(PrStoreInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFastArrayLoadInst(FastArrayLoadInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFastArrayStoreInst(FastArrayStoreInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFastArrayPushInst(FastArrayPushInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFastArrayAppendInst(FastArrayAppendInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFastArrayLengthInst(FastArrayLengthInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferTypedLoadParentInst(TypedLoadParentInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferNativeCallInst(NativeCallInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferGetNativeRuntimeInst(GetNativeRuntimeInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFUnaryMathInst(FUnaryMathInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferFBinaryMathInst(FBinaryMathInst *inst) {
    assert(
        inst->getKind() == ValueKind::FModuloInstKind && "typed instruction");
    return getModuloResultType(inst->getLeft()->getType(), inst->getRight());
  }
  Type inferFCompareInst(FCompareInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferNumberToBitsInst(NumberToBitsInst *inst) {
    return typeCtx_.numberToBits32(inst->getSingleOperand()->getType());
  }
  Type inferBitsToNumberInst(BitsToNumberInst *inst) {
    return typeCtx_.bits32ToNumber(
        inst->getSingleOperand()->getType(),
        BitsToNumberInst::getNumberType(inst->getKind()));
  }
  Type inferBitsBinaryInst(BitsBinaryInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferBitsCompareInst(BitsCompareInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferLIRBitsToUnionInst(LIRBitsToUnionInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferHBCFCompareBranchInst(HBCFCompareBranchInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferHBCBitsCompareBranchInst(HBCBitsCompareBranchInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferStringConcatInst(StringConcatInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferHBCStringConcatInst(HBCStringConcatInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferLazyCompilationDataInst(LazyCompilationDataInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferEvalCompilationDataInst(EvalCompilationDataInst *inst) {
    hermes_fatal("typed instruction");
  }
  Type inferUnionNarrowTrustedInst(UnionNarrowTrustedInst *inst) {
    return inferCheck(
        inst,
        typeCtx_.intersectTy(
            inst->getSavedResultType(), inst->getSingleOperand()->getType()));
  }
  Type inferCheckedTypeCastInst(CheckedTypeCastInst *inst) {
    Type inputType = inst->getCheckedValue()->getType();
    assert(
        !inputType.isNoType() && "input to CheckedTypeCast cannot be NoType");

    return inferCheck(
        inst,
        typeCtx_.intersectTy(inst->getSpecifiedType()->getData(), inputType));
  }
  Type inferLIRDeadValueInst(LIRDeadValueInst *inst) {
    return inst->getSavedResultType();
  }

  /// If all call sites of this Function are known, propagate
  /// information from actuals to formals.
  bool inferParams(Function *F) {
    bool changed = false;
    if (!F->allCallsitesKnown()) {
      LLVM_DEBUG(
          dbgs() << F->getInternalName().str() << " has unknown call sites.\n");
      // If there are unknown call sites, we can't infer anything about the
      // parameters.
      for (auto *param : F->getJSDynamicParams()) {
        Type originalTy = param->getType();
        param->setType(Type::createAnyType());
        checkAndSetPrePassType(param);
        changed |= originalTy != param->getType();
      }
      return changed;
    }
    auto callsites = getKnownCallsites(F);
    LLVM_DEBUG(
        dbgs() << F->getInternalName().str() << " has " << callsites.size()
               << " call sites.\n");
    return propagateArgs(callsites, F);
  }

  /// Propagate type information from call sites of F to formals of F.
  /// This assumes that all call sites of F are known.
  /// Cannot narrow the type of any parameter from its type prior to this
  /// function being called.
  bool propagateArgs(llvh::ArrayRef<BaseCallInst *> callSites, Function *F) {
    bool changed = false;
    // Hermes does not support using 'arguments' to modify the arguments to a
    // function in loose mode. Therefore, we can safely propagate the parameter
    // types to their usage regardless of the function's strictness.
    IRBuilder builder(F);
    for (uint32_t i = 0, e = F->getJSDynamicParams().size(); i < e; ++i) {
      auto *P = F->getJSDynamicParam(i);
      Type originalTy = P->getType();
      Type paramTy = originalTy;

      // For each call sites.
      for (auto *call : callSites) {
        // The argument default value is undefined.
        Value *arg = builder.getLiteralUndefined();

        // Load the argument that's passed in.
        if (i < call->getNumArguments()) {
          arg = call->getArgument(i);
        }

        LLVM_DEBUG(
            dbgs() << F->getInternalName().c_str()
                   << "::" << P->getName().c_str() << " found arg of type: "
                   << typeCtx_.fmt(arg->getType()) << '\n');
        paramTy = typeCtx_.unionTy(paramTy, arg->getType());
      }

      P->setType(paramTy);
      checkAndSetPrePassType(P);
      P->setType(growTy(originalTy, P->getType()));

      if (P->getType() != originalTy) {
        LLVM_DEBUG(
            dbgs() << F->getInternalName().c_str()
                   << "::" << P->getName().c_str() << " changed to "
                   << typeCtx_.fmt(P->getType()) << "\n");
        changed = true;
      }
    }

    return changed;
  }

  /// Infer the return type of \p F and register it.
  /// Cannot narrow the type of \p F from the type prior to this function being
  /// called.
  /// \return true if the return type was changed.
  bool inferFunctionReturnType(Function *F) {
    Type originalTy = F->getReturnType();
    Type returnTy = originalTy;

    // Inner generator functions may be called with `.return()` with any value
    // of any type.
    if (F->isInnerGenerator()) {
      F->setReturnType(Type::createAnyType());
      checkAndSetPrePassType(F);
      return F->getReturnType() != originalTy;
    }

    for (auto &bbit : *F) {
      if (auto *returnInst =
              llvh::dyn_cast_or_null<ReturnInst>(bbit.getTerminator())) {
        returnTy =
            typeCtx_.unionTy(returnTy, returnInst->getValue()->getType());
      }
    }
    F->setReturnType(returnTy);
    checkAndSetPrePassType(F);
    F->setReturnType(growTy(originalTy, F->getReturnType()));
    return F->getReturnType() != originalTy;
  }

  /// Attempt to infer the type of a variable stored in memory.
  /// \return true if the type changed.
  bool inferMemoryType(Value *V) {
    Type originalTy = V->getType();
    Type T = inferMemoryLocationType(typeCtx_, V);

    // We were able to identify the type of the value. Record this info.
    if (T != V->getType()) {
      V->setType(T);
      checkAndSetPrePassType(V);
      V->setType(growTy(originalTy, V->getType()));
      return V->getType() != originalTy;
    }
    return false;
  }

  /// Clear every type for instructions, return types, parameters and variables
  /// in the function provided.
  /// Store the pre-pass types in prePassTypes_.
  void clearTypesInFunction(Function *f) {
    // Instructions
    for (auto &bbit : *f) {
      for (auto &it : bbit) {
        Instruction *inst = &it;
        if (inst->isTyped()) {
          // Typed instructions preserve their types in TypeInference.
          // Don't modify them.
          continue;
        }
        Type prePassTy = inst->getType();
        // A load has exactly the type of its variable or stack slot, by id, and
        // that type is within the same pre-pass type. So the load needs none.
        if (!llvh::isa<LoadFrameInst>(inst) && !llvh::isa<LoadStackInst>(inst))
          prePassTypes_.try_emplace(inst, prePassTy);
        // Clear to the inherent type if possible. It can be wider than the
        // pre-pass type, which bounds the type inferred below. The wider type
        // must not be visible in the first sweep, because the types that grow
        // from it (see growTy) never shrink again.
        llvh::Optional<Type> inherent = inst->getInherentType();
        inst->setType(
            inherent ? typeCtx_.intersectTy(prePassTy, *inherent)
                     : Type::createNoType());
      }
    }
    // Parameters
    for (auto *P : f->getJSDynamicParams()) {
      prePassTypes_.try_emplace(P, P->getType());
      P->setType(Type::createNoType());
    }
    // Return type
    prePassTypes_.try_emplace(f, f->getReturnType());
    f->setReturnType(Type::createNoType());
  }

  /// Reset every return type and parameters in the function provided to the
  /// pre-pass type, to handle the cases where the type is notype due to
  /// unreachable or non-returning code.
  ///
  /// \return whether anything changed.
  bool resetReturnAndParamNoTypesToPrePass(Function *F) {
    LLVM_DEBUG(
        llvh::dbgs() << "Resetting types in " << F->getInternalName() << '\n');
    bool changed = false;

    // Parameters
    for (auto *P : F->getJSDynamicParams()) {
      if (P->getType().isNoType()) {
        assert(
            F->allCallsitesKnown() &&
            "params should be 'any' for unknown callsites");
        // We know all callsites, so we can infer the type of the parameter.
        // If it's notype, then there must be no reachable callsites.
        F->getAttributesRef(F->getParent()).unreachable = true;
        auto it = prePassTypes_.find(P);
        assert(it != prePassTypes_.end() && "Missing pre-pass type.");
        P->setType(it->second);
        LLVM_DEBUG(
            llvh::dbgs() << "Reset parameter type for " << P->getKindStr()
                         << " to " << it->second << '\n');
        changed = true;
      }
    }
    // Return type
    if (F->getReturnType().isNoType()) {
      auto it = prePassTypes_.find(F);
      assert(it != prePassTypes_.end() && "Missing pre-pass type.");
      F->setReturnType(it->second);
      if (!F->getAttributes(F->getParent()).unreachable) {
        // Don't mark the Function as noReturn if it's unreachable,
        // because the return type can be notype even if there is a return in
        // the Function.
        F->getAttributesRef(F->getParent()).noReturn = true;
      }
      changed |= !F->getReturnType().isNoType();
    }

    return changed;
  }

  /// Reset the type of \p V to the pre-pass type, to handle the cases where the
  /// type is notype due to unreachable or non-returning code.
  ///
  /// \return whether anything changed.
  bool resetVariableNoTypesToPrePass(Variable *V) {
    if (V->getType().isNoType()) {
      auto it = prePassTypes_.find(V);
      assert(it != prePassTypes_.end() && "Missing pre-pass type.");
      V->setType(it->second);
      return V->getType() != Type::createNoType();
    }
    return false;
  }

  /// Give each instruction in \p functions that has an output but no type its
  /// type from before the pass, and add it to impossible_. Must be called when
  /// nothing else can give an instruction a type any more: no type changes, no
  /// instruction is waiting, and the types of parameters, variables and
  /// functions have been reset. Then what is left depends on a value that never
  /// exists, like the load from a stack slot to which only that load is stored.
  /// \return whether an instruction got a type.
  bool restoreMissingTypes(llvh::ArrayRef<Function *> functions) {
    bool changed = false;
    for (Function *F : functions) {
      for (BasicBlock &BB : *F) {
        for (Instruction &inst : BB) {
          if (!inst.getType().isNoType() || !inst.hasOutput())
            continue;
          auto it = prePassTypes_.find(&inst);
          if (it == prePassTypes_.end()) {
            // A load gets the type of its stack slot in the next sweep.
            assert(
                (llvh::isa<LoadStackInst>(inst) ||
                 llvh::isa<LoadFrameInst>(inst)) &&
                "Missing pre-pass type.");
            continue;
          }
          inst.setType(it->second);
          impossible_.insert(&inst);
          // The IR was invalid if there was no type before the pass either.
          changed |= !it->second.isNoType();
        }
      }
    }
    if (changed)
      LLVM_DEBUG(dbgs() << ">> Restored missing types\n");
    return changed;
  }

  /// Ensure that the type of \p val is not wider than its type prior to the
  /// pass by checking against the pre-pass type and intersecting the type with
  /// it when the pre-pass type is different than \p val's type.
  /// If \p val is a Function, then update its return type instead of its return
  /// type.
  /// \return true when the type of \p val was changed.
  bool checkAndSetPrePassType(Value *val) {
    Type originalTy = val->getType();
    if (auto *func = llvh::dyn_cast<Function>(val)) {
      originalTy = func->getReturnType();
    }
    auto it = prePassTypes_.find(val);
    if (it == prePassTypes_.end()) {
      return false;
    }
    if (it->second != originalTy) {
      Type intersection = typeCtx_.intersectTy(it->second, originalTy);
      // Narrow the type to include what we knew before the pass.
      LLVM_DEBUG(
          llvh::errs() << "Intersecting type of " << val->getKindStr()
                       << " from " << typeCtx_.fmt(val->getType()) << " with "
                       << typeCtx_.fmt(it->second) << " to "
                       << typeCtx_.fmt(intersection) << '\n');
      if (auto *func = llvh::dyn_cast<Function>(val)) {
        func->setReturnType(intersection);
      } else {
        val->setType(intersection);
      }
      return true;
    }
    return false;
  }
};

bool TypeInferenceImpl::runOnFunctionsAndVars(
    llvh::ArrayRef<Function *> functions,
    llvh::ArrayRef<Variable *> vars) {
  LLVM_DEBUG(
      dbgs() << "\nStart Type Inference on " << functions.size()
             << " functions and " << vars.size() << "vars.\n");

  impossible_.clear();

  // Post-order traversal of blocks for each function, in the order of
  // functions. Reverse when iterating, so that we visit the blocks in reverse
  // post-order. Precomputed to avoid recomputing it in the inner loop.
  std::vector<std::vector<BasicBlock *>> postOrders{};
  postOrders.reserve(functions.size());

  // Begin by clearing the existing types and storing pre-pass types.
  // This prevents us from relying on the previous inference pass's type info,
  // which can be too loose (if things have been simplified, etc.).
  // Also precompute the post-order traversal for each function.
  for (Function *F : functions) {
    clearTypesInFunction(F);
    postOrders.push_back(postOrderAnalysis(F));
  }

  for (Variable *V : vars) {
    prePassTypes_.try_emplace(V, V->getType());
    V->setType(Type::createNoType());
  }

  // Inferring the types of instructions can help us figure out the types of
  // variables. Typed variables can help us deduce the types of loads and other
  // values. This means that we need to iterate until we reach convergence.
  bool localChanged = false;
  // Whether we've already run the reset step once (don't do it twice, because
  // it wouldn't do anything).
  bool haveRunReset = false;
  do {
    LLVM_DEBUG(dbgs() << "\nStart TypeInference pass:\n");

    localChanged = false;
    foundMissingType_ = false;
    waiting_.clear();

    // Infer the type of formal parameters, based on knowing the (full) set
    // of call sites from which this function may be invoked.
    bool inferredParam = false;
    for (Function *F : functions) {
      inferredParam |= inferParams(F);
    }
    if (inferredParam)
      LLVM_DEBUG(dbgs() << ">> Inferred a parameter\n");
    localChanged |= inferredParam;

    // Infer types of instructions.
    bool inferredInst = false;
    for (const std::vector<BasicBlock *> &postOrder : postOrders) {
      for (auto *bbit : llvh::reverse(postOrder)) {
        for (auto &it : *bbit) {
          Instruction *I = &it;
          inferredInst |= inferInstruction(I);
        }
      }
    }
    if (inferredInst)
      LLVM_DEBUG(dbgs() << ">> Inferred an instruction\n");
    localChanged |= inferredInst;

    // Infer the return type of the function based on the type of return
    // instructions in the function.
    bool inferredRetType = false;
    for (Function *F : functions) {
      inferredRetType |= inferFunctionReturnType(F);
    }
    if (inferredRetType)
      LLVM_DEBUG(dbgs() << ">> Inferred function return type\n");
    localChanged |= inferredRetType;

    // Infer type of the supplied variables.
    bool inferredVarType = false;
    for (auto *var : vars) {
      inferredVarType |= inferMemoryType(var);
    }
    if (inferredVarType)
      LLVM_DEBUG(dbgs() << ">> Inferred variable type\n");
    localChanged |= inferredVarType;

    // The standard loop above failed to find any changes, but some instructions
    // are still waiting for a type, most of them checks that can never succeed.
    // Give them one, and continue with the types that depend on them. This must
    // come before the reset step: that would mark a function that returns the
    // result of such an instruction as one that never returns.
    // All of them get their type at once, even if one depends on the result of
    // another. Its type is then wider than necessary (dz 01a2ab35-2a26).
    if (!localChanged && !waiting_.empty()) {
      LLVM_DEBUG(dbgs() << ">> Resolving waiting instructions\n");
      impossible_.insert(waiting_.begin(), waiting_.end());
      localChanged = true;
    }

    // The standard loop above failed to find any changes.
    // Run the reset step to populate remaining NoTypes.
    // Then we continue running the loop to ensure that we converge to the
    // correct types (e.g. PhiInst type should be the union of the operands).
    // We only have to do this once for this set of functions, so also check
    // haveRunReset.
    if (!localChanged && !haveRunReset) {
      for (Function *F : functions) {
        localChanged |= resetReturnAndParamNoTypesToPrePass(F);
      }
      for (Variable *var : vars) {
        localChanged |= resetVariableNoTypesToPrePass(var);
      }
      haveRunReset = true;
      if (localChanged)
        LLVM_DEBUG(dbgs() << ">> Reset NoTypes\n");
    }

    // Looking at every instruction is only necessary if this sweep, which has
    // changed nothing, has found one without a type.
    if (!localChanged && foundMissingType_)
      localChanged = restoreMissingTypes(functions);
  } while (localChanged);

  // Since we always infer from scratch, the inference has always "changed".
  return true;
}

/// Type of a group of functions and variables that should be processed
/// together by type inference.
using Partition = std::pair<std::vector<Function *>, std::vector<Variable *>>;

/// Partition the functions and variables in \p M into groups such that no type
/// information flows between groups. A function or variable is in the same
/// group as every function that uses it. The only exception is a function that
/// does nothing else with it than create a closure of it, which does not carry
/// types. Variables without users are in no group.
static std::vector<Partition> partitionFunctionsAndVars(Module *M) {
  // EquivalenceClasses basically implements union-find (disjoint-set).
  // This is convenient for finding all the functions use each other, as well as
  // their shared variables.
  llvh::EquivalenceClasses<const Value *> groups{};
  for (Function &F : *M) {
    // Add the function to the equivalence class, in case it doesn't have any
    // users or captured vars, we will create a new group.
    groups.insert(&F);

    // NOTE: unionSets automatically inserts both arguments if they don't exist
    // before unioning.

    // Include any users of the function, to account for known callsites.
    // Skip closure creation: the type of the closure depends only on the
    // declaration of F, not on anything inferred here. Bundles create every
    // module in the global function, so including it would put the whole
    // bundle in one group and iterate all of it until convergence.
    for (const Instruction *user : F.getUsers()) {
      if (llvh::isa<BaseCreateCallableInst>(user))
        continue;
      groups.unionSets(&F, user->getFunction());
    }
  }

  // Iterate over all the variables, and union them with the functions that use
  // them. This ensures that all functions that access a variable are in the
  // same group as the variable. Unlike with functions, we disregard variables
  // that are unused, since there is nothing to meaningfully infer.
  for (VariableScope &VS : M->getVariableScopes()) {
    for (const Variable *V : VS.getVariables()) {
      for (const Instruction *user : V->getUsers()) {
        groups.unionSets(V, user->getFunction());
      }
    }
  }

  // Convert the EquivalenceClasses into a vector of vectors for faster
  // iteration.
  // Can't iterate the EquivalenceClasses directly because it uses pointers as
  // keys and we want a deterministic ordering.

  // Map from leader to index so we can use findLeader.
  llvh::DenseMap<const Value *, unsigned> groupIndices;
  // List of the groups, where group i has a leader and
  // groupIndices[leader] == i.
  std::vector<Partition> res;
  for (Function &F : *M) {
    const Value *leader = *groups.findLeader(&F);
    auto [it, inserted] = groupIndices.try_emplace(leader, res.size());
    if (inserted)
      res.emplace_back();

    res[it->second].first.push_back(&F);
  }

  for (VariableScope &VS : M->getVariableScopes()) {
    for (Variable *V : VS.getVariables()) {
      // Skip Variables that are not in a group, since they are unused.
      auto leaderIt = groups.findLeader(V);
      if (leaderIt == groups.member_end())
        continue;

      // Any variable that is in a group must have an associated function that
      // uses it, which would have already been inserted.
      const Value *leader = *leaderIt;
      auto it = groupIndices.find(leader);
      assert(it != groupIndices.end() && "Group not found");
      res[it->second].second.push_back(V);
    }
  }
  return res;
}

bool TypeInferenceImpl::runOnModule() {
  bool changed = false;
  LLVM_DEBUG(dbgs() << "\nStart Type Inference on Module\n");

  auto partitionedFuncsAndVars = partitionFunctionsAndVars(M_);
  for (const auto &[funcs, vars] : partitionedFuncsAndVars) {
    changed |= runOnFunctionsAndVars(funcs, vars);
  }
  return changed;
}

} // anonymous namespace

bool TypeInference::runOnModule(Module *M) {
  TypeInferenceImpl impl{M};
  return impl.runOnModule();
}

Pass *hermes::createTypeInference() {
  return new TypeInference();
}

#undef DEBUG_TYPE
