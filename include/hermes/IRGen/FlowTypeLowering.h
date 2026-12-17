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

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/Optional.h"

namespace hermes {
namespace irgen {

/// DenseMap traits that identify Flow types by Flow's structural equality
/// (TypeInfo::equals, which is co-inductive and so terminates on recursive
/// types) instead of by pointer. Flow accepts assignments between such types
/// without any conversion, so they must lower to one IR type.
struct FlowTypeStructuralInfo : llvh::DenseMapInfo<const flow::TypeInfo *> {
  /// \return a hash of \p t consistent with TypeInfo::equals. It reads only
  ///   \p t and its immediate children, so it terminates on recursive types.
  static unsigned getHashValue(const flow::TypeInfo *t);
  /// \return whether \p a and \p b are the same key: identical pointers, or
  ///   two real types that Flow considers equal.
  static bool isEqual(const flow::TypeInfo *a, const flow::TypeInfo *b);
};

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
  /// mutually-recursive classes resolve without infinite recursion.
  llvh::DenseMap<const flow::ClassType *, Type> loweredClassTypes_;

  /// Structural Flow types (Array<T> class specializations, typed function
  /// signatures, tuples and exact objects without an indexer) whose lowering
  /// to an IR type has started but not finished.
  /// The value is NoType until lowering reaches the same type again (or a
  /// type Flow considers equal to it), which means the type is recursive;
  /// then it is the IR entry reserved to break the cycle, which is filled
  /// when the outermost lowering finishes.
  llvh::DenseMap<const flow::TypeInfo *, Type, FlowTypeStructuralInfo>
      loweringInProgress_;

  /// Finished lowerings of structural Flow types (see loweringInProgress_).
  /// Keyed by Flow's structural equality, so that every Flow type equal to a
  /// lowered one yields the same IR Type. Recursive IR types are not interned
  /// by TypeContext, so without this, two Flow-equal recursive types (e.g. an
  /// alias `type F = (x: number) => F` and a function declared as
  /// `(x: number): F`) would get unrelated IR ids.
  llvh::DenseMap<const flow::TypeInfo *, Type, FlowTypeStructuralInfo>
      loweredStructuralTypes_;

  /// Finished lowerings of Flow union types, keyed by Flow's structural
  /// equality like loweredStructuralTypes_, so that a union is normalized
  /// once, not at every use. Holds only results that are final: a union
  /// whose normalization read the payload of an unfilled entry of a
  /// recursive type is not cached (see lowerUnionType).
  llvh::DenseMap<const flow::TypeInfo *, Type, FlowTypeStructuralInfo>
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

  /// Lower a Flow typed-function signature to an IR Function type: interned,
  /// unless the signature is recursive.
  Type lowerTypedFunction(flow::TypedFunctionType *ft);

  /// Lower the Array<T> class specialization \p arrayClass to an IR Array
  /// type: interned, unless the element type refers back to the array.
  /// \pre flowContext_.isArrayClassType(arrayClass).
  Type lowerArrayClassType(flow::ClassType *arrayClass);

  /// Lower the Flow tuple type \p tt to an IR Tuple type: interned, unless an
  /// element type refers back to the tuple.
  Type lowerTupleType(flow::TupleType *tt);

  /// Lower the Flow union type \p ut: lower all its arms, then build their
  /// union in one normalization (TypeContext::unionOf). The result is cached
  /// unless the normalization read the payload of an unfilled entry, which
  /// may make a later lowering give an equivalent Type with fewer arms.
  Type lowerUnionType(flow::UnionType *ut);

  /// Lower the Flow object type \p ot to an IR ExactObject type: interned,
  /// unless a field type refers back to the object. An object type with an
  /// indexer lowers to Object (D7), and each field keeps its variance (DS6).
  Type lowerExactObjectType(flow::ExactObjectType *ot);

  /// Start lowering the structural Flow type \p key (see loweringInProgress_).
  /// \return the IR Type to use for \p key if it is already known: the
  ///   finished lowering of a type equal to \p key, or, if a type equal to
  ///   \p key is being lowered (a cycle), the entry reserved for that type,
  ///   reserving one with \p reserve the first time.
  ///   Otherwise, mark \p key in progress and return llvh::None; the caller
  ///   must lower the children and call finishStructuralLowering.
  llvh::Optional<Type> beginStructuralLowering(
      const flow::TypeInfo *key,
      Type (TypeContext::*reserve)());

  /// End the lowering of \p key started by beginStructuralLowering.
  /// \return the entry reserved for \p key because lowering its children
  ///   reached it (or a type equal to it) again, or NoType if they did not. The
  ///   caller must fill the reserved entry, or create an interned one if
  ///   NoType, and record the result with recordStructuralLowering.
  Type finishStructuralLowering(const flow::TypeInfo *key);

  /// Record \p result as the finished lowering of \p key and return it.
  Type recordStructuralLowering(const flow::TypeInfo *key, Type result);
};

} // namespace irgen
} // namespace hermes

#endif // HERMES_IRGEN_FLOWTYPELOWERING_H
