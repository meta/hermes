/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_UNITTESTS_IR_FLOWTYPEBUILDER_H
#define HERMES_UNITTESTS_IR_FLOWTYPEBUILDER_H

#include "hermes/Sema/FlowContext.h"
#include "hermes/Support/StringTable.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SetVector.h"
#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/Support/Casting.h"

#include <cassert>
#include <utility>

namespace hermes {
namespace unittest {

/// Append to \p out the types that \p info is built from: the parts of a
/// structural type, the element type of an Array specialization, the
/// superclass of a class and the class of a class constructor.
inline void appendFlowTypeParts(
    const flow::FlowContext &fc,
    const flow::TypeInfo *info,
    llvh::SmallVectorImpl<flow::Type *> &out);

/// \return whether \p root, or a type it is built from (appendFlowTypeParts),
///   satisfies \p pred. A forward type that is not defined yet is passed to
///   \p pred and has no parts.
inline bool containsFlowType(
    const flow::FlowContext &fc,
    flow::Type *root,
    llvh::function_ref<bool(const flow::Type *)> pred);

/// Builds Flow types in a FlowContext without parsing or checking a program,
/// so that a unit test can drive the Flow-to-IR lowering directly.
class FlowTypeBuilder {
  /// The context that owns every type built here.
  flow::FlowContext &fc_;
  /// Storage for the strings of the identifiers built here.
  BumpPtrAllocator alloc_{};
  /// Uniques the identifiers built here.
  StringTable strTab_{alloc_};
  /// The stand-in Decl of the generic builtin Array class. FlowContext only
  /// compares its address.
  sema::Decl arrayDecl_;
  /// The Array specializations built so far, with their element types.
  llvh::SmallVector<std::pair<flow::Type *, flow::Type *>, 4> arrays_{};
  /// The unions whose looping arms could not be compared or checked yet,
  /// because they reach a forward type that is not defined (unionOf()).
  llvh::SmallVector<flow::UnionType *, 2> pendingUnions_{};
  /// Provides the signatures of native function types.
  NativeContext nativeContext_{NativeSettings{}};

 public:
  /// Install a stand-in generic Array Decl in \p fc, so that array() builds
  /// types \p fc recognizes as arrays. The Decl lives in this builder, so
  /// \p fc recognizes them only while the builder lives.
  explicit FlowTypeBuilder(flow::FlowContext &fc);

  /// \return the identifier named \p name.
  Identifier ident(llvh::StringRef name) {
    return strTab_.getIdentifier(name);
  }

  /// \return the 'number' singleton.
  flow::Type *number() const {
    return fc_.getNumber();
  }
  /// \return the 'i32' singleton.
  flow::Type *i32() const {
    return fc_.getInt32();
  }
  /// \return the 'u32' singleton.
  flow::Type *u32() const {
    return fc_.getUInt32();
  }
  /// \return the 'string' singleton.
  flow::Type *string() const {
    return fc_.getString();
  }
  /// \return the 'boolean' singleton.
  flow::Type *boolean() const {
    return fc_.getBoolean();
  }
  /// \return the 'void' singleton.
  flow::Type *voidTy() const {
    return fc_.getVoid();
  }
  /// \return the 'null' singleton.
  flow::Type *nullTy() const {
    return fc_.getNull();
  }
  /// \return the 'any' singleton.
  flow::Type *any() const {
    return fc_.getAny();
  }
  /// \return the 'mixed' singleton.
  flow::Type *mixed() const {
    return fc_.getMixed();
  }
  /// \return the 'empty' singleton.
  flow::Type *empty() const {
    return fc_.getEmpty();
  }
  /// \return the 'symbol' singleton.
  flow::Type *symbol() const {
    return fc_.getSymbol();
  }
  /// \return the 'c_ptr' singleton.
  flow::Type *cptr() const {
    return fc_.getCPtr();
  }

  /// \return the string literal type \p value.
  flow::Type *strLit(llvh::StringRef value) {
    return fc_.createType(fc_.createStringLiteral(strTab_.getString(value)));
  }
  /// \return the number literal type \p value.
  flow::Type *numLit(double value) {
    return fc_.createType(fc_.createNumberLiteral(value));
  }
  /// \return the boolean literal type \p value.
  flow::Type *boolLit(bool value) {
    return fc_.createType(fc_.createBooleanLiteral(value));
  }

  /// \return a type with no TypeInfo yet, to be referenced by the types it
  ///   will contain and then completed with define().
  flow::Type *forward() {
    return fc_.createType();
  }

  /// Complete the forward type \p fwd with \p info.
  void define(flow::Type *fwd, flow::TypeInfo *info);

  /// \return the typed function type `(params) => ret`, with the 'this'
  ///   parameter \p thisTy if it is not null.
  flow::Type *fn(
      flow::Type *ret,
      llvh::ArrayRef<flow::TypedFunctionType::Param> params,
      flow::Type *thisTy = nullptr,
      bool isAsync = false,
      bool isGenerator = false) {
    return fc_.createType(
        fc_.createFunction(ret, thisTy, params, isAsync, isGenerator));
  }

  /// \return an unnamed parameter of type \p t.
  static flow::TypedFunctionType::Param
  param(flow::Type *t, bool optional = false, bool rest = false) {
    return flow::TypedFunctionType::Param{Identifier{}, t, optional, rest};
  }
  /// \return an unnamed rest parameter of type \p t: an Array
  ///   specialization, or another type such as 'any', which the checker gives
  ///   a rest parameter that is a pattern or has no array constraint (DS3).
  static flow::TypedFunctionType::Param restParam(flow::Type *t) {
    return param(t, false, true);
  }

  /// \return an untyped function type.
  flow::Type *untypedFn(bool isAsync, bool isGenerator) {
    return fc_.createType(fc_.createUntypedFunction(isAsync, isGenerator));
  }
  /// \return the type of a native function with the C signature \p result
  ///   (\p params), whose JS parameters and result are 'number' (the result
  ///   'void' for c_void).
  flow::Type *nativeFn(NativeCType result, llvh::ArrayRef<NativeCType> params);

  /// \return the canonical union of the arms \p nonLooping and \p looping.
  ///   An arm that is a union contributes its own non-looping and looping
  ///   arms; a looping arm may be a forward type that is not defined yet,
  ///   and is kept as an arm (a non-looping arm must be defined). The
  ///   non-looping arms are sorted and uniqued here. The looping arms, which
  ///   refer back to the union, are kept in order without repeats: a repeated
  ///   Type is dropped at once, and a looping arm Flow-equal to a later one
  ///   (UnionType::uniqueLoopingTypesSlow) as soon as no looping arm reaches
  ///   a forward type that is not defined: here, or in the define() that
  ///   completes the last of them. At least two arms must remain.
  ///   The partition must be the one UnionType::canonicalizeTypes chooses:
  ///   this asserts that no non-looping arm, flattened, reaches a cycle or a
  ///   forward type that is not defined, and that every looping arm reaches
  ///   a cycle, checked when the repeats are dropped.
  flow::Type *unionOf(
      llvh::ArrayRef<flow::Type *> nonLooping,
      llvh::ArrayRef<flow::Type *> looping = {});

  /// \return the Array specialization whose element type is \p elem. Like the
  ///   checker, return the same specialization for element types that Flow
  ///   considers equal. An element type that reaches a forward type that is
  ///   not defined yet matches only itself. The specialization is initialized
  ///   empty, with no fields, constructor type or superclass, so the ClassType
  ///   accessors, which assert that it is initialized, can be called; only its
  ///   element type (FlowContext::getArrayElementType) and its class
  ///   constructor type (ctor()) are meaningful.
  flow::Type *array(flow::Type *elem);
  /// \return a new Array specialization whose element type is \p elem,
  ///   initialized like those of array(), without the search of array(),
  ///   which costs time linear in the specializations built so far and in
  ///   their element types. array() does not return it.
  /// \pre No specialization whose element type Flow considers equal to
  ///   \p elem exists, or is built later with array().
  flow::Type *newArray(flow::Type *elem);

  /// \return an initialized class named \p name that extends \p super (null
  ///   for none), with no fields and no explicit constructor.
  flow::Type *cls(Identifier name, flow::Type *super) {
    return initClass(fc_.createType(fc_.createClass(name)), {}, nullptr, super);
  }
  /// \return an initialized class named \p name that extends \p super (null
  ///   for none), with no explicit constructor and the data fields \p fields
  ///   (name and type), in layout slots 0 to fields.size() - 1, so \p super
  ///   must have no layout slots.
  flow::Type *clsWithFields(
      Identifier name,
      llvh::ArrayRef<std::pair<Identifier, flow::Type *>> fields,
      flow::Type *super = nullptr);
  /// \return like cls(), with the explicit constructor that the checker builds
  ///   for `constructor(ctorParams)`: `(this: <the class>, ctorParams) =>
  ///   void`.
  flow::Type *clsWithCtor(
      Identifier name,
      flow::Type *super,
      llvh::ArrayRef<flow::TypedFunctionType::Param> ctorParams);
  /// \return the type of the class value of the class \p cls, built with it.
  ///   Like the checker, each class has one, which Flow compares by identity.
  static flow::Type *ctor(flow::Type *cls) {
    return llvh::cast<flow::ClassType>(cls->info)->getClassConsType();
  }

  /// \return the tuple type of \p elems.
  flow::Type *tuple(llvh::ArrayRef<flow::Type *> elems) {
    return fc_.createType(fc_.createTuple(elems));
  }

  /// \return the exact object type of \p fields, without an indexer.
  flow::Type *object(llvh::ArrayRef<flow::ExactObjectType::Field> fields) {
    return fc_.createType(fc_.createExactObject(fields));
  }
  /// \return the exact object type `{[key]: value}`, with \p variance.
  flow::Type *objectWithIndexer(
      flow::Type *key,
      flow::Type *value,
      flow::FieldVariance variance = flow::FieldVariance::None) {
    return fc_.createType(fc_.createExactObject(
        {}, flow::ExactObjectType::Indexer{key, value, variance}));
  }

 private:
  /// \return whether \p t reaches a forward type that is not defined yet,
  ///   which TypeInfo::equals cannot compare.
  bool reachesUndefined(flow::Type *t) const {
    return containsFlowType(
        fc_, t, [](const flow::Type *part) { return !part->info; });
  }
  /// Remove the repeated looping arms of the pending unions whose looping
  /// arms reach only defined types, and assert that each of those arms
  /// reaches a cycle.
  void uniquePendingUnions();

  /// Initialize the new class \p classTy with the fields \p fields, each
  /// in a layout slot of its own, the constructor type \p constructorType
  /// (null for none), the superclass \p super (null for none) and a class
  /// constructor type of its own.
  /// \return \p classTy.
  flow::Type *initClass(
      flow::Type *classTy,
      llvh::ArrayRef<flow::ClassType::Field> fields,
      flow::Type *constructorType,
      flow::Type *super);
};

inline FlowTypeBuilder::FlowTypeBuilder(flow::FlowContext &fc)
    : fc_(fc),
      arrayDecl_(
          strTab_.getIdentifier("Array"),
          sema::Decl::Kind::Class,
          nullptr) {
  fc_.setArrayGenericClassDecl(&arrayDecl_);
}

inline void appendFlowTypeParts(
    const flow::FlowContext &fc,
    const flow::TypeInfo *info,
    llvh::SmallVectorImpl<flow::Type *> &out) {
  if (auto *ut = llvh::dyn_cast<flow::UnionType>(info)) {
    out.append(ut->getTypes().begin(), ut->getTypes().end());
  } else if (auto *tt = llvh::dyn_cast<flow::TupleType>(info)) {
    out.append(tt->getTypes().begin(), tt->getTypes().end());
  } else if (auto *ot = llvh::dyn_cast<flow::ExactObjectType>(info)) {
    for (const flow::ExactObjectType::Field &f : ot->getFields())
      out.push_back(f.type);
    if (const auto &ix = ot->getIndexer()) {
      out.push_back(ix->keyType);
      out.push_back(ix->valueType);
    }
  } else if (auto *ft = llvh::dyn_cast<flow::TypedFunctionType>(info)) {
    out.push_back(ft->getReturnType());
    if (ft->getThisParam())
      out.push_back(ft->getThisParam());
    for (const flow::TypedFunctionType::Param &p : ft->getParams())
      out.push_back(p.type);
  } else if (auto *ct = llvh::dyn_cast<flow::ClassType>(info)) {
    if (ct->getSuperClass())
      out.push_back(ct->getSuperClass());
    if (fc.isArrayClassType(ct))
      out.push_back(fc.getArrayElementType(ct));
  } else if (auto *cc = llvh::dyn_cast<flow::ClassConstructorType>(info)) {
    out.push_back(cc->getClassType());
  }
}

inline bool containsFlowType(
    const flow::FlowContext &fc,
    flow::Type *root,
    llvh::function_ref<bool(const flow::Type *)> pred) {
  llvh::SmallPtrSet<const flow::Type *, 16> visited{};
  llvh::SmallVector<flow::Type *, 16> worklist{root};
  while (!worklist.empty()) {
    flow::Type *t = worklist.pop_back_val();
    if (!visited.insert(t).second)
      continue;
    if (pred(t))
      return true;
    if (t->info)
      appendFlowTypeParts(fc, t->info, worklist);
  }
  return false;
}

inline void FlowTypeBuilder::define(flow::Type *fwd, flow::TypeInfo *info) {
  assert(!fwd->info && "type already defined");
  fwd->info = info;
  uniquePendingUnions();
}

inline void FlowTypeBuilder::uniquePendingUnions() {
  llvh::erase_if(pendingUnions_, [this](flow::UnionType *u) {
    llvh::SmallVector<flow::Type *, 4> looping(
        u->getLoopingTypes().begin(), u->getLoopingTypes().end());
    if (llvh::any_of(
            looping, [this](flow::Type *t) { return reachesUndefined(t); }))
      return false;
    for (flow::Type *t : looping) {
      (void)t;
      assert(
          t->info->reachesCycle() &&
          "unionOf: a looping arm must reach a cycle");
    }
    flow::UnionType::uniqueLoopingTypesSlow(looping);
    llvh::SmallVector<flow::Type *, 4> nonLooping(
        u->getNonLoopingTypes().begin(), u->getNonLoopingTypes().end());
    u->setCanonicalTypes(std::move(nonLooping), std::move(looping));
    return true;
  });
}

inline flow::Type *FlowTypeBuilder::unionOf(
    llvh::ArrayRef<flow::Type *> nonLooping,
    llvh::ArrayRef<flow::Type *> looping) {
  llvh::SmallVector<flow::Type *, 4> canonical{};
  llvh::SmallSetVector<flow::Type *, 4> loopingArms{};
  // A canonical union holds no nested union, so one level of flattening
  // suffices.
  auto addArm = [&canonical, &loopingArms](flow::Type *arm, bool isLooping) {
    auto *u = llvh::dyn_cast_or_null<flow::UnionType>(arm->info);
    if (!u) {
      if (isLooping)
        loopingArms.insert(arm);
      else
        canonical.push_back(arm);
      return;
    }
    canonical.append(
        u->getNonLoopingTypes().begin(), u->getNonLoopingTypes().end());
    loopingArms.insert(
        u->getLoopingTypes().begin(), u->getLoopingTypes().end());
  };
  for (flow::Type *arm : nonLooping)
    addArm(arm, false);
  for (flow::Type *arm : looping)
    addArm(arm, true);

  // An undefined forward type below an arm makes reachesCycle() answer true,
  // and its cache keeps a deep chain of unions linear.
  for (flow::Type *arm : canonical) {
    (void)arm;
    assert(
        arm->info && !arm->info->reachesCycle() &&
        "unionOf: a non-looping arm must reach no cycle");
  }
  flow::UnionType::sortAndUniqueNonLoopingTypes(
      canonical, fc_.getBoolean(), fc_.getNumber());
  flow::UnionType *u = fc_.createNonCanonicalizedUnion({});
  u->setCanonicalTypes(
      std::move(canonical),
      llvh::SmallVector<flow::Type *, 4>(
          loopingArms.begin(), loopingArms.end()));
  if (!u->getLoopingTypes().empty()) {
    pendingUnions_.push_back(u);
    uniquePendingUnions();
  }
  return fc_.createType(u);
}

inline flow::Type *FlowTypeBuilder::array(flow::Type *elem) {
  bool comparable = !reachesUndefined(elem);
  for (const auto &[known, arrayTy] : arrays_) {
    if (known == elem ||
        (comparable && !reachesUndefined(known) &&
         known->info->equals(elem->info)))
      return arrayTy;
  }
  flow::Type *arrayTy = newArray(elem);
  arrays_.emplace_back(elem, arrayTy);
  return arrayTy;
}

inline flow::Type *FlowTypeBuilder::newArray(flow::Type *elem) {
  return initClass(
      fc_.createType(
          fc_.createClass(strTab_.getIdentifier("Array"), {elem}, &arrayDecl_)),
      {},
      nullptr,
      nullptr);
}

inline flow::Type *FlowTypeBuilder::nativeFn(
    NativeCType result,
    llvh::ArrayRef<NativeCType> params) {
  llvh::SmallVector<flow::TypedFunctionType::Param, 4> jsParams(
      params.size(), param(number()));
  return fc_.createType(fc_.createNativeFunction(
      result == NativeCType::c_void ? voidTy() : number(),
      jsParams,
      nativeContext_.getSignature(result, params)));
}

inline flow::Type *FlowTypeBuilder::clsWithCtor(
    Identifier name,
    flow::Type *super,
    llvh::ArrayRef<flow::TypedFunctionType::Param> ctorParams) {
  // The constructor's 'this' is the class, so the class Type comes first.
  flow::Type *classTy = fc_.createType(fc_.createClass(name));
  return initClass(classTy, {}, fn(voidTy(), ctorParams, classTy), super);
}

inline flow::Type *FlowTypeBuilder::clsWithFields(
    Identifier name,
    llvh::ArrayRef<std::pair<Identifier, flow::Type *>> fields,
    flow::Type *super) {
  llvh::SmallVector<flow::ClassType::Field, 4> classFields{};
  for (size_t slot = 0; slot != fields.size(); ++slot) {
    classFields.emplace_back(
        fields[slot].first, fields[slot].second, slot, /* isPrivate */ false);
  }
  return initClass(
      fc_.createType(fc_.createClass(name)), classFields, nullptr, super);
}

inline flow::Type *FlowTypeBuilder::initClass(
    flow::Type *classTy,
    llvh::ArrayRef<flow::ClassType::Field> fields,
    flow::Type *constructorType,
    flow::Type *super) {
  llvh::cast<flow::ClassType>(classTy->info)
      ->init(
          fields,
          constructorType,
          /* homeObjectType */ nullptr,
          /* staticObjectType */ nullptr,
          super,
          /* numLayoutSlots */ fields.size(),
          fc_.createType(fc_.createClassConstructor(classTy)));
  return classTy;
}

} // namespace unittest
} // namespace hermes

#endif // HERMES_UNITTESTS_IR_FLOWTYPEBUILDER_H
