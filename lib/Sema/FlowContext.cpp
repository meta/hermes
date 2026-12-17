/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/FlowContext.h"

#include "hermes/Support/Conversions.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/Hashing.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/ScopeExit.h"
#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/MathExtras.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace hermes {
namespace flow {

namespace {
template <typename It, typename F>
llvh::hash_code hashTypes(It first, It last, F hash) {
  llvh::hash_code hashCode = 0;
  for (; first != last; ++first) {
    hashCode = llvh::hash_combine(hashCode, hash(*first));
  }
  return hashCode;
}

/// A helper for comparing bools, returning -1, 0, +1.
inline int cmpHelperBool(bool a, bool b) {
  return (int)a - (int)b;
}

/// \param active the Types currently being printed, to stop at recursive
///   types that have no alias name.
static void messageStringImpl(
    const Type *type,
    llvh::raw_ostream &os,
    llvh::SmallPtrSetImpl<const Type *> &active) {
  if (!active.insert(type).second) {
    os << "...";
    return;
  }
  auto popActive =
      llvh::make_scope_exit([type, &active]() { active.erase(type); });

#if HERMES_PARSE_FLOW
  if (type->node && llvh::isa<ESTree::TypeAliasNode>(type->node)) {
    // Return the name along with the kind of the type.
    if (type->info)
      os << type->info->getKindName() << " ";
    os << llvh::cast<ESTree::IdentifierNode>(
              llvh::cast<ESTree::TypeAliasNode>(type->node)->_id)
              ->_name->str();
    return;
  }
#endif

  if (!type->info) {
    os << "unknown";
    return;
  }

  if (auto *classType = llvh::dyn_cast<ClassType>(type->info)) {
    // If the class node has a name use that instead.
    if (type->node && llvh::isa<ESTree::ClassDeclarationNode>(type->node)) {
      os << "class "
         << llvh::cast<ESTree::IdentifierNode>(
                llvh::cast<ESTree::ClassDeclarationNode>(type->node)->_id)
                ->_name->str();
    } else if (classType->getClassName().isValid()) {
      // Types with no declaration node, e.g. the home object of `C.prototype`.
      os << "class " << classType->getClassName().str();
    } else {
      os << "class";
    }
    if (!classType->getTypeArgs().empty()) {
      os << '<';
      bool first = true;
      for (const Type *arg : classType->getTypeArgs()) {
        if (!first)
          os << ", ";
        messageStringImpl(arg, os, active);
        first = false;
      }
      os << '>';
    }
    return;
  }

  if (auto *unionType = llvh::dyn_cast<UnionType>(type->info)) {
    bool first = true;
    os << '(';
    for (const Type *t : unionType->getTypes()) {
      if (!first) {
        os << " | ";
      }
      messageStringImpl(t, os, active);
      first = false;
    }
    os << ')';
    return;
  }

  if (auto *tupleType = llvh::dyn_cast<TupleType>(type->info)) {
    bool first = true;
    os << '[';
    for (const Type *t : tupleType->getTypes()) {
      if (!first) {
        os << ", ";
      }
      messageStringImpl(t, os, active);
      first = false;
    }
    os << ']';
    return;
  }

  if (auto *strLitType = llvh::dyn_cast<StringLiteralType>(type->info)) {
    os << '"' << strLitType->getValue()->str() << '"';
    return;
  }

  if (auto *numLitType = llvh::dyn_cast<NumberLiteralType>(type->info)) {
    char buf[NUMBER_TO_STRING_BUF_SIZE];
    os << numberToString(numLitType->getValue(), buf, sizeof(buf));
    return;
  }

  if (auto *boolLitType = llvh::dyn_cast<BooleanLiteralType>(type->info)) {
    os << (boolLitType->getValue() ? "true" : "false");
    return;
  }

  os << type->info->getKindName();
}

} // anonymous namespace

std::string Type::messageString() const {
  std::string result;
  llvh::raw_string_ostream os(result);
  llvh::SmallPtrSet<const Type *, 8> active{};
  messageStringImpl(this, os, active);
  return os.str();
}

TypeKind widenLiteralKind(TypeKind kind) {
  switch (kind) {
#define _HERMES_SEMA_FLOW_DEFLITERAL(name, base) \
  case TypeKind::name:                           \
    return TypeKind::base;
    _HERMES_SEMA_FLOW_LITERAL_BASES
#undef _HERMES_SEMA_FLOW_DEFLITERAL
    default:
      return kind;
  }
}

llvh::StringRef TypeInfo::getKindName() const {
  switch (kind_) {
    case TypeKind::Void:
      return "void";
    case TypeKind::Null:
      return "null";
    case TypeKind::Boolean:
      return "boolean";
    case TypeKind::String:
      return "string";
    case TypeKind::StringLiteral:
      return "string literal";
    case TypeKind::NumberLiteral:
      return "number literal";
    case TypeKind::BooleanLiteral:
      return "boolean literal";
    case TypeKind::CPtr:
      return "c_ptr";
    case TypeKind::Number:
      return "number";
    case TypeKind::Symbol:
      return "symbol";
    case TypeKind::BigInt:
      return "bigint";
    case TypeKind::Any:
      return "any";
    case TypeKind::Empty:
      return "empty";
    case TypeKind::Mixed:
      return "mixed";
    case TypeKind::Union:
      return "union";
    case TypeKind::TypedFunction:
      return "function";
    case TypeKind::NativeFunction:
      return "native function";
    case TypeKind::UntypedFunction:
      return "untyped function";
    case TypeKind::Class:
      return "class";
    case TypeKind::ClassConstructor:
      return "class constructor";
    case TypeKind::Tuple:
      return "tuple";
    case TypeKind::ExactObject:
      return "object";
    case TypeKind::Generic:
      return "generic";
    case TypeKind::InferencePlaceholder:
      return "inference placeholder";
    case TypeKind::InferencePlaceholderArray:
      return "inference placeholder array";
  }
  llvm_unreachable("invalid TypeKind");
}

namespace {

/// A pair of types, in the order that equals() or compare() relates them.
using TypePair = std::pair<const TypeInfo *, const TypeInfo *>;

/// \return whether \p t is a union whose arms are not canonicalized yet. It
///   may equal a type of another kind, since its arms may all be one type.
bool isUncanonicalizedUnion(const TypeInfo *t) {
  auto *u = llvh::dyn_cast<UnionType>(t);
  return u && u->getNumNonLoopingTypes() < 0;
}

/// \return whether a type of kind \p kind has types in it, which equals() and
///   compare() relate in turn. Two types of any other kind are related by
///   their own fields.
bool hasNestedTypes(TypeKind kind) {
  switch (kind) {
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

/// \return whether \p x and \p y, two types of one kind without nested types
///   (hasNestedTypes), are equal: a singleton equals every type of its kind,
///   a literal the literal of the same value, an untyped function the one of
///   the same flags, a native function the one of the same signature, and a
///   nominal type (TypeWithId) itself.
bool equalsWithoutNestedTypes(const TypeInfo *x, const TypeInfo *y) {
  switch (x->getKind()) {
    case TypeKind::StringLiteral:
      return llvh::cast<StringLiteralType>(x)->getValue() ==
          llvh::cast<StringLiteralType>(y)->getValue();
    case TypeKind::NumberLiteral: {
      double a = llvh::cast<NumberLiteralType>(x)->getValue();
      double b = llvh::cast<NumberLiteralType>(y)->getValue();
      return (std::isnan(a) && std::isnan(b)) || a == b;
    }
    case TypeKind::BooleanLiteral:
      return llvh::cast<BooleanLiteralType>(x)->getValue() ==
          llvh::cast<BooleanLiteralType>(y)->getValue();
    case TypeKind::UntypedFunction: {
      auto *a = llvh::cast<UntypedFunctionType>(x);
      auto *b = llvh::cast<UntypedFunctionType>(y);
      return a->isAsync() == b->isAsync() &&
          a->isGenerator() == b->isGenerator();
    }
    case TypeKind::NativeFunction:
      // If the native signatures are the same, then by definition the JS ones
      // must also be the same.
      return llvh::cast<NativeFunctionType>(x)->getSignature() ==
          llvh::cast<NativeFunctionType>(y)->getSignature();
    case TypeKind::Class:
    case TypeKind::ClassConstructor:
      return llvh::cast<TypeWithId>(x)->getId() ==
          llvh::cast<TypeWithId>(y)->getId();
    default:
      assert(llvh::isa<SingletonType>(x) && "the kind has nested types");
      return true;
  }
}

/// \return the order of \p x and \p y, two types of one kind without nested
///   types (hasNestedTypes), by the fields that equalsWithoutNestedTypes
///   compares: -1, 0 or 1, or the order of two native signatures.
int compareWithoutNestedTypes(const TypeInfo *x, const TypeInfo *y) {
  switch (x->getKind()) {
    case TypeKind::StringLiteral:
      return llvh::cast<StringLiteralType>(x)->getValue()->str().compare(
          llvh::cast<StringLiteralType>(y)->getValue()->str());
    case TypeKind::NumberLiteral: {
      // Must be a total order. Folding (e.g. 0/0) can produce a NaN literal,
      // and the naive comparison returns 0 when either side is NaN (both '<'
      // and '>' are false), so handle NaN explicitly to keep the order total.
      double a = llvh::cast<NumberLiteralType>(x)->getValue();
      double b = llvh::cast<NumberLiteralType>(y)->getValue();
      bool aNaN = std::isnan(a), bNaN = std::isnan(b);
      if (aNaN || bNaN)
        return (int)bNaN - (int)aNaN; // NaN sorts first; NaN vs NaN -> 0.
      return a < b ? -1 : a > b ? 1 : 0; // +0/-0 -> 0, matching equals.
    }
    case TypeKind::BooleanLiteral:
      return (int)llvh::cast<BooleanLiteralType>(x)->getValue() -
          (int)llvh::cast<BooleanLiteralType>(y)->getValue();
    case TypeKind::UntypedFunction: {
      auto *a = llvh::cast<UntypedFunctionType>(x);
      auto *b = llvh::cast<UntypedFunctionType>(y);
      if (int order = cmpHelperBool(a->isAsync(), b->isAsync()))
        return order;
      return cmpHelperBool(a->isGenerator(), b->isGenerator());
    }
    case TypeKind::NativeFunction:
      // If the native signatures are different, there is no point comparing
      // the JS signatures. If the native signatures are the same, then by
      // definition the JS ones must also be the same.
      return llvh::cast<NativeFunctionType>(x)->getSignature()->compare(
          llvh::cast<NativeFunctionType>(y)->getSignature());
    case TypeKind::Class:
    case TypeKind::ClassConstructor: {
      size_t a = llvh::cast<TypeWithId>(x)->getId();
      size_t b = llvh::cast<TypeWithId>(y)->getId();
      return a < b ? -1 : a == b ? 0 : 1;
    }
    default:
      assert(llvh::isa<SingletonType>(x) && "the kind has nested types");
      return 0;
  }
}

/// \return whether \p x and \p y, two exact objects, have as many fields,
///   and indexers of the same variance or none. The names and variances of
///   their fields are compared as the walk reaches them (nestedPartAt).
bool objectShapesMatch(const ExactObjectType *x, const ExactObjectType *y) {
  if (x->getFields().size() != y->getFields().size() ||
      x->hasIndexer() != y->hasIndexer())
    return false;
  return !x->hasIndexer() ||
      x->getIndexer()->variance == y->getIndexer()->variance;
}

/// \return whether \p x and \p y, two typed functions, have the same flags,
///   both a 'this' parameter or neither, and as many parameters. The flags
///   of their parameters are compared as the walk reaches them
///   (nestedPartAt).
bool functionShapesMatch(
    const TypedFunctionType *x,
    const TypedFunctionType *y) {
  return x->isAsync() == y->isAsync() && x->isGenerator() == y->isGenerator() &&
      !x->getThisParam() == !y->getThisParam() &&
      x->getParams().size() == y->getParams().size();
}

/// \return whether \p x and \p y, two types of one kind with nested types,
///   neither an uncanonicalized union, agree in what equals() checks of them
///   in constant time, before their positions: unions have as many
///   non-looping arms, tuples as many elements, and exact objects and typed
///   functions match by objectShapesMatch and functionShapesMatch.
bool shapesMatch(const TypeInfo *x, const TypeInfo *y) {
  switch (x->getKind()) {
    case TypeKind::Union:
      return llvh::cast<UnionType>(x)->getNumNonLoopingTypes() ==
          llvh::cast<UnionType>(y)->getNumNonLoopingTypes();
    case TypeKind::Tuple:
      return llvh::cast<TupleType>(x)->getTypes().size() ==
          llvh::cast<TupleType>(y)->getTypes().size();
    case TypeKind::ExactObject:
      return objectShapesMatch(
          llvh::cast<ExactObjectType>(x), llvh::cast<ExactObjectType>(y));
    case TypeKind::TypedFunction:
      return functionShapesMatch(
          llvh::cast<TypedFunctionType>(x), llvh::cast<TypedFunctionType>(y));
    case TypeKind::InferencePlaceholderArray:
      return true;
    default:
      llvm_unreachable("the kind has no nested types");
  }
}

/// What a position of two types gives the walk that compares them
/// (nestedPartAt).
enum class Part : uint8_t {
  /// A pair of nested types, which must be equal.
  Pair,
  /// Nothing: the walk is past the last position.
  End,
  /// A difference at the position itself: in the names or variances of two
  /// fields, or in the optional or rest flags of two parameters.
  Differs,
};

/// \return what position \p i of two canonical types \p x and \p y of one
///   kind with nested types gives, in the order that equals() compares them,
///   with its pair of nested types in \p part: the non-looping arms of two
///   unions, the elements of two tuples, the fields of two exact objects,
///   whose names and variances must match, and then the keys and the values
///   of their indexers, the 'this' parameters of two typed functions, then
///   their parameters, whose optional and rest flags must match, and their
///   return types, and the elements of two inference placeholder arrays. Add
///   one to \p steps for each field or parameter whose name and variance or
///   flags it compares.
/// \pre shapesMatch(x, y).
Part nestedPartAt(
    const TypeInfo *x,
    const TypeInfo *y,
    size_t i,
    TypePair &part,
    uint64_t &steps) {
  switch (x->getKind()) {
    case TypeKind::Union: {
      llvh::ArrayRef<Type *> xs =
          llvh::cast<UnionType>(x)->getNonLoopingTypes();
      llvh::ArrayRef<Type *> ys =
          llvh::cast<UnionType>(y)->getNonLoopingTypes();
      if (i >= xs.size())
        return Part::End;
      part = {xs[i]->info, ys[i]->info};
      return Part::Pair;
    }
    case TypeKind::Tuple: {
      llvh::ArrayRef<Type *> xs = llvh::cast<TupleType>(x)->getTypes();
      llvh::ArrayRef<Type *> ys = llvh::cast<TupleType>(y)->getTypes();
      if (i >= xs.size())
        return Part::End;
      part = {xs[i]->info, ys[i]->info};
      return Part::Pair;
    }
    case TypeKind::ExactObject: {
      auto *ox = llvh::cast<ExactObjectType>(x);
      auto *oy = llvh::cast<ExactObjectType>(y);
      llvh::ArrayRef<ExactObjectType::Field> fx = ox->getFields();
      if (i < fx.size()) {
        const ExactObjectType::Field &a = fx[i];
        const ExactObjectType::Field &b = oy->getFields()[i];
        ++steps;
        if (a.name != b.name || a.variance != b.variance)
          return Part::Differs;
        part = {a.type->info, b.type->info};
        return Part::Pair;
      }
      i -= fx.size();
      if (!ox->hasIndexer() || i > 1)
        return Part::End;
      const ExactObjectType::Indexer &ix = *ox->getIndexer();
      const ExactObjectType::Indexer &iy = *oy->getIndexer();
      part = i == 0 ? TypePair{ix.keyType->info, iy.keyType->info}
                    : TypePair{ix.valueType->info, iy.valueType->info};
      return Part::Pair;
    }
    case TypeKind::TypedFunction: {
      auto *fx = llvh::cast<TypedFunctionType>(x);
      auto *fy = llvh::cast<TypedFunctionType>(y);
      if (fx->getThisParam()) {
        if (i == 0) {
          part = {fx->getThisParam()->info, fy->getThisParam()->info};
          return Part::Pair;
        }
        --i;
      }
      llvh::ArrayRef<TypedFunctionType::Param> px = fx->getParams();
      if (i < px.size()) {
        const TypedFunctionType::Param &a = px[i];
        const TypedFunctionType::Param &b = fy->getParams()[i];
        ++steps;
        if (a.optional != b.optional || a.rest != b.rest)
          return Part::Differs;
        part = {a.type->info, b.type->info};
        return Part::Pair;
      }
      if (i > px.size())
        return Part::End;
      part = {fx->getReturnType()->info, fy->getReturnType()->info};
      return Part::Pair;
    }
    case TypeKind::InferencePlaceholderArray:
      if (i != 0)
        return Part::End;
      part = {
          llvh::cast<InferencePlaceholderArrayType>(x)->getElement()->info,
          llvh::cast<InferencePlaceholderArrayType>(y)->getElement()->info};
      return Part::Pair;
    default:
      llvm_unreachable("the kind has no nested types");
  }
}

/// One top-level query of TypeInfo::equals, decided on a work stack of its
/// own. Equality is co-inductive: a pair of types that is reached again while
/// it is being compared is assumed equal, and the pair's own comparison checks
/// the rest of its structure. A pair is equal iff its parts are (a
/// conjunction), and two unions also iff each arm of one equals some arm of
/// the other (a disjunction for each arm), so the rules are monotone and the
/// assumption answers "equal": a pair found unequal under assumptions is
/// unequal without them.
///
/// Within the query, every pair compared is kept, so each is compared once
/// unless a refuted assumption discards it. A pair found equal only under the
/// assumption of a pair still being compared stays provisional until that
/// pair finishes, in the form of Tarjan's strongly connected components, as
/// in FlowRelation::Query (lib/Sema/FlowRelation.cpp): each pair records the
/// smallest discovery index of the pairs being compared that it depends on,
/// and the provisional pairs wait on a stack. A pair that finishes unequal is
/// final, and refutes its own assumption, if one was made: it discards the
/// pairs that finished since it started, which may depend on it. A pair that
/// finishes equal and whose index is still its own is the root of its
/// component: the pairs that finished since it started become final. The
/// query's results are dropped with it.
///
/// To match an arm of a union, the arms of the other union are tried in
/// order, and the first that is equal matches it. Before that, an arm that is
/// the same type as an arm of the other union matches it at once: arms are
/// flattened, so the unions `E | null` of two arms of a recursive union E
/// share E's arms, and the two compare equal by identity, with no assumption,
/// so the result is final and reused.
///
/// The pairs being compared are frames on a work stack of the query, not
/// calls on the C++ stack: a query can compare as many pairs at once as it
/// reaches (two cycles of coprime lengths n and m reach n * m, all at once),
/// so recursion would overflow the C++ stack. The frame on top asks one
/// question at a time. An answer that identity, the kinds, an earlier result,
/// the assumption or shapesMatch gives is fed straight back to it; any other
/// question pushes the frame that decides it, and that frame, once decided,
/// pops and feeds its result to the frame below.
class EqualityQuery {
 public:
  /// A query that adds its work to \p steps (TypeInfo::equals).
  explicit EqualityQuery(uint64_t &steps) : steps_(steps) {}

  /// \return whether \p x equals \p y if their identity, their kinds or the
  ///   fields of a kind without nested types decide it, else None.
  static OptValue<bool> decideByKind(const TypeInfo *x, const TypeInfo *y);

  /// \return whether \p x equals \p y, two canonical types of one kind with
  ///   nested types whose shapes match (shapesMatch), and add the work to
  ///   \p steps as a query would. The positions of the pair are walked here
  ///   first, as its frame would walk them, so that a query is made only from
  ///   the first position whose pair needs a frame, or for the looping arms
  ///   of two unions. Most pairs need none.
  static bool
  decideTopLevel(const TypeInfo *x, const TypeInfo *y, uint64_t &steps);

  /// \return whether \p x equals \p y, walking their positions from \p first
  ///   on.
  /// \pre decideByKind does not decide them, and the positions of the pair
  ///   before \p first hold.
  bool run(const TypeInfo *x, const TypeInfo *y, uint32_t first);

 private:
  /// How a frame compares its pair: the rules of TypeInfo::equals.
  enum class Rule : uint8_t {
    /// Two types of one kind with nested types, neither an uncanonicalized
    /// union: their nested types are equal pair by pair (nestedPartAt), and
    /// the looping arms of two unions match.
    Parts,
    /// Two unions, at least one of them uncanonicalized: all their arms
    /// match.
    Arms,
    /// `x` is an uncanonicalized union and `y` is not a union: each arm of
    /// `x` equals `y`.
    EachArmOfX,
    /// `y` is an uncanonicalized union and `x` is not a union: each arm of
    /// `y` equals `x`, asked in that order.
    EachArmOfY,
  };

  /// The part of its rule that a frame checks.
  enum class Phase : uint8_t {
    /// Pairs that must all be equal (partAt).
    All,
    /// Each arm of the first list of armsToMatch matches an arm of the
    /// second.
    Rows,
    /// Each arm of the second list matches an arm of the first.
    Columns,
  };

  /// An entry of the work stack: a pair being compared, and where its rule
  /// is.
  struct Frame {
    /// The first type of the pair.
    const TypeInfo *x;
    /// The second type of the pair.
    const TypeInfo *y;
    /// The rule that compares them.
    Rule rule;
    /// The part of the rule that the next step checks.
    Phase phase;
    /// For All, the next pair of partAt; for Rows and Columns, the arm being
    /// matched.
    uint32_t step;
    /// For Rows and Columns, the next arm of the other list to try, or 0 if
    /// the identical arms have not been looked at yet.
    uint32_t probe;
    /// The discovery index of the pair.
    uint64_t index;
    /// The smallest discovery index of the pairs that the result so far
    /// depends on, or its own index (see Finished::low).
    uint64_t low;
    /// The size of provisional_ when the frame was pushed. The entries from
    /// there on finished while it was being compared.
    uint32_t mark;
  };

  /// A pair compared in this query.
  struct Finished {
    /// Whether the types are equal.
    bool equal;
    /// Whether they are equal only under the assumption of a pair still being
    /// compared, whose discovery index is low or below.
    bool provisional;
    /// For a provisional entry, the smallest discovery index of the pairs it
    /// depended on when it finished. That pair may have finished since: it
    /// then passed its own dependencies on to the pair being compared under
    /// it, so a pair that reuses the entry still waits for the right one.
    uint64_t low;
  };

  /// What the rule of a resumed frame replies: its result, or the pair it
  /// asks about, whose frame must be pushed.
  struct Reply {
    /// Whether the frame is decided.
    bool answered;
    /// For a decided frame: whether its types are equal.
    bool equal;
    /// Otherwise: the pair to compare first.
    TypePair pair;

    /// \return the reply that decides the frame with \p equal.
    static Reply answer(bool equal) {
      return {true, equal, {}};
    }
    /// \return the reply that \p pair must be compared first.
    static Reply decide(TypePair pair) {
      return {false, false, pair};
    }
  };

  /// The counter of the work, owned by the caller.
  uint64_t &steps_;
  /// The work stack, the top last.
  llvh::SmallVector<Frame, 8> frames_{};
  /// The discovery index of each pair being compared.
  llvh::SmallDenseMap<TypePair, uint64_t, 8> active_{};
  /// The pairs compared so far in this query.
  llvh::SmallDenseMap<TypePair, Finished, 8> table_{};
  /// The provisional entries of table_, in the order they finished.
  llvh::SmallVector<TypePair, 8> provisional_{};
  /// The discovery index of the next pair.
  uint64_t nextIndex_ = 0;

  /// Push the frame that compares \p x and \p y, and make their pair active.
  void push(const TypeInfo *x, const TypeInfo *y);
  /// Pop the top frame, decided with \p equal, and record its pair: final if
  /// unequal or if it depends on no pair still being compared, else
  /// provisional.
  void finish(bool equal);

  /// Feed \p answer, the result of the pair the frame \p f asked about last,
  /// if any, to its rule, and continue the rule. \return its result, or the
  /// reply to push for a pair it asks about.
  Reply resume(Frame &f, OptValue<bool> answer);
  /// \return whether \p a equals \p b, asked by the top frame, if it is known
  ///   without a frame: from decideByKind, an earlier result of this query,
  ///   the co-inductive assumption if they are being compared, or
  ///   shapesMatch. Else None.
  OptValue<bool> ask(const TypeInfo *a, const TypeInfo *b);

  /// \return what position \p i of the pairs that the rule of \p f needs
  ///   equal gives, with the pair in \p part (nestedPartAt).
  Part partAt(const Frame &f, uint32_t i, TypePair &part);
  /// \return whether the rule of \p f matches lists of arms after its pairs,
  ///   and if so, set \p left and \p right to them.
  static bool armsToMatch(
      const Frame &f,
      llvh::ArrayRef<Type *> &left,
      llvh::ArrayRef<Type *> &right);

  /// Lower the dependency of the top frame, which asked the last question,
  /// to the discovery index \p low.
  void lowerCaller(uint64_t low) {
    assert(!frames_.empty() && "no frame asked the question");
    frames_.back().low = std::min(frames_.back().low, low);
  }
};

OptValue<bool> EqualityQuery::decideByKind(
    const TypeInfo *x,
    const TypeInfo *y) {
  if (x == y)
    return true;
  if (isUncanonicalizedUnion(x) || isUncanonicalizedUnion(y))
    return llvh::None;
  if (x->getKind() != y->getKind())
    return false;
  if (!hasNestedTypes(x->getKind()))
    return equalsWithoutNestedTypes(x, y);
  return llvh::None;
}

bool EqualityQuery::decideTopLevel(
    const TypeInfo *x,
    const TypeInfo *y,
    uint64_t &steps) {
  // The steps of the walk so far: the pair itself, which its frame would
  // count, and the positions walked.
  uint64_t walked = 1;
  for (uint32_t i = 0;; ++i) {
    TypePair part;
    uint64_t positionSteps = 0;
    Part at = nestedPartAt(x, y, i, part, positionSteps);
    if (at == Part::Pair) {
      OptValue<bool> known = decideByKind(part.first, part.second);
      if (!known) {
        // The query counts the frame of the pair, and walks position i again.
        steps += walked - 1;
        return EqualityQuery(steps).run(x, y, i);
      }
      walked += positionSteps;
      if (*known)
        continue;
      steps += walked;
      return false;
    }
    walked += positionSteps;
    if (at == Part::Differs) {
      steps += walked;
      return false;
    }
    // Past the last position, two unions match their looping arms.
    auto *ux = llvh::dyn_cast<UnionType>(x);
    if (ux &&
        !(ux->getLoopingTypes().empty() &&
          llvh::cast<UnionType>(y)->getLoopingTypes().empty())) {
      steps += walked - 1;
      return EqualityQuery(steps).run(x, y, i);
    }
    steps += walked;
    return true;
  }
}

bool EqualityQuery::run(const TypeInfo *x, const TypeInfo *y, uint32_t first) {
  push(x, y);
  frames_.back().step = first;
  // The result of the pair that the top frame asked about last, if any: none
  // for a frame just pushed.
  OptValue<bool> answer = llvh::None;
  for (;;) {
    Reply reply = resume(frames_.back(), answer);
    if (!reply.answered) {
      push(reply.pair.first, reply.pair.second);
      answer = llvh::None;
      continue;
    }
    // The query's own pair: nothing below it reads its result.
    if (frames_.size() == 1)
      return reply.equal;
    finish(reply.equal);
    answer = reply.equal;
  }
}

void EqualityQuery::push(const TypeInfo *x, const TypeInfo *y) {
  Frame f{};
  f.x = x;
  f.y = y;
  bool xUncanonicalized = isUncanonicalizedUnion(x);
  bool yUncanonicalized = isUncanonicalizedUnion(y);
  if (!xUncanonicalized && !yUncanonicalized)
    f.rule = Rule::Parts;
  else if (llvh::isa<UnionType>(x) && llvh::isa<UnionType>(y))
    f.rule = Rule::Arms;
  else
    f.rule = xUncanonicalized ? Rule::EachArmOfX : Rule::EachArmOfY;
  f.phase = Phase::All;
  f.index = nextIndex_++;
  f.low = f.index;
  f.mark = static_cast<uint32_t>(provisional_.size());
  frames_.push_back(f);
  active_[{x, y}] = f.index;
  ++steps_;
}

void EqualityQuery::finish(bool equal) {
  Frame frame = frames_.pop_back_val();
  TypePair key{frame.x, frame.y};
  active_.erase(key);
  size_t mark = frame.mark;
  if (!equal) {
    // Final, and the pair's own assumption, if it was made, is refuted: the
    // pairs that finished since it started may depend on it, so discard them.
    for (size_t i = mark, e = provisional_.size(); i < e; ++i)
      table_.erase(provisional_[i]);
    provisional_.resize(mark);
    table_[key] = Finished{false, false, 0};
  } else if (frame.low == frame.index) {
    // Every assumption this pair used was made inside its own comparison, and
    // holds: the pairs that finished since it started are final.
    for (size_t i = mark, e = provisional_.size(); i < e; ++i)
      table_.find(provisional_[i])->second.provisional = false;
    provisional_.resize(mark);
    table_[key] = Finished{true, false, 0};
  } else {
    table_[key] = Finished{true, true, frame.low};
    provisional_.push_back(key);
    lowerCaller(frame.low);
  }
}

EqualityQuery::Reply EqualityQuery::resume(Frame &f, OptValue<bool> answer) {
  if (answer) {
    if (f.phase == Phase::All) {
      if (!*answer)
        return Reply::answer(false);
    } else if (*answer) {
      // The arm being matched equals the arm tried last.
      ++f.step;
      f.probe = 0;
    }
  }
  for (;;) {
    if (f.phase == Phase::All) {
      TypePair part;
      Part at = partAt(f, f.step, part);
      if (at == Part::Differs)
        return Reply::answer(false);
      if (at == Part::Pair) {
        ++f.step;
        OptValue<bool> ans = ask(part.first, part.second);
        if (!ans)
          return Reply::decide(part);
        if (!*ans)
          return Reply::answer(false);
        continue;
      }
      llvh::ArrayRef<Type *> left, right;
      if (!armsToMatch(f, left, right))
        return Reply::answer(true);
      f.phase = Phase::Rows;
      f.step = 0;
      f.probe = 0;
      continue;
    }

    // Match each arm of one list (`arms`) with an arm of the other
    // (`others`). The pairs are asked as (left arm, right arm).
    llvh::ArrayRef<Type *> left, right;
    armsToMatch(f, left, right);
    bool rows = f.phase == Phase::Rows;
    llvh::ArrayRef<Type *> arms = rows ? left : right;
    llvh::ArrayRef<Type *> others = rows ? right : left;
    if (f.step == arms.size()) {
      if (!rows)
        return Reply::answer(true);
      f.phase = Phase::Columns;
      f.step = 0;
      f.probe = 0;
      continue;
    }
    const TypeInfo *arm = arms[f.step]->info;
    if (f.probe == 0 &&
        llvh::any_of(others, [arm](const Type *t) { return t->info == arm; })) {
      ++f.step;
      continue;
    }
    bool matched = false;
    while (!matched && f.probe < others.size()) {
      const TypeInfo *other = others[f.probe++]->info;
      TypePair pair = rows ? TypePair{arm, other} : TypePair{other, arm};
      OptValue<bool> ans = ask(pair.first, pair.second);
      if (!ans)
        return Reply::decide(pair);
      matched = *ans;
    }
    if (!matched)
      return Reply::answer(false);
    ++f.step;
    f.probe = 0;
  }
}

OptValue<bool> EqualityQuery::ask(const TypeInfo *a, const TypeInfo *b) {
  if (OptValue<bool> known = decideByKind(a, b))
    return known;
  // The lookups come before shapesMatch, so that a pair reached again costs
  // one lookup.
  TypePair key{a, b};
  auto found = table_.find(key);
  if (found != table_.end()) {
    if (found->second.provisional)
      lowerCaller(found->second.low);
    return found->second.equal;
  }
  auto activeIt = active_.find(key);
  if (activeIt != active_.end()) {
    // Co-induction: comparing a pair again while it is being compared gives
    // no new information, so assume it is equal and let its own comparison
    // check the rest of the structure.
    lowerCaller(activeIt->second);
    return true;
  }
  if (!isUncanonicalizedUnion(a) && !isUncanonicalizedUnion(b) &&
      !shapesMatch(a, b)) {
    table_[key] = Finished{false, false, 0};
    return false;
  }
  return llvh::None;
}

Part EqualityQuery::partAt(const Frame &f, uint32_t i, TypePair &part) {
  switch (f.rule) {
    case Rule::Parts:
      return nestedPartAt(f.x, f.y, i, part, steps_);
    case Rule::Arms:
      return Part::End;
    case Rule::EachArmOfX: {
      llvh::ArrayRef<Type *> arms = llvh::cast<UnionType>(f.x)->getTypes();
      if (i >= arms.size())
        return Part::End;
      part = {arms[i]->info, f.y};
      return Part::Pair;
    }
    case Rule::EachArmOfY: {
      llvh::ArrayRef<Type *> arms = llvh::cast<UnionType>(f.y)->getTypes();
      if (i >= arms.size())
        return Part::End;
      part = {arms[i]->info, f.x};
      return Part::Pair;
    }
  }
  llvm_unreachable("invalid Rule");
}

bool EqualityQuery::armsToMatch(
    const Frame &f,
    llvh::ArrayRef<Type *> &left,
    llvh::ArrayRef<Type *> &right) {
  if (f.rule == Rule::Arms) {
    left = llvh::cast<UnionType>(f.x)->getTypes();
    right = llvh::cast<UnionType>(f.y)->getTypes();
    return true;
  }
  if (f.rule == Rule::Parts && llvh::isa<UnionType>(f.x)) {
    left = llvh::cast<UnionType>(f.x)->getLoopingTypes();
    right = llvh::cast<UnionType>(f.y)->getLoopingTypes();
    return true;
  }
  return false;
}

/// One top-level query of TypeInfo::compare, decided on a work stack of its
/// own. The order is lexicographic: the parts of two types of one kind are
/// compared in a fixed order, and the first that differs decides. A pair of
/// types that is reached again while it is being compared is assumed to
/// compare 0, and the pair's own comparison checks the rest of its structure.
///
/// The first difference decides every pair being compared, since each takes
/// the first nonzero result of its parts, so it ends the query. Until then,
/// every pair compared so far compared 0, finished or not: a pair reached
/// again compares 0 without being compared again. These answers are never
/// read after a difference is found, and if the query ends 0, the pairs it
/// compared form a bisimulation, so each of them is equal.
///
/// The pairs being compared are frames on a work stack, not calls on the C++
/// stack: a deep or cyclic type can keep any number of them being compared at
/// once (see EqualityQuery).
class OrderQuery {
 public:
  /// \return the order of \p x and \p y if their identity, their kinds or the
  ///   fields of a kind without nested types decide it, else None.
  static OptValue<int> orderByKind(const TypeInfo *x, const TypeInfo *y);

  /// \return the order of \p x and \p y.
  /// \pre orderByKind does not decide them.
  int run(const TypeInfo *x, const TypeInfo *y);

 private:
  /// An entry of the work stack: a pair being compared, and how far.
  struct Frame {
    /// The first type of the pair.
    const TypeInfo *x;
    /// The second type of the pair.
    const TypeInfo *y;
    /// The next step of the comparison, numbered by the kind's step
    /// function (nextPart).
    uint32_t step;
  };

  /// The work stack, the top last.
  llvh::SmallVector<Frame, 8> frames_{};
  /// The pairs that frames were pushed for: being compared, or compared 0.
  llvh::SmallDenseSet<TypePair, 8> seen_{};

  /// Take the next step of the comparison of \p f. \return true with the
  ///   nested pair to compare next in \p part, or false with the frame's
  ///   result in \p order: the first difference, or 0.
  static bool nextPart(Frame &f, int &order, TypePair &part);
  /// nextPart for two lists of types: the pairs at each position of the
  /// shorter one, then a shorter list sorts first.
  static bool listStep(
      Frame &f,
      llvh::ArrayRef<Type *> xs,
      llvh::ArrayRef<Type *> ys,
      int &order,
      TypePair &part);
  /// nextPart for two exact objects: the name, the variance and the type of
  /// each field of the shorter list, then fewer fields sort first; then no
  /// indexer sorts first, and then the keys, the variances and the values of
  /// the indexers.
  static bool objectStep(Frame &f, int &order, TypePair &part);
  /// nextPart for two typed functions: the async and generator flags, then
  /// the 'this' parameters, where none sorts first; then the optional flag,
  /// the rest flag and the type of each parameter of the shorter list, then
  /// fewer parameters sort first; then the return types, where none sorts
  /// first.
  static bool functionStep(Frame &f, int &order, TypePair &part);
};

OptValue<int> OrderQuery::orderByKind(const TypeInfo *x, const TypeInfo *y) {
  if (x == y)
    return 0;
  if (x->getKind() != y->getKind())
    return x->getKind() < y->getKind() ? -1 : 1;
  if (!hasNestedTypes(x->getKind()))
    return compareWithoutNestedTypes(x, y);
  return llvh::None;
}

int OrderQuery::run(const TypeInfo *x, const TypeInfo *y) {
  frames_.push_back({x, y, 0});
  seen_.insert({x, y});
  for (;;) {
    int order = 0;
    TypePair part;
    if (!nextPart(frames_.back(), order, part)) {
      if (order != 0)
        return order;
      frames_.pop_back();
      if (frames_.empty())
        return 0;
      continue;
    }
    if (OptValue<int> known = orderByKind(part.first, part.second)) {
      if (*known != 0)
        return *known;
      continue;
    }
    if (seen_.insert(part).second)
      frames_.push_back({part.first, part.second, 0});
  }
}

bool OrderQuery::nextPart(Frame &f, int &order, TypePair &part) {
  switch (f.x->getKind()) {
    case TypeKind::Union: {
      auto *ux = llvh::cast<UnionType>(f.x);
      auto *uy = llvh::cast<UnionType>(f.y);
      assert(
          ux->getNumNonLoopingTypes() >= 0 &&
          uy->getNumNonLoopingTypes() >= 0 && "uninitialized union");
      assert(
          ux->getLoopingTypes().empty() && uy->getLoopingTypes().empty() &&
          "recursive unions are not comparable");
      return listStep(
          f, ux->getNonLoopingTypes(), uy->getNonLoopingTypes(), order, part);
    }
    case TypeKind::Tuple:
      return listStep(
          f,
          llvh::cast<TupleType>(f.x)->getTypes(),
          llvh::cast<TupleType>(f.y)->getTypes(),
          order,
          part);
    case TypeKind::ExactObject:
      return objectStep(f, order, part);
    case TypeKind::TypedFunction:
      return functionStep(f, order, part);
    case TypeKind::InferencePlaceholderArray:
      order = 0;
      if (f.step++ != 0)
        return false;
      part = {
          llvh::cast<InferencePlaceholderArrayType>(f.x)->getElement()->info,
          llvh::cast<InferencePlaceholderArrayType>(f.y)->getElement()->info};
      return true;
    default:
      llvm_unreachable("the kind has no nested types");
  }
}

bool OrderQuery::listStep(
    Frame &f,
    llvh::ArrayRef<Type *> xs,
    llvh::ArrayRef<Type *> ys,
    int &order,
    TypePair &part) {
  if (f.step < std::min(xs.size(), ys.size())) {
    part = {xs[f.step]->info, ys[f.step]->info};
    ++f.step;
    return true;
  }
  order = xs.size() < ys.size() ? -1 : xs.size() > ys.size() ? 1 : 0;
  return false;
}

bool OrderQuery::objectStep(Frame &f, int &order, TypePair &part) {
  auto *ox = llvh::cast<ExactObjectType>(f.x);
  auto *oy = llvh::cast<ExactObjectType>(f.y);
  llvh::ArrayRef<ExactObjectType::Field> fx = ox->getFields();
  llvh::ArrayRef<ExactObjectType::Field> fy = oy->getFields();
  size_t common = std::min(fx.size(), fy.size());
  // Steps 3i, 3i + 1 and 3i + 2 compare the name, the variance and the type
  // of field i.
  while (f.step < 3 * common) {
    const ExactObjectType::Field &a = fx[f.step / 3];
    const ExactObjectType::Field &b = fy[f.step / 3];
    switch (f.step++ % 3) {
      case 0:
        if ((order = a.name.str().compare(b.name.str())))
          return false;
        break;
      case 1:
        if (a.variance != b.variance) {
          order = a.variance < b.variance ? -1 : 1;
          return false;
        }
        break;
      default:
        part = {a.type->info, b.type->info};
        return true;
    }
  }
  // Then the field counts and the indexers: their presence and keys, and
  // then their variances and values.
  switch (f.step++ - 3 * common) {
    case 0:
      if (fx.size() != fy.size()) {
        order = fx.size() > fy.size() ? 1 : -1;
        return false;
      }
      if (ox->hasIndexer() != oy->hasIndexer()) {
        order = ox->hasIndexer() ? 1 : -1;
        return false;
      }
      order = 0;
      if (!ox->hasIndexer())
        return false;
      part = {ox->getIndexer()->keyType->info, oy->getIndexer()->keyType->info};
      return true;
    case 1: {
      const ExactObjectType::Indexer &a = *ox->getIndexer();
      const ExactObjectType::Indexer &b = *oy->getIndexer();
      if (a.variance != b.variance) {
        order = a.variance < b.variance ? -1 : 1;
        return false;
      }
      part = {a.valueType->info, b.valueType->info};
      return true;
    }
    default:
      order = 0;
      return false;
  }
}

bool OrderQuery::functionStep(Frame &f, int &order, TypePair &part) {
  auto *a = llvh::cast<TypedFunctionType>(f.x);
  auto *b = llvh::cast<TypedFunctionType>(f.y);
  llvh::ArrayRef<TypedFunctionType::Param> pa = a->getParams();
  llvh::ArrayRef<TypedFunctionType::Param> pb = b->getParams();
  size_t common = std::min(pa.size(), pb.size());
  // Step 0 compares the flags and the 'this' parameters; steps 1 + 3i,
  // 2 + 3i and 3 + 3i the optional flag, the rest flag and the type of
  // parameter i; then the parameter counts and the return types.
  if (f.step == 0) {
    ++f.step;
    if ((order = cmpHelperBool(a->isAsync(), b->isAsync())) ||
        (order = cmpHelperBool(a->isGenerator(), b->isGenerator())) ||
        (order = cmpHelperBool(
             a->getThisParam() != nullptr, b->getThisParam() != nullptr)))
      return false;
    if (a->getThisParam()) {
      part = {a->getThisParam()->info, b->getThisParam()->info};
      return true;
    }
  }
  while (f.step < 1 + 3 * common) {
    const TypedFunctionType::Param &x = pa[(f.step - 1) / 3];
    const TypedFunctionType::Param &y = pb[(f.step - 1) / 3];
    switch ((f.step++ - 1) % 3) {
      case 0:
        if ((order = cmpHelperBool(x.optional, y.optional)))
          return false;
        break;
      case 1:
        if ((order = cmpHelperBool(x.rest, y.rest)))
          return false;
        break;
      default:
        part = {x.type->info, y.type->info};
        return true;
    }
  }
  if (f.step++ == 1 + 3 * common) {
    if (pa.size() != pb.size()) {
      order = pa.size() > pb.size() ? 1 : -1;
      return false;
    }
    Type *ra = a->getReturnType();
    Type *rb = b->getReturnType();
    if ((order = cmpHelperBool(ra != nullptr, rb != nullptr)))
      return false;
    if (ra) {
      part = {ra->info, rb->info};
      return true;
    }
  }
  order = 0;
  return false;
}

} // anonymous namespace

int TypeInfo::compare(const TypeInfo *other) const {
  if (OptValue<int> known = OrderQuery::orderByKind(this, other))
    return *known;
  return OrderQuery().run(this, other);
}

bool TypeInfo::equals(const TypeInfo *other) const {
  uint64_t steps = 0;
  return equals(other, steps);
}

bool TypeInfo::equals(const TypeInfo *other, uint64_t &steps) const {
  if (OptValue<bool> known = EqualityQuery::decideByKind(this, other))
    return *known;
  if (isUncanonicalizedUnion(this) || isUncanonicalizedUnion(other))
    return EqualityQuery(steps).run(this, other, 0);
  if (!shapesMatch(this, other))
    return false;
  return EqualityQuery::decideTopLevel(this, other, steps);
}

unsigned TypeInfo::hash() const {
  if (LLVM_LIKELY(hashed_))
    return hashValue_;

  unsigned hv;
  switch (kind_) {
#define _HERMES_SEMA_FLOW_DEFKIND(name)                      \
  case TypeKind::name:                                       \
    hv = static_cast<const name##Type *>(this)->_hashImpl(); \
    break;

    _HERMES_SEMA_FLOW_SINGLETONS _HERMES_SEMA_FLOW_COMPLEX_TYPES

#undef _HERMES_SEMA_FLOW_DEFKIND
        ;
    default:
      llvm_unreachable("invalid TypeKind");
  }
  hashed_ = true;
  return hashValue_ = hv;
}

UnionType::UnionType(llvh::SmallVector<Type *, 4> &&uncanonicalizedTypes)
    : types_(std::move(uncanonicalizedTypes)) {
  setHasAnyMixed();
}

void UnionType::setCanonicalTypes(
    llvh::SmallVector<Type *, 4> &&canonicalTypes,
    llvh::SmallVector<Type *, 4> &&recursiveTypes) {
  numNonLoopingTypes_ = canonicalTypes.size();
  types_ = std::move(canonicalTypes);
  types_.append(recursiveTypes.begin(), recursiveTypes.end());
  recursiveTypes.clear();
  assert(types_.size() > 1 && " Single element unions are unsupported");
  setHasAnyMixed();
}

void UnionType::canonicalizeTypes(
    llvh::ArrayRef<Type *> types,
    llvh::SmallVectorImpl<Type *> &canonicalTypes,
    llvh::SmallVectorImpl<Type *> &loopingTypes,
    Type *booleanType) {
  // Copy the union types to canonicalized, but flatten nested unions. Note that
  // there can't be more than one level.
  // The types won't cycle back to the parent because that's checked in
  // DeclareScopeTypes and this function is intended to be used after union-only
  // cycles have been detected (and errored on) in FlowChecker.
  for (Type *elemType : types) {
    assert(elemType->info && "cannot canonicalize unknown type");
    if (UnionType *unionType = llvh::dyn_cast<UnionType>(elemType->info)) {
      assert(
          unionType->getNumNonLoopingTypes() >= 0 &&
          "canonicalizeTypes children must have nested unions collapsed "
          "prior to call");
      for (Type *nestedElem : unionType->getNonLoopingTypes()) {
        canonicalTypes.push_back(nestedElem);
      }
      for (Type *nestedElem : unionType->getLoopingTypes()) {
        loopingTypes.push_back(nestedElem);
      }
    } else if (elemType->isLooping) {
      loopingTypes.push_back(elemType);
    } else {
      canonicalTypes.push_back(elemType);
    }
  }

  sortAndUniqueNonLoopingTypes(canonicalTypes, booleanType);
  uniqueLoopingTypesSlow(loopingTypes);
}

void UnionType::sortAndUniqueNonLoopingTypes(
    llvh::SmallVectorImpl<Type *> &types,
    Type *booleanType) {
  auto less = [](Type *a, Type *b) { return a->info->compare(b->info) < 0; };
  // Sort for predictable order. Literal kinds are the last TypeKinds, so a
  // literal arm is always visited after everything that can absorb it.
  std::sort(types.begin(), types.end(), less);

  // Mark for removal the identical arms (which are adjacent after sorting)
  // and the literal arms absorbed by an earlier arm.
  bool seenKind[kNumTypeKinds] = {};
  Type *prev = nullptr;
  for (size_t i = 0, e = types.size(); i < e; ++i) {
    Type *t = types[i];
    TypeKind kind = t->info->getKind();
    if (prev && prev->info->equals(t->info)) {
      types[i] = nullptr;
      continue;
    }
    // A literal is absorbed by its base type, by "any" and by "mixed".
    if (t->info->isLiteral() &&
        (seenKind[(size_t)widenLiteralKind(kind)] ||
         seenKind[(size_t)TypeKind::Any] ||
         seenKind[(size_t)TypeKind::Mixed])) {
      types[i] = nullptr;
      continue;
    }
    seenKind[(size_t)kind] = true;
    prev = t;
  }

  // Remove the marked arms.
  llvh::erase_if(types, [](Type *type) { return type == nullptr; });

  // `true | false` is `boolean`. Both remain only if nothing absorbed them.
  auto isBoolLiteral = [](Type *t) {
    return llvh::isa<BooleanLiteralType>(t->info);
  };
  if (llvh::count_if(types, isBoolLiteral) == 2) {
    llvh::erase_if(types, isBoolLiteral);
    types.insert(llvh::lower_bound(types, booleanType, less), booleanType);
  }
}

void UnionType::uniqueLoopingTypesSlow(llvh::SmallVectorImpl<Type *> &types) {
  // If any pair of types is equal, set the first to nullptr for easy
  // deletion.
  for (size_t i = 0, e = types.size(); i < e; ++i) {
    for (size_t j = i + 1; j < e; ++j) {
      if (types[i]->info->equals(types[j]->info)) {
        types[i] = nullptr;
        break;
      }
    }
  }

  // Remove the marked duplicates.
  llvh::erase_if(types, [](Type *type) { return type == nullptr; });
}

// Iterate types_ and set the hasAny_ and hasMixed_ flags.
void UnionType::setHasAnyMixed() {
  hasAny_ = false;
  hasMixed_ = false;
  for (Type *t : types_) {
    if (!t->info)
      continue;
    if (llvh::isa<AnyType>(t->info))
      hasAny_ = true;
    if (llvh::isa<MixedType>(t->info))
      hasMixed_ = true;
  }
}

unsigned UnionType::_hashImpl() const {
  assert(numNonLoopingTypes_ >= 0 && "types haven't been canonicalized yet");
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::Union, numNonLoopingTypes_);
}

unsigned InferencePlaceholderArrayType::_hashImpl() const {
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::InferencePlaceholderArray);
}

unsigned TupleType::_hashImpl() const {
  return (unsigned)llvh::hash_combine((unsigned)TypeKind::Tuple, types_.size());
}

unsigned StringLiteralType::_hashImpl() const {
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::StringLiteral, (uintptr_t)value_);
}

unsigned NumberLiteralType::_hashImpl() const {
  uint64_t bits;
  if (std::isnan(value_)) {
    bits = llvh::DoubleToBits(std::numeric_limits<double>::quiet_NaN());
  } else if (value_ == 0) {
    bits = 0;
  } else {
    bits = llvh::DoubleToBits(value_);
  }
  return (unsigned)llvh::hash_combine((uint64_t)TypeKind::NumberLiteral, bits);
}

unsigned BooleanLiteralType::_hashImpl() const {
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::BooleanLiteral, (unsigned)value_);
}

hermes::OptValue<size_t> ExactObjectType::findField(Identifier id) const {
  auto it = fieldNameMap_.find(id);
  if (it == fieldNameMap_.end())
    return llvh::None;
  return it->second;
}

unsigned ExactObjectType::_hashImpl() const {
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::ExactObject,
      fields_.size(),
      indexer_.hasValue(),
      indexer_.hasValue() ? (unsigned)indexer_->variance : 0u);
}

/// Calculate the type-specific hash.
unsigned TypedFunctionType::_hashImpl() const {
  unsigned h = (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::TypedFunction,
      isAsync(),
      isGenerator(),
      thisParam_ != nullptr,
      params_.size());
  for (const auto &p : params_) {
    h = llvh::hash_combine(h, p.optional, p.rest);
  }
  return h;
}

unsigned NativeFunctionType::_hashImpl() const {
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::NativeFunction, signature_->hash());
}

/// Calculate the type-specific hash.
unsigned UntypedFunctionType::_hashImpl() const {
  return (unsigned)llvh::hash_combine(
      (unsigned)TypeKind::UntypedFunction, isAsync(), isGenerator());
}

unsigned TypeWithId::_hashImpl() const {
  return (unsigned)llvh::hash_combine((unsigned)getKind(), getId());
}

ClassType::ClassType(
    size_t id,
    Identifier className,
    llvh::ArrayRef<Type *> typeArgs,
    sema::Decl *genericClassDecl)
    : TypeWithId(TypeKind::Class, id),
      className_(className),
      genericClassDecl_(genericClassDecl) {
  typeArgs_.append(typeArgs.begin(), typeArgs.end());
}

void ClassType::init(
    llvh::ArrayRef<Field> fields,
    Type *constructorType,
    Type *homeObjectType,
    Type *staticObjectType,
    Type *superClass,
    size_t numLayoutSlots,
    Type *classConsType) {
  fields_.reserve(fields.size());
  fields_.append(fields.begin(), fields.end());

  constructorType_ = constructorType;
  homeObjectType_ = homeObjectType;
  staticObjectType_ = staticObjectType;
  superClass_ = superClass;
  numLayoutSlots_ = numLayoutSlots;
  classConsType_ = classConsType;

  if (superClass) {
    auto *superClassInfo = llvh::cast_or_null<ClassType>(superClass_->info);
    // Copy the lookup table down from the superClass to avoid having to climb
    // the whole chain every time we want to typecheck a property access.
    fieldNameMap_.reserve(
        fields.size() + superClassInfo->getFieldNameMap().size());
    for (const auto &it : superClassInfo->getFieldNameMap()) {
      fieldNameMap_[it.first] = it.second;
    }
  } else {
    fieldNameMap_.reserve(fields.size());
  }

  // Override the fields which have been overridden.
  size_t index = 0;
  for (const auto &f : this->fields_) {
    if (f.isPrivate) {
      privateFieldNameMap_[f.name] = index++;
    } else {
      fieldNameMap_[f.name] = FieldLookupEntry{this, index++};
    }
  }

  markAsInitialized();
}

hermes::OptValue<ClassType::FieldLookupEntry> ClassType::findPublicField(
    Identifier id) const {
  auto it = fieldNameMap_.find(id);
  if (it == fieldNameMap_.end())
    return llvh::None;
  return it->second;
}

hermes::OptValue<ClassType::FieldLookupEntry> ClassType::findPrivateField(
    Identifier id) {
  auto it = privateFieldNameMap_.find(id);
  if (it == privateFieldNameMap_.end())
    return llvh::None;
  return FieldLookupEntry{this, it->second};
}

FlowContext::FlowContext() = default;
FlowContext::~FlowContext() = default;

Type *FlowContext::findDeclType(const sema::Decl *decl) const {
  assert(decl && "nullptr sema::Decl");
  auto it = declTypes_.find(decl);
  return it != declTypes_.end() ? it->second : nullptr;
}

Type *FlowContext::getDeclType(const sema::Decl *decl) const {
  Type *res = findDeclType(decl);
  assert(res && "unresolved declaration");
  return res;
}

void FlowContext::setNodeType(const ESTree::Node *node, Type *type) {
  if (type)
    nodeTypes_[node] = type;
}

Type *FlowContext::findNodeType(const ESTree::Node *node) const {
  auto it = nodeTypes_.find(node);
  return it != nodeTypes_.end() ? it->second : nullptr;
}

Type *FlowContext::getNodeTypeOrAny(const ESTree::Node *node) const {
  auto it = nodeTypes_.find(node);
  return it != nodeTypes_.end() ? it->second : getAny();
}

Type *FlowContext::getSingletonType(TypeKind kind) const {
  switch (kind) {
#define _HERMES_SEMA_FLOW_DEFKIND(name) \
  case TypeKind::name:                  \
    return &name##Instance_;
    _HERMES_SEMA_FLOW_SINGLETONS
#undef _HERMES_SEMA_FLOW_DEFKIND
    default:
      llvm_unreachable("invalid singleton TypeKind");
  }
}

TypeInfo *FlowContext::maybeCreateUnion(
    llvh::ArrayRef<Type *> types,
    UnionExcludes excludes) {
  assert(!types.empty() && "types must not be empty");
  llvh::SmallVector<Type *, 4> canonicalTypes{};
  llvh::SmallVector<Type *, 4> recursiveTypes{};

  UnionType::canonicalizeTypes(
      types, canonicalTypes, recursiveTypes, getBoolean());

  if (excludes.excludeVoid || excludes.excludeNull) {
    // Only look at the first two elements and get the new ending.
    auto searchEnd = std::min(canonicalTypes.end(), canonicalTypes.begin() + 2);
    auto removedEnd =
        std::remove_if(canonicalTypes.begin(), searchEnd, [&excludes](Type *t) {
          return (llvh::isa<VoidType>(t->info) && excludes.excludeVoid) ||
              (llvh::isa<NullType>(t->info) && excludes.excludeNull);
        });
    // Erase the removed elements from the container.
    canonicalTypes.erase(removedEnd, searchEnd);
  }

  // The types collapsed to a single type, so return that.
  if (canonicalTypes.size() == 1 && recursiveTypes.empty())
    return canonicalTypes.front()->info;
  if (canonicalTypes.empty() && recursiveTypes.size() == 1)
    return recursiveTypes.front()->info;

  return createCanonicalizedUnion(
      std::move(canonicalTypes), std::move(recursiveTypes));
}

UnionType *FlowContext::createPopulatedNullable(Type *type) {
  llvh::SmallVector<Type *, 4> canonicalTypes{};
  llvh::SmallVector<Type *, 4> recursiveTypes{};
  UnionType::canonicalizeTypes(
      {getVoid(), getNull(), type},
      canonicalTypes,
      recursiveTypes,
      getBoolean());

  // We know that there are at least 2 types, so it will be a union.
  return createCanonicalizedUnion(
      std::move(canonicalTypes), std::move(recursiveTypes));
}

} // namespace flow
} // namespace hermes
