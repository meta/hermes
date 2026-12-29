/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "LoweringPasses.h"

#include "hermes/IR/IRBuilder.h"

namespace hermes::sh {

namespace {

/// Make \p value a value of the union \p type just before \p where, if
/// \p value is a raw integer and \p type is not.
/// \return the new value, or null if \p value can stay as it is.
Value *
bitsToUnion(IRBuilder &builder, Value *value, Type type, Instruction *where) {
  if (!value->getType().isBits32Type() || type.isBits32Type())
    return nullptr;
  builder.setInsertionPoint(where);
  return builder.createLIRBitsToUnionInst(value, type);
}

/// Convert the raw integers in \p F that go into a phi or a stack location of a
/// union type.
/// \return whether there are any.
bool lowerBitsToUnion(Function *F) {
  IRBuilder builder(F);
  bool changed = false;

  for (BasicBlock &BB : *F) {
    for (Instruction &I : BB) {
      if (auto *phi = llvh::dyn_cast<PhiInst>(&I)) {
        // The moves into the phi will be at the end of the predecessors.
        for (unsigned i = 0, e = phi->getNumEntries(); i < e; ++i) {
          auto [value, pred] = phi->getEntry(i);
          if (Value *lowered = bitsToUnion(
                  builder, value, phi->getType(), pred->getTerminator())) {
            phi->updateEntry(i, lowered, pred);
            changed = true;
          }
        }
      } else if (auto *SS = llvh::dyn_cast<StoreStackInst>(&I)) {
        if (Value *lowered = bitsToUnion(
                builder, SS->getValue(), SS->getPtr()->getType(), SS)) {
          SS->setOperand(lowered, StoreStackInst::StoredValueIdx);
          changed = true;
        }
      }
    }
  }
  return changed;
}

} // namespace

Pass *createLowerBitsToUnion() {
  class ThisPass : public FunctionPass {
   public:
    explicit ThisPass() : FunctionPass("LowerBitsToUnion") {}
    bool runOnFunction(Function *F) override {
      return lowerBitsToUnion(F);
    }
  };
  return new ThisPass();
}

} // namespace hermes::sh
