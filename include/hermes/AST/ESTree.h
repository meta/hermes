/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_AST_ESTREE_H
#define HERMES_AST_ESTREE_H

#include "hermes/AST/Context.h"
#include "hermes/Support/StringTable.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/ADT/ilist.h"
#include "llvh/Support/Casting.h"
#include "llvh/Support/ErrorHandling.h"
#include "llvh/Support/SMLoc.h"

namespace hermes {

using llvh::ArrayRef;

namespace sema {
class LexicalScope;
class FunctionInfo;
} // namespace sema

namespace ESTree {

using llvh::cast;
using llvh::SMLoc;
using llvh::SMRange;

class Node;
/// This is a string which is guaranteed to contain only valid Unicode
/// characters when decoded. In particular no mismatched surrogate pairs.
/// It is encoded with our "modified" utf-8 encoding, where parts of surrogate
/// pairs are encoded as separate characters. So, it does NOT represent valid
/// utf-8. To turn it into valid utf-8 it must be reencoded.
using NodeLabel = UniqueString *;
/// This is a JS string, which is a sequence of arbitrary 16-bit values, which
/// may or may not represent a valid utf-16 string.
/// It is encoded with our "modified" utf-8 encoding, where each separate 16-bit
/// value is encoded as a separate character. There are no guarantees about the
/// validity.
using NodeString = UniqueString *;
using NodeBoolean = bool;
using NodeNumber = double;
using NodePtr = Node *;
using NodeList = llvh::simple_ilist<Node>;

enum class NodeKind : uint32_t {
#define ESTREE_FIRST(NAME, ...) _##NAME##_First,
#define ESTREE_LAST(NAME) _##NAME##_Last,
#define ESTREE_NODE_0_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_1_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_2_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_3_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_4_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_5_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_6_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_7_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_8_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_9_ARGS(NAME, ...) NAME,
#define ESTREE_NODE_10_ARGS(NAME, ...) NAME,
#include "ESTree.def"
};

/// This is the base class of all ESTree nodes.
class Node : public llvh::ilist_node<Node> {
  Node(const Node &) = delete;
  void operator=(const Node &) = delete;

  NodeKind kind_;

  /// How many parens this node was surrounded by.
  /// This value can be 0, 1 and 2 (indicating 2 or more).
  unsigned parens_ = 0;

  SMRange sourceRange_{};
  SMLoc debugLoc_{};

 public:
  explicit Node(NodeKind kind) : kind_(kind) {}

  void setSourceRange(SMRange rng) {
    sourceRange_ = rng;
  }
  SMRange getSourceRange() const {
    return sourceRange_;
  }
  void setStartLoc(SMLoc loc) {
    sourceRange_.Start = loc;
  }
  SMLoc getStartLoc() const {
    return sourceRange_.Start;
  }
  void setEndLoc(SMLoc loc) {
    sourceRange_.End = loc;
  }
  SMLoc getEndLoc() const {
    return sourceRange_.End;
  }
  void setDebugLoc(SMLoc loc) {
    debugLoc_ = loc;
  }
  SMLoc getDebugLoc() const {
    return debugLoc_;
  }

  unsigned getParens() const {
    return parens_;
  }
  void incParens() {
    parens_ = parens_ < 2 ? parens_ + 1 : 2;
  }
  void clearParens() {
    parens_ = 0;
  }

  /// Copy all location data from a different node.
  void copyLocationFrom(const Node *src) {
    setSourceRange(src->getSourceRange());
    setDebugLoc(src->getDebugLoc());
  }

  /// \returns the textual name of the node.
  llvh::StringRef getNodeName() {
    switch (getKind()) {
      default:
        llvm_unreachable("invalid node kind");

#define ESTREE_NODE_0_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_1_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_2_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_3_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_4_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_5_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_6_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_7_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_8_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_9_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return #NAME;
#define ESTREE_NODE_10_ARGS(NAME, ...) \
  case NodeKind::NAME:                 \
    return #NAME;

#include "ESTree.def"
    }
  }

  template <class Visitor>
  void visit(Visitor &V) {
    ESTreeVisit(V, this);
  }

  /// \returns the kind of the value.
  NodeKind getKind() const {
    return kind_;
  }
  static bool classof(const NodePtr) {
    return true;
  }

  // Allow allocation of AST nodes by using the Context allocator or by a
  // placement new.

  void *
  operator new(size_t size, Context &ctx, size_t alignment = alignof(double)) {
    return ctx.allocateNode(size, alignment);
  }
  void *operator new(size_t, void *mem) {
    return mem;
  }

  void operator delete(void *, const Context &, size_t) {}
  void operator delete(void *, size_t) {}

 private:
  // Make new/delete illegal for AST nodes.

  void *operator new(size_t) {
    llvm_unreachable("AST nodes cannot be allocated with regular new");
  }
  void operator delete(void *) {
    llvm_unreachable("AST nodes cannot be released with regular delete");
  }
};

// Skip labels.
template <class Visitor>
void ESTreeVisit(Visitor &V, const NodeLabel &label) {}
template <class Visitor>
void ESTreeVisit(Visitor &V, const NodeBoolean &label) {}
template <class Visitor>
void ESTreeVisit(Visitor &V, const NodeNumber &label) {}

// Visit all nodes in a list.
template <class Visitor>
void ESTreeVisit(Visitor &V, NodeList &Lst) {
  for (auto &Elem : Lst) {
    ESTreeVisit(V, &Elem);
  }
}

// Forward declarations of all nodes.
#define ESTREE_FIRST(NAME, ...) class NAME##Node;
#define ESTREE_NODE_0_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_1_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_2_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_3_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_4_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_5_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_6_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_7_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_8_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_9_ARGS(NAME, ...) class NAME##Node;
#define ESTREE_NODE_10_ARGS(NAME, ...) class NAME##Node;

#include "ESTree.def"

/// An enum to track the "strictness" of a function and whether it has been
/// initialized.
enum class Strictness {
  NotSet,
  NonStrictMode,
  StrictMode,
};

/// \return true if the strictness is set to \c StrictMode. Assert if it hasn't
/// been set.
inline bool isStrict(Strictness strictness) {
  assert(strictness != Strictness::NotSet && "strictness hasn't been set");
  return strictness == Strictness::StrictMode;
}

/// \return \c Strictness::StrictNode or \c Strictness::NonStrictMode depending
///   on the value of \p strictMode.
inline Strictness makeStrictness(bool strictMode) {
  return strictMode ? Strictness::StrictMode : Strictness::NonStrictMode;
}

/// Decoration for any node which can create a lexical scope.
class ScopeDecorationBase {
  /// Associated lexical scope created by the AST node.
  sema::LexicalScope *scope_{};

 public:
  /// Set the associated lexical scope.
  /// \pre \p scope is non-null.
  /// \pre the scope has not already been set.
  void setScope(sema::LexicalScope *scope) {
    assert(scope && "setting lexical scope to null");
    assert(!scope_ && "lexical scope is already set");
    scope_ = scope;
  }

  /// \return the associated lexical scope, nullptr if none associated.
  sema::LexicalScope *getScope() const {
    return scope_;
  }
};

/// Decoration for all function-like nodes.
class FunctionLikeDecoration : public ScopeDecorationBase {
  sema::FunctionInfo *semInfo_{};

 public:
  Strictness strictness{Strictness::NotSet};

  /// Whether this function was a method definition rather than using
  /// 'function'. Note that getters and setters are also considered method
  /// definitions, as they do not use the keyword 'function'.
  /// This is used for lazy reparsing of the function, and by Sema to allow
  /// `super` and to require parameters with different names.
  bool isMethodDefinition{false};

  /// Whether this is the generator function that the async generator transform
  /// (AsyncGenerator.cpp) made for the parameters and the body of an async
  /// generator. `super` in it is that of the function around it, as in an arrow
  /// function, and `await` is reserved, although it isn't an async function.
  bool isAsyncGeneratorBody{false};
  /// Whether this is the ordinary function that the async generator transform
  /// (AsyncGenerator.cpp) made from an async generator function. Async
  /// generators that were not transformed, because they are lazy, don't set it.
  bool isTransformedAsyncGenerator{false};

  /// Decorations attached to this function via Hermes.decorate(...) calls
  /// in typed mode. Each entry is a DecoratorNode wrapping the decoration
  /// expression (e.g. Hermes.builtin).
  NodeList decorations;

  void setSemInfo(sema::FunctionInfo *semInfo) {
    assert(semInfo && "setting semInfo to null");
    assert(!semInfo_ && "semInfo is already set");
    semInfo_ = semInfo;
  }

  sema::FunctionInfo *getSemInfo() const {
    assert(semInfo_ && "semInfo is not set!");
    return semInfo_;
  }
};

class ProgramDecoration {
 public:
  // An empty parameter list which we need for compatibility with functions.
  NodeList dummyParamList;
};

/// A decoration describing a label.
class LabelDecorationBase {
  static constexpr unsigned INVALID_LABEL = ~0u;
  unsigned labelIndex_ = INVALID_LABEL;

 public:
  bool isLabelIndexSet() const {
    return labelIndex_ != INVALID_LABEL;
  }

  unsigned getLabelIndex() const {
    assert(isLabelIndexSet() && "labelIndex is not set");
    return labelIndex_;
  }

  void setLabelIndex(unsigned labelIndex) {
    assert(labelIndex != INVALID_LABEL && "setting labelIndex to invalid");
    assert(!isLabelIndexSet() && "labelIndex is already set");
    labelIndex_ = labelIndex;
  }
};

/// A decoration for a break/continue statement.
class GotoDecorationBase : public LabelDecorationBase {};

/// Decoration for all statements.
/// NOTE: This decoration is required by the Statement base node, so we need to
/// provide it even if it is empty.
class StatementDecoration {};

/// Decoration for all loop statements.
/// NOTE: This decoration is required by the LoopStatement base node, so we need
/// to  provide it even if it is empty.
/// It contains an optional label, if it has been referenced by a contained
/// break/continue.
class LoopStatementDecoration : public LabelDecorationBase {};

class SwitchStatementDecoration : public LabelDecorationBase,
                                  public ScopeDecorationBase {};

class BreakStatementDecoration : public GotoDecorationBase {};
class ContinueStatementDecoration : public GotoDecorationBase {};

class LabeledStatementDecoration : public LabelDecorationBase {};

class BlockStatementDecoration : public ScopeDecorationBase {
 public:
  /// The source buffer id in which this block was found (see \p SourceMgr ).
  uint32_t bufferId;
  /// True if this is a function body that was pruned while pre-parsing.
  bool isLazyFunctionBody{false};
  /// If this is a lazy block, whether the code around the function is strict.
  /// The function starts in that mode when eagerly parsing.
  bool outerStrictMode{false};
  /// If this is a lazy block, the Yield param to restore when eagerly parsing.
  bool paramYield{false};
  /// If this is a lazy block, the Await param to restore when eagerly parsing.
  bool paramAwait{false};
  /// Whether this function contains an arrow function.
  /// Used for lazy compilation to populate the FunctionInfo.
  bool containsArrowFunctions = false;
  /// Whether this is an arrow function that might use `arguments` in its
  /// parameters or its body, including the arrow functions nested in them.
  /// This will be used as a conservative estimate of whether the nearest
  /// enclosing non-arrow function needs to eagerly create and capture its
  /// Arguments object.
  /// Used for lazy compilation to populate the FunctionInfo.
  bool mayUseOuterArguments = false;
};

class StaticBlockDecoration : public ScopeDecorationBase {
 public:
  /// Function info for this static block.
  sema::FunctionInfo *functionInfo{};
};

/// A while or do-while loop whose body isn't a block has a scope for the body
/// with full debug info. Without it, the debugger can't describe the scope that
/// IRGen creates for each iteration.
class WhileStatementDecoration : public ScopeDecorationBase {};
class ForStatementDecoration : public ScopeDecorationBase {};
class ForInStatementDecoration : public ScopeDecorationBase {};
class ForOfStatementDecoration : public ScopeDecorationBase {};

class CatchClauseDecoration : public ScopeDecorationBase {};
class WithStatementDecoration : public ScopeDecorationBase {};

class JSXDecoration {};
class FlowDecoration {};
class TSDecoration {};
class PatternDecoration {};
class MatchPatternDecoration {};
class CoverDecoration {};

class CallExpressionLikeDecoration {};
class MemberExpressionLikeDecoration {};

class SpreadElementDecoration {
 public:
  /// Whether a `,` follows this last element of an object literal. That is an
  /// error if the literal turns out to be a pattern.
  bool hasTrailingComma{false};
};

class ClassLikeDecoration : public ScopeDecorationBase {
 public:
  // If non-null, the decorated class has in implicit contructor,
  // and this is the FunctionInfo for the synthetic Function for
  // that constructor.
  sema::FunctionInfo *implicitCtorFunctionInfo{};

  // If non-null, the decorated class needs instance elements initialized, and
  // this is the FunctionInfo for the synthetic Function in which those
  // initializations are done.
  sema::FunctionInfo *instanceElementsInitFunctionInfo{};

  // If non-null, the decorated class has static field initializers, and this is
  // the FunctionInfo for the synthetic Function in which those static
  // initializations are done.
  sema::FunctionInfo *staticElementsInitFunctionInfo{};
};

/// Identifiers keep track of which variable they have been resolved to,
/// to avoid having to keep looking this up in a side table.
///
/// A `with` around a reference doesn't change the declaration, but the name can
/// also be a property of the object:
/// ```
/// with (a) {
///   print(b);
/// }
/// ```
/// `b` is resolved as if the `with` wasn't there, and marked as "behind" it.
class IdentifierDecoration {
 private:
  /// There is at least one `with` between this reference and the declaration it
  /// resolves to, so the objects of those statements must be searched first.
  bool behindWith_{false};
  /// The node was created by the compiler, so it is not affected by `with`.
  bool ignoresWith_{false};

 public:
  /// This decoration stores a pointer to the "resolved" identifier. However,
  /// in some very rare cases, the identifier in an initializing declaration
  /// maps to one identifier being declared, and a different identifier being
  /// initialized. So, we would need two pointers, which would be very wasteful
  /// since this is an exceptionally rare case. In all "normal" cases, the two
  /// pointers would either be equal, or only one would be set.
  ///
  /// We rely on the last observation to save memory. We keep only one pointer,
  /// and three additional "state" bits to tell us what the pointer is. The
  /// common cases are that we have either a "declaration decl", an
  /// "expression decl", or both a "declaration decl" and an "expression decl",
  /// having the same value and ths sharing the pointer. The exceptional case is
  /// when we have a "declaration decl" and an "expression decl" with different
  /// values. That is indicated by the third bit, in which case the "declaration
  /// decl" is stored in a side table.
  ///
  /// There are only five valid states:
  /// - 0
  /// - HaveExpr
  /// - HaveDecl
  /// - HaveExpr + HaveDecl
  /// - HaveExpr + SideDecl
  enum {
    /// There is an "expression decl" stored in \c decl_.
    BitHaveExpr = 1,
    /// There is a "declaration decl" stored in \c decl_.
    BitHaveDecl = 2,
    /// There is a "declaration decl" stored in a side table.
    BitSideDecl = 4,
  };

  /// The interpretation of the value stored in \c decl_.
  uint8_t declState_ = 0;

  /// Declaration to which this is resolved, `nullptr` if no resolution
  /// has been recorded yet.
  void *decl_{nullptr};

  bool isBehindWith() const {
    return behindWith_;
  }
  bool ignoresWith() const {
    return ignoresWith_;
  }
  void setIgnoresWith() {
    ignoresWith_ = true;
  }
  void setBehindWith() {
    behindWith_ = true;
  }
};

namespace detail {
/// We need to to be able customize some ESTree types when passing them through
/// a constructor, so we create a simple template type mapper. Specifically, a
/// NodeList has to be passed by RValue-reference and moved into place.
/// In the default case, the type is unmodified.
template <class T>
struct ParamTrait {
  using Type = T;
};

/// NodeList is mapped to NodeList &&.
template <>
struct ParamTrait<NodeList> {
  using Type = NodeList &&;
};

/// All nodes derrive from this empty decorator class by default, unless
/// explicitly overwritten by specializing DecoratorTrait for the node class.
class EmptyDecoration {};

/// This template determines the decorator for each node. It must be specialized
/// as necessary for each node.
template <class T>
struct DecoratorTrait {
  using Type = EmptyDecoration;
};

template <>
struct DecoratorTrait<BlockStatementNode> {
  using Type = BlockStatementDecoration;
};
template <>
struct DecoratorTrait<StaticBlockNode> {
  using Type = StaticBlockDecoration;
};
template <>
struct DecoratorTrait<BreakStatementNode> {
  using Type = BreakStatementDecoration;
};
template <>
struct DecoratorTrait<WhileStatementNode> {
  using Type = WhileStatementDecoration;
};
template <>
struct DecoratorTrait<DoWhileStatementNode> {
  using Type = WhileStatementDecoration;
};
template <>
struct DecoratorTrait<ForStatementNode> {
  using Type = ForStatementDecoration;
};
template <>
struct DecoratorTrait<ForInStatementNode> {
  using Type = ForInStatementDecoration;
};
template <>
struct DecoratorTrait<ForOfStatementNode> {
  using Type = ForOfStatementDecoration;
};
template <>
struct DecoratorTrait<CatchClauseNode> {
  using Type = CatchClauseDecoration;
};
template <>
struct DecoratorTrait<WithStatementNode> {
  using Type = WithStatementDecoration;
};
template <>
struct DecoratorTrait<ContinueStatementNode> {
  using Type = ContinueStatementDecoration;
};
template <>
struct DecoratorTrait<SwitchStatementNode> {
  using Type = SwitchStatementDecoration;
};
template <>
struct DecoratorTrait<LabeledStatementNode> {
  using Type = LabeledStatementDecoration;
};
template <>
struct DecoratorTrait<IdentifierNode> {
  using Type = IdentifierDecoration;
};
template <>
struct DecoratorTrait<SpreadElementNode> {
  using Type = SpreadElementDecoration;
};
template <>
struct DecoratorTrait<ProgramNode> {
  using Type = ProgramDecoration;
};
template <>
struct DecoratorTrait<ClassLikeNode> {
  using Type = ClassLikeDecoration;
};

} // namespace detail

/// A convenince alias for the base node.
using BaseNode = Node;

#define ESTREE_FIRST(NAME, BASE)                                  \
  class NAME##Node : public BASE##Node, public NAME##Decoration { \
   public:                                                        \
    explicit NAME##Node(NodeKind kind) : BASE##Node(kind) {}      \
    static bool classof(const Node *V) {                          \
      auto kind = V->getKind();                                   \
      return NodeKind::_##NAME##_First < kind &&                  \
          kind < NodeKind::_##NAME##_Last;                        \
    }                                                             \
  };

#define ESTREE_NODE_0_ARGS(NAME, BASE)                                 \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    explicit NAME##Node() : BASE##Node(NodeKind::NAME) {}              \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      V.leave(this);                                                   \
    }                                                                  \
  };

#define ESTREE_NODE_1_ARGS(NAME, BASE, ARG0TY, ARG0NM, ARG0OPT)          \
  class NAME##Node : public BASE##Node,                                  \
                     public detail::DecoratorTrait<NAME##Node>::Type {   \
   public:                                                               \
    ARG0TY _##ARG0NM;                                                    \
    explicit NAME##Node(detail::ParamTrait<ARG0TY>::Type ARG0NM##_)      \
        : BASE##Node(NodeKind::NAME), _##ARG0NM(std::move(ARG0NM##_)) {} \
    template <class Visitor>                                             \
    void visit(Visitor &V) {                                             \
      if (!V.shouldVisit(this)) {                                        \
        return;                                                          \
      }                                                                  \
      V.enter(this);                                                     \
      ESTreeVisit(V, _##ARG0NM);                                         \
      V.leave(this);                                                     \
    }                                                                    \
    static bool classof(const Node *V) {                                 \
      return V->getKind() == NodeKind::NAME;                             \
    }                                                                    \
  };

#define ESTREE_NODE_2_ARGS(                                            \
    NAME, BASE, ARG0TY, ARG0NM, ARG0OPT, ARG1TY, ARG1NM, ARG1OPT)      \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_3_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_4_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_5_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT,                                                           \
    ARG4TY,                                                            \
    ARG4NM,                                                            \
    ARG4OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    ARG4TY _##ARG4NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_,                    \
        detail::ParamTrait<ARG4TY>::Type ARG4NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)),                             \
          _##ARG4NM(std::move(ARG4NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      ESTreeVisit(V, _##ARG4NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_6_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT,                                                           \
    ARG4TY,                                                            \
    ARG4NM,                                                            \
    ARG4OPT,                                                           \
    ARG5TY,                                                            \
    ARG5NM,                                                            \
    ARG5OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    ARG4TY _##ARG4NM;                                                  \
    ARG5TY _##ARG5NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_,                    \
        detail::ParamTrait<ARG4TY>::Type ARG4NM##_,                    \
        detail::ParamTrait<ARG5TY>::Type ARG5NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)),                             \
          _##ARG4NM(std::move(ARG4NM##_)),                             \
          _##ARG5NM(std::move(ARG5NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      ESTreeVisit(V, _##ARG4NM);                                       \
      ESTreeVisit(V, _##ARG5NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_7_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT,                                                           \
    ARG4TY,                                                            \
    ARG4NM,                                                            \
    ARG4OPT,                                                           \
    ARG5TY,                                                            \
    ARG5NM,                                                            \
    ARG5OPT,                                                           \
    ARG6TY,                                                            \
    ARG6NM,                                                            \
    ARG6OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    ARG4TY _##ARG4NM;                                                  \
    ARG5TY _##ARG5NM;                                                  \
    ARG6TY _##ARG6NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_,                    \
        detail::ParamTrait<ARG4TY>::Type ARG4NM##_,                    \
        detail::ParamTrait<ARG5TY>::Type ARG5NM##_,                    \
        detail::ParamTrait<ARG6TY>::Type ARG6NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)),                             \
          _##ARG4NM(std::move(ARG4NM##_)),                             \
          _##ARG5NM(std::move(ARG5NM##_)),                             \
          _##ARG6NM(std::move(ARG6NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      ESTreeVisit(V, _##ARG4NM);                                       \
      ESTreeVisit(V, _##ARG5NM);                                       \
      ESTreeVisit(V, _##ARG6NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_8_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT,                                                           \
    ARG4TY,                                                            \
    ARG4NM,                                                            \
    ARG4OPT,                                                           \
    ARG5TY,                                                            \
    ARG5NM,                                                            \
    ARG5OPT,                                                           \
    ARG6TY,                                                            \
    ARG6NM,                                                            \
    ARG6OPT,                                                           \
    ARG7TY,                                                            \
    ARG7NM,                                                            \
    ARG7OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    ARG4TY _##ARG4NM;                                                  \
    ARG5TY _##ARG5NM;                                                  \
    ARG6TY _##ARG6NM;                                                  \
    ARG7TY _##ARG7NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_,                    \
        detail::ParamTrait<ARG4TY>::Type ARG4NM##_,                    \
        detail::ParamTrait<ARG5TY>::Type ARG5NM##_,                    \
        detail::ParamTrait<ARG6TY>::Type ARG6NM##_,                    \
        detail::ParamTrait<ARG7TY>::Type ARG7NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)),                             \
          _##ARG4NM(std::move(ARG4NM##_)),                             \
          _##ARG5NM(std::move(ARG5NM##_)),                             \
          _##ARG6NM(std::move(ARG6NM##_)),                             \
          _##ARG7NM(std::move(ARG7NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      ESTreeVisit(V, _##ARG4NM);                                       \
      ESTreeVisit(V, _##ARG5NM);                                       \
      ESTreeVisit(V, _##ARG6NM);                                       \
      ESTreeVisit(V, _##ARG7NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_9_ARGS(                                            \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT,                                                           \
    ARG4TY,                                                            \
    ARG4NM,                                                            \
    ARG4OPT,                                                           \
    ARG5TY,                                                            \
    ARG5NM,                                                            \
    ARG5OPT,                                                           \
    ARG6TY,                                                            \
    ARG6NM,                                                            \
    ARG6OPT,                                                           \
    ARG7TY,                                                            \
    ARG7NM,                                                            \
    ARG7OPT,                                                           \
    ARG8TY,                                                            \
    ARG8NM,                                                            \
    ARG8OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    ARG4TY _##ARG4NM;                                                  \
    ARG5TY _##ARG5NM;                                                  \
    ARG6TY _##ARG6NM;                                                  \
    ARG7TY _##ARG7NM;                                                  \
    ARG8TY _##ARG8NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_,                    \
        detail::ParamTrait<ARG4TY>::Type ARG4NM##_,                    \
        detail::ParamTrait<ARG5TY>::Type ARG5NM##_,                    \
        detail::ParamTrait<ARG6TY>::Type ARG6NM##_,                    \
        detail::ParamTrait<ARG7TY>::Type ARG7NM##_,                    \
        detail::ParamTrait<ARG8TY>::Type ARG8NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)),                             \
          _##ARG4NM(std::move(ARG4NM##_)),                             \
          _##ARG5NM(std::move(ARG5NM##_)),                             \
          _##ARG6NM(std::move(ARG6NM##_)),                             \
          _##ARG7NM(std::move(ARG7NM##_)),                             \
          _##ARG8NM(std::move(ARG8NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      ESTreeVisit(V, _##ARG4NM);                                       \
      ESTreeVisit(V, _##ARG5NM);                                       \
      ESTreeVisit(V, _##ARG6NM);                                       \
      ESTreeVisit(V, _##ARG7NM);                                       \
      ESTreeVisit(V, _##ARG8NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#define ESTREE_NODE_10_ARGS(                                           \
    NAME,                                                              \
    BASE,                                                              \
    ARG0TY,                                                            \
    ARG0NM,                                                            \
    ARG0OPT,                                                           \
    ARG1TY,                                                            \
    ARG1NM,                                                            \
    ARG1OPT,                                                           \
    ARG2TY,                                                            \
    ARG2NM,                                                            \
    ARG2OPT,                                                           \
    ARG3TY,                                                            \
    ARG3NM,                                                            \
    ARG3OPT,                                                           \
    ARG4TY,                                                            \
    ARG4NM,                                                            \
    ARG4OPT,                                                           \
    ARG5TY,                                                            \
    ARG5NM,                                                            \
    ARG5OPT,                                                           \
    ARG6TY,                                                            \
    ARG6NM,                                                            \
    ARG6OPT,                                                           \
    ARG7TY,                                                            \
    ARG7NM,                                                            \
    ARG7OPT,                                                           \
    ARG8TY,                                                            \
    ARG8NM,                                                            \
    ARG8OPT,                                                           \
    ARG9TY,                                                            \
    ARG9NM,                                                            \
    ARG9OPT)                                                           \
  class NAME##Node : public BASE##Node,                                \
                     public detail::DecoratorTrait<NAME##Node>::Type { \
   public:                                                             \
    ARG0TY _##ARG0NM;                                                  \
    ARG1TY _##ARG1NM;                                                  \
    ARG2TY _##ARG2NM;                                                  \
    ARG3TY _##ARG3NM;                                                  \
    ARG4TY _##ARG4NM;                                                  \
    ARG5TY _##ARG5NM;                                                  \
    ARG6TY _##ARG6NM;                                                  \
    ARG7TY _##ARG7NM;                                                  \
    ARG8TY _##ARG8NM;                                                  \
    ARG9TY _##ARG9NM;                                                  \
    explicit NAME##Node(                                               \
        detail::ParamTrait<ARG0TY>::Type ARG0NM##_,                    \
        detail::ParamTrait<ARG1TY>::Type ARG1NM##_,                    \
        detail::ParamTrait<ARG2TY>::Type ARG2NM##_,                    \
        detail::ParamTrait<ARG3TY>::Type ARG3NM##_,                    \
        detail::ParamTrait<ARG4TY>::Type ARG4NM##_,                    \
        detail::ParamTrait<ARG5TY>::Type ARG5NM##_,                    \
        detail::ParamTrait<ARG6TY>::Type ARG6NM##_,                    \
        detail::ParamTrait<ARG7TY>::Type ARG7NM##_,                    \
        detail::ParamTrait<ARG8TY>::Type ARG8NM##_,                    \
        detail::ParamTrait<ARG9TY>::Type ARG9NM##_)                    \
        : BASE##Node(NodeKind::NAME),                                  \
          _##ARG0NM(std::move(ARG0NM##_)),                             \
          _##ARG1NM(std::move(ARG1NM##_)),                             \
          _##ARG2NM(std::move(ARG2NM##_)),                             \
          _##ARG3NM(std::move(ARG3NM##_)),                             \
          _##ARG4NM(std::move(ARG4NM##_)),                             \
          _##ARG5NM(std::move(ARG5NM##_)),                             \
          _##ARG6NM(std::move(ARG6NM##_)),                             \
          _##ARG7NM(std::move(ARG7NM##_)),                             \
          _##ARG8NM(std::move(ARG8NM##_)),                             \
          _##ARG9NM(std::move(ARG9NM##_)) {}                           \
    template <class Visitor>                                           \
    void visit(Visitor &V) {                                           \
      if (!V.shouldVisit(this)) {                                      \
        return;                                                        \
      }                                                                \
      V.enter(this);                                                   \
      ESTreeVisit(V, _##ARG0NM);                                       \
      ESTreeVisit(V, _##ARG1NM);                                       \
      ESTreeVisit(V, _##ARG2NM);                                       \
      ESTreeVisit(V, _##ARG3NM);                                       \
      ESTreeVisit(V, _##ARG4NM);                                       \
      ESTreeVisit(V, _##ARG5NM);                                       \
      ESTreeVisit(V, _##ARG6NM);                                       \
      ESTreeVisit(V, _##ARG7NM);                                       \
      ESTreeVisit(V, _##ARG8NM);                                       \
      ESTreeVisit(V, _##ARG9NM);                                       \
      V.leave(this);                                                   \
    }                                                                  \
                                                                       \
    static bool classof(const Node *V) {                               \
      return V->getKind() == NodeKind::NAME;                           \
    }                                                                  \
  };

#include "ESTree.def"

// Visit nodes.
template <class Visitor>
void ESTreeVisit(Visitor &V, NodePtr Node) {
  if (!Node) {
    return;
  }

  switch (Node->getKind()) {
    default:
      llvm_unreachable("invalid node kind");

#define ESTREE_NODE_0_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_1_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_2_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_3_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_4_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_5_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_6_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_7_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_8_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_9_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return cast<NAME##Node>(Node)->visit(V);
#define ESTREE_NODE_10_ARGS(NAME, ...) \
  case NodeKind::NAME:                 \
    return cast<NAME##Node>(Node)->visit(V);

#include "ESTree.def"
  }
}

/// Automatically get the specified decoration type from an ESTree node.
template <typename Decoration>
class GetDecorationHelper {
 public:
  static Decoration *get(Node *n) {
    switch (n->getKind()) {
#define ESTREE_NODE_0_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_1_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_2_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_3_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_4_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_5_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_6_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_7_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_8_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_9_ARGS(NAME, ...) \
  case NodeKind::NAME:                \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_NODE_10_ARGS(NAME, ...) \
  case NodeKind::NAME:                 \
    return helper(llvh::cast<NAME##Node>(n));
#define ESTREE_FIRST(NAME, ...)   \
  case NodeKind::_##NAME##_First: \
    return nullptr;
#define ESTREE_LAST(NAME)        \
  case NodeKind::_##NAME##_Last: \
    return nullptr;
#include "hermes/AST/ESTree.def"
    }
    llvm_unreachable("invalid node kind");
  }

 private:
  static Decoration *helper(Decoration *d) {
    return d;
  }
  static constexpr Decoration *helper(void *) {
    return nullptr;
  }
};

/// Return the decoration with the specified type, if it is attached to the
/// node, or nullptr.
template <typename Decoration>
Decoration *getDecoration(Node *n) {
  return GetDecorationHelper<Decoration>::get(n);
}

/// Return a reference to the parameter list of a FunctionLikeNode.
NodeList &getParams(FunctionLikeNode *node);

/// Return a reference to the type parameter list of a FunctionLikeNode,
/// nullptr if it doesn't exist.
Node *getTypeParameters(FunctionLikeNode *node);

/// If the body of the function-like node is a block statement, return it,
/// otherwise return nullptr.
/// ProgramNode doesn't have a block statement body, as well as some arrow
/// functions.
BlockStatementNode *getBlockStatement(FunctionLikeNode *node);

/// \return the name of the function.
Node *getIdentifier(FunctionLikeNode *node);

/// \return the return type of the function.
Node *getReturnType(FunctionLikeNode *node);

/// \return the object of the member expression node.
Node *getObject(MemberExpressionLikeNode *node);

/// \return the property of the member expression node.
Node *getProperty(MemberExpressionLikeNode *node);

/// \return whether the member expression node is computed.
NodeBoolean getComputed(MemberExpressionLikeNode *node);

/// \return the type annotation of a destructuring pattern node
/// (ObjectPatternNode or ArrayPatternNode), or nullptr if none or if \p node
/// is not a pattern node.
Node *getPatternTypeAnnotation(Node *node);

/// \return the callee of the call.
Node *getCallee(CallExpressionLikeNode *node);

/// \return the arguments list of the call.
NodeList &getArguments(CallExpressionLikeNode *node);

/// \return true when \p node has simple params, i.e. no destructuring and no
/// initializers.
bool hasSimpleParams(FunctionLikeNode *node);

/// \return true when \p node is a generator function.
bool isGenerator(FunctionLikeNode *node);

/// \return true when \p node is an async function.
bool isAsync(FunctionLikeNode *node);

/// \return the super class node of \p node.
Node *&getSuperClass(ClassLikeNode *node);

/// \return the IdentifierNode of \p node. Can be null.
IdentifierNode *getClassID(ClassLikeNode *node);

/// \return the body node of \p node.
ClassBodyNode *getClassBody(ClassLikeNode *node);

/// \return the body node of \p node.
ESTree::NodeList &getDecorators(ClassLikeNode *node);

/// Extract the IdentifierNode from a property key node.
/// \p node must be an IdentifierNode or a PrivateNameNode.
IdentifierNode *getPropertyIdentifier(Node *node);

/// Allow using \p NodeKind in \p llvh::DenseMaps.
struct NodeKindInfo : llvh::DenseMapInfo<NodeKind> {
  static inline NodeKind getEmptyKey() {
    return (NodeKind)(-1);
  }
  static inline NodeKind getTombstoneKey() {
    return (NodeKind)(-2);
  }
  static inline bool isEqual(const NodeKind &a, const NodeKind &b) {
    return a == b;
  }
  static unsigned getHashValue(const NodeKind &Val) {
    return (unsigned)Val;
  }
};

using NodeKindSet = llvh::DenseSet<ESTree::NodeKind, NodeKindInfo>;

/// An arbitrary limit to nested assignments. We handle them non-recursively, so
/// this can be very large, but we don't want to let it consume all our memory.
constexpr unsigned MAX_NESTED_ASSIGNMENTS = 30000;

/// An arbitrary limit to nested "+/-" binary expressions. We handle them
/// non-recursively, so this can be very large, but we don't want to let it
/// consume all our memory.
constexpr unsigned MAX_NESTED_BINARY = 30000;

/// Check if an AST node is of the specified type and its `_operator`
/// attribute is within the set of allowed operators.
template <class N>
static N *checkExprOperator(
    ESTree::Node *e,
    llvh::ArrayRef<llvh::StringRef> ops) {
  if (auto *n = llvh::dyn_cast<N>(e)) {
    if (std::find(ops.begin(), ops.end(), n->_operator->str()) != ops.end())
      return n;
  }
  return nullptr;
}

/// Convert a recursive expression of the form ((a + b) + c) + d) into a list
/// `a, b, c, d`. This description of the list is for exposition purposes, but
/// the actual list contains pointers to each binop node:
///    `list = [(a + b), (list[0] + c), (list[1] + d)`.
/// Note that the list is only three elements long and the first element is
/// accessible through the `_left` pointer of `list[0]`.
///
/// \param ops - the acceptable values for the `_operator` attribute of the
///     expression. Ideally it should contain all operators with the same
///     precedence: ["+", "-"] or ["*", "/", "%"], etc.
template <class N>
static llvh::SmallVector<N *, 1> linearizeLeft(
    N *e,
    llvh::ArrayRef<llvh::StringRef> ops) {
  llvh::SmallVector<N *, 1> vec;

  vec.push_back(e);
  while (auto *left = checkExprOperator<N>(e->_left, ops)) {
    e = left;
    vec.push_back(e);
  }

  std::reverse(vec.begin(), vec.end());
  return vec;
}

/// \return whether something is only imported or exported as a type. Then it
///   doesn't exist when the program runs.
/// \param kind the kind of a declaration or specifier. It can be null.
inline bool isTypeKind(NodeLabel kind) {
  return kind && (kind->str() == "type" || kind->str() == "typeof");
}

/// \return the name that an anonymous function or class gets if it is assigned
///   to \p target, or null if it gets none. A variable in parentheses has no
///   such name (see IsIdentifierRef in the standard).
inline NodeLabel getNameForAssignedFunction(Node *target) {
  auto *id = llvh::dyn_cast<IdentifierNode>(target);
  return id && id->getParens() == 0 ? id->_name : nullptr;
}

/// Convert a recursive expression of the form (a = (b = (c = d))) into a list
/// `a, b, c, d`. This description of the list is for exposition purposes, but
/// the actual list contains pointers to each node:
///    `list = [(a = list[1]), (b = list[2]), (c = d)]`.
/// Note that the list is only three elements long and the last element is
/// accessible through the `_right` pointer of `list[2]`.
///
/// \param ops - the acceptable values for the `_operator` attribute of the
///     expression. Ideally it should contain all operators with the same
///     precedence, but can also be a single operator like ["="], if the caller
///     doesn't want to deal with the complexity.
template <class N>
static llvh::SmallVector<N *, 1> linearizeRight(
    N *e,
    llvh::ArrayRef<llvh::StringRef> ops) {
  llvh::SmallVector<N *, 1> vec;

  vec.push_back(e);
  while (auto *right = checkExprOperator<N>(e->_right, ops)) {
    e = right;
    vec.push_back(e);
  }

  return vec;
}

} // namespace ESTree
} // namespace hermes

#endif
