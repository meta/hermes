/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/FlowRelation.h"

#include "llvh/ADT/ScopeExit.h"
#include "llvh/Support/Casting.h"
#include "llvh/Support/ErrorHandling.h"

#include <algorithm>

namespace hermes {
namespace flow {

FlowRelation::CanFlowResult FlowRelation::canAFlowIntoB(
    TypeInfo *a,
    TypeInfo *b,
    CanFlowState &state,
    ThisFlowDirection thisFlow,
    CheckedCastMode castMode) {
  // Terminal fast paths answer without recursing, so check them before
  // paying for cycle bookkeeping.
  if (a == b)
    return {.canFlow = true};

  // _ -> any
  // _ -> mixed
  if (llvh::isa<AnyType>(b) || llvh::isa<MixedType>(b))
    return {.canFlow = true};
  // any -> _
  if (llvh::isa<AnyType>(a))
    return {.canFlow = true, .needCheckedCast = true};
  // empty -> _ (bottom type, flows into everything)
  if (llvh::isa<EmptyType>(a))
    return {.canFlow = true};

  // Only Forbidden relations can repeat: Allowed (and MethodOverride) exist
  // only at the outermost relation and propagate solely through the union
  // loops, which strictly shrink the pair because unions are flattened.
  //
  // Revisiting an active relation provides no new information, so assume it
  // flows without a cast and let the original check validate the rest of the
  // type structure. Every Forbidden consumer rejects a result that needs a
  // cast, so this is the usual coinductive hypothesis: if it's wrong, the
  // original check fails, and nothing derived under it is retained.
  auto &active = state.active;
  bool pushed = false;
  if (castMode == CheckedCastMode::Forbidden) {
    if (!active.insert({a, b}))
      return {.canFlow = true};
    pushed = true;
  }
  auto popOnExit = llvh::make_scope_exit([&active, pushed]() {
    if (pushed)
      active.pop_back();
  });

  // if `a` is union, all of its arms must be able to flow into `b`.
  if (UnionType *unionA = llvh::dyn_cast<UnionType>(a)) {
    bool needCheckedCast = false;
    for (auto *aType : unionA->getTypes()) {
      CanFlowResult tmp =
          canAFlowIntoB(aType->info, b, state, thisFlow, castMode);
      if (!tmp.canFlow)
        return tmp;
      needCheckedCast |= tmp.needCheckedCast;
    }
    return {.canFlow = true, .needCheckedCast = needCheckedCast};
  }

  // if `b` is union, `a` must be able to flow into at least one arm.
  if (UnionType *unionB = llvh::dyn_cast<UnionType>(b)) {
    // Shortcut the check if `b` has "all-accepting" arms.
    if (unionB->hasAny() || unionB->hasMixed())
      return {.canFlow = true};

    // Check if `a` can flow into at least one of b's arms.
    // If we find an arm that does not need a checked cast, we're done.
    bool foundWithCast = false;
    for (auto *bType : unionB->getTypes()) {
      CanFlowResult tmp =
          canAFlowIntoB(a, bType->info, state, thisFlow, castMode);
      if (tmp.canFlow) {
        if (!tmp.needCheckedCast)
          return {.canFlow = true};
        foundWithCast = true;
      }
    }
    return foundWithCast
        ? CanFlowResult{.canFlow = true, .needCheckedCast = true}
        : CanFlowResult{};
  }

  // Tuples are invariant, so if `a` is an tuple, `b` must be an tuple with the
  // same types.
  if (auto *tupleA = llvh::dyn_cast<TupleType>(a)) {
    auto *tupleB = llvh::dyn_cast<TupleType>(b);
    if (!tupleB)
      return {};
    return canAFlowIntoB(tupleA, tupleB, state);
  }

  // Objects are invariant, so if `a` is an object, `b` must be an object with
  // the same types.
  if (auto *objectA = llvh::dyn_cast<ExactObjectType>(a)) {
    auto *objectB = llvh::dyn_cast<ExactObjectType>(b);
    if (!objectB)
      return {};
    return canAFlowIntoB(objectA, objectB, state);
  }

  if (ClassType *classA = llvh::dyn_cast<ClassType>(a)) {
    ClassType *classB = llvh::dyn_cast<ClassType>(b);
    if (!classB)
      return {};
    return canAFlowIntoB(classA, classB, state);
  }

  if (auto *consA = llvh::dyn_cast<ClassConstructorType>(a)) {
    auto *consB = llvh::dyn_cast<ClassConstructorType>(b);
    if (!consB)
      return {};
    // Delegate to the underlying ClassType comparison.
    return canAFlowIntoB(
        llvh::cast<ClassType>(consA->getClassType()->info),
        llvh::cast<ClassType>(consB->getClassType()->info),
        state);
  }

  if (BaseFunctionType *funcA = llvh::dyn_cast<BaseFunctionType>(a)) {
    BaseFunctionType *funcB = llvh::dyn_cast<BaseFunctionType>(b);
    if (!funcB)
      return {};
    return canAFlowIntoB(funcA, funcB, state, thisFlow);
  }

  // A literal flows into its base type, and into another literal of the same
  // kind when the value is identical.
  if (a->isLiteral()) {
    if (b->getKind() == widenLiteralKind(a->getKind()))
      return {.canFlow = true};
    if (a->getKind() == b->getKind())
      return {.canFlow = a->equals(b)};
    return {};
  }

  return {};
}

FlowRelation::CanFlowResult
FlowRelation::canAFlowIntoB(ClassType *a, ClassType *b, CanFlowState &) {
  // It can flow into any superclass.
  ClassType *cur = a;
  while (cur) {
    // `b` is in the inheritance chain of `a`.
    if (cur == b)
      return {.canFlow = true};
    cur = cur->getSuperClassInfo();
  }
  return {};
}

FlowRelation::CanFlowResult
FlowRelation::canAFlowIntoB(TupleType *a, TupleType *b, CanFlowState &) {
  auto aTypes = a->getTypes();
  auto bTypes = b->getTypes();
  if (aTypes.size() != bTypes.size()) {
    return {};
  }

  for (size_t i = 0, e = aTypes.size(); i < e; ++i) {
    // TODO: This will be more complex when we allow variance in tuple types.
    if (!aTypes[i]->info->equals(bTypes[i]->info)) {
      return {};
    }
  }

  return {.canFlow = true};
}

FlowRelation::CanFlowResult FlowRelation::canAFlowIntoB(
    ExactObjectType *a,
    ExactObjectType *b,
    CanFlowState &state) {
  // Decide whether a source value of variance \p av and type \p aVal flows
  // into a destination value of variance \p bv and type \p bVal (used for both
  // named fields and indexers).
  auto valueFlows =
      [this, &state](
          Type *aVal, FieldVariance av, Type *bVal, FieldVariance bv) -> bool {
    // Invariant source can flow into a destination of any variance.
    // A ReadOnly or WriteOnly source can only flow into the same variance.
    if (av != FieldVariance::None && av != bv)
      return false;
    switch (bv) {
      case FieldVariance::None:
        // Invariant: types must be equal.
        return aVal->info->equals(bVal->info);
      case FieldVariance::ReadOnly:
        // Covariant: a's value must flow into b's value without a cast.
        return canAFlowIntoB(aVal, bVal, state).canFlowWithoutCast();
      case FieldVariance::WriteOnly:
        // Contravariant: b's value must flow into a's value without a cast.
        return canAFlowIntoB(bVal, aVal, state).canFlowWithoutCast();
    }
    llvm_unreachable("invalid FieldVariance");
  };

  // The destination is an indexer object. The source flows in if it provides
  // values compatible with the indexer, either via its own indexer or, for a
  // string-keyed indexer, via its named fields (object width subtyping).
  if (b->hasIndexer()) {
    const ExactObjectType::Indexer &bi = *b->getIndexer();
    if (a->hasIndexer()) {
      const ExactObjectType::Indexer &ai = *a->getIndexer();
      // Keys are invariant.
      if (!ai.keyType->info->equals(bi.keyType->info))
        return {};
      return valueFlows(ai.valueType, ai.variance, bi.valueType, bi.variance)
          ? CanFlowResult{.canFlow = true}
          : CanFlowResult{};
    } else {
      // Source has named fields (possibly none). An empty object flows into any
      // indexer; a named field requires a string-keyed indexer since field
      // names are strings, and a read-only one since a delete through the
      // indexer would break the field's type.
      if (!a->getFields().empty() &&
          (!llvh::isa<StringType>(bi.keyType->info) ||
           bi.variance != FieldVariance::ReadOnly))
        return {};
      for (const auto &f : a->getFields()) {
        if (!valueFlows(f.type, f.variance, bi.valueType, bi.variance))
          return {};
      }
      return {.canFlow = true};
    }
  }

  // The destination has no indexer, so an indexer source can't flow in.
  if (a->hasIndexer())
    return {};

  auto aFields = a->getFields();
  auto bFields = b->getFields();
  if (aFields.size() != bFields.size()) {
    return {};
  }

  for (size_t i = 0, e = aFields.size(); i < e; ++i) {
    if (aFields[i].name != bFields[i].name)
      return {};
    if (!valueFlows(
            aFields[i].type,
            aFields[i].variance,
            bFields[i].type,
            bFields[i].variance))
      return {};
  }

  return {.canFlow = true};
}

bool FlowRelation::isParamOmittable(const TypedFunctionType::Param &p) {
  return p.optional || canAFlowIntoB(flowContext_.getVoid(), p.type).canFlow;
}

FlowRelation::CanFlowResult FlowRelation::canAFlowIntoB(
    BaseFunctionType *a,
    BaseFunctionType *b,
    CanFlowState &state,
    ThisFlowDirection thisFlow) {
  // Function a can flow into b when:
  // * they're the same kind of function (async, generator, etc)
  // * all parameters of b can flow into parameters of a
  // * every parameter that callers of b may omit is omittable in a
  // * return type of a can flow into return type of b
  // * no checked casts are needed (can't flow into an 'any' parameter)

  if (a->isAsync() != b->isAsync())
    return {};
  if (a->isGenerator() != b->isGenerator())
    return {};

  // Typed, untyped and native functions are incompatible types.
  if (a->getKind() != b->getKind())
    return {};

  if (llvh::isa<UntypedFunctionType>(a)) {
    assert(
        llvh::isa<UntypedFunctionType>(b) &&
        "we already checked that the kinds are the same!");
    // Untyped functions can flow into each other.
    return {.canFlow = true};
  }

  if (llvh::isa<NativeFunctionType>(a)) {
    auto *nativeA = llvh::cast<NativeFunctionType>(a);
    auto *nativeB = llvh::cast<NativeFunctionType>(b);
    // Native functions can flow into each other only if their signatures are
    // the same.
    if (nativeA->getSignature() != nativeB->getSignature())
      return {};
    return {.canFlow = true};
  }

  auto *aType = llvh::cast<TypedFunctionType>(a);
  auto *bType = llvh::cast<TypedFunctionType>(b);

  // Handle 'this' parameter compatibility.
  // A function without 'this' can flow into a function with 'this: void',
  // because arrow functions (which have no 'this') can be used as callbacks.
  if (aType->getThisParam() && !bType->getThisParam()) {
    // 'a' has 'this' but 'b' does not - can't flow.
    return {};
  }
  if (aType->getThisParam() && bType->getThisParam()) {
    // Both functions have `this`, it must be checked.
    CanFlowResult flowRes = thisFlow == ThisFlowDirection::Default
        ? canAFlowIntoB(bType->getThisParam(), aType->getThisParam(), state)
        : canAFlowIntoB(aType->getThisParam(), bType->getThisParam(), state);
    if (!flowRes.canFlow || flowRes.needCheckedCast)
      return {};
  }

  bool needCheckedCast = false;

  {
    // Compare using non-rest param counts.
    bool aHasRest =
        !aType->getParams().empty() && aType->getParams().back().rest;
    bool bHasRest =
        !bType->getParams().empty() && bType->getParams().back().rest;
    size_t aNonRest =
        aHasRest ? aType->getParams().size() - 1 : aType->getParams().size();
    size_t bNonRest =
        bHasRest ? bType->getParams().size() - 1 : bType->getParams().size();

    auto restElemOrNull = [this](TypedFunctionType *t) -> Type * {
      assert(
          !t->getParams().empty() && t->getParams().back().rest &&
          "restElemOrNull called on function without rest param");
      Type *restType = t->getParams().back().type;
      return flowContext_.isArrayClassType(restType)
          ? flowContext_.getArrayElementType(restType)
          : nullptr;
    };

    if (aNonRest < bNonRest) {
      // It's valid to flow from a function with fewer parameters to one
      // with more, but we need a checked cast.
      needCheckedCast = true;
      // If a has a rest param, b's extra fixed params get passed into a's
      // rest array, so each must flow into a's rest element type.
      if (aHasRest) {
        Type *aElem = restElemOrNull(aType);
        if (!aElem) {
          return {};
        }
        for (size_t i = aNonRest; i < bNonRest; ++i) {
          CanFlowResult flowRes =
              canAFlowIntoB(bType->getParams()[i].type, aElem, state);
          if (!flowRes.canFlow || flowRes.needCheckedCast)
            return {};
        }
      }
    } else if (aNonRest > bNonRest) {
      // A call through b may pass no argument for any of a's extra fixed
      // params, so each must be omittable. Dropping them needs a checked cast.
      for (size_t i = bNonRest; i < aNonRest; ++i) {
        const auto &extraParam = aType->getParams()[i];
        assert(!extraParam.rest && "extra fixed param should not be rest");
        if (!isParamOmittable(extraParam))
          return {};
      }
      needCheckedCast = true;
      // If b has a rest param, calls through b can supply values for a's
      // extra (omittable) fixed params, so b's rest element must flow into
      // each of those fixed param types.
      if (bHasRest) {
        Type *bElem = restElemOrNull(bType);
        if (!bElem) {
          return {};
        }
        for (size_t i = bNonRest; i < aNonRest; ++i) {
          CanFlowResult flowRes =
              canAFlowIntoB(bElem, aType->getParams()[i].type, state);
          if (!flowRes.canFlow || flowRes.needCheckedCast)
            return {};
        }
      }
    }

    size_t minParamCount = std::min(aNonRest, bNonRest);
    for (size_t i = 0; i < minParamCount; ++i) {
      const auto &paramA = aType->getParams()[i];
      const auto &paramB = bType->getParams()[i];
      CanFlowResult flowRes = canAFlowIntoB(paramB.type, paramA.type, state);
      if (!flowRes.canFlow || flowRes.needCheckedCast)
        return {};
      // A call through b may leave out an omittable argument, so a must
      // accept its omission.
      if (isParamOmittable(paramB) && !isParamOmittable(paramA))
        return {};
    }

    if (aHasRest != bHasRest) {
      // Adding rest params is like adding other params.
      // Removing rest params is like removing optional params.
      // Both require checked casts.
      needCheckedCast = true;
    } else if (aHasRest && bHasRest) {
      // Both have rest: compare element types contravariantly.
      Type *aElem = restElemOrNull(aType);
      Type *bElem = restElemOrNull(bType);
      if (!aElem || !bElem)
        return {};
      CanFlowResult flowRes = canAFlowIntoB(bElem, aElem, state);
      if (!flowRes.canFlow || flowRes.needCheckedCast)
        return {};
    }
  }

  {
    CanFlowResult flowRes =
        canAFlowIntoB(aType->getReturnType(), bType->getReturnType(), state);
    if (!flowRes.canFlow || flowRes.needCheckedCast)
      return {};
  }

  return {.canFlow = true, .needCheckedCast = needCheckedCast};
}

} // namespace flow
} // namespace hermes
