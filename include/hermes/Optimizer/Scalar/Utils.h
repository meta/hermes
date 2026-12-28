/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_OPTIMIZER_SCALAR_UTILS_H
#define HERMES_OPTIMIZER_SCALAR_UTILS_H

#include "hermes/IR/CFG.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IRUtils.h"
#include "hermes/IR/Instrs.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/SmallVector.h"

namespace hermes {

/// If this is a variable that only has stores of a single value then
/// return the value that initializes the variable.
///
/// Notice that variables are explicitly initialized by stores and the
/// initialization dominates any other uses, except where IRGen omits it because
/// it relies on an earlier check to fail, see getValueWithoutStore(). So if we
/// find a single value stored, that means that the optimizer was able to figure
/// out that the whole lifetime of the variable is constant.
Value *isStoreOnceVariable(Variable *V);

/// If this is a stack location that only has stores of a single value then
/// return the value that initializes the variable.
///
/// Notice that stack locations are explicitly initialized by stores and the
/// initialization dominates any other uses, with the same exception as for
/// variables. So if we find a single value stored, that means that the
/// optimizer was able to figure out that the whole lifetime of the variable is
/// constant.
Value *isStoreOnceStackLocation(AllocStackInst *AS);

/// \return a list of known callsites of \p F based on its users.
/// It is possible that \p F has additional unknown callsites, call
/// \c F->allCallsitesKnown() to check that.
llvh::SmallVector<BaseCallInst *, 2> getKnownCallsites(Function *F);

/// Delete all incoming arrows from \p incoming in PhiInsts in \p blockToModify.
bool deleteIncomingBlockFromPhis(
    BasicBlock *blockToModify,
    BasicBlock *incoming);

/// If all of the incoming values to the Phi that are not self-edges are the
/// same, return that value. Otherwise return nullptr.
Value *getSinglePhiValue(PhiInst *P);

/// \p value is about to replace \p old. Both are the same at run time, but the
/// type of \p value need not be within that of \p old: for example, a class
/// constructor knows that its new.target is an object, but its caller may not.
/// If a user of \p old relies on the type of \p old, narrow \p value to that
/// type, which claims no more than \p old did. Otherwise leave it alone,
/// because a narrow can cost a move.
/// \param builder used to insert the narrow.
/// \return the value to replace \p old with.
Value *narrowForUsers(IRBuilder &builder, Instruction *old, Value *value);

/// \return the value to use for a load from a stack location of type \p type
///   if no store comes before it. If the type has no value that means that,
///   IRGen only omits the first store because it relies on an earlier check to
///   fail until there is one, but the value still needs the right type.
/// \param builder used to insert an instruction if one is needed.
Value *getValueWithoutStore(IRBuilder &builder, Type type);

/// Replace all uses of \p inst with \p kept, an identical instruction
/// (Instruction::isIdenticalTo()) that is executed whenever \p inst is.
///
/// The types of the two can differ in the numbers they contain, and \p kept
/// gets the intersection, because users of \p inst can rely on its type. The
/// intersection is right even where \p inst is not executed: what a type says
/// about numbers follows from the operation and its operands, not from the
/// place of the instruction, and the two compute the same value from the same
/// operands.
void replaceWithIdentical(Instruction *inst, Instruction *kept);

/// Position a builder on the arrow between \p from and \p to.
/// This can be used to insert instructions to be run on the transition from one
/// block to another. After this call, the blocks may no longer be neighbors
/// due to an inserted block (and can therefore fail when called twice).
void splitCriticalEdge(IRBuilder *builder, BasicBlock *from, BasicBlock *to);

/// Split a basic block into two at the specified instruction.
/// The instructions before \p it are retained in \p BB, while those after and
/// including \p it are moved into a newly-created successor basic block. Phi
/// instructions in successors of \p BB will be updated to refer to the new
/// BasicBlock. Note that the caller must ensure that a terminator is inserted
/// to \p BB after the split.
/// \return the newly created basic block.
BasicBlock *splitBasicBlock(
    BasicBlock *BB,
    BasicBlock::InstListType::iterator it);

/// Delete all variables that have no remaining uses.
/// \return true if anything was deleted, false otherwise.
bool deleteUnusedVariables(Module *M);

/// Delete all unused functions, and then delete any variables that have no
/// remaining uses.
/// \return true if anything was deleted, false otherwise.
bool deleteUnusedFunctionsAndVariables(Module *M);

/// Returns whether \p F has a try/catch.
bool functionHasTryCatch(Function *F);

} // namespace hermes
#endif // HERMES_OPTIMIZER_SCALAR_UTILS_H
