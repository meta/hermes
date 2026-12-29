/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// The differential test of DS16 (deep-structural-subtyping-design.md): Flow
// types are built programmatically, lowered to IR types, and the IR relation
// is compared with Flow's cast-free relation.

#include "hermes/IRGen/FlowTypeLowering.h"
#include "hermes/Sema/FlowRelation.h"

#include "FlowTypeBuilder.h"
#include "RandomFlowTypes.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/ErrorHandling.h"
#include "llvh/Support/raw_ostream.h"

#include "gtest/gtest.h"

#include <string>
#include <utility>
#include <vector>

using namespace hermes;
using hermes::flow::FlowRelation;
using hermes::irgen::FlowTypeLowering;
using hermes::unittest::containsFlowType;
using hermes::unittest::FlowTypeBuilder;
using hermes::unittest::RandomFlowTypes;

namespace {

using flow::FieldVariance;
using Param = flow::TypedFunctionType::Param;

/// Decides whether two Flow types are the same up to the identity of Array
/// specializations: co-inductively, two Array specializations are the same
/// if their element types are, every other class only if it is the same
/// class, and the structural types part by part (a union arm by arm, in
/// either order). Flow's specializations of recursive type arguments are
/// not canonical, so two separately specialized `Array<{next: A}>` and
/// `Array<{next: B}>` are distinct classes, although they denote the same
/// set of runtime values (arrays carry no element type at runtime) and the IR
/// treats them as equivalent: a same-set merge (DS3). The constructors of
/// two such specializations are the same too.
class ArrayBisimulation {
 public:
  /// Compare types of \p fc.
  explicit ArrayBisimulation(const flow::FlowContext &fc) : fc_(fc) {}

  /// \return whether \p x and \p y are the same up to the identity of Array
  ///   specializations. Both must be defined, with no undefined forward
  ///   type in them.
  bool same(const flow::TypeInfo *x, const flow::TypeInfo *y);

 private:
  /// A pair of types assumed to be the same.
  using Pair = std::pair<const flow::TypeInfo *, const flow::TypeInfo *>;

  /// The context of the types.
  const flow::FlowContext &fc_;
  /// The pairs assumed to be the same while they are compared, and the ones
  /// that compared the same under those assumptions.
  llvh::DenseSet<Pair> assumed_{};
  /// The members of assumed_, in the order they were added.
  llvh::SmallVector<Pair, 8> trail_{};

  /// \return same(\p x->info, \p y->info).
  bool same(const flow::Type *x, const flow::Type *y) {
    return same(x->info, y->info);
  }
  /// \return whether some arm of \p arms is the same as \p arm; the
  ///   assumptions of a failed comparison are dropped.
  bool sameAsSomeArm(const flow::Type *arm, llvh::ArrayRef<flow::Type *> arms);
  /// \return whether \p x and \p y, two function types, are the same.
  bool sameFunctions(
      const flow::TypedFunctionType *x,
      const flow::TypedFunctionType *y);
  /// \return whether \p x and \p y, two exact object types, are the same.
  bool sameObjects(
      const flow::ExactObjectType *x,
      const flow::ExactObjectType *y);
};

bool ArrayBisimulation::same(const flow::TypeInfo *x, const flow::TypeInfo *y) {
  assert(x && y && "comparing an undefined forward type");
  if (x == y)
    return true;
  if (x->getKind() != y->getKind())
    return false;
  if (!assumed_.insert({x, y}).second)
    return true;
  trail_.push_back({x, y});
  switch (x->getKind()) {
    case flow::TypeKind::Class:
      return fc_.isArrayClassType(x) && fc_.isArrayClassType(y) &&
          same(fc_.getArrayElementType(x), fc_.getArrayElementType(y));
    case flow::TypeKind::ClassConstructor:
      // Constructors follow their instances' merge (DS3). The constructors of
      // two such Array specializations are distinct closures at runtime, but
      // one type for both is sound: equivalence never folds `===` to true,
      // only disjointness folds it (to false).
      return same(
          llvh::cast<flow::ClassConstructorType>(x)->getClassType(),
          llvh::cast<flow::ClassConstructorType>(y)->getClassType());
    case flow::TypeKind::Union: {
      auto xArms = llvh::cast<flow::UnionType>(x)->getTypes();
      auto yArms = llvh::cast<flow::UnionType>(y)->getTypes();
      return llvh::all_of(
                 xArms,
                 [&](flow::Type *arm) { return sameAsSomeArm(arm, yArms); }) &&
          llvh::all_of(yArms, [&](flow::Type *arm) {
               return sameAsSomeArm(arm, xArms);
             });
    }
    case flow::TypeKind::Tuple: {
      auto xElems = llvh::cast<flow::TupleType>(x)->getTypes();
      auto yElems = llvh::cast<flow::TupleType>(y)->getTypes();
      if (xElems.size() != yElems.size())
        return false;
      for (size_t i = 0, e = xElems.size(); i < e; ++i) {
        if (!same(xElems[i], yElems[i]))
          return false;
      }
      return true;
    }
    case flow::TypeKind::ExactObject:
      return sameObjects(
          llvh::cast<flow::ExactObjectType>(x),
          llvh::cast<flow::ExactObjectType>(y));
    case flow::TypeKind::TypedFunction:
      return sameFunctions(
          llvh::cast<flow::TypedFunctionType>(x),
          llvh::cast<flow::TypedFunctionType>(y));
    default:
      // A type without parts.
      return x->equals(y);
  }
}

bool ArrayBisimulation::sameAsSomeArm(
    const flow::Type *arm,
    llvh::ArrayRef<flow::Type *> arms) {
  for (const flow::Type *other : arms) {
    size_t mark = trail_.size();
    if (same(arm, other))
      return true;
    while (trail_.size() > mark)
      assumed_.erase(trail_.pop_back_val());
  }
  return false;
}

bool ArrayBisimulation::sameFunctions(
    const flow::TypedFunctionType *x,
    const flow::TypedFunctionType *y) {
  if (x->isAsync() != y->isAsync() || x->isGenerator() != y->isGenerator() ||
      !x->getThisParam() != !y->getThisParam() ||
      x->getParams().size() != y->getParams().size())
    return false;
  if (x->getThisParam() && !same(x->getThisParam(), y->getThisParam()))
    return false;
  for (size_t i = 0, e = x->getParams().size(); i < e; ++i) {
    const Param &px = x->getParams()[i];
    const Param &py = y->getParams()[i];
    if (px.optional != py.optional || px.rest != py.rest ||
        !same(px.type, py.type))
      return false;
  }
  return same(x->getReturnType(), y->getReturnType());
}

bool ArrayBisimulation::sameObjects(
    const flow::ExactObjectType *x,
    const flow::ExactObjectType *y) {
  if (x->getFields().size() != y->getFields().size() ||
      x->hasIndexer() != y->hasIndexer())
    return false;
  for (size_t i = 0, e = x->getFields().size(); i < e; ++i) {
    const flow::ExactObjectType::Field &fx = x->getFields()[i];
    const flow::ExactObjectType::Field &fy = y->getFields()[i];
    if (fx.name != fy.name || fx.variance != fy.variance ||
        !same(fx.type, fy.type))
      return false;
  }
  if (!x->hasIndexer())
    return true;
  const auto &ix = *x->getIndexer();
  const auto &iy = *y->getIndexer();
  return ix.variance == iy.variance && same(ix.keyType, iy.keyType) &&
      same(ix.valueType, iy.valueType);
}

/// The normalization N of DS16: maps a Flow type onto what its IR lowering
/// keeps, so that Flow's cast-free relation on normalized types can be
/// compared with the IR relation. Results are memoized per TypeInfo, so a
/// recursive type normalizes to a recursive type and each class keeps one
/// identity.
class FlowNormalizer {
 public:
  /// Normalize types of \p fc, building the new ones with \p b.
  FlowNormalizer(flow::FlowContext &fc, FlowTypeBuilder &b)
      : fc_(fc), b_(b), rel_(fc) {}

  /// \return N(\p t).
  /// \pre \p t is defined and contains no union with looping arms.
  flow::Type *normalize(flow::Type *t) {
    ++depth_;
    flow::Type *result = normalizeEntry(t).type;
    // Every forward type built for the parts of t is defined now.
    if (--depth_ == 0)
      unifyAndRenormalize();
    return result;
  }

  /// \return how many Array specializations unifyArrays() has unified with
  ///   an equivalent one built before.
  unsigned arraysUnified() const {
    return arraysUnified_;
  }

 private:
  /// A normalized type and its construction order: the number of types whose
  /// normalization started before it.
  struct Normalized {
    flow::Type *type;
    size_t order;
  };

  /// A union that N normalized (normalizeUnion).
  struct BuiltUnion {
    /// The Type that N gave the union.
    flow::Type *type;
    /// The normalized arms, those that absorption dropped included.
    llvh::SmallVector<Normalized, 4> arms;
    /// Whether the last absorption kept each arm.
    llvh::SmallVector<bool, 4> kept;
  };

  /// The context of the types.
  flow::FlowContext &fc_;
  /// Builds the normalized types.
  FlowTypeBuilder &b_;
  /// Decides omittability and the union arms that absorb others.
  FlowRelation rel_;
  /// The normalization of each TypeInfo seen so far. A recursive type finds
  /// its own entry, a forward type, while its parts are normalized.
  llvh::DenseMap<const flow::TypeInfo *, Normalized> memo_{};
  /// How many calls of normalize() are in progress.
  unsigned depth_ = 0;
  /// The Types of the Array specializations that normalizeClass built or
  /// found.
  llvh::SmallVector<flow::Type *, 8> arrayTypes_{};
  /// The Array specializations that normalizeClass built since the last
  /// unifyArrays(), in the order they were built.
  llvh::SmallVector<flow::TypeInfo *, 8> newArrays_{};
  /// The Array specializations that unifyArrays() kept: no two the same up
  /// to the identity of Array specializations.
  llvh::SmallVector<flow::TypeInfo *, 8> keptArrays_{};
  /// The unions normalized so far, inner ones first.
  std::vector<BuiltUnion> unions_{};
  /// How many Array specializations unifyArrays() has unified.
  unsigned arraysUnified_ = 0;

  /// Unify every new Array specialization with a kept one that is the same
  /// up to the identity of Array specializations (ArrayBisimulation): the
  /// Types that N gave it, or gave its class constructor type, are redirected
  /// to the kept one, or to the kept one's class constructor type. Keep the
  /// others. \return whether it unified any.
  bool unifyArrays();
  /// Unify the new Array specializations (unifyArrays), then absorb the arms
  /// of every union again (renormalizeUnions), as unifying can make two arms
  /// the same or related; and since a union that loses an arm can make two
  /// kept Array specializations the same, unify all of them again. Repeat
  /// until nothing changes.
  void unifyAndRenormalize();
  /// Absorb the arms of every union normalized so far again (absorb), with
  /// the Types its arms have now, and redefine the union's Type. \return
  /// whether any union kept other arms than before.
  bool renormalizeUnions();
  /// \return the union of the arms of \p u that absorption keeps, as
  ///   normalizeUnion describes, and record which in \p u.
  flow::TypeInfo *absorb(BuiltUnion &u);

  /// \return the memoized normalization of \p t, normalizing it first.
  Normalized normalizeEntry(flow::Type *t);
  /// \return N(\p info).
  flow::TypeInfo *normalizeInfo(flow::TypeInfo *info);
  /// \return N(\p ft): normalized parts, a parameter that `void` flows into
  ///   marked optional (DS4), and 'mixed' as the return type of an async
  ///   function or a generator, whose call the IR types 'object' (DS13).
  flow::TypeInfo *normalizeFunction(flow::TypedFunctionType *ft);
  /// \return N(\p ot): normalized field and indexer types. Field variance
  ///   is kept, as the IR keeps it (DS6).
  flow::TypeInfo *normalizeObject(flow::ExactObjectType *ot);
  /// Define \p self, the Type of N(\p ut), normalized as the IR normalizes
  /// unions (DS9): an arm that flows without a cast into another arm that
  /// does not flow back is dropped, and of arms that flow into each other the
  /// one constructed first is kept, as the IR keeps the smallest id. Record
  /// the union for renormalizeUnions().
  void normalizeUnion(flow::UnionType *ut, flow::Type *self);
  /// \return N(\p ct): an Array specialization is rebuilt from its normalized
  ///   element type through the builder's cache, keyed by Flow equality, so
  ///   `Array<"a">` and `Array<string>` become one class; a recursive one,
  ///   whose normalized element is not complete yet, gets a class of its
  ///   own, until unifyArrays() unifies it with an equivalent one. Any other
  ///   class becomes a copy whose superclass is normalized: Flow's relation
  ///   reads nothing else of a class.
  flow::TypeInfo *normalizeClass(flow::ClassType *ct);
};

bool FlowNormalizer::unifyArrays() {
  bool unified = false;
  for (flow::TypeInfo *info : newArrays_) {
    auto kept = llvh::find_if(keptArrays_, [this, info](flow::TypeInfo *k) {
      return ArrayBisimulation(fc_).same(info, k);
    });
    if (kept == keptArrays_.end()) {
      keptArrays_.push_back(info);
      continue;
    }
    ++arraysUnified_;
    unified = true;
    // A class constructor of the unified specialization, normalized before
    // this unification, has the specialization's own constructor type, which
    // Flow's equals() tells apart from the kept one's by id. It gets the kept
    // one's: constructors follow the instance merge (DS3).
    flow::TypeInfo *ctor =
        llvh::cast<flow::ClassType>(info)->getClassConsType()->info;
    flow::TypeInfo *keptCtor =
        llvh::cast<flow::ClassType>(*kept)->getClassConsType()->info;
    for (auto &entry : memo_) {
      flow::TypeInfo *&target = entry.second.type->info;
      if (target == info)
        target = *kept;
      else if (target == ctor)
        target = keptCtor;
    }
    for (flow::Type *t : arrayTypes_) {
      if (t->info == info)
        t->info = *kept;
    }
  }
  newArrays_.clear();
  return unified;
}

void FlowNormalizer::unifyAndRenormalize() {
  bool unified = unifyArrays();
  while (unified) {
    bool unionsChanged = false;
    while (renormalizeUnions())
      unionsChanged = true;
    if (!unionsChanged)
      break;
    newArrays_.assign(keptArrays_.begin(), keptArrays_.end());
    keptArrays_.clear();
    unified = unifyArrays();
  }
}

bool FlowNormalizer::renormalizeUnions() {
  bool changed = false;
  for (BuiltUnion &u : unions_) {
    llvh::SmallVector<bool, 4> before = u.kept;
    u.type->info = absorb(u);
    changed |= u.kept != before;
  }
  return changed;
}

flow::TypeInfo *FlowNormalizer::absorb(BuiltUnion &u) {
  auto flows = [this](const Normalized &from, const Normalized &to) {
    return rel_.canAFlowIntoB(from.type, to.type).canFlowWithoutCast();
  };
  u.kept.clear();
  llvh::SmallVector<flow::Type *, 4> keptTypes{};
  for (const Normalized &arm : u.arms) {
    bool absorbed = llvh::any_of(u.arms, [&](const Normalized &other) {
      return other.order != arm.order && flows(arm, other) &&
          (other.order < arm.order || !flows(other, arm));
    });
    u.kept.push_back(!absorbed);
    if (!absorbed)
      keptTypes.push_back(arm.type);
  }
  return fc_.maybeCreateUnion(keptTypes);
}

FlowNormalizer::Normalized FlowNormalizer::normalizeEntry(flow::Type *t) {
  assert(t->info && "normalizing a forward type that is not defined");
  auto it = memo_.find(t->info);
  if (it != memo_.end())
    return it->second;
  Normalized result{b_.forward(), memo_.size()};
  memo_[t->info] = result;
  if (auto *ut = llvh::dyn_cast<flow::UnionType>(t->info))
    normalizeUnion(ut, result.type);
  else
    b_.define(result.type, normalizeInfo(t->info));
  return result;
}

flow::TypeInfo *FlowNormalizer::normalizeInfo(flow::TypeInfo *info) {
  switch (info->getKind()) {
    case flow::TypeKind::Mixed:
      return fc_.getAnyInfo();
    case flow::TypeKind::CPtr:
    case flow::TypeKind::NativeFunction:
      return fc_.getNumberInfo();
    case flow::TypeKind::StringLiteral:
    case flow::TypeKind::NumberLiteral:
    case flow::TypeKind::BooleanLiteral:
      return fc_.getSingletonType(flow::widenLiteralKind(info->getKind()))
          ->info;
    case flow::TypeKind::Void:
    case flow::TypeKind::Null:
    case flow::TypeKind::Boolean:
    case flow::TypeKind::String:
    case flow::TypeKind::Number:
    case flow::TypeKind::Int32:
    case flow::TypeKind::UInt32:
    case flow::TypeKind::Symbol:
    case flow::TypeKind::BigInt:
    case flow::TypeKind::Any:
    case flow::TypeKind::Empty:
    case flow::TypeKind::UntypedFunction:
      return info;
    case flow::TypeKind::Tuple: {
      llvh::SmallVector<flow::Type *, 4> elems{};
      for (flow::Type *elem : llvh::cast<flow::TupleType>(info)->getTypes())
        elems.push_back(normalize(elem));
      return fc_.createTuple(elems);
    }
    case flow::TypeKind::ExactObject:
      return normalizeObject(llvh::cast<flow::ExactObjectType>(info));
    case flow::TypeKind::TypedFunction:
      return normalizeFunction(llvh::cast<flow::TypedFunctionType>(info));
    case flow::TypeKind::Class:
      return normalizeClass(llvh::cast<flow::ClassType>(info));
    case flow::TypeKind::ClassConstructor:
      // One constructor type per normalized class: Flow compares them by
      // identity.
      return FlowTypeBuilder::ctor(
                 normalize(
                     llvh::cast<flow::ClassConstructorType>(info)
                         ->getClassType()))
          ->info;
    case flow::TypeKind::Union:
      llvm_unreachable("normalizeEntry normalizes unions");
    case flow::TypeKind::Generic:
    case flow::TypeKind::InferencePlaceholder:
    case flow::TypeKind::InferencePlaceholderArray:
      break;
  }
  llvm_unreachable("the builder creates no such type");
}

flow::TypeInfo *FlowNormalizer::normalizeFunction(flow::TypedFunctionType *ft) {
  flow::Type *ret = ft->callWrapsReturnType() ? fc_.getMixed()
                                              : normalize(ft->getReturnType());
  flow::Type *thisTy =
      ft->getThisParam() ? normalize(ft->getThisParam()) : nullptr;
  llvh::SmallVector<Param, 4> params{};
  for (const Param &p : ft->getParams()) {
    // `void` flows into the normalized type iff it flows into the original,
    // which, unlike a recursive normalized type, is already defined.
    bool optional = p.rest ? p.optional : rel_.isParamOmittable(p);
    params.push_back(Param{p.name, normalize(p.type), optional, p.rest});
  }
  return fc_.createFunction(
      ret, thisTy, params, ft->isAsync(), ft->isGenerator());
}

flow::TypeInfo *FlowNormalizer::normalizeObject(flow::ExactObjectType *ot) {
  llvh::SmallVector<flow::ExactObjectType::Field, 4> fields{};
  for (const flow::ExactObjectType::Field &f : ot->getFields())
    fields.emplace_back(f.name, normalize(f.type), f.variance);
  OptValue<flow::ExactObjectType::Indexer> indexer = llvh::None;
  if (const auto &ix = ot->getIndexer()) {
    indexer = flow::ExactObjectType::Indexer{
        normalize(ix->keyType), normalize(ix->valueType), ix->variance};
  }
  return fc_.createExactObject(fields, indexer);
}

void FlowNormalizer::normalizeUnion(flow::UnionType *ut, flow::Type *self) {
  assert(
      ut->getLoopingTypes().empty() &&
      "unions with looping arms have no oracle (oracleApplies)");
  BuiltUnion u{self, {}, {}};
  for (flow::Type *arm : ut->getTypes())
    u.arms.push_back(normalizeEntry(arm));
  b_.define(self, absorb(u));
  unions_.push_back(std::move(u));
}

flow::TypeInfo *FlowNormalizer::normalizeClass(flow::ClassType *ct) {
  if (fc_.isArrayClassType(ct)) {
    flow::Type *arrayTy = b_.array(normalize(fc_.getArrayElementType(ct)));
    if (!llvh::is_contained(arrayTypes_, arrayTy)) {
      arrayTypes_.push_back(arrayTy);
      newArrays_.push_back(arrayTy->info);
    }
    return arrayTy->info;
  }
  flow::Type *super = ct->getSuperClass();
  return b_.cls(ct->getClassName(), super ? normalize(super) : nullptr)->info;
}

/// Print \p t in Flow's syntax to \p os, "..." for a type that contains
/// itself. \p active holds the types being printed.
void printFlow(
    const flow::FlowContext &fc,
    flow::Type *t,
    llvh::raw_ostream &os,
    llvh::SmallPtrSetImpl<const flow::TypeInfo *> &active) {
  flow::TypeInfo *info = t->info;
  if (!active.insert(info).second) {
    os << "...";
    return;
  }
  auto printList = [&](llvh::ArrayRef<flow::Type *> types,
                       llvh::StringRef sep) {
    for (size_t i = 0; i < types.size(); ++i) {
      os << (i ? sep : "");
      printFlow(fc, types[i], os, active);
    }
  };
  auto variance = [](FieldVariance v) {
    return v == FieldVariance::ReadOnly ? "+"
        : v == FieldVariance::WriteOnly ? "-"
                                        : "";
  };
  if (auto *ut = llvh::dyn_cast<flow::UnionType>(info)) {
    os << '(';
    printList(ut->getTypes(), " | ");
    os << ')';
  } else if (auto *tt = llvh::dyn_cast<flow::TupleType>(info)) {
    os << '[';
    printList(tt->getTypes(), ", ");
    os << ']';
  } else if (auto *ot = llvh::dyn_cast<flow::ExactObjectType>(info)) {
    os << '{';
    for (size_t i = 0; i < ot->getFields().size(); ++i) {
      const flow::ExactObjectType::Field &f = ot->getFields()[i];
      os << (i ? ", " : "") << variance(f.variance) << f.name << ": ";
      printFlow(fc, f.type, os, active);
    }
    if (const auto &ix = ot->getIndexer()) {
      os << variance(ix->variance) << '[';
      printFlow(fc, ix->keyType, os, active);
      os << "]: ";
      printFlow(fc, ix->valueType, os, active);
    }
    os << '}';
  } else if (auto *ft = llvh::dyn_cast<flow::TypedFunctionType>(info)) {
    os << (ft->isAsync() ? "async " : "")
       << (ft->isGenerator() ? "generator " : "") << '(';
    const char *sep = "";
    if (ft->getThisParam()) {
      os << "this: ";
      printFlow(fc, ft->getThisParam(), os, active);
      sep = ", ";
    }
    for (size_t i = 0; i < ft->getParams().size(); ++i) {
      const Param &p = ft->getParams()[i];
      os << sep << (p.rest ? "..." : "") << 'p' << i
         << (p.optional ? "?: " : ": ");
      printFlow(fc, p.type, os, active);
      sep = ", ";
    }
    os << ") => ";
    printFlow(fc, ft->getReturnType(), os, active);
  } else if (auto *uf = llvh::dyn_cast<flow::UntypedFunctionType>(info)) {
    os << (uf->isAsync() ? "async " : "")
       << (uf->isGenerator() ? "generator " : "") << "untyped function";
  } else if (auto *ct = llvh::dyn_cast<flow::ClassType>(info)) {
    if (fc.isArrayClassType(ct)) {
      os << "Array<";
      printFlow(fc, fc.getArrayElementType(ct), os, active);
      os << '>';
    } else {
      os << ct->getClassNameOrDefault();
    }
  } else if (auto *cc = llvh::dyn_cast<flow::ClassConstructorType>(info)) {
    os << "Class<";
    printFlow(fc, cc->getClassType(), os, active);
    os << '>';
  } else {
    os << t->messageString();
  }
  active.erase(info);
}

/// Builds Flow types and checks pairs of them. Both types of every pair are
/// lowered into one TypeContext by one lowering, as IRGen lowers the types of
/// a module.
class DifferentialHarness {
 public:
  /// The context of the Flow types.
  flow::FlowContext fc{};
  /// The context of their lowerings.
  TypeContext tc{};
  /// Builds the Flow types.
  FlowTypeBuilder builder{fc};

  /// The IR answers on the pairs that the oracle checked.
  unsigned irTrue = 0;
  unsigned irFalse = 0;
  /// The pairs on which monotonicity and equality were checked.
  unsigned monotonicityChecks = 0;
  unsigned equalityChecks = 0;

  /// Compare the IR relation on (\p a, \p b) with Flow's. On every pair, a
  /// cast-free flow must be an IR subtype (monotonicity). Where the oracle
  /// applies, an IR subtype must flow into the other without a cast after
  /// normalization (soundness), and the IR must answer as Flow does on the
  /// normalized types, which carry the IR's merges (equality). A pair without
  /// an oracle is checked for monotonicity only (DS16).
  void checkPair(flow::Type *a, flow::Type *b);

  /// \return whether (\p a, \p b) has an oracle: not if either contains an
  ///   indexer object or a rest parameter whose type is not an array, whose
  ///   IR type has no Flow image (DS16), or a union with looping arms, which
  ///   N does not normalize.
  bool oracleApplies(flow::Type *a, flow::Type *b) const;

  /// \return whether lower(\p a) is a subset of lower(\p b).
  bool irAnswer(flow::Type *a, flow::Type *b) {
    return tc.isSubsetOf(lowering_.lower(a), lowering_.lower(b));
  }
  /// \return whether \p a flows into \p b without a cast.
  bool rawAnswer(flow::Type *a, flow::Type *b) {
    return rel_.canAFlowIntoB(a, b).canFlowWithoutCast();
  }
  /// \return whether N(\p a) flows into N(\p b) without a cast.
  bool normAnswer(flow::Type *a, flow::Type *b) {
    return rawAnswer(normalizer_.normalize(a), normalizer_.normalize(b));
  }
  /// \return how many Array specializations N has unified with an
  ///   equivalent one (DS3).
  unsigned arraysUnified() const {
    return normalizer_.arraysUnified();
  }

 private:
  /// Lowers the types of every pair; its caches persist across pairs.
  FlowTypeLowering lowering_{tc, fc};
  /// Flow's relation.
  FlowRelation rel_{fc};
  /// The oracle's normalization.
  FlowNormalizer normalizer_{fc, builder};

  /// \return \p t printed by Flow, its normalization where \p withN, and its
  ///   lowering printed by the IR.
  std::string describe(flow::Type *t, bool withN);
  /// \return both types of the pair (\p a, \p b) described.
  std::string describePair(flow::Type *a, flow::Type *b) {
    bool withN = oracleApplies(a, b);
    return "A: " + describe(a, withN) + "\nB: " + describe(b, withN);
  }
};

void DifferentialHarness::checkPair(flow::Type *a, flow::Type *b) {
  bool ir = irAnswer(a, b);
  ++monotonicityChecks;
  EXPECT_TRUE(!rawAnswer(a, b) || ir)
      << "monotonicity: flows without a cast, not an IR subtype\n"
      << describePair(a, b);
  if (!oracleApplies(a, b))
    return;
  ++(ir ? irTrue : irFalse);
  bool norm = normAnswer(a, b);
  EXPECT_TRUE(!ir || norm)
      << "soundness: an IR subtype, normalized does not flow without a cast\n"
      << describePair(a, b);
  ++equalityChecks;
  EXPECT_EQ(ir, norm) << "equality\n" << describePair(a, b);
}

bool DifferentialHarness::oracleApplies(flow::Type *a, flow::Type *b) const {
  auto hasNoOracle = [this](const flow::Type *t) {
    const flow::TypeInfo *info = t->info;
    if (auto *ot = llvh::dyn_cast<flow::ExactObjectType>(info))
      return ot->hasIndexer();
    if (auto *ft = llvh::dyn_cast<flow::TypedFunctionType>(info)) {
      llvh::ArrayRef<Param> params = ft->getParams();
      return !params.empty() && params.back().rest &&
          !fc.isArrayClassType(params.back().type);
    }
    if (auto *ut = llvh::dyn_cast<flow::UnionType>(info))
      return !ut->getLoopingTypes().empty();
    return false;
  };
  return !containsFlowType(fc, a, hasNoOracle) &&
      !containsFlowType(fc, b, hasNoOracle);
}

std::string DifferentialHarness::describe(flow::Type *t, bool withN) {
  std::string s{};
  llvh::raw_string_ostream os{s};
  llvh::SmallPtrSet<const flow::TypeInfo *, 8> active{};
  printFlow(fc, t, os, active);
  if (withN) {
    os << "\n   N: ";
    printFlow(fc, normalizer_.normalize(t), os, active);
  }
  os << "\n   IR: ";
  tc.print(os, lowering_.lower(t));
  return os.str();
}

TEST(DeepSubtypeDifferentialTest, HandPickedPairs) {
  DifferentialHarness h;
  FlowTypeBuilder &b = h.builder;
  auto field = [&b](
                   const char *name,
                   flow::Type *t,
                   FieldVariance v = FieldVariance::None) {
    return flow::ExactObjectType::Field(b.ident(name), t, v);
  };
  auto param = [](flow::Type *t, bool optional = false) {
    return FlowTypeBuilder::param(t, optional);
  };

  flow::Type *number = b.number();
  flow::Type *string = b.string();
  flow::Type *voidTy = b.voidTy();
  flow::Type *numberOrString = b.unionOf({number, string});
  flow::Type *numberOrVoid = b.unionOf({number, voidTy});

  flow::Type *animal = b.cls(b.ident("Animal"), nullptr);
  flow::Type *dog = b.clsWithCtor(b.ident("Dog"), animal, {param(number)});
  flow::Type *cat = b.cls(b.ident("Cat"), animal);
  flow::Type *unrelated = b.clsWithCtor(b.ident("Unrelated"), nullptr, {});
  flow::Type *numArray = b.cls(b.ident("NumArray"), b.array(number));
  flow::Type *litArray = b.cls(b.ident("LitArray"), b.array(b.strLit("a")));

  // type F = (x: number) => F
  flow::Type *selfFn = b.forward();
  b.define(selfFn, b.fn(selfFn, {param(number)})->info);
  // type O = {next: O}
  flow::Type *selfObj = b.forward();
  b.define(selfObj, b.object({field("next", selfObj)})->info);
  // type A = A[]
  flow::Type *selfArray = b.forward();
  b.define(selfArray, b.array(selfArray)->info);
  // type P = (x: number) => Q; type Q = (x: string) => P
  flow::Type *p = b.forward();
  flow::Type *q = b.forward();
  b.define(p, b.fn(q, {param(number)})->info);
  b.define(q, b.fn(p, {param(string)})->info);
  // type T = Array<{next: T}>; type TT = Array<[TT, number]>
  flow::Type *nextArray = b.forward();
  b.define(nextArray, b.array(b.object({field("next", nextArray)}))->info);
  flow::Type *tupleArray = b.forward();
  b.define(tupleArray, b.array(b.tuple({tupleArray, number}))->info);
  // Second copies of A and TT: Array specializations distinct from the first
  // in Flow, equivalent to them in the IR.
  flow::Type *selfArray2 = b.forward();
  b.define(selfArray2, b.array(selfArray2)->info);
  flow::Type *tupleArray2 = b.forward();
  b.define(tupleArray2, b.array(b.tuple({tupleArray2, number}))->info);
  // Two more copies, A3 and A4, normalized first as the arms of a union in a
  // tuple, [A3 | A4], against [A] and [A2]: in an invariant position, Flow
  // tells the union from each copy, while the IR keeps one arm of the union
  // (DS9), and so does N, which unifies the copies only after it has built
  // the union (DS3).
  flow::Type *selfArray3 = b.forward();
  b.define(selfArray3, b.array(selfArray3)->info);
  flow::Type *selfArray4 = b.forward();
  b.define(selfArray4, b.array(selfArray4)->info);
  flow::Type *copiesTuple = b.tuple({b.unionOf({selfArray3, selfArray4})});
  flow::Type *selfArrayTuple = b.tuple({selfArray});
  flow::Type *selfArray2Tuple = b.tuple({selfArray2});

  // Recursive pairs decided by coinduction, or by two recursive types that
  // differ only by a merge.
  // type Fa = (x: Animal) => Fa; type Fd = (x: Dog) => Fd
  flow::Type *fa = b.forward();
  b.define(fa, b.fn(fa, {param(animal)})->info);
  flow::Type *fd = b.forward();
  b.define(fd, b.fn(fd, {param(dog)})->info);
  // type Fm = (x: mixed) => Fm; type Fy = (x: any) => Fy
  flow::Type *fm = b.forward();
  b.define(fm, b.fn(fm, {param(b.mixed())})->info);
  flow::Type *fy = b.forward();
  b.define(fy, b.fn(fy, {param(b.any())})->info);
  // type Ol = {tag: "a", next: Ol}; type Os = {tag: string, next: Os}
  flow::Type *ol = b.forward();
  b.define(
      ol, b.object({field("tag", b.strLit("a")), field("next", ol)})->info);
  flow::Type *os = b.forward();
  b.define(os, b.object({field("tag", string), field("next", os)})->info);

  // DS9: type Expr = {op: "neg", arg: Expr} | {op: "not", arg: Expr}
  //                | {op: "num", val: number}
  flow::Type *expr = b.forward();
  flow::Type *neg =
      b.object({field("op", b.strLit("neg")), field("arg", expr)});
  flow::Type *notExpr =
      b.object({field("op", b.strLit("not")), field("arg", expr)});
  flow::Type *num =
      b.object({field("op", b.strLit("num")), field("val", number)});
  b.define(expr, b.unionOf({num}, {neg, notExpr})->info);
  // DS10: type U = {+n: U} | {+n: mixed}
  flow::Type *u = b.forward();
  flow::Type *uArm = b.object({field("n", u, FieldVariance::ReadOnly)});
  flow::Type *mixedArm =
      b.object({field("n", b.mixed(), FieldVariance::ReadOnly)});
  b.define(u, b.unionOf({mixedArm}, {uArm})->info);

  flow::Type *indexer = b.objectWithIndexer(string, number);
  flow::Type *restAny = b.fn(voidTy, {FlowTypeBuilder::restParam(b.any())});
  flow::Type *restMixed =
      b.fn(voidTy, {FlowTypeBuilder::restParam(b.array(b.mixed()))});

  // The oracle's witnesses (DS16).
  flow::Type *omittableTuple = b.tuple({b.fn(voidTy, {param(numberOrVoid)})});
  flow::Type *optionalTuple =
      b.tuple({b.fn(voidTy, {param(numberOrVoid, true)})});
  flow::Type *litElems = b.array(b.strLit("a"));
  flow::Type *stringElems = b.array(string);
  flow::Type *litArrayCtor = b.tuple({FlowTypeBuilder::ctor(litElems)});
  flow::Type *stringArrayCtor = b.tuple({FlowTypeBuilder::ctor(stringElems)});

  std::vector<flow::Type *> types = {
      // Functions with optional, rest and 'this' parameters; arity changes.
      b.fn(voidTy, {}),
      b.fn(voidTy, {param(number)}),
      b.fn(voidTy, {param(number, true)}),
      b.fn(voidTy, {param(number), param(number)}),
      b.fn(voidTy, {param(number), param(string, true)}),
      b.fn(voidTy, {param(number), param(number, true)}),
      b.fn(
          voidTy, {param(number), FlowTypeBuilder::restParam(b.array(number))}),
      b.fn(voidTy, {FlowTypeBuilder::restParam(b.array(numberOrString))}),
      b.fn(voidTy, {}, animal),
      b.fn(voidTy, {}, dog),
      b.fn(voidTy, {param(animal)}),
      b.fn(voidTy, {param(dog)}),
      b.unionOf({b.fn(voidTy, {param(animal)}), b.fn(voidTy, {param(dog)})}),
      b.fn(number, {}, nullptr, true),
      b.fn(string, {}, nullptr, true),
      b.untypedFn(false, false),
      // The design's equality witness.
      b.fn(number, {param(number)}),
      b.fn(b.mixed(), {param(number)}),
      // Exact objects with each variance on each side.
      b.object({field("x", number)}),
      b.object({field("x", number, FieldVariance::ReadOnly)}),
      b.object({field("x", number, FieldVariance::WriteOnly)}),
      b.object({field("x", numberOrString)}),
      b.object({field("x", numberOrString, FieldVariance::ReadOnly)}),
      b.object({field("x", numberOrString, FieldVariance::WriteOnly)}),
      b.object({field("x", b.unionOf({dog, animal}))}),
      b.object({field("x", animal)}),
      // Tuples and arrays.
      b.tuple({number, string}),
      b.tuple({numberOrString}),
      b.tuple({b.unionOf({dog, animal})}),
      b.tuple({animal}),
      b.array(number),
      b.array(numberOrString),
      stringElems,
      litElems,
      // Classes, their constructors along a chain and across unrelated
      // classes, a class extending Array<number>.
      animal,
      dog,
      cat,
      unrelated,
      numArray,
      litArray,
      FlowTypeBuilder::ctor(animal),
      FlowTypeBuilder::ctor(dog),
      FlowTypeBuilder::ctor(cat),
      FlowTypeBuilder::ctor(unrelated),
      // The constructors of classes extending Array<number> and Array<"a">,
      // and of Array<number> itself.
      FlowTypeBuilder::ctor(numArray),
      FlowTypeBuilder::ctor(litArray),
      FlowTypeBuilder::ctor(b.array(number)),
      // Recursive types.
      selfFn,
      selfObj,
      selfArray,
      p,
      q,
      nextArray,
      tupleArray,
      selfArray2,
      tupleArray2,
      FlowTypeBuilder::ctor(selfArray),
      FlowTypeBuilder::ctor(selfArray2),
      copiesTuple,
      selfArrayTuple,
      selfArray2Tuple,
      fa,
      fd,
      fm,
      fy,
      ol,
      os,
      b.tuple({fa}),
      b.tuple({fd}),
      b.tuple({fm}),
      b.tuple({fy}),
      b.tuple({ol}),
      b.tuple({os}),
      expr,
      neg,
      notExpr,
      num,
      u,
      uArm,
      mixedArm,
      // Unions with related arms, empty, ?number and other leaves.
      b.unionOf({dog, animal}),
      b.unionOf({dog, cat}),
      numberOrString,
      b.unionOf({b.strLit("a"), b.strLit("b")}),
      b.unionOf({b.any(), number}),
      b.unionOf({b.empty(), number}),
      b.empty(),
      h.fc.createType(h.fc.createPopulatedNullable(number)),
      number,
      string,
      b.strLit("a"),
      b.numLit(1),
      // The integer types: subtypes of number, and unrelated to each other. A
      // literal needs a cast to flow into one, because the IR has only number
      // for it, so it must not in a read-only field.
      b.i32(),
      b.u32(),
      b.numLit(0),
      b.numLit(-1),
      b.unionOf({b.i32(), string}),
      b.unionOf({b.u32(), b.cptr()}),
      b.object({field("x", b.i32(), FieldVariance::ReadOnly)}),
      b.object({field("x", b.numLit(1), FieldVariance::ReadOnly)}),
      b.array(b.i32()),
      b.fn(b.i32(), {param(number)}),
      b.boolLit(true),
      b.boolLit(false),
      b.boolean(),
      b.cptr(),
      b.nativeFn(NativeCType::f64, {NativeCType::f64}),
      b.nativeFn(NativeCType::f64, {NativeCType::f64, NativeCType::f64}),
      b.any(),
      b.mixed(),
      voidTy,
      // No oracle.
      indexer,
      b.object({field("x", indexer)}),
      restAny,
      restMixed,
      // The oracle's witnesses.
      omittableTuple,
      optionalTuple,
      litArrayCtor,
      stringArrayCtor,
  };

  {
    SCOPED_TRACE("premises of the filters and witnesses");
    EXPECT_FALSE(h.oracleApplies(expr, num));
    EXPECT_FALSE(h.oracleApplies(u, mixedArm));
    EXPECT_FALSE(h.oracleApplies(b.array(number), indexer));
    EXPECT_FALSE(h.oracleApplies(restAny, restMixed));
    EXPECT_TRUE(h.oracleApplies(litArray, stringElems));
    // The IR merges what Flow tells apart in an invariant position.
    EXPECT_TRUE(h.irAnswer(omittableTuple, optionalTuple));
    EXPECT_FALSE(h.rawAnswer(omittableTuple, optionalTuple));
    EXPECT_TRUE(h.irAnswer(litElems, stringElems));
    EXPECT_FALSE(h.rawAnswer(litElems, stringElems));
    EXPECT_FALSE(h.rawAnswer(litArray, stringElems));
    EXPECT_TRUE(h.normAnswer(litArray, stringElems));
    // DS7: a class whose chain ends at array(string) is a subtype of it.
    EXPECT_TRUE(h.irAnswer(litArray, stringElems));
    // The recursive pairs: Fa flows into Fd only by coinduction, and the
    // tuples of recursive types that differ by a merge are equal only after
    // N.
    EXPECT_TRUE(h.rawAnswer(fa, fd));
    EXPECT_FALSE(h.rawAnswer(fd, fa));
    EXPECT_FALSE(h.rawAnswer(b.tuple({fm}), b.tuple({fy})));
    EXPECT_TRUE(h.normAnswer(b.tuple({fm}), b.tuple({fy})));
    EXPECT_FALSE(h.rawAnswer(b.tuple({ol}), b.tuple({os})));
    EXPECT_TRUE(h.normAnswer(b.tuple({ol}), b.tuple({os})));
    // Separately specialized recursive Arrays with equivalent elements: one
    // class after N (DS3).
    EXPECT_TRUE(h.irAnswer(selfArray, selfArray2));
    EXPECT_FALSE(h.rawAnswer(selfArray, selfArray2));
    EXPECT_TRUE(h.normAnswer(selfArray, selfArray2));
    EXPECT_TRUE(h.irAnswer(tupleArray2, tupleArray));
    EXPECT_FALSE(h.rawAnswer(tupleArray2, tupleArray));
    EXPECT_TRUE(h.normAnswer(tupleArray2, tupleArray));
    // Their constructors follow the merge: the constructor of a fresh copy of
    // A, normalized together with the copy, and as an Array element. The IR
    // relates them as their equivalent array keys (DS8).
    auto copyOfSelfArray = [&b]() {
      flow::Type *t = b.forward();
      b.define(t, b.array(t)->info);
      return t;
    };
    flow::Type *selfArrayCtor = FlowTypeBuilder::ctor(selfArray);
    flow::Type *copyCtor = FlowTypeBuilder::ctor(copyOfSelfArray());
    EXPECT_FALSE(h.rawAnswer(selfArrayCtor, copyCtor));
    EXPECT_TRUE(h.normAnswer(selfArrayCtor, copyCtor));
    EXPECT_TRUE(h.irAnswer(selfArrayCtor, copyCtor));
    flow::Type *ctorElems = b.array(selfArrayCtor);
    flow::Type *copyCtorElems =
        b.array(FlowTypeBuilder::ctor(copyOfSelfArray()));
    EXPECT_FALSE(h.rawAnswer(ctorElems, copyCtorElems));
    EXPECT_TRUE(h.normAnswer(ctorElems, copyCtorElems));
    EXPECT_TRUE(h.irAnswer(ctorElems, copyCtorElems));
    // And in an invariant position, where Flow compares with equals(), which
    // tells two constructor types apart by identity: the constructor of A
    // against that of a fresh copy normalized together with it, each in a
    // tuple.
    flow::Type *ctorTuple = b.tuple({selfArrayCtor});
    flow::Type *copyCtorTuple =
        b.tuple({FlowTypeBuilder::ctor(copyOfSelfArray())});
    EXPECT_TRUE(h.irAnswer(ctorTuple, copyCtorTuple));
    EXPECT_TRUE(h.normAnswer(ctorTuple, copyCtorTuple));
    EXPECT_FALSE(h.rawAnswer(ctorTuple, copyCtorTuple));
    EXPECT_FALSE(h.normAnswer(selfArray, tupleArray));
    // [A3 | A4] against [A] and [A2]: N renormalizes the union after it
    // unifies the copies.
    for (flow::Type *single : {selfArrayTuple, selfArray2Tuple}) {
      EXPECT_FALSE(h.rawAnswer(copiesTuple, single));
      EXPECT_FALSE(h.rawAnswer(single, copiesTuple));
      EXPECT_TRUE(h.irAnswer(copiesTuple, single));
      EXPECT_TRUE(h.irAnswer(single, copiesTuple));
      EXPECT_TRUE(h.normAnswer(copiesTuple, single));
      EXPECT_TRUE(h.normAnswer(single, copiesTuple));
    }
    // The constructor witness: both tuples lower to
    // tuple(classConstructor(array(string))), the constructors of the two
    // classes are distinct, and N makes them one.
    EXPECT_TRUE(h.irAnswer(litArrayCtor, stringArrayCtor));
    EXPECT_FALSE(h.rawAnswer(litArrayCtor, stringArrayCtor));
    EXPECT_TRUE(h.normAnswer(litArrayCtor, stringArrayCtor));
    // Class constructors are covariant in the class, in the IR as in Flow.
    EXPECT_TRUE(
        h.irAnswer(FlowTypeBuilder::ctor(dog), FlowTypeBuilder::ctor(animal)));
    EXPECT_FALSE(
        h.irAnswer(FlowTypeBuilder::ctor(animal), FlowTypeBuilder::ctor(dog)));
    // The constructor of a class extending Array<number> is under the
    // constructor of Array<number>, the end of its superclass chain, in both.
    flow::Type *numArrayCtor = FlowTypeBuilder::ctor(numArray);
    flow::Type *arrayNumCtor = FlowTypeBuilder::ctor(b.array(number));
    EXPECT_TRUE(h.irAnswer(numArrayCtor, arrayNumCtor));
    EXPECT_TRUE(h.rawAnswer(numArrayCtor, arrayNumCtor));
    EXPECT_FALSE(h.irAnswer(arrayNumCtor, numArrayCtor));
    EXPECT_FALSE(h.rawAnswer(arrayNumCtor, numArrayCtor));
  }

  for (flow::Type *a : types) {
    for (flow::Type *other : types)
      h.checkPair(a, other);
  }
  EXPECT_NE(h.irTrue, 0u);
  EXPECT_NE(h.irFalse, 0u);
  // Monotonicity: every ordered pair of the 119 types, the 8 without an
  // oracle included: Expr, Neg, Not, U, {+n: U}, the indexer object, the
  // object holding it and the signature with a rest parameter of type any.
  EXPECT_EQ(h.monotonicityChecks, 119u * 119u);
  // Soundness and equality: every ordered pair of the other 111 types, which
  // contain no indexer object, rest parameter that is not an array or union
  // with looping arms.
  EXPECT_EQ(h.irTrue + h.irFalse, 111u * 111u);
  EXPECT_EQ(h.equalityChecks, 111u * 111u);
}

TEST(DeepSubtypeDifferentialTest, RandomPairs) {
  constexpr unsigned kNumSeeds = 20;
  constexpr unsigned kPairsPerSeed = 200;
  constexpr unsigned kMaxDepth = 3;
  unsigned equalityChecks = 0;
  unsigned arraysUnified = 0;
  for (unsigned seed = 1; seed <= kNumSeeds; ++seed) {
    SCOPED_TRACE("seed " + std::to_string(seed));
    DifferentialHarness h;
    RandomFlowTypes gen{h.fc, h.builder, seed};
    for (unsigned i = 0; i < kPairsPerSeed; ++i) {
      flow::Type *a = gen.gen(kMaxDepth);
      flow::Type *b = i % 2 == 0 ? gen.widen(a) : gen.gen(kMaxDepth);
      h.checkPair(a, b);
      h.checkPair(b, a);
    }
    EXPECT_NE(h.irTrue, 0u);
    EXPECT_NE(h.irFalse, 0u);
    // Monotonicity is checked on every pair.
    EXPECT_EQ(h.monotonicityChecks, kPairsPerSeed * 2);
    // Most pairs have an oracle: only rare leaves exclude a pair.
    EXPECT_GE(h.irTrue + h.irFalse, kPairsPerSeed * 2 * 8 / 10);
    // Every seed checks some pairs for equality.
    EXPECT_GE(h.equalityChecks, kPairsPerSeed * 2 / 10);
    equalityChecks += h.equalityChecks;
    arraysUnified += h.arraysUnified();
  }
  // Equality covers every pair with an oracle, exact objects with read-only
  // and write-only fields included: about 7400 checks over the seeds. With
  // those objects out, as before the IR had field variance, the sum is about
  // 3100, while every seed still passes its own floor.
  EXPECT_GE(equalityChecks, 6500u);
  // The derived copies of recursive Arrays (and of their constructors) are
  // separately specialized classes that N unifies with the originals (DS3).
  EXPECT_GE(arraysUnified, 100u);
}

} // namespace
