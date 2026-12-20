/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IRGen/FlowTypeLowering.h"

#include "hermes/Support/ErrorHandling.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/Hashing.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/Casting.h"
#include "llvh/Support/Compiler.h"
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

/// Lowers one Flow type, and the Flow types it is built from, on an explicit
/// work stack, so the depth of a type costs heap memory, not C++ stack. The
/// calls it makes on the TypeContext and on the caches of its
/// FlowTypeLowering are those of lowering each type by recursion on its
/// parts, in the order of that recursion.
///
/// Reaching a type (reach) makes the lookups and the marks that lowering it
/// starts with, and either gives its IR type at once or says which kind of
/// Frame lowers its parts. FlowTypeLowering::lower reaches the top-level type
/// itself and constructs a Walk (lowerParts) only for a type that needs a
/// frame. The loop of run() takes the next part of the top frame (nextPart)
/// and reaches it (visit): a part whose IR type is known at once is appended
/// to parts_, any other gets a frame of its own. A frame with no parts left
/// is popped, finish() builds its IR type from its lowered parts, and that
/// type becomes the next part of the frame below.
///
/// A frame keeps only values (Flow pointers, positions, IR types). No
/// reference to a Frame, iterator, view of parts_ or view of a TypeContext
/// side array is held across a visit, which can push a frame or create IR
/// types; finish() consumes its view of parts_ before the loop erases or
/// appends to it.
class FlowTypeLowering::Walk {
 public:
  /// The kinds of Flow types whose parts are lowered in a frame.
  enum class FrameKind : uint8_t {
    Function,
    Array,
    Tuple,
    ExactObject,
    Union,
    Class,
    ClassConstructor,
  };

  /// Reach \p t in \p lowering: make the lookups and the marks that lowering
  /// \p t starts with. \return the IR type of \p t if they give it, without
  /// lowering any part of \p t. Otherwise set \p kind to the kind of the
  /// frame that must lower the parts of \p t and return llvh::None; \p t must
  /// then be lowered from that frame (lowerParts or run), without reaching
  /// it again. Inlined, so that lowering a type that needs no frame costs
  /// no more calls than reaching it.
  LLVM_ATTRIBUTE_ALWAYS_INLINE static llvh::Optional<Type>
  reach(FlowTypeLowering &lowering, flow::TypeInfo *t, FrameKind &kind);

  /// \return the IR type of \p t in \p lowering, for which reach() gave the
  ///   frame kind \p kind. Out of line, so that a lowering whose top-level
  ///   type needs no frame does not set up a Walk.
  LLVM_ATTRIBUTE_NOINLINE static Type
  lowerParts(FlowTypeLowering &lowering, FrameKind kind, flow::TypeInfo *t);

  /// Lower into the caches and the TypeContext of \p lowering.
  explicit Walk(FlowTypeLowering &lowering) : lowering_(lowering) {}

  /// \return the IR type of \p t, for which reach() gave the frame kind
  ///   \p kind.
  Type run(FrameKind kind, flow::TypeInfo *t);

 private:
  /// A Flow type whose parts are being lowered.
  struct Frame {
    /// The kind of info.
    FrameKind kind;
    /// The type being lowered.
    flow::TypeInfo *info;
    /// How many positions of the parts of info have been passed: the parts
    /// taken and, for a class, the methods skipped.
    uint32_t step;
    /// The size of parts_ when the frame was pushed. The lowered parts of
    /// the frame follow it.
    uint32_t base;
    /// For a class: the IR class found in loweredClassTypes_ after its
    /// superclass was lowered, or the one this frame reserved.
    Type classTy = Type::createNoType();
    /// For a class: whether this frame reserved classTy.
    bool reservedClass = false;
  };

  /// The lowering whose caches and TypeContext are used.
  FlowTypeLowering &lowering_;
  /// The types whose parts are being lowered, innermost last.
  llvh::SmallVector<Frame, 8> frames_{};
  /// The lowered parts of every frame, each frame's after its base.
  llvh::SmallVector<Type, 16> parts_{};

  /// Reach the Flow class \p classType (see reach).
  static llvh::Optional<Type> reachClass(
      FlowTypeLowering &lowering,
      flow::ClassType *classType,
      FrameKind &kind);
  /// Reach the Flow union \p ut (see reach).
  static llvh::Optional<Type>
  reachUnion(FlowTypeLowering &lowering, flow::UnionType *ut, FrameKind &kind);
  /// Reach the structural type \p t, whose frame kind is \p frameKind:
  /// beginStructuralLowering with \p reserve (see reach).
  static llvh::Optional<Type> reachStructural(
      FlowTypeLowering &lowering,
      FrameKind frameKind,
      flow::TypeInfo *t,
      Type (TypeContext::*reserve)(),
      FrameKind &kind);

  /// Reach \p t: \return its IR type if reach() gives it. Otherwise push the
  /// frame that reach() decided and return llvh::None.
  llvh::Optional<Type> visit(flow::TypeInfo *t);
  /// Push a frame of kind \p kind for \p t.
  void push(FrameKind kind, flow::TypeInfo *t);

  /// \return the next part of \p f to lower, advancing its step, or null if
  ///   its parts are all lowered.
  flow::Type *nextPart(Frame &f);
  /// \return the part at position \p f.step of \p parts, advancing it, or
  ///   null past the end.
  static flow::Type *takePart(Frame &f, llvh::ArrayRef<flow::Type *> parts);
  /// nextPart for a typed function: its return type, 'this' and params.
  flow::Type *nextFunctionPart(Frame &f);
  /// nextPart for a class: its superclass and data fields, with the lookup
  /// and the reservation of its IR class between them.
  flow::Type *nextClassPart(Frame &f);

  /// \return the IR type of the type of the popped frame \p f, built from
  ///   \p parts, the lowerings of its parts.
  Type finish(const Frame &f, llvh::ArrayRef<Type> parts);
  /// finish for a typed function.
  Type finishFunction(flow::TypedFunctionType *ft, llvh::ArrayRef<Type> parts);
  /// finish for an Array<T> class specialization.
  Type finishArray(flow::ClassType *arrayClass, Type elem);
  /// finish for a tuple.
  Type finishTuple(flow::TupleType *tt, llvh::ArrayRef<Type> elems);
  /// finish for an exact object without an indexer.
  Type finishExactObject(
      flow::ExactObjectType *ot,
      llvh::ArrayRef<Type> fieldTypes);
  /// finish for a union: build the union of its lowered arms in one
  /// normalization (TypeContext::unionOf). The result is cached unless the
  /// normalization read the payload of an unfilled entry, which may make a
  /// later lowering give an equivalent Type with fewer arms.
  Type finishUnion(flow::UnionType *ut, llvh::ArrayRef<Type> arms);
  /// finish for a class: \p parts are the lowerings of its superclass, if
  /// any, and of its data fields.
  Type finishClass(const Frame &f, llvh::ArrayRef<Type> parts);
};

Type FlowTypeLowering::Walk::lowerParts(
    FlowTypeLowering &lowering,
    FrameKind kind,
    flow::TypeInfo *t) {
  return Walk(lowering).run(kind, t);
}

Type FlowTypeLowering::Walk::run(FrameKind kind, flow::TypeInfo *t) {
  push(kind, t);
  for (;;) {
    if (flow::Type *part = nextPart(frames_.back())) {
      if (llvh::Optional<Type> known = visit(part->info))
        parts_.push_back(*known);
      continue;
    }
    Frame f = frames_.pop_back_val();
    Type result = finish(f, llvh::makeArrayRef(parts_).drop_front(f.base));
    parts_.erase(parts_.begin() + f.base, parts_.end());
    if (frames_.empty())
      return result;
    parts_.push_back(result);
  }
}

inline llvh::Optional<Type> FlowTypeLowering::Walk::reach(
    FlowTypeLowering &lowering,
    flow::TypeInfo *t,
    FrameKind &kind) {
  switch (t->getKind()) {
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
      return reachUnion(lowering, llvh::cast<flow::UnionType>(t), kind);
    case flow::TypeKind::NativeFunction:
      return Type::createNumber();
    case flow::TypeKind::TypedFunction:
      return reachStructural(
          lowering,
          FrameKind::Function,
          t,
          &TypeContext::reserveFunction,
          kind);
    case flow::TypeKind::UntypedFunction: {
      auto *ft = llvh::cast<flow::UntypedFunctionType>(t);
      return lowering.getTypeContext().createUntypedFunction(
          ft->isAsync(), ft->isGenerator());
    }
    case flow::TypeKind::Class:
      return reachClass(lowering, llvh::cast<flow::ClassType>(t), kind);
    case flow::TypeKind::ClassConstructor:
      kind = FrameKind::ClassConstructor;
      return llvh::None;
    case flow::TypeKind::Tuple:
      return reachStructural(
          lowering, FrameKind::Tuple, t, &TypeContext::reserveTuple, kind);
    case flow::TypeKind::ExactObject:
      // D7 (phase3-5-design.md): an object type with an indexer, e.g.
      // {[string]: number}, lowers to Object. An indexer describes an open key
      // set, which the closed, ordered field list of an IR ExactObject cannot
      // represent. Its key and value types are not lowered, so a recursive
      // type that cycles through an indexer is cut here.
      if (llvh::cast<flow::ExactObjectType>(t)->hasIndexer())
        return Type::createObject();
      return reachStructural(
          lowering,
          FrameKind::ExactObject,
          t,
          &TypeContext::reserveExactObject,
          kind);
    case flow::TypeKind::Generic:
    case flow::TypeKind::InferencePlaceholder:
    case flow::TypeKind::InferencePlaceholderArray:
      hermes_fatal("invalid typekind");
  }
  llvm_unreachable("all cases handled");
}

llvh::Optional<Type> FlowTypeLowering::Walk::reachClass(
    FlowTypeLowering &lowering,
    flow::ClassType *classType,
    FrameKind &kind) {
  // Surface arrays (T[], Array<T>) are specializations of the builtin Array
  // class. Lower them to an IR Array, which keeps the element type. The Array
  // ClassType is canonical per element type: Flow caches generic
  // specializations by their type arguments.
  if (lowering.flowContext_.isArrayClassType(classType)) {
    return reachStructural(
        lowering,
        FrameKind::Array,
        classType,
        &TypeContext::reserveArray,
        kind);
  }
  // Identity cache: return the reserved/finished entry if present.
  auto it = lowering.loweredClassTypes_.find(classType);
  if (it != lowering.loweredClassTypes_.end())
    return it->second;
  kind = FrameKind::Class;
  return llvh::None;
}

llvh::Optional<Type> FlowTypeLowering::Walk::reachUnion(
    FlowTypeLowering &lowering,
    flow::UnionType *ut,
    FrameKind &kind) {
  auto same = lowering.loweredUnionTypesByPointer_.find(ut);
  if (same != lowering.loweredUnionTypesByPointer_.end())
    return same->second;
  auto equal = lowering.loweredUnionTypes_.find(ut);
  if (equal != lowering.loweredUnionTypes_.end()) {
    lowering.loweredUnionTypesByPointer_.try_emplace(ut, equal->second);
    return equal->second;
  }
  kind = FrameKind::Union;
  return llvh::None;
}

llvh::Optional<Type> FlowTypeLowering::Walk::reachStructural(
    FlowTypeLowering &lowering,
    FrameKind frameKind,
    flow::TypeInfo *t,
    Type (TypeContext::*reserve)(),
    FrameKind &kind) {
  if (llvh::Optional<Type> known = lowering.beginStructuralLowering(t, reserve))
    return known;
  kind = frameKind;
  return llvh::None;
}

llvh::Optional<Type> FlowTypeLowering::Walk::visit(flow::TypeInfo *t) {
  FrameKind kind{};
  if (llvh::Optional<Type> known = reach(lowering_, t, kind))
    return known;
  push(kind, t);
  return llvh::None;
}

void FlowTypeLowering::Walk::push(FrameKind kind, flow::TypeInfo *t) {
  frames_.push_back(Frame{kind, t, 0, (uint32_t)parts_.size()});
}

flow::Type *FlowTypeLowering::Walk::nextPart(Frame &f) {
  switch (f.kind) {
    case FrameKind::Function:
      return nextFunctionPart(f);
    case FrameKind::Array: {
      flow::Type *elem = lowering_.flowContext_.getArrayElementType(f.info);
      return takePart(f, elem);
    }
    case FrameKind::Tuple:
      return takePart(f, llvh::cast<flow::TupleType>(f.info)->getTypes());
    case FrameKind::ExactObject: {
      llvh::ArrayRef<flow::ExactObjectType::Field> fields =
          llvh::cast<flow::ExactObjectType>(f.info)->getFields();
      return f.step < fields.size() ? fields[f.step++].type : nullptr;
    }
    case FrameKind::Union:
      return takePart(f, llvh::cast<flow::UnionType>(f.info)->getTypes());
    case FrameKind::Class:
      return nextClassPart(f);
    case FrameKind::ClassConstructor: {
      flow::Type *cls =
          llvh::cast<flow::ClassConstructorType>(f.info)->getClassType();
      return takePart(f, cls);
    }
  }
  llvm_unreachable("invalid FrameKind");
}

flow::Type *FlowTypeLowering::Walk::takePart(
    Frame &f,
    llvh::ArrayRef<flow::Type *> parts) {
  return f.step < parts.size() ? parts[f.step++] : nullptr;
}

flow::Type *FlowTypeLowering::Walk::nextFunctionPart(Frame &f) {
  auto *ft = llvh::cast<flow::TypedFunctionType>(f.info);
  // FC2: the IR return type is the type of a call. A call to an async
  // function returns a promise, and a call to a generator a generator object,
  // which are 'object' until the type system has promise and generator types
  // (dz 01a1cb5b-f083). Flow keeps the annotation, which is not lowered.
  uint32_t numRet = ft->callWrapsReturnType() ? 0 : 1;
  uint32_t numThis = ft->getThisParam() ? 1 : 0;
  if (f.step < numRet) {
    ++f.step;
    return ft->getReturnType();
  }
  if (f.step < numRet + numThis) {
    ++f.step;
    return ft->getThisParam();
  }
  // A NoType 'this' in a signature means that it has no 'this'. Only 'empty'
  // lowers to NoType, and nothing gives a 'this' that type (DS3).
  if (numThis && f.step == numRet + numThis)
    assert(
        !parts_[f.base + numRet].isNoType() &&
        "'this' parameter lowered to NoType");
  llvh::ArrayRef<flow::TypedFunctionType::Param> params = ft->getParams();
  uint32_t i = f.step - numRet - numThis;
  if (i == params.size())
    return nullptr;
  ++f.step;
  return params[i].type;
}

flow::Type *FlowTypeLowering::Walk::nextClassPart(Frame &f) {
  auto *classType = llvh::cast<flow::ClassType>(f.info);
  // Lower the superclass first, so that this class is reserved with its
  // superclass already set and subtyping against it is exact while its
  // fields are lowered: in `class D extends Base`, a field of type
  // `D | Base` lowers to Base. Lowering the superclass may lower this class
  // too, through a field of the superclass, so look it up again.
  flow::Type *super = classType->getSuperClass();
  uint32_t numSuper = super ? 1 : 0;
  if (f.step < numSuper) {
    ++f.step;
    return super;
  }
  if (!f.reservedClass) {
    FlowTypeLowering &l = lowering_;
    if (super) {
      auto it = l.loweredClassTypes_.find(classType);
      if (it != l.loweredClassTypes_.end()) {
        f.classTy = it->second;
        return nullptr;
      }
    }
    // Reserve and record this class BEFORE lowering its fields, so a field
    // referencing it (or a mutually recursive sibling) resolves to the
    // reserved Type instead of being lowered forever.
    Type superTy = super ? parts_[f.base] : Type::createNoType();
    f.classTy = l.getTypeContext().reserveClassInstance(superTy);
    f.reservedClass = true;
    bool inserted = l.loweredClassTypes_.insert({classType, f.classTy}).second;
    (void)inserted;
    assert(inserted && "class lowered twice");
  }
  // Only data fields carry a value type in the IR class type; methods are
  // represented separately and skipped here.
  llvh::ArrayRef<flow::ClassType::Field> fields = classType->getFields();
  while (f.step - numSuper < fields.size()) {
    const flow::ClassType::Field &field = fields[f.step++ - numSuper];
    if (!field.isMethod())
      return field.type;
  }
  return nullptr;
}

Type FlowTypeLowering::Walk::finish(
    const Frame &f,
    llvh::ArrayRef<Type> parts) {
  switch (f.kind) {
    case FrameKind::Function:
      return finishFunction(llvh::cast<flow::TypedFunctionType>(f.info), parts);
    case FrameKind::Array:
      return finishArray(llvh::cast<flow::ClassType>(f.info), parts[0]);
    case FrameKind::Tuple:
      return finishTuple(llvh::cast<flow::TupleType>(f.info), parts);
    case FrameKind::ExactObject:
      return finishExactObject(
          llvh::cast<flow::ExactObjectType>(f.info), parts);
    case FrameKind::Union:
      return finishUnion(llvh::cast<flow::UnionType>(f.info), parts);
    case FrameKind::Class:
      return finishClass(f, parts);
    case FrameKind::ClassConstructor:
      // The class value, the constructor closure, is typed by its class
      // (DS8), whether or not the class has an explicit constructor.
      return lowering_.getTypeContext().createClassConstructor(parts[0]);
  }
  llvm_unreachable("invalid FrameKind");
}

Type FlowTypeLowering::Walk::finishFunction(
    flow::TypedFunctionType *ft,
    llvh::ArrayRef<Type> parts) {
  size_t next = 0;
  // FC2: see nextFunctionPart.
  Type ret = ft->callWrapsReturnType() ? Type::createObject() : parts[next++];
  Type thisTy = ft->getThisParam() ? parts[next++] : Type::createNoType();
  Type restTy = Type::createNoType();
  llvh::SmallVector<FunctionParam, 4> params;
  for (const flow::TypedFunctionType::Param &p : ft->getParams()) {
    Type pty = parts[next++];
    if (p.rest) {
      restTy = pty;
      continue;
    }
    params.push_back(FunctionParam{pty.getRawId(), p.optional});
  }
  assert(next == parts.size() && "a lowered part of a function is unused");

  TypeContext &tc = lowering_.getTypeContext();
  Type reserved = lowering_.finishStructuralLowering(ft);
  if (reserved == Type::createNoType()) {
    return lowering_.recordStructuralLowering(
        ft,
        tc.createFunction(
            ret, thisTy, restTy, params, ft->isAsync(), ft->isGenerator()));
  }
  tc.fillFunction(
      reserved, ret, thisTy, restTy, params, ft->isAsync(), ft->isGenerator());
  return lowering_.recordStructuralLowering(ft, reserved);
}

Type FlowTypeLowering::Walk::finishArray(
    flow::ClassType *arrayClass,
    Type elem) {
  TypeContext &tc = lowering_.getTypeContext();
  Type reserved = lowering_.finishStructuralLowering(arrayClass);
  if (reserved == Type::createNoType())
    return lowering_.recordStructuralLowering(arrayClass, tc.createArray(elem));
  tc.fillArray(reserved, elem);
  return lowering_.recordStructuralLowering(arrayClass, reserved);
}

Type FlowTypeLowering::Walk::finishTuple(
    flow::TupleType *tt,
    llvh::ArrayRef<Type> elems) {
  TypeContext &tc = lowering_.getTypeContext();
  Type reserved = lowering_.finishStructuralLowering(tt);
  if (reserved == Type::createNoType())
    return lowering_.recordStructuralLowering(tt, tc.createTuple(elems));
  tc.fillTuple(reserved, elems);
  return lowering_.recordStructuralLowering(tt, reserved);
}

Type FlowTypeLowering::Walk::finishExactObject(
    flow::ExactObjectType *ot,
    llvh::ArrayRef<Type> fieldTypes) {
  // DS6 (deep-structural-subtyping-design.md): each field keeps its
  // FieldVariance, so {+x: number}, {-x: number} and {x: number} lower to
  // three IR types. The type of a write-only field is not an upper bound on
  // what an object of this type holds there: Flow lets {x: number | string}
  // flow into {-x: number}. IRGen types member loads by the Flow type.
  llvh::ArrayRef<flow::ExactObjectType::Field> flowFields = ot->getFields();
  llvh::SmallVector<ExactObjectField, 4> fields;
  for (size_t i = 0, e = flowFields.size(); i != e; ++i) {
    fields.push_back(
        ExactObjectField{
            flowFields[i].name,
            fieldTypes[i],
            lowerVariance(flowFields[i].variance)});
  }

  TypeContext &tc = lowering_.getTypeContext();
  Type reserved = lowering_.finishStructuralLowering(ot);
  if (reserved == Type::createNoType())
    return lowering_.recordStructuralLowering(ot, tc.createExactObject(fields));
  tc.fillExactObject(reserved, fields);
  return lowering_.recordStructuralLowering(ot, reserved);
}

Type FlowTypeLowering::Walk::finishUnion(
    flow::UnionType *ut,
    llvh::ArrayRef<Type> arms) {
  bool resolved;
  Type result = lowering_.getTypeContext().unionOf(arms, &resolved);
  // A union whose normalization read the payload of an unfilled entry of a
  // recursive type (resolved is false) may keep arms that become related
  // after the fill (DS10): lowering the type again later can give another,
  // equivalent, Type, so it is not cached.
  if (resolved) {
    lowering_.loweredUnionTypesByPointer_.try_emplace(ut, result);
    auto [it, inserted] = lowering_.loweredUnionTypes_.try_emplace(ut, result);
    (void)it;
    assert(
        (inserted || it->second == result) &&
        "a union lowers to one Type once it is final");
  }
  return result;
}

Type FlowTypeLowering::Walk::finishClass(
    const Frame &f,
    llvh::ArrayRef<Type> parts) {
  // Lowering the superclass lowered this class too: return the class it
  // lowered.
  if (!f.reservedClass)
    return f.classTy;
  auto *classType = llvh::cast<flow::ClassType>(f.info);
  size_t next = classType->getSuperClass() ? 1 : 0;
  llvh::SmallVector<ExactObjectField, 8> fields;
  for (const flow::ClassType::Field &field : classType->getFields()) {
    if (field.isMethod())
      continue;
    fields.push_back(ExactObjectField{field.name, parts[next++]});
  }
  assert(next == parts.size() && "a lowered part of a class is unused");
  lowering_.getTypeContext().fillClassInstance(
      f.classTy, classType->getClassName(), fields);
  return f.classTy;
}

Type FlowTypeLowering::lower(flow::Type *flowType) {
  return lower(flowType->info);
}

Type FlowTypeLowering::lower(flow::TypeInfo *flowType) {
  Walk::FrameKind kind{};
  if (llvh::Optional<Type> known = Walk::reach(*this, flowType, kind))
    return *known;
  return Walk::lowerParts(*this, kind, flowType);
}

} // namespace irgen
} // namespace hermes
