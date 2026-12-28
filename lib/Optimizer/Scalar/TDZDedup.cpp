/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define DEBUG_TYPE "tdzdedup"
#include "hermes/ADT/ScopedHashTable.h"
#include "hermes/IR/Analysis.h"
#include "hermes/IR/CFG.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/Pass.h"
#include "hermes/Optimizer/Scalar/Utils.h"
#include "hermes/Support/Statistic.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SetVector.h"

#include <variant>

STATISTIC(NumTDZDedup, "Number of TDZ instructions eliminated");

namespace hermes {

namespace {

class TDZDedupContext;

/// The key identifying a particular TDZ storage location.
/// For frame variables it is the pair (scope, variable): the same Variable
/// accessed through two different scope instances is a different storage
/// location and must not share TDZ state.
/// For stack locations and values with no scope, the first element is null.
using TDZKey = std::pair<Value *, Value *>;
using ScopedHTType = hermes::ScopedHashTable<TDZKey, bool>;
using ScopeType = hermes::ScopedHashTableScope<TDZKey, bool>;
using ResetsType = hermes::ScopedHashTable<Value *, unsigned>;
using ResetsScopeType = hermes::ScopedHashTableScope<Value *, unsigned>;

// StackNode - contains all the needed information to create a stack for doing
// a depth first traversal of the tree. This includes scopes for values and
// loads as well as the generation. There is a child iterator so that the
// children do not need to be store spearately.
class StackNode : public DomTreeDFS::StackNode {
 public:
  inline StackNode(TDZDedupContext *ctx, const DominanceInfoNode *n);

 private:
  /// RAII to create and pop a scope when the stack node is created and
  /// destroyed.
  ScopeType scope_;
  /// The same for the resets.
  ResetsScopeType resetsScope_;
};

/// TDZDedupContext - This pass does a simple depth-first walk of the dominator
/// tree, eliminating trivially redundant instructions.
class TDZDedupContext : public DomTreeDFS::Visitor<TDZDedupContext, StackNode> {
 public:
  TDZDedupContext(Function *F, DominanceInfo &DT)
      : DomTreeDFS::Visitor<TDZDedupContext, StackNode>(DT),
        F_(F),
        builder_(F) {}

  bool run();

  bool processNode(StackNode *SN);

 private:
  friend StackNode;

  /// \return true if a value of type \p type can be uninitialized, which is
  /// "empty" for a variable that obeys TDZ and "uninit" for a typed variable or
  /// field.
  bool canBeEmptyOrUninit(Type type) {
    TypeContext &tc = builder_.getTypeContext();
    return tc.canBeEmpty(type) || tc.canBeUninit(type);
  }

  /// A variable or stack location that is checked in F_.
  struct Location {
    /// The Variable or AllocStackInst.
    Value *storage = nullptr;
    /// The keys that the checks use for it.
    llvh::SmallSetVector<TDZKey, 1> keys{};
    /// The blocks of F_ that can make it uninitialized, without the entry
    /// block, which runs only once.
    llvh::SmallSetVector<BasicBlock *, 2> resetBlocks{};
    /// Whether a call in F_ can make it uninitialized. The function that does
    /// it must continue to run during the call, although it started before F_,
    /// so it is a generator that the call resumes.
    bool resetByCall = false;
  };

  /// Set the fields of \p location that say what can make it uninitialized.
  void findResets(Location &location);

  /// Assume that \p location is uninitialized from here on.
  void forget(const Location &location) {
    resets_.setInCurrentScope(location.storage, ++lastReset_);
    for (const TDZKey &key : location.keys)
      availableValues_.setInCurrentScope(key, false);
  }

  /// Note what the state of the location of \p key says about the value that
  /// \p load loads from it.
  void processLoad(Instruction *load, TDZKey key);

  /// Update the state of the location of \p key for a store of \p value.
  void processStore(TDZKey key, Value *value);

  /// The state at the start of the block of \p node comes from its immediate
  /// dominator. Forget the locations that can be reset on the way from there.
  void forgetAtMerge(const DominanceInfoNode *node);

  Function *const F_;
  IRBuilder builder_;

  /// All TDZ state variables are collected here.
  llvh::DenseMap<Value *, Location> tdzState_{};

  /// The locations in tdzState_ that can be reset by a block or by a call.
  llvh::SmallVector<const Location *, 4> resettable_{};

  /// A number for the last time that each location of tdzState_ was forgotten,
  /// or zero.
  ResetsType resets_{};

  /// The last number that was used in resets_.
  unsigned lastReset_ = 0;

  /// The number that resets_ had when each load from a location of tdzState_
  /// was executed.
  llvh::DenseMap<Value *, unsigned> resetsAtLoad_{};

  /// AvailableValues - This scoped hash table conceptually contains the
  /// TDZ-obeying values and whether they are known to be initialized. It maps
  /// from instances of Variable or AllocStackInst, and from the values that are
  /// checked, such as a load of one, to a boolean. True means the value is
  /// known to be initialized, false means it could be uninitialized. A location
  /// and a value that was loaded from it have separate entries, because the
  /// location can change after the load.
  ///
  /// Values can transition between these states as we walk the dominator tree.
  /// Due to the recursive nature of the dominator walk, we must be careful
  /// how we update them. If he value is in the current scope, we update its
  /// value in-place. Otherwise, we insert a new key/value in the current scope.
  ///
  /// We eliminate checks to values that are known to be initialized at the
  /// time.
  ScopedHTType availableValues_{};
};

inline StackNode::StackNode(TDZDedupContext *ctx, const DominanceInfoNode *n)
    : DomTreeDFS::StackNode(n),
      scope_{ctx->availableValues_},
      resetsScope_{ctx->resets_} {}

void TDZDedupContext::findResets(Location &location) {
  for (Instruction *user : location.storage->getUsers()) {
    Value *stored;
    if (auto *SF = llvh::dyn_cast<StoreFrameInst>(user))
      stored = SF->getValue();
    else if (auto *SS = llvh::dyn_cast<StoreStackInst>(user))
      stored = SS->getValue();
    else
      continue;
    if (!canBeEmptyOrUninit(stored->getType()))
      continue;
    if (user->getFunction() != F_)
      location.resetByCall |= user->getFunction()->isInnerGenerator();
    else if (user->getParent() != &F_->front())
      location.resetBlocks.insert(user->getParent());
  }
}

void TDZDedupContext::processLoad(Instruction *load, TDZKey key) {
  if (!tdzState_.count(key.second))
    return;
  if (availableValues_.lookup(key))
    availableValues_.setInCurrentScope({nullptr, load}, true);
  else if (lastReset_)
    resetsAtLoad_[load] = resets_.lookup(key.second);
}

void TDZDedupContext::processStore(TDZKey key, Value *value) {
  auto it = tdzState_.find(key.second);
  if (it == tdzState_.end())
    return;
  // If the value can be uninitialized, forget the state for all scope operands,
  // because two of them can refer to the same scope.
  if (canBeEmptyOrUninit(value->getType()))
    forget(it->second);
  else
    availableValues_.setInCurrentScope(key, true);
}

void TDZDedupContext::forgetAtMerge(const DominanceInfoNode *node) {
  const DominanceInfoNode *idom = node->getIDom();
  if (!idom)
    return;
  for (const Location *location : resettable_) {
    // Every way from the immediate dominator that does not go through it again
    // only has blocks that it dominates.
    if (location->resetByCall ||
        llvh::any_of(location->resetBlocks, [this, idom](BasicBlock *BB) {
          return DT_.properlyDominates(idom->getBlock(), BB);
        }))
      forget(*location);
  }
}

bool TDZDedupContext::run() {
  // First, collect all TDZ state variables.
  bool hasChecks = false;
  for (auto &BB : *F_) {
    for (auto &I : BB) {
      auto *TIU = llvh::dyn_cast<ThrowIfInst>(&I);
      if (!TIU)
        continue;
      hasChecks = true;

      Value *checkedValue = TIU->getCheckedValue();
      TDZKey key;

      if (auto *LFI = llvh::dyn_cast<LoadFrameInst>(checkedValue)) {
        key = {LFI->getScope(), LFI->getLoadVariable()};
      } else if (auto *LSI = llvh::dyn_cast<LoadStackInst>(checkedValue)) {
        key = {nullptr, LSI->getSingleOperand()};
      } else {
        continue;
      }

      auto [it, inserted] = tdzState_.try_emplace(key.second);
      if (inserted) {
        it->second.storage = key.second;
        findResets(it->second);
      }
      it->second.keys.insert(key);
    }
  }
  for (auto &[storage, location] : tdzState_) {
    if (location.resetByCall || !location.resetBlocks.empty())
      resettable_.push_back(&location);
  }

  return hasChecks && DFS();
}

bool TDZDedupContext::processNode(StackNode *SN) {
  BasicBlock *BB = SN->node()->getBlock();
  bool changed = false;

  // Keep a list of instructions that should be deleted when the basic block
  // is processed.
  IRBuilder::InstructionDestroyer destroyer;

  // If this block has only one predecessor, that is its immediate dominator.
  // But an exception can come to a catch block from anywhere in the try.
  if (pred_count(BB) > 1 || llvh::isa<CatchInst>(&BB->front()))
    forgetAtMerge(SN->node());

  // See if any instructions in the block can be eliminated.  If so, do it.  If
  // not, add them to AvailableValues.
  for (auto &inst : *BB) {
    auto *TIE = llvh::dyn_cast<ThrowIfInst>(&inst);
    if (!TIE) {
      if (auto *LFI = llvh::dyn_cast<LoadFrameInst>(&inst)) {
        processLoad(LFI, {LFI->getScope(), LFI->getLoadVariable()});
      } else if (auto *LSI = llvh::dyn_cast<LoadStackInst>(&inst)) {
        processLoad(LSI, {nullptr, LSI->getSingleOperand()});
      } else if (auto *SF = llvh::dyn_cast<StoreFrameInst>(&inst)) {
        processStore({SF->getScope(), SF->getVariable()}, SF->getValue());
      } else if (auto *SS = llvh::dyn_cast<StoreStackInst>(&inst)) {
        processStore({nullptr, SS->getPtr()}, SS->getValue());
      } else if (!resettable_.empty() && inst.getSideEffect().getExecuteJS()) {
        for (const Location *location : resettable_) {
          if (location->resetByCall)
            forget(*location);
        }
      }
      continue;
    }

    // A check for "empty" does not tell whether the value is "uninit".
    if (canBeEmptyOrUninit(TIE->getType()))
      continue;

    Value *checkedValue = TIE->getCheckedValue();
    TDZKey valueKey{nullptr, checkedValue};

    // If the value is not already known to be initialized, it is from here on.
    // So is the location that it comes from, if that was not reset since.
    if (!availableValues_.lookup(valueKey)) {
      availableValues_.setInCurrentScope(valueKey, true);
      TDZKey key{};
      if (auto *LFI = llvh::dyn_cast<LoadFrameInst>(checkedValue))
        key = {LFI->getScope(), LFI->getLoadVariable()};
      else if (auto *LSI = llvh::dyn_cast<LoadStackInst>(checkedValue))
        key = {nullptr, LSI->getSingleOperand()};
      if (key.second &&
          resets_.lookup(key.second) == resetsAtLoad_.lookup(checkedValue))
        availableValues_.setInCurrentScope(key, true);
      continue;
    }

    // The TDZ state is known to be true, so we can eliminate the check
    // instruction.
    destroyer.add(TIE);
    changed = true;
    ++NumTDZDedup;

    // If ThrowIf has no users, we will attempt to destroy the load too, to
    // save work in other passes.
    if (!TIE->hasUsers()) {
      if ((llvh::isa<LoadFrameInst>(TIE->getCheckedValue()) ||
           llvh::isa<LoadStackInst>(TIE->getCheckedValue())) &&
          TIE->getCheckedValue()->hasOneUser()) {
        destroyer.add(llvh::cast<Instruction>(TIE->getCheckedValue()));
      }
    } else {
      builder_.setInsertionPoint(TIE);
      builder_.setLocation(TIE->getLocation());
      auto *cast = builder_.createUnionNarrowTrustedInst(
          TIE->getCheckedValue(), TIE->getType());
      TIE->replaceAllUsesWith(cast);
    }
  }

  return changed;
}

} // end anonymous namespace

Pass *createTDZDedup() {
  class TDZDedup : public FunctionPass {
   public:
    explicit TDZDedup() : FunctionPass("TDZDedup") {}
    ~TDZDedup() override = default;

    bool runOnFunction(Function *F) override {
      DominanceInfo DT{F};
      TDZDedupContext CCtx{F, DT};
      return CCtx.run();
    }
  };
  return new TDZDedup();
}

} // namespace hermes

#undef DEBUG_TYPE
