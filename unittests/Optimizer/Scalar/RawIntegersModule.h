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

#include "llvh/ADT/STLExtras.h"
#include "llvh/Support/raw_ostream.h"

#include <memory>
#include <string>
#include <utility>

namespace hermes {

/// A module with raw integers, for tests that build IR and run passes on it.
class RawIntegersModule {
  /// The context of the module.
  std::shared_ptr<Context> context_ = createContext();

  /// \return a context for modules that are verified after each pass.
  static std::shared_ptr<Context> createContext() {
    CodeGenerationSettings settings;
    settings.verifyIRBetweenPasses = true;
    return std::make_shared<Context>(std::move(settings));
  }

 public:
  /// The module.
  Module M{context_};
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

  RawIntegersModule() {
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

} // namespace hermes

#endif
