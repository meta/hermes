/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/RegAlloc.h"

#include "LivenessRegAllocIRPrinter.h"
#include "hermes/IR/CFG.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Support/PerfSection.h"
#include "hermes/Utils/Dumper.h"

#include "llvh/Support/Debug.h"
#include "llvh/Support/raw_ostream.h"

#include <algorithm>
#include <queue>

#define DEBUG_TYPE "regalloc"

using namespace hermes;

using llvh::dbgs;

llvh::raw_ostream &llvh::operator<<(raw_ostream &OS, const Register &reg) {
  if (!reg.isValid()) {
    OS << "Null";
  } else {
    switch (reg.getClass()) {
      case RegClass::NoOutput:
        OS << "empty";
        break;
      case RegClass::Number:
        OS << "n";
        break;
      case RegClass::NonPtr:
        OS << "np";
        break;
      case RegClass::Other:
        OS << "r";
        break;
      case RegClass::_last:
        hermes_fatal("Invalid register class");
    }
    OS << reg.getIndexInClass();
  }

  return OS;
}

llvh::raw_ostream &llvh::operator<<(raw_ostream &OS, const Segment &segment) {
  if (segment.empty()) {
    OS << "[empty]";
    return OS;
  }

  OS << "[" << segment.start_ << "..." << segment.end_ << ") ";
  return OS;
}

bool Interval::intersects(const Interval &other) const {
  llvh::SmallVector<Segment, 8> a(segments_.begin(), segments_.end());
  llvh::SmallVector<Segment, 8> b(
      other.segments_.begin(), other.segments_.end());
  auto byStart = [](Segment x, Segment y) { return x.start_ < y.start_; };
  std::sort(a.begin(), a.end(), byStart);
  std::sort(b.begin(), b.end(), byStart);
  // Two segments that do not intersect are ordered: one ends no later than
  // the other starts. The earlier one cannot intersect any later segment of
  // the other list either, since those start no earlier.
  for (size_t i = 0, j = 0; i < a.size() && j < b.size();) {
    if (a[i].intersects(b[j]))
      return true;
    if (a[i].end_ <= b[j].start_)
      ++i;
    else
      ++j;
  }
  return false;
}

llvh::raw_ostream &llvh::operator<<(raw_ostream &OS, const Interval &interval) {
  Interval t = interval.compress();
  for (auto &s : t.segments_) {
    OS << s;
  }
  return OS;
}

/// \return the register class of the instruction \p I.
RegClass RegisterAllocator::getRegClass(Instruction *inst) {
  if (!inst->hasOutput())
    return RegClass::NoOutput;
  // Treat all registers when there's a try as a pointer.
  // We need the JIT to store them in the stack frame so that stores persist
  // after longjmp back to handle exceptions, and the setjmp will be at the
  // start of the function.
  if (hasTry_)
    return RegClass::Other;
  Type t = inst->getType();
  if (t.isNumberType())
    return RegClass::Number;
  if (inst->getModule()->getTypeContext().isNonPtr(t))
    return RegClass::NonPtr;
  return RegClass::Other;
}

bool RegisterFile::isUsed(Register r) {
  return !registers(r.getClass()).test(r.getIndexInClass());
}

bool RegisterFile::isFree(Register r) {
  return !isUsed(r);
}

void RegisterFile::killRegister(Register reg) {
  LLVM_DEBUG(dbgs() << "-- Releasing the register " << reg << "\n");

  assert(isUsed(reg) && "Killing an unused register!");
  registers(reg.getClass()).set(reg.getIndexInClass());
  assert(isFree(reg) && "Error freeing register!");
}

void RegisterFile::convertTypeSpecificRegsToOther() {
  size_t toAdd = 0;
  static_assert((int)RegClass::NoOutput == 0, "NoOutput must be 0");
  static_assert(
      (int)RegClass::Other == (int)RegClass::_last - 1,
      "Other must be the last class");
  for (size_t i = 1; i < (size_t)RegClass::Other; ++i) {
    // All non-Other registers are type-specific.
    toAdd += registers_[i].count();
    registers_[i].clear();
  }
  size_t newSize = toAdd + registers(RegClass::Other).size();
  // None of the new registers are free, they're all pulled from the other
  // classes, but it doesn't really matter because this function is only called
  // after RegAlloc is done.
  registers(RegClass::Other).resize(newSize, false);
}

void RegisterFile::verify() {}

void RegisterFile::dump() {
  llvh::outs() << "\n";
  for (size_t c = 0; c < (size_t)RegClass::_last; ++c) {
    for (size_t i = 0, e = registers((RegClass)c).size(); i < e; ++i) {
      llvh::outs() << (int)!registers((RegClass)c).test(i);
    }
  }
  llvh::outs() << "\n";
}

Register RegisterFile::allocateRegister(RegClass regClass) {
  // We first check for the 'all' case because we usually have a small number of
  // active bits (<64), so this operation is actually faster than the linear
  // scan.
  if (registers(regClass).none()) {
    // If all bits are set, create a new register and return it.
    unsigned numRegs = registers(regClass).size();
    registers(regClass).resize(numRegs + 1, false);
    Register R = Register(regClass, numRegs);
    assert(isUsed(R) && "Error allocating a new register.");
    LLVM_DEBUG(dbgs() << "-- Creating the new register " << R << "\n");
    return R;
  }

  // Search for a free register to use.
  int i = registers(regClass).find_first();
  assert(i >= 0 && "Unexpected failure to allocate a register");
  Register R(regClass, (RegIndex)i);
  LLVM_DEBUG(dbgs() << "-- Assigning the free register " << R << "\n");
  assert(isFree(R) && "Error finding a free register");
  registers(regClass).reset(i);
  return R;
}

Register RegisterFile::tailAllocateConsecutive(RegClass regClass, unsigned n) {
  assert(n > 0 && "Can't request zero registers");

  int lastUsed = registers(regClass).size() - 1;
  while (lastUsed >= 0) {
    if (!registers(regClass).test(lastUsed))
      break;

    lastUsed--;
  }

  int firstClear = lastUsed + 1;

  LLVM_DEBUG(
      dbgs() << "-- Found the last set bit at offset " << lastUsed << "\n");
  registers(regClass).resize(
      std::max(registers(regClass).size(), firstClear + n), true);
  registers(regClass).reset(firstClear, firstClear + n);

  LLVM_DEBUG(
      dbgs() << "-- Allocated tail consecutive registers of length " << n
             << ", starting at " << Register(regClass, firstClear) << "\n");
  return Register(regClass, firstClear);
}

RegisterAllocator::RegisterAllocator(Function *func) : F(func) {
  for (auto &BB : *F) {
    if (llvh::isa<TryStartInst>(BB.getTerminator())) {
      hasTry_ = true;
      break;
    }
  }
}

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

void RegisterAllocator::lowerPhis(ArrayRef<BasicBlock *> order) {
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
  DenseMap<Value *, MovInst *> copied;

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

void RegisterAllocator::calculateLocalLiveness(
    BlockLifetimeInfo &livenessInfo,
    BasicBlock *BB) {
  // For each instruction in the block:
  for (auto &it : *BB) {
    Instruction *I = &it;

    unsigned idx = getInstructionNumber(I);
    livenessInfo.kill_.set(idx);

    // PHI nodes require special handling because they are flow sensitive. Mask
    // out flow that does not go in the direction of the phi edge.
    if (auto *P = llvh::dyn_cast<PhiInst>(I)) {
      llvh::SmallVector<unsigned, 4> incomingValueNum;

      // Collect all incoming value numbers.
      for (int i = 0, e = P->getNumEntries(); i < e; i++) {
        auto E = P->getEntry(i);
        // Skip unreachable predecessors.
        if (!blockLiveness_.count(E.second))
          continue;
        if (auto *II = llvh::dyn_cast<Instruction>(E.first)) {
          incomingValueNum.push_back(getInstructionNumber(II));
        }
      }

      // Block the incoming values from flowing into the predecessors.
      for (int i = 0, e = P->getNumEntries(); i < e; i++) {
        auto E = P->getEntry(i);
        // Skip unreachable predecessors.
        if (!blockLiveness_.count(E.second))
          continue;
        for (auto num : incomingValueNum) {
          blockLiveness_[E.second].maskIn_.set(num);
        }
      }

      // Allow the flow of incoming values in specific directions:
      for (int i = 0, e = P->getNumEntries(); i < e; i++) {
        auto E = P->getEntry(i);
        // Skip unreachable predecessors.
        if (!blockLiveness_.count(E.second))
          continue;
        if (auto *II = llvh::dyn_cast<Instruction>(E.first)) {
          unsigned idxII = getInstructionNumber(II);
          blockLiveness_[E.second].maskIn_.reset(idxII);
        }
      }
    }

    // For each one of the operands that are also instructions:
    for (unsigned opIdx = 0, e = I->getNumOperands(); opIdx != e; ++opIdx) {
      auto *opInst = llvh::dyn_cast<Instruction>(I->getOperand(opIdx));
      if (!opInst)
        continue;
      // Skip instructions from unreachable blocks.
      if (!blockLiveness_.count(opInst->getParent()))
        continue;

      // Get the index of the operand.
      auto opInstIdx = getInstructionNumber(opInst);
      livenessInfo.gen_.set(opInstIdx);
    }
  }
}

#ifndef NDEBUG
static void dumpVector(
    const BitVector &bv,
    llvh::StringRef text,
    llvh::raw_ostream &ost = llvh::errs()) {
  ost << text;
  for (unsigned i = 0; i < bv.size(); i++) {
    ost << bv.test(i);
  }
  ost << "\n";
}
#endif

void RegisterAllocator::calculateGlobalLiveness(ArrayRef<BasicBlock *> order) {
  unsigned iterations = 0;
  bool changed = false;

  // Init the live-in vector to be GEN-KILL.
  for (auto &it : blockLiveness_) {
    BlockLifetimeInfo &livenessInfo = it.second;
    livenessInfo.liveIn_ |= livenessInfo.gen_;
    livenessInfo.liveIn_.reset(livenessInfo.kill_);
    livenessInfo.liveIn_.reset(livenessInfo.maskIn_);
  }

  do {
    iterations++;
    changed = false;

    for (auto it = order.rbegin(), e = order.rend(); it != e; it++) {
      BasicBlock *BB = *it;
      BlockLifetimeInfo &livenessInfo = blockLiveness_[BB];

      // Rule:  OUT = SUCC0_in  + SUCC1_in ...
      for (auto *succ : successors(BB)) {
        BlockLifetimeInfo &succInfo = blockLiveness_[succ];
        // Check if we are about to change bits in the live-out vector.
        if (succInfo.liveIn_.test(livenessInfo.liveOut_)) {
          changed = true;
        }

        livenessInfo.liveOut_ |= succInfo.liveIn_;
      }

      // Rule: In = gen + (OUT - KILL)
      // After initializing 'in' to 'gen' - 'kill', the only way for the result
      // to change is for 'out' to change, and we check if 'out' changes above.
      livenessInfo.liveIn_ = livenessInfo.liveOut_;
      livenessInfo.liveIn_ |= livenessInfo.gen_;
      livenessInfo.liveIn_.reset(livenessInfo.kill_);
      livenessInfo.liveIn_.reset(livenessInfo.maskIn_);
    }
  } while (changed);

#ifndef NDEBUG
  for (auto &it : blockLiveness_) {
    BasicBlock *BB = it.first;
    BlockLifetimeInfo &livenessInfo = it.second;
    LLVM_DEBUG(llvh::dbgs() << "Block " << BB << "\n");
    LLVM_DEBUG(dumpVector(livenessInfo.gen_, "gen     ", llvh::dbgs()));
    LLVM_DEBUG(dumpVector(livenessInfo.kill_, "kill    ", llvh::dbgs()));
    LLVM_DEBUG(dumpVector(livenessInfo.liveIn_, "liveIn  ", llvh::dbgs()));
    LLVM_DEBUG(dumpVector(livenessInfo.liveOut_, "liveOut ", llvh::dbgs()));
    LLVM_DEBUG(dumpVector(livenessInfo.maskIn_, "maskIn  ", llvh::dbgs()));
    LLVM_DEBUG(llvh::dbgs() << "------\n");
  }
#endif

  LLVM_DEBUG(
      dbgs() << "Completed liveness in " << iterations << " iterations\n");
  // Suppress -Wunused-but-set-variable warning with new compilers.
  (void)iterations;
}

Interval &RegisterAllocator::getInstructionInterval(Instruction *I) {
  auto idx = getInstructionNumber(I);
  return instructionInterval_[idx];
}

bool RegisterAllocator::isManuallyAllocatedInterval(Instruction *I) {
  if (hasTargetSpecificLowering(I))
    return true;

  for (auto *U : I->getUsers()) {
    if (hasTargetSpecificLowering(U))
      return true;
  }

  return false;
}

/// \returns the root of the coalesced interval that \p I belongs to.
static Instruction *findCoalescedRoot(
    const DenseMap<Instruction *, Instruction *> &map,
    Instruction *I) {
  for (auto it = map.find(I); it != map.end(); it = map.find(I))
    I = it->second;
  return I;
}

/// \returns true if a register of class \p outer can hold every value that a
/// register of class \p inner can.
static bool regClassContains(RegClass outer, RegClass inner) {
  return outer == inner || outer == RegClass::Other ||
      (outer == RegClass::NonPtr && inner == RegClass::Number);
}

/// \returns the value that \p V copies through a chain of MOVs. A MOV of
/// stack storage, which is written in place, is its own source.
static Value *copySource(Value *V) {
  while (auto *mov = llvh::dyn_cast<MovInst>(V)) {
    Value *src = mov->getSingleOperand();
    if (llvh::isa<AllocStackInst>(src))
      return mov;
    V = src;
  }
  return V;
}

bool RegisterAllocator::coalescedIntervalsInterfere(
    Instruction *a,
    Instruction *b,
    const DenseMap<Instruction *, llvh::SmallVector<Instruction *, 4>> &members,
    llvh::ArrayRef<Interval> ownInterval) {
  if (!instructionInterval_[getInstructionNumber(a)].intersects(
          instructionInterval_[getInstructionNumber(b)]))
    return false;

  // The merged intervals overlap. They can still share a register if every
  // two members whose own intervals overlap copy the same value: a copy is
  // never live across a redefinition of its source, so at any point where
  // both are live they hold the same value.
  auto countMembers = [&members](Instruction *root) -> size_t {
    auto it = members.find(root);
    return 1 + (it != members.end() ? it->second.size() : 0);
  };
  // Bound the cost of the pairwise check.
  static constexpr size_t kMaxPairs = 256;
  if (countMembers(a) > kMaxPairs / countMembers(b))
    return true;

  auto collect = [&members](Instruction *root) {
    llvh::SmallVector<Instruction *, 8> all{root};
    auto it = members.find(root);
    if (it != members.end())
      all.append(it->second.begin(), it->second.end());
    return all;
  };
  auto as = collect(a);
  auto bs = collect(b);

  for (Instruction *x : as) {
    const Interval &xIvl = ownInterval[getInstructionNumber(x)];
    Value *xSrc = copySource(x);
    for (Instruction *y : bs) {
      if (copySource(y) != xSrc &&
          xIvl.intersects(ownInterval[getInstructionNumber(y)]))
        return true;
    }
  }
  return false;
}

void RegisterAllocator::coalesce(
    DenseMap<Instruction *, Instruction *> &map,
    ArrayRef<BasicBlock *> order) {
  // The interval of each instruction before any merging, and the members
  // merged into each root of `map` (the root itself is not included).
  const llvh::SmallVector<Interval, 32> ownInterval(instructionInterval_);
  DenseMap<Instruction *, llvh::SmallVector<Instruction *, 4>> members;

  // Merge all PHI nodes into a single interval. This part is required for
  // correctness because it bounds the MOV and the PHIs into a single interval.
  for (BasicBlock *BB : order) {
    for (Instruction &I : *BB) {
      auto *P = llvh::dyn_cast<PhiInst>(&I);
      if (!P)
        continue;

      unsigned phiNum = getInstructionNumber(P);
      for (unsigned i = 0, e = P->getNumEntries(); i < e; ++i) {
        auto *mov = cast<MovInst>(P->getEntry(i).first);

        // Bail out if the interval is already mapped, like in the case of self
        // edges.
        if (map.count(mov))
          continue;

        if (!hasInstructionNumber(mov))
          continue;

        unsigned idx = getInstructionNumber(mov);
        instructionInterval_[phiNum].add(instructionInterval_[idx]);

        // Record the fact that the mov should use the same register as the phi.
        map[mov] = P;
        members[P].push_back(mov);
      }
    }
  }

  // Given a sequence of MOVs that was generated by the PHI lowering, try to
  // shorten the lifetime of intervals by reusing copies. For example, we
  // shorten the lifetime of %0 by making %2 use %1.
  // %1 = MovInst %0
  // %2 = MovInst %0
  for (BasicBlock *BB : order) {
    DenseMap<Value *, MovInst *> lastCopy;

    for (Instruction &I : *BB) {
      auto *mov = llvh::dyn_cast<MovInst>(&I);
      if (!mov)
        continue;

      Value *op = mov->getSingleOperand();
      if (llvh::isa<Literal>(op))
        continue;

      // If we've made a copy inside this basic block then use the copy.
      auto it = lastCopy.find(op);
      if (it != lastCopy.end()) {
        mov->setOperand(it->second, 0);
      }

      lastCopy[op] = mov;
    }
  }

  // Optimize the program by coalescing multiple live intervals into a single
  // long interval. This phase is optional.
  for (BasicBlock *BB : order) {
    for (Instruction &I : *BB) {
      auto *mov = llvh::dyn_cast<MovInst>(&I);
      if (!mov)
        continue;

      auto *op = llvh::dyn_cast<Instruction>(mov->getSingleOperand());
      if (!op)
        continue;

      // Don't coalesce pre-allocated intervals.
      if (isAllocated(op) || isAllocated(mov))
        continue;

      // Don't handle instructions with target specific lowering because this
      // means that we won't release them (and call the target specific hook)
      // until the whole register is freed.
      if (isManuallyAllocatedInterval(op))
        continue;

      // Merge the interval that the operand belongs to into the interval that
      // the MOV belongs to.
      Instruction *dest = findCoalescedRoot(map, mov);
      Instruction *src = findCoalescedRoot(map, op);
      if (src == dest || isAllocated(src) || isAllocated(dest) ||
          isManuallyAllocatedInterval(src))
        continue;

      // The merged interval gets the register class of `dest`, which must be
      // able to hold every value of `src`.
      if (!regClassContains(getRegClass(dest), getRegClass(src)))
        continue;

      if (coalescedIntervalsInterfere(dest, src, members, ownInterval))
        continue;

      unsigned destIdx = getInstructionNumber(dest);
      unsigned srcIdx = getInstructionNumber(src);
      LLVM_DEBUG(
          dbgs() << "Coalescing instruction @" << srcIdx << "  "
                 << instructionInterval_[srcIdx] << " -> @" << destIdx << "  "
                 << instructionInterval_[destIdx] << "\n");

      for (auto &it : map) {
        if (it.second == src) {
          LLVM_DEBUG(
              dbgs() << "Remapping @" << getInstructionNumber(it.first)
                     << " from @" << srcIdx << " to @" << destIdx << "\n");
          it.second = dest;
        }
      }
      instructionInterval_[destIdx].add(instructionInterval_[srcIdx]);
      map[src] = dest;

      llvh::SmallVector<Instruction *, 4> moved{src};
      auto srcMembers = members.find(src);
      if (srcMembers != members.end()) {
        moved.append(srcMembers->second.begin(), srcMembers->second.end());
        members.erase(srcMembers);
      }
      auto &destMembers = members[dest];
      destMembers.append(moved.begin(), moved.end());
    }
  }
}

void RegisterAllocator::allocateFastPass(ArrayRef<BasicBlock *> order) {
  // Only use RegClass::Other in this pass for now.
  // TODO: Extend this in the future to have multiple register classes,
  // which will require extra state in freeBlockLocals.

  // Make sure Phis and related Movs get the same register
  for (auto *bb : order) {
    for (auto &inst : *bb) {
      handleInstruction(&inst);
      if (auto *phi = llvh::dyn_cast<PhiInst>(&inst)) {
        auto reg = file.allocateRegister(RegClass::Other);
        updateRegister(phi, reg);
        for (int i = 0, e = phi->getNumEntries(); i < e; i++) {
          updateRegister(phi->getEntry(i).first, reg);
        }
      }
    }
  }

  // Bit vector indicating whether a register with a given index is being used
  // as a block local register.
  llvh::BitVector blockLocals;

  // List of free block local registers. We have to maintain this outside the
  // file because we cannot determine interference between local and global
  // registers. So we have to ensure that the local registers are only reused
  // for other block-local instructions.
  llvh::SmallVector<Register, 8> freeBlockLocals;

  // A dummy register used for all instructions that have no users.
  Register deadReg = file.allocateRegister(RegClass::Other);

  // Iterate in reverse, so we can cheaply determine whether an instruction
  // is local, and assign it a register accordingly.
  for (auto *bb : llvh::reverse(order)) {
    for (auto &inst : llvh::reverse(*bb)) {
      if (isAllocated(&inst)) {
        // If this is using a local register, we know the register is free after
        // we visit the definition.
        auto reg = getRegister(&inst);
        assert(reg.getClass() == RegClass::Other);
        auto idx = reg.getIndexInClass();
        if (idx < blockLocals.size() && blockLocals.test(idx))
          freeBlockLocals.push_back(reg);
      } else {
        // Unallocated instruction means the result is dead, because all users
        // are visited first. Allocate a temporary register.
        assert(!inst.hasUsers());
        updateRegister(&inst, deadReg);
      }

      /// Allocate a register for instruction \p op.
      auto allocReg =
          [this, &freeBlockLocals, &blockLocals, bb](Instruction *op) {
            // Skip if op is not an instruction or already has a register.
            if (!op || isAllocated(op))
              return;

            if (op->getParent() != bb) {
              // Live across blocks, allocate a global regigster.
              updateRegister(op, file.allocateRegister(RegClass::Other));
              return;
            }

            // We know this operand is local because:
            // 1. The operand is in the same block as this one.
            // 2. All blocks dominated by this block have been visited.
            // 3. All users must be dominated by their def, since Phis are
            //    allocated beforehand.
            if (!freeBlockLocals.empty()) {
              updateRegister(op, freeBlockLocals.pop_back_val());
              return;
            }

            // No free local register, allocate another one.
            Register reg = file.allocateRegister(RegClass::Other);
            assert(reg.getClass() == RegClass::Other);
            if (blockLocals.size() <= reg.getIndexInClass())
              blockLocals.resize(reg.getIndexInClass() + 1);
            blockLocals.set(reg.getIndexInClass());
            updateRegister(op, reg);
          };

      // Allocate a register to the operands of the current instruction, and for
      // its implicit environment operand.
      for (size_t i = 0, e = inst.getNumOperands(); i < e; ++i) {
        auto *op = llvh::dyn_cast<Instruction>(inst.getOperand(i));
        allocReg(op);
      }

      allocReg(
          llvh::dyn_cast_or_null<Instruction>(inst.getImplicitEnvOperand()));
    }
  }
}

void RegisterAllocator::allocate(ArrayRef<BasicBlock *> order) {
  PerfSection regAlloc("Register Allocation");

  // Lower PHI nodes into a sequence of MOVs.
  lowerPhis(order);

  {
    // We have two forms of register allocation: classic and fast pass.
    // Classic allocation calculates and merges liveness intervals, fast pass
    // just assigns sequentually. The fast pass can be enabled for small
    // functions where runtime memory savings will be small, and for large
    // functions where degenerate behavior can inflate compile time memory
    // usage.

    unsigned int instructionCount = 0;
    for (const auto &BB : order) {
      instructionCount += BB->getInstList().size();
    }
    // We allocate five bits per instruction per basicblock in our liveness
    // sets.
    uint64_t estimatedMemoryUsage =
        (uint64_t)order.size() * instructionCount * 5 / 8;
    if (instructionCount < fastPassThreshold ||
        estimatedMemoryUsage > memoryLimit) {
      allocateFastPass(order);
      return;
    }
  }

  // Number instructions:
  for (auto *BB : order) {
    for (auto &it : *BB) {
      Instruction *I = &it;
      auto idx = getInstructionNumber(I);
      (void)idx;
      assert(idx == getInstructionNumber(I) && "Invalid numbering");
    }
  }

  // Init the basic block liveness data structure and calculate the local
  // liveness for each basic block.
  unsigned maxIdx = getMaxInstrIndex();
  for (auto *BB : order) {
    blockLiveness_[BB].init(maxIdx);
  }
  for (auto *BB : order) {
    calculateLocalLiveness(blockLiveness_[BB], BB);
  }

  // Propagate the local liveness information across the whole function.
  calculateGlobalLiveness(order);

  // Calculate the live intervals for each instruction.
  calculateLiveIntervals(order);

  // Free the memory used for liveness.
  blockLiveness_.clear();

  // Maps coalesced instructions. First uses the register allocated for Second.
  DenseMap<Instruction *, Instruction *> coalesced;

  coalesce(coalesced, order);

  // Compare two intervals and return the one that starts first.
  auto startsFirst = [&](unsigned a, unsigned b) {
    Interval &IA = instructionInterval_[a];
    Interval &IB = instructionInterval_[b];
    return IA.start() < IB.start() || (IA.start() == IB.start() && a < b);
  };

  // Compare two intervals and return the one that starts first. If two
  // intervals end at the same place, schedule the instruction before the
  // operands.

  auto endsFirst = [&](unsigned a, unsigned b) {
    auto &aInterval = instructionInterval_[a];
    auto &bInterval = instructionInterval_[b];
    if (bInterval.end() == aInterval.end()) {
      return bInterval.start() > aInterval.start() ||
          (bInterval.start() == aInterval.start() && b > a);
    }
    return bInterval.end() > aInterval.end();
  };

  using InstList = llvh::SmallVector<unsigned, 32>;

  std::priority_queue<unsigned, InstList, decltype(endsFirst)> intervals(
      endsFirst);

  for (int i = 0, e = getMaxInstrIndex(); i < e; i++) {
    intervals.push(i);
  }

  std::priority_queue<unsigned, InstList, decltype(startsFirst)>
      liveIntervalsQueue(startsFirst);

  // Perform the register allocation:
  while (!intervals.empty()) {
    unsigned instIdx = intervals.top();
    intervals.pop();
    Instruction *inst = instructionsByNumbers_[instIdx];
    Interval &instInterval = instructionInterval_[instIdx];
    unsigned currentIndex = instInterval.end();

    LLVM_DEBUG(
        dbgs() << "Looking at index " << currentIndex << ": " << instInterval
               << " " << inst->getName() << "\n");

    // Free all of the intervals that start after the current index.
    while (!liveIntervalsQueue.empty()) {
      LLVM_DEBUG(
          dbgs() << "\t Cleaning up for index " << currentIndex << " PQ("
                 << liveIntervalsQueue.size() << ")\n");

      unsigned topIdx = liveIntervalsQueue.top();
      Interval &range = instructionInterval_[topIdx];
      LLVM_DEBUG(dbgs() << "\t Earliest interval: " << range << "\n");

      // Flush empty intervals and intervals that finished after our index.
      bool nonEmptyInterval = range.size();
      if (range.start() < currentIndex && nonEmptyInterval) {
        break;
      }

      liveIntervalsQueue.pop();

      Instruction *I = instructionsByNumbers_[topIdx];
      Register R = getRegister(I);
      LLVM_DEBUG(
          dbgs() << "\t Reached idx #" << currentIndex << " deleting inverval "
                 << range << " that's allocated to register " << R
                 << " used by instruction " << I->getName() << "\n");
      file.killRegister(R);

      handleInstruction(I);
    }

    // Don't try to allocate registers that were merged into other live
    // intervals.
    if (coalesced.count(inst)) {
      continue;
    }

    // Allocate a register for the live interval that we are currently handling.
    if (!isAllocated(inst)) {
      Register R = file.allocateRegister(getRegClass(inst));
      updateRegister(inst, R);
    }

    // Mark the current instruction as live and remember to perform target
    // specific calls when we are done with the bundle.
    liveIntervalsQueue.push(instIdx);
  } // For each instruction in the function.

  // Free the remaining intervals.
  while (!liveIntervalsQueue.empty()) {
    Instruction *I = instructionsByNumbers_[liveIntervalsQueue.top()];
    LLVM_DEBUG(
        dbgs() << "Free register used by instruction " << I->getName() << "\n");
    file.killRegister(getRegister(I));
    handleInstruction(I);
    liveIntervalsQueue.pop();
  }

  // Allocate registers for the coalesced registers.
  for (auto &RP : coalesced) {
    assert(!isAllocated(RP.first) && "Register should not be allocated");
    Instruction *dest = RP.second;
    updateRegister(RP.first, getRegister(dest));
  }
}

void RegisterAllocator::calculateLiveIntervals(ArrayRef<BasicBlock *> order) {
  /// Calculate the live intervals for each instruction. Start with a list of
  /// intervals that only contain the instruction itself.
  for (int i = 0, e = instructionsByNumbers_.size(); i < e; ++i) {
    // The instructions are ordered consecutively. The start offset of the
    // instruction is the index in the array plus one because the value starts
    // to live on the next instruction.
    instructionInterval_[i] = Interval(i + 1, i + 1);
  }

  // For each basic block in the liveness map:
  for (BasicBlock *BB : order) {
    BlockLifetimeInfo &liveness = blockLiveness_[BB];

    auto startOffset = getInstructionNumber(&*BB->begin());
    auto endOffset = getInstructionNumber(BB->getTerminator());

    // Register fly-through basic blocks (basic blocks where the value enters)
    // and leavs without doing anything to any of the operands.
    for (int i = 0, e = liveness.liveOut_.size(); i < e; i++) {
      bool leavs = liveness.liveOut_.test(i);
      bool enters = liveness.liveIn_.test(i);
      if (leavs && enters) {
        instructionInterval_[i].add(Segment(startOffset, endOffset + 1));
      }
    }

    // For each instruction in the block:
    for (auto &it : *BB) {
      auto instOffset = getInstructionNumber(&it);
      // The instruction is defined in this basic block. Check if it is leaving
      // the basic block extend the interval until the end of the block.
      if (liveness.liveOut_.test(instOffset)) {
        instructionInterval_[instOffset].add(
            Segment(instOffset + 1, endOffset + 1));
        assert(
            !liveness.liveIn_.test(instOffset) &&
            "Livein but also killed in this block?");
      }

      /// Extend the lifetime of \p I.
      auto extendLifetime = [this, &it, &instOffset](Instruction *I) {
        if (!I)
          return;

        if (!hasInstructionNumber(I)) {
          assert(
              llvh::isa<PhiInst>(&it) &&
              "Only PhiInst should reference values from dead code");
          (void)it;
          return;
        }

        auto operandIdx = getInstructionNumber(I);
        // Extend the lifetime of the interval to reach this instruction.
        // Include this instruction in the interval in order to make sure that
        // the register is not freed before the use.

        auto start = operandIdx + 1;
        auto end = instOffset + 1;
        if (start < end) {
          auto seg = Segment(operandIdx + 1, instOffset + 1);
          instructionInterval_[operandIdx].add(seg);
        }
      };

      // A PhiInst reads its operands at the end of the predecessors, which is
      // handled below.
      if (!llvh::isa<PhiInst>(&it)) {
        for (int i = 0, e = it.getNumOperands(); i < e; i++) {
          auto instOp = llvh::dyn_cast<Instruction>(it.getOperand(i));
          extendLifetime(instOp);
        }
      }

      extendLifetime(
          llvh::dyn_cast_or_null<Instruction>(it.getImplicitEnvOperand()));

      // Extend the lifetime of the PHI to include the source basic blocks.
      if (auto *P = llvh::dyn_cast<PhiInst>(&it)) {
        for (int i = 0, e = P->getNumEntries(); i < e; i++) {
          auto E = P->getEntry(i);
          // PhiInsts may reference instructions from dead code blocks
          // (which will be unnumbered and unallocated). Since the edge
          // is necessarily also dead, we can just skip it.
          if (!hasInstructionNumber(E.second->getTerminator()))
            continue;

          unsigned termIdx = getInstructionNumber(E.second->getTerminator());
          Segment S(termIdx, termIdx + 1);

          // Extend the lifetime of the incoming value through the terminator
          // of the predecessor, where it occupies the PHI's register. The
          // value is merged into the PHI's interval by coalesce(), but keeping
          // the terminator in its own interval records that the register holds
          // the incoming value there, not the PHI. lowerPhis() made every
          // incoming value a MOV.
          auto *mov = llvh::cast<MovInst>(E.first);
          auto predIdx = getInstructionNumber(mov);
          instructionInterval_[predIdx].add(Segment(predIdx + 1, termIdx));
          instructionInterval_[predIdx].add(S);
        } // each pred.
      }

    } // for each instruction in the block.
  } // for each block.
}

void RegisterAllocator::dump() {
  LivenessRegAllocIRPrinter<RegisterAllocator, RegClass> Printer(
      *this, llvh::outs());
  Printer.visitFunction(*F);
}

Register RegisterAllocator::getRegister(Value *I) {
  assert(isAllocated(I) && "Instruction is not allocated!");
  return allocated[I];
}

hermes::OptValue<Register> RegisterAllocator::getOptionalRegister(
    Value *I) const {
  if (auto it = allocated.find(I); it != allocated.end())
    return it->second;
  else
    return llvh::None;
}

void RegisterAllocator::updateRegister(Value *I, Register R) {
  allocated[I] = R;
}

bool RegisterAllocator::isAllocated(Value *I) {
  return allocated.count(I);
}

Register RegisterAllocator::reserve(RegClass regClass, unsigned count) {
  return file.tailAllocateConsecutive(regClass, count);
}

Register RegisterAllocator::reserve(
    RegClass regClass,
    ArrayRef<Value *> values) {
  assert(!values.empty() && "Can't reserve zero registers");
  Register first = file.tailAllocateConsecutive(regClass, values.size());

  Register T = first;
  for (auto *v : values) {
    if (v)
      allocated[v] = T;
    T = T.getConsecutive();
  }

  return first;
}

bool RegisterAllocator::hasInstructionNumber(Instruction *I) {
  return instructionNumbers_.count(I);
}

unsigned RegisterAllocator::getInstructionNumber(Instruction *I) {
  auto it = instructionNumbers_.find(I);
  if (it != instructionNumbers_.end()) {
    return it->second;
  }

  instructionsByNumbers_.push_back(I);
  instructionInterval_.push_back(Interval());

  unsigned newIdx = instructionsByNumbers_.size() - 1;
  instructionNumbers_[I] = newIdx;
  return newIdx;
}

void RegisterAllocator::convertTypeSpecificRegsToOther() {
  file.convertTypeSpecificRegsToOther();
}

unsigned llvh::DenseMapInfo<Register>::getHashValue(Register Val) {
  return Val.value_;
}

bool llvh::DenseMapInfo<Register>::isEqual(Register LHS, Register RHS) {
  return LHS == RHS;
}

#undef DEBUG_TYPE
