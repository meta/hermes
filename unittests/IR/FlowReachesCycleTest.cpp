/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// TypeInfo::reachesCycle on cycles, DAGs, each kind of part, unsettled parts,
// placeholders, its cache and deep types.

#include "FlowTypeBuilder.h"

#include "gtest/gtest.h"

#include <vector>

using namespace hermes;
using hermes::unittest::FlowTypeBuilder;

namespace {

/// A field of an exact object type.
using Field = flow::ExactObjectType::Field;

/// A FlowContext and a builder of its types.
class FlowReachesCycleTest : public ::testing::Test {
 protected:
  /// The context that owns the types of the test.
  flow::FlowContext fc_{};
  /// Builds the types of the test in fc_.
  FlowTypeBuilder b_{fc_};

  /// \return t->info->reachesCycle().
  static bool R(const flow::Type *t) {
    return t->info->reachesCycle();
  }

  /// \return the invariant field `name: t`.
  Field field(llvh::StringRef name, flow::Type *t) {
    return {b_.ident(name), t};
  }

  /// \return the exact object `{name: t}`.
  flow::Type *obj1(llvh::StringRef name, flow::Type *t) {
    return b_.object({field(name, t)});
  }

  /// \return a new L = {next: L}.
  flow::Type *makeL() {
    flow::Type *l = b_.forward();
    l->info = obj1("next", l)->info;
    return l;
  }

  /// \return a type of a union whose non-looping arms are \p nonLooping and
  ///   whose looping arms are \p looping, as given.
  flow::Type *canonicalUnion(
      llvh::ArrayRef<flow::Type *> nonLooping,
      llvh::ArrayRef<flow::Type *> looping) {
    flow::UnionType *u = fc_.createNonCanonicalizedUnion({});
    u->setCanonicalTypes(
        llvh::SmallVector<flow::Type *, 4>(
            nonLooping.begin(), nonLooping.end()),
        llvh::SmallVector<flow::Type *, 4>(looping.begin(), looping.end()));
    return fc_.createType(u);
  }

  /// \return a type of a new inference placeholder array of \p elem.
  flow::Type *placeholderArray(flow::Type *elem) {
    return fc_.createType(fc_.createInferencePlaceholderArray(elem));
  }
};

/// L = {next: L} is on a cycle.
TEST_F(FlowReachesCycleTest, OnCycle) {
  EXPECT_TRUE(R(makeL()));
}

/// P = {p: L} is on no cycle but reaches one.
TEST_F(FlowReachesCycleTest, ReachesCycleWithoutBeingOnOne) {
  EXPECT_TRUE(R(obj1("p", makeL())));
}

/// A DAG reaches no cycle, though one query reaches E twice.
TEST_F(FlowReachesCycleTest, Dag) {
  flow::Type *e = obj1("n", b_.number());
  flow::Type *bt = obj1("z", e);
  flow::Type *c = obj1("z", e);
  flow::Type *a = b_.object({field("x", bt), field("y", c)});
  EXPECT_FALSE(R(a));
  EXPECT_FALSE(R(bt));
  EXPECT_FALSE(R(c));
  EXPECT_FALSE(R(e));
}

/// A cycle through each kind of part alone.
TEST_F(FlowReachesCycleTest, EachKindOfPart) {
  // Union arm: U = number | [U], with no looping arm.
  {
    flow::Type *u = b_.forward();
    u->info = canonicalUnion({b_.number(), b_.tuple({u})}, {})->info;
    EXPECT_TRUE(R(u)) << "union arm";
  }
  // Tuple element: T = [T].
  {
    flow::Type *t = b_.forward();
    t->info = b_.tuple({t})->info;
    EXPECT_TRUE(R(t)) << "tuple element";
  }
  // Field: O = {f: O}.
  {
    flow::Type *o = b_.forward();
    o->info = obj1("f", o)->info;
    EXPECT_TRUE(R(o)) << "field";
  }
  // Indexer key: O = {[O]: number}.
  {
    flow::Type *o = b_.forward();
    o->info = b_.objectWithIndexer(o, b_.number())->info;
    EXPECT_TRUE(R(o)) << "indexer key";
  }
  // Indexer value: O = {[string]: O}.
  {
    flow::Type *o = b_.forward();
    o->info = b_.objectWithIndexer(b_.string(), o)->info;
    EXPECT_TRUE(R(o)) << "indexer value";
  }
  // This: F = (this: F) => number.
  {
    flow::Type *f = b_.forward();
    f->info = b_.fn(b_.number(), {}, f)->info;
    EXPECT_TRUE(R(f)) << "this";
  }
  // Parameter: F = (F) => number.
  {
    flow::Type *f = b_.forward();
    f->info = b_.fn(b_.number(), {FlowTypeBuilder::param(f)})->info;
    EXPECT_TRUE(R(f)) << "parameter";
  }
  // Return: F = () => F.
  {
    flow::Type *f = b_.forward();
    f->info = b_.fn(f, {})->info;
    EXPECT_TRUE(R(f)) << "return";
  }
  // Placeholder array element: A = placeholder array of A.
  {
    flow::Type *a = b_.forward();
    a->info = placeholderArray(a)->info;
    EXPECT_TRUE(R(a)) << "placeholder array element";
  }
}

/// A class is a leaf: X = {c: C}, with C a class whose field is of type X.
TEST_F(FlowReachesCycleTest, ClassIsLeaf) {
  flow::Type *x = b_.forward();
  flow::Type *c = b_.clsWithFields(b_.ident("C"), {{b_.ident("x"), x}});
  x->info = obj1("c", c)->info;
  EXPECT_FALSE(R(x));
}

/// A canonical union with a looping arm counts as reaching a cycle, as does
/// every type that reaches it, and that "yes" is not cached: after the
/// union's Type takes its arm's info, P reaches no cycle.
TEST_F(FlowReachesCycleTest, UnionWithAcyclicLoopingArm) {
  flow::Type *arm = obj1("a", b_.number());
  flow::Type *u = canonicalUnion({b_.number()}, {arm});
  flow::Type *p = obj1("u", u);
  EXPECT_TRUE(R(u));
  EXPECT_TRUE(R(p));
  u->info = arm->info;
  EXPECT_FALSE(R(p));
}

/// The marker reached through S twice in one query: S is finished under B1
/// and met again under B2, which must still answer yes. Neither answer is
/// cached.
TEST_F(FlowReachesCycleTest, MarkerReachedTwiceInOneQuery) {
  flow::Type *arm = obj1("a", b_.number());
  flow::Type *u = canonicalUnion({b_.number()}, {arm});
  flow::Type *s = obj1("u", u);
  flow::Type *b1 = obj1("s", s);
  flow::Type *b2 = obj1("s", s);
  flow::Type *d = b_.object({field("x", b1), field("y", b2)});
  EXPECT_TRUE(R(d));
  EXPECT_TRUE(R(b2));
  u->info = arm->info;
  EXPECT_FALSE(R(d));
  EXPECT_FALSE(R(b2));
}

/// Each unsettled part makes the type that reaches it answer yes, and the
/// answer is not cached: settled acyclic, the type answers no; settled to a
/// cycle, yes.
TEST_F(FlowReachesCycleTest, UnsettledPartsAreNotCached) {
  flow::Type *l = makeL();

  // A GenericType part.
  for (bool cyclic : {false, true}) {
    flow::Type *part = fc_.createType(fc_.getGeneric()->info);
    flow::Type *x = obj1("g", part);
    EXPECT_TRUE(R(x)) << "generic";
    part->info = cyclic ? l->info : b_.number()->info;
    EXPECT_EQ(R(x), cyclic) << "generic settled";
  }
  // A forward Type with null info.
  for (bool cyclic : {false, true}) {
    flow::Type *part = b_.forward();
    flow::Type *x = obj1("g", part);
    EXPECT_TRUE(R(x)) << "null info";
    part->info = cyclic ? l->info : b_.number()->info;
    EXPECT_EQ(R(x), cyclic) << "null info settled";
  }
  // A null Type *: X = {g: T}, with T a tuple of a null element, settled by
  // giving T a new tuple.
  for (bool cyclic : {false, true}) {
    flow::Type *part = fc_.createType(fc_.createTuple({nullptr}));
    flow::Type *x = obj1("g", part);
    EXPECT_TRUE(R(x)) << "null Type *";
    part->info = b_.tuple({cyclic ? l : b_.number()})->info;
    EXPECT_EQ(R(x), cyclic) << "null Type * settled";
  }
  // A raw union, settled acyclic by canonicalizing it in place.
  for (bool cyclic : {false, true}) {
    flow::UnionType *raw =
        fc_.createNonCanonicalizedUnion({b_.number(), b_.string()});
    flow::Type *part = fc_.createType(raw);
    flow::Type *x = obj1("g", part);
    EXPECT_TRUE(R(x)) << "raw union";
    if (cyclic) {
      part->info = l->info;
    } else {
      raw->setCanonicalTypes({b_.number(), b_.string()}, {});
    }
    EXPECT_EQ(R(x), cyclic) << "raw union settled";
  }
}

/// A raw union answers yes until it is canonicalized in place, and the
/// generic type answers yes. A placeholder answers no, and a tuple over it
/// answers yes once the placeholder's Type takes L's info.
TEST_F(FlowReachesCycleTest, UnsettledRoots) {
  flow::UnionType *raw =
      fc_.createNonCanonicalizedUnion({b_.number(), b_.string()});
  EXPECT_TRUE(raw->reachesCycle());
  raw->setCanonicalTypes({b_.number(), b_.string()}, {});
  EXPECT_FALSE(raw->reachesCycle());

  EXPECT_TRUE(R(fc_.getGeneric()));

  flow::Type *p = fc_.createType(fc_.getInferencePlaceholderInfo());
  EXPECT_FALSE(R(p));
  EXPECT_FALSE(R(p));
  flow::Type *t = b_.tuple({p});
  p->info = makeL()->info;
  EXPECT_TRUE(R(t));
}

/// A placeholder is a leaf, and an answer that met one is not cached.
TEST_F(FlowReachesCycleTest, PlaceholderIsLeafAndNotCached) {
  flow::Type *p = fc_.createType(fc_.getInferencePlaceholderInfo());
  flow::Type *t = b_.tuple({p});
  EXPECT_FALSE(R(t));
  p->info = makeL()->info;
  EXPECT_TRUE(R(t));
}

/// The edge from a placeholder array to its element is mutable: a cached
/// "yes" of the element does not make X's "yes" cacheable.
TEST_F(FlowReachesCycleTest, PlaceholderArrayEdgeIsMutable) {
  flow::Type *l = makeL();
  EXPECT_TRUE(R(l));
  flow::Type *a = placeholderArray(l);
  flow::Type *x = obj1("a", a);
  EXPECT_TRUE(R(x));
  a->info = b_.array(b_.number())->info;
  EXPECT_FALSE(R(x));
}

/// A cycle through a placeholder array's edge is not stable, so the "yes" of
/// X = {a: A}, with A a placeholder array of X, is not cached.
TEST_F(FlowReachesCycleTest, CycleThroughPlaceholderArrayIsNotStable) {
  flow::Type *x = b_.forward();
  flow::Type *a = placeholderArray(x);
  x->info = obj1("a", a)->info;
  EXPECT_TRUE(R(x));
  a->info = b_.array(b_.number())->info;
  EXPECT_FALSE(R(x));
}

/// A cycle that crosses a placeholder array's edge is not stable, though the
/// back edge leaves an object: X = {a: A}, A a placeholder array of Y,
/// Y = {x: X}. Neither X's nor Y's "yes" is cached.
TEST_F(FlowReachesCycleTest, CycleAcrossPlaceholderArrayEdgeIsNotStable) {
  flow::Type *x = b_.forward();
  flow::Type *y = obj1("x", x);
  flow::Type *a = placeholderArray(y);
  x->info = obj1("a", a)->info;
  EXPECT_TRUE(R(x));
  a->info = b_.array(b_.number())->info;
  EXPECT_FALSE(R(y));
  EXPECT_FALSE(R(x));
}

/// A settled answer is cached both ways: a later change to a part (which
/// Sema never makes to a settled type) does not change it.
TEST_F(FlowReachesCycleTest, SettledAnswerIsCached) {
  flow::Type *f = b_.forward();
  flow::Type *x = obj1("a", f);
  f->info = obj1("n", b_.number())->info;
  EXPECT_FALSE(R(x));
  f->info = makeL()->info;
  EXPECT_FALSE(R(x));

  flow::Type *g = b_.forward();
  flow::Type *k = obj1("next", g);
  g->info = k->info;
  EXPECT_TRUE(R(k));
  g->info = b_.number()->info;
  EXPECT_TRUE(R(k));
}

/// The number of objects in the deep chain and ring.
constexpr unsigned kDeep = 100000;

/// \return the head of kDeep objects {n: next}, each next a forward Type
///   settled to the following object; the last points to \p last, or to the
///   head if \p last is null.
flow::Type *deepChain(FlowTypeBuilder &b, flow::Type *last) {
  flow::Type *head = b.forward();
  flow::Type *cur = head;
  for (unsigned i = 0; i < kDeep; ++i) {
    flow::Type *next = i + 1 == kDeep ? (last ? last : head) : b.forward();
    cur->info = b.object({Field{b.ident("n"), next}})->info;
    cur = next;
  }
  return head;
}

/// A chain of 100,000 objects ending in number is decided in heap memory.
TEST_F(FlowReachesCycleTest, DeepChain) {
  EXPECT_FALSE(R(deepChain(b_, b_.number())));
}

/// The same 100,000 objects closed into a ring.
TEST_F(FlowReachesCycleTest, DeepCycle) {
  EXPECT_TRUE(R(deepChain(b_, nullptr)));
}

} // namespace
