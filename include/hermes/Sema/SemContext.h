/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_SEMA_SEMCONTEXT_H
#define HERMES_SEMA_SEMCONTEXT_H

#include "hermes/ADT/PersistentScopedMap.h"
#include "hermes/AST/ESTree.h"

#include <deque>

namespace hermes {

class Keywords;

namespace sema {

#ifdef HERMES_ENABLE_DIRECT_BCGEN
/// Maximum loop depth representable in HBC's 2-bit FunctionHeader::loopDepth
/// bitfield. Verified against FUNC_HEADER_FIELDS via static_assert in
/// lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp so SemContext has no HBC
/// dependency.
static constexpr uint8_t kMaxFunctionLoopDepth = 3;
#endif

class Decl;
class LexicalScope;
class FunctionInfo;
class SemContext;

/// Binding between an identifier and its declaration in a scope.
struct Binding {
  Decl *decl = nullptr;
  /// The declaring node. Note that this is nullable.
  ESTree::IdentifierNode *ident = nullptr;

  Binding() = default;
  Binding(Decl *decl, ESTree::IdentifierNode *ident)
      : decl(decl), ident(ident) {}

  bool isValid() const {
    return decl != nullptr;
  }
  void invalidate() {
    decl = nullptr;
    ident = nullptr;
  }
};

/// The scoped binding table mapping from string to binding.
using BindingTableTy = hermes::PersistentScopedMap<UniqueString *, Binding>;
using BindingTableScopeTy =
    hermes::PersistentScopedMapScope<UniqueString *, Binding>;
using BindingTableScopePtrTy =
    hermes::PersistentScopedMapScopePtr<UniqueString *, Binding>;

/// Variable declaration.
class Decl {
 public:
  /// The kind of variable declaration.
  /// Determines scoping, among other things.
  enum class Kind : uint8_t {
    // ==== Let-like declarations ===
    Let,
    Const,
    Class,
    Import,
    /// A catch variable bound with let-like rules (non-ES5).
    /// ES14.0 B.3.4 handles ES5-style catch bindings differently.
    Catch,
    /// Function declaration visible only in its lexical scope.
    ScopedFunction,
    /// A single catch variable declared like this "catch (e)", see
    /// ES10 B.3.5 VariableStatements in Catch Blocks
    ES5Catch,

    // ==== other declarations ===
    /// Name of a function expression, which is visible within the function
    /// but not outside it.
    FunctionExprName,
    /// Name of a class expression, which is visible within the class
    /// but not outside it.
    ClassExprName,
    /// Name of a builtin function for typed mode compilation.
    TypedBuiltin,
    /// The hidden variable holding the object of a `with` statement. It is the
    /// only declaration in the scope of the statement, and is not in the
    /// binding table.
    WithObject,

    // ==== Private name declarations ===
    /// This name defines a field.
    PrivateField,
    /// This name defines a method.
    PrivateMethod,
    /// This name defines only a getter.
    PrivateGetter,
    /// This name defines only a setter.
    PrivateSetter,
    /// This name defines both a getter and setter.
    PrivateGetterSetter,

    // ==== Var-like declarations ===

    /// "var" in function scope.
    Var,
    Parameter,
    /// "var" in global scope.
    GlobalProperty,
    /// Ambient global property,
    /// Used implicitly without corresponding "var" in global scope.
    UndeclaredGlobalProperty,
  };

  /// Certain identifiers must be treated differently by later parts of the
  /// program, e.g. this identifier is specially treated "arguments" or "eval".
  /// Can also store information on a private name decl static level.
  enum class Special : uint8_t {
    NotSpecial,
    Arguments,
    Eval,
    /// Can only be set for a private method or accessor.
    PrivateStatic,
  };

  /// This type describes what kind of constness the decl is.
  enum class Constness {
    /// The decl is never treated as const.
    Never,
    /// The decl is treated as const only when the assignment occurs in strict
    /// mode code.
    StrictModeOnly,
    /// The decl is always treated as const.
    Always
  };

  /// \return true if this declaration kind obeys the TDZ.
  static bool isKindTDZ(Kind kind) {
    return kind <= Kind::Class;
  }

  /// \return true if this kind of declaration is function scope (and can be
  /// re-declared).
  static bool isKindVarLike(Kind kind) {
    return kind >= Kind::Var;
  }
  static bool isKindVarLikeOrScopedFunction(Kind kind) {
    return isKindVarLike(kind) || kind == Kind::ScopedFunction;
  }
  /// \return true if this kind of declaration is lexically scoped (and cannot
  /// be re-declared).
  static bool isKindLetLike(Kind kind) {
    return kind <= Kind::ES5Catch;
  }
  /// \return true if this kind of declaration is a global property.
  static bool isKindGlobal(Kind kind) {
    return kind >= Kind::GlobalProperty;
  }

  /// \return the const level of the given \p kind.
  static Constness getKindConstness(Kind kind) {
    // ES 2025 defines 9.1.1.1.3 CreateImmutableBinding ( N, S ) where N is the
    // name of a binding and S is a 'strict' parameter. A strict binding means
    // that attempting to rebind that name will always result in a TypeError
    // being thrown, whereas a non-strict immutable binding means that a
    // TypeError is only thrown when executing in strict mode. From this
    // defintion, we can split `Decl::Kind`s into three categories: mutable
    // bindings (never 'const'), immutable bindings made with S=true(always
    // 'const'), immutable bindings made with S=false ('const' only in strict
    // mode.)
    switch (kind) {
      // ES 2025 14.2.3
      // 3.a.i. If IsConstantDeclaration of d is true, then
      //   1. Perform ! lexEnv.CreateImmutableBinding(dn, true).
      case Kind::Const:
      // ES 2025 15.7.14
      // 1.a. Perform ! classEnv.CreateImmutableBinding(classBinding, true).
      case Kind::ClassExprName:
      // ES2025 16.2.1.7.3.1
      // 7.b.ii. Perform ! env.CreateImmutableBinding(in.[[LocalName]], true).
      case Kind::Import:
        return Constness::Always;

      // ES2025 15.2.5
      // 5. Perform ! funcEnv.CreateImmutableBinding(name, false).
      case Kind::FunctionExprName:
        return Constness::StrictModeOnly;

      default:
        return Constness::Never;
    }
  }

  /// \return true if this declaration kind is a private name.
  static bool isKindPrivateName(Kind kind) {
    return kind >= Kind::PrivateField && kind <= Kind::PrivateGetterSetter;
  }

  /// Identifier that is declared.
  Identifier const name;
  /// What kind of declaration it is.
  Kind kind;
  /// Whether this is a generic declaration.
  /// The type checker can use this flag to keep track of which declarations are
  /// generic.
  /// SemanticResolver itself doesn't set this flag because it has no
  /// understanding of types.
  bool generic = false;
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// True if this non-global declaration is referenced from a nested function.
  bool captured = false;
#endif
  /// If this is a special declaration, identify which one.
  Special const special;

  /// The lexical scope of the declaration. Could be nullptr for special
  /// declarations, since they are technically unscoped.
  LexicalScope *const scope;

  /// Field used by the consumer of the context.
  void *customData = nullptr;

  Decl(
      Identifier name,
      Kind kind,
      Special special,
      LexicalScope *scope = nullptr)
      : name(name), kind(kind), special(special), scope(scope) {}
  Decl(Identifier name, Kind kind, LexicalScope *scope)
      : Decl(name, kind, Special::NotSpecial, scope) {}
  /// Cloning constructor.
  /// Only invoked during ESTreeClone from cloneDeclIntoScope.
  Decl(Decl *decl, LexicalScope *scope)
      : Decl(decl->name, decl->kind, decl->special, scope) {
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    captured = decl->captured;
#endif
    assert(
        decl->customData == nullptr &&
        "custom data shouldn't be populated during ESTreeClone");
  }
};

/// Lexical scopes within a function.
class LexicalScope {
 public:
  /// The global depth of this scope, where 0 is the root scope (globally).
  uint32_t depth;
  /// The function owning this lexical scope.
  /// May never be null.
  FunctionInfo *const parentFunction{};
  /// The enclosing lexical scope (it could be in another function).
  /// Null if this is the root scope.
  LexicalScope *const parentScope{};
  /// The index in the owning parentFunction's scopes list where this scope
  /// lives. This is set when this scope is inserted into a FunctionInfo. It's
  /// not copied into a cloned LexicalScope in ESTreeClone.
  uint32_t idxInParentFunction;

  /// All declarations made in this scope.
  llvh::SmallVector<Decl *, 2> decls{};

  /// A list of functions that need to be hoisted and materialized before we
  /// can generate the rest of the scope.
  llvh::SmallVector<ESTree::FunctionDeclarationNode *, 2> hoistedFunctions{};

  /// True if this scope or any descendent scopes have a local eval call.
  /// If any descendent uses local eval,
  /// it's impossible to know whether local variables are modified.
  bool localEval = false;

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// True if any declaration in this scope is captured by a nested function,
  /// or if this scope or any descendent scope has a local eval call.
  bool hasCapturedDecl = false;
#endif

  /// The scope in the binding table that this lexical scope is associated with.
  /// This is used to restore the binding table to this point when performing
  /// compilation for an eval.
  BindingTableScopePtrTy bindingTableScope{};

  /// The innermost `with` scope enclosing this scope (possibly itself, possibly
  /// in an enclosing function), or null.
  LexicalScope *innermostWith{nullptr};

  /// Field to be used by any downstream users of LexicalScope.
  void *customData{nullptr};

  /// \return the next `with` scope outside of this one, which must be a `with`
  ///   scope, or null.
  LexicalScope *getOuterWith() const {
    assert(innermostWith == this && "not a with scope");
    return parentScope->innermostWith;
  }

  /// \return the hidden declaration of the object of this `with` scope.
  Decl *getWithObjectDecl() const {
    assert(innermostWith == this && "not a with scope");
    return decls.front();
  }

  /// \param parentFunction must not be null.
  /// \param parentScope may be null.
  LexicalScope(FunctionInfo *parentFunction, LexicalScope *parentScope)
      : depth(parentScope ? parentScope->depth + 1 : 0),
        parentFunction(parentFunction),
        parentScope(parentScope),
        innermostWith(parentScope ? parentScope->innermostWith : nullptr) {
    assert(parentFunction && "lexical scope must be in a function");
  }

  /// Partial cloning constructor.
  /// Does not copy hoistedFunctions, because those contain AST nodes.
  /// Only called during ESTreeClone from prepareClonedScope.
  /// \param scope the scope to clone.
  /// \param parentFunction the parent function for the new scope.
  /// \param parentScope the parent scope for the new scope.
  LexicalScope(
      SemContext &semCtx,
      LexicalScope *scope,
      FunctionInfo *parentFunction,
      LexicalScope *parentScope);
};

// An enum indicating whether a function expression is an arrow function.
enum class FuncIsArrow { Yes, No };

/// Semantic information about functions.
class FunctionInfo {
  /// All lexical scopes in this function.
  /// The first one is the function scope.
  llvh::SmallVector<LexicalScope *, 4> scopes_{};

 public:
  /// The function surrounding this function.
  /// Null if this is the root function.
  FunctionInfo *const parentFunction;
  /// The enclosing lexical scope.
  /// Null if this is the root function.
  LexicalScope *const parentScope;
  /// A list of imports that need to be hoisted and materialized before we
  /// can generate the rest of the function.
  /// Any line of the file may use the imported values.
  llvh::SmallVector<ESTree::ImportDeclarationNode *, 2> imports{};
  /// The implicitly declared "arguments" object.
  /// It is declared only if it is used.
  /// Should be populated by calling \c SemContext::funcArgumentsDecl.
  hermes::OptValue<Decl *> argumentsDecl{llvh::None};
  /// Index of the function scope in the scopes vector.
  /// The index isn't constant in the case of parameter expressions which
  /// introduce new scopes (e.g. for function expression names), so this has to
  /// be stored separately.
  /// Stored as an index to make cloning FunctionInfo easier (we don't have to
  /// make old->new scope associations in ESTreeClone or write any extra logic,
  /// just copy the index).
  /// UINT32_MAX is used until this field is set.
  uint32_t functionBodyScopeIdx = UINT32_MAX;
  /// True if the function is strict mode.
  bool strict;
  /// Custom directives found in this function.
  CustomDirectives customDirectives{};
  /// True if this function is an arrow function.
  bool const arrow;
  /// True if this is an async generator function, whether it was already
  /// transformed to an ordinary function (see AsyncGenerator.cpp) or is still
  /// lazy.
  bool isAsyncGenerator = false;
  /// The possible kinds of constructors.
  enum class ConstructorKind { None, Base, Derived };
  /// The kind of constructor this function is.
  ConstructorKind constructorKind;
  /// False if the parameter list contains any patterns.
  bool simpleParameterList = true;
  /// True if the parameter list contains any expressions.
  /// If there are expressions, then the first scope in the scopes_ list will be
  /// the parameter scope, and the second scope will be the function scope.
  bool hasParameterExpressions = false;

  /// Whether this function references "arguments" identifier.
  bool usesArguments = false;

  /// Whether this function contains arrow functions.
  bool containsArrowFunctions = false;

  /// Whether any contained arrow function uses "arguments", or might use it if
  /// it hasn't been compiled yet. This will be used as a conservative estimate
  /// of whether a non-arrow function needs to eagerly create and capture its
  /// Arguments object.
  /// Before a lazy function is compiled, this is only set if it is an arrow
  /// function, and includes its own uses of "arguments". It stays set when the
  /// arrow function is compiled, but is not used for one.
  bool containsArrowFunctionsUsingArguments = false;

  /// Whether the function might execute the implicit 'undefined' return at the
  /// end.
  /// This is determined conservatively, so there may be some functions that in
  /// reality can't reach the implicit return, but this bool is set to 'true'
  /// anyway.
  bool mayReachImplicitReturn = true;

  /// True if this function came from a program node.
  bool isProgramNode = false;

  /// True if this function came from a static block node.
  bool isStaticBlock = false;

  /// True if this function initializes the instance or static elements of a
  /// class. It contains the initializers of the fields, where "arguments" isn't
  /// allowed, but not the static blocks, which have their own functions.
  bool isElementsInit = false;

  /// True if this function contains any lazily parsed child function (directly
  /// or transitively within the same parse unit).
  bool hasLazyChildren = false;

  /// True if this function, or an arrow function in it that isn't lazy,
  /// references `super`.
  bool usesSuper : 1;

  /// True if `await` can't be a name in the code around this lazy function. An
  /// arrow function can't use it in its parameters either then.
  bool isAwaitReservedOutside : 1;

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// True if this function references `this` or `super`.
  bool usesThis = false;

  /// Maximum loop nesting depth within this function, saturated at
  /// kMaxFunctionLoopDepth before narrowing to uint8_t.
  uint8_t maxLoopDepth = 0;
#endif

  /// The parent binding table scope of this function. Storing the parent of the
  /// code we want to eventually compile for lazy compilation - we're trying to
  /// compile this function itself,
  BindingTableScopePtrTy bindingTableScope;

  /// How many labels have been allocated in this function so far.
  uint32_t numLabels{0};

  /// Allocate a new label and return its index.
  uint32_t allocateLabel() {
    return numLabels++;
  }

  /// The \p isArrowFunctionExpression arg indicates whether the function is
  /// an arrow function.
  FunctionInfo(
      FuncIsArrow isArrowFunctionExpression,
      ConstructorKind consKind,
      FunctionInfo *parentFunction,
      LexicalScope *parentScope,
      bool strict,
      CustomDirectives customDirectives)
      : parentFunction(parentFunction),
        parentScope(parentScope),
        strict(strict),
        customDirectives(customDirectives),
        arrow(isArrowFunctionExpression == FuncIsArrow::Yes),
        constructorKind(consKind),
        usesSuper(false),
        isAwaitReservedOutside(false) {}

  /// Partial cloning constructor.
  /// Called only from ESTreeClone via prepareClonedFunction.
  /// Cannot copy the scopes because we don't know all the new scopes yet,
  /// so ESTreeClone will populate them later.
  /// \param parentFunction the parent function of the new FunctionInfo.
  /// \param parentScope the parent scope of the new FunctionInfo.
  FunctionInfo(
      FunctionInfo *function,
      FunctionInfo *parentFunction,
      LexicalScope *parentScope);

  /// \pre the functionScopeIdx field has been set.
  /// \return the top-level lexical scope of the function body.
  LexicalScope *getFunctionBodyScope() const {
    assert(functionBodyScopeIdx < scopes_.size() && "functionScopeIdx not set");
    return scopes_[functionBodyScopeIdx];
  }

  /// \return the lexical scope which contains the parameter declarations,
  /// which may be the same as the function scope itself.
  /// The scope is guaranteed to contain all Parameter Decls, though it may
  /// contain other Decls as well.
  LexicalScope *getParameterScope() const {
    assert(!scopes_.empty() && "no parameter scope added yet");
    return scopes_[0];
  }

  /// \return the list of scopes declared in this FunctionInfo.
  const llvh::SmallVectorImpl<LexicalScope *> &getScopes() const {
    return scopes_;
  }
  /// Add \p scope to the list of scopes in this FunctionInfo.
  void addScope(LexicalScope *scope) {
    scope->idxInParentFunction = scopes_.size();
    scopes_.push_back(scope);
  }
};

/// Semantic information regarding the program.
/// Storage for FunctionInfo, LexicalScope, and Decl objects.
/// New objects are allocated in a deque and a stable pointer is returned
/// which will point to a valid piece of memory until the SemContext is
/// destroyed.
/// These allocated objects point to each other within the SemContext,
/// so they can be freely passed around so long as the SemContext is alive.
///
/// SemContexts can be placed into a tree structure, where all the SemContext
/// share a single binding table, but store their actual data in their own
/// deques. This allows us to free data used for 'eval' once the corresponding
/// runtime data is freed, because the scopes in the binding table are also
/// refcounted.
class SemContext {
  friend class SemContextDumper;

 public:
  /// Convenient storage of "keyword" identifiers used by various part of the
  /// infrastructure.
  const Keywords &kw;

  /// Construct a SemContext with an optional parent.
  /// If a parent is provided, the binding table will be shared with the parent.
  /// If \parent is non-null, then \p lexScope must also be non-null.
  explicit SemContext(
      Context &astContext,
      const std::shared_ptr<SemContext> &parent = nullptr,
      LexicalScope *lexScope = nullptr);

  ~SemContext();

  /// \p node may be null, in which case the answer is No.
  static FuncIsArrow nodeIsArrow(ESTree::Node *node);

  /// \param parentFunction may be null.
  /// \param parentScope may be null.
  /// \return a new function.
  FunctionInfo *newFunction(
      FuncIsArrow isArrow,
      FunctionInfo::ConstructorKind consKind,
      FunctionInfo *parentFunction,
      LexicalScope *parentScope,
      bool strict,
      CustomDirectives customDirectives);
  /// Clone the function, without the AST nodes inside it.
  /// Used from ESTreeClone prior to cloning the body AST of the function.
  FunctionInfo *prepareClonedFunction(
      FunctionInfo *function,
      FunctionInfo *newParentFunction,
      LexicalScope *newParentScope);
  /// \param parentFunction the function in which to put the scope, nullable.
  /// \param parentScope the parent lexical scope, nullable.
  /// \return a new lexical scope.
  LexicalScope *newScope(
      FunctionInfo *parentFunction,
      LexicalScope *parentScope);
  /// Clone the scope, but the new scope won't have any hoisted functions.
  /// Used from ESTreeClone prior to cloning the body AST of the scope.
  /// Hoisted functions are handled separately.
  LexicalScope *prepareClonedScope(
      LexicalScope *scope,
      FunctionInfo *newParentFunction,
      LexicalScope *newParentScope);
  /// \param scope not nullable.
  /// \return a new declaration in \p scope.
  Decl *newDeclInScope(
      UniqueString *name,
      Decl::Kind kind,
      LexicalScope *scope,
      Decl::Special special = Decl::Special::NotSpecial);
  /// \param scope the new scope to clone into, not nullable.
  /// \return a clone of \p oldDecl which lives in \p scope.
  Decl *cloneDeclIntoScope(Decl *oldDecl, LexicalScope *scope);

  /// \return a new global property.
  Decl *newGlobal(UniqueString *name, Decl::Kind kind);

  /// Assert that the global function and the global scope have been created.
  void assertGlobalFunctionAndScope() {
    assert(!functions_.empty() && "global function has not been created");
    assert(!scopes_.empty() && "global scope has not been created");
  }

  /// \return the global function.
  FunctionInfo *getGlobalFunction() {
    return &root_->functions_.front();
  }
  /// \return the global lexical scope.
  LexicalScope *getGlobalScope() {
    return &root_->scopes_.front();
  }

  /// Returns the nearest non-arrow (non-proper) ancestor of the current
  /// FunctionInfo that is not for an arrow function. This will always exist.
  FunctionInfo *nearestNonArrow(FunctionInfo *info);

  /// Set the binding table global scope.
  void setBindingTableGlobalScope(
      const BindingTableScopePtrTy &bindingTableScope) {
    assert(
        root_ == this &&
        "cannot set binding table global scope in child SemContext, "
        "must be set from root");
    bindingTableGlobalScope_ = bindingTableScope;
  }

  /// \return the binding table global scope.
  const BindingTableScopePtrTy &getBindingTableGlobalScope() const {
    return root_->bindingTableGlobalScope_;
  }

  /// Create or retrieve the arguments declaration in \p func.
  /// If `func` is an arrow function, find the closest ancestor that
  /// is not an arrow function and use that function's `arguments`. If we end
  /// up looking for `arguments` in global scope, an ambient declaration is
  /// created and returned.
  /// \p name the object doesn't have access to the AST node, so the
  ///   "arguments" string has to be passed in.
  /// \return the special arguments declaration in the specified function.
  Decl *funcArgumentsDecl(FunctionInfo *func, UniqueString *argumentsName);

  /// \return the declaration in which this identifier participates.
  /// `nullptr` if no resolution has been recorded.
  Decl *getDeclarationDecl(ESTree::IdentifierNode *node);

  /// \return the declaration to which the identifier has been resolved,
  /// `nullptr` if no resolution has been recorded.
  Decl *getExpressionDecl(ESTree::IdentifierNode *node) {
    using ID = ESTree::IdentifierDecoration;
    return (node->declState_ & ID::BitHaveExpr) ? (Decl *)node->decl_ : nullptr;
  }

  /// Set the "expression decl" of the specified identifier node.
  /// If \p decl is null, do nothing. The identifier must not have an
  /// "expression decl" yet in that case.
  void setExpressionDecl(ESTree::IdentifierNode *node, Decl *decl);

  /// Set the "declaration decl" of the specified identifier node.
  void setDeclarationDecl(ESTree::IdentifierNode *node, Decl *decl);

  /// Set the declaration in the block for the identifier of a promoted
  /// function. Its "declaration decl" is the one in the scope of the function.
  void setPromotedDecl(ESTree::IdentifierNode *node, Decl *decl) {
    promotedFunctionDecls_[node] = decl;
  }

  /// \return the declaration in the block if the identifier is that of a
  /// promoted function, else nullptr.
  Decl *getPromotedDecl(ESTree::IdentifierNode *node) {
    if (auto it = promotedFunctionDecls_.find(node);
        it != promotedFunctionDecls_.end()) {
      return it->second;
    }
    return nullptr;
  }

  /// Clears all promoted declarations.
  void clearPromotedDecls() {
    promotedFunctionDecls_.clear();
  }

  /// Set the "declaration decl" and the "expression decl" of the identifier
  /// node to the same value.
  void setBothDecl(ESTree::IdentifierNode *node, Decl *decl) {
    setExpressionDecl(node, decl);
    setDeclarationDecl(node, decl);
  }

  /// \return the constructor of a class, if it has one, else nullptr.
  ESTree::MethodDefinitionNode *getConstructor(ESTree::ClassLikeNode *node);

  BindingTableTy &getBindingTable() {
    return root_->bindingTable_;
  }
  const BindingTableTy &getBindingTable() const {
    return root_->bindingTable_;
  }

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// \return the parent SemContext, or nullptr if this is the root SemContext.
  SemContext *getParent() const {
    return parent_.get();
  }
#endif

  LexicalScope *getParentLexicalScope() {
    return parentLexScope_;
  }

  /// This is an opaque data blob that SemContext will own, but never use. This
  /// is useful for IRGen to put information that it needs across lazy
  /// compilation invocations. Conceptually this could be modeled as a
  /// unique_ptr since SemContext owns this. But, given that we don't want to
  /// know the type of the underlying data, it's better to use a shared_ptr.
  /// Then we remain ignorant of the type but still call the correct deleter
  /// function.
  std::shared_ptr<void> customData1;

  /// This is an opaque data blob that SemContext will own, but never use. This
  /// is used to implement caching for fetching information from
  /// `LexicalScope`s.
  std::shared_ptr<void> customData2;

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// \return the opaque DirectScopeTable owned by this SemContext, or nullptr.
  const std::shared_ptr<void> &getDirectScopeTable() const {
    return directScopeTable_;
  }

  /// Set the opaque DirectScopeTable owned by this SemContext.
  void setDirectScopeTable(std::shared_ptr<void> table) {
    directScopeTable_ = std::move(table);
  }
#endif

 private:
  /// The parent SemContext of this SemContext.
  /// If null, this SemContext has no parent.
  /// Use shared_ptr because these will form a tree, and the parent can be freed
  /// when it has no users and no children.
  std::shared_ptr<SemContext> parent_;

  /// The parent LexicalScope of this SemContext.
  /// If null, this SemContext has no parent.
  LexicalScope *parentLexScope_;

  /// Non-owning pointer to the root SemContext,
  /// used for efficiently finding the global scope/global function.
  /// If this SemContext is the root, it points to itself.
  /// If this SemContext has a parent, it points to another SemContext.
  SemContext *root_;

  /// The currently lexically visible names.
  /// Only lives in the root SemContext.
  /// All other SemContexts will have empty binding tables,
  /// and will read the binding table from the root.
  BindingTableTy bindingTable_{};

  /// Global binding table scope.
  /// This is only set in a root SemContext.
  /// Any child SemContexts must read it from the root.
  BindingTableScopePtrTy bindingTableGlobalScope_{};

  /// Storage for all functions.
  std::deque<FunctionInfo> functions_{};

  /// Storage for all lexical scopes.
  std::deque<LexicalScope> scopes_{};

  /// Storage for all variable declarations.
  std::deque<Decl> decls_{};

  /// This side table is used to associate a "declaration decl" with an
  /// ESTree::IdentifierNode, when the "declaration decl" and the
  /// "expression decl" are both set and are not the same value.
  llvh::DenseMap<ESTree::IdentifierNode *, Decl *>
      sideIdentifierDeclarationDecl_{};

  /// This side table is used to associate a "declaration decl" with an
  /// ESTree::IdentifierNode in scenarios where a scoped function
  /// is promoted to the global scope.
  /// In promotedFunctionDecls_ we store the scoped declaration, while in
  /// sideIdentifierDeclarationDecl_ the global-like declaration
  llvh::DenseMap<ESTree::IdentifierNode *, Decl *> promotedFunctionDecls_{};

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  /// Opaque DirectScopeTable owned by this SemContext. MUST remain the VERY
  /// LAST member of SemContext so ~DirectScopeTable() runs before decls_,
  /// scopes_, functions_, and parent_ are destroyed.
  std::shared_ptr<void> directScopeTable_{};
#endif
};

class SemContextDumper {
 public:
  using AnnotateDeclFunc =
      std::function<void(llvh::raw_ostream &, const Decl *)>;

 public:
  explicit SemContextDumper() {}
  template <typename F>
  explicit SemContextDumper(F f) : annotateDecl_(f) {}

  /// Print the SemContext starting from \p rootFunc if provided, otherwise
  /// starting from the first function in \p semCtx.
  void printSemContext(
      llvh::raw_ostream &os,
      const SemContext &semCtx,
      const FunctionInfo *rootFunc = nullptr);

  void printFunction(
      llvh::raw_ostream &os,
      const FunctionInfo &f,
      unsigned level = 0);

  void
  printScope(llvh::raw_ostream &os, const LexicalScope *s, unsigned level = 0);

  void printScopeRef(llvh::raw_ostream &os, const LexicalScope *s);

  void printDecl(llvh::raw_ostream &os, const Decl *d);

  void
  printDeclRef(llvh::raw_ostream &os, const Decl *d, bool printName = true);

 private:
  /// Optional callback printing a Decl annotation.
  AnnotateDeclFunc annotateDecl_{};

  class PtrNumberingImpl {
    /// The number to be assigned next.
    size_t nextNumber_ = 1;
    /// Map from pointer to a number.
    llvh::DenseMap<const void *, size_t> numbers_{};

   protected:
    /// Find the existing number or allocate a new one for the specified
    /// pointer. \return the consecutive number associated with this
    /// declaration.
    size_t getNumberImpl(const void *ptr);
  };

  template <typename T>
  class Numbering : public PtrNumberingImpl {
   public:
    size_t getNumber(const T *ptr) {
      return getNumberImpl(ptr);
    }
  };

  Numbering<Decl> declNumbers_{};
  Numbering<LexicalScope> scopeNumbers_{};
};

} // namespace sema
} // namespace hermes

#endif
