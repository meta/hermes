/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_UNITTESTS_OPTIMIZER_SCALAR_RAWINTEGERSMODULE_H
#define HERMES_UNITTESTS_OPTIMIZER_SCALAR_RAWINTEGERSMODULE_H

#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IRVerifier.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/PassManager.h"

#include "gtest/gtest.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/Support/Format.h"
#include "llvh/Support/raw_ostream.h"

#include <memory>
#include <string>
#include <utility>

namespace hermes {

/// A module with raw integers, for tests that build IR and run passes on it.
class RawIntegersModule {
 public:
  /// The module.
  Module M;
  /// Adds instructions to the current function.
  IRBuilder builder{&M};
  /// The types of the module.
  TypeContext &tc = M.getTypeContext();
  /// The current function.
  Function *F = nullptr;

  /// Some types.
  const Type bits32 = Type::createBits32();
  const Type number = Type::createNumber();
  const Type int32 = Type::createInt32();
  const Type uint32 = Type::createUint32();
  const Type string = Type::createString();
  const Type null = Type::createNull();
  const Type any = Type::createAnyType();

  /// \return the default settings, but the module is verified after each pass.
  static CodeGenerationSettings verifyingSettings() {
    CodeGenerationSettings settings;
    settings.verifyIRBetweenPasses = true;
    return settings;
  }

  /// \param optSettings the settings for the optimizer.
  /// \param settings the other settings of the context.
  explicit RawIntegersModule(
      OptimizationSettings optSettings = {},
      CodeGenerationSettings settings = verifyingSettings())
      : M(std::make_shared<Context>(std::move(settings), optSettings)) {
    M.setHasRawIntegers(true);
    startFunction("f");
    M.setTopLevelFunction(F);
  }

  /// Start a function with the name \p name. Its callers are not known, so the
  /// parameters keep the type they are created with.
  void startFunction(const char *name) {
    F = builder.createFunction(
        name, Function::DefinitionKind::ES5Function, true);
    builder.createJSThisParam(F);
    F->setExpectedParamCountIncludingThis(1);
    builder.setInsertionBlock(builder.createBasicBlock(F));
  }

  /// \return the union of \p a and \p b.
  Type either(Type a, Type b) {
    return tc.unionTy(a, b);
  }

  /// \return a value of type \p t, which contains no raw integer.
  Value *param(Type t) {
    auto *P = builder.createJSDynamicParam(F, "p");
    P->setType(t);
    return builder.createLoadParamInst(P);
  }

  /// \return a raw integer, or a value of a union with one, from a parameter.
  /// \param t the type of the parameter.
  Instruction *raw(Type t) {
    return llvh::cast<Instruction>(builder.createNumberToBits(param(t)));
  }

  /// Keep \p value, a JavaScript value, from being removed.
  /// \return the instruction that uses it.
  Instruction *use(Value *value) {
    return builder.createStorePropertyInst(
        value, builder.getGlobalObject(), "used");
  }

  /// End the current function.
  void finish() {
    builder.createReturnInst(builder.getLiteralUndefined());
    EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  }

  /// Run the passes that \p add adds.
  void run(llvh::function_ref<void(PassManager &)> add) {
    PassManager PM("RawIntegersTest");
    add(PM);
    PM.run(&M);
    EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  }

  /// Infer the types of the module.
  void inferTypes() {
    run([](PassManager &PM) { PM.addTypeInference(); });
  }

  /// Print \p t for a failure message.
  std::string str(Type t) const {
    std::string s;
    llvh::raw_string_ostream os(s);
    os << M.getTypeContext().fmt(t);
    return os.str();
  }
};

/// \return the name of \p kind without "Inst" at the end.
inline std::string kindName(ValueKind kind) {
  llvh::StringRef name;
  switch (kind) {
#define DEF_VALUE(CLASS, PARENT) \
  case ValueKind::CLASS##Kind:   \
    name = #CLASS;               \
    break;
#define DEF_TAG(NAME, PARENT) \
  case ValueKind::NAME##Kind: \
    name = #NAME;             \
    break;
#include "hermes/IR/ValueKinds.def"
    default:
      break;
  }
  name.consume_back("Inst");
  return name.str();
}

/// A module with raw integers whose values can be printed as expressions.
class RawIntegersExpressions : public RawIntegersModule {
  /// The names of the values that are members.
  llvh::DenseMap<const Value *, const char *> names_{};

 public:
  using RawIntegersModule::RawIntegersModule;

  /// Give \p value the name \p name.
  template <typename T>
  T *named(T *value, const char *name) {
    names_[value] = name;
    return value;
  }

  /// The scope of the variables of the function.
  CreateScopeInst *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr),
      builder.getEmptySentinel());

  /// Raw integers.
  Instruction *a = named(load(bits32), "a");
  Instruction *b = named(load(bits32), "b");
  /// A raw integer or a string.
  Instruction *orString = named(load(either(bits32, string)), "orString");
  /// A raw integer or undefined.
  Instruction *orUndef =
      named(load(either(bits32, Type::createUndefined())), "orUndef");
  /// A number.
  Instruction *n = named(load(number), "n");
  /// Numbers with integer types.
  Instruction *i = named(load(int32), "i");
  Instruction *u = named(load(uint32), "u");
  /// A string.
  Instruction *s = named(load(string), "s");
  /// null.
  Instruction *nullValue = named(load(null), "null");
  /// A boolean.
  Instruction *cond = named(load(Type::createBoolean()), "cond");

  /// \return a new value of type \p t, loaded from a variable.
  Instruction *load(Type t) {
    return builder.createLoadFrameInst(
        scope,
        builder.createVariable(scope->getVariableScope(), "v", t, false));
  }

  /// \return the literal \p value.
  LiteralBits32 *raw(uint32_t value) {
    return builder.getLiteralBits32(value);
  }
  LiteralNumber *num(double value) {
    return builder.getLiteralNumber(value);
  }

  /// End the current block with a branch on \c cond to two new blocks, which
  /// both go to a third one. Add instructions there.
  /// \return the first two blocks.
  std::pair<BasicBlock *, BasicBlock *> diamond() {
    BasicBlock *left = builder.createBasicBlock(F);
    BasicBlock *right = builder.createBasicBlock(F);
    BasicBlock *join = builder.createBasicBlock(F);
    builder.createCondBranchInst(cond, left, right);
    builder.setInsertionBlock(left);
    builder.createBranchInst(join);
    builder.setInsertionBlock(right);
    builder.createBranchInst(join);
    builder.setInsertionBlock(join);
    return {left, right};
  }

  /// \return a phi of \p left and \p right in a new block.
  PhiInst *phi(Value *left, Value *right) {
    auto [leftBlock, rightBlock] = diamond();
    return builder.createPhiInst({left, right}, {leftBlock, rightBlock});
  }

  /// Keep \p value from being removed. The user accepts every value of the type
  /// that \p value has now.
  StoreFrameInst *useAny(Value *value) {
    return builder.createStoreFrameInst(
        scope,
        value,
        builder.createVariable(
            scope->getVariableScope(), "used", value->getType(), false));
  }

  /// \return \p value as an expression of literals and members, for example
  ///   `BAdd(a, 5)`. A literal of type bits32 ends with `b`. An instruction
  ///   that depends on itself is printed as `...` there.
  std::string expr(const Value *value) {
    auto it = names_.find(value);
    if (it != names_.end())
      return it->second;
    std::string text;
    llvh::raw_string_ostream os(text);
    if (auto *literal = llvh::dyn_cast<LiteralBits32>(value)) {
      os << static_cast<int32_t>(literal->getData()) << "b";
    } else if (auto *number = llvh::dyn_cast<LiteralNumber>(value)) {
      os << llvh::format("%.12g", number->getValue());
    } else if (auto *boolean = llvh::dyn_cast<LiteralBool>(value)) {
      os << (boolean->getValue() ? "true" : "false");
    } else if (auto *string = llvh::dyn_cast<LiteralString>(value)) {
      os << '"' << string->getValue().str() << '"';
    } else if (auto *type = llvh::dyn_cast<LiteralIRType>(value)) {
      os << tc.fmt(type->getData());
    } else if (auto *types = llvh::dyn_cast<LiteralTypeOfIsTypes>(value)) {
      os << "types:" << types->getData().getRaw();
    } else if (auto *inst = llvh::dyn_cast<Instruction>(value)) {
      os << kindName(inst->getKind()) << "(";
      names_[inst] = "...";
      bool first = true;
      for (unsigned i = 0, e = inst->getNumOperands(); i < e; ++i) {
        // The blocks of a phi.
        if (llvh::isa<BasicBlock>(inst->getOperand(i)))
          continue;
        os << (first ? "" : ", ") << expr(inst->getOperand(i));
        first = false;
      }
      names_.erase(inst);
      os << ")";
    } else {
      os << kindName(value->getKind());
    }
    return os.str();
  }
};

} // namespace hermes

#endif
