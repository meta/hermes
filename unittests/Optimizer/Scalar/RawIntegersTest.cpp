/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of passes on raw integers, the values of type bits32. No source
/// program needs them here: the tests build the IR.

#include "RawIntegersModule.h"

#include "hermes/Optimizer/Scalar/Utils.h"

#include "gtest/gtest.h"

#include "llvh/Support/raw_ostream.h"

#include <vector>

using namespace hermes;

namespace {

/// Expect that \p value, in the RawIntegersModule RM, has the type \p type.
#define EXPECT_TYPE(value, type)                     \
  EXPECT_EQ((value)->getType(), type)                \
      << (value)->getKindStr().str() << " has type " \
      << RM.str((value)->getType()) << " instead of " << RM.str(type)

/// A conversion replaces the number or the raw integer in the type of its
/// operand, and nothing else.
TEST(RawIntegersTest, InferConversions) {
  RawIntegersModule RM;
  IRBuilder &builder = RM.builder;
  const Type types[] = {
      RM.number, RM.int32, RM.uint32, Type::createUInt31(), RM.any};
  /// The conversions of a value of type \c type to bits and back.
  struct Conversions {
    Type rest;
    Instruction *bits = nullptr;
    Instruction *asSigned = nullptr;
    Instruction *asUnsigned = nullptr;
  };
  std::vector<Conversions> all{};
  const Type noType = Type::createNoType();
  for (Type t : types) {
    for (Type rest : {noType, RM.string, Type::createNullOrUndef()}) {
      Conversions c{RM.either(RM.tc.subtractTy(t, RM.number), rest)};
      // IRBuilder does not create the conversions back if it knows that the
      // number is an integer.
      auto *number =
          llvh::cast<LoadParamInst>(RM.param(RM.either(RM.number, c.rest)));
      c.bits = llvh::cast<Instruction>(builder.createNumberToBits(number));
      c.asSigned = llvh::cast<Instruction>(builder.createSBitsToNumber(c.bits));
      c.asUnsigned =
          llvh::cast<Instruction>(builder.createUBitsToNumber(c.bits));
      RM.use(c.asSigned);
      RM.use(c.asUnsigned);
      // The number has the type that the test is about, and the conversions
      // have one that says less than it could.
      number->getParam()->setType(RM.either(t, rest));
      number->setType(RM.either(t, rest));
      const Type everythingElse = RM.tc.subtractTy(RM.any, RM.number);
      c.bits->setType(RM.either(RM.bits32, everythingElse));
      c.asSigned->setType(RM.either(RM.int32, everythingElse));
      c.asUnsigned->setType(RM.either(RM.uint32, everythingElse));
      all.push_back(c);
    }
  }
  RM.finish();
  RM.inferTypes();

  for (const Conversions &c : all) {
    EXPECT_TYPE(c.bits, RM.either(RM.bits32, c.rest));
    EXPECT_TYPE(c.asSigned, RM.either(RM.int32, c.rest));
    EXPECT_TYPE(c.asUnsigned, RM.either(RM.uint32, c.rest));
  }
}

/// The result of a conversion can have a type that says more than that of the
/// bits, for example if it was a `uint31` before it was converted.
TEST(RawIntegersTest, InferConversionsKeepsNarrowerType) {
  RawIntegersModule RM;
  const Type uint31 = Type::createUInt31();
  Instruction *bits = RM.raw(RM.either(RM.number, RM.string));
  auto *asSigned =
      llvh::cast<Instruction>(RM.builder.createSBitsToNumber(bits));
  auto *asUnsigned =
      llvh::cast<Instruction>(RM.builder.createUBitsToNumber(bits));
  asSigned->setType(RM.either(uint31, RM.string));
  asUnsigned->setType(RM.either(uint31, RM.string));
  RM.use(asSigned);
  RM.use(asUnsigned);
  RM.finish();
  RM.inferTypes();
  EXPECT_TYPE(asSigned, RM.either(uint31, RM.string));
  EXPECT_TYPE(asUnsigned, RM.either(uint31, RM.string));
}

/// Raw integers go through phis, variables and stack locations like other
/// values.
TEST(RawIntegersTest, InferPhisAndLocations) {
  RawIntegersModule RM;
  IRBuilder &builder = RM.builder;
  const Type wide = RM.either(RM.bits32, Type::createNullOrUndef());
  VariableScope *VS = builder.createVariableScope(nullptr);
  auto *scope = builder.createCreateScopeInst(VS, builder.getEmptySentinel());
  auto *plainVar = builder.createVariable(VS, "plain", wide, false);
  auto *unionVar = builder.createVariable(VS, "either", wide, false);
  auto *slot = builder.createAllocStackInst("s", wide);
  Instruction *bits = RM.raw(RM.number);
  builder.createStoreFrameInst(scope, bits, plainVar);
  builder.createStoreFrameInst(scope, bits, unionVar);
  builder.createStoreFrameInst(scope, builder.getLiteralNull(), unionVar);
  builder.createStoreStackInst(bits, slot);
  Value *cond = RM.param(Type::createBoolean());
  BasicBlock *entry = builder.getInsertionBlock();
  BasicBlock *loop = builder.createBasicBlock(RM.F);
  BasicBlock *exit = builder.createBasicBlock(RM.F);
  builder.createBranchInst(loop);
  builder.setInsertionBlock(loop);
  auto *phi = builder.createPhiInst({bits}, {entry});
  auto *next = builder.createBitsBinaryInst(
      ValueKind::BAddInstKind, phi, builder.getLiteralBits32(1));
  phi->addEntry(next, loop);
  builder.createCondBranchInst(cond, loop, exit);
  builder.setInsertionBlock(exit);
  auto *plainLoad = builder.createLoadFrameInst(scope, plainVar);
  auto *unionLoad = builder.createLoadFrameInst(scope, unionVar);
  auto *slotLoad = builder.createLoadStackInst(slot);
  for (Value *V :
       {(Value *)phi,
        (Value *)plainLoad,
        (Value *)unionLoad,
        (Value *)slotLoad})
    RM.use(builder.createSBitsToNumber(V));
  RM.finish();
  RM.inferTypes();

  EXPECT_TYPE(phi, RM.bits32);
  EXPECT_TYPE(plainVar, RM.bits32);
  EXPECT_TYPE(plainLoad, RM.bits32);
  EXPECT_TYPE(unionVar, RM.either(RM.bits32, RM.null));
  EXPECT_TYPE(unionLoad, RM.either(RM.bits32, RM.null));
  EXPECT_TYPE(slotLoad, RM.bits32);
}

/// If inference finds that no value of its operand can be converted, a
/// conversion is in code that is never reached. It keeps its type, on which its
/// users rely.
TEST(RawIntegersTest, InferContradictoryTypes) {
  RawIntegersModule RM;
  IRBuilder &builder = RM.builder;
  BasicBlock *entry = builder.getInsertionBlock();
  BasicBlock *next = builder.createBasicBlock(RM.F);
  Value *string = RM.param(RM.string);
  builder.createBranchInst(next);
  builder.setInsertionBlock(next);
  // The type of the phi will turn out to be string.
  auto *phi = builder.createPhiInst({string}, {entry});
  phi->setType(RM.either(RM.number, RM.string));
  auto *bits = llvh::cast<Instruction>(builder.createNumberToBits(phi));
  auto *onlyBits = builder.createUnionNarrowTrustedInst(bits, RM.bits32);
  auto *add = builder.createBitsBinaryInst(
      ValueKind::BAddInstKind, onlyBits, builder.getLiteralBits32(1));
  RM.use(builder.createSBitsToNumber(add));
  // Casts of null, a value without raw integers.
  Value *null = RM.param(RM.null);
  auto *cast = builder.createCheckedTypeCastInst(null, RM.bits32);
  auto *narrow = builder.createUnionNarrowTrustedInst(null, RM.bits32);
  auto *castAsNumber =
      llvh::cast<Instruction>(builder.createUBitsToNumber(cast));
  RM.use(castAsNumber);
  RM.use(builder.createSBitsToNumber(narrow));
  RM.finish();
  RM.inferTypes();

  EXPECT_TYPE(phi, RM.string);
  EXPECT_TYPE(bits, RM.string);
  EXPECT_TYPE(onlyBits, RM.bits32);
  EXPECT_TYPE(cast, RM.bits32);
  EXPECT_TYPE(narrow, RM.bits32);
  EXPECT_TYPE(castAsNumber, RM.uint32);

  // The same with the other passes that use types.
  RM.run([](PassManager &PM) {
    PM.addInstSimplify();
    PM.addCSE();
    PM.addTypeInference();
    PM.addInstSimplify();
  });
}

/// A value that replaces another one is narrowed if its type does not fit an
/// instruction for raw integers.
TEST(RawIntegersTest, NarrowForUsers) {
  RawIntegersModule RM;
  IRBuilder &builder = RM.builder;
  const Type object = Type::createObject();
  const Type undefined = Type::createUndefined();
  const Type bitsOrNull = RM.either(RM.bits32, RM.null);
  const Type bitsOrString = RM.either(RM.bits32, RM.string);
  /// \return a value of type \p t.
  auto value = [&](Type t) {
    return builder.createUnionNarrowTrustedInst(
        builder.getLiteralUndefined(), t);
  };
  /// Create a user with \p addUser and replace its operand of type \p oldType
  /// by a value of type \p newType.
  /// \return whether that value was narrowed.
  auto isNarrowed = [&](Type oldType,
                        Type newType,
                        llvh::function_ref<void(Value *)> addUser) {
    auto *old = value(oldType);
    Value *replacement = value(newType);
    addUser(old);
    Value *used = narrowForUsers(builder, old, replacement);
    if (used == replacement)
      return false;
    EXPECT_TRUE(llvh::isa<UnionNarrowTrustedInst>(used));
    EXPECT_TYPE(used, oldType);
    return true;
  };

  Value *one = builder.getLiteralBits32(1);
  // Operations.
  auto binary = [&](Value *V) {
    builder.createBitsBinaryInst(ValueKind::BAddInstKind, one, V);
  };
  auto compare = [&](Value *V) {
    builder.createBitsCompareInst(ValueKind::BEqInstKind, V, one);
  };
  auto toUnion = [&](Value *V) {
    builder.createLIRBitsToUnionInst(V, bitsOrString);
  };
  EXPECT_TRUE(isNarrowed(RM.bits32, RM.null, binary));
  EXPECT_TRUE(isNarrowed(RM.bits32, bitsOrNull, binary));
  EXPECT_TRUE(isNarrowed(RM.bits32, RM.null, compare));
  EXPECT_TRUE(isNarrowed(RM.bits32, RM.null, toUnion));

  // Conversions.
  auto toBits = [&](Value *V) { builder.createNumberToBits(V); };
  auto asSigned = [&](Value *V) { builder.createSBitsToNumber(V); };
  auto asUnsigned = [&](Value *V) { builder.createUBitsToNumber(V); };
  EXPECT_TRUE(isNarrowed(RM.number, RM.any, toBits));
  EXPECT_TRUE(isNarrowed(bitsOrNull, RM.any, asSigned));
  EXPECT_TRUE(isNarrowed(bitsOrNull, RM.any, asUnsigned));
  EXPECT_FALSE(isNarrowed(bitsOrNull, RM.bits32, asSigned));

  // Everything that takes only JavaScript values.
  auto isNull = [&](Value *V) {
    builder.createBinaryOperatorInst(
        V, builder.getLiteralNull(), ValueKind::BinaryStrictlyEqualInstKind);
  };
  auto storeProperty = [&](Value *V) { RM.use(V); };
  EXPECT_TRUE(isNarrowed(RM.null, bitsOrNull, storeProperty));
  EXPECT_TRUE(isNarrowed(RM.null, bitsOrNull, isNull));
  EXPECT_FALSE(
      isNarrowed(bitsOrNull, RM.either(bitsOrNull, RM.string), isNull));

  // The index of an array access, but not the array or the element.
  Value *array = value(object);
  auto loadIndex = [&](Value *V) {
    builder.createFastArrayLoadInst(array, V, RM.number);
  };
  auto loadArray = [&](Value *V) {
    builder.createFastArrayLoadInst(V, one, RM.number);
  };
  auto storeIndex = [&](Value *V) {
    builder.createFastArrayStoreInst(builder.getLiteralNull(), array, V);
  };
  auto storeValue = [&](Value *V) {
    builder.createFastArrayStoreInst(V, array, one);
  };
  EXPECT_TRUE(isNarrowed(RM.bits32, RM.null, loadIndex));
  EXPECT_TRUE(isNarrowed(RM.bits32, RM.null, storeIndex));
  EXPECT_FALSE(isNarrowed(object, RM.any, loadArray));
  EXPECT_FALSE(isNarrowed(RM.null, RM.any, storeValue));

  // Comparisons of a raw integer with null or undefined.
  Value *rawOrNull = value(bitsOrNull);
  Value *anyValue = value(RM.any);
  for (ValueKind kind :
       {ValueKind::BinaryEqualInstKind,
        ValueKind::BinaryNotEqualInstKind,
        ValueKind::BinaryStrictlyEqualInstKind,
        ValueKind::BinaryStrictlyNotEqualInstKind}) {
    auto rawWith = [&](Value *V) {
      builder.createBinaryOperatorInst(rawOrNull, V, kind);
    };
    auto withRaw = [&](Value *V) {
      builder.createBinaryOperatorInst(V, rawOrNull, kind);
    };
    auto withAny = [&](Value *V) {
      builder.createBinaryOperatorInst(V, anyValue, kind);
    };
    EXPECT_TRUE(isNarrowed(RM.null, RM.any, rawWith));
    EXPECT_TRUE(isNarrowed(RM.null, RM.any, withRaw));
    EXPECT_FALSE(isNarrowed(RM.null, undefined, withRaw));
    EXPECT_FALSE(isNarrowed(RM.null, RM.any, withAny));
  }
  // Nothing else compares raw integers.
  EXPECT_FALSE(isNarrowed(RM.null, RM.any, [&](Value *V) {
    builder.createBinaryOperatorInst(
        V, anyValue, ValueKind::BinaryLessThanInstKind);
  }));

  // Phis.
  auto phi = [&](Value *V) {
    BasicBlock *pred = builder.getInsertionBlock();
    BasicBlock *next = builder.createBasicBlock(RM.F);
    builder.createBranchInst(next);
    builder.setInsertionBlock(next);
    builder.createPhiInst({V}, {pred});
  };
  auto phiOfUnion = [&](Value *V) {
    phi(V);
    llvh::cast<Instruction>(V->getUsers().back())->setType(bitsOrNull);
  };
  EXPECT_TRUE(isNarrowed(RM.bits32, RM.null, phi));
  EXPECT_FALSE(isNarrowed(RM.bits32, RM.null, phiOfUnion));

  // Casts to raw integers.
  auto castToBits = [&](Value *V) {
    builder.createCheckedTypeCastInst(V, RM.bits32);
  };
  auto narrowToBits = [&](Value *V) {
    builder.createUnionNarrowTrustedInst(V, bitsOrString);
  };
  auto castToString = [&](Value *V) {
    builder.createCheckedTypeCastInst(V, RM.string);
  };
  EXPECT_TRUE(isNarrowed(RM.null, RM.any, castToBits));
  EXPECT_TRUE(isNarrowed(RM.null, RM.any, narrowToBits));
  EXPECT_FALSE(isNarrowed(RM.null, RM.string, castToBits));
  EXPECT_FALSE(isNarrowed(RM.null, RM.string, narrowToBits));
  EXPECT_FALSE(isNarrowed(RM.null, RM.any, castToString));
  // The target of the cast counts, not only its type.
  EXPECT_TRUE(isNarrowed(RM.null, RM.any, [&](Value *V) {
    builder.createCheckedTypeCastInst(V, bitsOrString)->setType(RM.string);
  }));
}

/// A cast of a cast becomes one, unless a value that the first one rejects
/// would pass the second one, because raw integers and numbers have the same
/// tag.
TEST(RawIntegersTest, CastOfCast) {
  for (bool isRaw : {false, true}) {
    for (bool sameRepresentation : {false, true}) {
      RawIntegersModule RM;
      IRBuilder &builder = RM.builder;
      Type all = RM.either(RM.number, RM.either(RM.string, RM.null));
      Value *value = isRaw ? RM.raw(all) : RM.param(all);
      auto *first = builder.createCheckedTypeCastInst(
          value, RM.either(RM.string, RM.null));
      auto *second = builder.createCheckedTypeCastInst(
          first,
          RM.either(
              isRaw == sameRepresentation ? RM.bits32 : RM.number, RM.string));
      RM.use(builder.createSBitsToNumber(second));
      RM.finish();
      RM.run([](PassManager &PM) { PM.addInstSimplify(); });
      EXPECT_EQ(
          second->getCheckedValue(),
          sameRepresentation ? value : (Value *)first);
      EXPECT_TYPE(second, RM.string);
    }
  }
}

/// A stack location of type bits32 that is read before it is written. A typed
/// variable never is, but the value that replaces the load still has to fit. It
/// must be a real integer, because an operation on it is pure, so that it can
/// be moved to a place where it is executed.
TEST(RawIntegersTest, LoadWithoutStore) {
  for (bool legacy : {false, true}) {
    for (bool isUnion : {false, true}) {
      RawIntegersModule RM;
      IRBuilder &builder = RM.builder;
      const Type type = isUnion ? RM.either(RM.bits32, RM.string) : RM.bits32;
      auto *slot = builder.createAllocStackInst("s", type);
      auto *load = builder.createLoadStackInst(slot);
      Instruction *used = RM.use(builder.createSBitsToNumber(load));
      builder.createStoreStackInst(builder.getLiteralBits32(5), slot);
      RM.finish();
      RM.run([legacy](PassManager &PM) {
        if (legacy)
          PM.addMem2Reg();
        else
          PM.addSimpleMem2Reg();
      });

      auto *conversion = llvh::dyn_cast<BitsToNumberInst>(
          llvh::cast<StorePropertyInst>(used)->getStoredValue());
      ASSERT_NE(conversion, nullptr);
      EXPECT_EQ(conversion->getSingleOperand(), builder.getLiteralBits32(0));
    }
  }
}

/// A function with a parameter of a union type is inlined where the argument is
/// null, and one with an argument that is known less well than the parameter.
/// The conversion in it and its users then have contradictory types, or need a
/// narrow.
TEST(RawIntegersTest, InlineParameterWithOtherType) {
  for (bool withNull : {true, false}) {
    RawIntegersModule RM;
    IRBuilder &builder = RM.builder;
    Function *caller = RM.F;
    RM.startFunction("callee");
    Function *callee = RM.F;
    callee->getAttributesRef(&RM.M)._allCallsitesKnownInStrictMode = true;
    Value *P = RM.param(withNull ? RM.either(RM.number, RM.null) : RM.null);
    // For the parameter of type null, the conversion has nothing to convert,
    // which is what is left of a cast that always fails.
    Value *bits = builder.createNumberToBits(P);
    auto *cast = builder.createCheckedTypeCastInst(bits, RM.bits32);
    auto *add = builder.createBitsBinaryInst(
        ValueKind::BAddInstKind, cast, builder.getLiteralBits32(1));
    builder.createReturnInst(builder.createSBitsToNumber(add));

    RM.F = caller;
    builder.setInsertionBlock(&*caller->begin());
    Value *arg = withNull ? builder.getLiteralNull() : RM.param(RM.any);
    auto *call = builder.createCallInst(
        builder.getLiteralUndefined(),
        callee,
        /* calleeIsAlwaysClosure */ true,
        builder.getEmptySentinel(),
        builder.getLiteralUndefined(),
        builder.getLiteralUndefined(),
        {arg});
    RM.use(call);
    RM.finish();

    RM.run([](PassManager &PM) { PM.addInlining(); });
    bool found = false;
    for (BasicBlock &BB : *caller) {
      for (Instruction &I : BB) {
        EXPECT_FALSE(llvh::isa<CallInst>(I)) << "the function was not inlined";
        found |= llvh::isa<BitsBinaryInst>(I);
      }
    }
    EXPECT_TRUE(found);
    RM.run([](PassManager &PM) {
      PM.addTypeInference();
      PM.addInstSimplify();
      PM.addDCE();
      PM.addTypeInference();
      PM.addInstSimplify();
    });
  }
}

/// Two conversions of the same bits are the same, unless they read them with
/// another sign.
TEST(RawIntegersTest, IdenticalConversionsInCSE) {
  RawIntegersModule RM;
  IRBuilder &builder = RM.builder;
  Instruction *bits = RM.raw(RM.number);
  // IRBuilder does not look for an existing conversion.
  Value *signed1 = builder.createSBitsToNumber(bits);
  Value *signed2 = builder.createSBitsToNumber(bits);
  Value *unsigned1 = builder.createUBitsToNumber(bits);
  ASSERT_NE(signed1, signed2);
  auto *store1 = llvh::cast<StorePropertyInst>(RM.use(signed1));
  auto *store2 = llvh::cast<StorePropertyInst>(RM.use(signed2));
  auto *store3 = llvh::cast<StorePropertyInst>(RM.use(unsigned1));
  RM.finish();
  RM.run([](PassManager &PM) { PM.addCSE(); });
  EXPECT_EQ(store1->getStoredValue(), store2->getStoredValue());
  EXPECT_EQ(store1->getStoredValue(), signed1);
  EXPECT_EQ(store3->getStoredValue(), unsigned1);
}

/// All instructions for raw integers are pure: DCE removes them if their result
/// is not used, and CodeMotion moves them out of a loop.
TEST(RawIntegersTest, InstructionsArePure) {
  RawIntegersModule RM;
  IRBuilder &builder = RM.builder;
  Instruction *bits = RM.raw(RM.number);
  std::vector<Instruction *> insts{
      bits,
      llvh::cast<Instruction>(builder.createSBitsToNumber(bits)),
      llvh::cast<Instruction>(builder.createUBitsToNumber(bits)),
      builder.createLIRBitsToUnionInst(bits, RM.either(RM.bits32, RM.null))};
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BitsBinaryInst); ++i) {
    insts.push_back(builder.createBitsBinaryInst(
        HERMES_IR_OFFSET_TO_KIND(BitsBinaryInst, i),
        bits,
        builder.getLiteralBits32(3)));
  }
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BitsCompareInst); ++i) {
    insts.push_back(builder.createBitsCompareInst(
        HERMES_IR_OFFSET_TO_KIND(BitsCompareInst, i),
        bits,
        builder.getLiteralBits32(3)));
  }
  for (Instruction *inst : insts)
    EXPECT_TRUE(inst->getSideEffect().isPure()) << inst->getName().str();
  RM.finish();
  RM.run([](PassManager &PM) { PM.addDCE(); });
  EXPECT_EQ(RM.F->begin()->size(), 1u) << "only the return is left";
}

} // namespace
