/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_SH_LOWERINGPASSES_H
#define HERMES_BCGEN_SH_LOWERINGPASSES_H

#include "SHRegAlloc.h"
#include "hermes/Optimizer/PassManager/Pass.h"

namespace hermes::sh {

/// When operating on Nan-boxed values, UnionNarrowTrusted doesn't change the
/// data representation, in simply acts as an assertion of the input type.
/// This pass replaces UnionNarrowTrusted with a simple copy of the input and
/// narrows input's type to the result type.
Pass *createLowerNanBoxedUnionNarrowTrusted();

/// Lower literal values to the appropriate LoadConst instruction.
Pass *createLoadConstants();

/// Insert a LIRBitsToUnionInst for each raw integer that goes into a phi or a
/// stack location of a union type. A raw integer and a union are in registers
/// of different classes, and a move between the two would be removed. Must run
/// after LoadConstants, and before anything creates moves.
Pass *createLowerBitsToUnion();

/// Lower calls into a series of parameter moves followed by a call with
/// those moved values. Should only run once, right before MovElimination.
Pass *createLowerCalls(SHRegisterAllocator &RA);

/// This pass replaces Movs with LoadConstant when the constant is not a
/// pointer.
/// Must run after RA since that's when Movs are introduced.
Pass *createRecreateCheapValues(SHRegisterAllocator &RA);

/// Perform simple peephole lowering.
Pass *createPeepholeLowering(bool optimize);
} // namespace hermes::sh

#endif
