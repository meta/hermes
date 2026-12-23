/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_SEMA_FLOWTYPEHASH_H
#define HERMES_SEMA_FLOWTYPEHASH_H

#include "hermes/Sema/FlowContext.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/SmallVector.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace hermes {
namespace flow {

/// Hashes Flow types by their whole structure, consistently with
/// TypeInfo::equals: types that equals() finds equal, recursive types
/// included, get equal hashes. Each type is hashed once per hasher, on first
/// use, and the result is a fixed function of the type, not of the types
/// hashed before it.
///
/// Domain and lifetime. A type is in the domain if every type it reaches
/// through nested types is complete: every nested Type that equals() reads
/// (fields, indexer key and value, tuple elements, parameters, a present
/// 'this', the return type, union arms, the element of an inference
/// placeholder array) is non-null with a non-null TypeInfo, no GenericType is
/// reached, and every union reached is canonical (getNumNonLoopingTypes() >=
/// 0). On canonical unions, equals() is an equivalence; on others it is not,
/// so no hash can follow it. The types must not change while the hasher
/// lives, since its results are cached. The hasher asserts the domain where
/// its walk reads a type. In a Release build a type outside the domain gets
/// some hash, consistent with nothing, and no crash: a missing Type or
/// TypeInfo gets a fixed value, and all arms of an uncanonicalized union are
/// taken as looping arms.
///
/// Definitions. A node is a type of kind Union, Tuple, ExactObject,
/// TypedFunction or InferencePlaceholderArray; a leaf is any other type. The
/// parts of a node are its nested types in the order equals() compares them;
/// a union's parts are its non-looping arms, in order, then its looping arms.
/// A node reaches a cycle if a path of parts from it revisits a node. All
/// values below are 64-bit on every host; the values of TypeInfo::hash(),
/// which are 32-bit, widen into them. H(x_1, ..., x_n) starts from x_1 and
/// folds in each later argument with llvh::hashing::detail::hash_16_bytes;
/// a list among the arguments contributes its length, then its elements.
/// - hash(leaf) = leaf->hash(), which agrees with equals() on leaves.
/// - label(v) is, for an exact object, H(v->hash(), the name pointer and the
///   variance of each field, in order); for a union, H(Union,
///   getNumNonLoopingTypes()), the same fields a union's hash() reads, folded
///   into 64 bits like the other labels; otherwise v->hash(). It covers what
///   equals() checks of v itself: the shape, field names and variances, and
///   parameter flags, but not parameter names, which equals() ignores.
/// - value_j(p) of a part p is hash(p) if p is a leaf or a node that reaches
///   no cycle, L_j(p) if p reaches a cycle, with value_(-1) of such a part a
///   fixed constant.
/// - combine_j(v) = H(label(v), value_j of each part in order except a
///   union's looping arms, and for a union, the sorted list of the distinct
///   value_j of its looping arms).
/// - A node v that reaches no cycle has hash(v) = combine(v), with the exact
///   hashes of its parts. A node that reaches one has the levels L_k(v) =
///   combine_(k-1)(v), for k = 0 to kCycleDepth, and hash(v) =
///   L_kCycleDepth(v).
/// Values are 64-bit because each one is fed to the nodes above it: with
/// 32-bit values, a uniform chain such as T_(i+1) = [T_i] would iterate one
/// function of 32 bits, whose values repeat within about 2^16 levels.
///
/// Consistency. Two equal types have equal labels (equals() checks the
/// shapes, names, variances and flags that a label hashes) and pairwise equal
/// parts in order. Two equal unions have equal sets of looping-arm values:
/// each arm of either equals some arm of the other, so neither the order nor
/// repeats matter. Reaching a cycle is preserved too: every part of a type is
/// matched by an equal part of an equal type, so an infinite path of parts
/// from one maps to one from the other. So, by induction on k, equal types
/// have equal L_k, and by induction on the height of the types that reach no
/// cycle, equal hashes.
///
/// What it distinguishes. Types that reach no cycle are hashed by their whole
/// structure, so unequal ones collide only when H does: a map keyed by
/// StructuralTypeKey calls equals() on a chain of unequal types only on
/// such collisions. A part that reaches no cycle enters every level with its
/// whole hash, but L_k of a node reads only L_(k-1) of its parts that reach
/// a cycle. So a node that reaches a cycle is seen through kCycleDepth + 1
/// levels of nodes that reach a cycle: its hash reads the labels of the
/// nodes on the paths of parts from it, up to that many nodes long, and the
/// whole hash of each part of those nodes that reaches no cycle.
/// Two unequal types that agree that far collide, e.g. the objects of a ring
/// of more than kCycleDepth + 2 objects with one odd field name, or the
/// objects C_i = {+next: C_(i+1), +self: C_i} of a chain that are more than
/// kCycleDepth + 1 levels above its end. Two objects that point to
/// themselves and to acyclic chains that differ only 30 levels deep still
/// hash apart.
///
/// Cost. The first hash() of a node walks the nodes it reaches that this
/// hasher has not seen, once each, without recursion on the C++ stack: the
/// nodes that reach no cycle are hashed as the walk leaves them, and those
/// that reach one get their kCycleDepth + 1 levels in as many passes over
/// their parts, plus the sorting of the looping-arm values of each union in
/// each pass. Storage is one entry per node and kCycleDepth + 1 values per
/// node that reaches a cycle, plus scratch space that keeps the largest
/// capacity it reached.
class StructuralTypeHasher {
 public:
  /// The last level of a node that reaches a cycle, which is its hash: it
  /// sees kCycleDepth + 1 levels of the nodes that reach a cycle.
  static constexpr unsigned kCycleDepth = 16;

  /// \return the structural hash of \p t.
  /// \pre \p t is in the domain (see the class comment).
  uint64_t hash(const TypeInfo *t);

 private:
  /// The state of a node that this hasher has seen.
  enum class State : uint8_t {
    /// On the walk's stack.
    Active,
    /// Reaches no cycle; the value is its hash.
    Acyclic,
    /// Reaches a cycle; the value is the offset of its level L_0 in levels_.
    CycleReaching,
  };

  /// What this hasher knows of a node it has seen.
  struct Entry {
    /// Where the node is.
    State state;
    /// The hash, or the offset of the levels (a size_t), as the state says.
    uint64_t value;
  };

  /// A node on the walk's stack.
  struct Frame {
    /// The node.
    const TypeInfo *node;
    /// The index of its next part to visit.
    size_t next;
    /// The number of its parts.
    size_t end;
    /// Whether it is known to reach a cycle.
    bool marked;
  };

  /// The nodes seen so far, active or finished.
  llvh::DenseMap<const TypeInfo *, Entry> entries_{};
  /// The levels L_0 to L_kCycleDepth of each node that reaches a cycle, in
  /// consecutive values.
  std::vector<uint64_t> levels_{};
  /// The walk's stack, the top last.
  std::vector<Frame> frames_{};
  /// The nodes of the current walk that reach a cycle, whose levels are
  /// pending, with the offset of their levels.
  std::vector<std::pair<const TypeInfo *, size_t>> pending_{};
  /// Scratch space for the looping-arm values of a union.
  llvh::SmallVector<uint64_t, 8> loopingValues_{};

  /// Walk the unseen nodes reachable from \p root, itself unseen: hash those
  /// that reach no cycle, and append those that do to pending_, with their
  /// levels allocated.
  void walk(const TypeInfo *root);
  /// Push \p node, unseen, on the walk's stack and make it active.
  void push(const TypeInfo *node);
  /// Pop the top of the walk's stack, and hash it or make it pending.
  void pop();
  /// Compute the levels of the pending nodes, and clear pending_.
  void unfold();

  /// \return combine_j(\p v): value_j of each part of \p v with its label.
  /// \pre the nodes among the parts are finished, and if they reach a cycle,
  ///   their levels up to \p j are known.
  uint64_t combine(const TypeInfo *v, int j);
  /// \return value_j(\p part).
  uint64_t partValue(const Type *part, int j) const;
};

/// A key of a map that identifies Flow types by TypeInfo::equals: a type and
/// its StructuralTypeHasher hash.
struct StructuralTypeKey {
  /// The type.
  const TypeInfo *type;
  /// Its structural hash.
  uint64_t hash;
};

/// DenseMap traits of StructuralTypeKey: keys are equal if their types are
/// the same or equal by TypeInfo::equals, which is called only on equal
/// 64-bit hashes. The buckets are chosen by the hash folded to 32 bits.
struct StructuralTypeKeyInfo {
  /// \return the empty key.
  static inline StructuralTypeKey getEmptyKey() {
    return {llvh::DenseMapInfo<const TypeInfo *>::getEmptyKey(), 0};
  }
  /// \return the tombstone key.
  static inline StructuralTypeKey getTombstoneKey() {
    return {llvh::DenseMapInfo<const TypeInfo *>::getTombstoneKey(), 0};
  }
  /// \return the hash of \p key, folded to 32 bits.
  static unsigned getHashValue(const StructuralTypeKey &key) {
    return (unsigned)(key.hash ^ (key.hash >> 32));
  }
  /// \return whether \p a and \p b are the same key: the same type, or two
  ///   real types of equal 64-bit hashes that TypeInfo::equals finds equal.
  static inline bool isEqual(
      const StructuralTypeKey &a,
      const StructuralTypeKey &b);
};

inline bool StructuralTypeKeyInfo::isEqual(
    const StructuralTypeKey &a,
    const StructuralTypeKey &b) {
  if (a.type == b.type)
    return true;
  const TypeInfo *empty = getEmptyKey().type;
  const TypeInfo *tombstone = getTombstoneKey().type;
  if (a.type == empty || a.type == tombstone || b.type == empty ||
      b.type == tombstone || a.hash != b.hash)
    return false;
  return a.type->equals(b.type);
}

} // namespace flow
} // namespace hermes

#endif // HERMES_SEMA_FLOWTYPEHASH_H
