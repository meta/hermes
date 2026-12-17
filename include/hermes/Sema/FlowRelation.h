/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_SEMA_FLOWRELATION_H
#define HERMES_SEMA_FLOWRELATION_H

#include "hermes/Sema/FlowContext.h"

#include <cassert>
#include <cstdint>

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
  enum class ThisFlowDirection : uint8_t {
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
  enum class CheckedCastMode : uint8_t {
    /// The consumer can emit a checked cast: the outermost relation, and the
    /// relations below it through the union rules.
    Allowed,
    /// The consumer has nowhere to put a checked cast: a nested structural
    /// position, and the relations below it through the union rules.
    Forbidden,
  };

  /// One top-level flow query, decided on a work stack of its own (defined in
  /// FlowRelation.cpp).
  class Query;

  /// The context of the Flow types. Only its Array<T> helpers and its `void`
  /// type are read.
  FlowContext &flowContext_;
  /// The number of relations whose rule has run on a query's work stack, in
  /// every query of this relation (testPairWalks). Only the unit tests read
  /// it, but it is not conditional on UNIT_TEST: the tests link the library,
  /// so a conditional member would give FlowRelation a different layout in
  /// the library and in the tests.
  uint64_t pairWalks_ = 0;
  /// The number of pairs of exact objects that the pre-filter has checked,
  /// in every query of this relation (testPrefilterChecks); unconditional for
  /// the same reason as pairWalks_.
  uint64_t prefilterChecks_ = 0;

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
    return decideTopLevel(a, b, ThisFlowDirection::Default);
  }

  /// Different from regular function type flowing, because 'this' parameters
  /// must be handled specially in the method override scenario.
  /// In only this case, 'this' in \p a must be a subtype of \p b.
  /// In canAFlowIntoB, having a parameter in \p a that is a subtype of \p b
  /// would fail to typecheck.
  /// \return whether \p a can be a method override for \p b.
  bool canAOverrideB(BaseFunctionType *a, BaseFunctionType *b) {
    return decideTopLevel(a, b, ThisFlowDirection::MethodOverride).canFlow;
  }

  /// \return whether a caller may leave out the argument of \p p: it is
  /// optional, or `void` flows into its type.
  bool isParamOmittable(const TypedFunctionType::Param &p);

#ifdef UNIT_TEST
  /// \return the number of relations whose rule has run on a query's work
  /// stack so far, in every query of this relation. A relation that a fast
  /// path or a rule without nested relations decides is not counted.
  uint64_t testPairWalks() const {
    return pairWalks_;
  }
  /// \return the number of pairs of exact objects that the pre-filter has
  /// checked so far, at the top of a query and within one, in every query of
  /// this relation.
  uint64_t testPrefilterChecks() const {
    return prefilterChecks_;
  }
#endif

 private:
  /// \return whether \p a flows into \p b at the outermost relation, which
  ///   may use a checked cast, handling 'this' parameters by \p thisFlow:
  ///   on the spot if a fast path or a rule without nested relations decides
  ///   it, else in a Query.
  CanFlowResult
  decideTopLevel(TypeInfo *a, TypeInfo *b, ThisFlowDirection thisFlow);
};

} // namespace flow
} // namespace hermes

#endif // HERMES_SEMA_FLOWRELATION_H
