/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// The deep subtype relation between structural IR types (DS5-DS8 and DS10 in
// doc/plans/ir-type/deep-structural-subtyping-design.md).

#include "hermes/IR/TypeContext.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/ErrorHandling.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace hermes {

/// One top-level deep subtype query. The relation is co-inductive: a pair
/// that is reached again while it is being decided is assumed to hold. Within
/// the query, every finished pair is kept, so each pair is decided once
/// unless a refuted assumption discards it. A pair that holds only under the
/// assumption of a pair still being decided stays provisional until that
/// pair finishes, in the form of Tarjan's strongly connected components
/// (DS10): each pair records the smallest discovery index of the pairs being
/// decided that it depends on, and the provisional pairs wait on a stack. The
/// query creates no type, and its results are dropped with it: only the
/// top-level answer is memoized, by TypeContext::deepLeafSubtype.
///
/// The pairs being decided are frames on a work stack of the query, not
/// calls on the C++ stack: a query can have as many pairs being decided at
/// once as it reaches pair states (two read-only cycles of coprime lengths n
/// and m reach n * m, all of them at once), so recursion would overflow the
/// C++ stack. The frame on top asks one question at a time. An answer that
/// a shortcut gives is fed straight back to it; any other question pushes
/// the frame that decides it, and that frame, once decided, pops and feeds
/// its answer to the frame below.
class SubtypeQuery {
 public:
  /// A query over the types of \p tc.
  explicit SubtypeQuery(const TypeContext &tc) : tc_(tc) {}

  /// \return whether the leaf \p a is a subtype of the leaf \p b, and whether
  ///   the answer is resolved: no comparison on any path needed the payload
  ///   of an unfilled entry.
  /// \pre the shallow answer for \p a and \p b is None, and if they are of
  ///   one structural kind, both are filled, the pre-filter does not reject
  ///   them and the memo has no answer for them (deepLeafSubtype).
  TypeContext::DeepAnswer run(uint32_t a, uint32_t b);

 private:
  /// A pair of type ids: the candidate subtype and supertype.
  using Pair = std::pair<uint32_t, uint32_t>;

  /// The kinds of frame on the work stack. A pair frame is of the kind of
  /// its two leaves and applies that kind's rule, one step at a time.
  enum class FrameKind : uint8_t {
    /// The union rules of one subset question, a TypeContext::ArmWalk, which
    /// asks leaf questions. It sits on the pair frame whose rule asked the
    /// question and decides no pair of its own.
    Arms,
    /// A pair of functions (DS5, functionStep).
    Function,
    /// A pair of arrays: equivalent elements (DS7, arrayStep).
    Array,
    /// A pair of tuples: equivalent elements at each position (DS7,
    /// tupleStep).
    Tuple,
    /// A pair of exact objects: each field of the first matches the field of
    /// the second at its position (DS6, exactObjectStep).
    ExactObject,
  };

  /// An entry of the work stack: a pair being decided (a pair frame), or the
  /// union rules of a question its pair frame asked (an Arms frame).
  struct Frame {
    /// What the frame decides.
    FrameKind kind;
    /// For a pair frame: the candidate subtype.
    uint32_t a;
    /// For a pair frame: the candidate supertype.
    uint32_t b;
    /// For a pair frame: the next step of its rule, numbered by the rule
    /// (functionStep and the others).
    uint32_t step;
    /// For a pair frame: the discovery index of the pair.
    uint64_t index;
    /// For a pair frame: the smallest discovery index of the pairs that its
    /// answer so far depends on, or its own index (see Finished::low).
    uint64_t low;
    /// For a pair frame: the size of provisional_ when it was pushed. The
    /// entries from there on finished while it was being decided.
    size_t mark;
    /// For an Arms frame: the walk of the union rules.
    TypeContext::ArmWalk walk;
  };

  /// The reply to a question: its answer, or the frame to push to find it.
  struct Reply {
    /// The kinds of reply.
    enum class Kind : uint8_t {
      /// The answer is known (holds).
      Answer,
      /// The pair (a, b) must be decided first: push its pair frame.
      DecidePair,
      /// The union rules must decide whether a is a subset of b: push an
      /// Arms frame.
      WalkArms,
    };
    /// What the reply is.
    Kind kind;
    /// For an Answer: whether the relation holds.
    bool holds;
    /// For DecidePair and WalkArms: the candidate subtype.
    uint32_t a;
    /// For DecidePair and WalkArms: the candidate supertype.
    uint32_t b;

    /// \return the reply that answers \p holds.
    static Reply answer(bool holds) {
      return {Kind::Answer, holds, 0, 0};
    }
    /// \return the reply that the pair (\p a, \p b) must be decided.
    static Reply decidePair(uint32_t a, uint32_t b) {
      return {Kind::DecidePair, false, a, b};
    }
    /// \return the reply that the union rules must decide whether \p a is a
    ///   subset of \p b.
    static Reply walkArms(Type a, Type b) {
      return {Kind::WalkArms, false, a.getRawId(), b.getRawId()};
    }
  };

  /// What a step of a rule does.
  enum class Step : uint8_t {
    /// It asks a question.
    Ask,
    /// The rule holds: it has no more questions, and each held.
    Holds,
    /// The rule fails: a check of the step failed.
    Fails,
  };

  /// A pair decided in this query.
  struct Finished {
    /// Whether the subtype relation holds.
    bool holds;
    /// Whether it holds only under the assumption of a pair still being
    /// decided, whose discovery index is low or below.
    bool provisional;
    /// For a provisional entry, the smallest discovery index of the pairs it
    /// depended on when it finished. That pair may have finished since: it
    /// then passed its own dependencies on to the pair being decided under
    /// it, so a pair that reuses the entry still waits for the right one.
    uint64_t low;
  };

  /// The context of the types.
  const TypeContext &tc_;
  /// Whether some comparison needed the payload of an unfilled entry and
  /// answered by id. Sticky: such an answer may change after the fill, so the
  /// whole query is unresolved.
  bool unresolved_ = false;
  /// The work stack, the top last.
  llvh::SmallVector<Frame, 16> frames_{};
  /// The discovery index of each pair being decided.
  llvh::DenseMap<Pair, uint64_t> active_{};
  /// The pairs decided so far in this query.
  llvh::DenseMap<Pair, Finished> table_{};
  /// The provisional entries of table_, in the order they finished.
  llvh::SmallVector<Pair, 16> provisional_{};
  /// The discovery index of the next pair.
  uint64_t nextIndex_ = 0;

  /// Run the work stack, starting with the frame that \p reply names, until
  /// it is empty. \return the answer of that frame.
  bool decide(Reply reply);
  /// Push the frame that \p reply, a DecidePair or WalkArms reply, names.
  void push(Reply reply);
  /// Push the pair frame of (\p a, \p b), two filled leaves of one
  /// structural kind, and make the pair active.
  void pushPair(uint32_t a, uint32_t b);
  /// Pop the top frame, a pair frame decided with the answer \p holds, and
  /// record its result: final if false or if it depends on no pair still
  /// being decided, else provisional.
  void finishPair(bool holds);

  /// Feed \p answer, the answer to the question the Arms frame \p f asked
  /// last, if any, to its walk, and continue the walk. \return its answer,
  /// or the reply to push for a leaf question it asks.
  Reply resumeArms(Frame &f, llvh::Optional<bool> answer);
  /// Feed \p answer, the answer to the question the pair frame \p f asked
  /// last, if any, to its rule, and continue the rule. \return its answer,
  /// or the reply to push for a question it asks.
  Reply resumePair(Frame &f, llvh::Optional<bool> answer);

  /// \return the answer to whether \p x is a subset of \p y, or the reply to
  ///   push to find it: the checks at the top of isSubsetOf
  ///   (TypeContext::subsetFastPath), then the union rules in an Arms frame
  ///   of their own, or, for two leaves, the leaf rule.
  Reply askSubset(Type x, Type y);
  /// \return the answer to whether the leaf \p a is a subtype of the leaf
  ///   \p b, or the reply to push to find it: the shallow answer where there
  ///   is one, else the deep answer for two leaves of the same structural
  ///   kind (askPair), or for the two arrays that a cross-kind rule compares.
  Reply askLeaf(uint32_t a, uint32_t b);
  /// \return the answer to whether \p a, a class whose superclass chain ends
  ///   at an array, is a subtype of the array \p b, or the reply to push:
  ///   the array at the end of the chain is a subset of \p b (DS7). The rule
  ///   asks one question, whose answer is its own, so it takes no frame: it
  ///   replies with that question's reply. askSubset answers identity first,
  ///   even for an unfilled array, and gives two distinct arrays to askPair.
  Reply classToArray(uint32_t a, uint32_t b);
  /// \return the answer to whether the class constructor \p a, keyed by an
  ///   array or by a class whose superclass chain ends at one, is a subtype
  ///   of \p b, keyed by an array, or the reply to push: that array is a
  ///   subset of \p b's key (DS8). It takes no frame, as classToArray.
  Reply arrayKeyedConstructors(uint32_t a, uint32_t b);
  /// \return the answer to whether \p a is a subtype of \p b, two distinct
  ///   leaves of the same structural kind, or the reply to push to decide
  ///   the pair, at most once per query: by id if either is unfilled, by
  ///   the pre-filter, by the memo, by an earlier result of this query, or
  ///   by the co-inductive assumption if the pair is being decided.
  Reply askPair(uint32_t a, uint32_t b);

  /// Take the next step of the rule of the pair frame \p f: \return Ask with
  /// the question in \p x and \p y, whether x is a subset of y, or whether
  /// the rule holds or fails.
  Step nextStep(Frame &f, Type &x, Type &y);
  /// The rule for two functions (DS5). Step 0 is 'this', steps 1 to n the n
  /// parameters, step n + 1 the rest parameter and step n + 2 the return
  /// type.
  Step functionStep(Frame &f, Type &x, Type &y);
  /// The rule for two arrays: equivalent elements (DS7). Step 0 asks whether
  /// the element of the first is a subset of the element of the second,
  /// step 1 the converse.
  Step arrayStep(Frame &f, Type &x, Type &y);
  /// The rule for two tuples: equivalent elements at each position (DS7).
  /// Step 2i asks whether element i of the first is a subset of element i of
  /// the second, step 2i + 1 the converse.
  Step tupleStep(Frame &f, Type &x, Type &y);
  /// The rule for two exact objects (DS6): each field of the first matches
  /// the field of the second at its position. A read-only or write-only
  /// field matches only a field of the same variance; then the field types
  /// are equivalent for an invariant field of the second, covariant for a
  /// read-only one and contravariant for a write-only one. Step 2i checks the
  /// variance of field i and asks its question, step 2i + 1 the converse
  /// for an invariant field.
  Step exactObjectStep(Frame &f, Type &x, Type &y);

  /// Lower the dependency of the innermost pair being decided, if any, to
  /// the discovery index \p low: the top frame, or the pair frame under it
  /// if the top is an Arms frame.
  void lowerCaller(uint64_t low);
};

TypeContext::DeepAnswer SubtypeQuery::run(uint32_t a, uint32_t b) {
  Reply reply;
  switch (tc_.entries_[a].kind) {
    case TypeKind::ClassInstance:
      reply = classToArray(a, b);
      break;
    case TypeKind::ClassConstructor:
      reply = arrayKeyedConstructors(a, b);
      break;
    default:
      // deepLeafSubtype took the shortcuts of askPair, and this query has no
      // results yet: the pair needs its rule.
      reply = Reply::decidePair(a, b);
      break;
  }
  bool holds = reply.kind == Reply::Kind::Answer ? reply.holds : decide(reply);
  return {holds, !unresolved_};
}

bool SubtypeQuery::decide(Reply reply) {
  push(reply);
  // The answer to the question that the top frame asked last, if any: none
  // for a frame just pushed.
  llvh::Optional<bool> answer;
  for (;;) {
    Frame &top = frames_.back();
    reply = top.kind == FrameKind::Arms ? resumeArms(top, answer)
                                        : resumePair(top, answer);
    if (reply.kind != Reply::Kind::Answer) {
      push(reply);
      answer = llvh::None;
      continue;
    }
    // The top frame is decided: its answer goes to the frame below.
    if (top.kind == FrameKind::Arms)
      frames_.pop_back();
    else
      finishPair(reply.holds);
    if (frames_.empty())
      return reply.holds;
    answer = reply.holds;
  }
}

void SubtypeQuery::push(Reply reply) {
  if (reply.kind == Reply::Kind::DecidePair) {
    pushPair(reply.a, reply.b);
    return;
  }
  assert(reply.kind == Reply::Kind::WalkArms && "an answer pushes no frame");
  Frame f{};
  f.kind = FrameKind::Arms;
  f.walk = TypeContext::ArmWalk{
      tc_, TypeContext::typeOf(reply.a), TypeContext::typeOf(reply.b)};
  frames_.push_back(f);
}

void SubtypeQuery::pushPair(uint32_t a, uint32_t b) {
  assert(
      !tc_.isUnfilled(a) && !tc_.isUnfilled(b) &&
      "an unfilled entry is answered by id");
  Frame f{};
  switch (tc_.entries_[a].kind) {
    case TypeKind::Function:
      f.kind = FrameKind::Function;
      break;
    case TypeKind::Array:
      f.kind = FrameKind::Array;
      break;
    case TypeKind::Tuple:
      f.kind = FrameKind::Tuple;
      break;
    case TypeKind::ExactObject:
      f.kind = FrameKind::ExactObject;
      break;
    default:
      llvm_unreachable("no deep rule for this kind");
  }
  f.a = a;
  f.b = b;
  f.step = 0;
  f.index = nextIndex_++;
  f.low = f.index;
  f.mark = provisional_.size();
  frames_.push_back(f);
  active_[{a, b}] = f.index;
  ++tc_.deepWalks_;
}

void SubtypeQuery::finishPair(bool holds) {
  Frame frame = frames_.pop_back_val();
  assert(frame.kind != FrameKind::Arms && "not a pair frame");
  Pair key{frame.a, frame.b};
  active_.erase(key);
  size_t mark = frame.mark;
  if (!holds) {
    // Final: assumptions only answer "holds" and every rule is monotone, so
    // the answer stays false without them. The entries that finished since
    // this pair started may depend on its refuted assumption: discard them.
    for (size_t i = mark, e = provisional_.size(); i < e; ++i)
      table_.erase(provisional_[i]);
    provisional_.resize(mark);
    table_[key] = Finished{false, false, 0};
  } else if (frame.low == frame.index) {
    // Every assumption this pair used was made inside its own walk, and
    // holds: the entries that finished since it started are final.
    for (size_t i = mark, e = provisional_.size(); i < e; ++i)
      table_[provisional_[i]].provisional = false;
    provisional_.resize(mark);
    table_[key] = Finished{true, false, 0};
  } else {
    table_[key] = Finished{true, true, frame.low};
    provisional_.push_back(key);
    lowerCaller(frame.low);
  }
}

SubtypeQuery::Reply SubtypeQuery::resumeArms(
    Frame &f,
    llvh::Optional<bool> answer) {
  if (answer)
    f.walk.answer(*answer);
  uint32_t x;
  uint32_t y;
  while (f.walk.next(tc_, x, y)) {
    Reply reply = askLeaf(x, y);
    if (reply.kind != Reply::Kind::Answer)
      return reply;
    f.walk.answer(reply.holds);
  }
  return Reply::answer(f.walk.result());
}

SubtypeQuery::Reply SubtypeQuery::resumePair(
    Frame &f,
    llvh::Optional<bool> answer) {
  // Every rule is a conjunction of its checks and questions: the first that
  // fails decides the pair.
  if (answer && !*answer)
    return Reply::answer(false);
  for (;;) {
    Type x = Type::createNoType();
    Type y = Type::createNoType();
    switch (nextStep(f, x, y)) {
      case Step::Holds:
        return Reply::answer(true);
      case Step::Fails:
        return Reply::answer(false);
      case Step::Ask:
        break;
    }
    Reply reply = askSubset(x, y);
    if (reply.kind != Reply::Kind::Answer)
      return reply;
    if (!reply.holds)
      return Reply::answer(false);
  }
}

SubtypeQuery::Reply SubtypeQuery::askSubset(Type x, Type y) {
  if (llvh::Optional<bool> fast = tc_.subsetFastPath(x, y))
    return Reply::answer(*fast);
  if (tc_.entries_[x.getRawId()].kind == TypeKind::Union ||
      tc_.entries_[y.getRawId()].kind == TypeKind::Union)
    return Reply::walkArms(x, y);
  // The union rules ask about two leaves themselves.
  return askLeaf(x.getRawId(), y.getRawId());
}

SubtypeQuery::Reply SubtypeQuery::askLeaf(uint32_t a, uint32_t b) {
  if (llvh::Optional<bool> shallow = tc_.shallowLeafSubtype(a, b))
    return Reply::answer(*shallow);
  switch (tc_.entries_[a].kind) {
    case TypeKind::ClassInstance:
      return classToArray(a, b);
    case TypeKind::ClassConstructor:
      return arrayKeyedConstructors(a, b);
    default:
      return askPair(a, b);
  }
}

SubtypeQuery::Reply SubtypeQuery::classToArray(uint32_t a, uint32_t b) {
  Type end = tc_.arrayChainEnd(TypeContext::typeOf(a));
  assert(
      tc_.getKind(end) == TypeKind::Array &&
      tc_.getKind(TypeContext::typeOf(b)) == TypeKind::Array &&
      "the shallow rule decides a chain that does not end at an array");
  Reply reply = askSubset(end, TypeContext::typeOf(b));
  assert(reply.kind != Reply::Kind::WalkArms && "two arrays have no arms");
  return reply;
}

SubtypeQuery::Reply SubtypeQuery::arrayKeyedConstructors(
    uint32_t a,
    uint32_t b) {
  Type end = tc_.arrayChainEnd(
      tc_.getClassConstructorInstance(TypeContext::typeOf(a)));
  Type key = tc_.getClassConstructorInstance(TypeContext::typeOf(b));
  assert(
      tc_.getKind(end) == TypeKind::Array &&
      tc_.getKind(key) == TypeKind::Array &&
      "the shallow rule decides keys that compare no two arrays");
  Reply reply = askSubset(end, key);
  assert(reply.kind != Reply::Kind::WalkArms && "two arrays have no arms");
  return reply;
}

SubtypeQuery::Reply SubtypeQuery::askPair(uint32_t a, uint32_t b) {
  assert(a != b && "identity is a shallow answer");
  if (tc_.isUnfilled(a) || tc_.isUnfilled(b)) {
    // Answer by id (DS10): distinct ids are not related.
    unresolved_ = true;
    return Reply::answer(false);
  }
  Pair key{a, b};
  auto memo = tc_.subtypeMemo_.find(key);
  if (memo != tc_.subtypeMemo_.end())
    return Reply::answer(memo->second);
  auto found = table_.find(key);
  if (found != table_.end()) {
    if (found->second.provisional)
      lowerCaller(found->second.low);
    return Reply::answer(found->second.holds);
  }
  auto activeIt = active_.find(key);
  if (activeIt != active_.end()) {
    // Co-induction: a pair reached again while it is being decided holds.
    lowerCaller(activeIt->second);
    return Reply::answer(true);
  }
  // The pre-filter comes after the lookups, and a pair it rejects goes into
  // the table: an edge that reaches a pair seen before costs a lookup,
  // whatever the number of field names (DS10). A rejection depends on no
  // other pair, so it is final. It is not memoized: the memo holds the
  // answers of top-level queries, and deepLeafSubtype applies the pre-filter
  // to a top-level pair before it reads the memo.
  ++tc_.prefilterChecks_;
  if (tc_.prefilterRejects(a, b)) {
    table_[key] = Finished{false, false, 0};
    return Reply::answer(false);
  }
  return Reply::decidePair(a, b);
}

SubtypeQuery::Step SubtypeQuery::nextStep(Frame &f, Type &x, Type &y) {
  switch (f.kind) {
    case FrameKind::Function:
      return functionStep(f, x, y);
    case FrameKind::Array:
      return arrayStep(f, x, y);
    case FrameKind::Tuple:
      return tupleStep(f, x, y);
    case FrameKind::ExactObject:
      return exactObjectStep(f, x, y);
    case FrameKind::Arms:
      break;
  }
  llvm_unreachable("an Arms frame has no rule");
}

SubtypeQuery::Step SubtypeQuery::functionStep(Frame &f, Type &x, Type &y) {
  assert(
      (f.step != 0 || !tc_.prefilterRejects(f.a, f.b)) &&
      "the pre-filter decides the header");
  Type ta = TypeContext::typeOf(f.a);
  Type tb = TypeContext::typeOf(f.b);
  llvh::ArrayRef<FunctionParam> paramsA = tc_.getFunctionParams(ta);
  llvh::ArrayRef<FunctionParam> paramsB = tc_.getFunctionParams(tb);
  uint32_t numParams = paramsA.size();
  for (;;) {
    uint32_t step = f.step++;
    if (step == 0) {
      // 'this' is contravariant; a function without one accepts any.
      Type thisA = tc_.getFunctionThis(ta);
      if (thisA.isNoType())
        continue;
      Type thisB = tc_.getFunctionThis(tb);
      if (thisB.isNoType())
        return Step::Fails;
      x = thisB;
      y = thisA;
      return Step::Ask;
    }
    if (step <= numParams) {
      // Parameters are contravariant, and a parameter that B's callers may
      // omit must be omittable in A (DS4; the flags are canonical).
      const FunctionParam &pa = paramsA[step - 1];
      const FunctionParam &pb = paramsB[step - 1];
      if (pb.isOptional && !pa.isOptional)
        return Step::Fails;
      x = TypeContext::typeOf(pb.typeId);
      y = TypeContext::typeOf(pa.typeId);
      return Step::Ask;
    }
    if (step == numParams + 1) {
      // Rest parameters: both arrays, with contravariant elements. A rest
      // type that is not an array relates the signature only to itself
      // (DS3).
      Type restA = tc_.getFunctionRest(ta);
      if (restA.isNoType())
        continue;
      Type restB = tc_.getFunctionRest(tb);
      if (tc_.getKind(restA) != TypeKind::Array ||
          tc_.getKind(restB) != TypeKind::Array)
        return Step::Fails;
      if (restA == restB)
        continue;
      // The elements are the payloads of the rest arrays: answer by id while
      // either is unfilled, as askPair does.
      if (tc_.isUnfilled(restA.getRawId()) ||
          tc_.isUnfilled(restB.getRawId())) {
        unresolved_ = true;
        return Step::Fails;
      }
      x = tc_.getArrayElementType(restB);
      y = tc_.getArrayElementType(restA);
      return Step::Ask;
    }
    if (step == numParams + 2) {
      // The return type is covariant.
      x = tc_.getFunctionReturn(ta);
      y = tc_.getFunctionReturn(tb);
      return Step::Ask;
    }
    return Step::Holds;
  }
}

SubtypeQuery::Step SubtypeQuery::arrayStep(Frame &f, Type &x, Type &y) {
  Type elemA = tc_.getArrayElementType(TypeContext::typeOf(f.a));
  Type elemB = tc_.getArrayElementType(TypeContext::typeOf(f.b));
  switch (f.step++) {
    case 0:
      x = elemA;
      y = elemB;
      return Step::Ask;
    case 1:
      x = elemB;
      y = elemA;
      return Step::Ask;
    default:
      return Step::Holds;
  }
}

SubtypeQuery::Step SubtypeQuery::tupleStep(Frame &f, Type &x, Type &y) {
  assert(
      (f.step != 0 || !tc_.prefilterRejects(f.a, f.b)) &&
      "the pre-filter decides the length");
  llvh::ArrayRef<Type> elemsA = tc_.getTupleElements(TypeContext::typeOf(f.a));
  llvh::ArrayRef<Type> elemsB = tc_.getTupleElements(TypeContext::typeOf(f.b));
  uint32_t step = f.step++;
  uint32_t i = step / 2;
  if (i == elemsA.size())
    return Step::Holds;
  bool converse = step % 2 == 1;
  x = converse ? elemsB[i] : elemsA[i];
  y = converse ? elemsA[i] : elemsB[i];
  return Step::Ask;
}

SubtypeQuery::Step SubtypeQuery::exactObjectStep(Frame &f, Type &x, Type &y) {
  assert(
      (f.step != 0 || !tc_.prefilterRejects(f.a, f.b)) &&
      "the pre-filter decides the field names");
  llvh::ArrayRef<ExactObjectField> fieldsA =
      tc_.getExactObjectFields(TypeContext::typeOf(f.a));
  llvh::ArrayRef<ExactObjectField> fieldsB =
      tc_.getExactObjectFields(TypeContext::typeOf(f.b));
  uint32_t step = f.step;
  uint32_t i = step / 2;
  if (i == fieldsA.size())
    return Step::Holds;
  const ExactObjectField &fa = fieldsA[i];
  const ExactObjectField &fb = fieldsB[i];
  if (step % 2 == 1) {
    // The converse for an invariant field: the field types are equivalent.
    f.step = step + 1;
    x = fb.type;
    y = fa.type;
    return Step::Ask;
  }
  if (fa.variance != ObjectFieldVariance::Invariant &&
      fa.variance != fb.variance)
    return Step::Fails;
  switch (fb.variance) {
    case ObjectFieldVariance::Invariant:
      f.step = step + 1;
      x = fa.type;
      y = fb.type;
      return Step::Ask;
    case ObjectFieldVariance::ReadOnly:
      f.step = step + 2;
      x = fa.type;
      y = fb.type;
      return Step::Ask;
    case ObjectFieldVariance::WriteOnly:
      f.step = step + 2;
      x = fb.type;
      y = fa.type;
      return Step::Ask;
  }
  llvm_unreachable("invalid ObjectFieldVariance");
}

void SubtypeQuery::lowerCaller(uint64_t low) {
  for (size_t i = frames_.size(); i-- != 0;) {
    if (frames_[i].kind != FrameKind::Arms) {
      frames_[i].low = std::min(frames_[i].low, low);
      return;
    }
  }
}

bool TypeContext::prefilterRejects(uint32_t a, uint32_t b) const {
  const TypeEntry &ea = entries_[a];
  const TypeEntry &eb = entries_[b];
  assert(ea.kind == eb.kind && "the pre-filter compares leaves of one kind");
  assert(!ea.unfilled && !eb.unfilled && "the pre-filter reads headers");
  switch (ea.kind) {
    case TypeKind::Function:
      return ea.function.paramCount != eb.function.paramCount ||
          (ea.function.restTypeId == kNoTypeId) !=
          (eb.function.restTypeId == kNoTypeId) ||
          ea.function.isAsync != eb.function.isAsync ||
          ea.function.isGenerator != eb.function.isGenerator;
    case TypeKind::Tuple:
      return ea.tuple.elemCount != eb.tuple.elemCount;
    case TypeKind::ExactObject: {
      if (ea.exactObject.fieldCount != eb.exactObject.fieldCount)
        return true;
      llvh::ArrayRef<ExactObjectField> fieldsA = getExactObjectFields(Type{a});
      llvh::ArrayRef<ExactObjectField> fieldsB = getExactObjectFields(Type{b});
      return !std::equal(
          fieldsA.begin(),
          fieldsA.end(),
          fieldsB.begin(),
          [](const ExactObjectField &x, const ExactObjectField &y) {
            return x.name == y.name;
          });
    }
    default:
      return false;
  }
}

TypeContext::DeepAnswer TypeContext::deepLeafSubtype(uint32_t a, uint32_t b)
    const {
  // Two leaves of one structural kind; the other pairs that reach here are a
  // class against an array and two class constructors.
  if (entries_[a].kind == entries_[b].kind &&
      entries_[a].kind != TypeKind::ClassConstructor) {
    // Answer by id (DS10): distinct ids are not related.
    if (isUnfilled(a) || isUnfilled(b))
      return {false, false};
    ++prefilterChecks_;
    if (prefilterRejects(a, b))
      return {false, true};
  }
  auto memo = subtypeMemo_.find({a, b});
  if (memo != subtypeMemo_.end())
    return {memo->second, true};
  DeepAnswer answer = SubtypeQuery(*this).run(a, b);
  // The query only reads the memo, so the pair is still absent.
  if (answer.resolved)
    subtypeMemo_.try_emplace({a, b}, answer.holds);
  return answer;
}

} // namespace hermes
