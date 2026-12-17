/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_SEMA_FLOWRELATION_H
#define HERMES_SEMA_FLOWRELATION_H

#include "hermes/Sema/FlowContext.h"

#include "llvh/ADT/SetVector.h"

#include <cassert>
#include <utility>

namespace hermes {
namespace flow {

/// Flow's assignability relation: whether a value of one Flow type can flow
/// into a location of another, and whether that needs a checked cast. It needs
/// only the FlowContext of the types, so it can be used without a FlowChecker.
class FlowRelation {
 public:
  /// Result indicating whether a type can flow into another type. If it can,
  /// additionally indicates whether a checked cast is needed.
  struct CanFlowResult {
    bool canFlow = false;
    /// When the type can flow, this field indicates whether a checked cast is
    /// needed.
    bool needCheckedCast = false;

    /// \return true if the type can flow without requiring a checked cast.
    bool canFlowWithoutCast() const {
      return canFlow && !needCheckedCast;
    }
  };

 private:
  /// How to handle 'this' parameters when checking if function types can flow.
  enum class ThisFlowDirection {
    /// Supertype this parameters flow into subtype this parameters.
    Default,
    /// Subtype this parameters flow into supertype this parameters.
    MethodOverride,
  };

  /// Whether the caller can use a result that requires a checked cast. A cast
  /// can only be emitted at the outermost relation; nested structural
  /// positions have nowhere to put one, so they forbid it.
  /// Only Forbidden relations participate in the cycle check, because the
  /// assumption made when a relation is revisited ("flows, without a cast")
  /// is only sound when the consumer rejects casts anyway.
  enum class CheckedCastMode { Allowed, Forbidden };

  /// State shared by all recursive checks in one flow query.
  class CanFlowState {
   public:
    /// Forbidden-mode (a, b) flow relations currently being evaluated.
    llvh::SmallSetVector<std::pair<TypeInfo *, TypeInfo *>, 4> active{};
  };

  /// The context of the Flow types. Only its Array<T> helpers and its `void`
  /// type are read.
  FlowContext &flowContext_;

 public:
  /// Relate the types of \p flowContext.
  explicit FlowRelation(FlowContext &flowContext) : flowContext_(flowContext) {}

  /// Return true if type \p a can "flow" into type \p b.
  /// TODO: generate message explaining why not.
  CanFlowResult canAFlowIntoB(Type *a, Type *b) {
    assert(a->info && b->info && "types haven't been populated yet");
    return canAFlowIntoB(a->info, b->info);
  }
  /// Return true if type \p a can "flow" into type \p b.
  CanFlowResult canAFlowIntoB(TypeInfo *a, TypeInfo *b) {
    CanFlowState state{};
    // The outermost relation may use a checked cast; nested positions
    // (below) may not.
    return canAFlowIntoB(
        a, b, state, ThisFlowDirection::Default, CheckedCastMode::Allowed);
  }

  /// Different from regular function type flowing, because 'this' parameters
  /// must be handled specially in the method override scenario.
  /// In only this case, 'this' in \p a must be a subtype of \p b.
  /// In canAFlowIntoB, having a parameter in \p a that is a subtype of \p b
  /// would fail to typecheck.
  /// \return whether \p a can be a method override for \p b.
  bool canAOverrideB(BaseFunctionType *a, BaseFunctionType *b) {
    CanFlowState state;
    // Call TypeInfo overload so the cycle check gets set up.
    return canAFlowIntoB(
               static_cast<TypeInfo *>(a),
               static_cast<TypeInfo *>(b),
               state,
               ThisFlowDirection::MethodOverride,
               CheckedCastMode::Allowed)
        .canFlow;
  }

  /// \return whether a caller may leave out the argument of \p p: it is
  /// optional, or `void` flows into its type.
  bool isParamOmittable(const TypedFunctionType::Param &p);

 private:
  /// Recursive helper used from nested structural positions, which cannot emit
  /// a checked cast.
  CanFlowResult canAFlowIntoB(Type *a, Type *b, CanFlowState &state) {
    assert(a->info && b->info && "types haven't been populated yet");
    return canAFlowIntoB(
        a->info,
        b->info,
        state,
        ThisFlowDirection::Default,
        CheckedCastMode::Forbidden);
  }
  /// The primary recursive entry point, which performs the cycle check and
  /// dispatches to the per-kind overloads below.
  /// \param state cycle detection state, shared by every recursive check
  ///   within a single top-level query.
  /// \param thisFlow how to handle 'this' parameters.
  /// \param castMode whether the caller is able to emit a checked cast. Only
  ///   the outermost relation can.
  CanFlowResult canAFlowIntoB(
      TypeInfo *a,
      TypeInfo *b,
      CanFlowState &state,
      ThisFlowDirection thisFlow = ThisFlowDirection::Default,
      CheckedCastMode castMode = CheckedCastMode::Forbidden);
  // The per-kind overloads do not perform their own cycle check; recursive
  // checks must go through the TypeInfo overload above.
  // All of them take CanFlowState for uniformity, even when a particular
  // overload does not need it.

  /// \return whether class \p a flows into class \p b: nominally, iff \p b
  ///   is \p a or on its superclass chain. Never needs a checked cast.
  CanFlowResult canAFlowIntoB(ClassType *a, ClassType *b, CanFlowState &state);
  /// \return whether tuple \p a flows into tuple \p b: the same length and
  ///   equal element types at each position (tuples are invariant). Never
  ///   needs a checked cast.
  CanFlowResult canAFlowIntoB(TupleType *a, TupleType *b, CanFlowState &state);
  /// \return whether object \p a flows into object \p b. Without indexers:
  ///   the same field names in the same order, each field of \p a matching
  ///   the field of \p b by its variance (equal types into an invariant
  ///   field, covariant into a read-only one, contravariant into a write-only
  ///   one; a read-only or write-only field of \p a only into the same
  ///   variance). Into an indexer: \p a's indexer, with an equal key type
  ///   and a value that matches by the field rule; else \p a's fields, each
  ///   matching the indexer's value by the field rule, into a read-only
  ///   string-keyed indexer, and an object with no fields into any indexer.
  ///   Never needs a checked cast.
  CanFlowResult
  canAFlowIntoB(ExactObjectType *a, ExactObjectType *b, CanFlowState &state);

  /// \return whether function \p a flows into function \p b: the same kind
  ///   and flags, compatible 'this', contravariant parameters, omittable
  ///   where \p b's callers may omit, a covariant return type; and whether
  ///   only with a checked cast, which a change in the number of parameters
  ///   needs.
  /// \param thisFlow how to handle 'this' parameter.
  CanFlowResult canAFlowIntoB(
      BaseFunctionType *a,
      BaseFunctionType *b,
      CanFlowState &state,
      ThisFlowDirection thisFlow);
};

} // namespace flow
} // namespace hermes

#endif // HERMES_SEMA_FLOWRELATION_H
