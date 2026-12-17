/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IRGen/FlowTypeLowering.h"

#include "hermes/Support/ErrorHandling.h"

#include "llvh/ADT/Hashing.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/Casting.h"
#include "llvh/Support/ErrorHandling.h"

namespace hermes {
namespace irgen {

namespace {

/// \return the IR variance of an exact-object field of Flow variance \p v.
ObjectFieldVariance lowerVariance(flow::FieldVariance v) {
  switch (v) {
    case flow::FieldVariance::None:
      return ObjectFieldVariance::Invariant;
    case flow::FieldVariance::ReadOnly:
      return ObjectFieldVariance::ReadOnly;
    case flow::FieldVariance::WriteOnly:
      return ObjectFieldVariance::WriteOnly;
  }
  llvm_unreachable("invalid FieldVariance");
}

} // namespace

unsigned FlowTypeStructuralInfo::getHashValue(const flow::TypeInfo *t) {
  // TypeInfo::hash reads only t's own node, so every function signature of
  // one arity hashes alike, as does every tuple of one length and every
  // object with one number of fields. Mix in the children's hashes (and the
  // field names, which TypeInfo::equals compares) to spread them.
  unsigned h = t->hash();
  if (auto *ft = llvh::dyn_cast<flow::TypedFunctionType>(t)) {
    h = (unsigned)llvh::hash_combine(h, ft->getReturnType()->info->hash());
    if (ft->getThisParam())
      h = (unsigned)llvh::hash_combine(h, ft->getThisParam()->info->hash());
    for (const flow::TypedFunctionType::Param &p : ft->getParams())
      h = (unsigned)llvh::hash_combine(h, p.type->info->hash());
  } else if (auto *tt = llvh::dyn_cast<flow::TupleType>(t)) {
    for (const flow::Type *elem : tt->getTypes())
      h = (unsigned)llvh::hash_combine(h, elem->info->hash());
  } else if (auto *ot = llvh::dyn_cast<flow::ExactObjectType>(t)) {
    for (const flow::ExactObjectType::Field &f : ot->getFields()) {
      h = (unsigned)llvh::hash_combine(
          h, f.name.getUnderlyingPointer(), f.type->info->hash());
    }
  } else if (auto *ut = llvh::dyn_cast<flow::UnionType>(t)) {
    // TypeInfo::equals compares the non-looping arms in order and the
    // looping arms in any order, so only the former are mixed in.
    for (const flow::Type *arm : ut->getNonLoopingTypes())
      h = (unsigned)llvh::hash_combine(h, arm->info->hash());
  }
  return h;
}

bool FlowTypeStructuralInfo::isEqual(
    const flow::TypeInfo *a,
    const flow::TypeInfo *b) {
  if (a == b)
    return true;
  if (a == getEmptyKey() || a == getTombstoneKey() || b == getEmptyKey() ||
      b == getTombstoneKey())
    return false;
  return a->equals(b);
}

llvh::Optional<Type> FlowTypeLowering::beginStructuralLowering(
    const flow::TypeInfo *key,
    Type (TypeContext::*reserve)()) {
  auto done = loweredStructuralTypes_.find(key);
  if (done != loweredStructuralTypes_.end())
    return done->second;
  auto [it, inserted] =
      loweringInProgress_.try_emplace(key, Type::createNoType());
  if (inserted)
    return llvh::None;
  // Reached again while lowering the children of key (or of a type equal to
  // it): the type is recursive. Reserve an entry for it, to be filled when its
  // lowering finishes. Only the kind and the id of the reserved entry are
  // valid until then: a subtype question that needs its payload answers by
  // id and is not memoized (TypeEntry::unfilled, DS10).
  if (it->second == Type::createNoType())
    it->second = (getTypeContext().*reserve)();
  return it->second;
}

Type FlowTypeLowering::finishStructuralLowering(const flow::TypeInfo *key) {
  auto it = loweringInProgress_.find(key);
  assert(it != loweringInProgress_.end() && "structural lowering not begun");
  Type reserved = it->second;
  loweringInProgress_.erase(it);
  return reserved;
}

Type FlowTypeLowering::recordStructuralLowering(
    const flow::TypeInfo *key,
    Type result) {
  bool inserted = loweredStructuralTypes_.insert({key, result}).second;
  (void)inserted;
  assert(inserted && "structural type lowered twice");
  return result;
}

Type FlowTypeLowering::lowerTypedFunction(flow::TypedFunctionType *ft) {
  if (llvh::Optional<Type> known =
          beginStructuralLowering(ft, &TypeContext::reserveFunction))
    return *known;

  TypeContext &tc = getTypeContext();
  // FC2: the IR return type is the type of a call. A call to an async
  // function returns a promise, and a call to a generator a generator object,
  // which are 'object' until the type system has promise and generator types
  // (dz 01a1cb5b-f083). Flow keeps the annotation.
  Type ret = ft->callWrapsReturnType() ? Type::createObject()
                                       : lower(ft->getReturnType());
  Type thisTy = Type::createNoType();
  if (flow::Type *thisParam = ft->getThisParam()) {
    thisTy = lower(thisParam);
    // A NoType 'this' in a signature means that it has no 'this'. Only
    // 'empty' lowers to NoType, and nothing gives a 'this' that type (DS3).
    assert(!thisTy.isNoType() && "'this' parameter lowered to NoType");
  }
  Type restTy = Type::createNoType();
  llvh::SmallVector<FunctionParam, 4> params;
  for (const flow::TypedFunctionType::Param &p : ft->getParams()) {
    Type pty = lower(p.type);
    if (p.rest) {
      restTy = pty;
      continue;
    }
    params.push_back(FunctionParam{pty.getRawId(), p.optional});
  }

  Type reserved = finishStructuralLowering(ft);
  if (reserved == Type::createNoType()) {
    return recordStructuralLowering(
        ft,
        tc.createFunction(
            ret, thisTy, restTy, params, ft->isAsync(), ft->isGenerator()));
  }
  tc.fillFunction(
      reserved, ret, thisTy, restTy, params, ft->isAsync(), ft->isGenerator());
  return recordStructuralLowering(ft, reserved);
}

Type FlowTypeLowering::lowerArrayClassType(flow::ClassType *arrayClass) {
  // The Array ClassType is canonical per element type: Flow caches generic
  // specializations by their type arguments.
  const flow::TypeInfo *key = arrayClass;
  if (llvh::Optional<Type> known =
          beginStructuralLowering(key, &TypeContext::reserveArray))
    return *known;

  Type elem = lower(flowContext_.getArrayElementType(arrayClass));

  TypeContext &tc = getTypeContext();
  Type reserved = finishStructuralLowering(key);
  if (reserved == Type::createNoType())
    return recordStructuralLowering(key, tc.createArray(elem));
  tc.fillArray(reserved, elem);
  return recordStructuralLowering(key, reserved);
}

Type FlowTypeLowering::lowerTupleType(flow::TupleType *tt) {
  if (llvh::Optional<Type> known =
          beginStructuralLowering(tt, &TypeContext::reserveTuple))
    return *known;

  llvh::SmallVector<Type, 4> elems;
  for (flow::Type *elem : tt->getTypes())
    elems.push_back(lower(elem));

  TypeContext &tc = getTypeContext();
  Type reserved = finishStructuralLowering(tt);
  if (reserved == Type::createNoType())
    return recordStructuralLowering(tt, tc.createTuple(elems));
  tc.fillTuple(reserved, elems);
  return recordStructuralLowering(tt, reserved);
}

Type FlowTypeLowering::lowerExactObjectType(flow::ExactObjectType *ot) {
  // D7 (phase3-5-design.md): an object type with an indexer, e.g.
  // {[string]: number}, lowers to Object. An indexer describes an open key
  // set, which the closed, ordered field list of an IR ExactObject cannot
  // represent. Its key and value types are not lowered, so a recursive type
  // that cycles through an indexer is cut here.
  if (ot->hasIndexer())
    return Type::createObject();

  if (llvh::Optional<Type> known =
          beginStructuralLowering(ot, &TypeContext::reserveExactObject))
    return *known;

  // DS6 (deep-structural-subtyping-design.md): each field keeps its
  // FieldVariance, so {+x: number}, {-x: number} and {x: number} lower to
  // three IR types. The type of a write-only field is not an upper bound on
  // what an object of this type holds there: Flow lets {x: number | string}
  // flow into {-x: number}. IRGen types member loads by the Flow type.
  llvh::SmallVector<ExactObjectField, 4> fields;
  for (const flow::ExactObjectType::Field &f : ot->getFields()) {
    fields.push_back(
        ExactObjectField{f.name, lower(f.type), lowerVariance(f.variance)});
  }

  TypeContext &tc = getTypeContext();
  Type reserved = finishStructuralLowering(ot);
  if (reserved == Type::createNoType())
    return recordStructuralLowering(ot, tc.createExactObject(fields));
  tc.fillExactObject(reserved, fields);
  return recordStructuralLowering(ot, reserved);
}

Type FlowTypeLowering::lowerUnionType(flow::UnionType *ut) {
  auto same = loweredUnionTypesByPointer_.find(ut);
  if (same != loweredUnionTypesByPointer_.end())
    return same->second;
  auto equal = loweredUnionTypes_.find(ut);
  if (equal != loweredUnionTypes_.end()) {
    loweredUnionTypesByPointer_.try_emplace(ut, equal->second);
    return equal->second;
  }

  llvh::SmallVector<Type, 8> arms;
  for (flow::Type *arm : ut->getTypes())
    arms.push_back(lower(arm));
  bool resolved;
  Type result = getTypeContext().unionOf(arms, &resolved);
  // A union whose normalization read the payload of an unfilled entry of a
  // recursive type (resolved is false) may keep arms that become related
  // after the fill (DS10): lowering the type again later can give another,
  // equivalent, Type, so it is not cached.
  if (resolved) {
    loweredUnionTypesByPointer_.try_emplace(ut, result);
    auto [it, inserted] = loweredUnionTypes_.try_emplace(ut, result);
    (void)it;
    assert(
        (inserted || it->second == result) &&
        "a union lowers to one Type once it is final");
  }
  return result;
}

Type FlowTypeLowering::lower(flow::Type *flowType) {
  return lower(flowType->info);
}

Type FlowTypeLowering::lower(flow::TypeInfo *flowType) {
  switch (flowType->getKind()) {
    case flow::TypeKind::Void:
      return Type::createUndefined();
    case flow::TypeKind::Null:
      return Type::createNull();
    case flow::TypeKind::Boolean:
    case flow::TypeKind::BooleanLiteral:
      return Type::createBoolean();
    case flow::TypeKind::String:
    case flow::TypeKind::StringLiteral:
      return Type::createString();
    case flow::TypeKind::CPtr:
    case flow::TypeKind::Number:
    case flow::TypeKind::NumberLiteral:
      return Type::createNumber();
    case flow::TypeKind::Symbol:
      return Type::createSymbol();
    case flow::TypeKind::BigInt:
      return Type::createBigInt();
    case flow::TypeKind::Any:
    case flow::TypeKind::Mixed:
      return Type::createAnyType();
    case flow::TypeKind::Empty:
      return Type::createNoType();
    case flow::TypeKind::Union:
      return lowerUnionType(llvh::cast<flow::UnionType>(flowType));
    case flow::TypeKind::NativeFunction:
      return Type::createNumber();
    case flow::TypeKind::TypedFunction:
      return lowerTypedFunction(llvh::cast<flow::TypedFunctionType>(flowType));
    case flow::TypeKind::UntypedFunction: {
      auto *ft = llvh::cast<flow::UntypedFunctionType>(flowType);
      return getTypeContext().createUntypedFunction(
          ft->isAsync(), ft->isGenerator());
    }
    case flow::TypeKind::Class: {
      auto *classType = llvh::cast<flow::ClassType>(flowType);
      // Surface arrays (T[], Array<T>) are specializations of the builtin
      // Array class. Lower them to an IR Array, which keeps the element type.
      if (flowContext_.isArrayClassType(classType))
        return lowerArrayClassType(classType);
      // Identity cache: return the reserved/finished entry if present.
      auto it = loweredClassTypes_.find(classType);
      if (it != loweredClassTypes_.end())
        return it->second;

      TypeContext &tc = getTypeContext();
      // Lower the superclass first, so that this class is reserved with its
      // superclass already set and subtyping against it is exact while its
      // fields are lowered: in `class D extends Base`, a field of type
      // `D | Base` lowers to Base. Lowering the superclass may lower this
      // class too, through a field of the superclass, so look it up again.
      Type superTy = Type::createNoType();
      if (flow::Type *super = classType->getSuperClass()) {
        superTy = lower(super);
        it = loweredClassTypes_.find(classType);
        if (it != loweredClassTypes_.end())
          return it->second;
      }

      // Reserve and record this class BEFORE lowering its fields, so a field
      // referencing it (or a mutually recursive sibling) resolves to the
      // reserved Type instead of recursing forever.
      Type t = tc.reserveClassInstance(superTy);
      bool inserted = loweredClassTypes_.insert({classType, t}).second;
      (void)inserted;
      assert(inserted && "class lowered twice");

      llvh::SmallVector<ExactObjectField, 8> fields;
      for (const flow::ClassType::Field &f : classType->getFields()) {
        // Only data fields carry a value type in the IR class type; methods
        // are represented separately and skipped here.
        if (f.isMethod())
          continue;
        fields.push_back(ExactObjectField{f.name, lower(f.type)});
      }

      tc.fillClassInstance(t, classType->getClassName(), fields);
      return t;
    }
    case flow::TypeKind::ClassConstructor:
      // The class value, the constructor closure, is typed by its class
      // (DS8), whether or not the class has an explicit constructor.
      return getTypeContext().createClassConstructor(lower(
          llvh::cast<flow::ClassConstructorType>(flowType)->getClassType()));
    case flow::TypeKind::Tuple:
      return lowerTupleType(llvh::cast<flow::TupleType>(flowType));
    case flow::TypeKind::ExactObject:
      return lowerExactObjectType(llvh::cast<flow::ExactObjectType>(flowType));
    case flow::TypeKind::Generic:
    case flow::TypeKind::InferencePlaceholder:
    case flow::TypeKind::InferencePlaceholderArray:
      hermes_fatal("invalid typekind");
  }
  llvm_unreachable("all cases handled");
}

} // namespace irgen
} // namespace hermes
