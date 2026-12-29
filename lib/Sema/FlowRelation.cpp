/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/FlowRelation.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseMapInfo.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/Casting.h"
#include "llvh/Support/ErrorHandling.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace hermes {
namespace flow {

namespace {

/// \return whether class \p a flows into class \p b: nominally, iff \p b is
///   \p a or on its superclass chain. Never needs a checked cast.
bool classFlows(ClassType *a, ClassType *b) {
  for (ClassType *cur = a; cur; cur = cur->getSuperClassInfo()) {
    if (cur == b)
      return true;
  }
  return false;
}

/// \return whether tuple \p a flows into tuple \p b: the same length and
///   equal element types at each position (tuples are invariant). Never needs
///   a checked cast.
bool tupleFlows(TupleType *a, TupleType *b) {
  auto aTypes = a->getTypes();
  auto bTypes = b->getTypes();
  if (aTypes.size() != bTypes.size())
    return false;
  for (size_t i = 0, e = aTypes.size(); i < e; ++i) {
    // TODO: This will be more complex when we allow variance in tuple types.
    if (!aTypes[i]->info->equals(bTypes[i]->info))
      return false;
  }
  return true;
}

} // namespace

/// One top-level flow query: whether a value of type `a` flows into `b` at the
/// outermost relation, which may use a checked cast. Every nested position
/// forbids a cast, so a nested relation is used only if it flows without one.
///
/// The relation is co-inductive: a nested relation that is reached again
/// while it is being decided is assumed to flow without a cast. Every nested
/// consumer rejects a result that needs a cast, so the assumption is the
/// usual one, and a relation that finishes otherwise refutes it. Only that
/// boolean, flows without a cast or not, of a nested relation is observable:
/// a nested consumer reads only it, and the union rules between them preserve
/// it (each arm, or some arm, flows without a cast). The outermost relation
/// depends on its nested relations only through that boolean.
///
/// Within the query, every finished nested relation is kept, keyed by
/// everything its result depends on (the pair, ThisFlowDirection and
/// CheckedCastMode), so each is decided once unless a refuted assumption
/// discards it. The relations that may use a cast are not kept: they are the
/// outermost relation and the relations below it through the union rules,
/// which strictly shrink the pair because unions are flattened, so a query
/// reaches each of them once, and none depends on an assumption. A
/// relation that flows only under the assumption of a relation still being
/// decided stays provisional until that relation finishes, in the form of
/// Tarjan's strongly connected components, as in the IR's SubtypeQuery
/// (lib/IR/TypeContextSubtype.cpp): each relation records the smallest
/// discovery index of the relations being decided that it depends on, and
/// the provisional relations wait on a stack. A relation that finishes and
/// does not flow without a cast refutes its own assumption, if one was made:
/// it discards the relations that finished since it started, which may
/// depend on it. Its result is final, since assumptions only say that
/// relations flow without a cast and every rule is monotone in that; whether
/// it needs a cast or does not flow at all matters only to the outermost
/// relation and the union rules above the first nested one, which depend on
/// no assumption. A relation that flows without a cast and whose index is
/// still its own is the root of its component: the relations that finished
/// since it started become final. The query's results are dropped with it.
///
/// The relations being decided are frames on a work stack of the query, not
/// calls on the C++ stack: a query can have as many relations being decided
/// at once as it reaches pairs of types (two read-only cycles of coprime
/// lengths n and m reach n * m, all at once), so recursion would overflow
/// the C++ stack. The frame on top asks one question at a time. An answer
/// that a fast path, a rule without nested relations, an earlier result, the
/// assumption or the pre-filter gives is fed straight back to it; any other
/// question pushes the frame that decides it, and that frame, once decided,
/// pops and feeds its result to the frame below.
class FlowRelation::Query {
 public:
  /// The kinds of frame on the work stack: the rules that decide a relation
  /// by nested relations. Each frame decides one relation.
  enum class FrameKind : uint8_t {
    /// `a` is a union: each of its arms flows into `b`; it needs a cast if
    /// any arm does (resumeUnionSource).
    UnionSource,
    /// `b` is a union, without an `any` or `mixed` arm, and `a` is not: `a`
    /// flows into an arm of `b`, without a cast if it does into some arm
    /// (resumeUnionTarget).
    UnionTarget,
    /// Two exact objects (exactObjectStep).
    ExactObject,
    /// Two typed functions of the same kind and flags (functionStep).
    Function,
  };

  /// The answer to a question, or the kind of frame that must find it. It is
  /// small, since every question returns one.
  struct Answer {
    /// Whether the result is known without a frame.
    bool known;
    /// For a known answer: the result.
    CanFlowResult result;
    /// Otherwise: the kind of frame that must decide the question.
    FrameKind kind;

    /// \return the known answer \p result.
    static Answer of(CanFlowResult result) {
      return {true, result, FrameKind::UnionSource};
    }
    /// \return the answer that a frame of kind \p kind must decide the
    ///   question.
    static Answer needs(FrameKind kind) {
      return {false, CanFlowResult{}, kind};
    }
  };

  /// \return whether \p a flows into \p b if a fast path or a rule without
  ///   nested relations decides it, else the kind of frame whose rule does.
  ///   The fast paths and rules apply in this order: identical types;
  ///   anything into `any` and `mixed`; `any` into anything, with a cast;
  ///   `empty` into anything; the union rules; then the rule of the kind of
  ///   \p a, which \p b must share: tuples, exact objects, classes, class
  ///   constructors (as their classes), functions and literals.
  static Answer ruleOf(TypeInfo *a, TypeInfo *b);

  /// \return whether a check of the rule of a \p kind frame for \p a into
  ///   \p b that needs no nested relation fails: for two exact objects, the
  ///   shape of the indexers, the field count, the field names in order, or
  ///   the variances (a read-only or write-only source flows only into the
  ///   same variance). The rule repeats these checks; checking them first
  ///   decides a mismatch, the common case, without a frame. Counts each pair
  ///   of exact objects it checks in the prefilterChecks_ of \p relation.
  static bool prefilterRejects(
      FlowRelation &relation,
      FrameKind kind,
      TypeInfo *a,
      TypeInfo *b);

  /// A query of \p relation.
  explicit Query(FlowRelation &relation) : relation_(relation) {}

  /// \return whether \p a flows into \p b at the outermost relation,
  ///   handling 'this' parameters by \p thisFlow.
  /// \pre ruleOf gives \p kind for \p a and \p b.
  CanFlowResult
  run(FrameKind kind, TypeInfo *a, TypeInfo *b, ThisFlowDirection thisFlow);

 private:
  /// The phases of the function rule, in the order it checks them.
  enum class FunctionPhase : uint8_t {
    /// The 'this' parameters.
    This,
    /// The fixed parameters that one function has beyond the other.
    Extra,
    /// The fixed parameters that both functions have.
    Common,
    /// The rest parameters.
    Rest,
    /// The return types.
    Return,
    /// No more checks: the rule holds.
    Done,
  };

  /// What a step of a rule does.
  enum class Step : uint8_t {
    /// It asks whether one type flows into another without a cast.
    Ask,
    /// The rule, or the position the step checked, holds without a question.
    Holds,
    /// The rule fails: a check of the step failed.
    Fails,
  };

  /// A relation, by everything its result depends on.
  struct Key {
    /// The source type.
    TypeInfo *a;
    /// The destination type.
    TypeInfo *b;
    /// How 'this' parameters are handled.
    ThisFlowDirection thisFlow;
    /// Whether the consumer can use a result that needs a checked cast.
    CheckedCastMode castMode;
  };

  /// The DenseMap traits of Key.
  struct KeyInfo {
    /// The pairs and modes that hash a Key.
    using Hashed = std::pair<std::pair<TypeInfo *, TypeInfo *>, unsigned>;

    /// \return the empty key, a pair of no TypeInfo.
    static Key getEmptyKey() {
      TypeInfo *empty = llvh::DenseMapInfo<TypeInfo *>::getEmptyKey();
      return {
          empty, empty, ThisFlowDirection::Default, CheckedCastMode::Allowed};
    }
    /// \return the tombstone key, a pair of no TypeInfo.
    static Key getTombstoneKey() {
      TypeInfo *tomb = llvh::DenseMapInfo<TypeInfo *>::getTombstoneKey();
      return {tomb, tomb, ThisFlowDirection::Default, CheckedCastMode::Allowed};
    }
    /// \return the hash of \p k.
    static unsigned getHashValue(const Key &k) {
      unsigned modes = (unsigned)k.thisFlow * 2 + (unsigned)k.castMode;
      return llvh::DenseMapInfo<Hashed>::getHashValue({{k.a, k.b}, modes});
    }
    /// \return whether \p x and \p y are the same relation.
    static bool isEqual(const Key &x, const Key &y) {
      return x.a == y.a && x.b == y.b && x.thisFlow == y.thisFlow &&
          x.castMode == y.castMode;
    }
  };

  /// An entry of the work stack: a relation being decided, and where its rule
  /// is.
  struct Frame {
    /// The rule that decides the relation.
    FrameKind kind;
    /// How the relation handles 'this' parameters.
    ThisFlowDirection thisFlow;
    /// Whether the relation's consumer can use a result that needs a cast.
    CheckedCastMode castMode;
    /// For a Function frame: the phase of the rule that the next step checks.
    FunctionPhase phase;
    /// For a UnionSource frame: some arm needs a cast. For a UnionTarget
    /// frame: some arm takes `a` only with a cast. For a Function frame: the
    /// parameter lists differ in a way that needs a cast.
    bool needCheckedCast;
    /// The source type.
    TypeInfo *a;
    /// The destination type.
    TypeInfo *b;
    /// The next step of the rule: for a union frame, the next arm; for an
    /// ExactObject frame, the next position; for a Function frame, the next
    /// step within the phase.
    uint32_t step;
    /// The discovery index of the relation.
    uint64_t index;
    /// The smallest discovery index of the relations that the result so far
    /// depends on, or its own index (see Finished::low).
    uint64_t low;
    /// The size of provisional_ when the frame was pushed. The entries from
    /// there on finished while it was being decided.
    uint32_t mark;
  };

  /// What the rule of a resumed frame replies: its result, or the frame to
  /// push for a question it asks.
  struct Reply {
    /// Whether the frame is decided.
    bool answered;
    /// For a decided frame: the result.
    CanFlowResult result;
    /// Otherwise: the frame to push, its relation and rule set.
    Frame frame;

    /// \return the reply that decides the frame with \p result.
    static Reply answer(CanFlowResult result) {
      return {true, result, Frame{}};
    }
    /// \return the reply that the frame of kind \p kind must decide whether
    ///   \p a flows into \p b, with \p thisFlow and \p castMode.
    static Reply decide(
        FrameKind kind,
        TypeInfo *a,
        TypeInfo *b,
        ThisFlowDirection thisFlow,
        CheckedCastMode castMode) {
      Frame f{};
      f.kind = kind;
      f.thisFlow = thisFlow;
      f.castMode = castMode;
      f.phase = FunctionPhase::This;
      f.a = a;
      f.b = b;
      return {false, CanFlowResult{}, f};
    }
  };

  /// A relation decided in this query.
  struct Finished {
    /// Its result.
    CanFlowResult result;
    /// Whether it flows only under the assumption of a relation still being
    /// decided, whose discovery index is low or below.
    bool provisional;
    /// For a provisional entry, the smallest discovery index of the relations
    /// it depended on when it finished. That relation may have finished
    /// since: it then passed its own dependencies on to the relation that
    /// asked it, so a relation that reuses the entry still waits for the
    /// right one.
    uint64_t low;
  };

  /// The relation that the query belongs to.
  FlowRelation &relation_;
  /// The work stack, the top last.
  llvh::SmallVector<Frame, 8> frames_{};
  /// The discovery index of each Forbidden relation being decided.
  llvh::SmallDenseMap<Key, uint64_t, 8, KeyInfo> active_{};
  /// The nested relations decided so far in this query.
  llvh::SmallDenseMap<Key, Finished, 8, KeyInfo> table_{};
  /// The provisional entries of table_, in the order they finished.
  llvh::SmallVector<Key, 8> provisional_{};
  /// The discovery index of the next relation.
  uint64_t nextIndex_ = 0;

  /// \return the relation that \p f decides.
  static Key keyOf(const Frame &f) {
    return {f.a, f.b, f.thisFlow, f.castMode};
  }

  /// Push \p f, a frame from Reply::decide, and, if Forbidden, make its
  /// relation active.
  void push(const Frame &f);
  /// Pop the top frame, decided with \p result, and record a nested
  /// relation: final if it does not flow without a cast or if it depends on
  /// no relation still being decided, else provisional.
  void finishPair(CanFlowResult result);

  /// Feed \p answer, the result of the question the frame \p f asked last,
  /// if any, to its rule, and continue the rule. \return its result, or the
  /// reply to push for a question it asks.
  Reply resume(Frame &f, llvh::Optional<CanFlowResult> answer);
  /// resume for a UnionSource frame: the arms of `a` in order, the first
  /// that does not flow deciding the frame.
  Reply resumeUnionSource(Frame &f, llvh::Optional<CanFlowResult> answer);
  /// resume for a UnionTarget frame: the arms of `b` in order, the first
  /// that `a` flows into without a cast deciding the frame.
  Reply resumeUnionTarget(Frame &f, llvh::Optional<CanFlowResult> answer);
  /// resume for an ExactObject or Function frame, whose rule is a
  /// conjunction of its checks and nested relations: the first that fails
  /// decides the frame.
  Reply resumeRule(Frame &f, llvh::Optional<CanFlowResult> answer);

  /// \return the answer to whether \p a flows into \p b, with \p thisFlow
  ///   and \p castMode, asked by the top frame, or the kind of frame to push
  ///   to find it: from ruleOf; else for a nested relation from askNested,
  ///   and for a relation that may use a cast from prefilterRejects. Such a
  ///   relation is never active and never kept (see the class comment).
  inline Answer ask(
      TypeInfo *a,
      TypeInfo *b,
      ThisFlowDirection thisFlow,
      CheckedCastMode castMode);
  /// \return the answer to whether \p a flows into \p b in a nested
  ///   position, whose rule is that of a frame of kind \p kind, or that kind
  ///   if a frame must find it: from an earlier result of this query, from
  ///   the co-inductive assumption if the relation is being decided, or from
  ///   prefilterRejects, whose rejection the query keeps.
  Answer askNested(
      FrameKind kind,
      TypeInfo *a,
      TypeInfo *b,
      ThisFlowDirection thisFlow);

  /// \return the step that checks a source value of variance \p av and type
  ///   \p aVal against a destination value of variance \p bv and type \p bVal
  ///   (a named field or an indexer value): it fails if \p av is read-only or
  ///   write-only and differs from \p bv; else for an invariant destination it
  ///   holds iff the types are equal, and for a read-only (write-only)
  ///   destination it asks whether \p aVal flows into \p bVal (\p bVal into
  ///   \p aVal), the question in \p x and \p y.
  static Step valueStep(
      Type *aVal,
      FieldVariance av,
      Type *bVal,
      FieldVariance bv,
      TypeInfo *&x,
      TypeInfo *&y);
  /// Take the next step of the rule of \p f, an ExactObject or Function
  /// frame: \return Ask with the question in \p x and \p y, whether x flows
  /// into y without a cast, or whether the rule holds or fails.
  Step nextStep(Frame &f, TypeInfo *&x, TypeInfo *&y);
  /// The rule for two exact objects. Without indexers: the same field names
  /// in the same order, each field of `a` matching the field of `b` by its
  /// variance (valueStep). Into an indexer: `a`'s indexer, with an equal key
  /// type and a value that matches by the field rule; else `a`'s fields,
  /// each matching the indexer's value by the field rule, into a read-only
  /// string-keyed indexer, and an object with no fields into any indexer.
  /// Step i checks position i: the indexer, or field i.
  Step exactObjectStep(Frame &f, TypeInfo *&x, TypeInfo *&y);
  /// The rule for two typed functions: compatible 'this', contravariant
  /// parameters, omittable where `b`'s callers may omit, a covariant return
  /// type; and whether only with a checked cast, which a change in the
  /// number of parameters needs. Each nested relation must flow without a
  /// cast. The phases go in the order of FunctionPhase.
  Step functionStep(Frame &f, TypeInfo *&x, TypeInfo *&y);

  /// \return the element type of the rest parameter of \p t, the last of its
  ///   parameters, or null if its type is not an Array<T>.
  Type *restElemOrNull(TypedFunctionType *t) const;

  /// Lower the dependency of the top frame, which asked the last question,
  /// to the discovery index \p low.
  void lowerCaller(uint64_t low);
};

FlowRelation::Query::Answer FlowRelation::Query::ruleOf(
    TypeInfo *a,
    TypeInfo *b) {
  if (a == b)
    return Answer::of({.canFlow = true});

  // _ -> any
  // _ -> mixed
  if (llvh::isa<AnyType>(b) || llvh::isa<MixedType>(b))
    return Answer::of({.canFlow = true});
  // any -> _
  if (llvh::isa<AnyType>(a))
    return Answer::of({.canFlow = true, .needCheckedCast = true});
  // empty -> _ (bottom type, flows into everything)
  if (llvh::isa<EmptyType>(a))
    return Answer::of({.canFlow = true});

  if (llvh::isa<UnionType>(a))
    return Answer::needs(FrameKind::UnionSource);
  if (auto *unionB = llvh::dyn_cast<UnionType>(b)) {
    // Shortcut the check if `b` has "all-accepting" arms.
    if (unionB->hasAny() || unionB->hasMixed())
      return Answer::of({.canFlow = true});
    return Answer::needs(FrameKind::UnionTarget);
  }

  if (auto *tupleA = llvh::dyn_cast<TupleType>(a)) {
    auto *tupleB = llvh::dyn_cast<TupleType>(b);
    return Answer::of({.canFlow = tupleB && tupleFlows(tupleA, tupleB)});
  }

  if (llvh::isa<ExactObjectType>(a)) {
    if (!llvh::isa<ExactObjectType>(b))
      return Answer::of({});
    return Answer::needs(FrameKind::ExactObject);
  }

  if (auto *classA = llvh::dyn_cast<ClassType>(a)) {
    auto *classB = llvh::dyn_cast<ClassType>(b);
    return Answer::of({.canFlow = classB && classFlows(classA, classB)});
  }

  if (auto *consA = llvh::dyn_cast<ClassConstructorType>(a)) {
    auto *consB = llvh::dyn_cast<ClassConstructorType>(b);
    return Answer::of(
        {.canFlow = consB &&
             classFlows(llvh::cast<ClassType>(consA->getClassType()->info),
                        llvh::cast<ClassType>(consB->getClassType()->info))});
  }

  if (auto *funcA = llvh::dyn_cast<BaseFunctionType>(a)) {
    auto *funcB = llvh::dyn_cast<BaseFunctionType>(b);
    if (!funcB)
      return Answer::of({});
    if (funcA->isAsync() != funcB->isAsync() ||
        funcA->isGenerator() != funcB->isGenerator())
      return Answer::of({});
    // Typed, untyped and native functions are incompatible types.
    if (funcA->getKind() != funcB->getKind())
      return Answer::of({});
    // Untyped functions can flow into each other.
    if (llvh::isa<UntypedFunctionType>(funcA))
      return Answer::of({.canFlow = true});
    // Native functions can flow into each other only if their signatures are
    // the same.
    if (auto *nativeA = llvh::dyn_cast<NativeFunctionType>(funcA)) {
      return Answer::of(
          {.canFlow = nativeA->getSignature() ==
               llvh::cast<NativeFunctionType>(funcB)->getSignature()});
    }
    return Answer::needs(FrameKind::Function);
  }

  // A literal flows into its base type, and into another literal of the same
  // kind when the value is identical.
  if (a->isLiteral()) {
    if (b->getKind() == widenLiteralKind(a->getKind()))
      return Answer::of({.canFlow = true});
    if (a->getKind() == b->getKind())
      return Answer::of({.canFlow = a->equals(b)});
    // A number literal flows into an integer type that contains it, but only
    // with a cast: the IR type of the literal is `number`, and the literal 0
    // can be -0, which the cast converts.
    auto *literal = llvh::dyn_cast<NumberLiteralType>(a);
    if (literal && isIntegerKind(b->getKind()) &&
        integerKindContains(b->getKind(), literal->getValue()))
      return Answer::of({.canFlow = true, .needCheckedCast = true});
    return Answer::of({});
  }

  // An integer is a number.
  if (isIntegerKind(a->getKind()) && llvh::isa<NumberType>(b))
    return Answer::of({.canFlow = true});
  return Answer::of({});
}

bool FlowRelation::Query::prefilterRejects(
    FlowRelation &relation,
    FrameKind kind,
    TypeInfo *a,
    TypeInfo *b) {
  if (kind != FrameKind::ExactObject)
    return false;
  ++relation.prefilterChecks_;
  auto *objA = llvh::cast<ExactObjectType>(a);
  auto *objB = llvh::cast<ExactObjectType>(b);
  auto varianceFails = [](FieldVariance av, FieldVariance bv) {
    return av != FieldVariance::None && av != bv;
  };
  if (objB->hasIndexer()) {
    const ExactObjectType::Indexer &bi = *objB->getIndexer();
    if (objA->hasIndexer())
      return varianceFails(objA->getIndexer()->variance, bi.variance);
    if (objA->getFields().empty())
      return false;
    if (!llvh::isa<StringType>(bi.keyType->info) ||
        bi.variance != FieldVariance::ReadOnly)
      return true;
    for (const ExactObjectType::Field &f : objA->getFields()) {
      if (varianceFails(f.variance, bi.variance))
        return true;
    }
    return false;
  }
  if (objA->hasIndexer())
    return true;
  llvh::ArrayRef<ExactObjectType::Field> aFields = objA->getFields();
  llvh::ArrayRef<ExactObjectType::Field> bFields = objB->getFields();
  if (aFields.size() != bFields.size())
    return true;
  for (size_t i = 0, e = aFields.size(); i < e; ++i) {
    if (aFields[i].name != bFields[i].name ||
        varianceFails(aFields[i].variance, bFields[i].variance))
      return true;
  }
  return false;
}

FlowRelation::CanFlowResult FlowRelation::Query::run(
    FrameKind kind,
    TypeInfo *a,
    TypeInfo *b,
    ThisFlowDirection thisFlow) {
  push(Reply::decide(kind, a, b, thisFlow, CheckedCastMode::Allowed).frame);
  // The result of the question that the top frame asked last, if any: none
  // for a frame just pushed.
  llvh::Optional<CanFlowResult> answer;
  for (;;) {
    Reply reply = resume(frames_.back(), answer);
    if (!reply.answered) {
      push(reply.frame);
      answer = llvh::None;
      continue;
    }
    // The top frame is decided: its result goes to the frame below.
    finishPair(reply.result);
    if (frames_.empty())
      return reply.result;
    answer = reply.result;
  }
}

void FlowRelation::Query::push(const Frame &f) {
  frames_.push_back(f);
  Frame &top = frames_.back();
  top.step = 0;
  top.index = nextIndex_++;
  top.low = top.index;
  top.mark = static_cast<uint32_t>(provisional_.size());
  // Only Forbidden relations are assumed: Allowed ones exist only at the
  // outermost relation and below it only through the union rules, which
  // strictly shrink the pair because unions are flattened.
  if (top.castMode == CheckedCastMode::Forbidden)
    active_[keyOf(top)] = top.index;
  ++relation_.pairWalks_;
}

void FlowRelation::Query::finishPair(CanFlowResult result) {
  Frame frame = frames_.pop_back_val();
  // A relation that may need a cast is not kept (see the class comment).
  if (frame.castMode == CheckedCastMode::Allowed) {
    assert(
        frame.low == frame.index && frame.mark == provisional_.size() &&
        "a relation that may need a cast depends on no assumption");
    return;
  }
  Key key = keyOf(frame);
  active_.erase(key);
  size_t mark = frame.mark;
  if (!result.canFlowWithoutCast()) {
    // Final, and the relation's own assumption, if it was made, is refuted:
    // the entries that finished since it started may depend on it, so
    // discard them.
    for (size_t i = mark, e = provisional_.size(); i < e; ++i)
      table_.erase(provisional_[i]);
    provisional_.resize(mark);
    table_[key] = Finished{result, false, 0};
  } else if (frame.low == frame.index) {
    // Every assumption this relation used was made inside its own walk, and
    // holds: the entries that finished since it started are final.
    for (size_t i = mark, e = provisional_.size(); i < e; ++i)
      table_.find(provisional_[i])->second.provisional = false;
    provisional_.resize(mark);
    table_[key] = Finished{result, false, 0};
  } else {
    table_[key] = Finished{result, true, frame.low};
    provisional_.push_back(key);
    lowerCaller(frame.low);
  }
}

FlowRelation::Query::Reply FlowRelation::Query::resume(
    Frame &f,
    llvh::Optional<CanFlowResult> answer) {
  switch (f.kind) {
    case FrameKind::UnionSource:
      return resumeUnionSource(f, answer);
    case FrameKind::UnionTarget:
      return resumeUnionTarget(f, answer);
    case FrameKind::ExactObject:
    case FrameKind::Function:
      return resumeRule(f, answer);
  }
  llvm_unreachable("invalid FrameKind");
}

FlowRelation::Query::Reply FlowRelation::Query::resumeUnionSource(
    Frame &f,
    llvh::Optional<CanFlowResult> answer) {
  // Every arm of `a` must flow into `b`.
  llvh::ArrayRef<Type *> arms = llvh::cast<UnionType>(f.a)->getTypes();
  if (answer) {
    if (!answer->canFlow)
      return Reply::answer(*answer);
    f.needCheckedCast |= answer->needCheckedCast;
  }
  TypeInfo *b = f.b;
  ThisFlowDirection thisFlow = f.thisFlow;
  CheckedCastMode castMode = f.castMode;
  for (size_t i = f.step, e = arms.size(); i < e; ++i) {
    TypeInfo *arm = arms[i]->info;
    Answer ans = ask(arm, b, thisFlow, castMode);
    if (!ans.known) {
      f.step = i + 1;
      return Reply::decide(ans.kind, arm, b, thisFlow, castMode);
    }
    if (!ans.result.canFlow)
      return Reply::answer(ans.result);
    f.needCheckedCast |= ans.result.needCheckedCast;
  }
  return Reply::answer({.canFlow = true, .needCheckedCast = f.needCheckedCast});
}

FlowRelation::Query::Reply FlowRelation::Query::resumeUnionTarget(
    Frame &f,
    llvh::Optional<CanFlowResult> answer) {
  // `a` must flow into at least one of b's arms. If we find an arm that does
  // not need a checked cast, we're done.
  llvh::ArrayRef<Type *> arms = llvh::cast<UnionType>(f.b)->getTypes();
  if (answer) {
    if (answer->canFlowWithoutCast())
      return Reply::answer({.canFlow = true});
    f.needCheckedCast |= answer->canFlow;
  }
  TypeInfo *a = f.a;
  ThisFlowDirection thisFlow = f.thisFlow;
  CheckedCastMode castMode = f.castMode;
  for (size_t i = f.step, e = arms.size(); i < e; ++i) {
    TypeInfo *arm = arms[i]->info;
    Answer ans = ask(a, arm, thisFlow, castMode);
    if (!ans.known) {
      f.step = i + 1;
      return Reply::decide(ans.kind, a, arm, thisFlow, castMode);
    }
    if (ans.result.canFlowWithoutCast())
      return Reply::answer({.canFlow = true});
    f.needCheckedCast |= ans.result.canFlow;
  }
  return f.needCheckedCast
      ? Reply::answer({.canFlow = true, .needCheckedCast = true})
      : Reply::answer({});
}

FlowRelation::Query::Reply FlowRelation::Query::resumeRule(
    Frame &f,
    llvh::Optional<CanFlowResult> answer) {
  if (answer && !answer->canFlowWithoutCast())
    return Reply::answer({});
  for (;;) {
    TypeInfo *x = nullptr;
    TypeInfo *y = nullptr;
    switch (nextStep(f, x, y)) {
      case Step::Holds:
        return Reply::answer(
            {.canFlow = true, .needCheckedCast = f.needCheckedCast});
      case Step::Fails:
        return Reply::answer({});
      case Step::Ask:
        break;
    }
    // Nested positions have nowhere to put a checked cast.
    Answer ans =
        ask(x, y, ThisFlowDirection::Default, CheckedCastMode::Forbidden);
    if (!ans.known) {
      return Reply::decide(
          ans.kind,
          x,
          y,
          ThisFlowDirection::Default,
          CheckedCastMode::Forbidden);
    }
    if (!ans.result.canFlowWithoutCast())
      return Reply::answer({});
  }
}

FlowRelation::Query::Answer FlowRelation::Query::ask(
    TypeInfo *a,
    TypeInfo *b,
    ThisFlowDirection thisFlow,
    CheckedCastMode castMode) {
  // A relation without nested relations is never active and never kept: it
  // is cheaper to decide again than to look up.
  Answer ans = ruleOf(a, b);
  if (ans.known)
    return ans;
  if (castMode == CheckedCastMode::Forbidden)
    return askNested(ans.kind, a, b, thisFlow);
  return prefilterRejects(relation_, ans.kind, a, b) ? Answer::of({}) : ans;
}

FlowRelation::Query::Answer FlowRelation::Query::askNested(
    FrameKind kind,
    TypeInfo *a,
    TypeInfo *b,
    ThisFlowDirection thisFlow) {
  // The lookups come before the pre-filter, and the query keeps the
  // pre-filter's rejection as a final result, which depends on no
  // assumption: a nested relation reached again costs a lookup, whatever the
  // number of its fields.
  Key key{a, b, thisFlow, CheckedCastMode::Forbidden};
  auto found = table_.find(key);
  if (found != table_.end()) {
    if (found->second.provisional)
      lowerCaller(found->second.low);
    return Answer::of(found->second.result);
  }
  auto activeIt = active_.find(key);
  if (activeIt != active_.end()) {
    // Co-induction: revisiting an active relation provides no new
    // information, so assume it flows without a cast and let the original
    // check validate the rest of the type structure.
    lowerCaller(activeIt->second);
    return Answer::of({.canFlow = true});
  }
  if (prefilterRejects(relation_, kind, a, b)) {
    // Never on the provisional stack, so no refutation erases it.
    table_[key] = Finished{CanFlowResult{}, false, 0};
    return Answer::of({});
  }
  return Answer::needs(kind);
}

FlowRelation::Query::Step FlowRelation::Query::valueStep(
    Type *aVal,
    FieldVariance av,
    Type *bVal,
    FieldVariance bv,
    TypeInfo *&x,
    TypeInfo *&y) {
  if (av != FieldVariance::None && av != bv)
    return Step::Fails;
  switch (bv) {
    case FieldVariance::None:
      return aVal->info->equals(bVal->info) ? Step::Holds : Step::Fails;
    case FieldVariance::ReadOnly:
      x = aVal->info;
      y = bVal->info;
      return Step::Ask;
    case FieldVariance::WriteOnly:
      x = bVal->info;
      y = aVal->info;
      return Step::Ask;
  }
  llvm_unreachable("invalid FieldVariance");
}

FlowRelation::Query::Step
FlowRelation::Query::nextStep(Frame &f, TypeInfo *&x, TypeInfo *&y) {
  switch (f.kind) {
    case FrameKind::ExactObject:
      return exactObjectStep(f, x, y);
    case FrameKind::Function:
      return functionStep(f, x, y);
    case FrameKind::UnionSource:
    case FrameKind::UnionTarget:
      break;
  }
  llvm_unreachable("a union frame has no steps");
}

FlowRelation::Query::Step
FlowRelation::Query::exactObjectStep(Frame &f, TypeInfo *&x, TypeInfo *&y) {
  auto *a = llvh::cast<ExactObjectType>(f.a);
  auto *b = llvh::cast<ExactObjectType>(f.b);

  // The destination is an indexer object. The source flows in if it provides
  // values compatible with the indexer, either via its own indexer or, for a
  // string-keyed indexer, via its named fields (object width subtyping).
  if (b->hasIndexer()) {
    const ExactObjectType::Indexer &bi = *b->getIndexer();
    if (a->hasIndexer()) {
      if (f.step != 0)
        return Step::Holds;
      f.step = 1;
      const ExactObjectType::Indexer &ai = *a->getIndexer();
      // Keys are invariant.
      if (!ai.keyType->info->equals(bi.keyType->info))
        return Step::Fails;
      return valueStep(
          ai.valueType, ai.variance, bi.valueType, bi.variance, x, y);
    }
    // Source has named fields (possibly none). An empty object flows into any
    // indexer; a named field requires a string-keyed indexer since field
    // names are strings, and a read-only one since a delete through the
    // indexer would break the field's type.
    llvh::ArrayRef<ExactObjectType::Field> fields = a->getFields();
    if (f.step == 0 && !fields.empty() &&
        (!llvh::isa<StringType>(bi.keyType->info) ||
         bi.variance != FieldVariance::ReadOnly))
      return Step::Fails;
    while (f.step < fields.size()) {
      const ExactObjectType::Field &field = fields[f.step++];
      Step s = valueStep(
          field.type, field.variance, bi.valueType, bi.variance, x, y);
      if (s != Step::Holds)
        return s;
    }
    return Step::Holds;
  }

  // The destination has no indexer, so an indexer source can't flow in.
  if (a->hasIndexer())
    return Step::Fails;

  llvh::ArrayRef<ExactObjectType::Field> aFields = a->getFields();
  llvh::ArrayRef<ExactObjectType::Field> bFields = b->getFields();
  if (aFields.size() != bFields.size())
    return Step::Fails;
  while (f.step < aFields.size()) {
    const ExactObjectType::Field &fa = aFields[f.step];
    const ExactObjectType::Field &fb = bFields[f.step];
    ++f.step;
    if (fa.name != fb.name)
      return Step::Fails;
    Step s = valueStep(fa.type, fa.variance, fb.type, fb.variance, x, y);
    if (s != Step::Holds)
      return s;
  }
  return Step::Holds;
}

FlowRelation::Query::Step
FlowRelation::Query::functionStep(Frame &f, TypeInfo *&x, TypeInfo *&y) {
  auto *a = llvh::cast<TypedFunctionType>(f.a);
  auto *b = llvh::cast<TypedFunctionType>(f.b);
  llvh::ArrayRef<TypedFunctionType::Param> aParams = a->getParams();
  llvh::ArrayRef<TypedFunctionType::Param> bParams = b->getParams();
  // Compare using non-rest param counts.
  bool aHasRest = !aParams.empty() && aParams.back().rest;
  bool bHasRest = !bParams.empty() && bParams.back().rest;
  size_t aNonRest = aHasRest ? aParams.size() - 1 : aParams.size();
  size_t bNonRest = bHasRest ? bParams.size() - 1 : bParams.size();

  for (;;) {
    switch (f.phase) {
      case FunctionPhase::This:
        // A function without 'this' can flow into a function with 'this:
        // void', because arrow functions (which have no 'this') can be used
        // as callbacks. If both have one, it must be checked.
        f.phase = FunctionPhase::Extra;
        f.step = 0;
        if (a->getThisParam() && !b->getThisParam())
          return Step::Fails;
        if (a->getThisParam() && b->getThisParam()) {
          bool dflt = f.thisFlow == ThisFlowDirection::Default;
          x = (dflt ? b : a)->getThisParam()->info;
          y = (dflt ? a : b)->getThisParam()->info;
          return Step::Ask;
        }
        continue;

      case FunctionPhase::Extra:
        if (aNonRest < bNonRest) {
          // It's valid to flow from a function with fewer parameters to one
          // with more, but we need a checked cast. If a has a rest param, b's
          // extra fixed params get passed into a's rest array, so each must
          // flow into a's rest element type.
          f.needCheckedCast = true;
          if (aHasRest) {
            Type *aElem = restElemOrNull(a);
            if (!aElem)
              return Step::Fails;
            size_t i = aNonRest + f.step;
            if (i < bNonRest) {
              ++f.step;
              x = bParams[i].type->info;
              y = aElem->info;
              return Step::Ask;
            }
          }
        } else if (aNonRest > bNonRest) {
          // A call through b may pass no argument for any of a's extra fixed
          // params, so each must be omittable. Dropping them needs a checked
          // cast.
          if (f.step == 0) {
            for (size_t i = bNonRest; i < aNonRest; ++i) {
              assert(
                  !aParams[i].rest && "extra fixed param should not be rest");
              if (!relation_.isParamOmittable(aParams[i]))
                return Step::Fails;
            }
          }
          f.needCheckedCast = true;
          // If b has a rest param, calls through b can supply values for a's
          // extra (omittable) fixed params, so b's rest element must flow
          // into each of those fixed param types.
          if (bHasRest) {
            Type *bElem = restElemOrNull(b);
            if (!bElem)
              return Step::Fails;
            size_t i = bNonRest + f.step;
            if (i < aNonRest) {
              ++f.step;
              x = bElem->info;
              y = aParams[i].type->info;
              return Step::Ask;
            }
          }
        }
        f.phase = FunctionPhase::Common;
        f.step = 0;
        continue;

      case FunctionPhase::Common: {
        // Step 2i asks whether b's parameter i flows into a's; step 2i + 1
        // checks that a accepts the omission of the argument when a call
        // through b may leave it out.
        size_t i = f.step / 2;
        if (i == std::min(aNonRest, bNonRest)) {
          f.phase = FunctionPhase::Rest;
          continue;
        }
        const TypedFunctionType::Param &paramA = aParams[i];
        const TypedFunctionType::Param &paramB = bParams[i];
        if (f.step++ % 2 == 0) {
          x = paramB.type->info;
          y = paramA.type->info;
          return Step::Ask;
        }
        if (relation_.isParamOmittable(paramB) &&
            !relation_.isParamOmittable(paramA))
          return Step::Fails;
        continue;
      }

      case FunctionPhase::Rest:
        f.phase = FunctionPhase::Return;
        if (aHasRest != bHasRest) {
          // Adding rest params is like adding other params.
          // Removing rest params is like removing optional params.
          // Both require checked casts.
          f.needCheckedCast = true;
        } else if (aHasRest && bHasRest) {
          // Both have rest: compare element types contravariantly.
          Type *aElem = restElemOrNull(a);
          Type *bElem = restElemOrNull(b);
          if (!aElem || !bElem)
            return Step::Fails;
          x = bElem->info;
          y = aElem->info;
          return Step::Ask;
        }
        continue;

      case FunctionPhase::Return:
        f.phase = FunctionPhase::Done;
        x = a->getReturnType()->info;
        y = b->getReturnType()->info;
        return Step::Ask;

      case FunctionPhase::Done:
        return Step::Holds;
    }
    llvm_unreachable("invalid FunctionPhase");
  }
}

Type *FlowRelation::Query::restElemOrNull(TypedFunctionType *t) const {
  assert(
      !t->getParams().empty() && t->getParams().back().rest &&
      "restElemOrNull called on function without rest param");
  Type *restType = t->getParams().back().type;
  FlowContext &fc = relation_.flowContext_;
  return fc.isArrayClassType(restType) ? fc.getArrayElementType(restType)
                                       : nullptr;
}

void FlowRelation::Query::lowerCaller(uint64_t low) {
  assert(!frames_.empty() && "no frame asked the question");
  Frame &top = frames_.back();
  assert(
      top.castMode == CheckedCastMode::Forbidden &&
      "a relation that may need a cast never depends on an assumption");
  top.low = std::min(top.low, low);
}

FlowRelation::CanFlowResult FlowRelation::decideTopLevel(
    TypeInfo *a,
    TypeInfo *b,
    ThisFlowDirection thisFlow) {
  Query::Answer ans = Query::ruleOf(a, b);
  // Most relations need no nested relation: answer them without a query.
  if (ans.known)
    return ans.result;
  if (Query::prefilterRejects(*this, ans.kind, a, b))
    return {};
  return Query(*this).run(ans.kind, a, b, thisFlow);
}

bool FlowRelation::isParamOmittable(const TypedFunctionType::Param &p) {
  return p.optional || canAFlowIntoB(flowContext_.getVoid(), p.type).canFlow;
}

} // namespace flow
} // namespace hermes
