/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_IRGEN_ESTREEIRGEN_H
#define HERMES_IRGEN_ESTREEIRGEN_H

#include "hermes/ADT/ScopedHashTable.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IntegerBound.h"
#include "hermes/IRGen/FlowTypeLowering.h"
#include "hermes/IRGen/IRGen.h"
#include "hermes/Sema/FlowContext.h"
#include "hermes/Sema/SemContext.h"

#include "llvh/ADT/Optional.h"
#include "llvh/ADT/PointerIntPair.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/Support/Debug.h"

#include <unordered_map>

// Use this value to enable debug logging from the command line.
#define DEBUG_TYPE "irgen"

using llvh::dyn_cast_or_null;

namespace hermes {
namespace irgen {

// Forward declarations
class SurroundingTry;
class ESTreeIRGen;

//===----------------------------------------------------------------------===//
// Free standing helpers.

/// \return whether \p kind, a kind of BinaryOperatorInst, is `|`, `^`, `&` or a
///   shift.
bool isBitOperation(ValueKind kind);

/// Return the name field from ID nodes.
inline Identifier getNameFieldFromID(const ESTree::Node *ID) {
  return Identifier::getFromPointer(cast<ESTree::IdentifierNode>(ID)->_name);
}

/// \returns true if \p node is known to be a constant expression.
bool isConstantExpr(ESTree::Node *node);

//===----------------------------------------------------------------------===//
// FunctionContext

/// Holds the target basic block for a break and continue label.
/// It has a 1-to-1 correspondence to SemInfoFunction::GotoLabel.
/// Labels can be context dependent - one label can be initialized multiple
/// times if it is defined inside a finally block, because the body of the
/// finally block will be visited and compiled multiple times from different
/// contexts (on normal exit, on exceptional exit, on break/return/etc).
struct GotoLabel {
  BasicBlock *breakTarget = nullptr;
  BasicBlock *continueTarget = nullptr;
  /// A record on the stack defining the closest surrounding try/catch
  /// statement. We need this so we can call the finally handlers.
  SurroundingTry *surroundingTry = nullptr;
};

/// This struct holds information which is passed down through certain capturing
/// functions, such as arrow functions.
struct CapturedState {
  /// Parents of arrow functions need to capture their "this" parameter so the
  /// arrow function can use it. Normal functions and base class constructors
  /// store their "this" in a variable and record it here, if they contain at
  /// least one arrow function. Derived class constructors maintain a 'checked
  /// this' which is only initialized after a completed call to super(). Arrow
  /// functions always copy their parent's value.
  Variable *thisVal;
  /// Captured value of new target. In ES5 functions and ES6 constructors it is
  /// a Variable with the result of GetNewTargetInst executed at the start of
  /// the function. In ES6 methods it will be initialized to LiteralUndefined.
  /// In arrow functions it is a copy of the parent's capturedState.newTarget.
  Value *newTarget;
  /// Optionally captured value of the eagerly created Arguments object. Used
  /// when arrow functions need to access it.
  Variable *arguments;
  /// 10.2 ECMAScript Function Objects [[HomeObject]]: This is the object whose
  /// [[GetPrototypeOf]] provides the object where super property lookups begin.
  Variable *homeObject = nullptr;
};

// A context structure (pushed/popped within class declarations) for
// conveying info about the current typed class, for use in compiling
// constructors and related implicit methods.
struct TypedClassContext {
  /// The node of the innermost typed class we are compiliing.
  ESTree::ClassLikeNode *node = nullptr;

  /// The type of the innermost typed class we are compiliing.
  flow::ClassType *type = nullptr;

  /// The name of that class. It can be the empty string for a class expression.
  Identifier name{};
};

/// Holds class state.
struct LegacyClassContext {
  /// Variable containing the class constructor of the enclosing class of the
  /// method/constructor being generated, nullptr if none available.
  Variable *constructor;

  /// Variable containing the instance elements initializer closure.
  Variable *instElemInitFuncVar;

  /// Map from a ClassPropertyNode with a computed key to that key's value.
  llvh::DenseMap<ESTree::ClassPropertyNode *, Variable *>
      classComputedFieldKeys{};

  /// First instance private method, or nullptr if there are none. If one
  /// exists, then we will need to stamp the instance with the private instance
  /// brand. The way to get the value of the instance brand is also through this
  /// AST node.
  ESTree::MethodDefinitionNode *firstInstancePrivateMethod{nullptr};

  explicit LegacyClassContext(Variable *cons, Variable *funcVar)
      : constructor(cons), instElemInitFuncVar(funcVar) {}
};

/// Holds per-function state, specifically label tables. Should be constructed
/// on the stack. Upon destruction it automatically restores the previous
/// function context.
class FunctionContext {
  /// Pointer to the "outer" object this is associated with.
  ESTreeIRGen *const irGen_;

  /// Semantic info of the function we are emitting.
  sema::FunctionInfo *const semInfo_;

  /// The old value which we save and will restore on destruction.
  FunctionContext *oldContext_;

  /// As we descend into a new function, we save the state of the builder
  /// here. It is automatically restored once we are done with the function.
  IRBuilder::SaveRestore builderSaveState_;

  /// A vector of labels corresponding 1-to-1 to the labels defined in
  /// \c semInfo_.
  llvh::SmallVector<GotoLabel, 2> labels_;

  /// A map from an AST node to the VariableScope associated with it. This is
  /// used to ensure that if the node is emitted multiple times (due to
  /// unrolling or finally blocks), we don't create multiple scopes. Note that
  /// this is not needed for the function scope, since that is only emitted
  /// once.
  llvh::MapVector<ESTree::Node *, VariableScope *> innerScopes_;

  /// The CreateScopeInst that creates the scope for this function.
  CreateScopeInst *currentScope_{};

 public:
  /// This is the actual function associated with this context.
  Function *const function;

  /// The innermost surrounding try/catch node at any point.
  SurroundingTry *surroundingTry = nullptr;

  /// Superclass of a method being generated, nullptr if none available.
  ESTree::Node *superClassNode_ = nullptr;

  /// Whether this function has already called super() constructor.
  /// TODO: Allow branches with super() calls.
  bool calledSuperConstructor_ = false;

  /// Whether the code being generated is in a loop, including its head.
  bool inLoop = false;

  /// The number of nested contexts in which we are compiling a given AST for
  /// after it has already been compiled. We compile an AST twice when it is
  /// the body of a "finally" handler, or when it is a loop pre-condition.
  ///
  /// This counter is used only for debugging and is checked like a flag. If
  /// it is non-zero, then we will encounter declarations that are already
  /// bound to an IR value.
#ifndef NDEBUG
  unsigned debugAllowRecompileCounter = 0;

  /// Increment \c debugAllowRecompileCounter on entry and restore it on exit.
  class AllowRecompileRAII {
    FunctionContext &outer_;

   public:
    explicit AllowRecompileRAII(FunctionContext &outer) : outer_(outer) {
      ++outer_.debugAllowRecompileCounter;
    }
    ~AllowRecompileRAII() {
      --outer_.debugAllowRecompileCounter;
    }
  };
#else
  class AllowRecompileRAII {
   public:
    explicit AllowRecompileRAII(FunctionContext &) {}
  };
#endif

  /// Stack Register that will hold the return value of the global scope.
  AllocStackInst *globalReturnRegister{nullptr};

  /// A running counter for anonymous closure. We append this number to some
  /// label to create a unique number;
  size_t anonymousLabelCounter{0};

  /// This holds the CreateArguments instruction. We always insert it in the
  /// prologue and delete it in the epilogue if it wasn't used.
  CreateArgumentsInst *createArgumentsInst{};

  /// The instruction loading every parameter. Index 0 is "this", coerced to
  /// object if necessary.
  /// We always generate them in the prologue. The load of "this" is deleted
  /// when emitting the epilogue if not used.
  llvh::SmallVector<Instruction *, 4> jsParams{};

  /// Holds state that needs to be persisted between arrow functions.
  CapturedState capturedState{};

  /// The set of TDZ variables whose declaration initialization has completed.
  /// If a TDZ variable is accessed in its own function before it is
  /// initialized (not present in the set), we can directly throw. If a variable
  /// is accessed in its own function after it is initialized (present in the
  /// set), there is no need for a check.
  ///
  /// In short, this set eliminates all TDZ checks when accessing variables in
  /// their declaring function.
  llvh::DenseSet<Variable *> initializedTDZVars{};

  /// Information about the current enclosing typed class.
  TypedClassContext typedClassContext{};

  /// The scope for the internal variables of the typed classes that are created
  /// at the moment, or null if it is the current scope. Code that uses a class
  /// must be able to reach it.
  CreateScopeInst *typedClassScope{};

  /// Information about the current enclosing legacy class. We make this a
  /// shared_ptr so that we don't copy it by value when we need to enqueue
  /// contained methods for compilation. It is initialized to nullptr here, and
  /// is only set to some heap allocated value at the beginning of generating IR
  /// for a class node. As we generate the IR for the methods of the class, the
  /// shared_ptr is handed out to all of them when enqueuing them for
  /// compilation. Thus, the memory can only be freed once we exit the IR
  /// generation for the top-level class node, and once we finish generating IR
  /// for all of the functions contained within the class node.
  std::shared_ptr<LegacyClassContext> legacyClassContext{nullptr};

  /// Initialize a new function context, while preserving the previous one.
  /// \param irGen the associated ESTreeIRGen object.
  /// \param function the newly created Function IR node.
  /// \param semInfo semantic info obtained from the AST node.
  FunctionContext(
      ESTreeIRGen *irGen,
      Function *function,
      sema::FunctionInfo *semInfo);

  ~FunctionContext();

  /// \return the associated semantic information, asserting that it is
  /// present.
  sema::FunctionInfo *getSemInfo() {
    assert(semInfo_ && "semInfo is not set");
    return semInfo_;
  }

  /// \return the MapVector containing all inner scopes that were made in this
  /// function.
  const llvh::MapVector<ESTree::Node *, VariableScope *> &getInnerScopes() {
    return innerScopes_;
  }

  /// \return true if there is an active typed class context held in this
  /// function context.
  bool hasTypedClassContext() const {
    // The class node is always set when a typed class is encountered, so we
    // can reliably only test this field.
    return typedClassContext.node;
  }

  /// \return true if there is an active legacy class context held in this
  /// function context.
  bool hasLegacyClassContext() const {
    return legacyClassContext != nullptr;
  }

  CreateScopeInst *curScope() const {
    return currentScope_;
  }
  void setCurScope(CreateScopeInst *scope) {
    currentScope_ = scope;
  }

  /// \return the scope for the internal variables of a typed class.
  CreateScopeInst *getTypedClassScope() const {
    return typedClassScope ? typedClassScope : currentScope_;
  }

  /// Generate a unique string that represents a temporary value. The string
  /// \p hint appears in the name.
  Identifier genAnonymousLabelName(const llvh::Twine &hint);

  /// Initialize an empty goto label. All labels in JavaScript a structured, so
  /// a label is guaranteed to be visited and initialized before it is used.
  /// Perhaps surprisingly, a label will be initialized more than once if it is
  /// defined in a finally block, since the statements inside the finally block
  /// will be visited (and compiled) more than once.
  void initLabel(
      ESTree::LabelDecorationBase *LDB,
      BasicBlock *breakTarget,
      BasicBlock *continueTarget) {
    auto &label = labels_[LDB->getLabelIndex()];
    label.breakTarget = breakTarget;
    label.continueTarget = continueTarget;
    label.surroundingTry = surroundingTry;
  }

  /// Get the VariableScope associated with the given \p node, or create one if
  /// it does not exist. \c curScope is used as the parent scope.
  VariableScope *getOrCreateInnerVariableScope(ESTree::Node *node);

  /// Access an already initialized label.
  const GotoLabel &label(ESTree::LabelDecorationBase *LDB) {
    auto &label = labels_[LDB->getLabelIndex()];
    assert(
        (label.breakTarget || label.continueTarget) &&
        "accessing an uninitialized label");
    return label;
  }
};

enum class ControlFlowChange { Break, Continue };

/// A link in the stack of surrounding try/catch statements we are maintaining
/// at any time.
class SurroundingTry {
  FunctionContext *const functionContext_;

 public:
  /// The record of the outer (closest surrounding) try/catch.
  SurroundingTry *const outer;
  /// The surrounding scope of the try/catch statement. This is used to ensure
  /// that finally blocks execute in the same scope.
  CreateScopeInst *const scope;
  /// The lexical scope that matches \c scope, for the debugger. May be null.
  sema::LexicalScope *const lexicalScope;
  /// Whether the try/catch statement is in a loop. A finally block outside of a
  /// loop can also be generated for a statement that leaves the loop.
  bool const inLoop;
  /// The ESTree node defining the try/catch. This is usually a
  /// TryStatementNode, but in some cases that require internal try/catch
  /// statements, it can be something different.
  ESTree::Node *const node;
  /// The catch block of the try statement.
  BasicBlock *catchBlock;
  /// Optional debug location to be used for the TryEnd instruction.
  SMLoc const tryEndLoc{};

  /// \param continueTarget if cfc is Continue, then the target of that
  /// continue, which is used to determine whether to emit 'finally' code in
  /// certain cases such as for-of.
  using GenFinalizerCB = std::function<
      void(ESTree::Node *, ControlFlowChange cfc, BasicBlock *continueTarget)>;

  /// An optional callback that will be invoked to generate the code for the
  /// finalizer.
  GenFinalizerCB genFinalizer{};

  SurroundingTry(
      FunctionContext *functionContext,
      ESTree::Node *node,
      BasicBlock *catchBlock,
      SMLoc tryEndLoc = {},
      GenFinalizerCB genFinalizer = {})
      : functionContext_(functionContext),
        outer(functionContext->surroundingTry),
        scope(functionContext->curScope()),
        lexicalScope(*functionContext->function->getLexicalScope()),
        inLoop(functionContext->inLoop),
        node(node),
        catchBlock(catchBlock),
        tryEndLoc(tryEndLoc),
        genFinalizer(std::move(genFinalizer)) {
    // Push.
    functionContext->surroundingTry = this;
  }

  ~SurroundingTry() {
    // Pop.
    functionContext_->surroundingTry = outer;
  }
};

//===----------------------------------------------------------------------===//
// MaybeRawValue

/// The value of an expression in the form in which it was computed: a
/// JavaScript value or, if the expression has the type i32 or u32 or a union
/// with one of them, possibly a raw integer or a union with one. A raw integer
/// has no sign, so this has the integer type along with it.
class MaybeRawValue {
  /// What the integers in a value are.
  enum class Form { JS, RawInt32, RawUInt32 };

  /// The value and its form, in one word because every expression returns one.
  llvh::PointerIntPair<Value *, 2, Form> value_;

 public:
  /// Create a JavaScript value. This is implicit because most expressions
  /// always give one.
  /* implicit */ MaybeRawValue(Value *value) : value_(value, Form::JS) {}

  /// Create a value in which integers are raw.
  /// \param rawKind the type of the integers, i32 or u32.
  MaybeRawValue(Value *value, flow::TypeKind rawKind)
      : value_(
            value,
            rawKind == flow::TypeKind::Int32 ? Form::RawInt32
                                             : Form::RawUInt32) {
    assert(flow::isIntegerKind(rawKind) && "not an integer type");
  }

  /// \return whether the integers in the value are raw.
  bool isRaw() const {
    return value_.getInt() != Form::JS;
  }

  /// \return the type of the raw integers in the value, i32 or u32.
  /// \pre isRaw().
  flow::TypeKind getRawKind() const {
    assert(isRaw() && "the integers are not raw");
    return value_.getInt() == Form::RawInt32 ? flow::TypeKind::Int32
                                             : flow::TypeKind::UInt32;
  }

  /// \return the value in the form that it has.
  Value *getValue() const {
    return value_.getPointer();
  }
};

//===----------------------------------------------------------------------===//
// LReference

/// This is a utility class that's related to the ES5 Reference type without
/// the runtime semantic parts - https://es5.github.io/#x8.7.
class LReference {
 public:
  enum class Kind {
    /// Elision in destructuring pattern.
    Empty,
    /// Reference to a member expression.
    Member,
    /// Reference to a variable or a global property.
    VarOrGlobal,
    /// Invalid reference. Error has been reported, so it does nothing.
    Error,
    /// Destructuring assignment target.
    Destructuring,
  };

  /// This constructor is used for any non-destructuring LReference.
  LReference(
      Kind kind,
      ESTreeIRGen *irgen,
      bool declInit,
      ESTree::Node *ast,
      Value *base,
      Value *property,
      SMLoc loadLoc,
      Value *thisVal = nullptr,
      Value *withBase = nullptr)
      : kind_(kind),
        irgen_(irgen),
        declInit_(declInit),
        ast_(ast),
        base_(base),
        property_(property),
        thisValue_(thisVal),
        withBase_(withBase),
        loadLoc_(loadLoc) {}

  /// This constructor is used a destructuring LReference.
  LReference(ESTreeIRGen *irgen, bool declInit, ESTree::PatternNode *target)
      : kind_(Kind::Destructuring),
        irgen_(irgen),
        declInit_(declInit),
        ast_(target) {}

  bool isEmpty() const {
    return kind_ == Kind::Empty;
  }

  /// \return the value of the reference, which is raw if it is a variable
  ///   that holds raw integers.
  MaybeRawValue emitLoad();

  /// Store \p value into the reference, in the form that it holds.
  /// \param srcFlowType the Flow type of \p value when the store has no
  ///   ImplicitCheckedCast (destructuring and for-of leaves), so that a flow
  ///   Flow accepts only with a checked cast gets the cast. Null when Flow
  ///   already cast the value, or when its IR type is `any`, which the
  ///   narrow casts anyway.
  void emitStore(MaybeRawValue value, flow::Type *srcFlowType = nullptr);

  /// \return the AST node associated with this LReference.
  ESTree::Node *getNode() const {
    return ast_;
  }

  /// \return true if it is known that \c emitStore() will not have any side
  ///   effects, including exceptions. This is not a sophisticated analysis,
  ///   it only checks for a local variable.
  bool canStoreWithoutSideEffects() const;

  Variable *castAsVariable() const;
  GlobalObjectProperty *castAsGlobalObjectProperty() const;

 private:
  /// Self explanatory.
  Kind kind_;

  /// The associated instance of ESTreeIRGen.
  ESTreeIRGen *irgen_;

  /// This is a declaration initialization, so the TDZ check should be skipped
  /// when storing.
  bool declInit_;

  /// The base AST node.
  ESTree::Node *ast_;

  /// The base of the object, or the variable we load from. Not populated for
  /// Destructuring assignments.
  Value *base_;

  /// The name/value of the field this reference accesses, or null if this
  /// is a variable access. Not populated for Destructuring assignments.
  Value *property_;

  /// Corresponds to [[ThisValue]] in ES15 6.2.5 Reference Record. Only
  /// populated for super references. Not populated for Destructuring
  /// assignments.
  Value *thisValue_;

  /// For a VarOrGlobal behind a `with`, the result of emitWithResolve(),
  /// otherwise null.
  Value *withBase_{nullptr};

  /// Debug position for loads. Must be outside of the union because it has a
  /// constructor.
  SMLoc loadLoc_;

  /// \return a reference to IRGen's builder.
  IRBuilder &getBuilder();

  /// The part of emitStore() for a VarOrGlobal behind a `with`.
  void emitWithStore(Value *value);
};

//===----------------------------------------------------------------------===//
// ESTreeIRGen

/// Holds the required state that ESTreeIRGen needs for private name
/// declarations and usages which refer to functions- methods and accessors.
class PrivateNameFunctionTable {
 public:
  /// All entries in the private name table need to contain at least the class
  /// brand symbol, so this is defined here in a base class.
  struct BaseEntry {
    /// Class brand symbol.
    Variable *classBrand;
    BaseEntry(Variable *classBrand) : classBrand(classBrand) {}
  };
  /// Used for private names that define only a single function (methods or a
  /// single getter/setter.)
  struct SingleFunctionEntry : BaseEntry {
    /// Closure value of function.
    Variable *functionObject;
    SingleFunctionEntry(Variable *classBrand, Variable *functionObject)
        : BaseEntry(classBrand), functionObject(functionObject) {}
  };
  /// Used for private names that define both a getter and setter.
  struct GetterSetterEntry : BaseEntry {
    /// Closure value of the getter.
    Variable *getterFunctionObject;
    /// Closure value of the setter.
    Variable *setterFunctionObject;
    GetterSetterEntry(
        Variable *classBrand,
        Variable *getterFunctionObject,
        Variable *setterFunctionObject)
        : BaseEntry(classBrand),
          getterFunctionObject(getterFunctionObject),
          setterFunctionObject(setterFunctionObject) {}
  };
  // The following fields are declared as a deque so stable pointers can be
  // taken to the elements. The custom data of private name decls will point to
  // individual elements from these deques.
  /// The list of single function entries.
  std::deque<SingleFunctionEntry> singleFunctions;
  /// The list of accessor entries.
  std::deque<GetterSetterEntry> accessors;
};

/// Performs lowering of the JSON ESTree down to Hermes IR.
class ESTreeIRGen {
  friend class FunctionContext;
  friend class LReference;

  using BasicBlockListType = llvh::SmallVector<BasicBlock *, 4>;

  /// The module we are constructing.
  Module *Mod;
  /// Semantic resolution tables.
  sema::SemContext &semCtx_;
  /// Keywords to avoid string content comparisons.
  const Keywords &kw_;
  /// Flow types context.
  flow::FlowContext &flowContext_;
  /// Whether each iteration of a loop has its own variables. Untyped code can
  /// disable it, but typed code always has it, whatever the Context says.
  const bool blockScoping_;
  /// Whether the program has the types i32 or u32. Most have not, and must not
  /// pay for them.
  const bool hasIntegerTypes_;
  /// Lowers Flow types to IR types in the Module's TypeContext.
  FlowTypeLowering flowTypeLowering_;
  /// The root of the ESTree.
  ESTree::Node *Root;
  /// The IRBuilder we use to construct the module.
  IRBuilder Builder;
  /// This points to the current function's context. It is saved and restored
  /// whenever we enter a nested function.
  FunctionContext *functionContext_{};

  /// Make a new CreateScopeInst and update the curScope of the function
  /// context.
  CreateScopeInst *makeNewScope(VariableScope *varScope, Value *parentScope);

  /// Set the curScope of the function context, and update the Builder's current
  /// scope creation ID to match the ID from \p scope.
  void restoreScope(CreateScopeInst *scope);

  /// The type of the key stored in \c compiledEntities_. It is a pair of an
  /// AST node pointer and an extra key, which is a small integer value.
  /// The purpose of the extra key is to enable us to distinguish different
  /// "compiled entities" associated with the same AST node. For example,
  /// "outer" and "inner" generator function.
  using CompiledMapKey = llvh::PointerIntPair<ESTree::Node *, 2>;

  /// An "additional key" when mapping from an AST node to a compiled Value,
  /// used to distinguish between different values that may be associated with
  /// the same node.
  enum class ExtraKey : unsigned {
    // These apply for function-like nodes.
    Normal = 0,
    GeneratorOuter = 1,
    AsyncOuter = 2,
    // These apply for class-like nodes.
    ImplicitClassConstructor = 0,
    ImplicitFieldInitializer = 1,
    ImplicitStaticElementsInitializer = 2,
  };

  /// Map from an AST node to a "compiled entity", which is usually a Function.
  /// This prevents multiple compilation of the same function expression when
  /// we compile the surrounding AST more than once.
  ///
  /// With generators and asyc functions, more than one function can be
  /// associated with the same AST node. We use the "extra key" to distinguish
  /// between the different cases.
  ///
  /// Initially we create an empty (forward-declared) Function and associate
  /// it with the AST in this map. It is also added to the compilation queue,
  /// so it is eventually compiled.
  llvh::DenseMap<CompiledMapKey, Value *> compiledEntities_{};

  /// Data about the IR representation of a class type.
  struct ClassConstructorInfo {
    /// Constructor function for the class.
    /// Used for populating Construct targets
    Function *constructorFunc;

    /// The variable containing the ".prototype" object, used as the vtable.
    Variable *homeObjectVar;

    /// The variable containing the closure of constructorFunc. For a class
    /// declaration, it is the variable of its name.
    Variable *constructorVar;

    /// The variable containing the closure of the constructor of the superclass
    /// for super() calls. Null if there is no superclass, or if both classes
    /// are declarations, which evaluate the superclass expression again.
    Variable *superConstructorVar;

    /// Whether the class is an expression. Then its value is not the closure of
    /// constructorFunc, but that of another function (see
    /// ClassExpressionFactory).
    bool isExpression;

    /// Whether the constructor, or the one that an implicit constructor passes
    /// its arguments to, reads 'arguments'.
    bool readsArguments;

    ClassConstructorInfo(
        Function *constructorFunc,
        Variable *homeObjectVar,
        Variable *constructorVar,
        Variable *superConstructorVar,
        bool isExpression,
        bool readsArguments)
        : constructorFunc(constructorFunc),
          homeObjectVar(homeObjectVar),
          constructorVar(constructorVar),
          superConstructorVar(superConstructorVar),
          isExpression(isExpression),
          readsArguments(readsArguments) {}
  };

  /// The function that the value of a typed class expression runs.
  ///
  /// The constructor of a typed class takes an instance that its caller
  /// allocated with the layout of the class. Typed code does that, but the
  /// value of a class expression is mostly used through 'any', where 'new'
  /// passes no such instance. So the value does not run the constructor, but
  /// this function. It allocates the instance, passes it to the constructor
  /// with its arguments, and returns it.
  struct ClassExpressionFactory {
    Function *function;

    /// The variable containing the home object of the class.
    Variable *homeObjectVar;
    /// The variable containing the closure of the constructor.
    Variable *constructorVar;

    /// The variable containing the last new.target.prototype that was not the
    /// home object, and the variable containing the parent that the factory
    /// made for its instances. Both contain the home object at first.
    Variable *foreignPrototypeVar;
    Variable *foreignParentVar;
  };

  /// Map from the type of a class expression to its factory.
  llvh::DenseMap<flow::ClassType *, ClassExpressionFactory>
      classExpressionFactories_{};

  /// Map from a class type to IR information about the class.
  llvh::DenseMap<flow::ClassType *, ClassConstructorInfo> classConstructors_{};

  struct ClassFieldInitInfo {
    // For classes with field initializations:
    //  * The Function for the implicit field init function.
    Function *fieldInitFunction{};
    //  * The variable that holds the closure value of the implicit field init
    //    function.
    Variable *fieldInitFunctionVar{};

    ClassFieldInitInfo() = default;
  };

  /// Map from a class type to information related to field initializations for
  /// the class.
  llvh::DenseMap<flow::ClassType *, ClassFieldInitInfo> classFieldInitInfo_{};

  /// Handles any methods that were not overridden on typed classes.
  /// This includes @Hermes.final annotated methods, as well as methods that
  /// simply have no known overrides.
  ///
  /// Map from a field on the home object to the IR function that it is
  /// guaranteed to be, if any.
  llvh::DenseMap<const flow::ClassType::Field *, Function *>
      nonOverriddenMethods_{};

  /// Map from a Variable-backed method Decl to the Function.
  /// Used for direct call optimization, because closures will not live on the
  /// home object and will instead have an associated Variable and Decl.
  llvh::DenseMap<sema::Decl *, Function *> declFunctions_{};

  /// Internal variables created during legacy class compilation.
  /// These need to be cached so they can be reused when the same class
  /// is compiled multiple times (e.g., in a finally block).
  struct LegacyClassVars {
    /// Variable holding the class constructor object.
    Variable *classVar{nullptr};
    /// Variable holding the class prototype object.
    Variable *prototypeVar{nullptr};
    /// Variable holding the instance elements initializer closure.
    /// May be nullptr if there are no instance elements.
    Variable *instElemInitFuncVar{nullptr};
    /// Variable holding the static private brand (for static private methods).
    Variable *staticBrand{nullptr};
    /// Variable holding the instance private brand (for instance private
    /// methods).
    Variable *instanceBrand{nullptr};
    /// Map from computed property nodes to their key variables.
    llvh::DenseMap<ESTree::ClassPropertyNode *, Variable *> computedFieldKeys{};

    LegacyClassVars() = default;
    LegacyClassVars(Variable *cls, Variable *proto)
        : classVar(cls), prototypeVar(proto) {}
  };

  /// Map from a class AST node to its internal variables. References to these
  /// must stay valid when classes in the class, for example in a computed key,
  /// are added.
  std::unordered_map<ESTree::ClassLikeNode *, LegacyClassVars>
      legacyClassVars_{};

  /// Map from an object literal with methods or accessors to the variable that
  /// holds the object, which is their home object. Like in a class, it has to
  /// be reused if the literal is compiled multiple times (e.g., in a finally
  /// block or a loop condition), because the methods are only compiled once.
  /// The variable is in a scope of the literal if it is in a loop and a method
  /// may use `super`.
  llvh::DenseMap<ESTree::ObjectExpressionNode *, Variable *>
      objectLiteralVars_{};

  /// A queue of "entities" that have been forward declared and mapped in
  /// \c compiledEntities_, but need to be actually compiled. This makes the
  /// compiler non-recursive.
  std::deque<std::function<void()>> compilationQueue_{};

  /// "default", the name of the default export of a module.
  const Identifier identDefaultExport_;

  /// Generate a unique string that represents a temporary value. The string \p
  /// hint appears in the name.
  Identifier genAnonymousLabelName(const llvh::Twine &hint) {
    return curFunction()->genAnonymousLabelName(hint);
  }

  /// Generate a unique string that represents a temporary value. The string \p
  /// hint appears in the name.
  Identifier genAnonymousLabelName(Identifier hint) {
    return genAnonymousLabelName(hint.isValid() ? hint.str() : "anonymous");
  }

  /// Convert a property key node to its JavaScript string representation.
  static llvh::StringRef propertyKeyAsString(
      llvh::SmallVectorImpl<char> &storage,
      ESTree::Node *Key);

 public:
  explicit ESTreeIRGen(
      Module *M,
      sema::SemContext &semCtx,
      flow::FlowContext &flowContext,
      ESTree::Node *root);

  /// \return the TypeContext owned by the Module.
  TypeContext &getTypeContext() {
    return Mod->getTypeContext();
  }

  /// Perform IRGeneration for the whole module.
  /// \param topLevelFunctionName the name of the top-level function.
  void doIt(llvh::StringRef topLevelFunctionName);

  /// Perform IRGeneration for the whole module.
  /// \param evalDataInst must not contain a null varScope.
  /// \return the newly generated function.
  Function *doItInScope(EvalCompilationDataInst *evalDataInst);

  /// \return the PrivateNameFunctionTable which is stored in SemContext. Lazily
  /// initialize the table.
  PrivateNameFunctionTable &privateNameTable() {
    if (!semCtx_.customData1) {
      semCtx_.customData1 = std::make_shared<PrivateNameFunctionTable>();
    }
    return *static_cast<PrivateNameFunctionTable *>(semCtx_.customData1.get());
  }

  /// Perform IR generation for a given CJS module.
  void doCJSModule(
      sema::SemContext &semContext,
      uint32_t segmentID,
      uint32_t id,
      llvh::StringRef filename);

  /// Perform IR generation for a single lazy function, potentially adding more
  /// Functions to the Module.
  /// \param lazyFunc the lazy function for which to generate new IR.
  /// \return a newly created IR Function to replace the lazy function.
  Function *doLazyFunction(Function *lazyFunc);

  /// Generate a function which immediately throws the specified SyntaxError
  /// message.
  Function *genSyntaxErrorFunction(
      Module *M,
      Identifier originalName,
      SMRange sourceRange,
      llvh::StringRef error);

 private:
  /// @name statements
  /// @{

  /// \brief Perform IRGen for \p body, which can be the body of a function or
  /// the top-level of a program.
  void genBody(ESTree::NodeList &Body);

  /// Generate code for the statement \p Stmt.
  void genStatement(ESTree::Node *stmt);

  /// Wrapper of genExpression. If curFunction()->globalReturnRegister is
  /// set, stores the expression value into it.
  void genExpressionWrapper(ESTree::Node *expr);

  void genVariableDeclaration(ESTree::VariableDeclarationNode *declaration);
  void genVariableDeclarator(
      ESTree::NodeLabel kind,
      ESTree::VariableDeclaratorNode *declarator);

  void genIfStatement(ESTree::IfStatementNode *IfStmt);

  /// Generate IR for a `with` statement.
  void genWithStatement(ESTree::WithStatementNode *W);

  /// Search the objects of the `with` statements between the reference \p id
  /// and its declaration.
  /// \return the first object having a binding for the name, or undefined if
  ///   none has it, so \p id refers to its declaration. If \p id is not behind
  ///   a `with`, return nullptr without generating any code.
  Value *emitWithResolve(ESTree::IdentifierNode *id);

  /// Load \p id, for which emitWithResolve() returned the non-null
  /// \p withBase: from \p withBase, or by \p emitDirect if it is undefined.
  Value *emitWithLoad(
      ESTree::IdentifierNode *id,
      Value *withBase,
      llvh::function_ref<Value *()> emitDirect);
  void genReturnStatement(ESTree::ReturnStatementNode *RetStmt);
  /// Generate the right side of a for-in or for-of loop. It has another
  /// environment than the iterations, but they can use the typed classes that
  /// it creates. So put the internal variables of these classes in \p
  /// outerScope, the scope around the loop.
  Value *genLoopHeadExpression(ESTree::Node *expr, CreateScopeInst *outerScope);

  void genForInStatement(ESTree::ForInStatementNode *ForInStmt);
  void genForOfStatement(ESTree::ForOfStatementNode *forOfStmt);
  void genForOfFastArrayStatement(
      ESTree::ForOfStatementNode *forOfStmt,
      flow::Type *arrayType);
  void genAsyncForOfStatement(ESTree::ForOfStatementNode *forOfStmt);

  /// Initialize the variables of a for-in or for-of loop at the start of an
  /// iteration to the same values as emitScopeDeclarations(), if the program
  /// can read them before the loop assigns them.
  /// \param left the left side of the loop.
  /// \param scope the scope that declares the variables, or null.
  /// \param isNewScope whether the current scope was created for this
  ///   iteration, because a closure in the loop can capture the variables.
  void initIterationVariables(
      ESTree::Node *left,
      sema::LexicalScope *scope,
      bool isNewScope);

  void genWhileLoop(ESTree::WhileStatementNode *loop);
  void genDoWhileLoop(ESTree::DoWhileStatementNode *loop);

  /// A conservative check of whether the AST tree \p tree captures any
  /// variables. This simply checks whether the expression creates any closures.
  bool treeDoesNotCapture(ESTree::Node *tree);
  /// Compile a for-loop.
  void genForLoop(ESTree::ForStatementNode *loop);
  /// General case for compiling a for loop which may have captures in the
  /// init/test/update expressions.
  void genScopedForLoop(ESTree::ForStatementNode *loop);

  void genSwitchStatement(ESTree::SwitchStatementNode *switchStmt);

  /// Check if all cases values are constant and stores them in
  /// \p casdeLiterals. The default case, if present, is stored as nullptr, to
  ///     maintain the ordering of the cases.
  /// \returns true if all cases are constant.
  bool areAllCasesConstant(
      ESTree::SwitchStatementNode *switchStmt,
      llvh::SmallVectorImpl<Literal *> &caseLiterals);

  /// Generate IR Switch statements when all case tests are constant.
  void genConstSwitchStmt(
      ESTree::SwitchStatementNode *switchStmt,
      llvh::SmallVectorImpl<Literal *> &caseLiterals);

  void genImportDeclaration(ESTree::ImportDeclarationNode *importDecl);

  void genExportNamedDeclaration(
      ESTree::ExportNamedDeclarationNode *exportDecl);
  void genExportDefaultDeclaration(
      ESTree::ExportDefaultDeclarationNode *exportDecl);
  void genExportAllDeclaration(ESTree::ExportAllDeclarationNode *exportDecl);

  void genClassDeclaration(ESTree::ClassDeclarationNode *node);

  /// Generate IR for a class expression, typed or legacy.
  Value *genClassExpression(
      ESTree::ClassExpressionNode *node,
      Identifier nameHint);

  /// Generate IR for the typed class \p node of type \p classType.
  /// \param className the name of the class.
  /// \param decl the declaration to store the class value in, null for a class
  ///   expression without a name.
  /// \return the class value.
  Value *genTypedClassLike(
      ESTree::ClassLikeNode *node,
      flow::ClassType *classType,
      Identifier className,
      sema::Decl *decl);

  /// Generate the factory of the class expression of the current typed class
  /// context, or find it if the expression was compiled before.
  /// \param constructor the function of its constructor.
  ClassExpressionFactory getClassExpressionFactory(Function *constructor);

  /// Emit a check that \p superClass, the value of a variable that a class
  /// extends, is the class \p superInfo that it has in its type. The value can
  /// be a subclass of that one, whose constructor cannot initialize an instance
  /// of the class, or an older evaluation of \p superInfo.
  void emitSuperClassCheck(
      Value *superClass,
      const ClassConstructorInfo &superInfo);

  /// Create a hidden Variable of \p type for the current typed class context in
  /// the current scope. Its name is that of the class and \p suffix.
  Variable *createTypedClassVar(llvh::StringRef suffix, Type type);

  /// \return the ClassConstructorInfo::readsArguments of the current typed
  ///   class.
  bool typedConstructorReadsArguments();

  /// \return the type of the constructor that defines the parameters of
  /// the constructor of \p classType: its explicit constructor, or that of its
  /// nearest ancestor that has one. Null if there is none.
  static flow::TypedFunctionType *nearestConstructorType(
      flow::ClassType *classType);

  /// Declare in \p func, which forwards its arguments, the parameters
  /// \p ctorType takes, none if it is null, and append their values to
  /// \p args.
  /// \return true if \p ctorType has a rest parameter, so \p args does not
  ///   have all arguments.
  bool declareForwardedParams(
      Function *func,
      flow::TypedFunctionType *ctorType,
      CallInst::ArgumentList &args);

  /// Call the constructor \p callee and forward the arguments of the current
  /// function to it.
  /// \param target the function of \p callee if known, or the empty sentinel.
  /// \param args the arguments, unless \p forwardAll is set. Then exactly the
  ///   arguments of the current function are passed.
  void emitForwardingConstructorCall(
      Value *callee,
      Value *target,
      Value *newTarget,
      Value *thisVal,
      const CallInst::ArgumentList &args,
      bool forwardAll);

  // Assumes that the class of the current class context has no
  // explicit constructor.  The \p consName argument is the
  // constructor name for that class.  If the class has a superclass,
  // \p superClass is non-null and is a reference to that class.
  // Generates code for the implicit constructor, and emits and
  // returns the instruction to create a closure object for it.
  CreateFunctionInst *genTypedImplicitConstructor(
      const Identifier &consName,
      Value *superClass);

  /// \return the signature of the implicit constructor of \p classType: its
  /// `this` is the class instance, its parameters and rest are those of
  /// \p superCtor, the nearest ancestor's explicit constructor (none if it
  /// is null), and it returns undefined.
  Type implicitConstructorSignature(
      flow::ClassType *classType,
      flow::TypedFunctionType *superCtor);

  /// Generate IR for a legacy class declaration. This just forwards into
  /// genLegacyClassLike.
  void genLegacyClassDeclaration(ESTree::ClassDeclarationNode *node);

  /// Generate IR for a legacy class expression. This just forwards into
  /// genLegacyClassLike. If \p computedName is non-null, it is a property key
  /// value used to set the class constructor's name before class elements and
  /// static initializers are evaluated.
  Value *genLegacyClassExpression(
      ESTree::ClassExpressionNode *node,
      Identifier nameHint,
      Value *computedName = nullptr);

  /// Generate IR for the anonymous class expression \p node, the value of a
  /// property whose computed key is \p computedName, the way genExpression()
  /// would, but name the class \p computedName before its elements and static
  /// initializers are evaluated.
  Value *genComputedNameClassExpression(
      ESTree::ClassExpressionNode *node,
      Value *computedName);

  /// Generate IR for legacy classes or declarations. This iterates through the
  /// entire class body and processes each class element. If \p computedName is
  /// non-null, it is a property key value used to set the class constructor's
  /// name before class elements and static initializers are evaluated.
  CreateClassInst *genLegacyClassLike(
      ESTree::ClassLikeNode *classNode,
      Identifier nameHint,
      Value *computedName = nullptr);

  /// Generate IR for a direct call to super.
  Value *genLegacyDirectSuper(ESTree::CallExpressionNode *call);

  /// Generate IR for `this` in a derived legacy class constructor.
  Value *genLegacyDerivedThis();

  /// Generate IR for a `return` statement in a base legacy class constructor.
  /// This ensures that the returned value is an object.
  Value *genLegacyBaseConstructorRet(
      ESTree::ReturnStatementNode *node,
      Value *returnValue);

  /// Generate IR for a `return` statement in a derived legacy class
  /// constructor. This makes sure that \p returnValue is undefined or an
  /// object, and performs the checks on `this` when required.
  /// This corresponds mostly closely with ES15 10.2.2 [[Construct]].
  Value *genLegacyDerivedConstructorRet(
      ESTree::ReturnStatementNode *node,
      Value *returnValue);

  /// Generate function code for a function that initializes all instance
  /// elements in a legacy class.
  NormalFunction *genLegacyInstanceElementsInit(
      ESTree::ClassLikeNode *legacyClassNode,
      Variable *homeObjectVar,
      const Identifier &consName);

  /// Initialize the capturedState `this` for use in a base class constructor by
  /// creating a Variable for it and creating the new object.
  void emitLegacyBaseClassThisInit();

  /// Emit IR to invoke the instance elements initializer function for a legacy
  /// class.
  void emitLegacyInstanceElementsInitCall();

  /// Generate function code for a function that initializes all static elements
  /// in a legacy class.
  NormalFunction *genStaticElementsInitFunction(
      ESTree::ClassLikeNode *legacyClassNode,
      const Identifier &consName);

  /// Generate the function code for the implicit constructor of a legacy class.
  /// \param superClassNode is non-null for constructors of a derived class.
  NormalFunction *genLegacyImplicitConstructor(
      ESTree::ClassLikeNode *classNode,
      const Identifier &className,
      ESTree::Node *superClassNode);

  /// Allocate an instance of the typed class \p classType, which is a fast
  /// array if the class derives from Array.
  /// \param homeObject the home object of the class.
  Value *emitTypedInstanceAllocation(
      flow::ClassType *classType,
      Value *homeObject);

  /// \return true if constructing an instance of \p classType must call its
  ///   constructor: it is explicit, performs field initializations or has a
  ///   super class to forward to.
  bool needsTypedConstructorCall(flow::ClassType *classType) const {
    return classType->getConstructorType() || classType->getSuperClass() ||
        classFieldInitInfo_.count(classType);
  }

  /// Emit code to allocate an empty instance or home object of the specified
  /// class and return it.
  /// \param parent the parent object of the newly allocated class, nullptr to
  /// default to the Object prototype.
  /// \param propertiesEnumerable whether properties are enumerable. Set to
  ///   false for home objects (class prototypes with methods).
  /// \param ofClassExpression whether this is the home object of a class
  ///   expression. Untyped code uses it, so like in an untyped class the
  ///   methods that the class declares cannot be constructed, and it has a
  ///   property 'constructor', after the slots of its layout. The caller must
  ///   set that one to the class value.
  Value *emitTypedClassAllocation(
      flow::ClassType *classType,
      Value *parent,
      bool propertiesEnumerable,
      bool ofClassExpression = false);

  /// \return whether a variable of type \p type that is not assigned yet has a
  ///   value.
  bool hasDefaultInitValue(flow::Type *type);

  /// Return the default init value for the specified type.
  Value *getDefaultInitValue(flow::Type *type);

  /// The IR type of a Variable and the value that it starts with. For i32, u32
  /// and unions with them, both are raw (see rawTypeOf()).
  struct VariableStorage {
    Value *initValue;
    Type type;
  };

  /// \return how a Variable of the Flow type \p type is stored. It starts with
  ///   the default value of its type, like a field. If there is none, which is
  ///   the case for object types and symbol, it starts uninitialized, and
  ///   emitLoad() checks it.
  VariableStorage getTypedStorage(flow::Type *type);

  /// \return how the Variable of \p decl is stored. In typed mode this follows
  ///   from its declared type. Otherwise it is an 'any' that starts as
  ///   undefined, or as empty if \p tdz is set. There is no TDZ in typed mode.
  VariableStorage getVariableStorage(sema::Decl *decl, bool tdz);

  /// \return the type of the Variable of \p decl if it is always stored to
  ///   before anything can read it, like a function declaration.
  Type getAssignedVariableType(sema::Decl *decl);

  /// Store \p init into the Variable backing class member \p decl, creating it
  /// in the current scope with name \p name and type \p type if needed.
  /// \return the Variable
  Variable *defineClassMemberVar(
      sema::Decl *decl,
      Identifier name,
      Type type,
      Value *init);

  /// Store \p value into the existing Variable backing class member \p decl.
  /// \return the Variable.
  Variable *storeClassMemberVar(sema::Decl *decl, Value *value);

  /// Create all Variables backing the members of the typed class \p classDecl
  /// that live in Variables (static elements, final/private/accessor methods,
  /// generic method specializations), initialize them to their defaults, and
  /// bind them to their Decls. The closures themselves are stored later, when
  /// the class declaration is emitted.
  /// Must be called at the top of the enclosing scope.
  void declareTypedClassMemberVars(sema::Decl *classDecl);

  /// Convert a Flow type into an IR type (see FlowTypeLowering).
  Type flowTypeToIRType(flow::TypeInfo *flowType) {
    return flowTypeLowering_.lower(flowType);
  }
  /// Convert a Flow type into an IR type (see FlowTypeLowering).
  Type flowTypeToIRType(flow::Type *flowType) {
    return flowTypeLowering_.lower(flowType);
  }

  /// @}

  /// @name Raw integers
  /// Values of the types i32 and u32, and of unions with them, are raw in
  /// variables and while they are computed. Everywhere else they are JavaScript
  /// values.
  /// @{

  /// \return i32 or u32 if raw integers represent the numbers of \p type: it is
  ///   that type, or a union with it in which no other part has a number, not
  ///   even one that is hidden in `any` or `c_ptr`. Otherwise none, also if
  ///   \p type is null.
  OptValue<flow::TypeKind> integerKindOf(flow::Type *type) {
    if (LLVM_LIKELY(!hasIntegerTypes_)) {
      assert(
          !(type && flow::isIntegerKind(type->info->getKind())) &&
          "the checker has not recorded the integer types");
      return llvh::None;
    }
    return integerKindOfSlowPath(type);
  }

  /// integerKindOf() for a program with integer types.
  OptValue<flow::TypeKind> integerKindOfSlowPath(flow::Type *type);

  /// \return whether every number that \p type allows, if any, is in the range
  ///   of the integer type \p kind: it comes from that type, or from a number
  ///   literal in its range. A value of the type can still be another number,
  ///   see isLiteralInSource().
  bool onlyHasIntegersOf(flow::Type *type, flow::TypeKind kind);

  /// \return whether the value of \p node is a number literal in it, also one
  ///   that it selects, like `c ? 1 : 0`. Only then the types of number
  ///   literals say what the value is. A variable of such a type can hold any
  ///   number, because a cast from `any` does not check which one it is.
  bool isLiteralInSource(ESTree::Node *node);

  /// \return whether the value of \p node is an integer of the type \p kind for
  ///   certain: it has that type, or is a number literal in its range.
  bool isIntegerOperand(ESTree::Node *node, flow::TypeKind kind);

  /// \return the IR type of a variable of type \p type: with raw integers if
  ///   integerKindOf() is one, and the usual one otherwise.
  Type rawTypeOf(flow::Type *type) {
    Type irType = flowTypeToIRType(type);
    return integerKindOf(type) ? getTypeContext().numberToBits32(irType)
                               : irType;
  }

  /// \return \p value as a JavaScript value.
  Value *toJS(MaybeRawValue value) {
    return value.isRaw() ? rawToJS(value.getValue(), value.getRawKind())
                         : value.getValue();
  }

  /// \return the JavaScript value of \p value, which is a raw integer of the
  ///   integer type \p kind, a union with one, or a value that is no number.
  Value *rawToJS(Value *value, flow::TypeKind kind) {
    return kind == flow::TypeKind::Int32 ? Builder.createSBitsToNumber(value)
                                         : Builder.createUBitsToNumber(value);
  }

  /// \return \p value with raw integers.
  /// \pre the numbers in \p value are integers. They are not checked.
  Value *toRaw(MaybeRawValue value) {
    return value.isRaw() ? value.getValue()
                         : Builder.createNumberToBits(value.getValue());
  }

  /// \return \p value with raw integers. Its Flow type only allows integers of
  ///   type \p kind, see onlyHasIntegersOf(). If the IR type allows other
  ///   numbers, this checks the value like a cast, which can create blocks.
  Value *toCheckedRaw(MaybeRawValue value, flow::TypeKind kind);

  /// Cast \p value to a type with the integer type \p kind, and throw a
  /// TypeError if it does not fit: a value of another type, or a number that is
  /// no integer in the range. -0 becomes 0.
  /// This can create blocks, so the insertion block can change.
  /// \param target the IR type to cast to, for JavaScript values.
  /// \return the value, in either form.
  MaybeRawValue
  castToInteger(MaybeRawValue value, Type target, flow::TypeKind kind);

  /// Emit `+`, `-` or `*` on raw integers of type \p kind. If overflow is
  /// checked, throw a TypeError if the result is not in the range of the type.
  /// \param op the operator, a kind of BinaryOperatorInst.
  Value *emitIntegerArithmetic(
      ValueKind op,
      Value *left,
      Value *right,
      flow::TypeKind kind);

  /// Emit unary `-` on the raw integer \p value of type \p kind, like
  /// emitIntegerArithmetic().
  Value *emitIntegerNegation(Value *value, flow::TypeKind kind);

  /// Throw a TypeError if overflow is checked and the raw integer \p result of
  /// type \p kind is not equal to the number \p exact, the result of the same
  /// operation on numbers.
  void checkIntegerOverflow(Value *result, Value *exact, flow::TypeKind kind);

  /// Throw a TypeError with the message \p message if \p condition is true, and
  /// continue in a new block otherwise.
  void emitThrowTypeErrorIf(Value *condition, llvh::StringRef message);

  /// @}

  /// @name Operators on i32 and u32
  /// @{

  /// Generate \p bin if it can compute or compare integers, or if it is a bit
  /// operation, whose operands can compute with integers without a check for
  /// overflow. This is only for a program with integer types.
  /// \param rawKind the integer type of the result, if any.
  /// \return the result, or null if nothing was generated.
  MaybeRawValue tryGenIntegerBinary(
      ESTree::BinaryExpressionNode *bin,
      OptValue<flow::TypeKind> rawKind);

  /// Generate the operator \p op, whose result has the integer type \p kind.
  /// \param op a kind of BinaryOperatorInst.
  /// \param loadedLeft the value of \p left, if it is the target of a compound
  ///   assignment and was already loaded. Otherwise null, and this generates
  ///   it.
  MaybeRawValue genIntegerOperation(
      ValueKind op,
      ESTree::Node *left,
      const MaybeRawValue *loadedLeft,
      ESTree::Node *right,
      flow::TypeKind kind);

  /// Generate the operators `+` and `-` in \p chain, in which each one is the
  /// left operand of the next. Each has its own type, so `i + 1 - n` starts
  /// with an operation on integers.
  /// \param rawKind the integer type of the last one, if any.
  MaybeRawValue genIntegerChain(
      llvh::ArrayRef<ESTree::BinaryExpressionNode *> chain,
      OptValue<flow::TypeKind> rawKind);

  /// Generate the comparison \p op of \p left and \p right if it can be done on
  /// raw integers: both have the same integer type, or one is a literal in the
  /// range of the other, or one is null or undefined.
  /// \param op a kind of BinaryOperatorInst.
  /// \return the result, or null if nothing was generated.
  Value *
  tryGenRawComparison(ValueKind op, ESTree::Node *left, ESTree::Node *right);

  // An operand of a bit operation. If it is `+`, `-`, `*` or unary `-`, or such
  // an operation with others as its operands, the bit operation gets the same
  // as in JavaScript, and none of them is checked for overflow. That is how
  // programs write arithmetic that wraps, as in `(h * 31 + c) | 0`.

  /// Generate the number \p operand, an operand of a bit operation on raw
  /// integers.
  /// \return the raw integer that ToInt32 makes of it.
  Value *genRawBitOperand(ESTree::Node *operand);

  /// Generate \p operand, an operand of a bit operation on JavaScript values.
  /// \return the JavaScript value.
  Value *genNumberBitOperand(ESTree::Node *operand);

  /// \return a bound for the magnitude of the number \p node, an operand of a
  ///   bit operation. If there is one, it can be computed on raw integers.
  IntegerBound getIntegerBound(ESTree::Node *node);

  /// Generate \p node, a number in an operand of a bit operation, modulo 2^32.
  /// \pre \p node has an integer bound, or is no arithmetic.
  Value *genWrappingArithmetic(ESTree::Node *node);

  /// Generate \p node, a part of an operand of a bit operation, as a JavaScript
  /// value, and compute integers on doubles.
  Value *genDoubleArithmetic(ESTree::Node *node);

  /// @}

 private:
  /// @name expressions
  /// @{

  /// Optionally emit a checked cast if the IR value type does not match
  /// \p flowType. \p loc supplies the location for the cast and any
  /// diagnostic. \p srcFlowType, if not null, is the Flow type of a value
  /// stored without an ImplicitCheckedCast into a slot of type \p flowType:
  /// if Flow accepts that flow only with a checked cast, the value gets the
  /// cast even when its IR type is not a superset of the slot's.
  /// A cast to an integer type can create blocks (see castToInteger()).
  Value *narrowToFlowType(
      Value *value,
      flow::Type *flowType,
      ESTree::Node *loc,
      flow::Type *srcFlowType = nullptr);

  /// The same for a value that has no AST node of its own.
  Value *narrowToFlowType(
      Value *value,
      flow::Type *flowType,
      SMRange errorRange,
      SMLoc debugLoc,
      flow::Type *srcFlowType);

  /// Convert \p value to the form in which a variable of type \p flowType holds
  /// it, and optionally emit a checked cast like narrowToFlowType(), which
  /// describes the parameters.
  /// \return a value with raw integers if \p flowType has them, and a
  ///   JavaScript value otherwise.
  Value *narrowForVariable(
      MaybeRawValue value,
      flow::Type *flowType,
      SMRange errorRange,
      SMLoc debugLoc,
      flow::Type *srcFlowType) {
    if (LLVM_LIKELY(!hasIntegerTypes_)) {
      return narrowToFlowType(
          value.getValue(), flowType, errorRange, debugLoc, srcFlowType);
    }
    return narrowForVariableSlowPath(
        value, flowType, errorRange, debugLoc, srcFlowType);
  }

  /// narrowForVariable() for a program with integer types.
  Value *narrowForVariableSlowPath(
      MaybeRawValue value,
      flow::Type *flowType,
      SMRange errorRange,
      SMLoc debugLoc,
      flow::Type *srcFlowType);

  /// Optionally emit a checked cast if the IR value type does not match the
  /// Flow type of the specified expression.
  /// This is called automatically by genExpression() but may need to be used
  /// manually in some rare cases.
  Value *enforceExprType(Value *value, ESTree::Node *expr);

  /// Optionally emit a checked cast if the IR value type does not match the
  /// Flow type of the variable \p id refers to. Used for stores that have no
  /// RHS expression node of their own (destructuring, for-in/of), where
  /// enforceExprType has nothing to narrow against. \p srcFlowType is as in
  /// narrowToFlowType.
  /// \return the value in the form that the variable holds.
  Value *enforceDeclType(
      MaybeRawValue value,
      ESTree::IdentifierNode *id,
      flow::Type *srcFlowType = nullptr);

  /// Generate IR for the expression \p Expr. Emit a checked cast if the Flow
  /// type of the expression doesn't match the compiled IR type.
  /// The result is always a JavaScript value.
  /// \p nameHint is used to provide names for anonymous functions.
  /// We currently provide names for functions that are assigned to a variable,
  /// or functions that are assigned to an object key. These are a subset of
  /// ES6, but not all of it.
  /// WARNING: Do not call this for function expressions that are methods on
  /// classes or object literals, because it passes nullptr as the parent of the
  /// FunctionExpressionNode.
  Value *genExpression(ESTree::Node *expr, Identifier nameHint = Identifier{});

  /// genExpression() for a program with integer types.
  Value *genExpressionSlowPath(ESTree::Node *expr, Identifier nameHint);

  /// Like genExpression(), but the result has the form in which the expression
  /// computes it. This is for all places that can take either form.
  /// \param rawKind the integer type of the enclosing expression, for one that
  ///   passes on the value of \p expr, such as `c ? u : 5`. The numbers in
  ///   \p expr must be of this type (see onlyHasIntegersOf()). It is used if
  ///   \p expr has no integer type itself.
  MaybeRawValue genMaybeRawExpression(
      ESTree::Node *expr,
      Identifier nameHint = Identifier{},
      OptValue<flow::TypeKind> rawKind = llvh::None) {
    if (LLVM_LIKELY(!hasIntegerTypes_))
      return genExpression(expr, nameHint);
    return genMaybeRawExpressionSlowPath(expr, nameHint, rawKind);
  }

  /// genMaybeRawExpression() for a program with integer types.
  MaybeRawValue genMaybeRawExpressionSlowPath(
      ESTree::Node *expr,
      Identifier nameHint,
      OptValue<flow::TypeKind> rawKind);

  /// Generate \p expr for a place that needs raw integers of type \p rawKind.
  /// \pre onlyHasIntegersOf() is true for the type of \p expr.
  /// \return a raw integer, a union with one, or a value that is no number.
  Value *genRawExpression(
      ESTree::Node *expr,
      flow::TypeKind rawKind,
      Identifier nameHint = Identifier{}) {
    return toCheckedRaw(
        genMaybeRawExpression(expr, nameHint, rawKind), rawKind);
  }

  /// The part of \c genExpression and \c genMaybeRawExpression that generates
  /// the expression, without the checked cast. Nothing else calls it.
  /// \param rawKind the integer type of \p expr or, if it has none and passes
  ///   on the value of an operand, of the enclosing expression.
  MaybeRawValue _genExpressionImpl(
      ESTree::Node *expr,
      Identifier nameHint,
      OptValue<flow::TypeKind> rawKind);

  /// Generate \p argument, and cast it to the type of the cast node \p node.
  MaybeRawValue genCheckedCast(
      ESTree::Node *node,
      ESTree::Node *argument,
      Identifier nameHint);

  /// Cast \p value to \p type, and throw a TypeError if it does not fit.
  MaybeRawValue emitCheckedCast(MaybeRawValue value, flow::Type *type);

  /// Generate an expression and perform a conditional branch depending on
  /// whether it evaluates to true or false (or optionally, nullish).
  /// \param onNullish when not nullptr, the block to branch to if expr
  ///   is nullish (undefined or null). Note that this supersedes `onFalse` when
  ///   provided. If onNullish is nullptr, then `onFalse` will be branched to
  ///   when expr is nullish, by virtue of boolean coercion.
  void genExpressionBranch(
      ESTree::Node *expr,
      BasicBlock *onTrue,
      BasicBlock *onFalse,
      BasicBlock *onNullish);

  /// Generate IR to push \p element onto the end of \p array. If it is a
  /// SpreadElement, append its result to the end of the array.
  void genFastArrayPush(Value *array, ESTree::Node &element);

  /// Convert the given list of elements in \p list into an array, spreading
  /// SpreadElements as needed.
  /// \p arrayType is the flow::Type of the array, used to find the prototype.
  Value *genFastArrayFromElements(
      ESTree::NodeList &list,
      flow::Type *arrayType);

  /// Convert the given list of elements in \p list into an object with
  /// properties at the element indices given by the tuple type \p tupleType,
  /// so PrLoad can be used to retrieve elements. The result is narrowed to the
  /// lowered \p tupleType.
  Value *genTupleFromElements(
      ESTree::NodeList &list,
      flow::TupleType *tupleType);

  /// Convert the \p input into an array, spreading SpreadElements
  /// using for-or iteration semantics.
  /// Allows sharing spread code between genArrayExpr and genCallExpr.
  Value *genArrayFromElements(ESTree::NodeList &list);

  Value *genObjectExpr(ESTree::ObjectExpressionNode *Expr);

  /// Generate IR for the typed object literal \p Expr.
  Value *genTypedObjectExpr(
      ESTree::ObjectExpressionNode *Expr,
      flow::ExactObjectType *type);

  Value *genArrayExpr(ESTree::ArrayExpressionNode *Expr);
  Value *genCallExpr(ESTree::CallExpressionNode *call);

  /// Generate a direct call to a TypedLib builtin function.
  Value *genBuiltinMethodCall(
      ESTree::CallExpressionNode *call,
      ESTree::FunctionDeclarationNode *builtinDecl);

  Value *emitNativeCall(
      ESTree::CallExpressionNode *call,
      flow::NativeFunctionType *natFuncType);

  /// Generates a call expression in an optional chain.
  /// \param shortCircuitBB the block to jump to upon short circuiting,
  ///    when the `?.` operator is used. If null, this is the outermost
  ///    optional expression in the chain, and will create its own
  ///    shortCircuitBB.
  Value *genOptionalCallExpr(
      ESTree::OptionalCallExpressionNode *call,
      BasicBlock *shortCircuitBB);

  /// Generates the $SHBuiltin compiler intrinsics.
  Value *genSHBuiltin(
      ESTree::CallExpressionNode *call,
      ESTree::IdentifierNode *builtin);

  /// $SHBuiltin.call(fn, thisVal, arg1, arg2, ...)
  /// Calls \c fn with \c thisVal and the specified args.
  Value *genSHBuiltinCall(ESTree::CallExpressionNode *call);

  /// Emit a typed `fn.call(thisArg, arg1, arg2, ...)` invocation as a direct
  /// CallInst, bypassing the property load. \p mem is the
  /// MemberExpression `fn.call` extracted from \c call->_callee.
  Value *genTypedFunctionPrototypeCall(
      ESTree::CallExpressionNode *call,
      ESTree::MemberExpressionNode *mem);

  /// $SHBuiltin.externC({}, function fopen(path: c_ptr, mode: c_ptr): c_ptr)
  /// Import an external C function.
  Value *genSHBuiltinExternC(ESTree::CallExpressionNode *call);

  /// \return whether the $SHBuiltin call \p call has a type, which only the
  ///   FlowChecker sets. Report an error if not.
  /// \param name the name of the builtin, for the error.
  bool requireTypedMode(ESTree::CallExpressionNode *call, llvh::StringRef name);

  /// $SHBuiltin.objectKeys/objectValues/objectEntries(o)
  /// Emit a call to \p builtin, passing the object and the prototype of the
  /// resulting Array<T>, which the builtin needs to create the FastArray.
  /// \p name is the builtin name, used for error messages.
  /// These cover only the *enumerable own* properties of the object, as
  /// Object.keys/values/entries do. Other ways of listing properties (own
  /// non-enumerable, symbols, the prototype chain) do not share this setup
  /// and need their own builtins.
  Value *genSHBuiltinObjectProps(
      ESTree::CallExpressionNode *call,
      BuiltinMethod::Enum builtin,
      llvh::StringRef name);

  /// $SHBuiltin.moduleFactory(modId, factoryFunction)
  /// Process \p factoryFunction as a module initialization function,
  /// for the module with id \p modId.
  Value *genSHBuiltinModuleFactory(ESTree::CallExpressionNode *call);

  /// $SHBuiltin.export(modId, importNameStr, importExp)
  /// For now, this just evaluates to the third argument of \p call.
  Value *genSHBuiltinImport(ESTree::CallExpressionNode *call);

  /// \return true if every spread element in \p arguments spreads a tuple, and
  ///   so the argument list can be expanded statically by
  ///   emitTypedCallArguments(). Note that a list without any spread element
  ///   trivially satisfies this.
  bool canEmitTypedCallArguments(ESTree::NodeList &arguments);

  /// Generate the values of \p arguments into \p args, skipping the first
  /// \p offset arguments. A spread of a tuple is expanded statically into one
  /// PrLoadInst per tuple element; this is the only form of spread supported,
  /// since a tuple is the only spreadable value whose width is known at
  /// compile time.
  /// \pre every argument at or after \p offset that is a spread element
  ///   spreads a tuple, and none of the first \p offset arguments is a spread
  ///   element, since those are consumed positionally by the caller.
  void emitTypedCallArguments(
      ESTree::NodeList &arguments,
      uint32_t offset,
      CallInst::ArgumentList &args);

  /// The function that a call or a tagged template calls.
  struct CalleeResult {
    /// The closure to call.
    Value *callee;
    /// The IR Function if the callee is known to be a specific function, in
    /// which case it is always a closure. Otherwise null.
    Function *target;
    /// The 'this' argument of the call.
    Value *thisVal;
    /// The type of the called function, or null if it is not known.
    flow::BaseFunctionType *funcType;
  };

  /// Evaluate \p callee, the callee of a call or the tag of a tagged template,
  /// and the 'this' that it is called with.
  /// \pre \p callee is not 'super' or a member of $SHBuiltin.
  CalleeResult genCallee(ESTree::Node *callee);

  /// Emits the actual call for \p call, and is used as a helper function for
  /// genCallExpr and genOptionalCallExpr.
  /// \param newTarget the new.target, undefined if not a constructor call.
  /// \return the result value of the call.
  Value *emitCall(
      ESTree::CallExpressionLikeNode *call,
      const CalleeResult &callee,
      Value *newTarget);

  /// Emit a call of \p callee with the values \p args.
  /// \param newTarget the new.target, undefined if not a constructor call.
  CallInst *emitCallWithArgs(
      const CalleeResult &callee,
      Value *newTarget,
      llvh::ArrayRef<Value *> args);

  struct MemberExpressionResult {
    /// Value of the looked up property. It is raw if this is a static field
    /// with raw integers.
    MaybeRawValue result;
    /// The IR Function if the result is known to be a specific function.
    Function *resultFn;
    /// Object the property is being looked up on.
    Value *base;
  };

  enum class MemberExpressionOperation {
    Load,
    Delete,
  };

  /// Generate IR for a member expression.
  /// \param op the operation to perform on the property if it exists.
  ///    If Load, the result is set to the value of the property.
  ///    If Delete, the result is the result of DeletePropertyInst.
  /// \return both the result and the base object.
  MemberExpressionResult genMemberExpression(
      ESTree::MemberExpressionNode *Mem,
      MemberExpressionOperation op);

  /// If the member expression on a typed class refers to a final method,
  /// static field/method, or private method that has been lowered to a scope
  /// variable, return the Decl for it. Only applies to typed classes
  /// (ClassType and ClassConstructorType), returns null for legacy classes.
  sema::Decl *getTypedMemberExpressionDeclIfExists(
      ESTree::MemberExpressionNode *mem);

  /// \return whether the property of the computed member expression \p mem is a
  ///   number, an integer or a number literal. A typed array then uses the
  ///   typed fast-array path.
  bool hasNumberIndex(ESTree::MemberExpressionNode *mem);

  /// Load \p var, the scope variable that \p mem, a member of a typed class,
  /// was lowered to.
  MaybeRawValue emitLoadMemberVariable(
      ESTree::MemberExpressionNode *mem,
      Variable *var);

  /// Try to perform a typed member access, if the information is available.
  /// \param thisValue is the value of `this` when the member expression was
  /// first evaluated. This is only populated in `super` references and selects
  /// `LoadPropertyWithReceiverInst` for untyped `super` loads (for typed
  /// `super` references it equals `baseValue` and is handled by the typed
  /// member paths above).
  MemberExpressionResult emitMemberLoad(
      ESTree::MemberExpressionNode *mem,
      Value *baseValue,
      Value *propValue,
      Value *thisValue = nullptr);
  /// \param thisValue is the value of `this` when the member expression was
  /// first evaluated. This is only populated in `super` references.
  /// \param srcFlowType is as in narrowToFlowType.
  void emitMemberStore(
      ESTree::MemberExpressionNode *mem,
      MaybeRawValue value,
      Value *baseValue,
      Value *propValue,
      Value *thisValue,
      flow::Type *srcFlowType = nullptr);

  /// Load the typed class field \p field out of \p object, IDZ-checking it
  /// when its type has no representable literal default and it is therefore
  /// stored uninitialized.
  /// \param propName the field name, as a string or private name literal.
  Value *emitTypedFieldLoad(
      Value *object,
      const flow::ClassType::Field &field,
      Literal *propName);

  /// emitMemberStore for the specific case where the member is a typed class
  /// field.
  /// \param classType the class containing the field
  /// \param name the field name, without the leading '#' for private fields
  /// \param isPrivate whether the field is a private name
  /// \param object to store into
  /// \param value to store.
  void emitTypedFieldStore(
      flow::ClassType *classType,
      Identifier name,
      bool isPrivate,
      Value *object,
      Value *value);

  /// Look up a field for the given (non-computed) member expression property
  /// in \p classType. Handles both public and private names.
  OptValue<flow::ClassType::FieldLookupEntry> findFieldForMemberProp(
      ESTree::MemberExpressionNode *mem,
      flow::ClassType *classType);

  /// Emit a call to a typed getter method for \p mem. Loads the closure from
  /// \p decl, calls it with \p thisArg, and sets the result type to
  /// \p resultType.
  Value *emitTypedGetterCall(
      ESTree::MemberExpressionNode *mem,
      sema::Decl *decl,
      Value *thisArg,
      flow::Type *resultType);

  /// Emit a call to a typed setter method for \p mem. Loads the closure from
  /// \p decl, calls it with \p thisArg and \p storedValue.
  void emitTypedSetterCall(
      ESTree::MemberExpressionNode *mem,
      sema::Decl *decl,
      Value *thisArg,
      Value *storedValue);

  /// Emit a typed class method closure, store it in the Variable backing
  /// \p decl, and register it for direct call optimization.
  void emitTypedClassMethodClosureStore(
      ESTree::MethodDefinitionNode *method,
      sema::Decl *decl);

  /// Load a member property from a super.property expression inside a typed
  /// class member, i.e. a method or a field initializer.
  /// \p mem must be non-computed with an identifier property.
  /// \pre mem is a typed 'super' load.
  MemberExpressionResult emitTypedSuperLoad(ESTree::MemberExpressionNode *mem);

  /// The Decls holding the accessor closures of a static accessor. Both null
  /// if the property isn't a static accessor.
  struct StaticAccessor {
    /// Null if the accessor has no getter.
    sema::Decl *getterDecl = nullptr;
    /// Null if the accessor has no setter.
    sema::Decl *setterDecl = nullptr;
  };

  /// Look up an accessor for \p mem on the statics of the class wrapped by
  /// \p consType. Static accessors don't have their Decl propagated to the
  /// access site, so they must be found on the static type instead.
  StaticAccessor findStaticAccessor(
      ESTree::MemberExpressionNode *mem,
      flow::ClassConstructorType *consType);

  /// \return the home object of \p classInfo, loaded from the Variable that
  ///   genClassDeclaration stored it in.
  Value *emitLoadTypedHomeObject(flow::ClassType *classInfo);

  /// \return whether the current function is nested in the scope of \p var, or
  ///   is the one with that scope.
  bool isInReach(Variable *var);

  /// \return the Variable of the member of a typed class that \p decl declares,
  ///   or null after reporting an error at \p node, if the class was not
  ///   compiled yet or if the Variable is out of reach: see
  ///   findClassConstructor().
  Variable *findClassMemberVar(sema::Decl *decl, ESTree::Node *node);

  /// \return the information about the typed class \p classType, valid until
  ///   the next typed class is compiled, or null after reporting an error at
  ///   \p node, if the class was not compiled yet or if its variables are out
  ///   of reach. They can be, because type inference can carry the type of a
  ///   class out of the scope that defines it.
  /// \param what what \p node does with the class, for the error.
  const ClassConstructorInfo *findClassConstructor(
      flow::ClassType *classType,
      ESTree::Node *node,
      llvh::StringRef what);

  /// Load the closure of the constructor of the superclass of the current typed
  /// class context, for a super() call.
  /// \param superClassNode the superclass expression.
  Value *emitLoadTypedSuperConstructor(ESTree::Node *superClassNode);

  /// \return an instruction that is the currently visible scope described by
  /// \p targetVarScope, emitting a ResolveScopeInst if necessary.
  Instruction *emitResolveScopeInstIfNeeded(VariableScope *targetVarScope);

  /// Generate IR for a member expression in the middle of an optional chain.
  /// \param shortCircuitBB the block to jump to upon short circuiting,
  ///    when the `?.` operator is used. If null, this is the outermost
  ///    optional expression in the chain, and will create its own
  ///    shortCircuitBB.
  /// \param op the operation to perform on the property if it exists.
  ///    If Load, the result is set to the value of the property.
  ///    If Delete, the result is the result of DeletePropertyInst.
  ///    If the chain short-circuits, the result is undefined for Load and
  ///    true for Delete.
  /// \return both the result and the base object.
  MemberExpressionResult genOptionalMemberExpression(
      ESTree::OptionalMemberExpressionNode *mem,
      BasicBlock *shortCircuitBB,
      MemberExpressionOperation op);

  /// Generate IR for a direct call to eval(). This is invoked from
  /// genCallExpr().
  Value *genCallEvalExpr(ESTree::CallExpressionNode *call);

  Value *genNewExpr(ESTree::NewExpressionNode *N);
  // In the functions below, \p rawKind is that of _genExpressionImpl().

  MaybeRawValue genAssignmentExpr(
      ESTree::AssignmentExpressionNode *AE,
      OptValue<flow::TypeKind> rawKind);

  enum class LogicalAssignmentOp : uint8_t {
    ShortCircuitOrKind, // ||=
    ShortCircuitAndKind, // &&=
    NullishCoalesceKind, // ??=
  };
  /// \param left the LHS expression the \p lref was created from, with any
  ///   ImplicitCheckedCast stripped. Used to type the load.
  Value *genLogicalAssignmentExpr(
      ESTree::AssignmentExpressionNode *AE,
      LogicalAssignmentOp assignmentKind,
      ESTree::Node *left,
      LReference lref,
      Identifier nameHint);
  /// Generate the operator \p op for a result with raw integers of type
  /// \p rawKind.
  /// \param left the value of the left operand, in its raw form.
  /// \param right the right operand, which this generates.
  /// \param assignTo where the right operand is stored if it is evaluated, or
  ///   null for `||`, `&&` and `??`.
  Value *genRawLogicalOperation(
      LogicalAssignmentOp op,
      Value *left,
      ESTree::Node *right,
      LReference *assignTo,
      flow::TypeKind rawKind);
  /// Emit the branch of a short-circuit operator whose left operand \p left has
  /// raw integers of type \p rawKind: to \p evalRightBlock if the right operand
  /// has to be evaluated, and to \p continueBlock otherwise.
  /// \param[out] leftBlock the block from which this goes to \p continueBlock.
  /// \return the value that the left operand has in \p continueBlock, without
  ///   null and undefined for `||` and `??`. Null if it never gets there.
  Value *emitRawShortCircuit(
      LogicalAssignmentOp op,
      Value *left,
      flow::TypeKind rawKind,
      BasicBlock *evalRightBlock,
      BasicBlock *continueBlock,
      BasicBlock *&leftBlock);
  /// \return a value that can be the condition of a branch for \p value, which
  ///   has raw integers of type \p rawKind.
  Value *emitRawCondition(Value *value, flow::TypeKind rawKind);
  MaybeRawValue genConditionalExpr(
      ESTree::ConditionalExpressionNode *C,
      OptValue<flow::TypeKind> rawKind);
  MaybeRawValue genSequenceExpr(
      ESTree::SequenceExpressionNode *Sq,
      OptValue<flow::TypeKind> rawKind);
  Value *genYieldExpr(ESTree::YieldExpressionNode *Y);
  Value *genYieldStarExpr(ESTree::YieldExpressionNode *Y);
  Value *genAwaitExpr(ESTree::AwaitExpressionNode *A);
  MaybeRawValue genBinaryExpression(
      ESTree::BinaryExpressionNode *bin,
      OptValue<flow::TypeKind> rawKind);
  MaybeRawValue genUnaryExpression(
      ESTree::UnaryExpressionNode *U,
      OptValue<flow::TypeKind> rawKind);
  MaybeRawValue genUpdateExpr(
      ESTree::UpdateExpressionNode *updateExpr,
      OptValue<flow::TypeKind> rawKind);
  Value *genLogicalExpression(ESTree::LogicalExpressionNode *logical);
  /// genLogicalExpression() for a result with raw integers of type \p rawKind.
  Value *genRawLogicalExpression(
      ESTree::LogicalExpressionNode *logical,
      flow::TypeKind rawKind);
  Value *genThisExpression();

  /// A helper function to unify the largely same IRGen logic of \c genYieldExpr
  /// and \c genAwaitExpr.
  /// \param value the value operand of the will-generate SaveAndYieldInst.
  Value *genYieldOrAwaitExpr(Value *value);

  /// Generate IR for the logical expression \p logical and jump to the
  /// corresponding label depending on its value.
  void genLogicalExpressionBranch(
      ESTree::LogicalExpressionNode *logical,
      BasicBlock *onTrue,
      BasicBlock *onFalse,
      BasicBlock *onNullish);

  /// Generate IR for the identifier expression.
  /// We need to know whether it's after typeof (\p afterTypeOf),
  /// to help decide whether a load can throw.
  /// \return the value in the form that the variable holds, see
  ///   withIntegersOf().
  Value *genIdentifierExpression(
      ESTree::IdentifierNode *Iden,
      bool afterTypeOf);

  /// Generate IR for the identifier \p id, which is behind a `with` and the
  /// callee of a call.
  /// \return the callee and the `this` value, which is the object of the `with`
  ///   if the callee is found in it, and undefined otherwise.
  std::pair<Value *, Value *> genWithCallee(ESTree::IdentifierNode *id);

  /// Like genIdentifierExpression(), but ignore any `with`.
  Value *genDirectIdentifierExpression(
      ESTree::IdentifierNode *Iden,
      bool afterTypeOf);

  /// Generate IR for the value of the private name. For fields, this is just
  /// the value of the name itself. But for methods and accessors, this is the
  /// class brand. The class is the class in which the private name of \p Iden
  /// was declared.
  Value *genPrivateNameValue(ESTree::IdentifierNode *Iden);

  Value *genMetaProperty(ESTree::MetaPropertyNode *MP);

  /// Generate the new.target of the current function.
  Value *genNewTarget();

  /// Generate IR for a template literal expression, which in most cases is
  /// translated to a call to HermesInternal.concat().
  Value *genTemplateLiteralExpr(ESTree::TemplateLiteralNode *Expr);

  /// Generate IR for a tagged template expression, which involves converting
  /// a template literal to a template object, then invoking the tag function
  /// with the template object and substitution expressions.
  Value *genTaggedTemplateExpr(ESTree::TaggedTemplateExpressionNode *Expr);

  /// Whether or not a finally clause is needed in \c genResumeGenerator.
  enum class GenFinally { No, Yes };

  /// Generate IR for handling resuming a suspended generator.
  /// \param genFinally whether or not a finally clause need to be generated.
  ///   It's true when there is a corresponding yield/await to resume from. It's
  ///   not if this is the first resume and there is no yield/await.
  /// \param isReturn the slot indicating whether the user requested a return.
  /// \param nextBB the next BasicBlock to run if the user did not request a
  ///   return.
  /// \param received if non-null, the stack location at which to store the
  ///   value received from the user as the arg to next(), throw(), or return().
  Value *genResumeGenerator(
      GenFinally genFinally,
      AllocStackInst *isReturn,
      BasicBlock *nextBB,
      AllocStackInst *received = nullptr);

  Value *genRegExpLiteral(ESTree::RegExpLiteralNode *RE);

  /// @}

 private:
  /// @name Exception handling.
  /// @{

  /// Generate IR for try/catch/finally statement.
  void genTryStatement(ESTree::TryStatementNode *tryStmt);

  /// Emit the scaffolding for a try/catch block.
  /// \param nextBlock is the block to branch to after the body and the
  ///     finalizer. If nullptr, a new block is allocated. At the end the
  ///     insertion point is set to the that block.
  /// \param emitBody updates \c surroundingTry and emits the body of the block
  ///     guarded by the \c try. Exceptions occurring in the body will be caught
  ///     by the handler.
  /// \param emitNormalCleanup emits the cleanup after exiting the try body
  ///     normally (neither through an exception nor break/return/continue). It
  ///     executes outside the exception scope (exceptions here will not be
  ///     caught by the handler).
  /// \param emitHandler emits the code to execute when
  ///     the exception is caught. It must emit a CatchInst to clear the active
  ///     exception, even if it ignores it. \p nextBlock is passed as a
  ///     parameter.
  /// \return the block used as \c nextBlock
  template <typename EB, typename EF, typename EH>
  BasicBlock *emitTryCatchScaffolding(
      BasicBlock *nextBlock,
      EB emitBody,
      EF emitNormalCleanup,
      EH emitHandler);

  /// When we see a control change such as return, break, continue,
  /// we need to make sure to generate code for finally block if
  /// we are under a try/catch.
  /// \param sourceTry  the try statement surrounding the AST node performing
  ///   the goto (break, continue, return)
  /// \param targetTry  the try statement surrounding the AST node of the label.
  /// \param cfc indicates whether this is "continue" or "break".
  /// \param continueTarget when cfc == Continue, the target of the branch of
  /// the continue.
  void genFinallyBeforeControlChange(
      SurroundingTry *sourceTry,
      SurroundingTry *targetTry,
      ControlFlowChange cfc,
      BasicBlock *continueTarget = nullptr);

  /// @}

 private:
  /// @name functions
  /// @{

  /// Generate IR for function declarations;
  void genFunctionDeclaration(ESTree::FunctionDeclarationNode *func);

  /// Generate IR for FunctionExpression.
  /// \param superClassNode the current superclass, used for generating method
  ///   code. Needed because we need to store this information in
  ///   FunctionContext due to the enqueueCompilation mechanism.
  /// \param functionKind the kind of the function being created.
  ///   ES5Function by default, but may also be ES6Constructor.
  /// \param homeObject will be set as the homeObject in the CapturedState of
  /// the function \p FE we are going to generate.
  /// \param parentNode can be set to the parent AST node of the
  ///  function node. REQUIRED if the function is a method on a class or object
  ///  literal.
  Value *genFunctionExpression(
      ESTree::FunctionExpressionNode *FE,
      Identifier nameHint,
      ESTree::Node *superClassNode = nullptr,
      Function::DefinitionKind functionKind =
          Function::DefinitionKind::ES5Function,
      Variable *homeObject = nullptr,
      ESTree::Node *parentNode = nullptr);

  /// Generate IR for ArrowFunctionExpression.
  /// \param parentScope is the VariableScope of the enclosing function, or null
  ///   if there isn't one.
  /// \param parentNode can optionally be set to the parent AST node of the
  ///  function node.
  Value *genArrowFunctionExpression(
      ESTree::ArrowFunctionExpressionNode *AF,
      Identifier nameHint,
      ESTree::Node *parentNode = nullptr);

  /// Set the signature of \p F to the Function type \p sig: its type becomes
  /// functionCode(sig), which its closures derive their type from, and its
  /// return type starts at the return type of \p sig. Call it before any
  /// CreateFunctionInst of \p F is created, because its constructor copies
  /// the closure type.
  void setFunctionSignature(Function *F, Type sig);

  /// If the Flow type of \p functionNode is a typed function, set its lowered
  /// IR type as the signature of \p F (setFunctionSignature), before any
  /// CreateFunctionInst of \p F is created. If \p F is the inner function of
  /// a generator or async function, its signature instead has the same
  /// `this`, parameters and rest, returns any, and is neither async nor a
  /// generator; LowerGeneratorFunction replaces it.
  void setFunctionTypeFromFlow(
      Function *F,
      ESTree::FunctionLikeNode *functionNode);

  /// \return the type Flow gives `this` in \p funcNode if it is a method of
  /// the class of the current typed class context: the class instance, or
  /// the class constructor for a static method. None otherwise, including
  /// when \p funcNode is null.
  llvh::Optional<Type> typedClassMethodThisType(
      ESTree::FunctionLikeNode *funcNode);

  /// If \p F is a class constructor (by its definition kind) and
  /// \p functionNode is the explicit constructor of the class of the current
  /// typed class context, mark \p F as that class's constructor
  /// (Function::setClassConstructorType) with typedClassConstructorType(),
  /// before any closure of \p F is created.
  void markTypedClassConstructor(
      Function *F,
      ESTree::FunctionLikeNode *functionNode);

  /// \return the type of the class value of the class of the current typed
  /// class context, the lowering of its Flow class constructor type:
  /// classConstructor(C) (DS8).
  /// \pre the current function has a typed class context.
  Type typedClassConstructorType();

  /// Generate IR for a function which inherits the current captured state
  /// (this, arguments etc.), which may be lazy.
  //// \param originalName is the original non-unique name specified by the user
  ///   or inferred according to the rules of ES6.
  /// \param functionNode is the ESTree arrow function node.
  /// \param parentScope is the VariableScope of the enclosing function, or null
  ///   if there isn't one.
  /// \param parentNode can optionally be set to the parent AST node of the
  ///  function node.
  /// \param capturedState the relevant captured state.
  NormalFunction *genCapturingFunction(
      Identifier originalName,
      ESTree::FunctionLikeNode *functionNode,
      VariableScope *parentScope,
      const CapturedState &capturedState,
      Function::DefinitionKind functionKind,
      ESTree::Node *parentNode = nullptr);

  /// Generate IR for a function (function declaration or expression) that is
  /// not a generator, async, or arrow function.  Constructors are "basic",
  /// under this definition. The body may optionally be lazy.
  ///
  /// \param originalName is the original non-unique name specified by the user
  ///   or inferred according to the rules of ES6.
  /// \param functionNode is the ESTree function node (declaration, expression,
  ///   object method).
  /// \param parentScope is the VariableScope of the enclosing function, or null
  ///   if there isn't one.
  /// \param superClassNode is the extends clause of the current class, if
  ///   available. Used for super calls.
  /// \param functionKind is the proper kind for this function.
  /// \param ctorClass is the class containing functionNode, if functionNode
  ///  is for a constructor.
  /// \param homeObject will be set as the homeObject in the CapturedState of
  /// the function \p FE we are going to generate.
  /// \param parentNode can optionally be set to the parent AST node of the
  ///  function node.
  /// \returns a new Function.
  NormalFunction *genBasicFunction(
      Identifier originalName,
      ESTree::FunctionLikeNode *functionNode,
      VariableScope *parentScope,
      ESTree::Node *superClassNode = nullptr,
      Function::DefinitionKind functionKind =
          Function::DefinitionKind::ES5Function,
      Variable *homeObject = nullptr,
      ESTree::Node *parentNode = nullptr);

  /// Generate the IR for two functions: an outer GeneratorFunction and an inner
  /// GeneratorInnerFunction. The outer function runs CreateGenerator on the
  /// inner function and returns the result.
  /// \param originalName is the original non-unique name specified by the user
  ///   or inferred according to the rules of ES6.
  /// \param functionNode is the ESTree function node (declaration, expression,
  ///   object method).
  /// \param homeObject will be set as the homeObject in the CapturedState of
  /// the function \p FE we are going to generate.
  /// \param parentNode can optionally be set to the parent AST node of the
  ///  function node.
  /// \return the outer Function.
  Function *genGeneratorFunction(
      Identifier originalName,
      ESTree::FunctionLikeNode *functionNode,
      VariableScope *parentScope,
      Variable *homeObject = nullptr,
      ESTree::Node *parentNode = nullptr);

  /// Create the inner function of a generator or an async function, and emit
  /// a CreateGeneratorInst for it in the current (outer) function.
  /// \param innerName the name of the inner function.
  /// \param functionNode the ESTree function node of the original function.
  /// \param parentScope the VariableScope of the outer function's parent,
  ///   which becomes the parent of the inner function.
  /// \param capturedState forwarded to the body of an async arrow; for any
  ///   other function only its homeObject is used.
  /// \return the CreateGeneratorInst.
  CreateGeneratorInst *emitCreateGenerator(
      Identifier innerName,
      ESTree::FunctionLikeNode *functionNode,
      VariableScope *parentScope,
      const CapturedState &capturedState);

  /// Generate the IR for an async function: it desugars async function to a
  /// generator object passed to the JS builtin `spawnAsync`, and returns the
  /// result. To visualize it,
  ///   async function<name>(<args>)<body>
  /// is effectively lowered to
  ///   function<name>(){return spawnAsync(<generator object for
  ///     function*(<args>)<body>, with this function's this and arguments>)}
  /// The async function is the outer function of the generator: it runs
  /// CreateGenerator on the inner function directly.
  /// \param originalName is the original non-unique name specified by the user
  ///   or inferred according to the rules of ES6.
  /// \param functionNode is the ESTree function node (declaration, expression,
  ///   object method).
  /// \param capturedState the relevant captured state.
  /// \param parentNode can optionally be set to the parent AST node of the
  ///  function node.
  /// \return the async Function.
  Function *genAsyncFunction(
      Identifier originalName,
      ESTree::FunctionLikeNode *functionNode,
      VariableScope *parentScope,
      const CapturedState &capturedState,
      ESTree::Node *parentNode = nullptr);

  /// In the beginning of an ES5 function, initialize the special captured
  /// variables needed by arrow functions, constructors and methods.
  /// This is used only by \c genES5Function() and the global scope.
  /// This is called internally by emitFunctionPrologue().
  void initCaptureStateInES5FunctionHelper();

  enum class InitES5CaptureState { No, Yes };

  enum class DoEmitDeclarations { No, Yes };

  /// Emit the function prologue for the current function, consisting of the
  /// following things:
  /// - a next block, so we can append instructions to it to generate the actual
  ///   code for the function
  /// - declare all hoisted es5 variables and global properties
  /// - initialize all hoisted es5 variables to undefined
  /// - declare all hoisted es5 functions and initialize them (recursively
  ///   generating their functions)
  /// - create "this" parameter
  /// - create all explicit parameters and store them in variables
  /// \param entry the unpopulated entry block for the function
  /// \param doInitES5CaptureState initialize the capture state for ES5
  ///     functions.
  /// \param doEmitDeclarations run code to initialize declarations in the
  /// function.
  ///     When "No", only set the .length of the resultant function.
  ///     Used for the outer function of generator functions, e.g.
  /// \param parentScope the VariableScope of the enclosing function, or null if
  /// emitting the top level function.
  void emitFunctionPrologue(
      ESTree::FunctionLikeNode *funcNode,
      BasicBlock *entry,
      InitES5CaptureState doInitES5CaptureState,
      DoEmitDeclarations doEmitDeclarations,
      VariableScope *parentScope);

  /// Initialize declarations in the function.
  void emitFunctionDeclarations(ESTree::FunctionLikeNode *funcNode);

  /// Declare all variables in the scope, except parameters and private names
  /// (which are handled separately). Variables that obey TDZ are initialized to
  /// empty. Hoisted closures are recursively compiled and initialized. Imports
  /// are code generated. \param scope The lexical scope, nullabe. If null,
  /// there is no scope, so do
  ///     nothing.
  void emitScopeDeclarations(sema::LexicalScope *scope);

  /// Declare all private names in the class' scope. This will setup the
  /// customData for all private name decls to point to the required state
  /// needed for IRGen to handle usages involving that private name.
  /// \param classNode The class AST node, used for caching internal variables.
  /// \param scope The lexical scope, can't be null.
  void emitPrivateNameDeclarations(
      ESTree::ClassLikeNode *classNode,
      sema::LexicalScope *scope,
      Identifier className);

  /// Emit any lazy declarations in the global scope which haven't been emitted
  /// yet because they were found as the result of lazy compilation.
  /// \pre all undeclared declarations are at the end of the scope's list.
  void emitLazyGlobalDeclarations(sema::LexicalScope *globalScope);

  /// Emit the loading and initialization of parameters in the function
  /// prologue.
  void emitParameters(ESTree::FunctionLikeNode *funcNode);

  /// Count number of expected arguments, including "this".
  /// Only parameters up to the rest parameter or the first parameter with an
  /// initializer are counted.
  /// See ES2025 15.1.5 for details.
  uint32_t countExpectedArgumentsIncludingThis(
      ESTree::FunctionLikeNode *funcNode);

  /// Optionally emit a return value and perform cleanup after emission of the
  /// current function is finished. Specifically it attempts to merge the entry
  /// and the next block in order to create less "noise".
  /// \param returnValue if non-nullptr, a return instruction for it is emitted
  ///   with debug location at the end of the source range.
  ///   If nullptr, there is no implicit return and UnreachableInst is emitted
  ///   instead.
  void emitFunctionEpilogue(Value *returnValue);

  /// Generates (if necessary) the instance or static field init function for
  /// the class of the current typed class context.
  ///
  /// \param staticElements true to generate the static elements initializer,
  ///   false for the instance one.
  /// \param thisType the type of the `this` it is called with: the class
  ///   instance, or the class constructor closure for the static one.
  /// \return the generated function, or else nullptr if the class has no field
  /// initializers.
  Function *genFieldInitFunction(bool staticElements, Type thisType);

  /// If there is a field init function associated with the class of
  /// the current class context, emits the instruction for creating
  /// the closure for that function, stores the result of that a
  /// variable in the scope containing the class declaration, and
  /// associates the variable with the class type in a table within
  /// the ESTreeIRGen object.
  void emitCreateTypedFieldInitFunction();

  /// Emit a call to the field init function for in \p classType.
  void emitTypedFieldInitCall(flow::ClassType *classType);

  /// Generate a body for a dummy function so that it doesn't crash the
  /// backend when encountered.
  static void genDummyFunction(Function *dummy);

  /// Add a LazyCompilationDataInst stub to \p F.
  /// \param parentNode can optionally be set to the parent AST node of the
  ///  function node.
  void setupLazyFunction(
      Function *F,
      ESTree::FunctionLikeNode *functionNode,
      ESTree::Node *parentNode,
      ESTree::BlockStatementNode *bodyBlock,
      VariableScope *parentVarScope,
      ExtraKey extraKey,
      const CapturedState &capturedState);

  /// Invoked after IR for a function has been emitted to perform any needed
  /// adjustments. Specifically, it updates all catch targets.
  void onCompiledFunction(Function *F);

  /// @}

 private:
  inline FunctionContext *curFunction() {
    assert(functionContext_ && "No active function context");
    return functionContext_;
  }

  /// Resolve the identifier node to the corresponding variable or global prop
  /// in expression context.
  Value *resolveIdentifier(ESTree::IdentifierNode *id) {
    return getDeclData(getIDDecl(id));
  }

  /// Resolve the identifier of a promoted function to its variable in the
  /// block.
  /// \return null if it isn't one.
  Value *resolveIdentifierPromoted(ESTree::IdentifierNode *id) {
    auto *declPromoted = getIDDeclPromoted(id);
    return declPromoted ? getDeclData(declPromoted) : nullptr;
  }

  /// Cast the node to ESTree::IdentifierNode and resolve it to an expression
  /// decl.
  Value *resolveIdentifierFromID(ESTree::Node *id) {
    return resolveIdentifier(llvh::cast<ESTree::IdentifierNode>(id));
  }

  /// Generate the IR for the property field of the MemberExpressionNode.
  /// The property field may be a string literal or some computed expression.
  Value *genMemberExpressionProperty(ESTree::MemberExpressionLikeNode *Mem);

  /// Like genMemberExpressionProperty(), for a load or store of \p mem in a
  /// program with integer types. An index of type i32 or u32 for a typed array
  /// is raw.
  Value *genLoadStoreProperty(ESTree::MemberExpressionNode *mem);

  /// Check whether we know that an LReference to the specified AST node can
  /// be created without any side effects, including throwing. This is not
  /// supposed to perform a sophisticated analysis, just catch the obvious
  /// cases. For now it only recognizes local non-const variables.
  bool canCreateLRefWithoutSideEffects(ESTree::Node *target);

  /// Generates a left hand side reference from valid estree nodes
  /// that can be translated to lref.
  /// \param declInit indicates whether this reference is a declaration
  ///     initialization, in which case the TDZ check on store should be
  ///     omitted.
  LReference createLRef(ESTree::Node *node, bool declInit);

  /// Generate a call to a method of HermesInternal with the specified name \p
  /// name.
  Value *genHermesInternalCall(
      llvh::StringRef name,
      Value *thisValue,
      ArrayRef<Value *> args);

  /// Generate a builtin call.
  Value *genBuiltinCall(
      BuiltinMethod::Enum builtinIndex,
      ArrayRef<Value *> args);

  /// Generate code to ensure that \p value is an object and it it isn't, throw
  /// a type error with the specified message.
  void emitEnsureObject(Value *value, llvh::StringRef message);

  /// \return the internal value @@iterator
  Value *emitIteratorSymbol();

  /// \return the internal value @@asyncIterator
  Value *emitAsyncIteratorSymbol();

  /// IteratorRecord as defined in ES2018 7.4.1 GetIterator
  struct IteratorRecordSlow {
    Value *iterator;
    Value *nextMethod;
  };

  /// ES2018 7.4.1 GetIterator
  /// https://www.ecma-international.org/ecma-262/9.0/index.html#sec-getiterator
  ///
  /// Call obj[@@iterator], which should return an iterator, and return the
  /// iterator itself and its \c next() method.
  ///
  /// NOTE: This API is slow and should only be used if it is necessary to
  /// provide a value to the `next()` method on the iterator.
  ///
  /// \return (iterator, nextMethod)
  IteratorRecordSlow emitGetIteratorSlow(Value *obj);

  /// Call obj[@@asyncIterator], which should return an async iterator,
  /// and return the iterator itself and its \c next() method.
  ///
  /// NOTE: This API is slow and should only be used if it is necessary to
  /// provide a value to the `next()` method on the iterator.
  ///
  /// \return (iterator, nextMethod)
  IteratorRecordSlow emitGetAsyncIteratorSlow(Value *obj);

  /// ES2018 7.4.2 IteratorNext
  /// https://www.ecma-international.org/ecma-262/9.0/index.html#sec-iteratornext
  ///
  /// Call the next method and throw an exception if the result is not an
  /// object.
  ///
  /// \return the result object.
  Value *emitIteratorNextSlow(IteratorRecordSlow iteratorRecord);

  /// ES2018 7.4.3 IteratorComplete
  /// https://www.ecma-international.org/ecma-262/9.0/index.html#sec-iteratorcomplete
  ///
  /// \return \c iterResult.done
  Value *emitIteratorCompleteSlow(Value *iterResult);

  /// ES2018 7.4.4 IteratorValue
  /// https://www.ecma-international.org/ecma-262/9.0/index.html#sec-iteratorvalue
  ///
  /// \return \c iterResult.value
  Value *emitIteratorValueSlow(Value *iterResult);

  /// A helper called only from \c emitIteratorCloseSlow or
  /// emitAsyncIteratorCloseSlow. It performs the actual work.
  void _emitIteratorCloseImpl(
      ESTree::Node *astNode,
      IteratorRecordSlow iteratorRecord,
      bool ignoreInnerException,
      bool isAsyncIterator);

  /// ES2018 7.4.6 IteratorClose
  /// https://www.ecma-international.org/ecma-262/9.0/index.html#sec-iteratorclose
  ///
  /// \param astNode the caller AST node
  /// \param ignoreInnerException if set, exceptions thrown by the \c
  ///     iterator.return() method will be ignored and its result will not be
  ///     checked whether it is an object.
  void emitIteratorCloseSlow(
      ESTree::Node *astNode,
      IteratorRecordSlow iteratorRecord,
      bool ignoreInnerException);

  /// Wrap a value with _awaitAsyncGenerator() for use in transformed async
  /// generators. Creates an OverloadYield object that the AsyncGenerator
  /// runtime recognizes as an internal await (not a user-visible yield).
  Value *emitAwaitAsyncGenerator(Value *value);

  /// ES2018 7.4.7 AsyncIteratorClose
  /// https://www.ecma-international.org/ecma-262/9.0/index.html#sec-asynciteratorclose
  ///
  /// \param astNode the caller AST node
  /// \param ignoreInnerException if set, exceptions thrown by the \c
  ///     async iterator.return() method will be ignored and its result will not
  ///     be checked whether it is an object.
  void emitAsyncIteratorCloseSlow(
      ESTree::Node *astNode,
      IteratorRecordSlow iteratorRecord,
      bool ignoreInnerException);

  /// Used as the stack storages needed for fast iteration.
  struct IteratorRecord {
    /// Storage for the iterator or the index.
    /// Set to undefined if iteration is complete.
    AllocStackInst *iterStorage;
    /// If this is an array being iterated by index, stores the source.
    /// Otherwise, stores the `iterator.next` method.
    AllocStackInst *sourceOrNext;
  };

  /// Emit the IteratorBeginInst for \p obj, which allows us to iterate arrays
  /// efficiently.
  IteratorRecord emitGetIterator(Value *obj);

  /// Emit the IteratorNextInst for \p iteratorRecord, which may alter the
  /// iteratorRecord to indicate completion. Returns undefined without advancing
  /// the iterator if it is already complete.
  Value *emitIteratorNext(IteratorRecord iteratorRecord) {
    auto *LSI = Builder.createLoadStackInst(iteratorRecord.sourceOrNext);
    return Builder.createIteratorNextInst(iteratorRecord.iterStorage, LSI);
  }

  /// If iteratorRecord.iterStorage is undefined, then iteration is complete
  /// and the user of the iterator may want to branch to an exit code path.
  /// \return iteratorRecord.iterStorage === undefined
  Value *emitIteratorComplete(IteratorRecord iteratorRecord) {
    return Builder.createBinaryOperatorInst(
        Builder.createLoadStackInst(iteratorRecord.iterStorage),
        Builder.getLiteralUndefined(),
        ValueKind::BinaryStrictlyEqualInstKind);
  }

  /// Emit the IteratorCloseInst, which will close the iterator if it was
  /// opened by IteratorBeginInst.
  /// \param ignoreInnerException ignore any exceptions thrown by `.return()`.
  Value *emitIteratorClose(
      IteratorRecord iteratorRecord,
      bool ignoreInnerException) {
    auto *iter = Builder.createLoadStackInst(iteratorRecord.iterStorage);
    auto *sourceOrNext =
        Builder.createLoadStackInst(iteratorRecord.sourceOrNext);
    return Builder.createIteratorCloseInst(
        iter, sourceOrNext, ignoreInnerException);
  }

  /// Generate code for destructuring assignment to ArrayPattern or
  /// ObjectPattern.
  void emitDestructuringAssignment(
      bool declInit,
      ESTree::PatternNode *target,
      Value *source);

  /// Generate code for destructuring assignment to ArrayPattern.
  void emitDestructuringArray(
      bool declInit,
      ESTree::ArrayPatternNode *targetPat,
      Value *source);

  /// Generate code for destructuring assignment to ArrayPattern from a typed
  /// tuple.
  void emitDestructuringTypedTuple(
      bool declInit,
      ESTree::ArrayPatternNode *targetPat,
      flow::TupleType *type,
      Value *source);

  /// Generate code for destructuring assignment to ArrayPattern from a typed
  /// Array<T> (FastArray). Uses indexed FastArrayLoadInst for prefix elements
  /// and a CallBuiltinInst to HermesBuiltin.fastArraySlice for the optional
  /// trailing rest element.
  /// \p arrayClassType must satisfy flowContext_.isArrayClassType().
  void emitDestructuringTypedArray(
      bool declInit,
      ESTree::ArrayPatternNode *targetPat,
      flow::Type *arrayClassType,
      Value *source);

  /// A record used by to describe a shared exception handler. Every individual
  /// stores the caught exception in the specified location and branches to the
  /// specified block.
  struct SharedExceptionHandler {
    /// Stack location to store the exception if it occurs.
    AllocStackInst *exc = nullptr;
    /// Branch to this block if an exception occurs.
    BasicBlock *exceptionBlock = nullptr;
    /// Set to true if at least one try/catch block was needed and emitted.
    bool emittedTry = false;
  };

  void emitRestElement(
      bool declInit,
      ESTree::RestElementNode *rest,
      IteratorRecord iteratorRecord,
      SharedExceptionHandler *handler);

  /// Emit an operation guarded by try with a shared exception handler.
  template <typename EB>
  void emitTryWithSharedHandler(SharedExceptionHandler *handler, EB emitBody);

  /// Generate code for destructuring assignment to ObjectPattern.
  void emitDestructuringObject(
      bool declInit,
      ESTree::ObjectPatternNode *target,
      Value *source);

  /// Generate code for destructuring assignment to ObjectPattern from a typed
  /// exact object. Uses PrLoad for each named property and builds the rest
  /// object (if any) with the correct typed layout using PrLoad/PrStore.
  void emitDestructuringTypedObject(
      bool declInit,
      ESTree::ObjectPatternNode *target,
      flow::ExactObjectType *srcType,
      Value *source);

  /// Generate code for assigning to the "rest" property in an object
  /// destructuring pattern. \p excludedItems is a list of the keys that have
  /// been destructured so far, so they can be excluded from the rest property.
  void emitRestProperty(
      bool declInit,
      ESTree::RestElementNode *rest,
      const llvh::SmallVectorImpl<Value *> &excludedItems,
      Value *source);

  /// If the initializer \p init is nullptr, just return \p value.
  /// Otherwise emit code to check whether \p value equals \c undefined, and
  /// evaluate the initializer in that case. The result is a phi of the
  /// initializer and \p value, which is narrowed by undefined on its edge
  /// unless its IR type is \c any.
  /// \param nameHint used to provide names for anonymous functions.
  Value *emitOptionalInitialization(
      Value *value,
      ESTree::Node *init,
      Identifier nameHint);

  /// Emit an instruction to load a value from a specified location. If it is a
  /// variable that can be "empty" or "uninit", also emit a check that throws in
  /// that case.
  /// See emitLoadDecl() for a variable that can hold raw integers.
  /// \param from location to load from, either a Variable or
  ///     GlobalObjectProperty.
  /// \param inhibitThrow  if true, do not throw when loading from missing
  ///     global properties.
  /// \param conditional the load may not be executed even if the expression is,
  ///     so don't report a TDZ violation at compile time.
  /// \return the loaded value.
  Instruction *
  emitLoad(Value *from, bool inhibitThrow, bool conditional = false);

  /// Load the variable or global property of \p decl like emitLoad().
  /// \return the loaded value. It is raw if the declared type of the variable
  ///   has raw integers, also where the type of the identifier is not known.
  MaybeRawValue emitLoadDecl(sema::Decl *decl, bool inhibitThrow) {
    return withIntegersOf(decl, emitLoad(getDeclData(decl), inhibitThrow));
  }

  /// \return \p value, which was loaded from the variable or global property of
  ///   \p decl, with the integer type of the variable if it is raw.
  MaybeRawValue withIntegersOf(sema::Decl *decl, Value *value);

  /// Emit IR to store a value into the specified location.
  /// \param storedValue value to store, in the form that the location holds
  /// \param ptr location to store into, either a Variable or
  ///     GlobalObjectProperty.
  /// \param declInit whether this is a declaration initializer, so the TDZ
  /// check
  ///     should be skipped.
  /// \param conditional as in emitLoad().
  void emitStore(
      Value *storedValue,
      Value *ptr,
      bool declInit,
      bool conditional = false);

  /// Emit IR to load a private name.
  /// \param from value to perform the lookup on.
  /// \param nameVal is the value of the private name.
  /// \param nameNode
  Value *emitPrivateLookup(
      Value *from,
      Value *nameVal,
      ESTree::PrivateNameNode *nameNode);

  /// Emit IR to store to a private name.
  /// \param from value to perform the store on.
  /// \param nameVal is the value of the private name.
  /// \param nameNode
  void emitPrivateStore(
      Value *from,
      Value *storedValue,
      Value *nameVal,
      ESTree::PrivateNameNode *nameNode);

 private:
  /// Search for the specified AST node in \c compiledEntities_ and return the
  /// associated IR value, or nullptr if not found.
  Value *findCompiledEntity(
      ESTree::Node *node,
      ExtraKey extraKey = ExtraKey::Normal) {
    auto compiledIt =
        compiledEntities_.find(CompiledMapKey(node, (unsigned)extraKey));
    return compiledIt != compiledEntities_.end() ? compiledIt->second : nullptr;
  }

  /// Associate the forward declared value \p value with the specified AST node
  /// \p node, and enque the compilation worker that will eventually compile the
  /// body of the specified AST value.
  ///
  /// \param node the AST node that will be compiled
  /// \param extraKey an "additional" key to distinguish between different
  ///     compilation callabacks that may be associated with the same AST node.
  /// \param value the forward declared Value that will be compiled (a Function)
  /// \param f the callback that will compile the body of the AST when  invoked.
  template <typename F>
  void enqueueCompilation(
      ESTree::Node *node,
      ExtraKey extraKey,
      Value *value,
      F &&f) {
    CompiledMapKey key(node, (unsigned)extraKey);
    assert(compiledEntities_.count(key) == 0 && "Overwriting compiled entity");
    compiledEntities_[key] = value;
    compilationQueue_.emplace_back(f);
  }

  /// Run all tasks in the compilation queue until it is empty.
  void drainCompilationQueue();

  /// \return the customData field of \p lexScope. May be null.
  VariableScope *getLexicalScopeData(sema::LexicalScope *lexScope) {
    return getLexicalScopeCustomData(lexScope);
  }

  /// Set the customData field of \p lexScope, to \p varScope.
  /// \param varScope cannot be null.
  void setLexicalScopeData(
      sema::LexicalScope *lexScope,
      VariableScope *varScope) {
    assert(varScope && "cannot set customData to null.");
    lexScope->customData = varScope;
  }

  /// Return the non-null expression sema::Decl associated with the identifier.
  sema::Decl *getIDDecl(ESTree::IdentifierNode *id) {
    assert(id && "IdentifierNode cannot be null");
    sema::Decl *decl = semCtx_.getExpressionDecl(id);
    assert(decl && "identifier must be resolved");
    return decl;
  }

  /// \return the Decl in the block for the identifier of a promoted function,
  /// or nullptr if it isn't one.
  sema::Decl *getIDDeclPromoted(ESTree::IdentifierNode *id) {
    assert(id && "IdentifierNode cannot be null");
    sema::Decl *decl = semCtx_.getPromotedDecl(id);
    return decl;
  }

  /// Set the customData field of the declaration with the specified value.
  static void setDeclData(sema::Decl *decl, Value *value) {
    assert(decl);
    decl->customData = value;
  }
  /// Set the customData field of the private name declaration with the
  /// specified entry from the private name table.
  static void setDeclDataPrivate(
      sema::Decl *decl,
      PrivateNameFunctionTable::SingleFunctionEntry *entry) {
    assert(decl);
    decl->customData = entry;
  }
  /// Set the customData field of the private name declaration with the
  /// specified entry from the private name table.
  static void setDeclDataPrivate(
      sema::Decl *decl,
      PrivateNameFunctionTable::GetterSetterEntry *entry) {
    assert(decl);
    decl->customData = entry;
  }

  /// Extract the customData field of \p decl.
  Value *getDeclData(sema::Decl *decl) {
    assert(decl);
    assert(decl->customData);
    return getDeclCustomData(decl);
  }

  // Add a template overload for the different PrivateNameFunctionTable pointer
  // types that can be stored in private name decls.
  template <typename T>
  T *getDeclDataPrivate(sema::Decl *decl) {
    static_assert(
        std::is_same_v<T, PrivateNameFunctionTable::BaseEntry> ||
            std::is_same_v<T, PrivateNameFunctionTable::SingleFunctionEntry> ||
            std::is_same_v<T, PrivateNameFunctionTable::GetterSetterEntry>,
        "T must be a PrivateNameFunctionTable type");
    assert(decl);
    if constexpr (std::is_same_v<T, PrivateNameFunctionTable::BaseEntry>) {
      assert(
          decl->kind == sema::Decl::Kind::PrivateMethod ||
          decl->kind == sema::Decl::Kind::PrivateGetter ||
          decl->kind == sema::Decl::Kind::PrivateSetter ||
          decl->kind == sema::Decl::Kind::PrivateGetterSetter);
    }
    if constexpr (std::is_same_v<
                      T,
                      PrivateNameFunctionTable::SingleFunctionEntry>) {
      assert(
          decl->kind == sema::Decl::Kind::PrivateMethod ||
          decl->kind == sema::Decl::Kind::PrivateGetter ||
          decl->kind == sema::Decl::Kind::PrivateSetter);
    }
    if constexpr (std::is_same_v<
                      T,
                      PrivateNameFunctionTable::GetterSetterEntry>) {
      assert(decl->kind == sema::Decl::Kind::PrivateGetterSetter);
    }
    assert(decl->customData);
    return static_cast<T *>(decl->customData);
  }
};

template <typename EB, typename EF, typename EH>
BasicBlock *ESTreeIRGen::emitTryCatchScaffolding(
    BasicBlock *nextBlock,
    EB emitBody,
    EF emitNormalCleanup,
    EH emitHandler) {
  auto *function = Builder.getFunction();

  auto *catchBlock = Builder.createBasicBlock(function);
  if (!nextBlock)
    nextBlock = Builder.createBasicBlock(function);
  auto *tryBodyBlock = Builder.createBasicBlock(function);

  // Start with a TryStartInst, and transition to try body.
  Builder.createTryStartInst(tryBodyBlock, catchBlock);
  Builder.setInsertionBlock(tryBodyBlock);

  // Generate IR for the body of Try
  emitBody(catchBlock);

  // Emit TryEnd.
  auto *cleanupBlock = Builder.createBasicBlock(function);
  Builder.createTryEndInst(catchBlock, cleanupBlock);
  Builder.setInsertionBlock(cleanupBlock);

  emitNormalCleanup();

  Builder.createBranchInst(nextBlock);

  // Generate the catch/finally block.
  Builder.setInsertionBlock(catchBlock);

  emitHandler(nextBlock);

  return nextBlock;
}

template <typename EB>
void ESTreeIRGen::emitTryWithSharedHandler(
    hermes::irgen::ESTreeIRGen::SharedExceptionHandler *handler,
    EB emitBody) {
  emitTryCatchScaffolding(
      nullptr,
      // emitBody.
      emitBody,
      // emitNormalCleanup.
      []() {},
      // emitHandler.
      [this, handler](BasicBlock *nextBlock) {
        Builder.createStoreStackInst(Builder.createCatchInst(), handler->exc);
        Builder.createBranchInst(handler->exceptionBlock);
        Builder.setInsertionBlock(nextBlock);
      });
  handler->emittedTry = true;
}

} // namespace irgen
} // namespace hermes

#endif // HERMES_IRGEN_ESTREEIRGEN_H
