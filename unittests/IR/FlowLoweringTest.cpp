/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IRGen/FlowTypeLowering.h"
#include "hermes/Sema/FlowRelation.h"

#include "FlowTypeBuilder.h"

#include "llvh/ADT/STLExtras.h"
#include "llvh/Support/raw_ostream.h"

#include "gtest/gtest.h"

#include <string>

using namespace hermes;
using hermes::flow::FlowRelation;
using hermes::irgen::FlowTypeLowering;
using hermes::unittest::FlowTypeBuilder;

namespace {

/// \return \p t printed by \p tc.
std::string printType(const TypeContext &tc, Type t) {
  std::string s;
  llvh::raw_string_ostream os{s};
  tc.print(os, t);
  return os.str();
}

/// \return whether \p arm is an arm of \p t, or \p t itself if it is not a
///   union.
bool hasArm(const TypeContext &tc, Type t, Type arm) {
  for (Type a : tc.arms(t)) {
    if (a == arm)
      return true;
  }
  return false;
}

/// \return the type of the field \p name of the exact object \p obj.
Type fieldType(const TypeContext &tc, Type obj, Identifier name) {
  for (const ExactObjectField &f : tc.getExactObjectFields(obj)) {
    if (f.name == name)
      return f.type;
  }
  ADD_FAILURE() << printType(tc, obj) << " has no field " << name.c_str();
  return Type::createNoType();
}

/// The recursive Flow types of the lowering-order test, with a TypeContext and
/// a lowering of their own, so that a test case starts from a lowering that has
/// lowered none of them.
class RecursiveFlowTypes {
 public:
  flow::FlowContext fc{};
  TypeContext tc{};
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};

  /// `type F = (x: number) => F`, built twice: Flow-equal, not identical.
  flow::Type *f1{};
  flow::Type *f2{};
  /// `G1 = (x: number) => G2` and `G2 = (x: number) => G1`: Flow-equal to
  /// each other and, co-inductively, to F1 and F2.
  flow::Type *g1{};
  flow::Type *g2{};
  /// `(x: F2) => F1`
  flow::Type *h{};

  RecursiveFlowTypes() {
    f1 = selfReturning();
    f2 = selfReturning();
    g1 = b.forward();
    g2 = b.forward();
    b.define(g1, b.fn(g2, {b.param(b.number())})->info);
    b.define(g2, b.fn(g1, {b.param(b.number())})->info);
    h = b.fn(f1, {b.param(f2)});
  }

  /// \return the lowering of \p t.
  Type lower(flow::Type *t) {
    return lowering.lower(t);
  }

 private:
  /// \return a new `(x: number) => F` whose return type F is itself.
  flow::Type *selfReturning() {
    flow::Type *f = b.forward();
    b.define(f, b.fn(f, {b.param(b.number())})->info);
    return f;
  }
};

/// DS9's recursive tagged union, with a TypeContext and a lowering of their
/// own, so that a test case lowers it first in a fresh context:
///   type Expr = {op: "neg", arg: Expr} | {op: "not", arg: Expr}
///             | {op: "num", val: number}
/// The literal tags lower to string, so the two unary variants lower to the
/// same structure under two reserved ids, which are equivalent.
class ExprFlowTypes {
 public:
  /// The context of the Flow types.
  flow::FlowContext fc{};
  /// The context of their lowerings.
  TypeContext tc{};
  /// Builds the Flow types.
  FlowTypeBuilder b{fc};
  /// Lowers them into tc.
  FlowTypeLowering lowering{tc, fc};

  /// Expr and its variants.
  flow::Type *expr{};
  flow::Type *neg{};
  flow::Type *notExpr{};
  flow::Type *num{};

  ExprFlowTypes() {
    auto field = [this](const char *name, flow::Type *t) {
      return flow::ExactObjectType::Field(b.ident(name), t);
    };
    expr = b.forward();
    neg = b.object({field("op", b.strLit("neg")), field("arg", expr)});
    notExpr = b.object({field("op", b.strLit("not")), field("arg", expr)});
    num = b.object({field("op", b.strLit("num")), field("val", b.number())});
    b.define(expr, b.unionOf({num}, {neg, notExpr})->info);
  }
};

TEST(FlowLoweringTest, LowersWithoutModuleOrAST) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  auto print = [&](Type t) { return printType(tc, t); };

  EXPECT_EQ(lowering.lower(b.number()), Type::createNumber());

  EXPECT_EQ(
      print(lowering.lower(
          b.fn(b.boolean(), {b.param(b.number()), b.param(b.string(), true)}))),
      "function((number, string=) => boolean)");

  // type F = (x: number) => F | null
  flow::Type *f = b.forward();
  b.define(f, b.fn(b.unionOf({b.nullTy()}, {f}), {b.param(b.number())})->info);
  EXPECT_EQ(print(lowering.lower(f)), "function((number) => null|^1)");

  EXPECT_EQ(print(lowering.lower(b.array(b.number()))), "array(number)");

  // An exact-object field keeps its variance (DS6).
  EXPECT_EQ(
      print(lowering.lower(b.object({flow::ExactObjectType::Field(
          b.ident("x"), b.number(), flow::FieldVariance::ReadOnly)}))),
      "exactObject(+x: number)");

  flow::Type *g1 = b.fn(b.string(), {b.param(b.number())});
  flow::Type *g2 = b.fn(b.string(), {b.param(b.number())});
  ASSERT_NE(g1->info, g2->info);
  EXPECT_EQ(lowering.lower(g1), lowering.lower(g2));
}

/// The integer types lower to the IR types of the JS numbers in their ranges.
TEST(FlowLoweringTest, IntegerTypes) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};

  EXPECT_EQ(lowering.lower(b.i32()), Type::createInt32());
  EXPECT_EQ(lowering.lower(b.u32()), Type::createUint32());
  EXPECT_EQ(
      lowering.lower(b.unionOf({b.u32(), b.nullTy()})),
      tc.unionTy(Type::createUint32(), Type::createNull()));
  // The numbers of the other arm absorb the integers.
  EXPECT_EQ(
      lowering.lower(b.unionOf({b.u32(), b.cptr()})), Type::createNumber());
  EXPECT_EQ(
      lowering.lower(b.array(b.i32())), tc.createArray(Type::createInt32()));
}

TEST(FlowLoweringTest, EmptyLowersToNoType) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  auto print = [&](Type t) { return printType(tc, t); };

  EXPECT_TRUE(lowering.lower(b.empty()).isNoType());
  // A field of type empty has no literal default, which
  // getDefaultInitValue relies on (mutation: NoType not IDZ in isIDZType).
  EXPECT_TRUE(tc.isIDZType(lowering.lower(b.empty())));
  EXPECT_EQ(
      lowering.lower(b.unionOf({b.empty(), b.number()})), Type::createNumber());
  EXPECT_EQ(
      print(lowering.lower(b.fn(b.empty(), {b.param(b.number())}))),
      "function((number) => notype)");

  // NoType does not include undefined, so the parameter stays required.
  Type takesEmpty = lowering.lower(b.fn(b.voidTy(), {b.param(b.empty())}));
  EXPECT_EQ(print(takesEmpty), "function((notype) => undefined)");
  EXPECT_FALSE(tc.getFunctionParams(takesEmpty)[0].isOptional);
}

// A class value lowers to the nominal constructor kind of its class, whether
// or not the class has an explicit constructor (DS8).
TEST(FlowLoweringTest, ClassConstructorLowersToNominalKind) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  auto print = [&](Type t) { return printType(tc, t); };

  // class A { constructor(x: number) {} }; class B extends A {}
  flow::Type *a = b.clsWithCtor(
      b.ident("A"), nullptr, {FlowTypeBuilder::param(b.number())});
  flow::Type *bClass = b.cls(b.ident("B"), a);
  Type ctorA = lowering.lower(FlowTypeBuilder::ctor(a));
  Type ctorB = lowering.lower(FlowTypeBuilder::ctor(bClass));

  EXPECT_EQ(ctorA, tc.createClassConstructor(lowering.lower(a)));
  EXPECT_EQ(print(ctorA), "classConstructor(A)");
  EXPECT_EQ(ctorB, tc.createClassConstructor(lowering.lower(bClass)));
  EXPECT_TRUE(tc.isSubsetOf(ctorB, ctorA));
  EXPECT_FALSE(tc.isSubsetOf(ctorA, ctorB));
  EXPECT_EQ(
      print(lowering.lower(FlowTypeBuilder::ctor(b.array(b.number())))),
      "classConstructor(array(number))");
}

TEST(FlowLoweringTest, RecursiveDedupIsOrderIndependent) {
  {
    SCOPED_TRACE("premise: Flow-equal, not identical");
    RecursiveFlowTypes t;
    ASSERT_NE(t.f1->info, t.f2->info);
    ASSERT_TRUE(t.f1->info->equals(t.f2->info));
    ASSERT_TRUE(t.g1->info->equals(t.g2->info));
    ASSERT_TRUE(t.g1->info->equals(t.f1->info));
  }

  {
    SCOPED_TRACE("F1, then F2");
    RecursiveFlowTypes t;
    Type f1 = t.lower(t.f1);
    Type f2 = t.lower(t.f2);
    EXPECT_EQ(f1, f2);
  }

  {
    SCOPED_TRACE("F2, then F1");
    RecursiveFlowTypes t;
    Type f2 = t.lower(t.f2);
    Type f1 = t.lower(t.f1);
    EXPECT_EQ(f1, f2);
  }

  {
    SCOPED_TRACE("tuple([F1, F2])");
    RecursiveFlowTypes t;
    Type tuple = t.lower(t.b.tuple({t.f1, t.f2}));
    ASSERT_EQ(t.tc.getTupleElements(tuple).size(), 2u);
    Type elem0 = t.tc.getTupleElements(tuple)[0];
    Type elem1 = t.tc.getTupleElements(tuple)[1];
    EXPECT_EQ(elem0, elem1);
    EXPECT_EQ(t.lower(t.f1), elem0);
    EXPECT_EQ(t.lower(t.f2), elem0);
  }

  {
    SCOPED_TRACE("G1, then F1");
    RecursiveFlowTypes t;
    Type g1 = t.lower(t.g1);
    Type f1 = t.lower(t.f1);
    EXPECT_EQ(g1, f1);
    EXPECT_EQ(t.lower(t.g2), g1);
    EXPECT_EQ(t.lower(t.f2), g1);
  }

  {
    SCOPED_TRACE("F1, then G1");
    RecursiveFlowTypes t;
    Type f1 = t.lower(t.f1);
    Type g1 = t.lower(t.g1);
    EXPECT_EQ(g1, f1);
    EXPECT_EQ(t.lower(t.g2), f1);
    EXPECT_EQ(t.lower(t.f2), f1);
  }

  {
    SCOPED_TRACE("H, then F1");
    RecursiveFlowTypes t;
    Type h = t.lower(t.h);
    Type f1 = t.lower(t.f1);
    EXPECT_EQ(t.tc.getFunctionParamType(h, 0), t.tc.getFunctionReturn(h));
    EXPECT_EQ(t.tc.getFunctionReturn(h), f1);
    EXPECT_EQ(t.lower(t.f2), f1);
  }
}

/// The unions of DS9's Expr keep one arm of the two equivalent unary
/// variants, the smaller id, wherever the variants are filled when the union
/// normalizes.
TEST(FlowLoweringTest, ExprVariantsMerge) {
  ExprFlowTypes t;
  TypeContext &tc = t.tc;
  Type exprTy = t.lowering.lower(t.expr);
  Type negTy = t.lowering.lower(t.neg);
  Type notTy = t.lowering.lower(t.notExpr);
  Type numTy = t.lowering.lower(t.num);
  ASSERT_NE(negTy, notTy);
  EXPECT_TRUE(tc.equivalent(negTy, notTy));
  Type first = negTy.getRawId() < notTy.getRawId() ? negTy : notTy;

  // Lowering builds the top-level union in one normalization of its three
  // lowered arms (TypeContext::unionOf), which keeps num and, of the two
  // equivalent unary variants, the smaller id: the variant lowered first,
  // which was reserved first.
  EXPECT_EQ(tc.countKinds(exprTy), 2u) << printType(tc, exprTy);
  EXPECT_TRUE(hasArm(tc, exprTy, numTy));
  EXPECT_TRUE(hasArm(tc, exprTy, first));

  // The union in the arg fields was built while the unary variants were
  // unfilled, so it keeps both; it is equivalent to the top-level union.
  Type argTy = fieldType(tc, negTy, t.b.ident("arg"));
  EXPECT_EQ(tc.countKinds(argTy), 3u) << printType(tc, argTy);
  EXPECT_TRUE(tc.equivalent(argTy, exprTy));

  // A union built from it normalizes across its stale arms and keeps the
  // smaller id (mutations: normalization dropping both equivalent arms: 2
  // arms; comparing only the arms of different operands: 4 arms; keeping the
  // larger id: the smaller one is not an arm).
  Type joined = tc.unionTy(argTy, Type::createString());
  EXPECT_EQ(tc.countKinds(joined), 3u) << printType(tc, joined);
  EXPECT_TRUE(hasArm(tc, joined, first));
}

/// DS9's Expr in a fresh context. Its looping union gives the differential
/// test no oracle, so soundness and monotonicity are asserted here, over the
/// sixteen ordered pairs of Expr and its variants. Flow is cast-free on the
/// four diagonal pairs and on each variant into Expr. The IR also relates the
/// two unary variants, both ways, through the literal merge (DS3: "neg" and
/// "not" both lower to string). Expr into a variant, and num against a unary
/// variant (other field names), are false in both. Mutations: memoize
/// unresolved answers (lowering asks for Not against Neg while Neg is
/// unfilled, and the memoized answer by id keeps the two merge pairs false);
/// drop both of two equivalent arms in union normalization (the one
/// normalization of the top-level union keeps only Num, so Expr flows into
/// Num and the unary variants do not flow into Expr; ExprVariantsMerge fails
/// too). An equivalence that holds for any two types leaves all sixteen
/// answers as they are: Expr into Neg does not reach it, since the
/// pre-filter rejects Expr's num arm on the field names first.
TEST(FlowLoweringTest, ExprRelations) {
  ExprFlowTypes t;
  FlowRelation rel{t.fc};
  struct Named {
    const char *name;
    flow::Type *flowType;
    Type irType;
  };
  // Expr is lowered first.
  Named types[] = {
      {"Expr", t.expr, t.lowering.lower(t.expr)},
      {"Neg", t.neg, t.lowering.lower(t.neg)},
      {"Not", t.notExpr, t.lowering.lower(t.notExpr)},
      {"Num", t.num, t.lowering.lower(t.num)},
  };
  auto isUnary = [&t](const Named &x) {
    return x.flowType == t.neg || x.flowType == t.notExpr;
  };
  for (const Named &a : types) {
    for (const Named &b : types) {
      SCOPED_TRACE(std::string(a.name) + " into " + b.name);
      bool flow =
          rel.canAFlowIntoB(a.flowType, b.flowType).canFlowWithoutCast();
      bool ir = t.tc.isSubsetOf(a.irType, b.irType);
      bool flowExpected = &a == &b || b.flowType == t.expr;
      bool merge = isUnary(a) && isUnary(b);
      EXPECT_EQ(flow, flowExpected);
      EXPECT_EQ(ir, flowExpected || merge);
      // Monotonicity: a cast-free flow is an IR subtype.
      EXPECT_TRUE(!flow || ir);
      // Soundness: an IR subtype that Flow rejects is a recorded merge.
      EXPECT_TRUE(!ir || flow || merge);
    }
  }
}

/// DS10's union built before a fill, which needs read-only covariance,
/// lowered first in a fresh context:
///   type U = {+n: U} | {+n: mixed}
/// While the arm A = {+n: U} is lowered, the inner U is built from the
/// reserved A and M = {+n: any}, and keeps both arms; at the top, after A's
/// fill, A is a subtype of M, and U lowers to M. Mutations: memoize unresolved
/// answers (A against M, answered by id before A's fill, keeps both arms at
/// the top); compare only the arms of different operands when normalizing a
/// union (the inner union joined with number keeps three arms).
TEST(FlowLoweringTest, ReadonlyUnionAfterFill) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  auto readOnlyN = [&b](flow::Type *t) {
    return b.object({flow::ExactObjectType::Field(
        b.ident("n"), t, flow::FieldVariance::ReadOnly)});
  };
  flow::Type *u = b.forward();
  flow::Type *a = readOnlyN(u);
  flow::Type *m = readOnlyN(b.mixed());
  b.define(u, b.unionOf({m}, {a})->info);

  Type uTy = lowering.lower(u);
  EXPECT_EQ(printType(tc, uTy), "exactObject(+n: any)");

  // Lowered again, A is the entry reserved for it, which the inner union
  // refers to.
  Type aTy = lowering.lower(a);
  Type inner = fieldType(tc, aTy, b.ident("n"));
  EXPECT_TRUE(hasArm(tc, inner, aTy)) << printType(tc, inner);
  EXPECT_EQ(tc.countKinds(inner), 2u) << printType(tc, inner);
  EXPECT_TRUE(tc.equivalent(inner, uTy));

  Type joined = tc.unionTy(inner, Type::createNumber());
  EXPECT_EQ(tc.countKinds(joined), 2u) << printType(tc, joined);
  EXPECT_TRUE(hasArm(tc, joined, uTy));
  EXPECT_TRUE(hasArm(tc, joined, Type::createNumber()));

  // U's looping union gives the differential test no oracle, so soundness
  // and monotonicity are asserted here, over the nine ordered pairs of A, M
  // and U. Flow is cast-free on all of them but M into A and U into A (mixed
  // flows into no arm of U), and the IR answers the same: no recorded merge
  // is involved. Mutation: read-only fields compared as invariant, under
  // which A is not a subtype of M, so A into M fails monotonicity (and so
  // does U into M, since U keeps both arms).
  FlowRelation rel{fc};
  struct Named {
    const char *name;
    flow::Type *flowType;
    Type irType;
  };
  Named types[] = {
      {"A", a, aTy},
      {"M", m, lowering.lower(m)},
      {"U", u, uTy},
  };
  for (const Named &x : types) {
    for (const Named &y : types) {
      SCOPED_TRACE(std::string(x.name) + " into " + y.name);
      bool flow =
          rel.canAFlowIntoB(x.flowType, y.flowType).canFlowWithoutCast();
      bool ir = tc.isSubsetOf(x.irType, y.irType);
      bool expected = &x == &y || y.flowType != a;
      EXPECT_EQ(flow, expected);
      EXPECT_EQ(ir, expected);
      // Monotonicity and soundness.
      EXPECT_TRUE(!flow || ir);
      EXPECT_TRUE(!ir || flow);
    }
  }
}

TEST(FlowLoweringTest, BuilderUnionOfFlattensArms) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};

  flow::Type *nested =
      b.unionOf({b.unionOf({b.number(), b.string()}), b.voidTy()});
  auto *nestedUnion = llvh::cast<flow::UnionType>(nested->info);
  ASSERT_EQ(nestedUnion->getNonLoopingTypes().size(), 3u);
  EXPECT_TRUE(nested->info->equals(
      b.unionOf({b.number(), b.string(), b.voidTy()})->info));

  flow::Type *u = b.forward();
  flow::Type *twice =
      b.unionOf({b.unionOf({b.number()}, {u}), b.unionOf({b.string()}, {u})});
  auto *twiceUnion = llvh::cast<flow::UnionType>(twice->info);
  EXPECT_EQ(twiceUnion->getNonLoopingTypes().size(), 2u);
  ASSERT_EQ(twiceUnion->getLoopingTypes().size(), 1u);
  EXPECT_EQ(twiceUnion->getLoopingTypes()[0], u);
}

TEST(FlowLoweringTest, BuilderUnionOfDropsEqualLoopingArms) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  auto readOnly = [&b](flow::Type *t) {
    return b.object({flow::ExactObjectType::Field(
        b.ident("n"), t, flow::FieldVariance::ReadOnly)});
  };

  // The looping arms reach forward types that are not defined yet, so they
  // are compared only once U and V are defined: {+n: U} and {+n: V} are then
  // different, and the two copies of {+n: U} equal. V = {+m: V} is
  // recursive, so {+n: V} reaches a cycle.
  flow::Type *u = b.forward();
  flow::Type *v = b.forward();
  flow::Type *mixedArm = readOnly(b.mixed());
  flow::Type *uArm = readOnly(u);
  flow::Type *distinct = b.unionOf({mixedArm}, {uArm, readOnly(v)});
  flow::Type *equal = b.unionOf({mixedArm}, {uArm, readOnly(u)});
  b.define(u, distinct->info);
  b.define(
      v,
      fc.createExactObject({flow::ExactObjectType::Field(
          b.ident("m"), v, flow::FieldVariance::ReadOnly)}));

  EXPECT_EQ(
      llvh::cast<flow::UnionType>(distinct->info)->getLoopingTypes().size(),
      2u);
  EXPECT_EQ(
      llvh::cast<flow::UnionType>(equal->info)->getLoopingTypes().size(), 1u);
}

TEST(FlowLoweringTest, BuilderArrayCachesByFlowEquality) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};

  flow::Type *e1 = b.fn(b.string(), {b.param(b.number())});
  flow::Type *e2 = b.fn(b.string(), {b.param(b.number())});
  ASSERT_NE(e1->info, e2->info);
  ASSERT_TRUE(e1->info->equals(e2->info));
  EXPECT_EQ(b.array(e1), b.array(e2));
  EXPECT_EQ(lowering.lower(b.array(e1)), lowering.lower(b.array(e2)));

  EXPECT_NE(b.array(b.number()), b.array(b.string()));

  flow::Type *f1 = b.forward();
  flow::Type *f2 = b.forward();
  EXPECT_NE(b.array(f1), b.array(f2));
  EXPECT_EQ(b.array(f1), b.array(f1));

  // type T1 = Array<{next: T1}>; type T2 = Array<{next: T2}>: an element that
  // reaches an undefined forward type is not compared, so each is a class of
  // its own.
  auto nextArray = [&b]() {
    flow::Type *t = b.forward();
    b.define(
        t,
        b.array(b.object({flow::ExactObjectType::Field(b.ident("next"), t)}))
            ->info);
    return t;
  };
  flow::Type *t1 = nextArray();
  flow::Type *t2 = nextArray();
  EXPECT_NE(t1->info, t2->info);
}

/// A Flow union is lowered once: a second lowering of it, or of a Flow-equal
/// union, normalizes nothing (mutations: no cache of lowered unions; a cache
/// keyed by pointer).
TEST(FlowLoweringTest, UnionLoweringIsCached) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  auto variants = [&b]() {
    llvh::SmallVector<flow::Type *, 4> arms;
    for (const char *name : {"f0", "f1", "f2"}) {
      arms.push_back(
          b.object({flow::ExactObjectType::Field(b.ident(name), b.number())}));
    }
    return b.unionOf(arms);
  };
  flow::Type *u1 = variants();
  flow::Type *u2 = variants();
  ASSERT_NE(u1->info, u2->info);

  Type t = lowering.lower(u1);
  EXPECT_EQ(tc.countKinds(t), 3u);
  uint64_t before = tc.testUnionLeafChecks();
  EXPECT_EQ(lowering.lower(u1), t);
  EXPECT_EQ(lowering.lower(u2), t);
  EXPECT_EQ(tc.testUnionLeafChecks(), before);
}

/// DS10's U = {+n: U} | {+n: mixed}: the union lowered while A = {+n: U} is
/// unfilled keeps both arms and is not cached, so U lowers to {+n: any}
/// every time (mutation: cache a lowered union whatever its answers).
TEST(FlowLoweringTest, StaleUnionIsNotCached) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  auto readOnlyN = [&b](flow::Type *t) {
    return b.object({flow::ExactObjectType::Field(
        b.ident("n"), t, flow::FieldVariance::ReadOnly)});
  };
  flow::Type *u = b.forward();
  flow::Type *a = readOnlyN(u);
  b.define(u, b.unionOf({readOnlyN(b.mixed())}, {a})->info);

  EXPECT_EQ(printType(tc, lowering.lower(u)), "exactObject(+n: any)");
  EXPECT_EQ(printType(tc, lowering.lower(u)), "exactObject(+n: any)");
  Type inner = fieldType(tc, lowering.lower(a), b.ident("n"));
  EXPECT_EQ(tc.countKinds(inner), 2u) << printType(tc, inner);
}

/// The depth of the chains of the Deep* tests.
constexpr unsigned kDeepChain = 100000;

/// Lower the chain made by applying \p wrap kDeepChain times to \p leaf
/// (with i = 1..kDeepChain), and expect kDeepChain levels that \p unwrap
/// peels, ending at the lowering of \p leaf. \p unwrap returns NoType for a
/// level that is not what it expects.
void expectDeepChain(
    llvh::function_ref<flow::Type *(FlowTypeBuilder &, double i, flow::Type *)>
        wrap,
    llvh::function_ref<flow::Type *(FlowTypeBuilder &)> leaf,
    llvh::function_ref<Type(const TypeContext &, Type)> unwrap) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  flow::Type *leafTy = leaf(b);
  flow::Type *top = leafTy;
  for (unsigned i = 1; i <= kDeepChain; ++i)
    top = wrap(b, i, top);

  Type level = lowering.lower(top);
  for (unsigned i = kDeepChain; i != 0; --i) {
    level = unwrap(tc, level);
    ASSERT_FALSE(level.isNoType()) << "level " << i;
  }
  EXPECT_EQ(level, lowering.lower(leafTy));
}

/// \return the 'number' singleton of \p b.
flow::Type *numberLeaf(FlowTypeBuilder &b) {
  return b.number();
}

/// \return the read-only exact-object field \p name of type \p t.
flow::ExactObjectType::Field
readOnlyField(FlowTypeBuilder &b, const char *name, flow::Type *t) {
  return flow::ExactObjectType::Field(
      b.ident(name), t, flow::FieldVariance::ReadOnly);
}

/// \return the type of the field \p name of the exact object \p obj, or
///   NoType if \p obj is not an exact object or has no such field.
Type fieldNamed(const TypeContext &tc, Type obj, llvh::StringRef name) {
  if (tc.getKind(obj) != TypeKind::ExactObject)
    return Type::createNoType();
  for (const ExactObjectField &f : tc.getExactObjectFields(obj)) {
    if (f.name.str() == name)
      return f.type;
  }
  return Type::createNoType();
}

/// \return element \p i of the tuple \p t, or NoType if \p t is not a tuple
///   with such an element.
Type tupleElement(const TypeContext &tc, Type t, size_t i) {
  if (tc.getKind(t) != TypeKind::Tuple || i >= tc.getTupleElements(t).size())
    return Type::createNoType();
  return tc.getTupleElements(t)[i];
}

/// \return the type of field \p i of the class instance \p t, or NoType if
///   \p t is not a class instance with such a field.
Type classField(const TypeContext &tc, Type t, size_t i) {
  if (tc.getKind(t) != TypeKind::ClassInstance ||
      i >= tc.getClassFields(t).size())
    return Type::createNoType();
  return tc.getClassFields(t)[i].type;
}

/// \return `{+tag: lit(i), +next: x}`.
flow::Type *taggedNext(FlowTypeBuilder &b, double i, flow::Type *x) {
  return b.object(
      {readOnlyField(b, "tag", b.numLit(i)), readOnlyField(b, "next", x)});
}

// The Deep* tests lower chains of kDeepChain nested Flow types, one or more
// per kind of type whose parts are lowered, each of which overflows the C++
// stack of lowering by recursion on the parts (dz 01a2835a-3648). Each level
// of a chain of objects, functions, tuples or unions carries the distinct
// literal lit(i), before the deeper part in the order in which
// TypeInfo::equals compares parts, so the levels neither hash alike in the
// structural caches nor compare equal down the chain. The levels of a chain
// of Array specializations or classes are distinct by id.

TEST(FlowLoweringTest, DeepObjectChain) {
  expectDeepChain(taggedNext, numberLeaf, [](const TypeContext &tc, Type t) {
    return fieldNamed(tc, t, "next");
  });
}

TEST(FlowLoweringTest, DeepFunctionReturnChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double i, flow::Type *x) {
        return b.fn(x, {FlowTypeBuilder::param(b.numLit(i))});
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) {
        if (tc.getKind(t) != TypeKind::Function)
          return Type::createNoType();
        return tc.getFunctionReturn(t);
      });
}

TEST(FlowLoweringTest, DeepFunctionThisChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double i, flow::Type *x) {
        return b.fn(
            b.voidTy(),
            {FlowTypeBuilder::param(b.numLit(i))},
            b.tuple({b.numLit(i), x}));
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) {
        if (tc.getKind(t) != TypeKind::Function)
          return Type::createNoType();
        return tupleElement(tc, tc.getFunctionThis(t), 1);
      });
}

TEST(FlowLoweringTest, DeepFunctionParamChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double i, flow::Type *x) {
        return b.fn(
            b.voidTy(),
            {FlowTypeBuilder::param(b.numLit(i)), FlowTypeBuilder::param(x)});
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) {
        if (tc.getKind(t) != TypeKind::Function ||
            tc.getFunctionParams(t).size() < 2)
          return Type::createNoType();
        return tc.getFunctionParamType(t, 1);
      });
}

TEST(FlowLoweringTest, DeepTupleChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double i, flow::Type *x) {
        return b.tuple({b.numLit(i), x});
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) { return tupleElement(tc, t, 1); });
}

TEST(FlowLoweringTest, DeepArrayChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double, flow::Type *x) { return b.newArray(x); },
      numberLeaf,
      [](const TypeContext &tc, Type t) {
        if (tc.getKind(t) != TypeKind::Array)
          return Type::createNoType();
        return tc.getArrayElementType(t);
      });
}

TEST(FlowLoweringTest, DeepUnionChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double i, flow::Type *x) {
        return b.unionOf({b.numLit(i), taggedNext(b, i, x)});
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) {
        if (tc.countKinds(t) != 2)
          return Type::createNoType();
        for (Type arm : tc.arms(t)) {
          if (tc.getKind(arm) == TypeKind::ExactObject)
            return fieldNamed(tc, arm, "next");
        }
        return Type::createNoType();
      });
}

TEST(FlowLoweringTest, DeepClassFieldChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double, flow::Type *x) {
        return b.clsWithFields(b.ident("C"), {{b.ident("next"), x}});
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) { return classField(tc, t, 0); });
}

TEST(FlowLoweringTest, DeepSuperclassChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double, flow::Type *x) {
        return b.cls(b.ident("C"), x);
      },
      [](FlowTypeBuilder &b) { return b.cls(b.ident("R"), nullptr); },
      [](const TypeContext &tc, Type t) {
        if (tc.getKind(t) != TypeKind::ClassInstance)
          return Type::createNoType();
        return tc.getClassSuperType(t);
      });
}

TEST(FlowLoweringTest, DeepClassConstructorChain) {
  expectDeepChain(
      [](FlowTypeBuilder &b, double, flow::Type *x) {
        return FlowTypeBuilder::ctor(
            b.clsWithFields(b.ident("C"), {{b.ident("f"), x}}));
      },
      numberLeaf,
      [](const TypeContext &tc, Type t) {
        if (tc.getKind(t) != TypeKind::ClassConstructor)
          return Type::createNoType();
        return classField(tc, tc.getClassConstructorInstance(t), 0);
      });
}

/// Lowering takes the parts of a type in the order of the recursion it
/// replaces: a function's return, 'this', then its params; a class's
/// superclass, then its own reserved entry, then its fields; a union's arms
/// in order. Each part here is a fresh structural or class type, which gets
/// the next IR id when it is lowered, so the ids record that order.
TEST(FlowLoweringTest, PartsLowerInOrder) {
  {
    SCOPED_TRACE("function");
    flow::FlowContext fc;
    TypeContext tc;
    FlowTypeBuilder b{fc};
    FlowTypeLowering lowering{tc, fc};
    Type f = lowering.lower(b.fn(
        b.tuple({b.boolean()}),
        {FlowTypeBuilder::param(b.tuple({b.number()})),
         FlowTypeBuilder::param(b.tuple({b.nullTy()}))},
        b.tuple({b.string()})));
    EXPECT_LT(
        tc.getFunctionReturn(f).getRawId(), tc.getFunctionThis(f).getRawId());
    EXPECT_LT(
        tc.getFunctionThis(f).getRawId(),
        tc.getFunctionParamType(f, 0).getRawId());
    EXPECT_LT(
        tc.getFunctionParamType(f, 0).getRawId(),
        tc.getFunctionParamType(f, 1).getRawId());
  }

  {
    SCOPED_TRACE("class");
    flow::FlowContext fc;
    TypeContext tc;
    FlowTypeBuilder b{fc};
    FlowTypeLowering lowering{tc, fc};
    flow::Type *base = b.cls(b.ident("B"), nullptr);
    Type c = lowering.lower(b.clsWithFields(
        b.ident("C"), {{b.ident("f"), b.tuple({b.boolean()})}}, base));
    ASSERT_EQ(tc.getClassSuperType(c), lowering.lower(base));
    EXPECT_LT(tc.getClassSuperType(c).getRawId(), c.getRawId());
    EXPECT_LT(c.getRawId(), tc.getClassFields(c)[0].type.getRawId());
  }

  {
    SCOPED_TRACE("union");
    flow::FlowContext fc;
    TypeContext tc;
    FlowTypeBuilder b{fc};
    FlowTypeLowering lowering{tc, fc};
    flow::Type *u = b.unionOf(
        {b.tuple({b.boolean()}), b.tuple({b.string()}), b.tuple({b.number()})});
    Type lowered = lowering.lower(u);
    ASSERT_EQ(tc.countKinds(lowered), 3u) << printType(tc, lowered);
    // Find the IR arm of each Flow arm, in getTypes() order, by its element,
    // a leaf whose lowering creates no IR type.
    llvh::SmallVector<uint32_t, 3> ids{};
    for (flow::Type *arm : llvh::cast<flow::UnionType>(u->info)->getTypes()) {
      Type elem =
          lowering.lower(llvh::cast<flow::TupleType>(arm->info)->getTypes()[0]);
      for (Type irArm : tc.arms(lowered)) {
        if (tupleElement(tc, irArm, 0) == elem)
          ids.push_back(irArm.getRawId());
      }
    }
    ASSERT_EQ(ids.size(), 3u);
    EXPECT_LT(ids[0], ids[1]);
    EXPECT_LT(ids[1], ids[2]);
  }
}

/// A cycle of kDeepChain exact objects, `T = {+tag: lit(n), +next: {+tag:
/// lit(n - 1), ... {+tag: lit(1), +next: T}}}`: the walk reaches T again at
/// depth kDeepChain, and the entry reserved for T there is the type T lowers
/// to, filled like every other level.
TEST(FlowLoweringTest, DeepCycle) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};
  flow::Type *top = b.forward();
  flow::Type *level = top;
  for (unsigned i = 1; i <= kDeepChain; ++i)
    level = taggedNext(b, i, level);
  b.define(top, level->info);

  Type topTy = lowering.lower(top);
  Type t = topTy;
  for (unsigned i = kDeepChain; i != 0; --i) {
    ASSERT_EQ(tc.getKind(t), TypeKind::ExactObject) << "level " << i;
    ASSERT_EQ(tc.getExactObjectFields(t).size(), 2u) << "level " << i;
    t = fieldNamed(tc, t, "next");
    // Only the last edge closes the cycle, so its length is kDeepChain.
    if (i != 1)
      ASSERT_NE(t, topTy) << "level " << i;
  }
  EXPECT_EQ(t, topTy);
}

// The death tests rely on an assertion firing.
#ifndef NDEBUG
TEST(FlowLoweringDeathTest, EmptyThisAsserts) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};

  // A signature's NoType 'this' means it has no 'this'.
  EXPECT_DEATH_IF_SUPPORTED(
      lowering.lower(b.fn(b.voidTy(), {}, b.empty())),
      "Assertion.*'this' parameter lowered to NoType");
}

/// The 'this' check runs before any parameter is lowered: lowering this
/// parameter is fatal, without the assertion's message.
TEST(FlowLoweringDeathTest, EmptyThisAssertsBeforeParams) {
  flow::FlowContext fc;
  TypeContext tc;
  FlowTypeBuilder b{fc};
  FlowTypeLowering lowering{tc, fc};

  flow::Type *placeholder =
      fc.createType(fc.createInferencePlaceholderArray(b.number()));
  EXPECT_DEATH_IF_SUPPORTED(
      lowering.lower(
          b.fn(b.voidTy(), {FlowTypeBuilder::param(placeholder)}, b.empty())),
      "Assertion.*'this' parameter lowered to NoType");
}
#endif // !NDEBUG

} // namespace
