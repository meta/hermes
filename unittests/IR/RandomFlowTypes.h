/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_UNITTESTS_IR_RANDOMFLOWTYPES_H
#define HERMES_UNITTESTS_IR_RANDOMFLOWTYPES_H

#include "hermes/Sema/FlowRelation.h"

#include "FlowTypeBuilder.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/Casting.h"

#include <random>
#include <utility>

namespace hermes {
namespace unittest {

/// Generates random Flow types from a fixed seed, and related pairs: a type
/// and one derived from it by widening its covariant and narrowing its
/// contravariant parts, so that it flows into the derived type, but for an
/// occasional arity change. Some types are recursive: a forward type whose
/// definition refers to it through function, tuple, exact-object and array
/// parts, never through a union arm, so no union has looping arms. A
/// recursive Array specialization is sometimes generated as its class
/// constructor type.
///
/// In invariant positions the derived type differs from the original by the
/// merges the IR applies (DS3): a literal for its base kind, 'any' for
/// 'mixed', the optional flag of an omittable parameter, the return type of
/// an async function, an 'empty' arm. It may also gain a union arm derived by
/// narrowing another arm, which the oracle's normalization and the IR both
/// absorb, unless it carries an arity change, which neither absorbs. So a
/// derived type in an invariant position lowers to the same IR type only in
/// the common case; when it does not, the pair is unrelated. An Array
/// specialization whose element refers back to it is derived as a separately
/// built copy: another class in Flow, equivalent in the IR, which the
/// oracle's normalization unifies with the original (DS3).
class RandomFlowTypes {
 public:
  /// Generate types in \p fc with \p b from \p seed.
  RandomFlowTypes(flow::FlowContext &fc, FlowTypeBuilder &b, unsigned seed);

  /// \return a random type with at most \p depth nested type constructors.
  flow::Type *gen(unsigned depth);
  /// \return a type that \p t flows into without a cast, but for an occasional
  ///   added parameter (an arity change, which needs a cast) and for a
  ///   recursive Array specialization in \p t, whose derived copy is another
  ///   class in Flow: \p t flows into the result only after the oracle's
  ///   normalization unifies the two (DS3).
  flow::Type *widen(flow::Type *t) {
    return derive(t, Dir::Widen);
  }

 private:
  /// How a derived type relates to its origin.
  enum class Dir {
    /// The origin flows into it.
    Widen,
    /// It flows into the origin.
    Narrow,
    /// It differs from the origin at most by merges (an invariant position).
    Same,
  };

  /// The context of the types.
  flow::FlowContext &fc_;
  /// Builds the types.
  FlowTypeBuilder &b_;
  /// Decides which parameters are omittable and which classes are related.
  flow::FlowRelation rel_;
  /// The engine's output sequence is fixed by the standard, unlike the
  /// standard distributions'.
  std::mt19937 rng_;
  /// A class hierarchy: Dog and Cat extend Animal, NumArray extends
  /// Array<number>, and RecArray extends the recursive
  /// TT = Array<[TT, number]>. Dog has an explicit constructor.
  flow::Type *animal_;
  flow::Type *dog_;
  flow::Type *cat_;
  flow::Type *numArray_;
  flow::Type *recArray_;
  /// TT, the superclass of RecArray.
  flow::Type *recArrayBase_;

  /// The forward type of the recursive type being generated, or null.
  flow::Type *self_ = nullptr;
  /// How many union arms enclose the type being generated. A union arm never
  /// refers to self_, so no union has looping arms.
  unsigned unionDepth_ = 0;
  /// The derivations in progress, by origin and direction: null until a
  /// recursive origin reaches itself, then the forward type of the result.
  llvh::DenseMap<std::pair<const flow::TypeInfo *, unsigned>, flow::Type *>
      deriving_{};

  /// \return a random number in [0, n).
  unsigned pick(unsigned n) {
    return rng_() % n;
  }
  /// \return a random element of \p types.
  flow::Type *pickOf(llvh::ArrayRef<flow::Type *> types) {
    return types[pick(types.size())];
  }
  /// \return the canonical union of \p arms, or the single type they collapse
  ///   to.
  flow::Type *unionOrArm(llvh::ArrayRef<flow::Type *> arms) {
    return fc_.createType(fc_.maybeCreateUnion(arms));
  }
  /// \return the direction of a contravariant part of a type derived in
  ///   direction \p dir.
  static Dir flip(Dir dir) {
    return dir == Dir::Widen ? Dir::Narrow
        : dir == Dir::Narrow ? Dir::Widen
                             : Dir::Same;
  }

  /// \return a random type without parts: a primitive, a literal, a class, a
  ///   class constructor or an untyped function, the recursive type being
  ///   generated, and rarely an indexer object or a native function.
  flow::Type *leaf();
  /// \return a random recursive type: a forward type defined by a function,
  ///   tuple, exact object or array with at most \p depth nested type
  ///   constructors that refers to it; for an array, sometimes its class
  ///   constructor type instead.
  flow::Type *genRecursive(unsigned depth);
  /// \return a random function, tuple, exact object or array with at most
  ///   \p depth nested type constructors.
  flow::Type *genStructural(unsigned depth);
  /// \return a random union of types with at most \p depth nested type
  ///   constructors.
  flow::Type *genUnion(unsigned depth);
  /// \return a random typed function type whose parts have at most \p depth
  ///   nested type constructors.
  flow::Type *genFunction(unsigned depth);
  /// \return a random exact object type whose fields have at most \p depth
  ///   nested type constructors.
  flow::Type *genObject(unsigned depth);

  /// \return a type related to \p t as \p dir says. A recursive \p t gives a
  ///   recursive result. Each of the helpers below does it for one kind of
  ///   \p t.
  flow::Type *derive(flow::Type *t, Dir dir);
  flow::Type *deriveKind(flow::Type *t, Dir dir);
  flow::Type *deriveLeaf(flow::Type *t, Dir dir);
  flow::Type *widenLeaf(flow::Type *t);
  flow::Type *narrowLeaf(flow::Type *t);
  flow::Type *deriveClass(flow::Type *t, Dir dir);
  /// \return the Array specialization \p t with its element type derived in
  ///   direction \p elemDir. If the element type refers back to \p t, the
  ///   result is a separately built copy, another class in Flow.
  flow::Type *deriveArray(flow::Type *t, Dir elemDir);
  flow::Type *deriveUnion(flow::UnionType *ut, Dir dir);
  flow::Type *deriveObject(flow::Type *t, Dir dir);
  flow::Type *deriveFunction(flow::TypedFunctionType *ft, Dir dir);
};

inline RandomFlowTypes::RandomFlowTypes(
    flow::FlowContext &fc,
    FlowTypeBuilder &b,
    unsigned seed)
    : fc_(fc), b_(b), rel_(fc), rng_(seed) {
  animal_ = b_.cls(b_.ident("Animal"), nullptr);
  dog_ = b_.clsWithCtor(
      b_.ident("Dog"), animal_, {FlowTypeBuilder::param(b_.number())});
  cat_ = b_.cls(b_.ident("Cat"), animal_);
  numArray_ = b_.cls(b_.ident("NumArray"), b_.array(b_.number()));
  recArrayBase_ = b_.forward();
  b_.define(
      recArrayBase_, b_.array(b_.tuple({recArrayBase_, b_.number()}))->info);
  recArray_ = b_.cls(b_.ident("RecArray"), recArrayBase_);
}

inline flow::Type *RandomFlowTypes::leaf() {
  if (self_ && unionDepth_ == 0 && pick(3) == 0)
    return self_;
  switch (pick(24)) {
    case 0:
    case 1:
      return b_.number();
    case 2:
      return b_.boolLit(pick(2));
    case 3:
    case 4:
      return b_.string();
    case 5:
      return b_.boolean();
    case 6:
      return b_.voidTy();
    case 7:
      return b_.nullTy();
    case 8:
      return b_.any();
    case 9:
      return b_.mixed();
    case 10:
      return b_.empty();
    case 11:
      return b_.strLit(pick(2) ? "a" : "b");
    case 12:
      return b_.numLit(1);
    case 13:
      return b_.cptr();
    case 14:
      return animal_;
    case 15:
      return dog_;
    case 16:
      return cat_;
    case 17:
      return numArray_;
    case 18:
      return recArray_;
    case 19:
      return b_.untypedFn(false, false);
    case 20:
      return FlowTypeBuilder::ctor(pickOf(
          {animal_, dog_, cat_, numArray_, recArray_, b_.array(b_.number())}));
    case 21:
      return b_.i32();
    case 22:
      return b_.u32();
    default:
      switch (pick(16)) {
        case 0:
          return b_.objectWithIndexer(b_.string(), b_.number());
        case 1:
          return b_.nativeFn(NativeCType::f64, {NativeCType::f64});
        default:
          return b_.number();
      }
  }
}

inline flow::Type *RandomFlowTypes::gen(unsigned depth) {
  if (depth == 0)
    return leaf();
  switch (pick(10)) {
    case 0:
    case 1:
      return leaf();
    case 2:
    case 3:
      // A recursive type is no union arm: Flow would classify it as looping.
      return self_ || unionDepth_ ? genStructural(depth) : genRecursive(depth);
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
      return genStructural(depth);
    default:
      return genUnion(depth - 1);
  }
}

inline flow::Type *RandomFlowTypes::genRecursive(unsigned depth) {
  flow::Type *self = b_.forward();
  self_ = self;
  flow::Type *body = genStructural(depth);
  self_ = nullptr;
  b_.define(self, body->info);
  if (fc_.isArrayClassType(self) && pick(3) == 0)
    return FlowTypeBuilder::ctor(self);
  return self;
}

inline flow::Type *RandomFlowTypes::genStructural(unsigned depth) {
  switch (pick(6)) {
    case 0:
    case 1:
      return genFunction(depth - 1);
    case 2: {
      llvh::SmallVector<flow::Type *, 2> elems{gen(depth - 1)};
      if (pick(2))
        elems.push_back(gen(depth - 1));
      return b_.tuple(elems);
    }
    case 3:
    case 4:
      return genObject(depth - 1);
    default:
      return b_.array(gen(depth - 1));
  }
}

inline flow::Type *RandomFlowTypes::genUnion(unsigned depth) {
  ++unionDepth_;
  llvh::SmallVector<flow::Type *, 3> arms{gen(depth), gen(depth)};
  if (pick(2))
    arms.push_back(gen(depth));
  --unionDepth_;
  return unionOrArm(arms);
}

inline flow::Type *RandomFlowTypes::genFunction(unsigned depth) {
  llvh::SmallVector<flow::TypedFunctionType::Param, 3> params{};
  for (unsigned i = 0, e = pick(3); i < e; ++i) {
    flow::Type *paramTy = gen(depth);
    params.push_back(FlowTypeBuilder::param(paramTy, pick(4) == 0));
  }
  if (pick(6) == 0)
    params.push_back(FlowTypeBuilder::restParam(b_.array(gen(depth))));
  else if (pick(20) == 0)
    params.push_back(FlowTypeBuilder::restParam(b_.any()));
  flow::Type *thisTy = pick(6) == 0 ? pickOf({animal_, dog_}) : nullptr;
  bool isAsync = pick(10) == 0;
  bool isGenerator = pick(20) == 0;
  return b_.fn(gen(depth), params, thisTy, isAsync, isGenerator);
}

inline flow::Type *RandomFlowTypes::genObject(unsigned depth) {
  static const char *const kNames[] = {"a", "b", "c"};
  llvh::SmallVector<flow::ExactObjectType::Field, 3> fields{};
  for (const char *name : kNames) {
    if (pick(2)) {
      flow::Type *fieldTy = gen(depth);
      fields.emplace_back(
          b_.ident(name), fieldTy, static_cast<flow::FieldVariance>(pick(3)));
    }
  }
  return b_.object(fields);
}

inline flow::Type *RandomFlowTypes::derive(flow::Type *t, Dir dir) {
  std::pair<const flow::TypeInfo *, unsigned> key{
      t->info, static_cast<unsigned>(dir)};
  auto [it, inserted] = deriving_.try_emplace(key, nullptr);
  if (!inserted) {
    // A recursive origin reached itself: refer to the result being built.
    if (!it->second)
      it->second = b_.forward();
    return it->second;
  }
  flow::Type *result = deriveKind(t, dir);
  flow::Type *fwd = deriving_.lookup(key);
  deriving_.erase(key);
  if (!fwd)
    return result;
  b_.define(fwd, result->info);
  return fwd;
}

inline flow::Type *RandomFlowTypes::deriveKind(flow::Type *t, Dir dir) {
  flow::TypeInfo *info = t->info;
  if (auto *ut = llvh::dyn_cast<flow::UnionType>(info))
    return deriveUnion(ut, dir);
  if (auto *tt = llvh::dyn_cast<flow::TupleType>(info)) {
    llvh::SmallVector<flow::Type *, 2> elems{};
    for (flow::Type *elem : tt->getTypes())
      elems.push_back(derive(elem, Dir::Same));
    return b_.tuple(elems);
  }
  if (llvh::isa<flow::ExactObjectType>(info))
    return deriveObject(t, dir);
  if (auto *ft = llvh::dyn_cast<flow::TypedFunctionType>(info))
    return deriveFunction(ft, dir);
  if (llvh::isa<flow::ClassType>(info))
    return deriveClass(t, dir);
  // Class constructors relate as their classes do.
  if (auto *cc = llvh::dyn_cast<flow::ClassConstructorType>(info))
    return FlowTypeBuilder::ctor(deriveClass(cc->getClassType(), dir));
  return deriveLeaf(t, dir);
}

inline flow::Type *RandomFlowTypes::deriveLeaf(flow::Type *t, Dir dir) {
  switch (dir) {
    case Dir::Widen:
      return widenLeaf(t);
    case Dir::Narrow:
      return narrowLeaf(t);
    case Dir::Same:
      break;
  }
  flow::Type *same = t;
  switch (flow::widenLiteralKind(t->info->getKind())) {
    case flow::TypeKind::Any:
    case flow::TypeKind::Mixed:
      same = pickOf({b_.any(), b_.mixed()});
      break;
    case flow::TypeKind::String:
      same = pickOf({b_.string(), b_.strLit("a"), b_.strLit("b")});
      break;
    case flow::TypeKind::Number:
    case flow::TypeKind::CPtr:
      same = pickOf({b_.number(), b_.numLit(1), b_.cptr()});
      break;
    case flow::TypeKind::Boolean:
      same = pickOf({b_.boolean(), b_.boolLit(true), b_.boolLit(false)});
      break;
    default:
      break;
  }
  return pick(5) == 0 ? unionOrArm({same, b_.empty()}) : same;
}

inline flow::Type *RandomFlowTypes::widenLeaf(flow::Type *t) {
  switch (t->info->getKind()) {
    case flow::TypeKind::Any:
    case flow::TypeKind::Mixed:
      return pickOf({b_.any(), b_.mixed()});
    case flow::TypeKind::Empty:
      return gen(1);
    case flow::TypeKind::Number:
      return pickOf(
          {t,
           unionOrArm({t, b_.string()}),
           unionOrArm({t, b_.voidTy()}),
           b_.mixed()});
    case flow::TypeKind::String:
      return pickOf({t, unionOrArm({t, b_.nullTy()}), b_.mixed()});
    case flow::TypeKind::Boolean:
      return pickOf({t, unionOrArm({t, b_.number()})});
    case flow::TypeKind::Void:
    case flow::TypeKind::Null:
      return pickOf(
          {t, fc_.createType(fc_.createPopulatedNullable(b_.number()))});
    case flow::TypeKind::StringLiteral:
      return pickOf({t, b_.string(), unionOrArm({t, b_.strLit("c")})});
    case flow::TypeKind::NumberLiteral:
      return pickOf({t, b_.number()});
    case flow::TypeKind::Int32:
    case flow::TypeKind::UInt32:
      return pickOf({t, b_.number(), unionOrArm({t, b_.string()}), b_.mixed()});
    case flow::TypeKind::BooleanLiteral:
      return pickOf({t, b_.boolean()});
    default:
      return pickOf({t, b_.mixed()});
  }
}

inline flow::Type *RandomFlowTypes::narrowLeaf(flow::Type *t) {
  switch (t->info->getKind()) {
    case flow::TypeKind::Any:
    case flow::TypeKind::Mixed:
      return gen(1);
    case flow::TypeKind::Number:
      return pickOf({t, b_.numLit(1), b_.i32(), b_.u32(), b_.empty()});
    case flow::TypeKind::String:
      return pickOf({t, b_.strLit("a")});
    case flow::TypeKind::Boolean:
      return pickOf({t, b_.boolLit(true)});
    case flow::TypeKind::Void:
      return pickOf({t, b_.empty()});
    default:
      return t;
  }
}

inline flow::Type *RandomFlowTypes::deriveClass(flow::Type *t, Dir dir) {
  auto *ct = llvh::cast<flow::ClassType>(t->info);
  if (fc_.isArrayClassType(ct))
    return deriveArray(t, Dir::Same);
  if (dir == Dir::Same)
    return t;
  llvh::SmallVector<flow::Type *, 4> related{};
  for (flow::Type *c : {animal_, dog_, cat_, numArray_, recArray_}) {
    bool flowsIn = dir == Dir::Widen ? rel_.canAFlowIntoB(t, c).canFlow
                                     : rel_.canAFlowIntoB(c, t).canFlow;
    if (flowsIn)
      related.push_back(c);
  }
  // A class flows into the Array specialization it extends. The recursive
  // TT is derived as a separately built copy, another class in Flow and an
  // equivalent array in the IR (DS7), which the oracle's normalization
  // unifies with TT (DS3).
  if (t == numArray_ && dir == Dir::Widen)
    related.push_back(b_.array(b_.number()));
  if (t == recArray_ && dir == Dir::Widen)
    related.push_back(deriveArray(recArrayBase_, Dir::Same));
  return related.empty() ? t : pickOf(related);
}

inline flow::Type *RandomFlowTypes::deriveArray(flow::Type *t, Dir elemDir) {
  return b_.array(derive(fc_.getArrayElementType(t), elemDir));
}

inline flow::Type *RandomFlowTypes::deriveUnion(flow::UnionType *ut, Dir dir) {
  ++unionDepth_;
  llvh::SmallVector<flow::Type *, 4> arms{};
  for (flow::Type *arm : ut->getTypes()) {
    // A narrower union may leave arms out, but keeps at least the first.
    if (dir == Dir::Narrow && !arms.empty() && pick(2))
      continue;
    arms.push_back(derive(arm, dir));
  }
  if (dir == Dir::Widen && pick(2))
    arms.push_back(gen(1));
  if (dir == Dir::Same && pick(3) == 0)
    arms.push_back(derive(pickOf(ut->getTypes()), Dir::Narrow));
  --unionDepth_;
  return unionOrArm(arms);
}

inline flow::Type *RandomFlowTypes::deriveObject(flow::Type *t, Dir dir) {
  using flow::FieldVariance;
  auto *ot = llvh::cast<flow::ExactObjectType>(t->info);
  if (ot->hasIndexer())
    return t;
  llvh::SmallVector<flow::ExactObjectType::Field, 3> fields{};
  for (const flow::ExactObjectType::Field &f : ot->getFields()) {
    FieldVariance v = f.variance;
    if (dir == Dir::Widen && v == FieldVariance::None) {
      // An invariant field flows into a field of any variance.
      v = static_cast<FieldVariance>(pick(3));
    } else if (dir == Dir::Narrow && v != FieldVariance::None && pick(2)) {
      // An invariant field flows into a field of any variance.
      v = FieldVariance::None;
    }
    // A read-only field is covariant and a write-only one contravariant, in
    // the variance of the destination.
    FieldVariance dest = dir == Dir::Widen ? v : f.variance;
    Dir fieldDir = dest == FieldVariance::None ? Dir::Same
        : dest == FieldVariance::ReadOnly      ? dir
                                               : flip(dir);
    fields.emplace_back(f.name, derive(f.type, fieldDir), v);
  }
  return b_.object(fields);
}

inline flow::Type *RandomFlowTypes::deriveFunction(
    flow::TypedFunctionType *ft,
    Dir dir) {
  llvh::SmallVector<flow::TypedFunctionType::Param, 4> params{};
  for (const flow::TypedFunctionType::Param &p : ft->getParams()) {
    if (p.rest) {
      flow::Type *restTy = fc_.isArrayClassType(p.type)
          ? deriveArray(p.type, flip(dir))
          : p.type;
      params.push_back(FlowTypeBuilder::restParam(restTy));
      continue;
    }
    bool omittable = rel_.isParamOmittable(p);
    // A caller of the destination may leave out an argument only where the
    // source accepts it, and the IR keeps the flag of a parameter that is
    // not omittable.
    bool optional = dir == Dir::Widen ? omittable && pick(2)
        : dir == Dir::Narrow          ? omittable || pick(2)
                                      : (omittable ? pick(2) != 0 : p.optional);
    params.push_back(
        FlowTypeBuilder::param(derive(p.type, flip(dir)), optional));
  }
  if (dir != Dir::Same && pick(10) == 0) {
    // An arity change, which needs a cast in either direction. A rest
    // parameter stays last.
    bool hasRest = !params.empty() && params.back().rest;
    params.insert(
        params.end() - (hasRest ? 1 : 0),
        FlowTypeBuilder::param(b_.number(), true));
  }

  flow::Type *thisTy = ft->getThisParam();
  if (thisTy)
    thisTy = derive(thisTy, flip(dir));
  // A function without 'this' flows into one with 'this'.
  if (dir == Dir::Widen && !thisTy && pick(5) == 0)
    thisTy = pickOf({animal_, dog_});
  else if (dir == Dir::Narrow && thisTy && pick(5) == 0)
    thisTy = nullptr;

  // The IR types the call of an async function or a generator 'object'.
  flow::Type *ret = dir == Dir::Same && ft->callWrapsReturnType()
      ? gen(1)
      : derive(ft->getReturnType(), dir);
  return b_.fn(ret, params, thisTy, ft->isAsync(), ft->isGenerator());
}

} // namespace unittest
} // namespace hermes

#endif // HERMES_UNITTESTS_IR_RANDOMFLOWTYPES_H
