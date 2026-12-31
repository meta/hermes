/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "LoweringPipelines.h"

#include "BytecodeGenerator.h"
#include "hermes/BCGen/HBC/BytecodeStream.h"
#include "hermes/BCGen/HBC/HVMRegisterAllocator.h"
#include "hermes/BCGen/HBC/Passes.h"
#include "hermes/BCGen/HBC/Passes/InsertProfilePoint.h"
#include "hermes/BCGen/HBC/Passes/LowerBits32.h"
#include "hermes/BCGen/HBC/Passes/OptParentEnvironment.h"
#include "hermes/BCGen/HBC/Passes/PeepholeLowering.h"
#include "hermes/BCGen/HBC/Passes/ReorderRegisters.h"
#include "hermes/BCGen/LowerScopes.h"
#include "hermes/BCGen/LowerStoreInstrs.h"
#include "hermes/BCGen/Lowering.h"
#include "hermes/BCGen/MovElimination.h"
#include "hermes/IR/IRVerifier.h"

namespace hermes {
namespace hbc {

/// \return whether the frame registers and variables of \p M can hold raw
///   integers. This must be the same for all functions, because they share the
///   variables.
static bool canKeepRawIntegers(
    Module *M,
    const BytecodeGenerationOptions &options) {
  const Context &context = M->getContext();
  return options.optimizationEnabled &&
      // The debugger reads and writes variables as JS values.
      context.getDebugInfoSetting() != DebugInfoSetting::ALL &&
      // A check compares with the exact result, which is a number, so each
      // operation would need several conversions.
      !context.getCodeGenerationSettings().checkIntegerOverflow;
}

void lowerModuleIR(Module *M, const BytecodeGenerationOptions &options) {
  if (M->isLowered())
    return;

  PassManager PM("HBC Lowering");
  const bool rawIntegers = canKeepRawIntegers(M, options);
  // If there are no raw integers after this, no other pass has to expect them.
  if (!rawIntegers)
    PM.addPass(createLowerBits32());
  // LowerGeneratorFunction produces ThrowTypeErrorInst, so it should run before
  // PeepholeLowering.
  PM.addLowerGeneratorFunction();
  // LowerGeneratorFunction can store the condition of a branch in a variable,
  // so only now it is known which comparisons need a result.
  if (rawIntegers)
    PM.addPass(createLegalizeBits32());

  // Scope lowering must run before OptParentEnvironment because it operates on
  // LIRResolveScopeInst.
  PM.addPass(createLowerScopes());

  if (options.optimizationEnabled) {
    // TODO(T204084366): TypeInference must run before OptEnvironmentInit,
    // because the latter will remove stores that may affect the inferred type.
    PM.addTypeInference();
    // OptEnvironmentInit needs to run before LoadConstants and
    // OptParentEnvironment.
    PM.addPass(createOptEnvironmentInit());
    // OptParentEnvironment needs to run before PeepholeLowering because the
    // latter modifies the parent scope of closures.
    PM.addPass(createOptParentEnvironment());
  }

  // LowerPrivateBrandCheck produces ThrowTypeErrorInst, which is lowered by
  // PeepholeLowering. Therefore, LowerPrivateBrandCheck must run before.
  PM.addPass(createLowerPrivateBrandCheck());
  // Lowering ExponentiationOperator and ThrowTypeError (in PeepholeLowering)
  // needs to run before LowerBuiltinCalls because it introduces calls to
  // HermesInternal.
  PM.addPass(createPeepholeLowering(options.optimizationEnabled));
  // LowerBuilinCalls needs to run before the rest of the lowering.
  PM.addPass(createLowerBuiltinCalls());
  // Turn Calls into CallNs.
  PM.addPass(new LowerCalls());
  // It is important to run LowerNumericProperties before LoadConstants
  // as LowerNumericProperties could generate new constants.
  PM.addPass(new LowerNumericProperties());
  // Lower AllocObjectLiteral into a mixture of LIRAllocObjectFromBufferInst,
  // AllocObjectInst, DefineOwnPropertyInst and StorePropertyInst.
  PM.addPass(new LowerAllocObjectLiteral());
  PM.addPass(new LowerArgumentsArray());
  PM.addPass(new LimitAllocArray(UINT16_MAX));
  PM.addPass(new DedupReifyArguments());
  PM.addPass(new LowerSwitchIntoJumpTables());
  PM.addPass(new SwitchLowering());
  PM.addPass(new LoadConstants());
  if (options.optimizationEnabled) {
    // Reduce comparison and conditional jump to single comparison jump
    PM.addPass(new LowerCondBranch());
    // Move loads to child blocks if possible.
    PM.addCodeMotion();
    // Eliminate common LIRLoadConstInsts.
    // TODO(T140823187): Run before CodeMotion too.
    // Avoid pushing LIRLoadConstInsts down into individual blocks,
    // preventing their elimination.
    PM.addCSE();
    // Drop unused LoadParamInsts.
    PM.addDCE();
  }

  if (!PM.run(M))
    return;
  M->setLowered(true);

  if (options.verifyIR &&
      !verifyModule(*M, &llvh::errs(), VerificationMode::IR_LOWERED)) {
    M->getContext().getSourceErrorManager().error(
        SMLoc{}, "Lowered IR verification failed");
    M->dump(llvh::errs());
    return;
  }
}

void lowerAllocatedFunctionIR(
    Function *F,
    HVMRegisterAllocator &RA,
    const BytecodeGenerationOptions &options) {
  PassManager PM("HBC LowerAllocatedFunctionIR");
  if (options.optimizationEnabled) {
    PM.addPass(new MovElimination(RA));
    if (options.reorderRegisters) {
      PM.addPass(createReorderRegisters(RA));
    }
  }
  PM.addPass(new LowerStoreInstrs(RA));
  PM.addPass(new InitCallFrame(RA));
  if (options.optimizationEnabled) {
    PM.addPass(new MovElimination(RA));
    PM.addPass(new RecreateCheapValues(RA));
    PM.addPass(new LoadConstantValueNumbering(RA));
  }
  PM.addPass(new SpillRegisters(RA));
  if (options.basicBlockProfiling) {
    // Insert after all other passes so that it sees final basic block
    // list.
    PM.addPass(new InsertProfilePoint());
  }
  PM.run(F);
}

} // namespace hbc
} // namespace hermes
