/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// TypeInfo::equals and TypeInfo::compare on recursive and deep Flow types.

#include "FlowTypeBuilder.h"

#include "gtest/gtest.h"

#include <string>
#include <vector>

using namespace hermes;
using hermes::unittest::FlowTypeBuilder;

namespace {

using Field = flow::ExactObjectType::Field;

/// \return the invariant field `name: t`, built by \p b.
Field field(FlowTypeBuilder &b, llvh::StringRef name, flow::Type *t) {
  return {b.ident(name), t};
}

/// \return the read-only field `+name: t`, built by \p b.
Field readOnly(FlowTypeBuilder &b, const char *name, flow::Type *t) {
  return {b.ident(name), t, flow::FieldVariance::ReadOnly};
}

/// \return a union of \p fc whose non-looping arms are \p nonLooping and
///   whose looping arms are \p looping, as given: the caller guarantees that
///   they are canonical.
flow::Type *canonicalUnion(
    flow::FlowContext &fc,
    llvh::ArrayRef<flow::Type *> nonLooping,
    llvh::ArrayRef<flow::Type *> looping) {
  flow::UnionType *u = fc.createNonCanonicalizedUnion({});
  u->setCanonicalTypes(
      llvh::SmallVector<flow::Type *, 4>(nonLooping.begin(), nonLooping.end()),
      llvh::SmallVector<flow::Type *, 4>(looping.begin(), looping.end()));
  return fc.createType(u);
}

/// The recursive union of dz 01a2817a-841a with the recursive field listed
/// first: E = A_0 | ... | A_{n-1}, with A_i = {arg: U_i, op: string, val:
/// C_i}. Each arm has a union U_i = E | null of its own, whose looping arms
/// are E's arms. Type checking compares every pair of looping arms of each
/// of these unions (UnionType::uniqueLoopingTypesSlow), and the type dumper
/// and the lowering compare the U_i, which they hash alike. In steps:
/// - (A_k, A_l), k != l, takes 5: the pair; the name and variance of arg;
///   (U_k, U_l), whose looping arms are the same types and match without a
///   question; then the names and variances of op, whose types are the same,
///   and of val, whose classes differ. So it is false.
/// - (U_k, U_l) takes 1 and is true.
/// Every pair of arms and every pair of unions take 3 n (n - 1) steps.
/// (Fails before: equals compared arg before val, and walked all n^2 pairs of
/// looping arms of the two unions, each pair of distinct arms doing the same
/// in its own arg: 1800000 steps. Mutation: no match by identity: 1788500.)
TEST(FlowTypeEqualityTest, RecursiveUnionWorkBound) {
  constexpr unsigned n = 25;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  std::vector<flow::Type *> arms;
  std::vector<flow::Type *> unions;
  for (unsigned i = 0; i < n; ++i)
    arms.push_back(b.forward());
  for (unsigned i = 0; i < n; ++i)
    unions.push_back(canonicalUnion(fc, {b.nullTy()}, arms));
  for (unsigned i = 0; i < n; ++i) {
    flow::Type *cls = b.cls(b.ident("C" + std::to_string(i)), nullptr);
    b.define(
        arms[i],
        fc.createExactObject(
            {field(b, "arg", unions[i]),
             field(b, "op", b.string()),
             field(b, "val", cls)}));
  }

  uint64_t steps = 0;
  for (unsigned k = 0; k < n; ++k) {
    for (unsigned l = k + 1; l < n; ++l) {
      EXPECT_FALSE(arms[k]->info->equals(arms[l]->info, steps));
      EXPECT_TRUE(unions[k]->info->equals(unions[l]->info, steps));
    }
  }
  EXPECT_EQ(steps, 3 * n * (n - 1));
}

/// The A_i chain of DS10 "Reuse within a query"
/// (doc/plans/ir-type/deep-structural-subtyping-design.md), for equality:
/// A_i = {x: A_{i-1}, y: A_{i-1}} for 0 < i <= n, against B_i likewise, all
/// distinct types. Each pair (A_i, B_i) is reached twice from (A_{i+1},
/// B_{i+1}), so without reuse of equal pairs a query compares it 2^(n-i)
/// times. With reuse it compares each once, (A_i, B_i) for 0 < i <= n in 3
/// steps: the pair, and the names and variances of x and y.
/// - The chain, A_0 = {tag: string} and B_0 another {tag: string}: (A_0,
///   B_0) takes 2 steps, so the query takes 3 n + 2, and each pair is final
///   when it finishes.
/// - The chain closed into a cycle, A_0 = {tag: string, next: A_n} and B_0
///   likewise: (A_0, B_0) takes 3 steps, so the query takes 3 n + 3. (A_0,
///   B_0) finds (A_n, B_n) being compared and assumes it equal, so (A_i, B_i)
///   for i < n are provisional, and the second visit of each finds that
///   result; all become final when (A_n, B_n) finishes.
/// (Fails before, and when equal results are not kept: 5 * 2^n - 3 steps for
/// the chain and 6 * 2^n - 3 for the cycle.)
TEST(FlowTypeEqualityTest, ChainReusesEqualPairs) {
  /// \return the steps of the query A_n equals B_n, closed into a cycle if
  ///   \p cyclic, in a fresh context.
  auto chainSteps = [](unsigned n, bool cyclic) -> uint64_t {
    flow::FlowContext fc;
    FlowTypeBuilder b{fc};
    auto chain = [&fc, &b, n, cyclic]() {
      flow::Type *first =
          cyclic ? b.forward() : b.object({field(b, "tag", b.string())});
      flow::Type *prev = first;
      for (unsigned i = 1; i <= n; ++i)
        prev = b.object({field(b, "x", prev), field(b, "y", prev)});
      if (cyclic) {
        b.define(
            first,
            fc.createExactObject(
                {field(b, "tag", b.string()), field(b, "next", prev)}));
      }
      return prev;
    };
    flow::Type *an = chain();
    flow::Type *bn = chain();
    uint64_t steps = 0;
    EXPECT_TRUE(an->info->equals(bn->info, steps));
    return steps;
  };
  for (unsigned n : {10u, 20u}) {
    EXPECT_EQ(chainSteps(n, false), 3 * n + 2) << "chain, n = " << n;
    EXPECT_EQ(chainSteps(n, true), 3 * n + 3) << "cycle, n = " << n;
  }
}

/// m exact objects T_i = {tag: i, f_1: number, ..., f_w: number} with
/// distinct literal tags, a shape of the Codex review of this work. The type
/// dumper hashes them apart, since their tags differ, but equals still bounds
/// the work when such objects meet in one bucket and are compared pair by
/// pair. A pair takes 2 steps: its frame, and the name and variance of tag,
/// whose literal types differ. The m (m - 1) / 2 pairs take m (m - 1) steps,
/// whatever w is. (Mutation: compare the names and variances of all w + 1
/// fields before walking the pair: w + 3 steps a pair, 33540.)
TEST(FlowTypeEqualityTest, WideObjectsWorkBound) {
  constexpr unsigned m = 40;
  constexpr unsigned w = 40;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  std::vector<flow::Type *> objects;
  for (unsigned i = 0; i < m; ++i) {
    std::vector<Field> fields{field(b, "tag", b.numLit(i))};
    for (unsigned j = 1; j <= w; ++j)
      fields.push_back(field(b, "f" + std::to_string(j), b.number()));
    objects.push_back(b.object(fields));
  }

  uint64_t steps = 0;
  for (unsigned k = 0; k < m; ++k) {
    for (unsigned l = k + 1; l < m; ++l)
      EXPECT_FALSE(objects[k]->info->equals(objects[l]->info, steps));
  }
  EXPECT_EQ(steps, m * (m - 1));
}

/// A result that holds only under an assumption is discarded when the
/// assumption is refuted. P = {a: P', b: {c: number}} with P' = {back: P};
/// Q1 = {a: Q1', b: {c: string}} with Q1' = {back: Q1}; Q2 = {a: Q1', b: {c:
/// number}}. L has the looping arms P and Q1, R has Q1 and Q2. To match P,
/// equals tries Q1 first: (P, Q1) reaches (P', Q1'), equal under the
/// assumption that (P, Q1) is, and then b refutes (P, Q1). Then Q2: (P, Q2)
/// asks (P', Q1') again, which is not equal now that (P, Q1) is not assumed.
/// So nothing in R matches P, and L is not R (mutations: keep the
/// provisional results of a refuted assumption, or make every equal result
/// final: (P, Q2) is equal, and so are L and R).
TEST(FlowTypeEqualityTest, ErasesResultsOfRefutedAssumption) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  auto cn = [&b](flow::Type *t) { return b.object({field(b, "c", t)}); };
  flow::Type *p = b.forward();
  flow::Type *pBack = b.object({field(b, "back", p)});
  b.define(
      p,
      fc.createExactObject(
          {field(b, "a", pBack), field(b, "b", cn(b.number()))}));
  flow::Type *q1 = b.forward();
  flow::Type *q1Back = b.object({field(b, "back", q1)});
  b.define(
      q1,
      fc.createExactObject(
          {field(b, "a", q1Back), field(b, "b", cn(b.string()))}));
  flow::Type *q2 =
      b.object({field(b, "a", q1Back), field(b, "b", cn(b.number()))});
  flow::Type *l = canonicalUnion(fc, {}, {p, q1});
  flow::Type *r = canonicalUnion(fc, {}, {q1, q2});

  EXPECT_FALSE(p->info->equals(q1->info));
  EXPECT_FALSE(p->info->equals(q2->info));
  EXPECT_FALSE(l->info->equals(r->info));
}

/// Two read-only cycles of coprime lengths n and n + 1, A_i = {+tag: string,
/// +next: A_{(i+1) mod n}} and B_j likewise (dz 01a2817a-8109). A_0 and B_0
/// are equal, and both equals and compare keep all n * (n + 1) pairs (A_{k
/// mod n}, B_{k mod (n+1)}) being compared at once, since they return to the
/// first only after n * (n + 1) steps. They are frames on a work stack, so
/// the depth costs memory, not the C++ stack (fails before: both recursed,
/// and the test binary overflows its stack in an ASan Debug build).
TEST(FlowTypeEqualityTest, DeepCoprimeCycles) {
  constexpr unsigned n = 300;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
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
  EXPECT_TRUE(a0->info->equals(b0->info));
  EXPECT_EQ(a0->info->compare(b0->info), 0);
}

/// Two chains of depth n, A_i = {+next: A_{i+1}} ending in A_n = number, and
/// B_i likewise ending in string, the shape of a probe of the Codex review
/// of dz 01a2817a-8109. They differ only at depth n, so equals and compare
/// walk n pairs at once before they find it; number sorts after string. The
/// pairs are frames on a work stack (fails before: the test binary overflows
/// its stack in an ASan Debug build).
TEST(FlowTypeEqualityTest, DeepChains) {
  constexpr unsigned n = 100000;
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  auto chain = [&b](flow::Type *last) {
    flow::Type *t = last;
    for (unsigned i = 0; i < n; ++i)
      t = b.object({readOnly(b, "next", t)});
    return t;
  };
  flow::Type *a0 = chain(b.number());
  flow::Type *b0 = chain(b.string());
  EXPECT_FALSE(a0->info->equals(b0->info));
  EXPECT_EQ(a0->info->compare(b0->info), 1);
  EXPECT_EQ(b0->info->compare(a0->info), -1);
}

} // namespace
