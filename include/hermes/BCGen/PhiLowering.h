/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_PHILOWERING_H
#define HERMES_BCGEN_PHILOWERING_H

#include "llvh/ADT/ArrayRef.h"

namespace hermes {

class BasicBlock;
class Function;

/// Lower the PHI nodes of \p F into MOVs at the end of the predecessor blocks,
/// for register allocators that give each PHI and its incoming MOVs one
/// register. A PHI whose value those MOVs may clobber while it is still needed
/// is first copied before its block's terminator. \p order lists the blocks of
/// \p F in the order the allocator uses.
void lowerPhisToMovs(Function *F, llvh::ArrayRef<BasicBlock *> order);

} // namespace hermes

#endif // HERMES_BCGEN_PHILOWERING_H
