/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/FlowRelation.h"

#include "FlowTypeBuilder.h"

#include "gtest/gtest.h"

#include <string>
#include <vector>

using namespace hermes;
using hermes::flow::FlowRelation;
using hermes::unittest::FlowTypeBuilder;

namespace {

TEST(FlowRelationTest, CallableWithoutChecker) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  FlowRelation relation{fc};

  EXPECT_TRUE(relation.canAFlowIntoB(b.number(), b.any()).canFlowWithoutCast());

  FlowRelation::CanFlowResult anyIntoNumber =
      relation.canAFlowIntoB(b.any(), b.number());
  EXPECT_TRUE(anyIntoNumber.canFlow);
  EXPECT_TRUE(anyIntoNumber.needCheckedCast);

  flow::Type *numberOrString = b.unionOf({b.number(), b.string()});
  // (x: number | string) => number
  flow::Type *wideParam = b.fn(b.number(), {b.param(numberOrString)});
  // (x: number) => number | string
  flow::Type *wideReturn = b.fn(numberOrString, {b.param(b.number())});
  EXPECT_TRUE(
      relation.canAFlowIntoB(wideParam, wideReturn).canFlowWithoutCast());
  EXPECT_FALSE(relation.canAFlowIntoB(wideReturn, wideParam).canFlow);

  // (x: number) => void into (x: number, y: number) => void
  FlowRelation::CanFlowResult addParam = relation.canAFlowIntoB(
      b.fn(b.voidTy(), {b.param(b.number())}),
      b.fn(b.voidTy(), {b.param(b.number()), b.param(b.number())}));
  EXPECT_TRUE(addParam.canFlow);
  EXPECT_TRUE(addParam.needCheckedCast);

  EXPECT_FALSE(
      relation.canAFlowIntoB(b.array(b.number()), b.array(numberOrString))
          .canFlow);
}

/// \return the read-only field `+name: t`, built by \p b.
flow::ExactObjectType::Field
readOnly(FlowTypeBuilder &b, const char *name, flow::Type *t) {
  return {b.ident(name), t, flow::FieldVariance::ReadOnly};
}

/// Two read-only cycles of coprime lengths n and n + 1, A_i = {+tag: string,
/// +next: A_{(i+1) mod n}} and B_j likewise (dz 01a2817a-8109): A_0 flows
/// into B_0, and the relation keeps all n * (n + 1) pairs (A_{k mod n},
/// B_{k mod (n+1)}) active at once, since they return to the first only after
/// n * (n + 1) steps. They are frames on a work stack of the relation's own,
/// so the depth costs memory, not the C++ stack (fails before: the parent
/// decided nested relations by recursion, and the test binary overflows its
/// stack in an ASan Debug build).
TEST(FlowRelationTest, DeepCoprimeCycles) {
  constexpr unsigned n = 300;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  FlowRelation relation{fc};
  auto cycle = [&fc, &b](unsigned len) {
    std::vector<flow::Type *> c;
    for (unsigned i = 0; i < len; ++i)
      c.push_back(b.forward());
    for (unsigned i = 0; i < len; ++i) {
      b.define(
          c[i],
          fc.createExactObject(
              {readOnly(b, "tag", b.string()),
               readOnly(b, "next", c[(i + 1) % len])}));
    }
    return c[0];
  };
  flow::Type *a0 = cycle(n);
  flow::Type *b0 = cycle(n + 1);
  EXPECT_TRUE(relation.canAFlowIntoB(a0, b0).canFlowWithoutCast());
}

/// The A_i chain of DS10 "Reuse within a query"
/// (doc/plans/ir-type/deep-structural-subtyping-design.md), in walks: A_i =
/// {+x: A_{i-1}, +y: A_{i-1}} for 0 < i <= n against B_i likewise. Each pair
/// (A_i, B_i) is reached twice from (A_{i+1}, B_{i+1}), so without reuse a
/// query decides it 2^(n-i) times. With reuse it decides each once:
/// - the chain, A_0 = 'a' and B_0 = string: n walks, the outermost (A_n, B_n)
///   and the nested (A_i, B_i) for 0 < i < n; ('a', string) takes no frame;
/// - the chain closed into a cycle, A_0 = {+tag: 'a', +next: A_n} and B_0 =
///   {+tag: string, +next: B_n}: n + 2 walks, the outermost (A_n, B_n), the
///   nested (A_i, B_i) for 0 <= i < n, and the nested (A_n, B_n), which finds
///   (A_{n-1}, B_{n-1}) active. The second visit of (A_i, B_i), for
///   0 <= i < n - 1, finds its result provisional.
/// (Mutation: no reuse of finished results: 2^n - 1 walks for the chain.)
TEST(FlowRelationTest, ChainWorkBound) {
  /// \return the walks of the query A_n into B_n, closed into a cycle if
  ///   \p cyclic, in a fresh relation.
  auto chainWalks = [](unsigned n, bool cyclic) -> uint64_t {
    flow::FlowContext fc;
    FlowTypeBuilder b{fc};
    FlowRelation relation{fc};
    auto chain = [&fc, &b, n, cyclic](flow::Type *tag) {
      flow::Type *first = cyclic ? b.forward() : tag;
      flow::Type *prev = first;
      for (unsigned i = 1; i <= n; ++i) {
        prev = b.object({readOnly(b, "x", prev), readOnly(b, "y", prev)});
      }
      if (cyclic) {
        b.define(
            first,
            fc.createExactObject(
                {readOnly(b, "tag", tag), readOnly(b, "next", prev)}));
      }
      return prev;
    };
    flow::Type *an = chain(b.strLit("a"));
    flow::Type *bn = chain(b.string());
    EXPECT_TRUE(relation.canAFlowIntoB(an, bn).canFlowWithoutCast());
    return relation.testPairWalks();
  };
  for (unsigned n : {10u, 20u}) {
    EXPECT_EQ(chainWalks(n, false), n) << "chain, n = " << n;
    EXPECT_EQ(chainWalks(n, true), n + 2) << "cycle, n = " << n;
  }
}

/// A nested relation that the pre-filter rejects is kept, so the pre-filter
/// runs on it once per query. {+f: A} into {+f: B_0 | ... | B_{k-1}}, with
/// A = {+g: R, +h: number} and B_i = {+g: Q, +h: i}: each arm (A, B_i) passes
/// the pre-filter, and its 'g' asks the nested (R, Q), objects of n fields
/// whose last names differ, which the pre-filter rejects after comparing all
/// n names. The pre-filter checks k + 2 pairs: the outermost pair, the k arms
/// and (R, Q) once (mutation: do not keep the rejection, 2k + 1: (R, Q) once
/// per arm).
TEST(FlowRelationTest, PrefilterRejectionIsKept) {
  constexpr unsigned n = 16;
  constexpr unsigned k = 8;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  FlowRelation relation{fc};
  auto fields = [&b](const char *last) {
    std::vector<flow::ExactObjectType::Field> fs;
    for (unsigned i = 0; i + 1 < n; ++i)
      fs.push_back(readOnly(b, ("f" + std::to_string(i)).c_str(), b.number()));
    fs.push_back(readOnly(b, last, b.number()));
    return b.object(fs);
  };
  flow::Type *r = fields("x");
  flow::Type *q = fields("y");
  flow::Type *a = b.object({readOnly(b, "g", r), readOnly(b, "h", b.number())});
  std::vector<flow::Type *> arms;
  for (unsigned i = 0; i < k; ++i)
    arms.push_back(
        b.object({readOnly(b, "g", q), readOnly(b, "h", b.numLit(i))}));
  flow::Type *u = b.unionOf(arms);
  ASSERT_EQ(llvh::cast<flow::UnionType>(u->info)->getTypes().size(), k);

  uint64_t before = relation.testPrefilterChecks();
  EXPECT_FALSE(
      relation
          .canAFlowIntoB(
              b.object({readOnly(b, "f", a)}), b.object({readOnly(b, "f", u)}))
          .canFlow);
  EXPECT_EQ(relation.testPrefilterChecks() - before, k + 2);
}

/// A result that holds only under an assumption is discarded when the
/// assumption is refuted. P = {+a: P', +b: number} with P' = {+back: P},
/// into Q1 = {+a: Q1', +b: string} with Q1' = {+back: Q1}, or into Q2 =
/// {+a: Q1', +b: number}. Deciding (P, Q1) reaches (P', Q1'), which holds
/// under the assumption that (P, Q1) does; then 'b' refutes (P, Q1). Q2's
/// 'a' asks (P', Q1') again, which fails now that (P, Q1) is not assumed, so
/// P does not flow into Q2, nor into Q1 | Q2 (mutation: keep the provisional
/// results of a refuted assumption: {+f: P} flows into {+f: Q1 | Q2}).
TEST(FlowRelationTest, ErasesResultsOfRefutedAssumption) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  FlowRelation relation{fc};
  flow::Type *p = b.forward();
  flow::Type *pBack = b.object({readOnly(b, "back", p)});
  b.define(
      p,
      fc.createExactObject(
          {readOnly(b, "a", pBack), readOnly(b, "b", b.number())}));
  flow::Type *q1 = b.forward();
  flow::Type *q1Back = b.object({readOnly(b, "back", q1)});
  b.define(
      q1,
      fc.createExactObject(
          {readOnly(b, "a", q1Back), readOnly(b, "b", b.string())}));
  flow::Type *q2 =
      b.object({readOnly(b, "a", q1Back), readOnly(b, "b", b.number())});
  // Q1 and Q2 reach a cycle, so they are looping arms, kept in this order:
  // the union rule tries Q1 first, which leaves the provisional (P', Q1').
  flow::Type *q = b.unionOf({}, {q1, q2});
  ASSERT_EQ(llvh::cast<flow::UnionType>(q->info)->getTypes()[0], q1);

  EXPECT_FALSE(relation.canAFlowIntoB(p, q1).canFlow);
  EXPECT_FALSE(relation.canAFlowIntoB(p, q2).canFlow);
  // Nested, so that (P, Q1) is a nested relation and may be assumed.
  EXPECT_FALSE(
      relation
          .canAFlowIntoB(
              b.object({readOnly(b, "f", p)}), b.object({readOnly(b, "f", q)}))
          .canFlow);
}

} // namespace
