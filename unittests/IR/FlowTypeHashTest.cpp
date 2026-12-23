/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// StructuralTypeHasher on acyclic, recursive, random and deep Flow types.

#include "FlowTypeBuilder.h"

#include "hermes/Sema/FlowTypeHash.h"

#include "gtest/gtest.h"

#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace hermes;
using hermes::unittest::FlowTypeBuilder;

namespace {

using Field = flow::ExactObjectType::Field;
using Param = flow::TypedFunctionType::Param;
using flow::StructuralTypeHasher;
using flow::StructuralTypeKey;
using flow::StructuralTypeKeyInfo;

/// \return the read-only field `+name: t`, built by \p b.
Field readOnly(FlowTypeBuilder &b, llvh::StringRef name, flow::Type *t) {
  return {b.ident(name), t, flow::FieldVariance::ReadOnly};
}

/// \return a union of \p fc whose non-looping arms are \p nonLooping and
///   whose looping arms are \p looping, as given: the caller guarantees that
///   they are canonical.
flow::UnionType *canonicalUnionInfo(
    flow::FlowContext &fc,
    llvh::ArrayRef<flow::Type *> nonLooping,
    llvh::ArrayRef<flow::Type *> looping) {
  flow::UnionType *u = fc.createNonCanonicalizedUnion({});
  u->setCanonicalTypes(
      llvh::SmallVector<flow::Type *, 4>(nonLooping.begin(), nonLooping.end()),
      llvh::SmallVector<flow::Type *, 4>(looping.begin(), looping.end()));
  return u;
}

/// \return a type of canonicalUnionInfo(\p fc, \p nonLooping, \p looping).
flow::Type *canonicalUnion(
    flow::FlowContext &fc,
    llvh::ArrayRef<flow::Type *> nonLooping,
    llvh::ArrayRef<flow::Type *> looping) {
  return fc.createType(canonicalUnionInfo(fc, nonLooping, looping));
}

/// The traits of StructuralTypeKey, counting the calls of isEqual that reach
/// TypeInfo::equals: those on two distinct real keys of equal hashes.
struct CountingKeyInfo : StructuralTypeKeyInfo {
  /// The calls that reached TypeInfo::equals.
  static inline unsigned equalsCalls = 0;

  /// \return StructuralTypeKeyInfo::isEqual(\p a, \p b), counting the call
  ///   if it reaches TypeInfo::equals.
  static bool isEqual(const StructuralTypeKey &a, const StructuralTypeKey &b) {
    auto isReal = [](const StructuralTypeKey &k) {
      return k.type != getEmptyKey().type && k.type != getTombstoneKey().type;
    };
    if (a.type != b.type && isReal(a) && isReal(b) && a.hash == b.hash)
      ++equalsCalls;
    return StructuralTypeKeyInfo::isEqual(a, b);
  }
};

/// Key each of \p types, which are pairwise unequal, in a map by its hash
/// from one hasher, then look each one up, expecting its own entry.
/// \return the calls of TypeInfo::equals that the insertions and lookups
///   made.
unsigned insertAndLookUp(llvh::ArrayRef<flow::Type *> types) {
  StructuralTypeHasher hasher;
  CountingKeyInfo::equalsCalls = 0;
  llvh::DenseMap<StructuralTypeKey, size_t, CountingKeyInfo> map{};
  for (size_t i = 0; i < types.size(); ++i) {
    const flow::TypeInfo *t = types[i]->info;
    map.try_emplace(StructuralTypeKey{t, hasher.hash(t)}, i);
  }
  for (size_t i = 0; i < types.size(); ++i) {
    const flow::TypeInfo *t = types[i]->info;
    auto it = map.find(StructuralTypeKey{t, hasher.hash(t)});
    EXPECT_TRUE(it != map.end() && it->second == i) << "type " << i;
  }
  EXPECT_EQ(map.size(), types.size());
  return CountingKeyInfo::equalsCalls;
}

/// \return how many of \p values repeat an earlier one.
size_t countRepeats(std::vector<uint64_t> values) {
  std::sort(values.begin(), values.end());
  return (size_t)(values.end() - std::unique(values.begin(), values.end()));
}

/// The chain C_i = {+next: C_(i+1)}, C_1000 = number, of dz 01a28b21-3303,
/// keyed in a map by its structural hashes: each level hashes apart, so no
/// insertion or lookup calls TypeInfo::equals (the bound absorbs collisions,
/// whose number depends on the pointers that field names hash by). (Fails
/// when acyclic nodes are hashed by levels: every level more than
/// kCycleDepth + 1 above the end hashes alike, about n^2 / 2 calls.)
TEST(FlowTypeHashTest, ChainInsertsWithoutEquals) {
  constexpr unsigned n = 1000;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  std::vector<flow::Type *> chain(n + 1);
  chain[n] = b.number();
  for (unsigned i = n; i-- != 0;)
    chain[i] = b.object({readOnly(b, "next", chain[i + 1])});
  EXPECT_LE(insertAndLookUp(chain), 10u);
}

/// The chain T_0 = mixed, T_(i+1) = [T_i], 20,000 levels high, keyed in a
/// map by its structural hashes: no insertion or lookup calls
/// TypeInfo::equals. (Fails when the value of each level is the 32-bit
/// llvh::hash_combine of its label and the value below: T_11117 and T_12956
/// hash alike, and so on every 1,839 levels, about 34,000 calls.)
TEST(FlowTypeHashTest, UniformTupleChainInsertsWithoutEquals) {
  constexpr unsigned n = 20000;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  std::vector<flow::Type *> chain{b.mixed()};
  for (unsigned i = 0; i < n; ++i)
    chain.push_back(b.tuple({chain.back()}));
  EXPECT_LE(insertAndLookUp(chain), 10u);
}

/// The chain T_0 = mixed, T_(i+1) = [T_i], 2^18 levels high, hashes apart.
/// The hash of each level is one function of the hash of the level below,
/// iterated; if that function went through 32 bits, its values would repeat
/// within 2^18 levels with a probability of about 1 - e^-8. (Fails when
/// each level's value is fed to the level above in 32 bits.)
TEST(FlowTypeHashTest, UniformTupleChainHashesApart) {
  constexpr unsigned n = 1u << 18;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  StructuralTypeHasher hasher;
  std::vector<uint64_t> hashes{};
  flow::Type *t = b.mixed();
  for (unsigned i = 0; i < n; ++i) {
    t = b.tuple({t});
    hashes.push_back(hasher.hash(t->info));
  }
  EXPECT_EQ(countRepeats(hashes), 0u);
}

/// U = [null; A, B] with A = {+a: U} and B = {+b: U}, distinct and unequal,
/// built directly with its looping arms in the orders A, B and B, A, and
/// with A repeated as A2, a distinct copy: the three unions are equal, since
/// equals() matches looping arms as sets, and hash alike. (Fails when
/// looping arms are hashed in order, or without removing repeated values.)
TEST(FlowTypeHashTest, LoopingArmsHashAsASet) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  /// \return the union [null; arms], each arm {+name: the union} for the
  ///   name of the arm in \p names.
  auto makeUnion = [&fc, &b](llvh::ArrayRef<const char *> names) {
    std::vector<flow::Type *> arms{};
    for (size_t i = 0; i < names.size(); ++i)
      arms.push_back(b.forward());
    flow::Type *u = canonicalUnion(fc, {b.nullTy()}, arms);
    for (size_t i = 0; i < names.size(); ++i)
      b.define(arms[i], fc.createExactObject({readOnly(b, names[i], u)}));
    return u;
  };
  flow::Type *ab = makeUnion({"a", "b"});
  flow::Type *ba = makeUnion({"b", "a"});
  flow::Type *aba = makeUnion({"a", "b", "a"});

  llvh::ArrayRef<flow::Type *> abaArms =
      llvh::cast<flow::UnionType>(aba->info)->getLoopingTypes();
  ASSERT_EQ(abaArms.size(), 3u);
  EXPECT_FALSE(abaArms[0]->info->equals(abaArms[1]->info));
  EXPECT_NE(abaArms[0]->info, abaArms[2]->info);
  EXPECT_TRUE(abaArms[0]->info->equals(abaArms[2]->info));
  EXPECT_TRUE(ab->info->equals(ba->info));
  EXPECT_TRUE(ab->info->equals(aba->info));
  EXPECT_TRUE(ba->info->equals(aba->info));

  StructuralTypeHasher hasher;
  uint64_t h = hasher.hash(ab->info);
  EXPECT_EQ(hasher.hash(ba->info), h);
  EXPECT_EQ(hasher.hash(aba->info), h);
}

/// Two equal unions [number; {a: number}], built directly with distinct
/// Types and infos, whose looping arm reaches no cycle: a conservative
/// partition, as DeclareScopeTypes keeps for an arm that met an unsettled
/// part. They hash alike, whichever is hashed first in a fresh hasher.
TEST(FlowTypeHashTest, AcyclicLoopingArmHashesAlike) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  auto makeUnion = [&fc, &b]() {
    return canonicalUnion(
        fc, {b.number()}, {b.object({Field{b.ident("a"), b.number()}})});
  };
  flow::Type *x = makeUnion();
  flow::Type *y = makeUnion();
  ASSERT_NE(x->info, y->info);
  EXPECT_TRUE(x->info->equals(y->info));

  StructuralTypeHasher xFirst;
  uint64_t hx1 = xFirst.hash(x->info);
  uint64_t hy1 = xFirst.hash(y->info);
  StructuralTypeHasher yFirst;
  uint64_t hy2 = yFirst.hash(y->info);
  uint64_t hx2 = yFirst.hash(x->info);
  EXPECT_EQ(hy1, hx1);
  EXPECT_EQ(hy2, hx1);
  EXPECT_EQ(hx2, hx1);
}

/// A = {+n: A}, B = {+n: B2} with B2 = {+n: B}, and C = {+n: A}, which is
/// not on a cycle but reaches one: all four are equal. Hashed in the orders
/// A, B, C and C, B, A in two fresh hashers, so that C is hashed in a later
/// walk than A in the first and in the same walk in the second, all six
/// values are equal. (Fails when "reaches a cycle" is decided by being on
/// one: C is hashed exactly. Fails when a walk reads the hash of a node of an
/// earlier walk, not its levels: C differs in the first order.)
TEST(FlowTypeHashTest, CycleAndUnfoldingHashAlike) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  flow::Type *tA = b.forward();
  b.define(tA, fc.createExactObject({readOnly(b, "n", tA)}));
  flow::Type *tB = b.forward();
  flow::Type *tB2 = b.object({readOnly(b, "n", tB)});
  b.define(tB, fc.createExactObject({readOnly(b, "n", tB2)}));
  flow::Type *tC = b.object({readOnly(b, "n", tA)});

  std::vector<flow::Type *> all{tA, tB, tB2, tC};
  for (flow::Type *x : all) {
    for (flow::Type *y : all)
      EXPECT_TRUE(x->info->equals(y->info));
  }

  std::vector<uint64_t> values{};
  StructuralTypeHasher forward;
  for (flow::Type *t : {tA, tB, tC})
    values.push_back(forward.hash(t->info));
  StructuralTypeHasher backward;
  for (flow::Type *t : {tC, tB, tA})
    values.push_back(backward.hash(t->info));
  for (size_t i = 1; i < values.size(); ++i)
    EXPECT_EQ(values[i], values[0]) << "value " << i;
}

/// Exact objects that differ only in the key type of their indexer,
/// {[string]: number} and {[number]: number}, hash apart, and so do two that
/// differ only in its value type, {[string]: number} and {[string]: string}.
/// (Fails when the indexer's key type, or its value type, is left out of the
/// parts.)
TEST(FlowTypeHashTest, IndexerPartsAreHashed) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  flow::Type *stringToNumber = b.objectWithIndexer(b.string(), b.number());
  flow::Type *numberToNumber = b.objectWithIndexer(b.number(), b.number());
  flow::Type *stringToString = b.objectWithIndexer(b.string(), b.string());
  EXPECT_FALSE(stringToNumber->info->equals(numberToNumber->info));
  EXPECT_FALSE(stringToNumber->info->equals(stringToString->info));

  StructuralTypeHasher hasher;
  uint64_t h = hasher.hash(stringToNumber->info);
  EXPECT_NE(hasher.hash(numberToNumber->info), h);
  EXPECT_NE(hasher.hash(stringToString->info), h);
}

/// Typed functions hash apart when they differ only in the type of 'this',
/// (this: number) => void and (this: string) => void; only in the order of
/// their parameter types, (number, string) => void and (string, number) =>
/// void; or only in the return type, () => number and () => string. (Fails
/// when 'this' is left out of the parts, when the parameters are hashed as
/// a sorted set, or when the return type is left out.)
TEST(FlowTypeHashTest, FunctionPartsAreHashedInOrder) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  /// \return an unnamed parameter of type \p t.
  auto param = [](flow::Type *t) { return FlowTypeBuilder::param(t); };
  flow::Type *thisNumber = b.fn(b.voidTy(), {}, b.number());
  flow::Type *thisString = b.fn(b.voidTy(), {}, b.string());
  flow::Type *numberString =
      b.fn(b.voidTy(), {param(b.number()), param(b.string())});
  flow::Type *stringNumber =
      b.fn(b.voidTy(), {param(b.string()), param(b.number())});
  flow::Type *returnsNumber = b.fn(b.number(), {});
  flow::Type *returnsString = b.fn(b.string(), {});
  EXPECT_FALSE(thisNumber->info->equals(thisString->info));
  EXPECT_FALSE(numberString->info->equals(stringNumber->info));
  EXPECT_FALSE(returnsNumber->info->equals(returnsString->info));

  StructuralTypeHasher hasher;
  EXPECT_NE(hasher.hash(thisNumber->info), hasher.hash(thisString->info));
  EXPECT_NE(hasher.hash(numberString->info), hasher.hash(stringNumber->info));
  EXPECT_NE(hasher.hash(returnsNumber->info), hasher.hash(returnsString->info));
}

/// X_0 = {+b: X_0}, X_k = {+a: X_(k-1)}, and Y_0 = {+c: Y_0}, Y_k = {+a:
/// Y_(k-1)}: every node reaches a cycle, and X_k and Y_k differ only in the
/// label of their node k levels down. With kCycleDepth = 16, the hash of a
/// node sees 17 levels of nodes that reach a cycle, so X_16 and Y_16 hash
/// apart, and X_17 and Y_17, which see only `+a` labels within 17 levels,
/// hash alike. The second assertion pins the stated depth limit; the hash
/// does not need it to be consistent with equals(). (Fails with kCycleDepth
/// = 15, on X_16 and Y_16, and with kCycleDepth = 17, on X_17 and Y_17.)
TEST(FlowTypeHashTest, CycleDepthBoundary) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  /// \return the chain Z_0 to Z_17 of Z_0 = {+bottom: Z_0}, Z_k = {+a:
  ///   Z_(k-1)}.
  auto makeChain = [&fc, &b](llvh::StringRef bottom) {
    std::vector<flow::Type *> chain{b.forward()};
    b.define(chain[0], fc.createExactObject({readOnly(b, bottom, chain[0])}));
    for (unsigned k = 1; k <= 17; ++k)
      chain.push_back(b.object({readOnly(b, "a", chain.back())}));
    return chain;
  };
  std::vector<flow::Type *> x = makeChain("b");
  std::vector<flow::Type *> y = makeChain("c");
  EXPECT_FALSE(x[17]->info->equals(y[17]->info));

  StructuralTypeHasher hasher;
  EXPECT_NE(hasher.hash(x[16]->info), hasher.hash(y[16]->info));
  EXPECT_EQ(hasher.hash(x[17]->info), hasher.hash(y[17]->info));
}

/// The kinds of the nodes of a random graph. Union must be the last.
enum class NodeKind : uint8_t {
  /// An exact object with named fields.
  Object,
  /// An exact object with an indexer.
  IndexedObject,
  /// A tuple.
  Tuple,
  /// A typed function.
  Function,
  /// A canonical union, built directly.
  Union,
};

/// The number of NodeKind values: Union is the last.
constexpr unsigned kNumNodeKinds = (unsigned)NodeKind::Union + 1;

/// What a node of a random graph is built from.
class NodeSpec {
 public:
  /// The kind of the node.
  NodeKind kind = NodeKind::Object;
  /// The parts, as indices into the graph's pool, in the order of
  /// TypeInfo::equals: the fields, the indexer key and value, 'this' if any,
  /// the parameters and the return type, or the non-looping arms and then
  /// the looping arms.
  std::vector<unsigned> parts{};
  /// For an object, the name of each field.
  std::vector<const char *> names{};
  /// For an object, the variance of each field; for an indexed object, the
  /// variance of the indexer.
  std::vector<flow::FieldVariance> variances{};
  /// For a function, whether it has a 'this' parameter.
  bool hasThis = false;
  /// For a function, whether each parameter is optional.
  std::vector<bool> optional{};
  /// For a function, whether its last parameter is a rest parameter.
  bool lastIsRest = false;
  /// For a union, the number of its non-looping arms.
  unsigned numNonLooping = 0;
};

/// The number of leaves of a random graph.
constexpr unsigned kNumLeaves = 5;
/// The number of nodes of each copy of a random graph.
constexpr unsigned kNumNodes = 12;
/// The number of copies of the nodes of a random graph.
constexpr unsigned kNumCopies = 4;

/// \return the index, among the types of a random graph, of node \p i of
///   copy \p copy.
constexpr size_t graphIndex(unsigned copy, unsigned i) {
  return kNumLeaves + copy * kNumNodes + i;
}

/// \return the TypeInfo of the node \p s, its parts taken from \p pool, as
///   copy \p copy of a random graph builds it: copy 1 names the parameters
///   q0, q1, ... where the others name them p0, p1, ..., and copy 2 lists the
///   looping arms of a union reversed. Copies 0 and 3 build it alike.
flow::TypeInfo *buildNode(
    flow::FlowContext &fc,
    FlowTypeBuilder &b,
    const NodeSpec &s,
    llvh::ArrayRef<flow::Type *> pool,
    unsigned copy) {
  std::vector<flow::Type *> parts{};
  for (unsigned p : s.parts)
    parts.push_back(pool[p]);
  switch (s.kind) {
    case NodeKind::Object: {
      std::vector<Field> fields{};
      for (size_t i = 0; i < parts.size(); ++i)
        fields.push_back(Field{b.ident(s.names[i]), parts[i], s.variances[i]});
      return fc.createExactObject(fields);
    }
    case NodeKind::IndexedObject:
      return fc.createExactObject(
          {},
          flow::ExactObjectType::Indexer{parts[0], parts[1], s.variances[0]});
    case NodeKind::Tuple:
      return fc.createTuple(parts);
    case NodeKind::Function: {
      size_t i = 0;
      flow::Type *thisTy = s.hasThis ? parts[i++] : nullptr;
      std::vector<Param> params{};
      for (size_t k = 0; k < s.optional.size(); ++k) {
        std::string name = (copy == 1 ? "q" : "p") + std::to_string(k);
        params.push_back(
            Param{
                b.ident(name),
                parts[i++],
                s.optional[k],
                s.lastIsRest && k + 1 == s.optional.size()});
      }
      return fc.createFunction(parts[i], thisTy, params, false, false);
    }
    case NodeKind::Union: {
      llvh::ArrayRef<flow::Type *> all{parts};
      std::vector<flow::Type *> looping(
          all.begin() + s.numNonLooping, all.end());
      if (copy == 2)
        std::reverse(looping.begin(), looping.end());
      return canonicalUnionInfo(fc, all.take_front(s.numNonLooping), looping);
    }
  }
  llvm_unreachable("invalid NodeKind");
}

/// \return the types of the random graph of \p seed, built by \p b in \p fc,
///   in the order of graphIndex: the kNumLeaves leaves number, string, 1, 2
///   and a class; copy 0, kNumNodes forward types defined as exact objects
///   (with varied variances, or an indexer), tuples, typed functions (with
///   'this' or none, optional and rest flags) and canonical unions built
///   directly, with 1-2 non-looping and 1-3 looping arms that are leaves or
///   nodes other than unions, whose parts are leaves and copy-0 nodes, so
///   cycles form; copies 1 and 2, whose nodes have the parts of the copy-0
///   node of the same index, so they equal it, copy 1 with its parameters
///   renamed and copy 2 with the looping arms of its unions reversed; and
///   copy 3, forward types of its own defined like copy 0 over the leaves and
///   copy-3 nodes, so that each equals its copy-0 counterpart through cycles
///   of its own, without sharing a node.
std::vector<flow::Type *>
buildRandomGraph(flow::FlowContext &fc, FlowTypeBuilder &b, unsigned seed) {
  std::mt19937 rng{seed};
  auto pick = [&rng](size_t n) { return (unsigned)(rng() % n); };
  /// Shuffle \p v with rng.
  auto shuffle = [&pick](auto &v) {
    for (size_t i = v.size(); i > 1; --i)
      std::swap(v[i - 1], v[pick(i)]);
  };

  std::vector<flow::Type *> pool{
      b.number(),
      b.string(),
      b.numLit(1),
      b.numLit(2),
      b.cls(b.ident("K"), nullptr)};
  const unsigned numLeaves = pool.size();
  EXPECT_EQ(numLeaves, kNumLeaves);
  std::vector<NodeSpec> specs(kNumNodes);
  for (NodeSpec &s : specs) {
    s.kind = (NodeKind)pick(kNumNodeKinds);
    pool.push_back(b.forward());
  }
  std::vector<unsigned> armCandidates{};
  for (unsigned i = 0; i < pool.size(); ++i) {
    if (i < numLeaves || specs[i - numLeaves].kind != NodeKind::Union)
      armCandidates.push_back(i);
  }
  auto anyPart = [&pick, &pool]() { return pick(pool.size()); };
  auto anyVariance = [&pick]() { return (flow::FieldVariance)pick(3); };

  for (NodeSpec &s : specs) {
    switch (s.kind) {
      case NodeKind::Object: {
        std::vector<const char *> names{"a", "b", "c"};
        shuffle(names);
        names.resize(1 + pick(3));
        for (const char *name : names) {
          s.names.push_back(name);
          s.variances.push_back(anyVariance());
          s.parts.push_back(anyPart());
        }
        break;
      }
      case NodeKind::IndexedObject:
        s.parts = {anyPart(), anyPart()};
        s.variances = {anyVariance()};
        break;
      case NodeKind::Tuple:
        for (unsigned n = 1 + pick(3); n != 0; --n)
          s.parts.push_back(anyPart());
        break;
      case NodeKind::Function: {
        s.hasThis = pick(2);
        if (s.hasThis)
          s.parts.push_back(anyPart());
        for (unsigned n = pick(4); n != 0; --n) {
          s.optional.push_back(pick(2));
          s.parts.push_back(anyPart());
        }
        s.lastIsRest = !s.optional.empty() && pick(2);
        s.parts.push_back(anyPart());
        break;
      }
      case NodeKind::Union: {
        s.numNonLooping = 1 + pick(2);
        std::vector<unsigned> arms = armCandidates;
        shuffle(arms);
        arms.resize(s.numNonLooping + 1 + pick(3));
        s.parts = arms;
        break;
      }
    }
  }

  for (unsigned i = 0; i < kNumNodes; ++i)
    b.define(pool[numLeaves + i], buildNode(fc, b, specs[i], pool, 0));
  std::vector<flow::Type *> types = pool;
  for (unsigned copy = 1; copy <= 2; ++copy) {
    for (const NodeSpec &s : specs)
      types.push_back(fc.createType(buildNode(fc, b, s, pool, copy)));
  }
  std::vector<flow::Type *> ownPool(pool.begin(), pool.begin() + numLeaves);
  for (unsigned i = 0; i < kNumNodes; ++i)
    ownPool.push_back(b.forward());
  for (unsigned i = 0; i < kNumNodes; ++i) {
    b.define(ownPool[numLeaves + i], buildNode(fc, b, specs[i], ownPool, 3));
    types.push_back(ownPool[numLeaves + i]);
  }
  EXPECT_EQ(types.size(), graphIndex(kNumCopies, 0));
  return types;
}

/// \return the hashes of \p types, computed in a fresh hasher in the order
///   of the indices \p order.
std::vector<uint64_t> hashInOrder(
    llvh::ArrayRef<flow::Type *> types,
    llvh::ArrayRef<size_t> order) {
  StructuralTypeHasher hasher;
  std::vector<uint64_t> hashes(types.size());
  for (size_t i : order)
    hashes[i] = hasher.hash(types[i]->info);
  return hashes;
}

/// For seeds 1-20, the random graph hashed in three fresh hashers, in
/// creation order, in reverse and in a seeded shuffle, gets equal values for
/// each type: a node's hash is a function of the node, not of the walks that
/// reached it. (Fails when a walk reads the hash of a node of an earlier
/// walk, not its levels.)
TEST(FlowTypeHashTest, HashDoesNotDependOnOrder) {
  for (unsigned seed = 1; seed <= 20; ++seed) {
    flow::FlowContext fc;
    FlowTypeBuilder b{fc};
    std::vector<flow::Type *> types = buildRandomGraph(fc, b, seed);

    std::vector<size_t> order(types.size());
    for (size_t i = 0; i < order.size(); ++i)
      order[i] = i;
    std::vector<uint64_t> inOrder = hashInOrder(types, order);
    std::reverse(order.begin(), order.end());
    std::vector<uint64_t> reversed = hashInOrder(types, order);
    std::mt19937 rng{seed + 1000};
    for (size_t i = order.size(); i > 1; --i)
      std::swap(order[i - 1], order[rng() % i]);
    std::vector<uint64_t> shuffled = hashInOrder(types, order);

    for (size_t i = 0; i < types.size(); ++i) {
      EXPECT_EQ(reversed[i], inOrder[i]) << "seed " << seed << ", type " << i;
      EXPECT_EQ(shuffled[i], inOrder[i]) << "seed " << seed << ", type " << i;
    }
  }
}

/// \return whether \p x and \p y, two typed functions, name a parameter
///   differently.
bool paramNamesDiffer(
    const flow::TypedFunctionType *x,
    const flow::TypedFunctionType *y) {
  for (size_t i = 0; i < x->getParams().size(); ++i) {
    if (x->getParams()[i].name != y->getParams()[i].name)
      return true;
  }
  return false;
}

/// \return whether \p x and \p y list the same types in another order.
bool isReorder(llvh::ArrayRef<flow::Type *> x, llvh::ArrayRef<flow::Type *> y) {
  if (x.equals(y))
    return false;
  std::vector<flow::Type *> xs(x.begin(), x.end());
  std::vector<flow::Type *> ys(y.begin(), y.end());
  std::sort(xs.begin(), xs.end(), std::less<flow::Type *>());
  std::sort(ys.begin(), ys.end(), std::less<flow::Type *>());
  return xs == ys;
}

/// For seeds 1-20, every pair of types of the random graph that equals()
/// finds equal hashes alike. Asserted coverage, summed over the seeds: at
/// least 20 equal pairs of distinct types of each case of the consistency
/// argument below, every node of copy 3 equal to its copy-0 counterpart, and
/// at least 90% of the unequal pairs hash apart. (Fails when parameter names
/// are hashed, looping arms in order, or node parts by their pointers: copy
/// 3 shares no node with copy 0.)
TEST(FlowTypeHashTest, EqualTypesHashAlike) {
  /// Equal pairs of exact objects with an indexer.
  unsigned indexedObjects = 0;
  /// Equal pairs of tuples.
  unsigned tuples = 0;
  /// Equal pairs of functions with 'this'.
  unsigned functionsWithThis = 0;
  /// Equal pairs of functions without 'this' that name a parameter
  /// differently.
  unsigned renamedParams = 0;
  /// Equal pairs of unions that list the same looping arms in another order.
  unsigned reorderedUnions = 0;
  /// Equal pairs of a copy-0 node and its copy-3 counterpart.
  unsigned ownCounterparts = 0;
  /// Unequal pairs.
  unsigned unequal = 0;
  /// Unequal pairs that hash apart.
  unsigned apart = 0;

  for (unsigned seed = 1; seed <= 20; ++seed) {
    flow::FlowContext fc;
    FlowTypeBuilder b{fc};
    std::vector<flow::Type *> types = buildRandomGraph(fc, b, seed);
    StructuralTypeHasher hasher;
    std::vector<uint64_t> hashes{};
    for (flow::Type *t : types)
      hashes.push_back(hasher.hash(t->info));

    for (size_t i = 0; i < types.size(); ++i) {
      for (size_t j = i + 1; j < types.size(); ++j) {
        const flow::TypeInfo *x = types[i]->info;
        const flow::TypeInfo *y = types[j]->info;
        if (!x->equals(y)) {
          ++unequal;
          apart += hashes[i] != hashes[j];
          continue;
        }
        EXPECT_EQ(hashes[i], hashes[j])
            << "seed " << seed << ", types " << i << " and " << j;
        ownCounterparts += i >= graphIndex(0, 0) && i < graphIndex(1, 0) &&
            j == i + graphIndex(3, 0) - graphIndex(0, 0);
        if (auto *ox = llvh::dyn_cast<flow::ExactObjectType>(x)) {
          indexedObjects += ox->hasIndexer();
        } else if (llvh::isa<flow::TupleType>(x)) {
          ++tuples;
        } else if (auto *fx = llvh::dyn_cast<flow::TypedFunctionType>(x)) {
          auto *fy = llvh::cast<flow::TypedFunctionType>(y);
          if (fx->getThisParam())
            ++functionsWithThis;
          else
            renamedParams += paramNamesDiffer(fx, fy);
        } else if (auto *ux = llvh::dyn_cast<flow::UnionType>(x)) {
          auto *uy = llvh::cast<flow::UnionType>(y);
          reorderedUnions +=
              isReorder(ux->getLoopingTypes(), uy->getLoopingTypes());
        }
      }
    }
  }

  EXPECT_GE(indexedObjects, 20u);
  EXPECT_GE(tuples, 20u);
  EXPECT_GE(functionsWithThis, 20u);
  EXPECT_GE(renamedParams, 20u);
  EXPECT_GE(reorderedUnions, 20u);
  EXPECT_EQ(ownCounterparts, 20 * kNumNodes);
  EXPECT_GE(apart * 10, unequal * 9)
      << apart << " of " << unequal << " unequal pairs hash apart";
}

/// A chain and a cycle of 100,000 objects X_i = {+tag: i, +next: X_(i+1)}
/// hash without overflowing the C++ stack, and the values of each are spread:
/// at most 20 repeat (uniform 64-bit hashes would almost surely not repeat).
/// (Fails when the walk recurses, by a stack overflow in an ASan Debug
/// build.)
TEST(FlowTypeHashTest, DeepChainAndCycle) {
  constexpr unsigned n = 100000;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  std::vector<flow::Type *> chain(n + 1);
  chain[n] = b.number();
  for (unsigned i = n; i-- != 0;) {
    chain[i] = b.object(
        {readOnly(b, "tag", b.numLit(i)), readOnly(b, "next", chain[i + 1])});
  }
  std::vector<flow::Type *> cycle(n);
  for (flow::Type *&t : cycle)
    t = b.forward();
  for (unsigned i = 0; i < n; ++i) {
    b.define(
        cycle[i],
        fc.createExactObject(
            {readOnly(b, "tag", b.numLit(i)),
             readOnly(b, "next", cycle[(i + 1) % n])}));
  }

  StructuralTypeHasher hasher;
  std::vector<uint64_t> chainHashes{};
  std::vector<uint64_t> cycleHashes{};
  for (unsigned i = 0; i < n; ++i) {
    chainHashes.push_back(hasher.hash(chain[i]->info));
    cycleHashes.push_back(hasher.hash(cycle[i]->info));
  }
  EXPECT_LE(countRepeats(chainHashes), 20u);
  EXPECT_LE(countRepeats(cycleHashes), 20u);
}

#ifdef NDEBUG
/// Outside the domain, a Release build hashes without a crash, and each type
/// alike in two hashers: an uncanonicalized union U = number | O with O =
/// {+back: U}, and an object that reaches U, a function with no return type
/// and a forward type that is never defined. (Fails by a crash when the walk
/// reads a missing Type or TypeInfo.)
TEST(FlowTypeHashTest, OutOfDomainHashesInRelease) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  flow::Type *u = b.forward();
  flow::Type *o = b.object({readOnly(b, "back", u)});
  b.define(u, fc.createNonCanonicalizedUnion({b.number(), o}));
  flow::Type *noReturn = b.fn(nullptr, {FlowTypeBuilder::param(u)});
  flow::Type *t = b.object(
      {readOnly(b, "u", u),
       readOnly(b, "f", noReturn),
       readOnly(b, "x", b.forward())});

  StructuralTypeHasher first;
  uint64_t hu = first.hash(u->info);
  uint64_t ht = first.hash(t->info);
  StructuralTypeHasher second;
  EXPECT_EQ(second.hash(t->info), ht);
  EXPECT_EQ(second.hash(u->info), hu);
}
#endif // NDEBUG

// The death tests rely on an assertion firing.
#ifndef NDEBUG
/// A type that reaches a union that is not canonicalized is outside the
/// domain, where equals() is not an equivalence.
TEST(FlowTypeHashDeathTest, UncanonicalizedUnionAsserts) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  flow::Type *u =
      fc.createType(fc.createNonCanonicalizedUnion({b.number(), b.string()}));
  flow::Type *t = b.object({readOnly(b, "u", u)});
  StructuralTypeHasher hasher;
  EXPECT_DEATH_IF_SUPPORTED(
      hasher.hash(t->info), "Assertion.*the union is not canonicalized");
}

/// A type that reaches a part with no TypeInfo is outside the domain.
TEST(FlowTypeHashDeathTest, MissingInfoAsserts) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  flow::Type *t = b.object({readOnly(b, "x", b.forward())});
  StructuralTypeHasher hasher;
  EXPECT_DEATH_IF_SUPPORTED(
      hasher.hash(t->info), "Assertion.*part of the type has no TypeInfo");
}
#endif // !NDEBUG

} // namespace
