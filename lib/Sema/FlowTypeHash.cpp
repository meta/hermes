/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/FlowTypeHash.h"

#include "llvh/ADT/Hashing.h"

#include <algorithm>
#include <cassert>

namespace hermes {
namespace flow {

namespace {

/// The value of a part that is missing: a null Type or TypeInfo, outside the
/// domain.
constexpr uint64_t kMissingPartValue = 0x8f1bbcdcu;
/// value_(-1) of a part that reaches a cycle.
constexpr uint64_t kUnfoldedValue = 0x5a827999u;

/// \return \p h with \p x folded in, a step of H (see StructuralTypeHasher).
uint64_t fold(uint64_t h, uint64_t x) {
  return llvh::hashing::detail::hash_16_bytes(h, x);
}

/// \return whether \p t is a union whose arms are not canonicalized yet.
bool isUncanonicalizedUnion(const TypeInfo *t) {
  auto *u = llvh::dyn_cast<UnionType>(t);
  return u && u->getNumNonLoopingTypes() < 0;
}

/// Assert that \p t itself is in the hasher's domain: not a GenericType and
/// not an uncanonicalized union.
void assertInDomain([[maybe_unused]] const TypeInfo *t) {
  assert(
      !llvh::isa<GenericType>(t) &&
      "StructuralTypeHasher: a generic type is not hashable");
  assert(
      !isUncanonicalizedUnion(t) &&
      "StructuralTypeHasher: the union is not canonicalized");
}

/// \return whether \p t is a node: a type whose parts the hasher reads.
bool isNode(const TypeInfo *t) {
  switch (t->getKind()) {
    case TypeKind::Union:
    case TypeKind::Tuple:
    case TypeKind::ExactObject:
    case TypeKind::TypedFunction:
    case TypeKind::InferencePlaceholderArray:
      return true;
    default:
      return false;
  }
}

/// \return the number of parts of the node \p v that are hashed in order:
///   all of them but the looping arms of a union.
size_t numOrderedParts(const TypeInfo *v) {
  switch (v->getKind()) {
    case TypeKind::Union:
      return isUncanonicalizedUnion(v)
          ? 0
          : (size_t)llvh::cast<UnionType>(v)->getNumNonLoopingTypes();
    case TypeKind::Tuple:
      return llvh::cast<TupleType>(v)->getTypes().size();
    case TypeKind::ExactObject: {
      auto *o = llvh::cast<ExactObjectType>(v);
      return o->getFields().size() + (o->hasIndexer() ? 2 : 0);
    }
    case TypeKind::TypedFunction: {
      auto *f = llvh::cast<TypedFunctionType>(v);
      return (f->getThisParam() ? 1 : 0) + f->getParams().size() + 1;
    }
    case TypeKind::InferencePlaceholderArray:
      return 1;
    default:
      llvm_unreachable("not a node");
  }
}

/// \return the ordered part \p i of the node \p v, in the order of
///   TypeInfo::equals: non-looping arms, tuple elements, fields then the
///   indexer key and value, 'this', parameters and the return type, or the
///   element of an inference placeholder array. It may be null outside the
///   domain.
/// \pre i < numOrderedParts(v).
const Type *orderedPart(const TypeInfo *v, size_t i) {
  switch (v->getKind()) {
    case TypeKind::Union:
      return llvh::cast<UnionType>(v)->getNonLoopingTypes()[i];
    case TypeKind::Tuple:
      return llvh::cast<TupleType>(v)->getTypes()[i];
    case TypeKind::ExactObject: {
      auto *o = llvh::cast<ExactObjectType>(v);
      llvh::ArrayRef<ExactObjectType::Field> fields = o->getFields();
      if (i < fields.size())
        return fields[i].type;
      return i == fields.size() ? o->getIndexer()->keyType
                                : o->getIndexer()->valueType;
    }
    case TypeKind::TypedFunction: {
      auto *f = llvh::cast<TypedFunctionType>(v);
      if (f->getThisParam()) {
        if (i == 0)
          return f->getThisParam();
        --i;
      }
      llvh::ArrayRef<TypedFunctionType::Param> params = f->getParams();
      return i < params.size() ? params[i].type : f->getReturnType();
    }
    case TypeKind::InferencePlaceholderArray:
      return llvh::cast<InferencePlaceholderArrayType>(v)->getElement();
    default:
      llvm_unreachable("not a node");
  }
}

/// \return the looping arms of the node \p v if it is a union, all of its
///   arms if it is an uncanonicalized one (outside the domain), else none.
llvh::ArrayRef<Type *> loopingArms(const TypeInfo *v) {
  auto *u = llvh::dyn_cast<UnionType>(v);
  if (!u)
    return {};
  return isUncanonicalizedUnion(u) ? u->getTypes() : u->getLoopingTypes();
}

/// \return the part \p i of the node \p v: its ordered parts, then its
///   looping arms.
const Type *partAt(const TypeInfo *v, size_t i) {
  size_t numOrdered = numOrderedParts(v);
  return i < numOrdered ? orderedPart(v, i) : loopingArms(v)[i - numOrdered];
}

/// \return the number of parts of the node \p v.
size_t numParts(const TypeInfo *v) {
  return numOrderedParts(v) + loopingArms(v).size();
}

/// \return the TypeInfo of \p part, or null if \p part or its TypeInfo is
///   missing. Asserts that it is in the domain.
const TypeInfo *partInfo(const Type *part) {
  assert(part && "StructuralTypeHasher: a part of the type is missing");
  assert(
      (!part || part->info) &&
      "StructuralTypeHasher: a part of the type has no TypeInfo");
  if (!part || !part->info)
    return nullptr;
  assertInDomain(part->info);
  return part->info;
}

/// \return label(\p v) of the node \p v: what TypeInfo::equals checks of the
///   node itself, besides its parts.
uint64_t label(const TypeInfo *v) {
  if (auto *o = llvh::dyn_cast<ExactObjectType>(v)) {
    uint64_t h = o->hash();
    for (const ExactObjectType::Field &f : o->getFields()) {
      h = fold(h, reinterpret_cast<uintptr_t>(f.name.getUnderlyingPointer()));
      h = fold(h, (uint64_t)f.variance);
    }
    return h;
  }
  // The label of a union is its kind and current non-looping count, the same
  // fields TypeInfo::hash of a union reads, folded into 64 bits.
  if (auto *u = llvh::dyn_cast<UnionType>(v)) {
    return fold(
        (uint64_t)TypeKind::Union, (uint64_t)u->getNumNonLoopingTypes());
  }
  return v->hash();
}

} // namespace

uint64_t StructuralTypeHasher::hash(const TypeInfo *t) {
  assert(t && "StructuralTypeHasher: no type to hash");
  if (!t)
    return kMissingPartValue;
  assertInDomain(t);
  if (!isNode(t))
    return t->hash();
  auto it = entries_.find(t);
  if (it == entries_.end()) {
    walk(t);
    unfold();
    it = entries_.find(t);
  }
  const Entry &e = it->second;
  assert(e.state != State::Active && "the walk left a node active");
  return e.state == State::Acyclic ? e.value
                                   : levels_[(size_t)e.value + kCycleDepth];
}

void StructuralTypeHasher::walk(const TypeInfo *root) {
  push(root);
  while (!frames_.empty()) {
    Frame &top = frames_.back();
    if (top.next == top.end) {
      pop();
      continue;
    }
    const TypeInfo *part = partInfo(partAt(top.node, top.next++));
    if (!part || !isNode(part))
      continue;
    auto it = entries_.find(part);
    if (it == entries_.end()) {
      push(part);
      continue;
    }
    // An active part closes a cycle, and a part that reaches one passes it
    // on.
    if (it->second.state != State::Acyclic)
      top.marked = true;
  }
}

void StructuralTypeHasher::push(const TypeInfo *node) {
  entries_[node] = Entry{State::Active, 0};
  frames_.push_back(Frame{node, 0, numParts(node), false});
}

void StructuralTypeHasher::pop() {
  Frame done = frames_.back();
  frames_.pop_back();
  if (!done.marked) {
    // Its parts are leaves or nodes that reach no cycle, all hashed.
    uint64_t h = combine(done.node, -1);
    entries_.find(done.node)->second = Entry{State::Acyclic, h};
    return;
  }
  size_t offset = levels_.size();
  levels_.resize(offset + kCycleDepth + 1);
  entries_.find(done.node)->second = Entry{State::CycleReaching, offset};
  pending_.emplace_back(done.node, offset);
  if (!frames_.empty())
    frames_.back().marked = true;
}

void StructuralTypeHasher::unfold() {
  // Round k reads the levels k - 1 of the parts: of this walk's nodes from
  // the previous round, of earlier walks' nodes from levels_.
  for (unsigned k = 0; k <= kCycleDepth; ++k) {
    for (const auto &[node, offset] : pending_)
      levels_[offset + k] = combine(node, (int)k - 1);
  }
  pending_.clear();
}

uint64_t StructuralTypeHasher::combine(const TypeInfo *v, int j) {
  uint64_t h = label(v);
  for (size_t i = 0, e = numOrderedParts(v); i < e; ++i)
    h = fold(h, partValue(orderedPart(v, i), j));
  if (!llvh::isa<UnionType>(v))
    return h;
  // equals() matches the looping arms of two unions as sets.
  loopingValues_.clear();
  for (const Type *arm : loopingArms(v))
    loopingValues_.push_back(partValue(arm, j));
  std::sort(loopingValues_.begin(), loopingValues_.end());
  loopingValues_.erase(
      std::unique(loopingValues_.begin(), loopingValues_.end()),
      loopingValues_.end());
  h = fold(h, loopingValues_.size());
  for (uint64_t value : loopingValues_)
    h = fold(h, value);
  return h;
}

uint64_t StructuralTypeHasher::partValue(const Type *part, int j) const {
  const TypeInfo *info = partInfo(part);
  if (!info)
    return kMissingPartValue;
  if (!isNode(info))
    return info->hash();
  auto it = entries_.find(info);
  assert(
      it != entries_.end() && it->second.state != State::Active &&
      "the part is not hashed yet");
  const Entry &e = it->second;
  if (e.state == State::Acyclic)
    return e.value;
  return j < 0 ? kUnfoldedValue : levels_[(size_t)e.value + (size_t)j];
}

} // namespace flow
} // namespace hermes
