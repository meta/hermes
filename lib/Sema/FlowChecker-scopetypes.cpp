/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// Implementation for DeclareScopeTypes, along with FlowChecker functions that
/// allow calling into DeclareScopeTypes:
/// declareScopeTypes and resolveGenericTypeAlias.
/// Includes DeclareScopeTypes dependencies:
/// GenericTypeInstantiation.
///
/// Type aliases combined with unions create a **dramatic complication**, since
/// they can be mutually self recursive. We need to declare types in stages,
/// first the "direct" ones, then resolve the aliases, unions, and generics.
///
/// 1. Iterate all scope types. Forward-declare all declared types as Type *.
/// 2. Resolve the aliases, checking for self-references.
/// 3. Complete all forward declared types. They can now refer to the newly
/// declared local types.
/// 4. Run a post-processing validation pass over the resolved
/// types to catch errors that are hard to detect during resolution. For
/// example, verifies that any function-type rest parameter has type
/// Array, since the element type isn't known until all forward-declared
/// types have been completed.
///
/// Generic type aliases are registered along with the other generics,
/// but they don't require an AST node to be cloned during specialization
/// (IRGen isn't going to look at it) so their specializations are just the
/// resolved \c Type *.
//===----------------------------------------------------------------------===//

#include "FlowChecker.h"

#include "hermes/AST/ASTUtils.h"

#include "llvh/ADT/MapVector.h"
#include "llvh/ADT/ScopeExit.h"
#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/Support/SaveAndRestore.h"

#include <deque>

#if HERMES_PARSE_FLOW
#define DEBUG_TYPE "FlowChecker"

namespace hermes {
namespace flow {

/// Forward declaration information for generic type instantiations in
/// aliases.
class FlowChecker::GenericTypeInstantiation {
 public:
  /// The generic TypeDecl.
  TypeDecl *typeDecl;
  /// The type annotation node. This is either a GenericTypeAnnotationNode
  /// (for explicit generic syntax like Array<T>) or an
  /// ArrayTypeAnnotationNode (for T[] shorthand syntax).
  ESTree::Node *annotation;
  /// The type arguments provided to the generic type annotation, may contain
  /// incomplete unions or other forward-declared generics.
  llvh::SmallVector<Type *, 2> typeArgTypes{};

  /// If non-null, the specialization for a class type that was resolved for
  /// this generic instantiation.
  /// Used when fixing up generic class instantiations to make sure we keep
  /// using the same one.
  ESTree::Node *classSpecialization = nullptr;

  /// The genericClassDepth_ where the annotation was resolved, e.g. in the
  /// bound of another specialization.
  unsigned depth;

  GenericTypeInstantiation(
      TypeDecl *typeDecl,
      ESTree::Node *annotation,
      unsigned depth)
      : typeDecl(typeDecl), annotation(annotation), depth(depth) {}
};

/// \return the number of types nested in \p info that completion visits
/// through CompleteStep::Nested, in the order in which nestedType() returns
/// them: the elements of a tuple, the fields of an exact object followed by the
/// key and value of its indexer if it has one, and the return type of a typed
/// function followed by its `this` type if it has one and its parameters.
/// \pre \p info is of one of these three kinds. Completion visits the arms of
/// a union in CompleteStep::Arms.
static size_t numNestedTypes(const TypeInfo *info) {
  switch (info->getKind()) {
    case TypeKind::Tuple:
      return llvh::cast<TupleType>(info)->getTypes().size();
    case TypeKind::ExactObject: {
      auto *obj = llvh::cast<ExactObjectType>(info);
      return obj->getFields().size() + (obj->hasIndexer() ? 2 : 0);
    }
    case TypeKind::TypedFunction: {
      auto *fn = llvh::cast<TypedFunctionType>(info);
      return 1 + (fn->getThisParam() ? 1 : 0) + fn->getParams().size();
    }
    default:
      assert(false && "kind is not completed through CompleteStep::Nested");
      return 0;
  }
}

/// \return nested type number \p i of \p info, for \p i less than
/// numNestedTypes(\p info), for completion to visit next. The pointer is
/// returned as stored, null included.
static Type *nestedType(const TypeInfo *info, size_t i) {
  assert(i < numNestedTypes(info) && "nested type index out of range");
  switch (info->getKind()) {
    case TypeKind::Tuple:
      return llvh::cast<TupleType>(info)->getTypes()[i];
    case TypeKind::ExactObject: {
      auto *obj = llvh::cast<ExactObjectType>(info);
      if (i < obj->getFields().size())
        return obj->getFields()[i].type;
      return i == obj->getFields().size() ? obj->getIndexer()->keyType
                                          : obj->getIndexer()->valueType;
    }
    case TypeKind::TypedFunction: {
      auto *fn = llvh::cast<TypedFunctionType>(info);
      if (i == 0)
        return fn->getReturnType();
      const size_t numLeading = 1 + (fn->getThisParam() ? 1 : 0);
      if (i < numLeading)
        return fn->getThisParam();
      return fn->getParams()[i - numLeading].type;
    }
    default:
      llvm_unreachable("kind has no nested types");
  }
}

class FlowChecker::DeclareScopeTypes {
  /// Surrounding class.
  FlowChecker &outer;
  /// The current lexical scope.
  sema::LexicalScope *const scope;
  /// The current lexical scope.
  /// Only used when registering newly discovered generics,
  /// nullptr when DeclareScopeTypes is called to resolve a generic type alias.
  ESTree::Node *const scopeNode;
  /// Type aliases declared in this scope.
  llvh::SmallVector<Type *, 4> localTypeAliases{};
  /// Mapping from the LHS to the RHS type of a Type alias.
  /// e.g. type A = B;
  /// maps from the Type representing 'A' to the type representing 'B'.
  /// Used for populating the LHS after resolving the RHS with
  /// resolveTypeAnnotation.
  /// MapVector makes cycle diagnostics deterministic.
  llvh::MapVector<Type *, Type *> typeAliasResolutions{};
  /// Keep track of the generic instantiations created during type alias
  /// resolution, because they need to know the TypeInfo for the type aliases
  /// to decide whether to make a new specialization.
  llvh::MapVector<Type *, FlowChecker::GenericTypeInstantiation>
      forwardGenericInstantiations{};
  /// Maximum nesting of uncached generic type alias expansions.
  static constexpr unsigned kMaxAliasExpansionDepth = 100;
  /// Current nesting of uncached generic type alias expansions.
  unsigned aliasExpansionDepth = 0;
  /// Set once kMaxAliasExpansionDepth is exceeded. Later uncached expansions
  /// fail immediately, since sibling expansions would otherwise each run to
  /// the limit and take exponential time.
  bool aliasExpansionLimitHit = false;
  /// Expansions of generic type aliases whose type arguments were not yet
  /// resolved, keyed by the alias and the argument Types. These can't use the
  /// specialization cache, which is keyed by TypeInfo, but substituting the
  /// same Types always produces the same result.
  llvh::DenseMap<
      std::pair<ESTree::TypeAliasNode *, llvh::ArrayRef<Type *>>,
      Type *>
      unresolvedAliasExpansions{};
  /// Storage for the argument arrays referenced by unresolvedAliasExpansions.
  /// std::deque keeps them from moving.
  std::deque<llvh::SmallVector<Type *, 2>> unresolvedAliasExpansionArgs{};
  /// A temporary class installed by beginForwardGeneric.
  struct TempClass {
    /// Forward generic class instantiations specialized with it as a type
    /// argument. Only top-level arguments are tracked: union, tuple and object
    /// keys compare through Type::info, so they follow the replacement.
    llvh::SmallVector<Type *, 1> users{};
    /// The class that replaced it, null until replaced. Alias copies keep the
    /// temporary class until syncForwardGenericClassAliasCopies.
    TypeInfo *finalClass = nullptr;
  };
  /// Temporary classes installed by beginForwardGeneric.
  llvh::DenseMap<TypeInfo *, TempClass> tempClasses{};
  /// Keep track of all forward declarations of classes, so they can be
  /// completed.
  llvh::SmallVector<Type *, 4> forwardClassDecls{};
  /// Keep track of all union types, so they can be canonicalized.
  llvh::SmallSetVector<Type *, 4> forwardUnions{};

  /// The steps of a frame of completeForwardType. A step that pushes a frame
  /// for a nested type first sets the step at which the pushing frame resumes
  /// once the pushed frame is gone.
  enum class CompleteStep : uint8_t {
    /// Follow an alias of a forward generic class to its source, or put the
    /// type on the path, and choose how to complete it.
    Begin,
    /// The forward generic class source of the alias is complete.
    AliasSourceDone,
    /// The target of the alias of an unresolved generic is complete.
    GenericAliasTargetDone,
    /// Complete the type arguments of the forward generic, one per visit.
    GenericArgs,
    /// The expansion of the generic type alias is complete.
    GenericExpansionDone,
    /// The completion of the forward generic is over.
    GenericDone,
    /// Continue through the structure of the type's current TypeInfo.
    Dispatch,
    /// Complete the arms copied to completeArms, one per visit.
    Arms,
    /// The arms of the union are complete: canonicalize it if possible.
    UnionArmsDone,
    /// Complete the nested types of a tuple, exact object or typed function,
    /// one per visit.
    Nested,
    /// Take the type off the path and pop the frame.
    Finish,
  };

  /// The value of CompleteFrame::low when no edge reached a type on the path.
  /// No visit is numbered with it.
  static constexpr uint64_t kNoVisit = UINT64_MAX;

  /// A frame of completeForwardType: one visit of a type, with the state it
  /// keeps across the visits of nested types.
  struct CompleteFrame {
    /// The type being completed.
    Type *type;
    /// The forward generic class source of the alias, for AliasSourceDone
    /// and settleVisit; null if Begin found none.
    Type *source = nullptr;
    /// The TypeInfo whose nested types Nested completes, read at Dispatch.
    TypeInfo *info = nullptr;
    /// The index in completeArms of the first arm that Arms completes.
    uint32_t armsBegin = 0;
    /// The index of the next arm, type argument or nested type to complete.
    uint32_t next = 0;
    /// The step to run when the frame is next at the top of the stack.
    CompleteStep step = CompleteStep::Begin;
    /// The step that follows Arms.
    CompleteStep afterArms = CompleteStep::Finish;
    /// Whether the type was inserted into completeVisited.
    bool inVisited = false;
    /// Whether the forward generic is a generic class, not a type alias.
    bool isGenericClass = false;
    /// Whether all the type arguments of the forward generic have a concrete
    /// TypeInfo.
    bool argsResolved = true;
    /// Whether the frame incremented aliasExpansionDepth.
    bool expanding = false;
    /// Whether the visit found its type on the path.
    bool foundOnPath = false;
    /// Whether the visit found its type settled and returned at once.
    bool foundSettled = false;
    /// Whether every visit below the frame was clean, see settleVisit.
    bool clean = true;
    /// The value of epoch when the frame began.
    uint64_t epochAtBegin = 0;
    /// The visit number of the frame, from nextVisit.
    uint64_t num = 0;
    /// The smallest visit number that this visit or a visit below it reached
    /// through an edge to a type on the path, or kNoVisit if none did.
    uint64_t low = kNoVisit;
    /// The size of pendingSettle when the frame began: the entries from here
    /// on were left by visits below the frame.
    size_t pendingBegin = 0;
  };
  /// The frames of completeForwardType, innermost last.
  llvh::SmallVector<CompleteFrame, 8> completeFrames{};
  /// The path of completeForwardType: the types of the frames that inserted
  /// them, outermost first. isOnPath tells whether a type is on it.
  llvh::SmallVector<Type *, 8> completeVisited{};
  /// Copies of the union arms that frames complete in Arms, since a nested
  /// frame may canonicalize a union in place. The arms of a frame follow those
  /// of the frames below it.
  llvh::SmallVector<Type *, 8> completeArms{};
  /// Copies of the instantiations of the frames completing a forward generic,
  /// innermost last, since nested frames may add to
  /// forwardGenericInstantiations and move its elements.
  llvh::SmallVector<FlowChecker::GenericTypeInstantiation, 2>
      completeGenerics{};
  /// The number of events of completeForwardType so far: the steps of the
  /// walk that write state a visit reads, see completeForwardType.
  uint64_t epoch = 0;
  /// The visit number of the next frame of completeForwardType to begin.
  /// Visits are numbered in the order they begin, and a number is never
  /// reused.
  uint64_t nextVisit = 0;
  /// For each type that a frame of the current completeForwardType inserted
  /// into the path, the visit number of that frame while the type is on the
  /// path, and kNoVisit after it left. Leaving the entries until the end of
  /// completeForwardType avoids a tombstone per visit.
  llvh::DenseMap<Type *, uint64_t> pathVisit{};
  /// Types whose completion is over, valid while epoch equals settledEpoch:
  /// a visit of one returns at once. Accessed through isSettled and settle;
  /// settle empties it first when epoch has moved.
  llvh::DenseSet<Type *> settledTypes{};
  /// The value of epoch when settledTypes was last emptied.
  uint64_t settledEpoch = 0;
  /// Types whose visits were clean but reached a type on the path above them,
  /// waiting to settle with the region of a frame further up, like the stack
  /// of Tarjan's algorithm, each with the lowest visit number that its visits
  /// reached through edges to types on the path. The entries left by the
  /// visits below a frame follow its CompleteFrame::pendingBegin.
  llvh::MapVector<Type *, uint64_t> pendingSettle{};

  /// A union annotation, to be checked by FlowChecker::checkWrittenUnion()
  /// once its arms are resolved.
  struct WrittenUnion {
    /// The annotation.
    ESTree::UnionTypeAnnotationNode *node;
    /// The types of its parts. The union in forwardUnions loses them when it is
    /// canonicalized.
    llvh::SmallVector<Type *, 4> arms;
    /// The scope of the binding table in which the annotation was resolved.
    TypeBindingTableScopePtrTy scope;
  };
  /// All union annotations resolved in this scope.
  llvh::SmallVector<WrittenUnion, 2> writtenUnions{};

  /// Function types with rest params, to validate rest type is Array<T>
  /// after generic resolution.
  llvh::SmallVector<Type *, 2> funcTypesWithRest{};

  /// Generic bound checks to validate after generic class resolution.
  llvh::SmallVector<FlowChecker::GenericBoundCheck, 4>
      deferredGenericBoundChecks{};

  /// The generic specializations to be parsed after the class body is parsed.
  /// These have to be deferred here instead of in DeclareScopeTypes because
  /// we have to not defer parsing the superClass, e.g.
  std::vector<FlowChecker::DeferredGenericClass> deferredParseGenerics{};

 public:
  DeclareScopeTypes(
      FlowChecker &outer,
      const sema::ScopeDecls &decls,
      sema::LexicalScope *scope,
      ESTree::Node *scopeNode)
      : outer(outer), scope(scope), scopeNode(scopeNode) {
    LLVM_DEBUG(llvh::dbgs() << "Declaring scope types\n");
    llvh::SaveAndRestore savedDeferredGenerics{
        outer.deferredParseGenerics_, &deferredParseGenerics};
    // Generic bounds may reference classes owned by another resolver, so
    // prefer an existing queue if it already exists. If it doesn't exist, use
    // the newly created queue in DeclareScopeTypes.
    // NOTE: In practice the outer will be nullptr in this case, but this is
    // defensive and mirrors the resolveGenericTypeAlias case.
    llvh::SaveAndRestore<
        llvh::SmallVectorImpl<FlowChecker::GenericBoundCheck> *>
        savedBoundChecks{
            outer.deferredGenericBoundChecks_,
            outer.deferredGenericBoundChecks_
                ? outer.deferredGenericBoundChecks_
                : &deferredGenericBoundChecks};

    if (!createForwardDeclarations(decls))
      return;
    if (!resolveAllAliases())
      return;
    if (!completeForwardDeclarations())
      return;
    parseDeferredGenericClasses();
    validateTypes();
  }

  /// Run DeclareScopeTypes starting from a single generic type annotation.
  /// \return the resolved type for the generic type alias specialization.
  static Type *resolveGenericTypeAlias(
      FlowChecker &outer,
      ESTree::GenericTypeAnnotationNode *gta,
      TypeDecl *typeDecl) {
    LLVM_DEBUG(llvh::dbgs() << "Resolving generic type alias\n");
    DeclareScopeTypes declareScopeTypes(outer, typeDecl->scope);
    llvh::SaveAndRestore savedDeferredGenerics{
        outer.deferredParseGenerics_, &declareScopeTypes.deferredParseGenerics};
    // Generic bounds may reference classes owned by another resolver, so
    // prefer an existing queue if it already exists. If it doesn't exist, use
    // the newly created queue in DeclareScopeTypes.
    llvh::SaveAndRestore<
        llvh::SmallVectorImpl<FlowChecker::GenericBoundCheck> *>
        savedBoundChecks{
            outer.deferredGenericBoundChecks_,
            outer.deferredGenericBoundChecks_
                ? outer.deferredGenericBoundChecks_
                : &declareScopeTypes.deferredGenericBoundChecks};
    llvh::SmallDenseSet<ESTree::TypeAliasNode *> visited{};
    // Don't call createForwardDeclarations, because we're directly calling
    // resolveTypeAnnotation and we don't have a list of decls.
    Type *type = declareScopeTypes.resolveTypeAnnotation(gta, visited, 0);
    if (!declareScopeTypes.completeForwardDeclarations())
      return outer.flowContext_.getAny();
    declareScopeTypes.parseDeferredGenericClasses();
    declareScopeTypes.validateTypes();
    return type;
  }

 private:
  // Create an empty DeclareScopeTypes, used for resolveGenericTypeAlias.
  DeclareScopeTypes(FlowChecker &outer, sema::LexicalScope *scope)
      : outer(outer), scope(scope), scopeNode(nullptr) {}

  // Check if a type declaration with the specified name exists in the current
  // scope. If it exists, generate an error and return true.
  // \return true if this is a redeclaration (i.e. it is an error).
  bool isRedeclaration(ESTree::IdentifierNode *id) const {
    UniqueString *name = id->_name;
    TypeDecl *typeDecl = outer.bindingTable_.findInCurrentScope(name);
    if (!typeDecl)
      return false;

    outer.sm_.error(
        id->getStartLoc(),
        "ft: type " + name->str() + " already declared in this scope");
    if (typeDecl->astNode && typeDecl->astNode->getSourceRange().isValid()) {
      outer.sm_.note(
          typeDecl->astNode->getSourceRange(),
          "ft: previous declaration of " + name->str());
    }
    return true;
  };

  /// \return the parent of the generic (based on the scopeNode),
  ///   in which to insert new generic specializations.
  ESTree::Node *getGenericParentNode() const {
    assert(scopeNode && "no scope node found");
    if (llvh::isa<ESTree::ProgramNode>(scopeNode)) {
      return scopeNode;
    }
    if (auto *funcNode = llvh::dyn_cast<ESTree::FunctionLikeNode>(scopeNode)) {
      return ESTree::getBlockStatement(funcNode);
    }
    return scopeNode;
  }

  /// Forward declare all classes and record all aliases for later processing.
  /// \return false on error.
  bool createForwardDeclarations(const sema::ScopeDecls &decls) {
    bool result = true;
    for (ESTree::Node *declNode : decls) {
      if (llvh::isa<ESTree::VariableDeclarationNode>(declNode) ||
          llvh::isa<ESTree::ImportDeclarationNode>(declNode) ||
          llvh::isa<ESTree::CatchClauseNode>(declNode) ||
          llvh::isa<ESTree::FunctionDeclarationNode>(declNode)) {
        continue;
      }
      if (auto *classNode =
              llvh::dyn_cast<ESTree::ClassDeclarationNode>(declNode)) {
        // Class declaration.
        //
        auto *id = llvh::cast<ESTree::IdentifierNode>(classNode->_id);
        if (isRedeclaration(id)) {
          result = false;
          continue;
        }

        sema::Decl *decl = outer.getDecl(id);
        decl->generic = classNode->_typeParameters != nullptr;

        if (decl->generic) {
          // Avoid visiting the body of the class until we have an instance.
          auto [entry, _] = outer.bindingTable_.try_emplace(
              id->_name, TypeDecl(nullptr, scope, declNode, decl));

          outer.registerGeneric(
              decl,
              classNode,
              getGenericParentNode(),
              outer.bindingTable_.getCurrentScope());
          if (hermes::findDecorator(
                  classNode->_decorators,
                  {outer.kw_.identHermes, outer.kw_.identArray})) {
            outer.arrayTypeDecl_ = &entry->second;
            outer.flowContext_.setArrayGenericClassDecl(decl);
          }
          continue;
        }

        Type *newType = outer.flowContext_.createType(
            outer.flowContext_.createClass(
                Identifier::getFromPointer(id->_name)),
            classNode);
        forwardClassDecls.push_back(newType);

        outer.bindingTable_.try_emplace(
            id->_name, TypeDecl(newType, scope, declNode));

        bool success = outer.recordDecl(
            decl,
            outer.flowContext_.createType(
                outer.flowContext_.createClassConstructor(newType), classNode),
            id,
            classNode);
        assert(success && "class constructor unexpectedly re-declared");
        (void)success;
      } else if (
          auto *aliasNode = llvh::dyn_cast<ESTree::TypeAliasNode>(declNode)) {
        // Type alias.
        //
        auto *id = llvh::cast<ESTree::IdentifierNode>(aliasNode->_id);
        if (isRedeclaration(id))
          continue;

        // Generic type alias, register it but just move on.
        if (aliasNode->_typeParameters) {
          outer.bindingTable_.try_emplace(
              id->_name, TypeDecl(nullptr, scope, aliasNode));
          outer.registerGenericAlias(
              aliasNode,
              getGenericParentNode(),
              outer.bindingTable_.getCurrentScope());
          continue;
        }

        Type *newType = outer.flowContext_.createType(declNode);
        localTypeAliases.push_back(newType);
        outer.bindingTable_.try_emplace(
            id->_name, TypeDecl(newType, scope, declNode));
      } else {
        outer.sm_.error(
            declNode->getSourceRange(),
            "ft: unsupported type declaration " + declNode->getNodeName());
      }
    }

    return result;
  }

  /// Resolve all recorded aliases. At the end of this all local types should
  /// resolve to something: a primary type, a type in a surrounding scope, a
  /// local forward declared class, or a union of any of these.
  /// \return false on error.
  bool resolveAllAliases() {
    unsigned errorsBefore = outer.sm_.getErrorCount();
    for (Type *localType : localTypeAliases) {
      // Skip already resolved types.
      if (localType->info)
        continue;

      // If it's not resolved already it must be an alias.
      auto *aliasNode = llvh::cast<ESTree::TypeAliasNode>(localType->node);

      // Recursion can occur through generic annotations and name aliases.
      // Keep track of visited aliases to detect it.
      llvh::SmallDenseSet<ESTree::TypeAliasNode *> visited{};
      visited.insert(aliasNode);

      // Copy the resolved TypeInfo to the alias.
      // The alias Type is different than the Type on the right side.
      Type *resolvedType = resolveTypeAnnotation(aliasNode->_right, visited, 0);
      typeAliasResolutions[localType] = resolvedType;
    }

    // Transfer TypeInfo from the resolved Type to the alias Type.
    // This has to be done in a second pass because resolved Types
    // might still have nullptr TypeInfos until the first pass completes.
    for (Type *localType : localTypeAliases) {
      if (!localType->info) {
        populateTypeAlias(localType);
        assert(localType->info && "populateTypeAlias should populate the info");
      }

      // If it's a union, we'll have to resolve it as well.
      // Unions can turn into single types if they only contain 1 unique type.
      if (llvh::isa<UnionType>(localType->info)) {
        forwardUnions.insert(localType);
      }

      // A generic alias is completed through its target instantiation, see
      // completeForwardType.
    }

    return outer.sm_.getErrorCount() == errorsBefore;
  }

  /// Resolve a type annotation in the current scope. This assumes that all
  /// classes have been declared and all directly resolvable aliases have been
  /// resolved. It deals with the remaining cases:
  /// - a "generic" annotation which refers to another type by name. This can
  ///     lead to self-recursion. If the alias is local, it is resolved.
  /// - a primary type
  /// - a constructor type like array, which is forward declared and resolved
  /// - a union of any of the above.
  ///
  /// \param annotation the type annotation to resolve
  /// \param visited the set of visited nodes when resolving "generic"
  ///     annotations. Used to check self-recursion.
  /// \param depth track depth to avoid stack overflow.
  ///
  /// \return the resolved type, "any" on error.
  Type *resolveTypeAnnotation(
      ESTree::Node *annotation,
      llvh::SmallDenseSet<ESTree::TypeAliasNode *> &visited,
      unsigned depth) {
    /// Avoid stack overflow.
    if (++depth >= 32) {
      outer.sm_.error(
          annotation->getSourceRange(), "ft: too deeply nested aliases/unions");
      return outer.flowContext_.getAny();
    }

    /// Generic annotation. This annotation refers to another type by name.
    /// That type may be a constructor type (class, interface) or it could
    /// recursively alias to another generic annotation or a union.
    if (auto *gta =
            llvh::dyn_cast<ESTree::GenericTypeAnnotationNode>(annotation)) {
      auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(gta->_id);

      if (!id) {
        outer.sm_.error(
            gta->getSourceRange(), "ft: unsupported type annotation");
        return outer.flowContext_.getAny();
      }

      // Is it declared anywhere?
      // If so, find its innermost declaration.
      TypeDecl *typeDecl = outer.bindingTable_.find(id->_name);
      if (!typeDecl) {
        // Not declared anywhere!
        outer.sm_.error(
            id->getStartLoc(), "ft: undefined type " + id->_name->str());
        return outer.flowContext_.getAny();
      }

      if (typeDecl->staticTypeParam) {
        outer.sm_.error(
            id->getSourceRange(),
            "ft: class type parameter " + id->_name->str() +
                " cannot be used in a static member");
        return outer.flowContext_.getAny();
      }

      if (typeDecl->type && gta->_typeParameters) {
        outer.reportNotGeneric(gta, id, *typeDecl);
        return outer.flowContext_.getAny();
      }

      if (!typeDecl->type) {
        // Found a generic TypeDecl.
        // Resolve to the generic specialization.
        if (!gta->_typeParameters) {
          outer.sm_.error(
              gta->getSourceRange(),
              llvh::Twine("ft: missing generic arguments for '") +
                  id->_name->str() + "'");
          return outer.flowContext_.getAny();
        }

        // Make a placeholder type to represent the generic type for now.
        // The TypeInfo will be replaced with the concrete Type when we are
        // able to resolve TypeInfo for all type arguments.
        // We don't yet care whether this is a generic class or type alias.
        Type *type = outer.flowContext_.createType(
            outer.flowContext_.getGenericInfo(), annotation);
        GenericTypeInstantiation instantiation{
            typeDecl, gta, outer.genericClassDepth_};

        // Populate the type arg Types.
        ESTree::NodeList &args =
            llvh::cast<ESTree::TypeParameterInstantiationNode>(
                gta->_typeParameters)
                ->_params;

        for (ESTree::Node &node : args)
          instantiation.typeArgTypes.push_back(
              resolveTypeAnnotation(&node, visited, depth));

        // Add the instantiation to the list of forward declarations,
        // so that we can resolve them later.
        forwardGenericInstantiations.insert({type, std::move(instantiation)});
        return type;
      }

      // No need to recurse here because any references to this name will
      // correctly resolve to the forward-declared Type.
      assert(typeDecl->type && "all types are populated at fwd declaration");
      return typeDecl->type;
    }

    /// Union types require resolving every union "arm".
    if (auto *uta =
            llvh::dyn_cast<ESTree::UnionTypeAnnotationNode>(annotation)) {
      llvh::SmallVector<Type *, 4> types{};
      for (ESTree::Node &node : uta->_types)
        types.push_back(resolveTypeAnnotation(&node, visited, depth));
      writtenUnions.push_back(
          {uta, types, outer.bindingTable_.getCurrentScope()});
      // Make a non-canonicalized UnionType to be resolved with the rest of the
      // forwardUnions later.
      Type *result = outer.flowContext_.createType(
          outer.flowContext_.createNonCanonicalizedUnion(std::move(types)),
          annotation);
      forwardUnions.insert(result);
      return result;
    }

    /// A nullable annotation is a simple case of a union.
    if (auto *nta =
            llvh::dyn_cast<ESTree::NullableTypeAnnotationNode>(annotation)) {
      Type *result = outer.flowContext_.createType(
          outer.flowContext_.createNonCanonicalizedUnion({
              outer.flowContext_.getVoid(),
              outer.flowContext_.getNull(),
              resolveTypeAnnotation(nta->_typeAnnotation, visited, depth),
          }),
          annotation);
      forwardUnions.insert(result);
      return result;
    }

    // Array types require resolving the array element.
    // Treat T[] the same as Array<T> — defer specialization via
    // forwardGenericInstantiations so that uncanonicalized union element
    // types are not hashed prematurely.
    if (auto *arr =
            llvh::dyn_cast<ESTree::ArrayTypeAnnotationNode>(annotation)) {
      Type *elementType =
          resolveTypeAnnotation(arr->_elementType, visited, depth);
      if (outer.arrayTypeDecl_) {
        Type *type = outer.flowContext_.createType(
            outer.flowContext_.getGenericInfo(), annotation);
        GenericTypeInstantiation instantiation{
            outer.arrayTypeDecl_, arr, outer.genericClassDepth_};
        instantiation.typeArgTypes.push_back(elementType);
        forwardGenericInstantiations.insert({type, std::move(instantiation)});
        return type;
      }
      // No TypedLib Array class — resolve to any.
      outer.sm_.error(
          annotation->getSourceRange(), "ft: Array type requires TypedLib");
      return outer.flowContext_.createType(
          outer.flowContext_.getAnyInfo(), annotation);
    }

    // Tuple types require resolving the tuple elements.
    if (auto *tuple =
            llvh::dyn_cast<ESTree::TupleTypeAnnotationNode>(annotation)) {
      return outer.processTupleTypeAnnotation(
          tuple, [this, &visited, depth](ESTree::Node *annotation) -> Type * {
            return resolveTypeAnnotation(annotation, visited, depth);
          });
    }

    // Object types require resolving the object fields.
    if (auto *object =
            llvh::dyn_cast<ESTree::ObjectTypeAnnotationNode>(annotation)) {
      return outer.processObjectTypeAnnotation(
          object, [this, &visited, depth](ESTree::Node *annotation) -> Type * {
            return resolveTypeAnnotation(annotation, visited, depth);
          });
    }

    if (auto *func =
            llvh::dyn_cast<ESTree::FunctionTypeAnnotationNode>(annotation)) {
      Type *result = outer.processFunctionTypeAnnotation(
          func, [this, &visited, depth](ESTree::Node *annotation) {
            return resolveTypeAnnotation(annotation, visited, depth);
          });
      if (func->_rest)
        funcTypesWithRest.push_back(result);
      return result;
    }

    // The specified AST node represents a nominal type, so return the type.
    return outer.parseTypeAnnotation(annotation);
  }

  /// Populate the TypeInfo of \p aliasType with its corresponding resolvedType,
  /// based on the information in the typeAliases map.
  /// Detects reference cycles using \p visited, and reports an error and sets
  /// 'any' when a cycle is detected.
  /// Populates TypeInfo for all aliases along an alias chain to avoid
  /// repeating all the lookups.
  /// \post aliasType->info is non-null.
  void populateTypeAlias(Type *aliasType) {
    // An uncanonicalized union may have been collapsed to a single type since
    // it was copied here, so refresh it too.
    if (aliasType->info && !isUnresolved(aliasType))
      return;

    // Recursion can occur through generic annotations and name aliases.
    // Keep track of visited aliases to detect it.
    llvh::SmallSetVector<Type *, 4> visited{};

    // Resolved TypeInfo to assign to all aliases in the chain.
    TypeInfo *resolvedInfo = nullptr;

    Type *curType = aliasType;
    visited.insert(curType);
    while (!resolvedInfo) {
      // Find the resolved type via map lookup.
      auto it = typeAliasResolutions.find(curType);
      assert(
          it != typeAliasResolutions.end() &&
          "all type aliases have a resolved type");
      Type *nextType = it->second;

      bool inserted = visited.insert(nextType);
      if (!inserted) {
        // Found a cycle.
        outer.sm_.error(
            nextType->node->getStartLoc(),
            "ft: type contains a circular reference to itself");
        // Set the info to 'any' to make it non-null and allow the checker to
        // continue.
        resolvedInfo = outer.flowContext_.getAnyInfo();
        break;
      }

      // Continue through generic aliases, whose placeholder TypeInfo is not
      // their resolved type, and aliases that copied an uncanonicalized union.
      if (!nextType->info ||
          (isUnresolved(nextType) && typeAliasResolutions.count(nextType))) {
        curType = nextType;
        continue;
      }

      resolvedInfo = nextType->info;
      curType = nextType;
    }

    // Set the info for all the Types in the chain.
    for (Type *t : visited) {
      t->info = resolvedInfo;
    }
  }

  /// All types declared in the scope have been resolved at the first level.
  /// Resolve the remaining forward declared types and canonicalize forward
  /// unions as much as possible.
  /// \return false on error.
  bool completeForwardDeclarations() {
    unsigned errorsBefore = outer.sm_.getErrorCount();

    // Instantiating generic type aliases may cause new forward declarations
    // to be created. To account for this, keep iterating until no more are
    // introduced.
    // Once that's done, resync the TypeInfo across aliases.
    size_t unionIdx = 0;
    size_t genericIdx = 0;
    while (unionIdx < forwardUnions.size() ||
           genericIdx < forwardGenericInstantiations.size()) {
      // Now simplify and canonicalize as many union arms as possible.
      for (size_t e = forwardUnions.size(); unionIdx < e; ++unionIdx)
        completeForwardType(forwardUnions[unionIdx]);
      // Now simplify and canonicalize the foward generics.
      for (size_t e = forwardGenericInstantiations.size(); genericIdx < e;
           ++genericIdx) {
        // forwardGenericInstantiations may expand so we can't store the
        // iterator.
        completeForwardType(
            (forwardGenericInstantiations.begin() + genericIdx)->first);
      }
    }
    // Earlier aliases may still contain a generic placeholder copied from an
    // alias later in the chain. Propagate the completed type now; this also
    // reports alias-only cycles that never reached a concrete type.
    for (auto &resolution : typeAliasResolutions)
      populateTypeAlias(resolution.first);
    syncForwardGenericClassAliasCopies();

    // It's possible that unions and generic class specialization keys can be
    // further simplified now that we've instantiated all generics, so use a
    // post-processing step for that.
    fixupUnionsAndGenericTables();

    // Parse all forward-declared class types.
    for (Type *type : forwardClassDecls) {
      // This is necessary because we need to defer parsing the class to allow
      // using types defined after the class inside the class:
      //     class C {
      //       x: D
      //     };
      //     type D = number;
      auto *classNode = llvh::cast<ESTree::ClassDeclarationNode>(type->node);
      outer.visitExpression(classNode->_superClass, classNode, nullptr);
      // Get the ClassConstructorType for the class declaration to use as
      // the 'this' type for static methods.
      sema::Decl *classDecl =
          outer.getDecl(llvh::cast<ESTree::IdentifierNode>(classNode->_id));
      Type *classConsType = outer.getDeclType(classDecl);
      outer.parseClassType(
          classNode->_superClass,
          classNode->_superTypeArguments,
          classNode->_body,
          type,
          classNode->getScope(),
          classConsType);
    }

    return outer.sm_.getErrorCount() == errorsBefore;
  }

  /// \return whether \p type is in forwardGenericInstantiations and has a
  /// genericClassDecl.
  bool isForwardGenericClass(Type *type) const {
    auto it = forwardGenericInstantiations.find(type);
    return it != forwardGenericInstantiations.end() &&
        it->second.typeDecl->genericClassDecl;
  }

  /// The number of links of an alias chain that
  /// getForwardGenericClassAliasSource follows before it records them.
  static constexpr unsigned kUncheckedAliasLinks = 4;

  /// \return the forward generic class source for \p type when its alias chain
  /// resolves to one, otherwise nullptr.
  Type *getForwardGenericClassAliasSource(Type *type) const {
    // The first kUncheckedAliasLinks links are followed without a visited
    // set: a link back to type ends the chain as the set would, and a cycle
    // that avoids type only repeats links already checked. A longer chain is
    // followed again with the set.
    Type *source = type;
    for (unsigned i = 0; i < kUncheckedAliasLinks; ++i) {
      auto aliasIt = typeAliasResolutions.find(source);
      if (aliasIt == typeAliasResolutions.end())
        return nullptr;
      source = aliasIt->second;
      if (isForwardGenericClass(source))
        return source;
      if (source == type)
        return nullptr;
    }

    llvh::SmallDenseSet<Type *, 4> visited;
    source = type;
    while (visited.insert(source).second) {
      auto aliasIt = typeAliasResolutions.find(source);
      if (aliasIt == typeAliasResolutions.end())
        return nullptr;

      source = aliasIt->second;
      if (isForwardGenericClass(source))
        return source;
    }
    return nullptr;
  }

  /// Copy the TypeInfo of the forward generic class \p source to its alias
  /// \p type, and its classSpecialization if both have an instantiation.
  /// A change is an event of completeForwardType; the increment of epoch is
  /// harmless when syncForwardGenericClassAliasCopies calls this after the
  /// walks.
  void syncForwardGenericClassAlias(Type *type, Type *source) {
    assert(isForwardGenericClass(source) && "expected a generic class source");
    auto aliasIt = forwardGenericInstantiations.find(type);
    auto sourceIt = forwardGenericInstantiations.find(source);
    bool hasBoth = aliasIt != forwardGenericInstantiations.end() &&
        sourceIt != forwardGenericInstantiations.end();
    if (type->info != source->info ||
        (hasBoth &&
         aliasIt->second.classSpecialization !=
             sourceIt->second.classSpecialization))
      ++epoch;

    type->info = source->info;
    if (hasBoth) {
      aliasIt->second.classSpecialization =
          sourceIt->second.classSpecialization;
    }
  }

  /// Refresh alias Types that copied a forward generic class, since the source
  /// TypeInfo can change during completion/fixup.
  void syncForwardGenericClassAliasCopies() {
    for (auto &resolution : typeAliasResolutions) {
      if (Type *source = getForwardGenericClassAliasSource(resolution.first)) {
        syncForwardGenericClassAlias(resolution.first, source);
      }
    }
  }

  /// Complete the forward declaration of \p root and of the types reachable
  /// from it: replace their \c info fields with the resolved types, expand
  /// forward generics and canonicalize forward unions where possible.
  ///
  /// The walk is a recursive depth-first traversal run on a work stack. Each
  /// frame in completeFrames is one visit of a type, and its step is where the
  /// visit resumes once the visit it pushed for a nested type is done.
  /// completeVisited is the path from the root: the types that frames on the
  /// stack inserted, outermost first. Visiting a type that is on the path
  /// closes a cycle, which ends that branch.
  ///
  /// A type is walked once per path that reaches it, unless it is settled:
  /// then its completion is over, a fresh walk of it would write nothing, and
  /// its visit returns at once. Events are the steps that write state a visit
  /// reads, other than the bookkeeping of the walk: installing a temporary
  /// class, specializing a forward generic, populating an alias in
  /// GenericAliasTargetDone or GenericExpansionDone, a sync of an alias of a
  /// forward generic class that changes it, canonicalizing a union unless it
  /// was not canonical and does not collapse, and reporting a cycle error.
  /// Each one increments epoch, which forgets the settled types. A visit is
  /// clean when no event happened during it, every visit below it was clean
  /// and its type is idle (isIdle). A clean visit that reached no type on the
  /// path above it closes its region: it settles its type with the types left
  /// in pendingSettle by the visits below it, which reached its frame, as
  /// Tarjan's algorithm closes a strongly connected component. A clean visit
  /// that reached the path above it leaves its type in pendingSettle for the
  /// region of the frame it reached. Settled types live across the calls of
  /// this function that completeForwardDeclarations makes, until the next
  /// event.
  void completeForwardType(Type *root) {
    assert(
        completeFrames.empty() && completeVisited.empty() &&
        completeArms.empty() && completeGenerics.empty() && pathVisit.empty() &&
        pendingSettle.empty() && "completeForwardType is not reentrant");
    completeFrames.push_back({root});
    while (!completeFrames.empty()) {
      // Pushing a frame invalidates f, so a step that pushes one sets the
      // fields of f first and ends with the push.
      CompleteFrame &f = completeFrames.back();
      switch (f.step) {
        case CompleteStep::Begin:
          beginForwardType(f);
          break;
        case CompleteStep::AliasSourceDone:
          syncForwardGenericClassAlias(f.type, f.source);
          f.step = CompleteStep::Finish;
          break;
        case CompleteStep::GenericAliasTargetDone:
          ++epoch;
          populateTypeAlias(f.type);
          startResolvedAliasArms(f, CompleteStep::Finish);
          break;
        case CompleteStep::GenericArgs: {
          const FlowChecker::GenericTypeInstantiation &generic =
              completeGenerics.back();
          // The argument just completed may still be resolving further up the
          // DFS.
          if (f.next > 0 && isUnresolved(generic.typeArgTypes[f.next - 1])) {
            // A generic class needs concrete arguments, so a later DFS that
            // reaches it completes it.
            if (f.isGenericClass) {
              f.step = CompleteStep::GenericDone;
              break;
            }
            // A generic alias only needs them to memoize the expansion.
            f.argsResolved = false;
          }
          if (f.next < generic.typeArgTypes.size()) {
            Type *arg = generic.typeArgTypes[f.next++];
            completeFrames.push_back({arg});
          } else {
            specializeForwardGeneric(f);
          }
          break;
        }
        case CompleteStep::GenericExpansionDone:
          // Second pass: in a chain like type A<X> = X; type B<Y> = A<Y>; ...
          // B<C>, "resolved" was still a forward GenericType during the first
          // pass. Its frame set its final info, so re-run to propagate it up.
          if (llvh::isa<GenericType>(f.type->info)) {
            ++epoch;
            populateTypeAlias(f.type);
          }
          startResolvedAliasArms(f, CompleteStep::GenericDone);
          break;
        case CompleteStep::GenericDone:
          if (f.expanding) {
            --aliasExpansionDepth;
            f.expanding = false;
          }
          completeGenerics.pop_back();
          f.step = CompleteStep::Dispatch;
          break;
        case CompleteStep::Dispatch:
          dispatchForwardType(f);
          break;
        case CompleteStep::Arms:
          if (f.armsBegin + f.next < completeArms.size()) {
            Type *arm = completeArms[f.armsBegin + f.next++];
            completeFrames.push_back({arm});
          } else {
            completeArms.resize(f.armsBegin);
            f.step = f.afterArms;
          }
          break;
        case CompleteStep::UnionArmsDone: {
          // It's possible that the info of the type was modified by a nested
          // frame, so recheck it.
          // Canonicalize if necessary.
          // An arm may still be in progress further up the DFS. Then this
          // union is canonicalized by a later DFS that reaches it, e.g. from
          // its own forwardUnions entry.
          auto *unionType = llvh::dyn_cast<UnionType>(f.type->info);
          if (unionType && llvh::none_of(unionType->getTypes(), isUnresolved))
            canonicalizeUnionType(f.type, unionType);
          finishDispatch(f);
          break;
        }
        case CompleteStep::Nested:
          if (f.next < numNestedTypes(f.info)) {
            Type *nested = nestedType(f.info, f.next++);
            completeFrames.push_back({nested});
          } else {
            finishDispatch(f);
          }
          break;
        case CompleteStep::Finish:
          if (!f.foundSettled)
            settleVisit(f);
          if (f.inVisited) {
            completeVisited.pop_back();
            pathVisit.find(f.type)->second = kNoVisit;
            LLVM_DEBUG(
                llvh::dbgs()
                << "Returning to depth " << completeVisited.size() << '\n');
          }
          completeFrames.pop_back();
          break;
      }
    }
    assert(pendingSettle.empty() && "every region closed at the root");
    pathVisit.clear();
  }

  /// \return whether \p type is on the path of completeForwardType.
  bool isOnPath(Type *type) const {
    auto it = pathVisit.find(type);
    return it != pathVisit.end() && it->second != kNoVisit;
  }

  /// \return whether \p type is settled: in settledTypes, filled since the
  /// last event.
  bool isSettled(Type *type) const {
    return settledEpoch == epoch && settledTypes.count(type);
  }

  /// Settle \p type. Empties settledTypes first if an event happened since it
  /// was last emptied.
  void settle(Type *type) {
    if (settledEpoch != epoch) {
      settledTypes.clear();
      settledEpoch = epoch;
    }
    settledTypes.insert(type);
  }

  /// \return whether \p type is not a forward generic class without a
  /// classSpecialization.
  bool isSpecializedIfGenericClass(Type *type) const {
    auto it = forwardGenericInstantiations.find(type);
    return it == forwardGenericInstantiations.end() ||
        !it->second.typeDecl->genericClassDecl ||
        it->second.classSpecialization;
  }

  /// \return whether a fresh visit of \p type would write nothing by itself:
  /// it is resolved, it is not a forward generic class waiting for its
  /// specialization, and if it is an alias of a forward generic class, the
  /// source is off the path and specialized, and the alias holds the source's
  /// info and classSpecialization.
  bool isIdle(Type *type) const {
    return isIdle(type, getForwardGenericClassAliasSource(type));
  }

  /// \return isIdle(\p type), given \p source, the result of
  /// getForwardGenericClassAliasSource(\p type).
  bool isIdle(Type *type, Type *source) const {
    if (isUnresolved(type) || !isSpecializedIfGenericClass(type))
      return false;
    if (!source)
      return true;
    if (isOnPath(source) || !isSpecializedIfGenericClass(source) ||
        type->info != source->info)
      return false;
    auto aliasIt = forwardGenericInstantiations.find(type);
    return aliasIt == forwardGenericInstantiations.end() ||
        aliasIt->second.classSpecialization ==
        forwardGenericInstantiations.find(source)->second.classSpecialization;
  }

  /// Remove the entries of pendingSettle from \p begin on.
  void truncatePending(size_t begin) {
    while (pendingSettle.size() > begin)
      pendingSettle.pop_back();
  }

  /// Before \p f pops: decide whether its visit was clean, close its region
  /// or leave its type in pendingSettle, and report to the parent frame.
  /// A visit that found its type on the path is clean if no event happened
  /// during it; the frame of its type answers for the type. The alias source
  /// that Begin found is still the type's when no event happened, since only
  /// events write typeAliasResolutions and forwardGenericInstantiations.
  void settleVisit(CompleteFrame &f) {
    bool clean = f.clean && epoch == f.epochAtBegin &&
        (f.foundOnPath || isIdle(f.type, f.source));
    if (!clean) {
      truncatePending(f.pendingBegin);
    } else if (f.low >= f.num) {
      assert(
          !f.foundOnPath &&
          "the frame that put a type on the path has a lower visit number");
      clean = closeRegion(f);
    } else {
      deferToRegion(f);
    }
    if (completeFrames.size() > 1) {
      CompleteFrame &parent = completeFrames[completeFrames.size() - 2];
      parent.clean &= clean;
      parent.low = std::min(parent.low, f.low);
    }
  }

  /// Close the region of the clean visit \p f, which reached no type on the
  /// path above it: settle its type with the types the visits below it left
  /// in pendingSettle, if they are all still idle, and remove them from
  /// pendingSettle.
  /// \return whether they settled.
  bool closeRegion(CompleteFrame &f) {
    auto pending = llvh::make_range(
        pendingSettle.begin() + f.pendingBegin, pendingSettle.end());
    bool idle = llvh::all_of(
        pending, [this](const auto &entry) { return isIdle(entry.first); });
    if (idle) {
      LLVM_DEBUG(
          llvh::dbgs() << "Settling " << f.type << " with "
                       << (pendingSettle.size() - f.pendingBegin)
                       << " pending types\n");
      settle(f.type);
      for (const auto &entry : pending)
        settle(entry.first);
    }
    truncatePending(f.pendingBegin);
    return idle;
  }

  /// Leave the type of the clean visit \p f, which reached the path above
  /// it, in pendingSettle for the region of the frame it reached. If an
  /// earlier visit left it there, keep the lower of the two visit numbers
  /// they reached, and report it as reached by \p f too.
  void deferToRegion(CompleteFrame &f) {
    auto [it, inserted] = pendingSettle.insert({f.type, f.low});
    if (inserted)
      return;
    it->second = std::min(it->second, f.low);
    f.low = it->second;
  }

  /// Run the Begin step of \p f: follow an alias of a forward generic class to
  /// its source, or put the type on the path and check for a cycle, then
  /// complete an alias of an unresolved generic through its target, or start
  /// completing a forward generic, or go on to the structure of the type.
  void beginForwardType(CompleteFrame &f) {
    Type *type = f.type;
    assert(nextVisit != kNoVisit && "visit numbers exhausted");
    f.num = nextVisit++;
    f.epochAtBegin = epoch;
    f.pendingBegin = pendingSettle.size();
    LLVM_DEBUG(
        llvh::dbgs() << "Completing forward type: " << type << " "
                     << type->info->getKindName() << " at depth "
                     << completeVisited.size() << '\n');

    if (isSettled(type)) {
      f.foundSettled = true;
      f.step = CompleteStep::Finish;
      return;
    }

    if (Type *source = getForwardGenericClassAliasSource(type)) {
      f.source = source;
      f.step = CompleteStep::AliasSourceDone;
      completeFrames.push_back({source});
      return;
    }

    auto [pathIt, inserted] = pathVisit.try_emplace(type, f.num);
    if (!inserted && pathIt->second == kNoVisit) {
      pathIt->second = f.num;
      inserted = true;
    }
    if (!inserted) {
      f.foundOnPath = true;
      f.low = pathIt->second;
      checkForwardTypeCycle(type);
      f.step = CompleteStep::Finish;
      return;
    }

    // Finish removes the type from the path.
    completeVisited.push_back(type);
    f.inVisited = true;

    // An alias of an unresolved generic completes through its target. It is
    // never a separate instantiation, so cycles through it reach the target.
    auto aliasIt = typeAliasResolutions.find(type);
    if (aliasIt != typeAliasResolutions.end() &&
        llvh::isa<GenericType>(type->info)) {
      f.step = CompleteStep::GenericAliasTargetDone;
      completeFrames.push_back({aliasIt->second});
      return;
    }

    // First try and complete any generics so we can proceed.
    if (llvh::isa<GenericType>(type->info) ||
        (isForwardGenericClass(type) &&
         !forwardGenericInstantiations.at(type).classSpecialization)) {
      // Forward generics must be instantiated and handled.
      assert(
          forwardGenericInstantiations.count(type) &&
          "type must have a forward generic instantiation");
      beginForwardGeneric(f);
      return;
    }

    f.step = CompleteStep::Dispatch;
  }

  /// Handle a visit of \p type that found it already on the path: a cycle on
  /// this branch of the DFS. If the cycle has only unions, which have no real
  /// type to complete to, report an error and complete \p type to 'any'.
  /// The error is an event of completeForwardType.
  void checkForwardTypeCycle(Type *type) {
    LLVM_DEBUG(
        llvh::dbgs() << "Found a cycle while completing forward type: " << type
                     << "\n");

    // First check to see if we should report an error,
    // which we must if it's just a cycle of unions/aliases/generics
    // which don't have a real type to eventually complete to.
    for (auto *t : llvh::reverse(completeVisited)) {
      // A generic alias is inconclusive until expansion. If it resolves to a
      // union, startResolvedAliasArms rechecks its arms.
      if (!llvh::isa<UnionType>(t->info)) {
        break;
      }
      if (t == type) {
        // Managed to enumerate the whole cycle without finding a real type,
        // so this is an error.
        ++epoch;
        outer.sm_.error(
            type->node->getSourceRange(),
            "ft: type contains a circular reference to itself");
        type->info = outer.flowContext_.getAnyInfo();
        return;
      }
    }

    // Don't canonicalize a union here: its frame may not have visited all of
    // its arms yet. The frame canonicalizes it on the way back, and generics
    // that need it are completed by a later DFS that reaches them.

    LLVM_DEBUG(
        llvh::dbgs() << "Completed cyclic forward type: " << type << " "
                     << type->info->getKindName() << '\n');
  }

  /// Run the Dispatch step of \p f, after any forward generic has been
  /// completed: continue through the structure of the current TypeInfo of the
  /// type, because it can have loops and may contain information needed to
  /// complete the root.
  /// Unions are special because they may have to be canonicalized. Tuples,
  /// exact objects and typed functions continue through their nested types.
  /// Other types have nothing to complete.
  void dispatchForwardType(CompleteFrame &f) {
    TypeInfo *info = f.type->info;
    if (auto *unionType = llvh::dyn_cast<UnionType>(info)) {
      // Forward unions are canonicalized once their arms are complete.
      if (unionType->getNumNonLoopingTypes() >= 0) {
        // Already been completed.
        finishDispatch(f);
        return;
      }
      // Complete all arms of the union before attempting to canonicalize.
      startArms(f, unionType, CompleteStep::UnionArmsDone);
      return;
    }
    if (llvh::isa<TupleType>(info) || llvh::isa<ExactObjectType>(info) ||
        llvh::isa<TypedFunctionType>(info)) {
      f.info = info;
      f.next = 0;
      f.step = CompleteStep::Nested;
      return;
    }
    finishDispatch(f);
  }

  /// The walk of the structure of the type of \p f is done: log that the type
  /// is complete and set \p f to Finish.
  void finishDispatch(CompleteFrame &f) {
    LLVM_DEBUG(
        llvh::dbgs() << "Completed forward type: " << f.type << " "
                     << f.type->info->getKindName() << '\n');
    f.step = CompleteStep::Finish;
  }

  /// Set \p f to complete the arms of \p unionType in the Arms step, then to
  /// run \p after. The arms are copied to completeArms, since a nested frame
  /// may canonicalize the union in place.
  void startArms(CompleteFrame &f, UnionType *unionType, CompleteStep after) {
    f.armsBegin = completeArms.size();
    completeArms.append(
        unionType->getTypes().begin(), unionType->getTypes().end());
    f.next = 0;
    f.afterArms = after;
    f.step = CompleteStep::Arms;
  }

  /// \return whether \p type is an unexpanded generic or a union that isn't
  /// canonicalized yet. canonicalizeUnionType and specialization lookup can't
  /// use them: unions must be canonical, and all GenericTypes compare equal.
  static bool isUnresolved(Type *type) {
    if (llvh::isa<GenericType>(type->info))
      return true;
    auto *unionType = llvh::dyn_cast<UnionType>(type->info);
    return unionType && unionType->getNumNonLoopingTypes() < 0;
  }

  /// Helper function to canonicalize the \p unionType that is the TypeInfo for
  /// \p type: separate the looping and non-looping types, unique everything,
  /// and sort the non-looping types.
  ///
  /// Populate the info field of \p type with the canonicalized type,
  /// which may be different than the original type (if a union is no longer
  /// required).
  /// Does not error.
  ///
  /// If \p unionType was already canonical, this rewrites it in place. When
  /// the rewrite changes its number of non-looping arms, and so its hash,
  /// it refiles the specialization records whose type arguments hold it
  /// (FlowChecker::refileUnionKeys()). A rewrite that changes only equality
  /// leaves the records where they are; a collapse gives \p type the arm's
  /// info and leaves \p unionType, and the keys that hold it, unchanged.
  /// Unless \p unionType was not canonical and does not collapse, this is an
  /// event of completeForwardType; the increment of epoch is harmless when
  /// the fixup calls this after the walks.
  ///
  /// \pre \p unionType is the info field of \p type.
  void canonicalizeUnionType(Type *type, UnionType *unionType) {
    assert(type->info == unionType && "incorrect union type provided");

    // Categorize types.
    llvh::SmallVector<Type *, 4> nonLoopingTypes{};
    llvh::SmallVector<Type *, 4> loopingTypes{};
    UnionType::canonicalizeTypes(
        unionType->getTypes(),
        nonLoopingTypes,
        loopingTypes,
        outer.flowContext_.getBoolean(),
        outer.flowContext_.getNumber());

    LLVM_DEBUG(
        llvh::dbgs() << "Result type for union: " << nonLoopingTypes.size()
                     << " non-looping and " << loopingTypes.size()
                     << " looping\n");

    // Only one type? Just use it, otherwise we still need a union.
    Type *singleType = nullptr;
    if (nonLoopingTypes.size() == 1 && loopingTypes.empty())
      singleType = nonLoopingTypes.front();
    else if (nonLoopingTypes.empty() && loopingTypes.size() == 1)
      singleType = loopingTypes.front();

    // The first canonicalization of a union that does not collapse writes
    // only the union, which no settled type reaches, so it is not an event.
    if (singleType || unionType->getNumNonLoopingTypes() >= 0)
      ++epoch;

    if (singleType) {
      // The arm may still be unresolved or a temporary class, so alias it to
      // pick up the final info.
      typeAliasResolutions[type] = singleType;
      type->info = singleType->info;
    } else {
      int32_t oldCount = unionType->getNumNonLoopingTypes();
      bool countChanged =
          oldCount >= 0 && oldCount != (int32_t)nonLoopingTypes.size();
      unionType->setCanonicalTypes(
          std::move(nonLoopingTypes), std::move(loopingTypes));
      if (countChanged)
        outer.refileUnionKeys(unionType);
    }
  }

  /// Set \p f to complete the arms of its type, if it is a union, in the Arms
  /// step, then to run \p after; otherwise set it to run \p after. Completing
  /// the arms finds a cycle hidden by an expanded generic alias in a union.
  void startResolvedAliasArms(CompleteFrame &f, CompleteStep after) {
    if (auto *unionType = llvh::dyn_cast<UnionType>(f.type->info))
      startArms(f, unionType, after);
    else
      f.step = after;
  }

  /// Start completing the forward generic that is the type of \p f.
  /// Completing it specializes it when necessary, and then its TypeInfo is a
  /// real type, no longer Generic. Push a copy of its instantiation on
  /// completeGenerics, since nested frames may add to
  /// forwardGenericInstantiations and move it, install a temporary class for a
  /// generic class, and set \p f to complete the type arguments in
  /// GenericArgs. A forward generic with nothing left to complete goes on to
  /// Dispatch.
  void beginForwardGeneric(CompleteFrame &f) {
    Type *type = f.type;
    const FlowChecker::GenericTypeInstantiation &instantiation =
        forwardGenericInstantiations.at(type);
    TypeDecl *typeDecl = instantiation.typeDecl;
    assert(!typeDecl->type && "typeDecl must be generic");

    bool isGenericClass = typeDecl->genericClassDecl;
    if (!llvh::isa<GenericType>(type->info) &&
        (!isGenericClass || instantiation.classSpecialization)) {
      f.step = CompleteStep::Dispatch;
      return;
    }

    completeGenerics.push_back(instantiation);
    const FlowChecker::GenericTypeInstantiation &generic =
        completeGenerics.back();
    f.isGenericClass = isGenericClass;

    if (isGenericClass && llvh::isa<GenericType>(type->info)) {
      ++epoch;
      // Install a temporary nominal type before completing arguments so
      // recursive references like C<Cycle> see a cycle breaker below.
      // We need a new type for each one so that the specialization isn't
      // deduplicated.
      //
      // This is NOT necessarily the deduplicated class specialization yet.
      // specializeForwardGeneric fixes up the same forward Type after
      // specializeGenericWithParsedTypes uses the completed argument TypeInfos.
      type->info = outer.flowContext_.createClass(
          typeDecl->genericClassDecl->name, generic.typeArgTypes);
      tempClasses.try_emplace(type->info);
    }

    f.argsResolved = true;
    f.next = 0;
    f.step = CompleteStep::GenericArgs;
  }

  /// Finish completing the forward generic that is the type of \p f, whose
  /// type arguments have been completed: expand a generic type alias, or
  /// specialize a generic class. The instantiation is the copy at the end of
  /// completeGenerics. Set \p f to complete the expansion and then go to
  /// GenericExpansionDone, or to complete the arms of a cached expansion, or
  /// to GenericDone.
  void specializeForwardGeneric(CompleteFrame &f) {
    // Expanding an alias or specializing a class writes far beyond f.type.
    ++epoch;
    Type *type = f.type;
    // Nothing called here touches completeGenerics.
    const FlowChecker::GenericTypeInstantiation &generic =
        completeGenerics.back();
    TypeDecl *typeDecl = generic.typeDecl;

    if (!f.isGenericClass) {
      // No genericClassDecl, this is a generic type alias.
      auto *aliasNode = llvh::cast<ESTree::TypeAliasNode>(typeDecl->astNode);
      GenericInfo<Type> &genericInfo =
          outer.getGenericAliasInfoMustExist(aliasNode);

      GenericInfo<Type>::TypeArgsVector typeArgs;
      LLVM_DEBUG(
          llvh::dbgs()
          << "Trying specialization for "
          << llvh::cast<ESTree::IdentifierNode>(aliasNode->_id)->_name->str()
          << "<");
      for (Type *arg : generic.typeArgTypes) {
        LLVM_DEBUG(
            llvh::dbgs() << arg << "(" << arg->info->getKindName() << ") ");
        typeArgs.push_back(arg->info);
      }
      LLVM_DEBUG(llvh::dbgs() << ">\n");

      Type *cached = nullptr;
      if (f.argsResolved) {
        cached = genericInfo.getSpecialization(typeArgs);
      } else {
        auto it = unresolvedAliasExpansions.find(
            std::make_pair(
                aliasNode, llvh::ArrayRef<Type *>(generic.typeArgTypes)));
        if (it != unresolvedAliasExpansions.end())
          cached = it->second;
      }
      if (Type *resolved = cached) {
        LLVM_DEBUG(
            llvh::errs() << "Found specialization for " << type << ": "
                         << resolved << " " << resolved->info->getKindName()
                         << "\n");
        typeAliasResolutions[type] = resolved;
        populateTypeAlias(type);
        startResolvedAliasArms(f, CompleteStep::GenericDone);
        return;
      }

      // Expansions that keep producing new type arguments never hit the
      // specialization cache, e.g. type A<T> = [A<[T]>], or through bounds,
      // e.g. type A<T: A<[T]>> = T.
      if (aliasExpansionLimitHit ||
          aliasExpansionDepth >= kMaxAliasExpansionDepth ||
          generic.depth >= kMaxGenericClassDepth) {
        if (!aliasExpansionLimitHit) {
          outer.sm_.error(
              generic.annotation->getSourceRange(),
              "ft: too deeply nested generic type alias expansion");
          aliasExpansionLimitHit = true;
        }
        type->info = outer.flowContext_.getAnyInfo();
        f.step = CompleteStep::GenericDone;
        return;
      }
      ++aliasExpansionDepth;
      // GenericDone decrements it.
      f.expanding = true;

      // This is not a generic class, it's a generic type alias.
      // Specialize it with the provided arguments by resolving the type.
      Type *resolved;
      {
        // Bind the parameters and resolve the RHS in the alias's declaration
        // scope. paramScope below is where the type parameters are bound;
        // bound checks resolve their bounds in it later, so a bound may
        // reference any parameter (e.g. <T, U: T>).
        // The arguments are already-resolved concrete Types.
        auto savedScope = outer.bindingTable_.getCurrentScope();
        outer.bindingTable_.activateScope(genericInfo.bindingTableScope);
        // Restored before the bookkeeping below.
        auto restoreScope = llvh::make_scope_exit([this, &savedScope]() {
          outer.bindingTable_.activateScope(savedScope);
        });

        ScopeRAII paramScope{outer};
        bool populated;
        {
          // Expansions created by the bounds are nested in this one.
          llvh::SaveAndRestore savedDepth{
              outer.genericClassDepth_, generic.depth + 1};
          populated = outer.validateAndBindTypeParameters(
              llvh::cast<ESTree::TypeParameterDeclarationNode>(
                  aliasNode->_typeParameters),
              generic.annotation->getSourceRange(),
              generic.typeArgTypes,
              scope);
        }
        if (!populated) {
          LLVM_DEBUG(llvh::dbgs() << "Failed to bind type parameters\n");
          type->info = outer.flowContext_.getAnyInfo();
          f.step = CompleteStep::GenericDone;
          return;
        }

        unsigned errorsBefore = outer.sm_.getErrorCount();

        // Resolve the generic type alias to its specialization.
        // This may add to forwardGenericInstantiations and forwardUnions.
        llvh::SmallDenseSet<ESTree::TypeAliasNode *> visitedTypes{};
        resolved = resolveTypeAnnotation(aliasNode->_right, visitedTypes, 0);

        // If we errored during resolution this isn't a valid type to try
        // specialization on, so give up.
        // This prevents trying to specialize "any" to multiple resolutions.
        if (errorsBefore != outer.sm_.getErrorCount()) {
          type->info = outer.flowContext_.getAnyInfo();
          f.step = CompleteStep::GenericDone;
          return;
        }
      }

      if (f.argsResolved) {
        (void)genericInfo.addSpecialization(
            outer, std::move(typeArgs), resolved);
      } else {
        unresolvedAliasExpansionArgs.push_back(generic.typeArgTypes);
        unresolvedAliasExpansions.try_emplace(
            std::make_pair(
                aliasNode,
                llvh::ArrayRef<Type *>(unresolvedAliasExpansionArgs.back())),
            resolved);
      }

      // "resolved" may still be a forward GenericType (mid alias chain).
      typeAliasResolutions[type] = resolved;

      // First pass: copy any concrete info from "resolved" into type->info
      // before completing it. For cyclic aliases where completing "resolved"
      // reaches "type", a concrete type->info stops the cycle scan from
      // wrongly reporting a circular reference. GenericExpansionDone runs the
      // second pass.
      populateTypeAlias(type);
      f.step = CompleteStep::GenericExpansionDone;
      completeFrames.push_back({resolved});
      return;
    }

    // Handle generic classes.
    // It's possible the arguments aren't fully canonicalized here,
    // which will be handled in fixupUnionsAndGenericTables.
    assert(typeDecl->genericClassDecl && "Expected a generic class");
    for (Type *arg : generic.typeArgTypes) {
      auto it = tempClasses.find(arg->info);
      if (it != tempClasses.end() && !it->second.finalClass)
        it->second.users.push_back(type);
    }
    llvh::SaveAndRestore savedDepth{outer.genericClassDepth_, generic.depth};
    auto [newDecl, specialization] = outer.specializeGenericWithParsedTypes(
        typeDecl->genericClassDecl,
        generic.annotation->getSourceRange(),
        generic.typeArgTypes,
        typeDecl->genericClassDecl->scope);
    if (!newDecl) {
      type->info = outer.flowContext_.getAnyInfo();
      f.step = CompleteStep::GenericDone;
      return;
    }

    // Write it back to the actual vector.
    forwardGenericInstantiations.at(type).classSpecialization = specialization;

    Type *classConsType = outer.flowContext_.findDeclType(newDecl);
    if (!classConsType) {
      outer.sm_.error(
          generic.annotation->getSourceRange(),
          "ft: type contains a circular reference to itself");
      type->info = outer.flowContext_.getAnyInfo();
      f.step = CompleteStep::GenericDone;
      return;
    }
    Type *classType =
        llvh::cast<ClassConstructorType>(classConsType->info)->getClassType();
    TypeInfo *tempClass = type->info;
    type->info = classType->info;
    finalizeTempClass(tempClass, classType->info);
    f.step = CompleteStep::GenericDone;
  }

  /// Record that \p tempClass was replaced by \p finalClass.
  /// A specialization created with \p tempClass as a type argument (e.g. for
  /// type T = C<T>) is cached under it, so also cache it under the final
  /// arguments. Otherwise a later C<T> creates a second, nominally different
  /// specialization of the same type.
  void finalizeTempClass(TypeInfo *tempClass, TypeInfo *finalClass) {
    auto it = tempClasses.find(tempClass);
    if (it == tempClasses.end() || it->second.finalClass)
      return;
    it->second.finalClass = finalClass;
    llvh::SmallVector<Type *, 1> users = std::move(it->second.users);

    for (Type *user : users) {
      const GenericTypeInstantiation &generic =
          forwardGenericInstantiations.at(user);
      if (!generic.classSpecialization)
        continue;
      GenericInfo<ESTree::Node> &genericInfo =
          outer.getGenericInfoMustExist(generic.typeDecl->genericClassDecl);
      GenericInfo<ESTree::Node>::TypeArgsVector typeArgs{};
      for (Type *arg : generic.typeArgTypes) {
        auto tempIt = tempClasses.find(arg->info);
        typeArgs.push_back(
            tempIt != tempClasses.end() && tempIt->second.finalClass
                ? tempIt->second.finalClass
                : arg->info);
      }
      if (!genericInfo.getSpecialization(typeArgs)) {
        (void)genericInfo.addSpecialization(
            outer, std::move(typeArgs), generic.classSpecialization);
      }
    }
  }

  /// Fixup a union by first fixing up any non-looping arms then
  /// recanonicalizing it.
  void fixupNonLoopingArmsRecursive(
      Type *type,
      UnionType *unionType,
      llvh::DenseSet<Type *> visited) {
    assert(unionType->getNumNonLoopingTypes() >= 0 && "must be initialized");
    assert(type->info == unionType && "incorrect unionType");

    if (!visited.insert(type).second)
      return;

    // Copy the arms, since another Type may share this union and be
    // canonicalized by the recursive call.
    llvh::SmallVector<Type *, 4> arms(
        unionType->getNonLoopingTypes().begin(),
        unionType->getNonLoopingTypes().end());
    for (Type *arm : arms) {
      if (auto *unionArm = llvh::dyn_cast<UnionType>(arm->info)) {
        LLVM_DEBUG(llvh::dbgs() << "Fixup union arm recurse: " << type << '\n');
        fixupNonLoopingArmsRecursive(arm, unionArm, visited);
      }
    }

    canonicalizeUnionType(type, unionType);
  }

  /// Post-processing pass for completeForwardDeclarations to clean up unions we
  /// weren't able to more effectively canonicalize when they were created.
  /// Update GenericInfos for classes when this happens,
  /// because classes are nominally typed:
  /// C<T | T> needs to flow into C<T> and vice versa.
  void fixupUnionsAndGenericTables() {
    // Use this visited set to avoid unnecessary work.
    // Now that all the generics have been discovered, this should all be doable
    // by visiting each type at most one time.
    llvh::DenseSet<Type *> visited{};

    // Canonicalize all unions as much as possible.
    for (Type *type : forwardUnions) {
      if (auto *unionType = llvh::dyn_cast<UnionType>(type->info)) {
        LLVM_DEBUG(llvh::dbgs() << "Fixup: " << type << '\n');
        fixupNonLoopingArmsRecursive(type, unionType, visited);
      }
    }

    // Reattempt non-recursive union canonicalization on unions that we visited
    // before we understood all their generics.
    for (auto &[type, generic] : forwardGenericInstantiations) {
      LLVM_DEBUG(llvh::dbgs() << "Fixup: " << type << '\n');
      TypeDecl *typeDecl = generic.typeDecl;
      if (!typeDecl->genericClassDecl)
        continue;

      // We're only concerned with generic classes here,
      // because they're nominally typed so we need to make sure that the
      // specialization for C<T | T> is the exact same as the one for C<T>
      // (either of which may be instantiated after DeclareScopeTypes finishes
      // via an explicit type annotation on some expression).

      GenericInfo<ESTree::Node> &genericInfo =
          outer.getGenericInfoMustExist(typeDecl->genericClassDecl);
      ESTree::Node *oldSpecialization = generic.classSpecialization;
      if (!oldSpecialization) {
        // There's no valid oldSpecialization.
        // There was an error specializing, just ignore this one.
        continue;
      }

      // Make sure the type arguments have been handled.
      GenericInfo<ESTree::Node>::TypeArgsVector typeArgs{};
      for (Type *argType : generic.typeArgTypes) {
        if (auto *unionType = llvh::dyn_cast<UnionType>(argType->info)) {
          fixupNonLoopingArmsRecursive(argType, unionType, visited);
          LLVM_DEBUG(llvh::dbgs() << "Fixup successful: " << type << '\n');
        }
        typeArgs.push_back(argType->info);
      }

      // Get the "real" specialization, make a new one if it doesn't exist yet.
      GenericInfo<ESTree::Node>::TypeArgsRef typeArgsRef = typeArgs;
      ESTree::Node *newSpecialization =
          genericInfo.getSpecialization(typeArgsRef);
      if (!newSpecialization) {
        // Need to make a new specialization entry in the table,
        // but the value can just be the old specialization.
        newSpecialization = oldSpecialization;
        typeArgsRef = genericInfo.addSpecialization(
            outer, std::move(typeArgs), newSpecialization);
      }
      assert(newSpecialization && "must have a specialization");

      if (newSpecialization != oldSpecialization) {
        // Assign the correct specialization to the type.
        // Note that this can't change which types reach a cycle because classes
        // are nominally typed.
        sema::Decl *newDecl = outer.getDecl(
            llvh::cast<ESTree::IdentifierNode>(
                llvh::cast<ESTree::ClassDeclarationNode>(newSpecialization)
                    ->_id));
        assert(newDecl && "already specialized");
        Type *classConsType = outer.getDeclType(newDecl);
        type->info = llvh::cast<ClassConstructorType>(classConsType->info)
                         ->getClassType()
                         ->info;
        generic.classSpecialization = newSpecialization;
        syncForwardGenericClassAliasCopies();
      }
    }
  }

  /// Parse every element of deferredGenericSpecializations,
  /// and enqueue them to be typechecked when the typecheckQueue is drained.
  void parseDeferredGenericClasses() {
    auto savedScope = outer.bindingTable_.getCurrentScope();

    // It's possible we don't want to increment i every iteration,
    // so don't do it in the loop update clause.
    for (size_t i = 0; i < deferredParseGenerics.size(); ++i) {
      // Move out because the vector may grow while we iterate over it.
      DeferredGenericClass deferred{std::move(deferredParseGenerics[i])};
      auto *specialization = deferred.specialization;

      LLVM_DEBUG(
          llvh::dbgs() << "Parsing deferred generic class: "
                       << llvh::cast<ESTree::IdentifierNode>(
                              specialization->_id)
                              ->_name->str()
                       << "\n");

      outer.bindingTable_.activateScope(deferred.scope);
      llvh::SaveAndRestore savedDepth{outer.genericClassDepth_, deferred.depth};

      // Actually parse and move on to the next one.
      // The superClass node has already been visited,
      // and must have been parsed before the current one.
      bool success = outer.parseClassType(
          specialization->_superClass,
          specialization->_superTypeArguments,
          specialization->_body,
          deferred.classType,
          deferred.classScope,
          deferred.classConsType,
          specialization->_typeParameters);
      // Members that failed to parse are not in the class,
      // so typechecking them produces issues.
      if (!success)
        continue;

      // Don't typecheck right now, because we need to parse everything in
      // current scope before descending into child functions.
      outer.typecheckQueue_.emplace_back(std::move(deferred));
    }

    outer.bindingTable_.activateScope(savedScope);
    deferredParseGenerics.clear();
  }

  /// Run a post-processing validation step to check certain errors that are
  /// hard to find during resolution.
  void validateTypes() {
    // Resolving a bound may queue more checks.
    for (size_t i = 0; i < deferredGenericBoundChecks.size(); ++i)
      outer.validateGenericBound(deferredGenericBoundChecks[i]);

    for (const WrittenUnion &u : writtenUnions)
      outer.checkWrittenUnion(u.node, u.arms, u.scope);

    /// Ensure that rest params have valid types.
    for (Type *funcType : funcTypesWithRest) {
      auto *typedFunc = llvh::cast<TypedFunctionType>(funcType->info);
      auto params = typedFunc->getParams();
      if (params.empty() || !params.back().rest)
        continue;
      if (params.back().type &&
          !outer.flowContext_.isArrayClassType(params.back().type)) {
        auto *funcNode =
            llvh::cast<ESTree::FunctionTypeAnnotationNode>(funcType->node);
        auto *restParam =
            llvh::cast<ESTree::FunctionTypeParamNode>(funcNode->_rest);
        outer.sm_.error(
            restParam->_typeAnnotation->getSourceRange(),
            "ft: rest parameter type must be Array<T>");
      }
    }
  }
};

/// Function allows FlowChecker.cpp to call into DeclareScopeTypes.
void FlowChecker::declareScopeTypes(
    const sema::ScopeDecls &decls,
    sema::LexicalScope *scope,
    ESTree::Node *scopeNode) {
  DeclareScopeTypes(*this, decls, scope, scopeNode);
}

/// Function allows FlowChecker.cpp to call into DeclareScopeTypes.
Type *FlowChecker::resolveGenericTypeAlias(
    ESTree::GenericTypeAnnotationNode *gta,
    TypeDecl *typeDecl) {
  return DeclareScopeTypes::resolveGenericTypeAlias(*this, gta, typeDecl);
}

} // namespace flow
} // namespace hermes

#endif // HERMES_PARSE_FLOW
