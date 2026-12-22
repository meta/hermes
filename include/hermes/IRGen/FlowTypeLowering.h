/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_IRGEN_FLOWTYPELOWERING_H
#define HERMES_IRGEN_FLOWTYPELOWERING_H

#include "hermes/IR/TypeContext.h"
#include "hermes/Sema/FlowContext.h"
#include "hermes/Sema/FlowTypeHash.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/Optional.h"

namespace hermes {
namespace irgen {

/// Lowers Flow types to IR types in a TypeContext. It needs neither a Module
/// nor an AST. Its caches persist for its lifetime, so every lowering of one
/// Flow class, or of Flow-equal structural types, yields the same IR Type.
class FlowTypeLowering {
  /// The context in which the IR types are created.
  TypeContext &tc_;

  /// The context of the Flow types. Only its Array<T> helpers are read.
  flow::FlowContext &flowContext_;

  /// Identity cache for lowering nominal Flow classes to IR ClassInstance
  /// types, keyed by Flow ClassType (nominal identity). Persists for the
  /// lifetime of this object, so references to the same class across
  /// functions share one ClassInstance Type. Populated with the reserved IR
  /// Type, which already carries its superclass, after the superclass is
  /// lowered and before the fields are lowered, so self- and
  /// mutually-recursive classes resolve instead of being lowered forever.
  llvh::DenseMap<const flow::ClassType *, Type> loweredClassTypes_;

  /// Hashes the keys of the structural caches below. Unequal types that reach
  /// no cycle hash apart, barring collisions of the hash; unequal types that
  /// reach one hash alike when they agree through a fixed number of levels
  /// of the nodes that reach a cycle (see flow::StructuralTypeHasher). The
  /// lowering runs on types that type checking has finished, which do not
  /// change while this object lives.
  flow::StructuralTypeHasher hasher_{};

  /// Structural Flow types (Array<T> class specializations, typed function
  /// signatures, tuples and exact objects without an indexer) whose lowering
  /// to an IR type has started but not finished. Like loweredStructuralTypes_
  /// and loweredUnionTypes_ below, it identifies Flow types by Flow's
  /// structural equality (TypeInfo::equals, which is co-inductive and so
  /// terminates on recursive types) instead of by pointer: Flow accepts
  /// assignments between such types without any conversion, so they must
  /// lower to one IR type.
  /// The value is NoType until lowering reaches the same type again (or a
  /// type Flow considers equal to it), which means the type is recursive;
  /// then it is the IR entry reserved to break the cycle, which is filled
  /// when the outermost lowering finishes.
  llvh::DenseMap<flow::StructuralTypeKey, Type, flow::StructuralTypeKeyInfo>
      loweringInProgress_;

  /// Finished lowerings of structural Flow types (see loweringInProgress_).
  /// Keyed by Flow's structural equality, so that every Flow type equal to a
  /// lowered one yields the same IR Type. Recursive IR types are not interned
  /// by TypeContext, so without this, two Flow-equal recursive types (e.g. an
  /// alias `type F = (x: number) => F` and a function declared as
  /// `(x: number): F`) would get unrelated IR ids.
  llvh::DenseMap<flow::StructuralTypeKey, Type, flow::StructuralTypeKeyInfo>
      loweredStructuralTypes_;

  /// Finished lowerings of Flow union types, keyed by Flow's structural
  /// equality like loweredStructuralTypes_, so that a union is normalized
  /// once, not at every use. Holds only results that are final: a union
  /// whose normalization read the payload of an unfilled entry of a
  /// recursive type is not cached (see Walk::finishUnion).
  llvh::DenseMap<flow::StructuralTypeKey, Type, flow::StructuralTypeKeyInfo>
      loweredUnionTypes_;

  /// The entries of loweredUnionTypes_ found so far, by pointer: one Flow
  /// union type is lowered at each of its uses, and comparing it with Flow's
  /// structural equality costs more than lowering a small union again.
  llvh::DenseMap<const flow::TypeInfo *, Type> loweredUnionTypesByPointer_;

 public:
  /// Lower into \p tc the Flow types of \p flowContext.
  FlowTypeLowering(TypeContext &tc, flow::FlowContext &flowContext)
      : tc_(tc), flowContext_(flowContext) {}

  /// Convert a Flow type into an IR type.
  Type lower(flow::TypeInfo *flowType);
  /// Convert a Flow type into an IR type.
  Type lower(flow::Type *flowType);

 private:
  /// \return the context in which the IR types are created.
  TypeContext &getTypeContext() {
    return tc_;
  }

  /// Lowers one Flow type, and the types it is built from, on an explicit
  /// work stack instead of the C++ stack. Defined in FlowTypeLowering.cpp.
  class Walk;

  /// \return the key of \p t in the structural caches.
  flow::StructuralTypeKey keyOf(const flow::TypeInfo *t) {
    return {t, hasher_.hash(t)};
  }

  /// Start lowering the structural Flow type \p t (see loweringInProgress_).
  /// \return the IR Type to use for \p t if it is already known: the
  ///   finished lowering of a type equal to \p t, or, if a type equal to
  ///   \p t is being lowered (a cycle), the entry reserved for that type,
  ///   reserving one with \p reserve the first time.
  ///   Otherwise, mark \p t in progress and return llvh::None; the caller
  ///   must lower the children and call finishStructuralLowering.
  llvh::Optional<Type> beginStructuralLowering(
      const flow::TypeInfo *t,
      Type (TypeContext::*reserve)());

  /// End the lowering of \p t started by beginStructuralLowering.
  /// \return the entry reserved for \p t because lowering its children
  ///   reached it (or a type equal to it) again, or NoType if they did not. The
  ///   caller must fill the reserved entry, or create an interned one if
  ///   NoType, and record the result with recordStructuralLowering.
  Type finishStructuralLowering(const flow::TypeInfo *t);

  /// Record \p result as the finished lowering of \p t and return it.
  Type recordStructuralLowering(const flow::TypeInfo *t, Type result);
};

} // namespace irgen
} // namespace hermes

#endif // HERMES_IRGEN_FLOWTYPELOWERING_H
