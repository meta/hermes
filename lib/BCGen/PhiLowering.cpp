/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/PhiLowering.h"

#include "hermes/IR/CFG.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/ADT/SmallVector.h"

namespace hermes {

/// \returns true if the MOVs that write \p P at the end of the predecessors of
/// its block may clobber a value of \p P that is still needed. That is the case
/// if P is read by another phi on an edge out of such a predecessor, by the
/// terminator of such a predecessor, or if P is live into one of its other
/// successors.
static bool phiNeedsCopy(PhiInst *P) {
  BasicBlock *parent = P->getParent();
  // The predecessors whose MOV writes a new value into P. P's own entry
  // (`P := P`) leaves the register unchanged.
  llvh::SmallPtrSet<BasicBlock *, 8> writers;
  for (unsigned i = 0, e = P->getNumEntries(); i < e; ++i) {
    auto [value, from] = P->getEntry(i);
    if (value != P)
      writers.insert(from);
  }

  // Blocks where P is live on entry. P is defined in its parent, so the
  // backward walk stops there.
  llvh::SmallPtrSet<BasicBlock *, 16> liveIn;
  llvh::SmallVector<BasicBlock *, 16> worklist;
  auto addLiveIn = [&](BasicBlock *BB) {
    if (BB != parent && liveIn.insert(BB).second)
      worklist.push_back(BB);
  };

  // A phi appears among the users once for each of its entries that reads P.
  llvh::SmallPtrSet<PhiInst *, 4> visitedPhis;
  for (auto *U : P->getUsers()) {
    if (auto *phi = llvh::dyn_cast<PhiInst>(U)) {
      if (!visitedPhis.insert(phi).second)
        continue;
      for (unsigned i = 0, e = phi->getNumEntries(); i < e; ++i) {
        auto [value, from] = phi->getEntry(i);
        if (value != P)
          continue;
        // Another phi may read P after P's MOV in the same sequence. P's own
        // entry comes from a block that is not a writer, but P is still live
        // out of that block.
        if (writers.count(from))
          return true;
        addLiveIn(from);
      }
      continue;
    }
    if (llvh::isa<TerminatorInst>(U) && writers.count(U->getParent()))
      return true;
    addLiveIn(U->getParent());
  }

  while (!worklist.empty()) {
    BasicBlock *BB = worklist.pop_back_val();
    for (BasicBlock *pred : predecessors(BB))
      addLiveIn(pred);
  }

  for (BasicBlock *writer : writers) {
    for (BasicBlock *succ : successors(writer)) {
      if (succ != parent && liveIn.count(succ))
        return true;
    }
  }
  return false;
}

void lowerPhisToMovs(Function *F, llvh::ArrayRef<BasicBlock *> order) {
  llvh::SmallVector<PhiInst *, 8> PHIs;
  IRBuilder builder(F);

  // Collect all PHIs.
  for (auto &BB : order) {
    for (auto &Inst : *BB) {
      if (auto *P = llvh::dyn_cast<PhiInst>(&Inst)) {
        PHIs.push_back(P);
      }
    }
  }

  // The MOV sequence at the end of the block writes the values that need to go
  // into the PHI node registers in the jump-destination basic blocks. In the
  // case of cycles we may need to read a value from a current PHI node and also
  // prepare the value of the same PHI node for the next iteration. To make sure
  // that we read an up-to-date value we copy the value using a MOV before we
  // emit the MOV sequence and replace all external uses.
  for (PhiInst *P : PHIs) {
    if (!phiNeedsCopy(P))
      continue;

    // The MOV sequence may clobber the PHI. Insert a copy.
    builder.setInsertionPoint(P->getParent()->getTerminator());
    auto *mov = builder.createMovInst(P);

    Value::UseListTy users = P->getUsers();
    // Update all external users:
    for (auto *U : users) {
      // Local uses of the PHI are allowed.
      if (!llvh::isa<PhiInst>(U) && !llvh::isa<TerminatorInst>(U) &&
          U->getParent() == P->getParent())
        continue;

      U->replaceFirstOperandWith(P, mov);
    }
  }

  /// A list of registers that were copied to prevent clobbering. Maps the
  /// original PHI node to the copied value.
  llvh::DenseMap<Value *, MovInst *> copied;

  // Lower all PHI nodes into a sequence of MOVs in the predecessor blocks.
  for (PhiInst *P : PHIs) {
    for (unsigned i = 0, e = P->getNumEntries(); i < e; ++i) {
      auto E = P->getEntry(i);
      auto *term = E.second->getTerminator();
      builder.setInsertionPoint(term);
      auto *mov = builder.createMovInst(E.first);
      P->updateEntry(i, mov, E.second);

      // If the terminator uses the value that we are inserting then we can fix
      // the lifetime by making it use the MOV. We can do this because we know
      // that terminators don't modify values in destination PHI nodes and this
      // allows us to merge the lifetime of the value and save a register.
      copied[E.first] = mov;
    }
  }

  // The terminator comes after the MOV sequence, so make sure it uses the
  // updated registers.
  for (auto &BB : order) {
    auto *term = BB->getTerminator();

    for (int i = 0, e = term->getNumOperands(); i < e; i++) {
      auto *op = term->getOperand(i);
      if (llvh::isa<Literal>(op))
        continue;
      auto it = copied.find(op);
      if (it != copied.end()) {
        if (it->second->getParent() == BB) {
          term->setOperand(it->second, i);
          it->second->moveBefore(term);
        }
      }
    }
  }
}

} // namespace hermes
