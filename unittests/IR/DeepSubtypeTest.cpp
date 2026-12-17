/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// The deep subtype relation of TypeContext (DS5-DS11 in
// doc/plans/ir-type/deep-structural-subtyping-design.md). Each test names the
// mutation of the implementation that makes it fail.

#include "hermes/IR/TypeContext.h"
#include "hermes/Support/Allocator.h"
#include "hermes/Support/StringTable.h"

#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/Format.h"
#include "llvh/Support/raw_ostream.h"

#include "gtest/gtest.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace hermes;

namespace {

const Type kNone = Type::createNoType();
const Type kUnd = Type::createUndefined();
const Type kNum = Type::createNumber();
const Type kStr = Type::createString();
const Type kObj = Type::createObject();

/// \return a required (or, with \p optional, optional) parameter of type \p t.
FunctionParam param(Type t, bool optional = false) {
  return FunctionParam{t.getRawId(), optional};
}

/// \return the function type `(this: thisTy, params, ...rest) => ret` in
///   \p ctx; \p thisTy and \p rest are NoType when absent.
Type fn(
    TypeContext &ctx,
    Type ret,
    llvh::ArrayRef<FunctionParam> params = {},
    Type thisTy = kNone,
    Type rest = kNone,
    bool isAsync = false,
    bool isGenerator = false) {
  return ctx.createFunction(ret, thisTy, rest, params, isAsync, isGenerator);
}

/// \return \p t printed by \p ctx.
std::string str(const TypeContext &ctx, Type t) {
  std::string s;
  llvh::raw_string_ostream os{s};
  ctx.print(os, t);
  return os.str();
}

/// \return the number of pairs \p ctx walks to decide whether \p a is a
///   subset of \p b, after checking that it is. (The types are not printed:
///   the printed form of some shapes grows exponentially with their size.)
uint64_t walksToRelate(TypeContext &ctx, Type a, Type b) {
  uint64_t before = ctx.testDeepWalks();
  EXPECT_TRUE(ctx.isSubsetOf(a, b));
  return ctx.testDeepWalks() - before;
}

/// Fixture with a context, the types `number|string` and two related classes.
class DeepSubtypeTest : public ::testing::Test {
 protected:
  /// The storage of strTab_.
  BumpPtrAllocator alloc_{};
  /// The names of classes and fields.
  StringTable strTab_{alloc_};
  /// The context of the types under test.
  TypeContext ctx{};
  /// number|string.
  Type ns = ctx.unionTy(kNum, kStr);
  /// class Animal {}
  Type animal =
      ctx.createClassInstance(kNone, strTab_.getIdentifier("Animal"), {});
  /// class Dog extends Animal {}
  Type dog = ctx.createClassInstance(animal, strTab_.getIdentifier("Dog"), {});

  /// \return whether \p a is a subset of \p b.
  bool sub(Type a, Type b) const {
    return ctx.isSubsetOf(a, b);
  }
  /// \return the identifier \p name.
  Identifier ident(llvh::StringRef name) {
    return strTab_.getIdentifier(name);
  }
  /// \return two equivalent ids, the smaller first: type A = A[], built
  ///   twice.
  std::pair<Type, Type> equivalentArrays() {
    Type l1 = ctx.reserveArray();
    ctx.fillArray(l1, l1);
    Type l2 = ctx.reserveArray();
    ctx.fillArray(l2, l2);
    return {l1, l2};
  }
};

TEST_F(DeepSubtypeTest, FunctionRules) {
  // Flags: equal async and generator flags (mutation: the flags out of
  // prefilterRejects; the entry assert of the function rule (functionStep)
  // calls the same predicate, so it cannot fire, and the wrong answer, true,
  // fails here).
  Type asyncObj = fn(ctx, kObj, {}, kNone, kNone, /* isAsync */ true);
  Type syncObj = fn(ctx, kObj);
  EXPECT_FALSE(sub(asyncObj, syncObj));
  EXPECT_FALSE(sub(syncObj, asyncObj));

  // 'this' is contravariant, and a function without one accepts any
  // (mutations: covariant 'this'; a missing 'this' in A as a mismatch).
  Type thisAnimal = fn(ctx, kUnd, {}, animal);
  Type thisDog = fn(ctx, kUnd, {}, dog);
  Type noThis = fn(ctx, kUnd);
  EXPECT_TRUE(sub(thisAnimal, thisDog));
  EXPECT_FALSE(sub(thisDog, thisAnimal));
  EXPECT_TRUE(sub(noThis, thisDog));
  EXPECT_FALSE(sub(thisDog, noThis));

  // Parameters are contravariant (mutation: covariant parameters).
  EXPECT_TRUE(sub(fn(ctx, kUnd, {param(ns)}), fn(ctx, kUnd, {param(kNum)})));
  EXPECT_FALSE(sub(fn(ctx, kUnd, {param(kNum)}), fn(ctx, kUnd, {param(ns)})));
  // A parameter B's callers may omit must be omittable in A (mutation: drop
  // the flag implication).
  Type optNum = fn(ctx, kUnd, {param(kNum, true)});
  Type reqNum = fn(ctx, kUnd, {param(kNum)});
  EXPECT_TRUE(sub(optNum, reqNum));
  EXPECT_FALSE(sub(reqNum, optNum));

  // Rest elements are contravariant (mutation: covariant rest elements).
  Type restNs = fn(ctx, kUnd, {}, kNone, ctx.createArray(ns));
  Type restNum = fn(ctx, kUnd, {}, kNone, ctx.createArray(kNum));
  EXPECT_TRUE(sub(restNs, restNum));
  EXPECT_FALSE(sub(restNum, restNs));
  // A rest type that is not an array relates the signature only to itself
  // (DS3; mutation: treat a non-array rest as array(any)).
  Type any = Type::createAnyType();
  Type restAny = fn(ctx, kUnd, {}, kNone, any);
  Type restAnyOrNull =
      fn(ctx, ctx.unionTy(kUnd, Type::createNull()), {}, kNone, any);
  EXPECT_FALSE(sub(restAny, restAnyOrNull));
  // With array rests the same pair is related, so the non-array rest is what
  // separates it (mutation: no two rest parameters relate).
  Type arrAny = ctx.createArray(any);
  EXPECT_TRUE(
      sub(fn(ctx, kUnd, {}, kNone, arrAny),
          fn(ctx, ctx.unionTy(kUnd, Type::createNull()), {}, kNone, arrAny)));

  // The return type is covariant (mutation: contravariant return type).
  EXPECT_TRUE(sub(fn(ctx, kNum), fn(ctx, ns)));
  EXPECT_FALSE(sub(fn(ctx, ns), fn(ctx, kNum)));

  // untypedFunction is unrelated to every Function (FC6; mutation: an untyped
  // function a subtype of a function returning any).
  Type untyped = ctx.createUntypedFunction(false, false);
  Type fnAny = fn(ctx, any);
  EXPECT_FALSE(sub(untyped, fnAny));
  EXPECT_FALSE(sub(fnAny, untyped));
}

/// Review Focus 1: the union of two function types whose parameters are
/// related classes keeps the supertype, (x: Dog) => undefined (mutation:
/// covariant parameters, which keep (x: Animal) => undefined).
TEST_F(DeepSubtypeTest, ContravariantUnionAbsorption) {
  Type onAnimal = fn(ctx, kUnd, {param(animal)});
  Type onDog = fn(ctx, kUnd, {param(dog)});
  EXPECT_EQ(ctx.unionTy(onAnimal, onDog), onDog);
  EXPECT_EQ(ctx.unionTy(onDog, onAnimal), onDog);
}

/// Array and tuple elements are invariant (DS7; mutation: covariant
/// elements).
TEST_F(DeepSubtypeTest, ArrayTupleInvariance) {
  Type arrNum = ctx.createArray(kNum);
  Type arrNs = ctx.createArray(ns);
  EXPECT_FALSE(sub(arrNum, arrNs));
  EXPECT_FALSE(sub(arrNs, arrNum));
  Type tupNum = ctx.createTuple({kNum});
  Type tupNs = ctx.createTuple({ns});
  EXPECT_FALSE(sub(tupNum, tupNs));
  EXPECT_FALSE(sub(tupNs, tupNum));
}

/// Exact objects with invariant fields compare field by field, and the field
/// types must be equivalent (DS6, DS9).
TEST_F(DeepSubtypeTest, ExactObjectInvariant) {
  Identifier x = ident("x");
  Identifier y = ident("y");
  // Mutation: covariant fields.
  Type objNum = ctx.createExactObject({{x, kNum}});
  Type objNs = ctx.createExactObject({{x, ns}});
  EXPECT_FALSE(sub(objNum, objNs));
  EXPECT_FALSE(sub(objNs, objNum));

  // Equivalent field types (mutation: exact objects related by id only).
  auto [l1, l2] = equivalentArrays();
  EXPECT_TRUE(ctx.equivalent(
      ctx.createExactObject({{x, l1}}), ctx.createExactObject({{x, l2}})));

  // Different names, order or count: the pre-filter rejects without a walk.
  // Mutation: the exact-object clause out of prefilterRejects.
  // exactObjectStep's entry assert calls the same predicate, so it cannot fire;
  // the wrong answer (true: the field types match position by position) fails
  // here, and the count pair then reads past the shorter field list in the
  // reverse query, which aborts in a Debug build (undefined behavior with
  // asserts off).
  Type objXY = ctx.createExactObject({{x, kNum}, {y, kNum}});
  std::pair<Type, Type> pairs[] = {
      {objNum, ctx.createExactObject({{y, kNum}})},
      {objXY, ctx.createExactObject({{y, kNum}, {x, kNum}})},
      {objNum, objXY},
  };
  for (auto [a, b] : pairs) {
    uint64_t before = ctx.testDeepWalks();
    EXPECT_FALSE(sub(a, b)) << str(ctx, a) << " <: " << str(ctx, b);
    EXPECT_FALSE(sub(b, a)) << str(ctx, b) << " <: " << str(ctx, a);
    EXPECT_EQ(ctx.testDeepWalks(), before) << str(ctx, a);
  }
}

/// Exact-object fields carry their variance (DS6): a read-only destination
/// field is covariant, a write-only one is contravariant, an invariant one
/// needs equivalent types, and a read-only or write-only source field matches
/// only a destination field of the same variance. Each group names the
/// mutation of the field rule that makes it fail.
TEST_F(DeepSubtypeTest, ExactObjectVariance) {
  auto obj = [this](ObjectFieldVariance v, Type t) {
    return ctx.createExactObject({{ident("x"), t, v}});
  };
  Type xNum = obj(ObjectFieldVariance::Invariant, kNum);
  Type xNs = obj(ObjectFieldVariance::Invariant, ns);
  Type roNum = obj(ObjectFieldVariance::ReadOnly, kNum);
  Type roNs = obj(ObjectFieldVariance::ReadOnly, ns);
  Type woNum = obj(ObjectFieldVariance::WriteOnly, kNum);
  Type woNs = obj(ObjectFieldVariance::WriteOnly, ns);

  // A read-only destination is covariant (mutation: contravariant; all three
  // fail).
  EXPECT_TRUE(sub(xNum, roNs));
  EXPECT_TRUE(sub(roNum, roNs));
  EXPECT_FALSE(sub(roNs, roNum));

  // A write-only destination is contravariant (mutation: covariant; the last
  // two fail). The first pair's source is invariant, and an invariant source
  // matches a destination of any variance (mutation: every source matches
  // only its own variance; this pair and the first read-only one fail).
  EXPECT_TRUE(sub(xNum, woNum));
  EXPECT_TRUE(sub(woNs, woNum));
  EXPECT_FALSE(sub(woNum, woNs));

  // A read-only or write-only source matches only a destination of the same
  // variance. Each pair with a non-invariant source and a destination of
  // another variance is unrelated, here with equal field types. Mutation: no
  // such check, so the types are compared as the destination's variance says
  // (all four fail). Each of the middle two also has a mutation that only it
  // catches here: a read-only source rejected only against an invariant
  // destination (the second fails); a write-only source rejected only
  // against a read-only destination (the third fails).
  EXPECT_FALSE(sub(roNum, xNum));
  EXPECT_FALSE(sub(roNum, woNum));
  EXPECT_FALSE(sub(woNum, xNum));
  EXPECT_FALSE(sub(woNum, roNum));

  // An invariant destination needs equivalent types (mutation: covariant).
  EXPECT_FALSE(sub(xNum, xNs));
}

/// A class whose superclass chain ends at an array is a subtype of every array
/// equivalent to that one (DS7).
TEST_F(DeepSubtypeTest, ClassToArray) {
  Type arrNum = ctx.createArray(kNum);
  Type arrStr = ctx.createArray(kStr);
  // class Foo extends Array<number> {} (mutation: no class -> array rule).
  Type foo = ctx.createClassInstance(arrNum, ident("Foo"), {});
  EXPECT_TRUE(sub(foo, arrNum));
  EXPECT_FALSE(sub(arrNum, foo));
  // Mutation: the array at the end of the chain related to every array.
  EXPECT_FALSE(sub(foo, arrStr));
  EXPECT_FALSE(ctx.areDisjoint(foo, arrNum));

  // A class extending Array<L1> is a subtype of the equivalent array(L2).
  auto [l1, l2] = equivalentArrays();
  Type foo2 = ctx.createClassInstance(ctx.createArray(l1), ident("Foo2"), {});
  EXPECT_TRUE(sub(foo2, ctx.createArray(l2)));

  // A class over a reserved array R that is not filled yet. Identity holds
  // before the fill (mutation: the unfilled guard of askPair before the
  // identity test: false). A distinct array answers by id until the fill,
  // and that answer is not memoized (mutation: memoize unresolved answers:
  // still false after the fill).
  Type r = ctx.reserveArray();
  Type bar = ctx.reserveClassInstance(r);
  EXPECT_TRUE(sub(bar, r));
  EXPECT_FALSE(sub(bar, arrNum));
  ctx.fillArray(r, kNum);
  EXPECT_TRUE(sub(bar, arrNum));
}

/// Class constructors keyed by arrays relate as their keys do (DS8), and two
/// of them are disjoint only where the relation established that the arrays
/// are unrelated.
TEST_F(DeepSubtypeTest, ClassConstructorArrayKeys) {
  // Equivalent array keys (mutation: array keys related by id only).
  auto [l1, l2] = equivalentArrays();
  Type arrL1 = ctx.createArray(l1);
  Type arrL2 = ctx.createArray(l2);
  Type ctorL1 = ctx.createClassConstructor(arrL1);
  Type ctorL2 = ctx.createClassConstructor(arrL2);
  ASSERT_LT(ctorL1.getRawId(), ctorL2.getRawId());
  EXPECT_TRUE(ctx.equivalent(ctorL1, ctorL2));
  EXPECT_EQ(ctx.unionTy(ctorL1, ctorL2), ctorL1);
  EXPECT_EQ(ctx.unionTy(ctorL2, ctorL1), ctorL1);
  // The constructor of a class extending Array<L1>, which overlaps the other.
  Type foo2 = ctx.createClassInstance(arrL1, ident("Foo2"), {});
  Type ctorFoo2 = ctx.createClassConstructor(foo2);
  EXPECT_TRUE(sub(ctorFoo2, ctorL2));
  EXPECT_FALSE(ctx.areDisjoint(ctorFoo2, ctorL2));

  // class Foo extends Array<number> {}: array(number) is filled and unrelated
  // to array(string) (mutation: such a pair is never disjoint).
  Type arrNum = ctx.createArray(kNum);
  Type arrStr = ctx.createArray(kStr);
  Type ctorFoo = ctx.createClassConstructor(
      ctx.createClassInstance(arrNum, ident("Foo"), {}));
  Type ctorArrNum = ctx.createClassConstructor(arrNum);
  Type ctorArrStr = ctx.createClassConstructor(arrStr);
  EXPECT_TRUE(ctx.areDisjoint(ctorFoo, ctorArrStr));
  EXPECT_TRUE(ctx.areDisjoint(ctorArrStr, ctorFoo));
  EXPECT_TRUE(ctx.intersectTy(ctorFoo, ctorArrStr).isNoType());
  EXPECT_TRUE(ctx.intersectTy(ctorArrStr, ctorFoo).isNoType());
  // Two array keys always overlap, whatever their elements (mutation: decide
  // them as the class-keyed pair above: disjoint).
  EXPECT_FALSE(ctx.areDisjoint(ctorArrNum, ctorArrStr));
  EXPECT_FALSE(ctx.areDisjoint(ctorArrStr, ctorArrNum));
  EXPECT_EQ(ctx.intersectTy(ctorArrNum, ctorArrStr), ctorArrNum);
  EXPECT_EQ(ctx.intersectTy(ctorArrStr, ctorArrNum), ctorArrStr);

  // A class over a reserved array R that is not filled yet. Its constructor
  // is a subtype of R's before the fill: identity stays exact (DS10;
  // mutation: the unfilled guard of askPair before the identity test in
  // arrayKeyedConstructors: false). An answer by id does not establish that
  // R and array(string) are unrelated (mutation: disjoint whenever the
  // subtype answer is false, resolved or not).
  Type r = ctx.reserveArray();
  Type ctorBar = ctx.createClassConstructor(ctx.reserveClassInstance(r));
  EXPECT_TRUE(sub(ctorBar, ctx.createClassConstructor(r)));
  EXPECT_FALSE(ctx.areDisjoint(ctorBar, ctorArrStr));
  ctx.fillArray(r, kNum);
  EXPECT_TRUE(ctx.areDisjoint(ctorBar, ctorArrStr));
}

/// Two class constructors are decided once in each direction: the deep query
/// that compares their arrays runs once, not again to decide disjointness
/// (mutation: areLeafTypesDisjointById tests both subtype directions before
/// areClassConstructorsDisjoint, which repeats the query).
TEST_F(DeepSubtypeTest, ClassConstructorDisjointnessQueriesOnce) {
  // class Foo extends Array<{+n: R}>, with R an exact object not filled yet,
  // against array({+n: S}): deciding the arrays walks them and their
  // elements, then answers R against S by id, so the query is unresolved and
  // is not memoized.
  Type r = ctx.reserveExactObject();
  Type s = ctx.createExactObject({ExactObjectField{ident("n"), kNum}});
  auto readOnlyN = [this](Type t) {
    return ctx.createExactObject(
        {ExactObjectField{ident("n"), t, ObjectFieldVariance::ReadOnly}});
  };
  Type ctorFoo = ctx.createClassConstructor(
      ctx.createClassInstance(ctx.createArray(readOnlyN(r)), ident("Foo"), {}));
  Type ctorArr = ctx.createClassConstructor(ctx.createArray(readOnlyN(s)));
  uint64_t before = ctx.testDeepWalks();
  EXPECT_FALSE(sub(ctorFoo, ctorArr));
  uint64_t oneQuery = ctx.testDeepWalks() - before;
  EXPECT_EQ(oneQuery, 2u);
  before = ctx.testDeepWalks();
  EXPECT_FALSE(ctx.areDisjoint(ctorFoo, ctorArr));
  EXPECT_EQ(ctx.testDeepWalks() - before, oneQuery);
}

/// A union is stale while an answer its normalization used was answered by
/// id on an unfilled entry (DS10), and is established as normalized, for
/// good, by a later normalization of the same arms with resolved answers.
TEST_F(DeepSubtypeTest, UnionStaleness) {
  // A union of filled entries is normalized.
  Type m = ctx.createExactObject({ExactObjectField{ident("m"), kNum}});
  Type x = ctx.createExactObject({ExactObjectField{ident("x"), kNum}});
  Type mx = ctx.unionTy(m, x);
  ASSERT_EQ(ctx.countKinds(mx), 2u);
  EXPECT_FALSE(ctx.testUnionMayBeStale(mx));

  // A against m is answered by id while A is unfilled (mutation: the union
  // is never stale).
  Type a = ctx.reserveExactObject();
  bool resolved = true;
  Type am = ctx.unionOf({a, m}, &resolved);
  ASSERT_EQ(ctx.countKinds(am), 2u);
  EXPECT_FALSE(resolved);
  EXPECT_TRUE(ctx.testUnionMayBeStale(am));
  EXPECT_EQ(ctx.unionTy(a, m), am);

  // After the fill A and m are still unrelated, and the same arms are
  // normalized again with resolved answers (mutation: never clear the flag).
  ctx.fillExactObject(a, {ExactObjectField{ident("n"), kNum}});
  EXPECT_EQ(ctx.unionOf({a, m}, &resolved), am);
  EXPECT_TRUE(resolved);
  EXPECT_FALSE(ctx.testUnionMayBeStale(am));
}

/// unionOf normalizes once, and gives the union unionTy gives for the same
/// arms, with one representative per class, the smallest id (DS9), whatever
/// the order of its operands.
TEST_F(DeepSubtypeTest, UnionOfMatchesUnionTy) {
  auto [l1, l2] = equivalentArrays();
  Type arrNum = ctx.createArray(kNum);
  Type all = ctx.unionOf({l2, arrNum, Type::createNull(), l1, kNone});
  EXPECT_EQ(all, ctx.unionTy(ctx.unionTy(l1, arrNum), Type::createNull()));
  EXPECT_EQ(ctx.unionOf({Type::createNull(), l1, arrNum, l2}), all);
  EXPECT_EQ(ctx.countKinds(all), 3u);
  // Operands that are unions; a subset operand is absorbed.
  EXPECT_EQ(ctx.unionOf({ctx.unionTy(l2, arrNum), all, l1}), all);
  // Maskable operands take the mask path.
  EXPECT_EQ(ctx.unionOf({kNum, kStr}), ns);
  EXPECT_TRUE(ctx.unionOf({}).isNoType());
}

/// unionTy keeps the smallest of equivalent ids even where one operand is a
/// subset of the other: the union of null, L1 and L2, with L1 and L2
/// equivalent and L1 the smaller id, is null|L1 in every order of the
/// operands, as unionOf builds it, so the order of a phi's operands does not
/// change its type (DS9). Mutation: the subset shortcut returns the superset
/// operand as it is, or the smaller id of two equivalent operands (null|L2 in
/// four of the orders).
TEST_F(DeepSubtypeTest, UnionTyOrderIndependent) {
  auto [l1, l2] = equivalentArrays();
  Type null = Type::createNull();
  // null|L2 first, so that it is the smaller id of the two unions.
  Type nullL2 = ctx.unionTy(null, l2);
  Type nullL1 = ctx.unionTy(null, l1);
  ASSERT_LT(nullL2.getRawId(), nullL1.getRawId());
  EXPECT_EQ(ctx.unionOf({null, l1, l2}), nullL1);
  EXPECT_EQ(ctx.unionTy(nullL2, l1), nullL1);
  EXPECT_EQ(ctx.unionTy(l1, nullL2), nullL1);
  EXPECT_EQ(ctx.unionTy(nullL1, l2), nullL1);
  EXPECT_EQ(ctx.unionTy(l2, nullL1), nullL1);
  EXPECT_EQ(ctx.unionTy(ctx.unionTy(l2, l1), null), nullL1);
  // Two equivalent unions: the union holds the smaller arm, although its own
  // id is the larger of the two.
  EXPECT_EQ(ctx.unionTy(nullL2, nullL1), nullL1);
  EXPECT_EQ(ctx.unionTy(nullL1, nullL2), nullL1);
}

/// unionTy's subset shortcut does not return a stale union as it is, since
/// its arms may have become related after it was built (DS10): A and B are
/// reserved arrays, their union is built before the fill, and the fill makes
/// them equivalent. The union of A and that union is A in both orders of the
/// operands, as unionOf builds it (mutation: the subset shortcut accepts a
/// stale union, so unionTy(A, U) returns U). The identity and NoType
/// shortcuts return their operand as it is, even a stale union:
/// unionTy(U, U) and unionTy(U, NoType) are U, where unionOf({U, U}) and
/// unionOf({U}) normalize it to A, an equivalent id.
TEST_F(DeepSubtypeTest, UnionTyStaleUnionOrderIndependent) {
  Type a = ctx.reserveArray();
  Type b = ctx.reserveArray();
  Type u = ctx.unionOf({a, b});
  ASSERT_EQ(ctx.countKinds(u), 2u);
  ctx.fillArray(a, kNum);
  ctx.fillArray(b, kNum);
  ASSERT_TRUE(ctx.testUnionMayBeStale(u));
  ASSERT_TRUE(ctx.equivalent(a, b));
  EXPECT_EQ(ctx.unionOf({a, u}), a);
  EXPECT_EQ(ctx.unionTy(u, a), a);
  EXPECT_EQ(ctx.unionTy(a, u), a);
}

/// Recursive types are compared co-inductively (mutation: a pair reached
/// again while it is being decided answers false).
TEST_F(DeepSubtypeTest, RecursiveTypes) {
  // type F = (x: number) => F
  Type f = ctx.reserveFunction();
  ctx.fillFunction(f, f, kNone, kNone, {param(kNum)}, false, false);
  // Its unrolling: type G = (x: number) => (x: number) => G
  Type g = ctx.reserveFunction();
  Type gInner = fn(ctx, g, {param(kNum)});
  ctx.fillFunction(g, gInner, kNone, kNone, {param(kNum)}, false, false);
  EXPECT_TRUE(ctx.equivalent(f, g));
  EXPECT_TRUE(ctx.equivalent(f, gInner));

  // type A = A[] and type B = B[][]
  Type a = ctx.reserveArray();
  ctx.fillArray(a, a);
  Type b = ctx.reserveArray();
  ctx.fillArray(b, ctx.createArray(b));
  EXPECT_TRUE(ctx.equivalent(a, b));

  // type T = [number, T] and type U = [number, [number, U]]
  Type t = ctx.reserveTuple();
  ctx.fillTuple(t, {kNum, t});
  Type u = ctx.reserveTuple();
  ctx.fillTuple(u, {kNum, ctx.createTuple({kNum, u})});
  EXPECT_TRUE(ctx.equivalent(t, u));

  // type P = (x: Q) => number, type Q = (x: P) => number, and
  // type H = (x: H) => number
  Type p = ctx.reserveFunction();
  Type q = ctx.reserveFunction();
  ctx.fillFunction(p, kNum, kNone, kNone, {param(q)}, false, false);
  ctx.fillFunction(q, kNum, kNone, kNone, {param(p)}, false, false);
  Type h = ctx.reserveFunction();
  ctx.fillFunction(h, kNum, kNone, kNone, {param(h)}, false, false);
  EXPECT_TRUE(ctx.equivalent(p, h));
  EXPECT_TRUE(ctx.equivalent(q, h));
  EXPECT_TRUE(ctx.equivalent(p, q));

  // F and (x: string) => F are unrelated.
  Type fStr = fn(ctx, f, {param(kStr)});
  EXPECT_FALSE(sub(f, fStr));
  EXPECT_FALSE(sub(fStr, f));
}

/// A comparison that needs the payload of an unfilled entry answers by id and
/// is not memoized; the deep answer appears after the fill (DS10).
TEST_F(DeepSubtypeTest, UnfilledEntries) {
  FunctionParam numParam[] = {param(kNum)};
  // Mutation: memoize unresolved answers (F1 <: F2 stays false).
  Type f1 = ctx.reserveFunction();
  Type f2 = ctx.reserveFunction();
  EXPECT_FALSE(sub(f1, f2));
  EXPECT_FALSE(ctx.areDisjoint(f1, f2));
  ctx.fillFunction(f1, kUnd, kNone, kNone, numParam, false, false);
  ctx.fillFunction(f2, kUnd, kNone, kNone, numParam, false, false);
  EXPECT_TRUE(sub(f1, f2));

  // The superclass chain of a reserved class is exact from its reservation
  // (mutation: answer a reserved class by id).
  Type base = ctx.createClassInstance(kNone, strTab_.getIdentifier("B"), {});
  Type derived = ctx.reserveClassInstance(base);
  EXPECT_TRUE(sub(derived, base));
  EXPECT_FALSE(ctx.areDisjoint(derived, base));

  // The rest elements are payloads of the rest arrays (mutation: read them
  // without the unfilled guard: the first query answers true from two NoType
  // elements and memoizes it).
  Type ra = ctx.reserveArray();
  Type rb = ctx.reserveArray();
  Type fa = fn(ctx, kUnd, {}, kNone, ra);
  Type fb = fn(ctx, kUnd, {}, kNone, rb);
  EXPECT_FALSE(sub(fb, fa));
  ctx.fillArray(ra, kStr);
  ctx.fillArray(rb, kNum);
  EXPECT_FALSE(sub(fb, fa));
  Type rc = ctx.reserveArray();
  Type rd = ctx.reserveArray();
  Type fc = fn(ctx, kUnd, {}, kNone, rc);
  Type fd = fn(ctx, kUnd, {}, kNone, rd);
  EXPECT_FALSE(sub(fd, fc));
  ctx.fillArray(rc, kNum);
  ctx.fillArray(rd, kNum);
  EXPECT_TRUE(sub(fd, fc));
}

/// Two equivalent ids: the operations keep the smaller one (DS9).
TEST_F(DeepSubtypeTest, Equivalence) {
  // type A = A[], twice.
  Type l1 = ctx.reserveArray();
  ctx.fillArray(l1, l1);
  Type l2 = ctx.reserveArray();
  ctx.fillArray(l2, l2);
  ASSERT_LT(l1.getRawId(), l2.getRawId());
  EXPECT_TRUE(ctx.equivalent(l1, l2));

  // Mutation: unionTy returns its second operand for mutual subsets.
  EXPECT_EQ(ctx.unionTy(l1, l2), l1);
  EXPECT_EQ(ctx.unionTy(l2, l1), l1);
  // Mutation: intersection returns its first operand for mutual subsets.
  EXPECT_EQ(ctx.intersectTy(l1, l2), l1);
  EXPECT_EQ(ctx.intersectTy(l2, l1), l1);
  // Mutation: intersectTy's union path tests only whether its second operand
  // is a subset of its first (intersectTy(L2, L1|number) is L1).
  Type l1OrNum = ctx.unionTy(l1, kNum);
  EXPECT_EQ(ctx.intersectTy(l2, l1OrNum), l2);
  EXPECT_EQ(ctx.intersectTy(l1OrNum, l2), l2);
  // Mutation: isProperSubsetOf as a subset with a different id.
  EXPECT_FALSE(ctx.isProperSubsetOf(l1, l2));
  EXPECT_FALSE(ctx.isProperSubsetOf(l2, l1));
  EXPECT_TRUE(ctx.subtractTy(l1, l2).isNoType());
  EXPECT_TRUE(ctx.equivalent(ctx.createTuple({l1}), ctx.createTuple({l2})));

  // Mutation: normalization drops both equivalent arms (2 arms).
  Type joined = ctx.unionTy(ctx.unionTy(l1, kNum), ctx.unionTy(l2, kStr));
  EXPECT_EQ(ctx.countKinds(joined), 3u);

  // A union built before the fills normalizes when it is joined later
  // (mutation: normalization keeps both, as when only arms of different
  // inputs are compared: 3 arms).
  Type r1 = ctx.reserveArray();
  Type r2 = ctx.reserveArray();
  Type u = ctx.unionTy(r1, r2);
  ctx.fillArray(r1, r1);
  ctx.fillArray(r2, r2);
  EXPECT_EQ(ctx.countKinds(u), 2u);
  EXPECT_EQ(ctx.countKinds(ctx.unionTy(u, kNum)), 2u);
}

/// A sub-result computed under the assumption of an enclosing pair is not
/// memoized (mutation: memoize finished sub-results).
TEST_F(DeepSubtypeTest, MemoNotPolluted) {
  // A = (p: Q) => number, B1 = (p: R) => string, R = () => A, Q = () => B1.
  Type a = ctx.reserveFunction();
  Type b1 = ctx.reserveFunction();
  Type r = fn(ctx, a);
  Type q = fn(ctx, b1);
  ctx.fillFunction(a, kNum, kNone, kNone, {param(q)}, false, false);
  ctx.fillFunction(b1, kStr, kNone, kNone, {param(r)}, false, false);
  // Inside this query, (R, Q) holds under the assumption (A, B1).
  EXPECT_FALSE(sub(a, b1));
  EXPECT_FALSE(sub(r, q));
}

/// A resolved top-level answer is memoized: asking it again walks nothing, and
/// a later query that reaches it as a sub-pair reads it from the memo
/// (mutations: never write the memo, which fails both; drop the memo lookup
/// in the query's askPair, which fails the second).
TEST_F(DeepSubtypeTest, MemoReuse) {
  // type F = (x: number) => F, and its unrolling
  // type G = (x: number) => (x: number) => G
  Type f = ctx.reserveFunction();
  ctx.fillFunction(f, f, kNone, kNone, {param(kNum)}, false, false);
  Type g = ctx.reserveFunction();
  ctx.fillFunction(
      g, fn(ctx, g, {param(kNum)}), kNone, kNone, {param(kNum)}, false, false);
  ASSERT_GT(walksToRelate(ctx, f, g), 0u);
  EXPECT_EQ(walksToRelate(ctx, f, g), 0u);
  // () => F <: () => G walks only its own pair: (F, G) comes from the memo.
  EXPECT_EQ(walksToRelate(ctx, fn(ctx, f), fn(ctx, g)), 1u);
}

/// A pair that held only under an assumption that a failing union alternative
/// refuted is decided again by the next alternative (mutation: keep the
/// provisional entries of a pair that finishes false).
TEST_F(DeepSubtypeTest, InvalidationAcrossUnionAlternatives) {
  Type a = ctx.reserveFunction();
  Type b1 = ctx.reserveFunction();
  Type r = fn(ctx, a);
  Type q = fn(ctx, b1);
  ctx.fillFunction(a, kNum, kNone, kNone, {param(q)}, false, false);
  ctx.fillFunction(b1, kStr, kNone, kNone, {param(r)}, false, false);
  // B2 = (p: R) => number, created after B1, so the union-right rule tries
  // B1 first; W = () => A, Z = () => B1 | B2.
  Type b2 = fn(ctx, kNum, {param(r)});
  ASSERT_LT(b1.getRawId(), b2.getRawId());
  Type w = fn(ctx, a);
  Type z = fn(ctx, ctx.unionTy(b1, b2));
  EXPECT_FALSE(sub(w, z));
  EXPECT_FALSE(sub(a, b2));
}

/// \return A_n and B_n of DS10's chain, A_0 = B_0 = number and
///   A_i = tuple(A_{i-1}, A_{i-1}): A interned, B by reserve and fill.
std::pair<Type, Type> openChain(TypeContext &ctx, unsigned n) {
  Type a = kNum;
  Type b = kNum;
  for (unsigned i = 1; i <= n; ++i) {
    a = ctx.createTuple({a, a});
    Type next = ctx.reserveTuple();
    ctx.fillTuple(next, {b, b});
    b = next;
  }
  return {a, b};
}

/// \return X_n of the chain closed into a cycle, X_1 = tuple(X_n, X_n) and
///   X_i = tuple(X_{i-1}, X_{i-1}), built by reserve and fill.
Type closedChain(TypeContext &ctx, unsigned n) {
  std::vector<Type> x;
  for (unsigned i = 0; i < n; ++i)
    x.push_back(ctx.reserveTuple());
  ctx.fillTuple(x[0], {x[n - 1], x[n - 1]});
  for (unsigned i = 1; i < n; ++i)
    ctx.fillTuple(x[i], {x[i - 1], x[i - 1]});
  return x[n - 1];
}

/// Within a query each pair is decided once (mutation: no table of finished
/// pairs, so the open chain costs (4^n - 1) / 3 walks, 1365 at n = 6).
TEST(DeepSubtypeReuseTest, ReuseWithinQuery) {
  // (A_n, B_n) once, then (A_i, B_i) and (B_i, A_i) for 1 <= i < n.
  {
    TypeContext ctx;
    auto [a, b] = openChain(ctx, 6);
    ASSERT_EQ(walksToRelate(ctx, a, b), 11u);
  }
  for (unsigned n : {16u, 32u}) {
    TypeContext ctx;
    auto [a, b] = openChain(ctx, n);
    EXPECT_EQ(walksToRelate(ctx, a, b), 2 * n - 1) << "n = " << n;
  }
  // The cycle: each of the n pairs in both directions.
  for (unsigned n : {6u, 16u}) {
    TypeContext ctx;
    Type a = closedChain(ctx, n);
    Type b = closedChain(ctx, n);
    EXPECT_EQ(walksToRelate(ctx, a, b), 2 * n) << "n = " << n;
  }
}

/// The pre-filter decides arity, rest presence, the flags and tuple lengths
/// without a walk. Mutations: each check out of prefilterRejects, or
/// prefilterRejects returning false. The rules' entry asserts call the same
/// predicate, so they cannot fire; the wrong answer (true) or the walk count
/// fails here. An arity or tuple-length mutation then also reads past the
/// shorter parameter or element list in the reverse query, which aborts in a
/// Debug build (undefined behavior with asserts off).
TEST_F(DeepSubtypeTest, PreFilter) {
  Type arrNum = ctx.createArray(kNum);
  std::pair<Type, Type> pairs[] = {
      {fn(ctx, kUnd, {param(kNum)}), fn(ctx, kUnd, {param(kNum), param(kNum)})},
      {fn(ctx, kUnd, {}, kNone, arrNum), fn(ctx, kUnd)},
      {fn(ctx, kObj, {}, kNone, kNone, true), fn(ctx, kObj)},
      {fn(ctx, kObj, {}, kNone, kNone, false, true), fn(ctx, kObj)},
      {ctx.createTuple({kNum}), ctx.createTuple({kNum, kNum})},
  };
  for (auto [a, b] : pairs) {
    uint64_t before = ctx.testDeepWalks();
    EXPECT_FALSE(sub(a, b)) << str(ctx, a) << " <: " << str(ctx, b);
    EXPECT_FALSE(sub(b, a)) << str(ctx, b) << " <: " << str(ctx, a);
    EXPECT_EQ(ctx.testDeepWalks(), before) << str(ctx, a);
  }
}

/// Coprime cycles C_i = tuple(C_{(i+1) mod 3}) and D_j = tuple(D_{(j+1) mod
/// 5}). \return the walks to relate C_0 and D_0.
uint64_t coprimeCycleWalks() {
  TypeContext ctx;
  auto cycle = [&ctx](unsigned len) {
    std::vector<Type> c;
    for (unsigned i = 0; i < len; ++i)
      c.push_back(ctx.reserveTuple());
    for (unsigned i = 0; i < len; ++i)
      ctx.fillTuple(c[i], {c[(i + 1) % len]});
    return c[0];
  };
  Type c0 = cycle(3);
  Type d0 = cycle(5);
  return walksToRelate(ctx, c0, d0);
}

/// A shape of DS10's work bound of size \p n, built in \p ctx: the two types
/// to relate.
using Shape =
    std::function<std::pair<Type, Type>(TypeContext &ctx, unsigned n)>;

/// F = (x: number) => F against its n-fold unrolling.
std::pair<Type, Type> unrollingShape(TypeContext &ctx, unsigned n) {
  Type f = ctx.reserveFunction();
  ctx.fillFunction(f, f, kNone, kNone, {param(kNum)}, false, false);
  std::vector<Type> g;
  for (unsigned i = 0; i < n; ++i)
    g.push_back(ctx.reserveFunction());
  for (unsigned i = 0; i < n; ++i) {
    ctx.fillFunction(
        g[i], g[(i + 1) % n], kNone, kNone, {param(kNum)}, false, false);
  }
  return {f, g[0]};
}

/// U_1 = null | t_1 | a_1 and U_i = null | tuple(U_{i-1}) | array(U_{i-1}),
/// with t_1 = tuple(U_n) and a_1 = array(U_n) filled last. \return U_n.
Type unionHeavy(TypeContext &ctx, unsigned n) {
  Type t1 = ctx.reserveTuple();
  Type a1 = ctx.reserveArray();
  Type u = ctx.unionTy(ctx.unionTy(Type::createNull(), t1), a1);
  for (unsigned i = 2; i <= n; ++i) {
    u = ctx.unionTy(
        ctx.unionTy(Type::createNull(), ctx.createTuple({u})),
        ctx.createArray(u));
  }
  ctx.fillTuple(t1, {u});
  ctx.fillArray(a1, u);
  return u;
}

/// unionHeavy against a second copy.
std::pair<Type, Type> unionHeavyShape(TypeContext &ctx, unsigned n) {
  Type u = unionHeavy(ctx, n);
  return {u, unionHeavy(ctx, n)};
}

/// tuple(f_1, ..., f_K), f_i = (x: T) => {k_i: number} over T = [number, T],
/// against the same over a second copy of T; the return types are shared.
std::pair<Type, Type> sharedTypesShape(TypeContext &ctx, unsigned k) {
  // The field names outlive every context that refers to them.
  static BumpPtrAllocator alloc;
  static StringTable strTab{alloc};
  auto recursive = [&ctx]() {
    Type t = ctx.reserveTuple();
    ctx.fillTuple(t, {kNum, t});
    return t;
  };
  Type t1 = recursive();
  Type t2 = recursive();
  llvh::SmallVector<Type, 16> fs1;
  llvh::SmallVector<Type, 16> fs2;
  for (unsigned i = 0; i < k; ++i) {
    Identifier name = strTab.getIdentifier("k" + std::to_string(i));
    Type ret = ctx.createExactObject({{name, kNum}});
    fs1.push_back(fn(ctx, ret, {param(t1)}));
    fs2.push_back(fn(ctx, ret, {param(t2)}));
  }
  return {ctx.createTuple(fs1), ctx.createTuple(fs2)};
}

/// X_i = tuple(X_{i+1}) for i < n and X_n = tuple(X_1, ..., X_{n-1}).
/// \return X_1.
Type dependencyChain(TypeContext &ctx, unsigned n) {
  std::vector<Type> x;
  for (unsigned i = 0; i < n; ++i)
    x.push_back(ctx.reserveTuple());
  for (unsigned i = 0; i + 1 < n; ++i)
    ctx.fillTuple(x[i], {x[i + 1]});
  ctx.fillTuple(x[n - 1], llvh::ArrayRef<Type>(x).drop_back());
  return x[0];
}

/// dependencyChain against a copy.
std::pair<Type, Type> dependencyShape(TypeContext &ctx, unsigned n) {
  Type x = dependencyChain(ctx, n);
  return {x, dependencyChain(ctx, n)};
}

/// The open chain of ReuseWithinQuery.
std::pair<Type, Type> openChainShape(TypeContext &ctx, unsigned n) {
  return openChain(ctx, n);
}

/// The closed chain of ReuseWithinQuery against a copy.
std::pair<Type, Type> closedChainShape(TypeContext &ctx, unsigned n) {
  Type a = closedChain(ctx, n);
  return {a, closedChain(ctx, n)};
}

/// \return the walks to relate the two types of \p shape at size \p n, in a
///   fresh context.
uint64_t shapeWalks(const Shape &shape, unsigned n) {
  TypeContext ctx;
  auto [a, b] = shape(ctx, n);
  return walksToRelate(ctx, a, b);
}

/// Two copies A and B of A = {+f_1: A, ..., +f_n: A} in a fresh context:
/// \return the pre-filter runs to decide that they are equivalent, after
///   checking the walks. Each of the two queries has one pair state, reached
///   again along each of its n fields.
uint64_t wideRecursivePrefilterChecks(unsigned n) {
  BumpPtrAllocator alloc;
  StringTable strTab{alloc};
  TypeContext ctx;
  auto wide = [&]() {
    Type t = ctx.reserveExactObject();
    std::vector<ExactObjectField> fields;
    for (unsigned i = 0; i < n; ++i) {
      fields.push_back(
          ExactObjectField{
              strTab.getIdentifier("f" + std::to_string(i)),
              t,
              ObjectFieldVariance::ReadOnly});
    }
    ctx.fillExactObject(t, fields);
    return t;
  };
  Type a = wide();
  Type b = wide();
  uint64_t walks = ctx.testDeepWalks();
  uint64_t before = ctx.testPrefilterChecks();
  EXPECT_TRUE(ctx.equivalent(a, b));
  EXPECT_EQ(ctx.testDeepWalks() - walks, 2u) << "n = " << n;
  return ctx.testPrefilterChecks() - before;
}

/// In a fresh context, X and Y with n read-only number fields whose names
/// differ only in the last one, Y the smaller id: \return the pre-filter runs
///   to decide that {+g_1: X, ..., +g_n: X} is a subtype of
///   {+g_1: Y | X, ..., +g_n: Y | X}. Each field asks (X, Y) first, which the
///   pre-filter rejects after comparing all n names, and then (X, X).
uint64_t rejectedPairPrefilterChecks(unsigned n) {
  BumpPtrAllocator alloc;
  StringTable strTab{alloc};
  TypeContext ctx;
  auto object = [&](const char *prefix, const char *last, Type fieldType) {
    std::vector<ExactObjectField> fields;
    for (unsigned i = 0; i < n; ++i) {
      std::string name =
          i + 1 == n ? std::string(last) : prefix + std::to_string(i);
      fields.push_back(
          ExactObjectField{
              strTab.getIdentifier(name),
              fieldType,
              ObjectFieldVariance::ReadOnly});
    }
    return ctx.createExactObject(fields);
  };
  Type num = Type::createNumber();
  Type y = object("f", "y", num);
  Type x = object("f", "x", num);
  Type outerX = object("g", "g", x);
  Type outerYX = object("g", "g", ctx.unionTy(y, x));
  uint64_t before = ctx.testPrefilterChecks();
  EXPECT_TRUE(ctx.isSubsetOf(outerX, outerYX)) << "n = " << n;
  return ctx.testPrefilterChecks() - before;
}

/// DS10's work bound in walks: every pair below is related, and the walks
/// grow linearly with the pair states (coprime cycles: with n * m).
TEST(DeepSubtypeWorkBoundTest, WorkBound) {
  uint64_t coprime = coprimeCycleWalks();
  EXPECT_GE(coprime, 15u);
  EXPECT_LE(coprime, 30u);

  /// A shape whose walks grow linearly with its size.
  struct Linear {
    /// The name of the shape, for messages.
    const char *name;
    /// Builds the shape.
    Shape shape;
    /// The smaller of the two sizes compared.
    unsigned n;
  };
  Linear shapes[] = {
      {"unrolling", unrollingShape, 32},
      {"union-heavy", unionHeavyShape, 32},
      {"shared types", sharedTypesShape, 16},
      {"dependency bookkeeping", dependencyShape, 32},
  };
  for (const Linear &s : shapes) {
    uint64_t small = shapeWalks(s.shape, s.n);
    uint64_t large = shapeWalks(s.shape, 2 * s.n);
    EXPECT_GT(small, 0u) << s.name;
    EXPECT_LE(large * 10, small * 22)
        << s.name << ": " << small << " walks at " << s.n << ", " << large
        << " at " << 2 * s.n;
  }

  // The edges count too: a wide object whose n fields lead back to its one
  // pair state. The pre-filter, which compares the n field names, runs once
  // per query, at its top; each edge finds the pair being decided first
  // (mutation: the pre-filter before askPair's lookups, n + 1 runs per
  // query).
  for (unsigned n : {32u, 64u})
    EXPECT_EQ(wideRecursivePrefilterChecks(n), 2u) << "n = " << n;

  // So does a pair that the pre-filter rejects, however often it is asked:
  // each of the n fields of the outer objects asks (X, Y), and the query
  // records the rejection. Two runs: the outer pair at the top, and (X, Y)
  // once (mutation: an unrecorded rejection, n + 1 runs, each comparing the
  // n field names).
  for (unsigned n : {32u, 64u})
    EXPECT_EQ(rejectedPairPrefilterChecks(n), 2u) << "n = " << n;
}

/// Two read-only cycles of coprime lengths n and n + 1, A_i = {+tag: string,
/// +next: A_{(i+1) mod n}} and B_j likewise, as lowering builds them for
/// `function id(x: A0 | B0)`: normalizing A0 | B0 relates A0 and B0 in both
/// directions, and each query has all n * (n + 1) pair states active at once
/// (its pairs (A_k mod n, B_k mod (n+1)) return to the first only after
/// n * (n + 1) steps). The engine keeps them on a work stack of its own, so
/// the depth costs memory, not the C++ stack (mutation: decide sub-pairs by
/// recursion, as first built: the test binary overflows its stack; an ASan
/// Debug build already at n = 160).
TEST(DeepSubtypeWorkBoundTest, DeepCoprimeCycles) {
  constexpr unsigned n = 300;
  BumpPtrAllocator alloc;
  StringTable strTab{alloc};
  TypeContext ctx;
  Identifier tag = strTab.getIdentifier("tag");
  Identifier next = strTab.getIdentifier("next");
  auto cycle = [&](unsigned len) {
    std::vector<Type> c;
    for (unsigned i = 0; i < len; ++i)
      c.push_back(ctx.reserveExactObject());
    for (unsigned i = 0; i < len; ++i) {
      ctx.fillExactObject(
          c[i],
          {ExactObjectField{tag, kStr, ObjectFieldVariance::ReadOnly},
           ExactObjectField{
               next, c[(i + 1) % len], ObjectFieldVariance::ReadOnly}});
    }
    return c[0];
  };
  Type a0 = cycle(n);
  Type b0 = cycle(n + 1);
  uint64_t before = ctx.testDeepWalks();
  EXPECT_EQ(ctx.unionTy(a0, b0), a0);
  EXPECT_EQ(ctx.testDeepWalks() - before, 2u * n * (n + 1));
}

/// DS10's work bound in time, which also sees the cost of the dependency
/// bookkeeping: each linear shape at n = 1000 and n = 2000, in a fresh context
/// each (a cold query; construction excluded). The walks grow exactly
/// linearly (WorkBound), so the time per walk must stay flat: at n = 2000 at
/// most 1.25 times its value at n = 1000, each the median of 5 queries. Run it
/// in a Release build.
TEST(DeepSubtypeWorkBoundTest, DISABLED_WorkBoundTiming) {
  /// A shape whose walks grow linearly with its size.
  struct Linear {
    /// The name of the shape, for messages.
    const char *name;
    /// Builds the shape.
    Shape shape;
  };
  Linear shapes[] = {
      {"unrolling", unrollingShape},
      {"union-heavy", unionHeavyShape},
      {"shared types", sharedTypesShape},
      {"dependency bookkeeping", dependencyShape},
      {"open chain", openChainShape},
      {"closed chain", closedChainShape},
  };
  // The median time per walk of 5 queries of shape at size n, in ns; the
  // number of walks of one query is stored to walks.
  auto nsPerWalk = [](const Shape &shape, unsigned n, uint64_t &walks) {
    std::vector<double> times;
    for (int run = 0; run < 5; ++run) {
      TypeContext ctx;
      auto [a, b] = shape(ctx, n);
      uint64_t before = ctx.testDeepWalks();
      auto start = std::chrono::steady_clock::now();
      bool holds = ctx.isSubsetOf(a, b);
      auto end = std::chrono::steady_clock::now();
      EXPECT_TRUE(holds);
      walks = ctx.testDeepWalks() - before;
      times.push_back(
          std::chrono::duration<double, std::nano>(end - start).count() /
          walks);
    }
    std::sort(times.begin(), times.end());
    return times[times.size() / 2];
  };
  for (const Linear &s : shapes) {
    uint64_t walks1 = 0;
    uint64_t walks2 = 0;
    double t1 = nsPerWalk(s.shape, 1000, walks1);
    double t2 = nsPerWalk(s.shape, 2000, walks2);
    llvh::outs() << s.name
                 << llvh::format(
                        ": n=1000 %.1f ns/walk (%llu walks), n=2000 %.1f "
                        "ns/walk (%llu walks), ratio %.2f\n",
                        t1,
                        (unsigned long long)walks1,
                        t2,
                        (unsigned long long)walks2,
                        t2 / t1);
    EXPECT_LE(t2, 1.25 * t1) << s.name;
  }
}

/// The cost of building a union (unionWidthCost).
struct UnionWidthCost {
  /// The leaf subtype checks of union normalization.
  uint64_t checks;
  /// The arms that union normalization visited as candidates to contain
  /// another arm.
  uint64_t visits;
};

/// How unionWidthCost builds its union.
enum class UnionBuild {
  /// In one call (unionOf).
  OneCall,
  /// Arm by arm (unionTy), as a fold does, in the order the arms were
  /// created: each arm has a larger id than the arms of the union it joins.
  InOrder,
  /// Arm by arm, the arms with an even index first and then the others: each
  /// of those falls between two arms of the union it joins, by id.
  Interleaved,
};

/// \return the cost to build, in a fresh context, the union of \p n exact
///   objects {+f: C_i} over n unrelated classes, pairwise unrelated with a
///   deep walk for each pair, as \p how says. The union must have n arms.
UnionWidthCost unionWidthCost(unsigned n, UnionBuild how) {
  BumpPtrAllocator alloc;
  StringTable strTab{alloc};
  TypeContext ctx;
  Identifier f = strTab.getIdentifier("f");
  llvh::SmallVector<Type, 16> arms;
  for (unsigned i = 0; i < n; ++i) {
    Type cls = ctx.createClassInstance(
        kNone, strTab.getIdentifier("C" + std::to_string(i)), {});
    arms.push_back(ctx.createExactObject(
        {ExactObjectField{f, cls, ObjectFieldVariance::ReadOnly}}));
  }
  uint64_t checks = ctx.testUnionLeafChecks();
  uint64_t visits = ctx.testUnionCandidateVisits();
  Type u = kNone;
  switch (how) {
    case UnionBuild::OneCall:
      u = ctx.unionOf(arms);
      break;
    case UnionBuild::InOrder:
      for (Type arm : arms)
        u = ctx.unionTy(u, arm);
      break;
    case UnionBuild::Interleaved:
      for (unsigned first : {0u, 1u})
        for (unsigned i = first; i < n; i += 2)
          u = ctx.unionTy(u, arms[i]);
      break;
  }
  EXPECT_EQ(ctx.countKinds(u), n);
  return {
      ctx.testUnionLeafChecks() - checks,
      ctx.testUnionCandidateVisits() - visits};
}

/// Building a union of n arms costs O(n^2) leaf checks, in one call and arm
/// by arm: the arms of a union that is not stale are pairwise unrelated, so
/// unionTy compares them only with the new arm (DS9). Mutations: unionTy
/// compares all the arms of its operands (arm by arm then costs about
/// n^3 / 3); and that, with unionOf folding unionTy. The arms it visits as
/// candidates are O(n^2) too: it skips an arm's own group without visiting
/// it, n * (n - 1) visits each way (mutations: visit every arm and test its
/// group, about n^3 / 3 arm by arm; sort the arms by id before taking each
/// group as a run, so that an interleaved arm splits the run of the union it
/// joins, about n^3 / 12 interleaved).
TEST(DeepSubtypeWorkBoundTest, UnionWidth) {
  for (UnionBuild how :
       {UnionBuild::OneCall, UnionBuild::InOrder, UnionBuild::Interleaved}) {
    for (unsigned n : {32u, 64u}) {
      UnionWidthCost cost = unionWidthCost(n, how);
      EXPECT_GT(cost.checks, 0u);
      EXPECT_LE(cost.checks, (uint64_t)n * n)
          << "build " << (int)how << ", n = " << n;
      EXPECT_LE(cost.visits, (uint64_t)n * n)
          << "build " << (int)how << ", n = " << n;
    }
  }
}

} // namespace
