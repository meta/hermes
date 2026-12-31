/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_DIRECTBCGEN_DIRECTFUNCEMITTER_H
#define HERMES_BCGEN_HBC_DIRECTBCGEN_DIRECTFUNCEMITTER_H

#include "hermes/AST/Context.h"
#include "hermes/AST/ESTree.h"
#include "hermes/BCGen/HBC/Bytecode.h"
#include "hermes/BCGen/HBC/BytecodeFileFormat.h"
#include "hermes/BCGen/HBC/BytecodeInstructionGenerator.h"
#include "hermes/BCGen/HBC/DirectMeta.h"
#include "hermes/BCGen/HBC/FileAndSourceMapIdCache.h"
#include "hermes/FrontEndDefs/Builtins.h"
#include "hermes/FrontEndDefs/Typeof.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Support/SourceErrorManager.h"
#include "hermes/Utils/Options.h"

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/Hashing.h"
#include "llvh/ADT/STLExtras.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/ADT/StringRef.h"
#include "llvh/Support/MathExtras.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

namespace hermes {
namespace hbc {

/// Pre-passed metadata and environment slot assignments for one Direct-compiled
/// ES6 class (`ClassDeclarationNode` or `ClassExpressionNode`).
/// Owned by `DirectModuleContext::classMetas` (heap-allocated `unique_ptr`s) so
/// pointers remain stable across queued synthetic children and normal->wide
/// retries.
struct DirectClassMeta {
  /// Materialized physical DirectScopeID for `classNode->getScope()`.
  DirectScopeID classScopeID{kInvalidDirectScopeID};

  /// 1-based materialized environment depth of `classScopeID`.
  uint32_t envDepth{0};

  /// Total number of environment slots allocated for `classScopeID`.
  uint32_t envSize{0};

  /// Environment slot storing the class constructor object.
  EnvSlotRef classVarSlot{};

  /// Environment slot storing the class `.prototype` (home object).
  EnvSlotRef prototypeVarSlot{};

  /// Environment slot storing the instance elements initializer closure.
  EnvSlotRef instElemInitFuncSlot{};

  /// Environment slot storing the instance private brand symbol, if any.
  EnvSlotRef instanceBrandSlot{};

  /// Environment slot storing the static private brand symbol, if any.
  EnvSlotRef staticBrandSlot{};

  /// True if the class declares any non-static private method or accessor.
  bool hasInstancePrivateMethod{false};

  /// True if the class declares any static private method or accessor.
  bool hasStaticPrivateMethod{false};

  /// Environment slots holding pre-evaluated computed property keys for
  /// `ClassPropertyNode`s.
  llvh::DenseMap<const ESTree::ClassPropertyNode *, EnvSlotRef>
      computedKeySlots{};

  /// Environment slot descriptors for private methods and accessors.
  llvh::DenseMap<const sema::Decl *, DirectPrivateSlotInfo>
      privateMethodSlots{};

  /// Environment slots holding private field symbols (`CreatePrivateName`).
  llvh::DenseMap<const sema::Decl *, EnvSlotRef> privateFieldSlots{};

  /// Private field declarations in source declaration order.
  llvh::SmallVector<const sema::Decl *, 4> orderedPrivateFields{};

  /// Inner immutable class expression/declaration name binding, if present.
  const sema::Decl *classExprNameDecl{nullptr};
};

/// Discriminator for regular AST functions vs. synthetic class helper functions
/// queued on `DirectModuleContext::worklist`.
enum class DirectFuncKind : uint8_t {
  Regular,
  ImplicitConstructor,
  InstanceElementsInit,
  StaticElementsInit,
  StaticBlock,
};

/// Orthogonal role for generator and async outer/inner function pairs (source
/// AST functions always keep `DirectFuncKind::Regular`).
enum class DirectGenRole : uint8_t {
  None,
  GeneratorOuter,
  AsyncOuter,
  GeneratorInner,
};

/// Worklist item describing a function queued for DirectBCGen emission within
/// the current compilation batch.
struct DirectPendingFunc {
  /// Pre-reserved function ID in BytecodeModule.
  uint32_t funcID{0};

  /// Function emission kind (regular AST function or synthetic class helper).
  DirectFuncKind kind{DirectFuncKind::Regular};

  /// Generator/async outer or inner role (DirectGenRole::None for regular
  /// non-generator, non-async functions and synthetic class helpers).
  DirectGenRole genRole{DirectGenRole::None};

  /// AST node for a regular function (ProgramNode, FunctionDeclarationNode,
  /// FunctionExpressionNode, or ArrowFunctionExpressionNode; nullptr for
  /// synthetic class functions).
  ESTree::FunctionLikeNode *funcNode{nullptr};

  /// Enclosing ClassLikeNode for `ImplicitConstructor`, `InstanceElementsInit`,
  /// and `StaticElementsInit` (nullptr otherwise).
  ESTree::ClassLikeNode *classNode{nullptr};

  /// StaticBlockNode for `StaticBlock` (nullptr otherwise).
  ESTree::StaticBlockNode *staticBlockNode{nullptr};

  /// Semantic FunctionInfo for synthetic class functions (nullptr for Regular).
  sema::FunctionInfo *syntheticSemInfo{nullptr};

  /// Stable pointer into `DirectModuleContext::classMetas` for synthetic class
  /// functions (nullptr for Regular).
  const DirectClassMeta *classMeta{nullptr};

  /// Function name for synthetic functions (e.g.
  /// `<instance_members_initializer:C>`, `<static_elements_initializer:C>`,
  /// `<C:static_block_0>`, implicit constructor name).
  Identifier syntheticName{};

  /// Resolved class name for `StaticElementsInit` (used to name nested
  /// `<C:static_block_i>` closures, including inferred anonymous class names).
  Identifier className{};

  /// Optional enclosing PropertyNode / MethodDefinitionNode whose sourceRange
  /// covers this method, accessor, or constructor.
  ESTree::Node *parentNode{nullptr};

  /// Optional explicit sourceRange override (used when compiling a Direct lazy
  /// stub whose reparsed AST no longer includes the enclosing Property /
  /// MethodDefinition node).
  SMRange overrideSourceRange{};

  /// Original or inferred function name (invalid for anonymous functions).
  Identifier originalName{};

  /// 1-based materialized environment depth visible on entry (0 if none).
  uint32_t incomingEnvDepth{0};

  /// Enclosing materialized DirectScopeID visible on entry, if any.
  DirectScopeID parentDirectScopeID{kInvalidDirectScopeID};

  /// Owning DirectScopeTable for parentDirectScopeID, if any.
  const DirectScopeTable *parentScopeTable{nullptr};

  /// Synthetic captured state inherited from the enclosing function (used by
  /// arrow functions for `this`, `new.target`, and `arguments`).
  DirectCapturedState incomingCapturedState{};

  /// True for the top-level global ProgramNode (or debugger eval ProgramNode).
  bool isGlobalProgram{false};

  /// True for a debugger eval ProgramNode
  /// (`generateBytecodeModuleForEvalDirect`).
  bool isEval{false};

  /// True for arrow-shaped debugger eval (when enclosingEvalMeta captured
  /// `this` / `new.target`, reading them from incomingCapturedState instead of
  /// the incoming eval frame).
  bool isEvalArrow{false};

  /// True for the root function being lazily compiled to replace lazyFuncID.
  bool isLazyRoot{false};

  /// True for a child function whose body has isLazyFunctionBody == true and
  /// must be emitted as a lazy stub.
  bool isLazyStub{false};
};

/// Shared per-batch state passed to each DirectFuncEmitter.
struct DirectModuleContext {
  /// AST context (owns source buffers, keywords, and diagnostics).
  Context &context;

  /// Semantic resolution context for this compilation unit.
  sema::SemContext &semCtx;

  /// Destination BytecodeModule being populated.
  BytecodeModule &bm;

  /// Scope/slot layout table for Direct-compiled functions in this SemContext.
  DirectScopeTable &scopeTable;

  /// Bytecode generation options.
  const BytecodeGenerationOptions &options;

  /// Per-module filename and source-map ID cache.
  FileAndSourceMapIdCache &debugIdCache;

  /// Active batch transaction staging functions, sources, and debug records.
  DirectBatchTransaction &tx;

  /// Queue of functions waiting to be compiled in this batch.
  llvh::SmallVector<DirectPendingFunc, 8> worklist{};
  size_t worklistHead{0};

  /// Stable storage for per-class metadata referenced by queued synthetic
  /// functions and across normal->wide retries.
  llvh::SmallVector<std::unique_ptr<DirectClassMeta>, 4> classMetas{};

  /// Pointer-keyed cache mapping UniqueString* -> identifier string table ID.
  llvh::DenseMap<const UniqueString *, uint32_t> identIDCache{};

  /// Pointer-keyed cache mapping UniqueString* -> string literal table ID.
  llvh::DenseMap<const UniqueString *, uint32_t> stringIDCache{};

  /// Cached identifier pointers for syntactic `.call`, `.apply`, and
  /// `Math.imul` fast paths (initialized once per module).
  UniqueString *identCall{nullptr};
  UniqueString *identApply{nullptr};
  UniqueString *identMath{nullptr};
  UniqueString *identImul{nullptr};

  /// Populate cached fast-path UniqueString* identifiers once per module.
  void initCachedIdents();

  /// Intern \p str as an identifier and return its final string table ID.
  uint32_t getOrAddIdentifierID(UniqueString *str);

  /// Intern \p str as an identifier and return its final string table ID.
  uint32_t getOrAddIdentifierID(llvh::StringRef str);

  /// Intern \p str as a string literal and return its final string table ID.
  uint32_t getOrAddStringID(UniqueString *str);

  /// Intern \p str as a string literal and return its final string table ID.
  uint32_t getOrAddStringID(llvh::StringRef str);

  /// Reserve a fresh function ID in \c bm and push \p pending onto \c worklist.
  uint32_t reserveChildFunction(DirectPendingFunc pending);

  /// Stage a FunctionSourceTable entry for \p funcNode using \p sourceRange if
  /// its SourceVisibility is non-default (and it is not the global
  /// ProgramNode).
  void recordFunctionSource(
      uint32_t funcID,
      ESTree::FunctionLikeNode *funcNode,
      SMRange sourceRange,
      bool isGlobalProgram);
};

/// Single-pass branch target label supporting O(1) forward/backward fixups.
struct DirectLabel {
  /// Sentinel indicating this label has not been bound yet.
  static constexpr uint32_t kUnbound = UINT32_MAX;

  /// Bound byte offset in the function body stream, or kUnbound.
  uint32_t offset{kUnbound};

  /// Offsets of forward jump instructions whose Addr32 operand at instLoc + 1
  /// must be patched when this label is bound.
  llvh::SmallVector<uint32_t, 2> patchList{};

  /// Active debugger scope/environment at the point this label was bound
  /// (used by routed `continue` AsyncBreakCheck trampolines to preserve the
  /// exact loop scope at `continueTarget`).
  sema::LexicalScope *boundLexScope{nullptr};
  DirectScopeID boundDirectScopeID{kInvalidDirectScopeID};
  uint32_t boundEnvReg{UINT32_MAX};

  DirectLabel() = default;
  DirectLabel(DirectLabel &&) = default;
  DirectLabel &operator=(DirectLabel &&) = default;
  DirectLabel(const DirectLabel &) = delete;
  DirectLabel &operator=(const DirectLabel &) = delete;
  LLVM_ATTRIBUTE_NOINLINE ~DirectLabel();
};

/// Result of emitting an expression in DirectFuncEmitter.
struct ExprVal {
  /// Sentinel register index indicating no register is held.
  static constexpr uint32_t kInvalidReg = UINT32_MAX;

  /// Representation kind of an evaluated expression.
  enum class Kind : uint8_t {
    /// Value is held in \c reg; \c isTemp and \c isImmutable govern ownership.
    Reg,
    /// Unmaterialized literal constant.
    Const,
    /// Evaluated `this` value (held in \c reg).
    This,
    /// Special un-reified `arguments` reference.
    Arguments,
    /// Discarded statement/void result.
    Void,
  };

  /// Payload discriminator when \c kind == Kind::Const.
  enum class ConstKind : uint8_t {
    Undefined,
    Null,
    Bool,
    Number,
    String,
  };

  Kind kind{Kind::Void};
  uint32_t reg{kInvalidReg};
  bool isTemp{false};
  bool isImmutable{false};
  ConstKind constKind{ConstKind::Undefined};
  bool boolVal{false};
  double numVal{0.0};
  UniqueString *strVal{nullptr};

  /// \return an empty/discarded ExprVal.
  static ExprVal makeVoid() {
    return ExprVal{};
  }

  /// \return an ExprVal stored in register \p r.
  static ExprVal makeReg(uint32_t r, bool isTemp, bool isImmutable = false) {
    ExprVal v{};
    v.kind = Kind::Reg;
    v.reg = r;
    v.isTemp = isTemp;
    v.isImmutable = isImmutable;
    return v;
  }

  /// \return an unmaterialized `undefined` constant.
  static ExprVal makeUndefined() {
    ExprVal v{};
    v.kind = Kind::Const;
    v.constKind = ConstKind::Undefined;
    return v;
  }

  /// \return an unmaterialized `null` constant.
  static ExprVal makeNull() {
    ExprVal v{};
    v.kind = Kind::Const;
    v.constKind = ConstKind::Null;
    return v;
  }

  /// \return an unmaterialized boolean constant.
  static ExprVal makeBool(bool b) {
    ExprVal v{};
    v.kind = Kind::Const;
    v.constKind = ConstKind::Bool;
    v.boolVal = b;
    return v;
  }

  /// \return an unmaterialized numeric constant (preserving -0.0).
  static ExprVal makeNumber(double d) {
    ExprVal v{};
    v.kind = Kind::Const;
    v.constKind = ConstKind::Number;
    v.numVal = d;
    return v;
  }

  /// \return an unmaterialized string constant.
  static ExprVal makeString(UniqueString *s) {
    ExprVal v{};
    v.kind = Kind::Const;
    v.constKind = ConstKind::String;
    v.strVal = s;
    return v;
  }

  /// \return a `this` ExprVal held in register \p r.
  static ExprVal makeThis(uint32_t r, bool isTemp = false) {
    ExprVal v{};
    v.kind = Kind::This;
    v.reg = r;
    v.isTemp = isTemp;
    v.isImmutable = !isTemp;
    return v;
  }

  /// \return true if this value aliases a mutable local variable register
  /// (not an owned temp and not an immutable cached register).
  bool isMutableLocal() const {
    return kind == Kind::Reg && !isTemp && !isImmutable;
  }
};

/// The local variable registers that evaluating a subexpression may assign.
/// An uncaptured local changes only through an assignment or update naming
/// it in the current function, so an earlier operand holding a local needs a
/// copy only if that local's register is in the set of a later operand.
class LocalMutationSet {
 public:
  /// \return a set that may assign every local.
  static LocalMutationSet all() {
    LocalMutationSet s{};
    s.size_ = kAll;
    return s;
  }

  /// \return true if the set already represents "may assign any local".
  bool isAll() const {
    return size_ == kAll;
  }

  /// \return true if register \p reg may be assigned.
  bool mayMutate(uint32_t reg) const {
    if (size_ == kAll)
      return true;
    for (uint8_t i = 0; i < size_; ++i) {
      if (regs_[i] == reg)
        return true;
    }
    return false;
  }

  /// \return true if \p val is a mutable local that may be assigned.
  bool mayClobber(const ExprVal &val) const {
    return val.isMutableLocal() && mayMutate(val.reg);
  }

  /// Record that register \p reg may be assigned. Past kMaxRegs registers
  /// the set becomes "may assign any local".
  void addReg(uint32_t reg);

  /// Record that any local may be assigned.
  void setAll() {
    size_ = kAll;
  }

  /// Add every register of \p other to this set.
  void unionWith(const LocalMutationSet &other);

 private:
  /// Most registers tracked individually. Fixed inline storage keeps the set
  /// trivially copyable with zero heap allocations and bounds suffix sets of a
  /// long argument list to linear time.
  static constexpr uint8_t kMaxRegs = 8;

  /// Sentinel size_ value meaning any local may be assigned.
  static constexpr uint8_t kAll = kMaxRegs + 1;

  /// Registers that may be assigned, without duplicates (first size_ entries).
  uint32_t regs_[kMaxRegs];

  /// Number of entries in regs_, or kAll when any local may be assigned.
  uint8_t size_{0};
};

/// Bit-exact constant cache key for prepended `constPrologue_` entries.
/// Distinguishes +0.0 (0x0) from -0.0 (0x8000000000000000) and canonicalizes
/// all NaNs to 0xfff8000000000000. Never represents strings or BigInts.
struct DirectConstKey {
  enum class Kind : uint8_t {
    Undefined = 0,
    Null = 1,
    False = 2,
    True = 3,
    Number = 4,
    EmptySentinel = 0xFE,
    TombstoneSentinel = 0xFF,
  };

  /// Canonical quiet NaN bit pattern matching BytecodeInstructionGenerator.
  static constexpr uint64_t kCanonicalNaNBits = 0xfff8000000000000ULL;

  Kind kind{Kind::Undefined};
  uint64_t bits{0};

  /// \return a key representing `undefined`.
  static DirectConstKey makeUndefined() {
    return DirectConstKey{Kind::Undefined, 0};
  }

  /// \return a key representing `null`.
  static DirectConstKey makeNull() {
    return DirectConstKey{Kind::Null, 0};
  }

  /// \return a key representing boolean \p b.
  static DirectConstKey makeBool(bool b) {
    return DirectConstKey{b ? Kind::True : Kind::False, 0};
  }

  /// \return a bit-exact key representing number \p d, preserving -0.0 vs +0.0
  /// and canonicalizing all NaNs.
  static DirectConstKey makeNumber(double d) {
    uint64_t b = std::isnan(d) ? kCanonicalNaNBits : llvh::DoubleToBits(d);
    return DirectConstKey{Kind::Number, b};
  }

  bool operator==(const DirectConstKey &other) const {
    return kind == other.kind && bits == other.bits;
  }

  bool operator!=(const DirectConstKey &other) const {
    return !(*this == other);
  }
};

} // namespace hbc
} // namespace hermes

namespace llvh {

template <>
struct DenseMapInfo<hermes::hbc::DirectConstKey> {
  using Key = hermes::hbc::DirectConstKey;

  static Key getEmptyKey() {
    return Key{Key::Kind::EmptySentinel, 0};
  }

  static Key getTombstoneKey() {
    return Key{Key::Kind::TombstoneSentinel, 0};
  }

  static unsigned getHashValue(const Key &k) {
    return static_cast<unsigned>(
        hash_combine(static_cast<uint8_t>(k.kind), k.bits));
  }

  static bool isEqual(const Key &a, const Key &b) {
    return a == b;
  }
};

} // namespace llvh

namespace hermes {
namespace hbc {

/// Compile-time bitset indexed by `ESTree::NodeKind` for O(1) node filtering in
/// `DirectTreeWalker` without per-node indirect callback invocations.
struct DirectNodeKindMask {
  static constexpr size_t kNumKinds = 0
#define ESTREE_FIRST(NAME, ...) +1
#define ESTREE_LAST(NAME) +1
#define ESTREE_NODE_0_ARGS(NAME, ...) +1
#define ESTREE_NODE_1_ARGS(NAME, ...) +1
#define ESTREE_NODE_2_ARGS(NAME, ...) +1
#define ESTREE_NODE_3_ARGS(NAME, ...) +1
#define ESTREE_NODE_4_ARGS(NAME, ...) +1
#define ESTREE_NODE_5_ARGS(NAME, ...) +1
#define ESTREE_NODE_6_ARGS(NAME, ...) +1
#define ESTREE_NODE_7_ARGS(NAME, ...) +1
#define ESTREE_NODE_8_ARGS(NAME, ...) +1
#define ESTREE_NODE_9_ARGS(NAME, ...) +1
#define ESTREE_NODE_10_ARGS(NAME, ...) +1
#include "hermes/AST/ESTree.def"
      ;
  static constexpr size_t kNumWords = (kNumKinds + 63) / 64;
  static_assert(kNumWords <= 6, "Unexpectedly large ESTree::NodeKind count");

  uint64_t words[kNumWords]{};

  constexpr DirectNodeKindMask() = default;

  constexpr DirectNodeKindMask(std::initializer_list<ESTree::NodeKind> kinds) {
    for (ESTree::NodeKind k : kinds) {
      set(k);
    }
  }

  constexpr void set(ESTree::NodeKind kind) {
    const size_t idx = static_cast<size_t>(kind);
    words[idx >> 6] |= (uint64_t{1} << (idx & 63));
  }

  constexpr bool test(uint32_t kind) const {
    return (words[kind >> 6] & (uint64_t{1} << (kind & 63))) != 0;
  }

  constexpr bool test(ESTree::NodeKind kind) const {
    return test(static_cast<uint32_t>(kind));
  }

  constexpr DirectNodeKindMask operator|(const DirectNodeKindMask &rhs) const {
    DirectNodeKindMask out{};
    for (size_t i = 0; i < kNumWords; ++i) {
      out.words[i] = words[i] | rhs.words[i];
    }
    return out;
  }

  constexpr DirectNodeKindMask operator~() const {
    DirectNodeKindMask out{};
    for (size_t i = 0; i < kNumWords; ++i) {
      out.words[i] = ~words[i];
    }
    return out;
  }
};

/// Walk \p root using a single compiled ESTree RecursiveVisitorDispatch.
/// Only nodes whose kind is set in \p interestMask invoke \p onEnter (and
/// \p onLeave if non-null when \p onEnter returned true); all other nodes
/// descend directly into children (skipping verified leaf nodes).
/// \p stopFlag (if non-null) halts traversal immediately once `*stopFlag`
/// becomes true. \p onDepthExceeded (if non-null) is invoked if recursion
/// depth exceeds kASTMaxRecursionDepth.
void walkDirectESTree(
    ESTree::Node *root,
    const DirectNodeKindMask &interestMask,
    llvh::function_ref<bool(ESTree::Node *)> onEnter,
    llvh::function_ref<void(ESTree::Node *)> onLeave = {},
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded = {},
    const bool *stopFlag = nullptr);

/// Walk \p root within the current function's executable AST using the single
/// compiled ESTree RecursiveVisitorDispatch, stopping at nested execution
/// boundaries (FunctionLikeNode, StaticBlockNode, ClassPrivatePropertyNode,
/// ClassPropertyNode::_value, and MethodDefinitionNode::_value) while still
/// invoking \p onEnter on boundary nodes included in \p interestMask and
/// descending into computed keys on ClassPropertyNode and MethodDefinitionNode.
void walkDirectExecutableAST(
    ESTree::Node *root,
    const DirectNodeKindMask &interestMask,
    llvh::function_ref<bool(ESTree::Node *)> onEnter,
    llvh::function_ref<void(ESTree::Node *)> onLeave = {},
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded = {},
    const bool *stopFlag = nullptr);

/// Single-pass direct AST-to-HBC emitter for one JavaScript function.
/// Composes RawBCGen privately instead of inheriting from
/// BytecodeInstructionGenerator so every emitted instruction is compile-time
/// guaranteed to pass through wide-mode-safe register helpers.
class DirectFuncEmitter {
 public:
  /// Sentinel register index meaning invalid / unallocated.
  static constexpr uint32_t kInvalidReg = ExprVal::kInvalidReg;

  /// Sentinel destination register meaning the caller has no preference.
  static constexpr uint32_t kNoReg = kInvalidReg;

  /// Immutable layout shared between a generator/async outer function and its
  /// synchronous inner state-machine function (defined below).
  struct GeneratorLayout;

  /// Construct an emitter for one pending function worklist item.
  DirectFuncEmitter(
      DirectModuleContext &modCtx,
      const DirectPendingFunc &pending,
      const GeneratorLayout *genLayout = nullptr,
      DirectBatchTransaction::StagedFunctionDebugData *deferredDebugData =
          nullptr);

  ~DirectFuncEmitter();

  /// \return maximum simultaneous spill slots needed across all suspension
  /// points in a GeneratorInner function (0 for non-inner functions).
  uint32_t getMaxSpillSlots() const {
    return maxSpillSlots_;
  }

  /// Emit bytecode for this function (retrying in wide mode if body registers
  /// exceed 256) and return the resulting BytecodeFunction, or nullptr on
  /// encoding/overflow error.
  std::unique_ptr<BytecodeFunction> emit();

  /// Build a lazy-stub BytecodeFunction (FrameSize = 0, BytecodeSizeInBytes =
  /// 0, DirectFunctionMeta::Kind::Lazy) and stage its FunctionSourceTable entry
  /// for a lazily parsed child function.
  static std::unique_ptr<BytecodeFunction> buildLazyStubFunction(
      DirectModuleContext &modCtx,
      const DirectPendingFunc &pending);

 private:
  /// Thin wrapper exposing opcodes_ and reset() on BytecodeInstructionGenerator
  /// exclusively to DirectFuncEmitter's wide-safe instruction wrappers.
  class RawBCGen : public BytecodeInstructionGenerator {
   public:
    std::vector<opcode_atom_t> &opcodesMut() {
      return opcodes_;
    }
    const std::vector<opcode_atom_t> &opcodes() const {
      return opcodes_;
    }
    void reset() {
      opcodes_.clear();
      encodingError_ = false;
    }
    void appendBytes(const uint8_t *buf, size_t n) {
      sizeCheck<offset_t>(
          opcodes_.size() + n, "too many bytecode instructions created.");
      opcodes_.insert(opcodes_.end(), buf, buf + n);
    }
    static void putU16(uint8_t *p, uint16_t v) {
      p[0] = static_cast<uint8_t>(v);
      p[1] = static_cast<uint8_t>(v >> 8);
    }
    static void putU32(uint8_t *p, uint32_t v) {
      p[0] = static_cast<uint8_t>(v);
      p[1] = static_cast<uint8_t>(v >> 8);
      p[2] = static_cast<uint8_t>(v >> 16);
      p[3] = static_cast<uint8_t>(v >> 24);
    }
    /// Emit the opcode of the jump \p op. Jumps always have one byte.
    /// \return the location of the instruction.
    offset_t emitJumpOpCode(Operator op) {
      assert(!inst::isExtOpCode(static_cast<inst::OpCode>(op)) && "not a jump");
      offset_t loc = getCurrentLocation();
      emitUInt8(static_cast<uint8_t>(op));
      return loc;
    }
    static size_t putSizedUInt(uint8_t *p, uint32_t val, uint8_t size) {
      assert((size == 1 || size == 2 || size == 4) && "invalid operand width");
      assert(
          (size == 4 || val <= (size == 1 ? UINT8_MAX : UINT16_MAX)) &&
          "operand value exceeds width");
      if (size == 1) {
        p[0] = static_cast<uint8_t>(val);
        return 1;
      }
      if (size == 2) {
        putU16(p, static_cast<uint16_t>(val));
        return 2;
      }
      putU32(p, val);
      return 4;
    }
  };

  /// Pending post-instruction wide-register spill write-back (`MovLong wideReg,
  /// scratchReg`).
  struct PendingSpill {
    uint32_t wideReg{kInvalidReg};
    uint8_t scratchReg{0};
    bool active{false};
  };

  /// RAII guard temporarily updating \c curLoc_ when \p next is valid.
  class ScopedLocChange {
    SMLoc &slot_;
    SMLoc saved_;

   public:
    ScopedLocChange(SMLoc &slot, SMLoc next) : slot_(slot), saved_(slot) {
      if (next.isValid())
        slot_ = next;
    }
    ScopedLocChange(const ScopedLocChange &) = delete;
    ScopedLocChange &operator=(const ScopedLocChange &) = delete;
    ~ScopedLocChange() {
      slot_ = saved_;
    }
  };

  /// RAII guard incrementing and restoring \c curLoopDepth_ across loop
  /// regions.
  class LoopDepthGuard {
    uint32_t &depth_;

   public:
    explicit LoopDepthGuard(uint32_t &depth) : depth_(depth) {
      ++depth_;
    }
    LoopDepthGuard(const LoopDepthGuard &) = delete;
    LoopDepthGuard &operator=(const LoopDepthGuard &) = delete;
    ~LoopDepthGuard() {
      --depth_;
    }
  };
  /// 3-state TDZ initialization lattice keyed by physical binding ID.
  enum class TdzState : uint8_t {
    Uninit = 0,
    MaybeInit = 1,
    DefInit = 2,
  };

  /// Map from packed physical binding ID -> current TDZ lattice state.
  using TdzStateMap = llvh::DenseMap<uint64_t, TdzState>;

  /// Storage location of a non-global Decl owned by this function.
  struct DeclStorage {
    enum class Kind : uint8_t { LocalReg, EnvSlot };
    Kind kind{Kind::LocalReg};
    uint32_t envDepth{0};
    uint32_t index{0};
    DirectScopeID scopeID{kInvalidDirectScopeID};
  };

  /// Active materialized Environment register frame within this function.
  struct ActiveEnvFrame {
    uint32_t envDepth{0};
    uint32_t envReg{kInvalidReg};
    DirectScopeID directScopeID{kInvalidDirectScopeID};
  };

  /// Kind of per-iteration block-scoped loop environment layout.
  enum class LoopEnvKind : uint8_t {
    None,
    WhileBodyEnv,
    WhileTestEnv,
    ForBodyEnv,
    ForScopedEnv,
    ForInOfEnv,
  };

  /// Pre-computed per-iteration environment layout and per-attempt register
  /// assignments for a capturing ES6 loop (immutable pre-pass fields stay
  /// intact across wide-mode retries and outer/inner swaps; per-attempt
  /// register fields are overwritten in assignFixedRegisters()).
  struct LoopEnvInfo {
    LoopEnvKind kind{LoopEnvKind::None};
    DirectScopeID iterScopeID{kInvalidDirectScopeID};
    uint32_t iterEnvDepth{0};
    uint32_t iterEnvSize{0};

    /// Distinct outer header physical environment for ForBodyEnv under
    /// DebugInfoSetting::ALL or inside generators so pausing in the `for (let)`
    /// header vs. body carries distinct DirectScopeIDs and never leaves header
    /// bindings in unspilled LocalRegs.
    DirectScopeID outerScopeID{kInvalidDirectScopeID};
    uint32_t outerEnvDepth{0};
    uint32_t outerEnvSize{0};

    /// Outer <-> inner variable copy mapping for body-only capturing `for`
    /// loops (initialOuterStorage is EnvSlot when outerScopeID is valid, or
    /// default LocalReg resolved per-attempt into forVarOuterStorage).
    struct ForVarCopy {
      const sema::Decl *decl{nullptr};
      DeclStorage initialOuterStorage{};
      DeclStorage innerStorage{};
    };
    llvh::SmallVector<ForVarCopy, 4> forVarCopies{};

    /// Header declarations carried between iterations of ForScopedEnv loops.
    llvh::SmallVector<const sema::Decl *, 4> scopedCarryDecls{};

    /// Per-attempt mutable register assignments (reset in
    /// assignFixedRegisters() on every attempt).
    uint32_t envReg{kInvalidReg};
    uint32_t outerEnvReg{kInvalidReg};
    uint32_t scopedFirstReg{kInvalidReg};
    /// Parallel to forVarCopies (resolved EnvSlot or per-attempt LocalReg).
    llvh::SmallVector<DeclStorage, 4> forVarOuterStorage{};
    /// Parallel to scopedCarryDecls.
    llvh::SmallVector<uint32_t, 4> scopedCarryRegs{};
  };

  /// Private `(finKind, finVal)` completion slots in `genEnv` for one
  /// cleanup-bearing construct (`try/finally`, `for-of`, `for-await-of`,
  /// `ArrayPattern`).
  struct CleanupSlotPair {
    uint32_t finKindSlot{UINT32_MAX};
    uint32_t finValSlot{UINT32_MAX};
  };

  /// Canonical scope/environment snapshot captured at `enterTry` for a
  /// single-body generator cleanup handler.
  struct CleanupEntryState {
    sema::LexicalScope *lexScope{nullptr};
    DirectScopeID directScopeID{kInvalidDirectScopeID};
    uint32_t envReg{kInvalidReg};
    uint32_t envDepth{0};
    size_t envStackSize{0};
  };

  /// Function-wide transfer target registered for a `break`/`continue` crossing
  /// a generator cleanup handler, keyed by `packTransferKey(labelIndex,
  /// isContinue)`.
  struct TransferTargetEntry {
    uint64_t key{0};
    offset_t resolvedOffset{DirectLabel::kUnbound};
  };

  /// Pack `(labelIndex, isContinue)` into a uint64_t DenseMap key (llvh has no
  /// `DenseMapInfo<bool>` specialization).
  static uint64_t packTransferKey(uint32_t labelIndex, bool isContinue) {
    return (static_cast<uint64_t>(labelIndex) << 1) |
        static_cast<uint64_t>(isContinue ? 1 : 0);
  }

  /// Control flow change kind when unwinding SurroundingTry finalizers.
  enum class ControlFlowChange : uint8_t { Break, Continue };

  /// Active protected region (`try`/`catch`/`finally`, `for-of`, or
  /// `ArrayPattern` iterator close).
  struct SurroundingTry {
    SurroundingTry *outer{nullptr};
    uint32_t depth{0};
    sema::LexicalScope *savedLexScope{nullptr};
    DirectScopeID savedDirectScopeID{kInvalidDirectScopeID};
    uint32_t savedEnvReg{kInvalidReg};
    uint32_t savedEnvDepth{0};
    size_t savedEnvStackSize{0};
    uint32_t curRangeStart{0};
    bool rangeOpen{true};
    DirectLabel catchLabel{};
    llvh::SmallVector<std::pair<uint32_t, uint32_t>, 2> ranges{};
    std::function<void(ControlFlowChange, DirectLabel *)> genFinalizer{};
    TdzStateMap catchTdzState{};
    bool hasCatchTdzEntry{false};
    /// True for synthetic outer generator catch (`genOuterTry_`) whose handler
    /// only marks `$state = Completed` and rethrows without reading user TDZ
    /// bindings (avoids Theta(N^2) TDZ merging across top-level `let`s).
    bool skipCatchTdzMerge{false};

    /// Generator unified cleanup state machine fields (unused when
    /// `!isGeneratorInner()`).
    uint32_t cleanupDepth{0};
    SurroundingTry *parentCleanup{nullptr};
    SurroundingTry *nearestCleanup{nullptr};
    DirectLabel *genReturnTarget{nullptr};
    uint32_t finKindSlot{UINT32_MAX};
    uint32_t finValSlot{UINT32_MAX};
    DirectLabel *finBodyLabel{nullptr};
    DirectLabel *genReturnLabel{nullptr};
    CleanupEntryState savedEntryState{};
    TdzStateMap finEntryTdz{};
    bool hasFinEntryTdz{false};

    LLVM_ATTRIBUTE_NOINLINE SurroundingTry();
    LLVM_ATTRIBUTE_NOINLINE ~SurroundingTry();
  };

  /// Unsorted exception handler record tagged with nesting depth and insertion
  /// order (for deterministic sort tie-breaking without std::stable_sort).
  struct DirectExceptionHandler {
    uint32_t start{0};
    uint32_t end{0};
    uint32_t target{0};
    uint32_t depth{0};
    uint32_t order{0};
  };

  /// Break/continue label entry indexed by LabelDecorationBase::getLabelIndex.
  struct GotoLabel {
    DirectLabel *breakTarget{nullptr};
    DirectLabel *continueTarget{nullptr};
    SurroundingTry *surroundingTry{nullptr};
    uint32_t labelIndex{UINT32_MAX};
    uint32_t breakCleanupDepth{0};
    uint32_t continueCleanupDepth{0};
  };

  /// RAII guard registering a break/continue entry in \c labels_ and restoring
  /// the prior slot on scope exit so stack \c DirectLabel pointers never
  /// dangle.
  class ScopedLabel {
    DirectFuncEmitter &emitter_;
    uint32_t idx_{0};
    GotoLabel prev_{};
    bool active_{false};

   public:
    ScopedLabel(
        DirectFuncEmitter &emitter,
        ESTree::LabelDecorationBase *node,
        DirectLabel *breakTarget,
        DirectLabel *continueTarget,
        bool isClosingLoop = false);
    ScopedLabel(const ScopedLabel &) = delete;
    ScopedLabel &operator=(const ScopedLabel &) = delete;
    ~ScopedLabel();
  };

  /// Recorded UIntSwitchImm instruction awaiting post-concatenation table
  /// serialization.
  struct UIntSwitchRecord {
    uint32_t instBodyOff{0};
    uint32_t defaultBodyOff{0};
    uint32_t minVal{0};
    std::vector<uint32_t> targetBodyOffs{};
  };

  /// Recorded StringSwitchImm instruction awaiting post-concatenation table
  /// serialization.
  struct StringSwitchRecord {
    uint32_t instBodyOff{0};
    uint32_t defaultBodyOff{0};
    std::vector<std::pair<uint32_t, uint32_t>> cases{};
  };

  /// Recorded outgoing call argument MovLong destination operand to patch once
  /// final frameSize is known.
  struct CallArgFixup {
    uint32_t dstOperandOffset{0};
    uint32_t argIndex{0};
  };

  /// Evaluated assignment / update target (identifier, member, `super` member,
  /// or private property expression).
  struct DirectLRef {
    enum class Kind : uint8_t {
      Ident,
      /// An identifier behind a `with`.
      WithIdent,
      MemberById,
      MemberByVal,
      SuperPropById,
      SuperPropByVal,
      PrivateProp,
    };
    Kind kind{Kind::Ident};
    const sema::Decl *decl{nullptr};
    UniqueString *identName{nullptr};
    SMLoc loc{};
    uint32_t objReg{kInvalidReg};
    bool objIsTemp{false};
    uint32_t thisReg{kInvalidReg};
    bool thisIsTemp{false};
    uint32_t propReg{kInvalidReg};
    bool propIsTemp{false};
    uint32_t propId{0};
    UniqueString *propName{nullptr};
  };

  /// Coherent parent-environment tuple for creating a nested closure (all four
  /// fields always refer to the exact same physical Environment).
  struct ClosureParentEnv {
    uint32_t envReg{kInvalidReg};
    bool envIsTemp{false};
    uint32_t incomingEnvDepth{0};
    DirectScopeID parentDirectScopeID{kInvalidDirectScopeID};
    const DirectScopeTable *parentScopeTable{nullptr};
  };

  /// Diagnostic staged during one emission attempt and flushed to
  /// SourceErrorManager only after the winning attempt finishes.
  struct StagedDiag {
    SourceErrorManager::DiagKind kind{SourceErrorManager::DK_Error};
    SMLoc loc{};
    SMRange range{};
    std::string msg{};
    Warning warnCat{Warning::NoWarning};
    bool hasWarnCat{false};
  };

  DirectModuleContext &modCtx_;
  Context &context_;
  sema::SemContext &semCtx_;
  const Keywords &kw_;

  uint32_t funcID_;
  DirectFuncKind funcKind_;
  DirectGenRole genRole_;
  const GeneratorLayout *genLayout_{nullptr};
  DirectBatchTransaction::StagedFunctionDebugData *deferredDebugData_{nullptr};
  ESTree::FunctionLikeNode *funcNode_;
  ESTree::Node *parentNode_;
  SMRange overrideSourceRange_;
  ESTree::ClassLikeNode *classNode_;
  ESTree::StaticBlockNode *staticBlockNode_;
  const DirectClassMeta *classMeta_;
  sema::FunctionInfo *semInfo_;
  Identifier originalName_;
  Identifier className_;
  uint32_t incomingEnvDepth_;
  DirectScopeID parentDirectScopeID_;
  const DirectScopeTable *parentScopeTable_;
  DirectCapturedState curCapturedState_;
  bool isGlobalProgram_;
  bool isEval_;
  bool isArrowLike_;
  bool strictMode_;
  DebugInfoSetting debugSetting_;
  bool debugMode_;
  bool emitAsyncBreakCheck_;
  bool enableTDZ_;

  /// Raw bytecode stream generator (private member so every instruction must
  /// pass through DirectFuncEmitter's wide-mode-safe wrappers).
  RawBCGen bcGen_{};

  /// Whether wide-mode (>256 body register) spilling is active.
  bool wideMode_{false};

  /// Set on first register index >= 256 in normal mode, triggering a wide-mode
  /// retry of ONLY this function.
  bool hitWideModeLimit_{false};

  /// Set when an environment size or slot index exceeds the HBC UInt16
  /// addressable range (`slot > UINT16_MAX` / `size > UINT16_MAX + 1`).
  bool encodingOverflow_{false};

  /// Cumulative recursive `genAssignmentExpr` depth across nested `=` chains,
  /// bounding native C++ stack depth while preserving the 64-link fast path.
  uint32_t assignRecursionDepth_{0};

  /// True while emitting a provably unreachable constant-condition `if` arm
  /// (so nested `try/finally` blocks emit their finalizer once instead of
  /// duplicating exponentially while still preserving every diagnostic).
  bool inDeadBranch_{false};

  /// Pre-passed scope-to-capturing-loop/class ownership (computed once per
  /// function before normal/wide attempts so DirectScopeTable never duplicates
  /// rows).
  llvh::DenseMap<const sema::LexicalScope *, const ESTree::Node *>
      scopeOwner_{};
  llvh::DenseMap<const ESTree::ClassLikeNode *, const DirectClassMeta *>
      classMetaMap_{};
  llvh::SmallVector<const ESTree::Node *, 4> loopPreOrder_{};
  llvh::
      DenseMap<const ESTree::Node *, llvh::SmallVector<sema::LexicalScope *, 4>>
          loopOwnedScopes_{};

  /// Pre-passed materialized EnvSlot bindings (computed once per function).
  llvh::SmallVector<std::pair<const sema::Decl *, DeclStorage>, 8>
      envDeclStorage_{};

  /// Storage map for declarations belonging to this function.
  llvh::DenseMap<const sema::Decl *, DeclStorage> declStorage_{};

  /// Cached outer-environment slot lookups for declarations from enclosing
  /// functions.
  llvh::DenseMap<const sema::Decl *, EnvSlotRef> outerDeclCache_{};

  /// Cached outer-environment private method/accessor slot lookups from
  /// enclosing class scopes.
  llvh::DenseMap<const sema::Decl *, DirectPrivateSlotInfo>
      outerPrivateCache_{};

  /// Per-iteration environment descriptors (immutable across retries) and
  /// per-attempt mutable register assignments for capturing ES6 loops.
  llvh::DenseMap<const ESTree::Node *, LoopEnvInfo> loopEnvInfo_{};

  /// Pre-passed hidden homeObject EnvSlotRef for ObjectExpressionNodes with
  /// ES6 methods or accessors needing a homeObject (`usesSuper`, arrows, lazy
  /// methods, or DebugInfoSetting::ALL).
  llvh::DenseMap<const ESTree::ObjectExpressionNode *, EnvSlotRef>
      objHomeObjectSlots_{};

  /// True if prepassEnvScopes() allocated `curCapturedState_.argumentsSlot` in
  /// this function's own root environment (rather than inheriting it).
  bool ownsArgumentsSlot_{false};

  /// DenseMapInfo for `{astNode, static_cast<uint8_t>(DirectFuncKind)}` keys
  /// (llvh::DenseMapInfo has no specialization for uint8_t).
  struct DirectChildKeyInfo {
    using Key = std::pair<const void *, uint8_t>;
    using PtrInfo = llvh::DenseMapInfo<const void *>;

    static Key getEmptyKey() {
      return {PtrInfo::getEmptyKey(), 0xFF};
    }
    static Key getTombstoneKey() {
      return {PtrInfo::getTombstoneKey(), 0xFE};
    }
    static unsigned getHashValue(const Key &k) {
      return static_cast<unsigned>(
          llvh::hash_combine(PtrInfo::getHashValue(k.first), k.second));
    }
    static bool isEqual(const Key &a, const Key &b) {
      return a.first == b.first && a.second == b.second;
    }
  };

  /// Mapping from {astNode, DirectFuncKind} -> reserved funcID (prevents
  /// duplicate child reservations on wide-mode retries or finally re-emission
  /// while keeping synthetic helpers on the same ClassLikeNode distinct).
  llvh::DenseMap<std::pair<const void *, uint8_t>, uint32_t, DirectChildKeyInfo>
      compiledChildIDs_{};

  /// Frame layout boundaries.
  uint32_t scratchEnd_{0};
  uint32_t widePrologueStart_{0};
  uint32_t widePrologueLimit_{0};
  uint32_t widePrologueNext_{0};
  uint32_t wideShortTempStart_{0};
  uint32_t wideShortTempEnd_{0};
  uint32_t localStart_{0};
  uint32_t fixedLocalEnd_{0};
  uint32_t nextReg_{0};
  uint32_t maxCallArgs_{0};
  llvh::SmallVector<uint32_t, 16> shortFreeTemps_{};
  llvh::SmallVector<uint32_t, 16> freeTempRegs_{};

  /// Dedicated fixed registers allocated during the pre-pass.
  uint32_t argsReg_{kInvalidReg};
  uint32_t rootEnvReg_{kInvalidReg};
  uint32_t thisReg_{kInvalidReg};
  uint32_t globalReturnReg_{kInvalidReg};

  /// Prepended `constPrologue_` caches (strictly non-allocating allowlist ONLY:
  /// GetGlobalObject, short GetParentEnvironment, and non-string/non-BigInt
  /// LoadConst*). All cached registers are monotonically allocated via
  /// `widePrologueNext_++` (in wide mode) or `nextReg_++` (in normal mode),
  /// marked immutable, and never returned to temp pools.
  static constexpr uint32_t kGlobalObjCacheLimitNormal = 192;
  static constexpr uint32_t kConstCacheLimitNormal = 160;
  static constexpr uint32_t kWideProloguePoolSize = 24;
  static constexpr uint32_t kWideShortTempPoolSize = 16;
  static constexpr uint32_t kWideModeUpfrontLocalCap = 220;

  uint32_t globalObjReg_{kInvalidReg};
  llvh::DenseMap<uint32_t, uint32_t> parentEnvCache_{};
  llvh::SmallVector<std::pair<uint8_t, uint32_t>, 4> parentEnvPrologue_{};
  llvh::DenseMap<DirectConstKey, uint32_t> constCache_{};
  llvh::DenseSet<DirectConstKey> constSeenOnce_{};
  llvh::SmallVector<std::pair<DirectConstKey, uint32_t>, 16>
      constPrologueEntries_{};
  uint32_t curLoopDepth_{0};
#ifndef NDEBUG
  /// Tracks immutable prologue-cached registers in debug builds so any
  /// accidental write or freeTemp asserts immediately.
  llvh::DenseSet<uint32_t> prologueRegs_{};

  /// Tracks which virtual registers have been written on the current attempt
  /// inside `GeneratorInner` so `emitYieldPoint` asserts immediately if any
  /// unwritten register would be spilled (preventing JIT syncToFrame asserts).
  llvh::DenseSet<uint32_t> debugWrittenRegs_{};

  void markRegWritten(uint32_t reg) {
    if (isGeneratorInner() && reg != kInvalidReg) {
      debugWrittenRegs_.insert(reg);
    }
  }
  void clearRegWritten(uint32_t reg) {
    if (isGeneratorInner() && reg != kInvalidReg) {
      debugWrittenRegs_.erase(reg);
    }
  }
#else
  void markRegWritten(uint32_t) {}
  void clearRegWritten(uint32_t) {}
#endif

  /// Active materialized environment state.
  bool materializeRoot_{false};
  uint32_t rootEnvSize_{0};
  DirectScopeID rootDirectScopeID_{kInvalidDirectScopeID};
  uint32_t curEnvDepth_{0};
  uint32_t curEnvReg_{kInvalidReg};
  DirectScopeID curDirectScopeID_{kInvalidDirectScopeID};
  sema::LexicalScope *curLexScope_{nullptr};

  /// Emitting the access to the declaration of an identifier behind a `with`,
  /// which may not be executed even if the expression is, so a TDZ violation
  /// isn't reported at compile time.
  bool inWithFallback_{false};
  llvh::SmallVector<ActiveEnvFrame, 4> envStack_{};

  /// Break/continue label table sized to semInfo_->numLabels.
  llvh::SmallVector<GotoLabel, 4> labels_{};

  /// Innermost active SurroundingTry (nullptr when not inside a try).
  SurroundingTry *surroundingTry_{nullptr};

  /// Current 3-state TDZ lattice map keyed by packed PhysicalBindingID.
  TdzStateMap curTdzState_{};

  /// True after an unconditional transfer (`return`/`break`/`continue`/`throw`)
  /// in the current straight-line sequence (reset on label bind).
  bool blockTerminated_{false};

  /// Body offset immediately after the most recently emitted terminator opcode
  /// (`Ret`/`Throw`/`Jmp`), used to verify no dead trailing instruction was
  /// emitted past the terminator before eliding the implicit epilogue `Ret`.
  uint32_t lastTerminatedPC_{UINT32_MAX};

  /// Recorded outgoing call argument MovLong fixups.
  llvh::SmallVector<CallArgFixup, 16> callArgFixups_{};

  /// Recorded switches awaiting post-concatenation table serialization.
  llvh::SmallVector<UIntSwitchRecord, 2> uintSwitches_{};
  llvh::SmallVector<StringSwitchRecord, 2> stringSwitches_{};

  /// Next allocatable property inline cache indices (0..254, 255 = disabled).
  uint8_t nextReadCacheIdx_{0};
  uint8_t nextWriteCacheIdx_{0};
  uint8_t nextPrivateNameCacheIdx_{0};

  /// Unsorted exception handlers collected from SurroundingTry regions.
  llvh::SmallVector<DirectExceptionHandler, 4> rawExceptionHandlers_{};

  /// Final sorted exception handlers for BytecodeFunction.
  std::vector<HBCExceptionHandlerInfo> exceptionHandlers_{};

  /// Per-function raw debug locations shifted by +P after constPrologue_
  /// concatenation (staged into DirectBatchTransaction on winning attempt).
  llvh::SmallVector<DirectBatchTransaction::StagedDebugLocation, 0>
      debugLocations_{};

  /// Current AST source location and 1-based statement counter for debug info.
  SMLoc curLoc_{};
  uint32_t statementCount_{0};
  bool hasEmittedDebugLoc_{false};
  bool lastLocWasValid_{false};
  bool hasRootEnvPublished_{false};

  /// Diagnostics staged during the current emission attempt (cleared in
  /// resetForAttempt() and flushed once after the winning attempt finishes).
  llvh::SmallVector<StagedDiag, 0> stagedDiags_{};

  /// Cached `{shapeIdx, valOff}` literal-buffer pairs for `{value: undefined,
  /// done: false}` ([0]) and `{value: undefined, done: true}` ([1]), cleared on
  /// every attempt reset so wide-mode retries never reuse truncated buffers.
  struct IterResultShapeCache {
    bool valid{false};
    uint32_t shapeIdx{0};
    uint32_t valOff{0};
  };

  /// Per-attempt state allocated ONLY for `GeneratorInner` functions so regular
  /// functions pay zero constructor/destructor/reset overhead for generator
  /// containers.
  struct GenState {
    IterResultShapeCache iterResultShapes[2]{};
    llvh::SmallVector<uint32_t, 16> liveTempRegs{};
    llvh::SmallVector<uint32_t, 8> activeFixedRegs{};
    llvh::SmallVector<DirectLabel, 8> genResumeLabels{};
    llvh::SmallVector<TransferTargetEntry, 4> transferTargets{};
    DirectLabel *genTransferDispatchLabel{nullptr};
    size_t cleanupCursor{0};
    /// Lazily populated O(1) lookup table for large out-of-order cleanup sets
    /// (e.g. 30,000-link reverse-stored `[x] = ...` chains in generators).
    llvh::DenseMap<const ESTree::Node *, CleanupSlotPair> cleanupSlotMap{};
  };

  /// Generator/async state-machine scalars (reset per attempt in
  /// resetForAttempt()).
  uint32_t actionReg_{kInvalidReg};
  uint32_t valueReg_{kInvalidReg};
  uint32_t genScratchReg_{kInvalidReg};
  uint32_t maxSpillSlots_{0};
  uint32_t finalGenEnvSize_{0};
  uint32_t innerFuncID_{0};
  std::unique_ptr<GenState> gen_{};
  bool inSyntheticGenCode_{false};

  /// Resume dispatch behavior after a generator suspension point reloads its
  /// spilled live registers.
  enum class YieldResumeMode : uint8_t {
    /// Standard `yield` / `await` dispatch (`Throw` -> rethrow, `Return` ->
    /// `$handoffVal` + `genReturnTarget`, `Next` -> copy `valueReg_` to dst).
    Standard,
    /// Raw action dispatch for `yield*` (bypasses standard dispatch and falls
    /// through with `actionReg_` and `valueReg_` live).
    RawAction,
  };

  /// Out-of-line generator live-register tracking helpers (called only when
  /// `gen_ != nullptr`, keeping non-generator call sites to a single null
  /// check).
  LLVM_ATTRIBUTE_NOINLINE void pushLiveTempReg(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE void popLiveTempReg(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE void pushActiveFixedReg(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE void popActiveFixedReg(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE bool excludeRegFromSpill(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE void restoreRegToSpill(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE void resolveGenTransferLabel(uint32_t idx);
  LLVM_ATTRIBUTE_NOINLINE void resetGenState();

  /// RAII guard pushing/popping a capturing-loop fixed register on
  /// `gen_->activeFixedRegs` while inside `GeneratorInner` so suspension points
  /// spill and reload it across `yield`/`await`.
  class ScopedActiveFixedReg {
    DirectFuncEmitter &emitter_;
    uint32_t reg_{kInvalidReg};

   public:
    ScopedActiveFixedReg(DirectFuncEmitter &emitter, uint32_t reg)
        : emitter_(emitter), reg_(reg) {
      if (LLVM_UNLIKELY(emitter_.gen_ && reg_ != kInvalidReg)) {
        emitter_.pushActiveFixedReg(reg_);
      }
    }
    ScopedActiveFixedReg(const ScopedActiveFixedReg &) = delete;
    ScopedActiveFixedReg &operator=(const ScopedActiveFixedReg &) = delete;
    ~ScopedActiveFixedReg() {
      if (LLVM_UNLIKELY(emitter_.gen_ && reg_ != kInvalidReg)) {
        emitter_.popActiveFixedReg(reg_);
      }
    }
  };

  /// RAII guard temporarily removing a not-yet-written destination temp from
  /// `gen_->liveTempRegs` across subexpression evaluation inside
  /// `GeneratorInner` so a nested `yield`/`await` never spills an unwritten or
  /// dead result reg.
  class ScopedExcludeFromSpill {
    DirectFuncEmitter &emitter_;
    uint32_t reg_{kInvalidReg};
    bool removed_{false};

   public:
    ScopedExcludeFromSpill(DirectFuncEmitter &emitter, uint32_t reg)
        : emitter_(emitter), reg_(reg) {
      if (LLVM_UNLIKELY(emitter_.gen_ && reg_ != kInvalidReg)) {
        removed_ = emitter_.excludeRegFromSpill(reg_);
      }
    }
    ScopedExcludeFromSpill(const ScopedExcludeFromSpill &) = delete;
    ScopedExcludeFromSpill &operator=(const ScopedExcludeFromSpill &) = delete;
    ~ScopedExcludeFromSpill() {
      if (LLVM_UNLIKELY(removed_)) {
        emitter_.restoreRegToSpill(reg_);
      }
    }
  };

  /// RAII guard suppressing user debug locations (`line=0` gaps, no
  /// `getFuncSourceRange().Start` fallback, `hasRootEnvPublished_ = false`)
  /// across synthetic entry dispatch, resume-reload loops, and post-body cold
  /// blocks inside `GeneratorInner`.
  class ScopedSyntheticGenCode {
    DirectFuncEmitter &emitter_;
    bool savedSynthetic_;
    SMLoc savedLoc_;
    bool savedRootPublished_;

   public:
    explicit ScopedSyntheticGenCode(DirectFuncEmitter &emitter)
        : emitter_(emitter),
          savedSynthetic_(emitter.inSyntheticGenCode_),
          savedLoc_(emitter.curLoc_),
          savedRootPublished_(emitter.hasRootEnvPublished_) {
      emitter_.inSyntheticGenCode_ = true;
      emitter_.curLoc_ = SMLoc{};
      emitter_.hasRootEnvPublished_ = false;
    }
    ScopedSyntheticGenCode(const ScopedSyntheticGenCode &) = delete;
    ScopedSyntheticGenCode &operator=(const ScopedSyntheticGenCode &) = delete;
    ~ScopedSyntheticGenCode() {
      emitter_.inSyntheticGenCode_ = savedSynthetic_;
      emitter_.curLoc_ = savedLoc_;
      emitter_.hasRootEnvPublished_ = savedRootPublished_;
    }
  };

  /// RAII guard emitting an explicit nonzero source location
  /// (`getFuncSourceRange().Start`), coherent root `DebugScopingInfo`, and
  /// `statement = 0` at a specific synthetic instruction (`L_dispatch`'s
  /// `AsyncBreakCheck`, no-suspension `L_case0` `AsyncBreakCheck`, and cold-
  /// block `Throw`s) so async interrupts and `pauseOnThrow uncaught` inspect
  /// root bindings while ordinary stepping (`statement == 0`) skips them.
  class ScopedSyntheticExplicitDebug {
    DirectFuncEmitter &emitter_;
    bool savedSynthetic_;
    SMLoc savedLoc_;
    uint32_t savedEnvReg_;
    sema::LexicalScope *savedLexScope_;
    DirectScopeID savedDirectScopeID_;
    bool savedRootPublished_;
    uint32_t savedStmt_;

   public:
    explicit ScopedSyntheticExplicitDebug(DirectFuncEmitter &emitter)
        : emitter_(emitter),
          savedSynthetic_(emitter.inSyntheticGenCode_),
          savedLoc_(emitter.curLoc_),
          savedEnvReg_(emitter.curEnvReg_),
          savedLexScope_(emitter.curLexScope_),
          savedDirectScopeID_(emitter.curDirectScopeID_),
          savedRootPublished_(emitter.hasRootEnvPublished_),
          savedStmt_(emitter.statementCount_) {
      emitter_.inSyntheticGenCode_ = false;
      emitter_.curLoc_ = emitter_.getFuncSourceRange().Start;
      emitter_.curEnvReg_ = emitter_.rootEnvReg_;
      emitter_.curLexScope_ = emitter_.semInfo_->getFunctionBodyScope();
      emitter_.curDirectScopeID_ = emitter_.rootDirectScopeID_;
      emitter_.hasRootEnvPublished_ = true;
      emitter_.statementCount_ = 0;
    }
    ScopedSyntheticExplicitDebug(const ScopedSyntheticExplicitDebug &) = delete;
    ScopedSyntheticExplicitDebug &operator=(
        const ScopedSyntheticExplicitDebug &) = delete;
    ~ScopedSyntheticExplicitDebug() {
      emitter_.inSyntheticGenCode_ = savedSynthetic_;
      emitter_.curLoc_ = savedLoc_;
      emitter_.curEnvReg_ = savedEnvReg_;
      emitter_.curLexScope_ = savedLexScope_;
      emitter_.curDirectScopeID_ = savedDirectScopeID_;
      emitter_.hasRootEnvPublished_ = savedRootPublished_;
      emitter_.statementCount_ = savedStmt_;
    }
  };

  /// Role predicate helpers for generator/async emission.
  bool isGeneratorOuter() const {
    return genRole_ == DirectGenRole::GeneratorOuter;
  }
  bool isAsyncOuter() const {
    return genRole_ == DirectGenRole::AsyncOuter;
  }
  bool isAnyGeneratorOuter() const {
    return isGeneratorOuter() || isAsyncOuter();
  }
  bool isGeneratorInner() const {
    return genRole_ == DirectGenRole::GeneratorInner;
  }
  bool isFromAsyncFunction() const {
    return funcNode_ && ESTree::isAsync(funcNode_);
  }

  /// \return true iff \p decl (`Special::Arguments`) must be loaded from
  /// `curCapturedState_.argumentsSlot` rather than local `argsReg_`.
  bool useCapturedArguments(const sema::Decl *decl) const {
    return curCapturedState_.argumentsSlot.isValid() &&
        (isArrowLike_ || isGeneratorInner() || !decl->scope ||
         decl->scope->parentFunction != semInfo_);
  }

  /// Synthesize a DirectBCGen anonymous inner function name (`?anon_0_<base>`),
  /// matching ESTreeIRGen's naming convention expected by debugger tests.
  Identifier makeDirectAnonName(llvh::StringRef base);

  /// Build the immutable GeneratorLayout once for a GeneratorOuter/AsyncOuter
  /// function (returns false and reports directly to SourceErrorManager on slot
  /// overflow > 65536).
  LLVM_ATTRIBUTE_NOINLINE bool buildGeneratorLayout(GeneratorLayout &outLayout);

  /// Prepare a GeneratorOuter/AsyncOuter function: build `GeneratorLayout`,
  /// synchronously compile `GeneratorInner` (swapping prepass maps in and back
  /// out with zero copies), and finalize `genEnv` size.
  LLVM_ATTRIBUTE_NOINLINE bool prepareGeneratorOuter(
      std::unique_ptr<GeneratorLayout> &ownedGenLayout,
      std::unique_ptr<DirectBatchTransaction::StagedFunctionDebugData>
          &innerDebugData);

  /// Swap prepass-derived maps between outer and inner emitters so inner reuses
  /// them with zero DenseMap copies.
  LLVM_ATTRIBUTE_NOINLINE void swapPrepassState(DirectFuncEmitter &other);

  /// Emit the outer wrapper body for a sync `function*` (`GeneratorOuter`) or
  /// `async function` / `async () =>` (`AsyncOuter`).
  LLVM_ATTRIBUTE_NOINLINE void emitGeneratorOrAsyncOuterBody();

  /// Shared compact bytecode-emission helpers for generator state machines
  /// (marked NOINLINE so -O3 does not duplicate cold emitter glue across every
  /// state-machine branch).
  LLVM_ATTRIBUTE_NOINLINE void
  emitJmpOnConstNum(bool equal, DirectLabel &target, uint32_t reg, double num);
  LLVM_ATTRIBUTE_NOINLINE void emitStoreConstNumToGenEnv(
      uint32_t slot,
      double num);
  LLVM_ATTRIBUTE_NOINLINE void emitStoreUndefToGenEnv(uint32_t slot);
  LLVM_ATTRIBUTE_NOINLINE void emitColdThrow(uint32_t reg);
  LLVM_ATTRIBUTE_NOINLINE void emitColdAsyncBreakCheck();
  LLVM_ATTRIBUTE_NOINLINE void
  emitGetMethod(uint32_t dstReg, uint32_t objReg, llvh::StringRef propName);
  LLVM_ATTRIBUTE_NOINLINE void emitCallBuiltin1(
      uint32_t dstReg,
      BuiltinMethod::Enum builtin,
      uint32_t argReg);
  LLVM_ATTRIBUTE_NOINLINE void
  emitJumpIfPropTrue(uint32_t objReg, uint32_t propId, DirectLabel &target);
  LLVM_ATTRIBUTE_NOINLINE void emitGenLoopCloseCleanup(
      SurroundingTry &tryObj,
      DirectLabel &exitLabel,
      uint32_t iterReg,
      uint32_t srcOrNextReg,
      bool isAsync,
      bool needsOverloadYield,
      bool guardUndefined = false);

  /// Shared helpers for `for-in` / `for-of` / `for-await-of` per-iteration
  /// environment entry/exit and LHS destructuring store (also prevents -O3
  /// from jump-threading and duplicating loop bodies across `if (envDesc)`).
  LLVM_ATTRIBUTE_NOINLINE void enterForInOfIterEnv(
      const LoopEnvInfo *envDesc,
      sema::LexicalScope *loopScope,
      bool emitDecls);
  LLVM_ATTRIBUTE_NOINLINE void leaveForInOfIterEnv(
      const LoopEnvInfo *envDesc,
      sema::LexicalScope *prevScope);
  LLVM_ATTRIBUTE_NOINLINE void emitForInOfLhsStore(
      ESTree::Node *left,
      uint32_t valReg);

  /// Emit the inner state-machine body (`GeneratorInner`) for both sync
  /// generators and async functions.
  void emitGeneratorInnerBody();

  /// Emit async formal-parameter initialization inside `GeneratorInner` from
  /// `$rawParam[]` / `$rawRest` stored in `genEnv` by `AsyncOuter`.
  void emitAsyncInnerParameters();

  /// Emit a generator return (`$handoffVal = resReg; Jmp *genReturnTarget`).
  void emitGenReturn(uint32_t resReg);

  /// Register or look up a generator transfer target for `(labelIndex,
  /// isContinue)` and emit the jump into `innermostCleanup->finBodyLabel`
  /// (or a direct jump if no cleanup is crossed).
  void emitGenTransfer(
      const GotoLabel &label,
      bool isContinue,
      DirectLabel &directTarget);

  /// Enter a unified single-body cleanup SurroundingTry inside GeneratorInner.
  void enterGenCleanupTry(
      SurroundingTry &tryObj,
      const ESTree::Node *astNode,
      DirectLabel &finBodyLabel,
      DirectLabel &genReturnLabel);

  /// Merge current TDZ state into `tryObj.finEntryTdz` (preserving exact state
  /// on first predecessor instead of degrading to MaybeInit).
  LLVM_ATTRIBUTE_NOINLINE void mergeFinEntryTdz(SurroundingTry &tryObj);

  /// Emit `catchLabel` and `genReturnLabel` predecessors for a generator
  /// cleanup try, bind `finBodyLabel`, and restore canonical CleanupEntryState.
  void beginCleanupBody(SurroundingTry &tryObj);

  /// Emit constant-size completion exit dispatch after a generator cleanup body
  /// (`Normal` -> `afterTry`, `Throw` -> rethrow, `Return` -> outer
  /// `genReturnTarget`, `Jump` -> parent cleanup or `L_transferDispatch`).
  void emitCleanupExitDispatch(SurroundingTry &tryObj, DirectLabel &afterTry);

  /// Emit a suspension + reload point for `yield`, `yield*`, or `await`.
  ExprVal emitYieldPoint(
      uint32_t yieldValReg,
      bool yieldValOwnedTemp,
      bool isDelegated,
      YieldResumeMode mode,
      uint32_t dstReg = kNoReg);

  /// Emit a YieldExpressionNode (both plain `yield` and delegating `yield*`).
  ExprVal genYieldExpr(ESTree::YieldExpressionNode *yieldNode, uint32_t dstReg);

  /// Emit a delegating `yield* expr` (ES2023 §15.5.5) with one shared
  /// suspension point using `YieldResumeMode::RawAction`.
  ExprVal genYieldStarExpr(
      ESTree::YieldExpressionNode *yieldNode,
      uint32_t dstReg);

  /// Emit an AwaitExpressionNode.
  ExprVal genAwaitExpr(ESTree::AwaitExpressionNode *awaitNode, uint32_t dstReg);

  /// Emit an `await` suspension (wrapping via
  /// `HermesBuiltin_awaitAsyncGenerator` when `needsOverloadYield` is true
  /// inside a transformed `async function*`).
  ExprVal emitAwaitInternal(
      uint32_t valReg,
      bool valOwnedTemp,
      bool needsOverloadYield,
      uint32_t dstReg = kNoReg);

  /// Close a synchronous iterator via `HermesBuiltin_getMethod(iter, "return")`
  /// (used by `yield*` when `.throw` is absent).
  void emitIteratorCloseSlow(uint32_t iterReg);

  /// Close an async iterator via `HermesBuiltin_getMethod(iter, "return")` +
  /// `emitAwaitInternal` (skipping call and extra await when absent).
  void emitAsyncIteratorCloseSlow(
      uint32_t iterReg,
      bool ignoreInnerException,
      bool needsOverloadYield);

  /// Emit a `for await (lhs of rhs)` statement inside `GeneratorInner`.
  void genAsyncForOfStatement(ESTree::ForOfStatementNode *loop);

  /// Emit `HermesBuiltin_ensureObject(valReg, errorMsg)` into a separate
  /// discard temp so `valReg` remains intact.
  void emitEnsureObject(uint32_t valReg, llvh::StringRef errorMsg);

  /// Emit `{value: valReg, done}` into `dstReg` (`dstReg != valReg`) using
  /// `appendObjectLiteralBuffer` + `NewObjectWithBuffer[Long]` +
  /// `PutOwnBySlotIdx(dstReg, valReg, 0)`.
  void emitMakeIterResult(uint32_t dstReg, uint32_t valReg, bool done);

  // === Pre-pass, retry, prologue, epilogue, and finalization ===

  /// Stage a diagnostic for emission once the winning attempt finishes.
  void stageDiag(
      SourceErrorManager::DiagKind kind,
      SMLoc loc,
      SMRange range,
      const llvh::Twine &msg,
      Warning warnCat = Warning::NoWarning,
      bool hasWarnCat = false);

  /// Stage an error diagnostic at \p range.
  void stageError(SMRange range, const llvh::Twine &msg) {
    stageDiag(SourceErrorManager::DK_Error, range.Start, range, msg);
  }

  /// Stage an error diagnostic at \p loc.
  void stageError(SMLoc loc, const llvh::Twine &msg) {
    stageDiag(SourceErrorManager::DK_Error, loc, SMRange{}, msg);
  }

  /// Stage a warning diagnostic at \p range.
  void stageWarning(
      SMRange range,
      const llvh::Twine &msg,
      Warning w = Warning::Misc) {
    stageDiag(SourceErrorManager::DK_Warning, range.Start, range, msg, w, true);
  }

  /// Stage a warning diagnostic at \p loc.
  void
  stageWarning(SMLoc loc, const llvh::Twine &msg, Warning w = Warning::Misc) {
    stageDiag(SourceErrorManager::DK_Warning, loc, SMRange{}, msg, w, true);
  }

  /// Stage a note diagnostic at \p range.
  void stageNote(SMRange range, const llvh::Twine &msg) {
    stageDiag(SourceErrorManager::DK_Note, range.Start, range, msg);
  }

  /// Flush all staged diagnostics from the winning attempt to
  /// SourceErrorManager and clear stagedDiags_.
  void flushStagedDiagnostics();

  /// Emit a fatal AST recursion-depth diagnostic directly to SourceErrorManager
  /// (used by prerequisite prepasses before retryable emission).
  void reportPrepassDepthError(ESTree::Node *node);

  /// One-time O(|decls|) pre-pass over semInfo_->getScopes() deciding root and
  /// per-iteration loop environment materialization and creating ScopeEntry
  /// rows in DirectScopeTable once (never duplicated on wide-mode retry).
  /// \return false if a fatal prepass error occurred.
  bool prepassEnvScopes();

  /// Discard function-local emission buffers and reset mutable state for a
  /// normal-mode or wide-mode emission attempt while preserving
  /// compiledChildIDs_, outerDeclCache_, and DirectScopeTable entries.
  void resetForAttempt(bool wide);

  /// Assign fixed registers starting at `scratchEnd_`: canonical short
  /// `argsReg_` first, then in wide mode the 24-reg short `constPrologue_` pool
  /// (`[widePrologueStart_, widePrologueLimit_)`) and 16-reg short temp pool
  /// (`[wideShortTempStart_, wideShortTempEnd_)`, pre-seeded into
  /// `shortFreeTemps_`), followed by env/this/return regs and sibling-block
  /// watermark local regs starting at `localStart_`.
  void assignFixedRegisters();

  /// \return the source range of the current function or synthetic helper.
  SMRange getFuncSourceRange() const;

  /// Walk ONLY the current function's executable AST across all five
  /// DirectFuncKinds using `walkDirectExecutableAST`.
  void walkCurrentFuncExecutableAST(
      const DirectNodeKindMask &interestMask,
      llvh::function_ref<bool(ESTree::Node *)> onEnter,
      llvh::function_ref<void(ESTree::Node *)> onLeave = {},
      llvh::function_ref<void(ESTree::Node *)> onDepthExceeded = {},
      const bool *stopFlag = nullptr) const;

  /// Emit prologue, function body statements, and implicit epilogue for the
  /// current attempt (dispatching across all five DirectFuncKinds).
  void emitFunctionBody();

  /// Emit the synthetic body of an implicit base or derived class constructor.
  void emitImplicitConstructorBody();

  /// Emit the synthetic body of `<instance_members_initializer:C>`.
  void emitInstanceElementsInitBody();

  /// Emit the synthetic body of `<static_elements_initializer:C>`.
  void emitStaticElementsInitBody();

  /// Emit the synthetic body of `<C:static_block_i>`.
  void emitStaticBlockBody();

  /// If `curCapturedState_.clsInstElemInitSlot` is valid, invoke the class's
  /// instance elements initializer with `this = thisReg`.
  void emitCallInstanceElementsInit(uint32_t thisReg);

  /// Emit Base or Derived constructor return coercion/validation and `Ret`.
  /// \p isUndefinedConst is true for an implicit epilogue or `return;` /
  /// `return undefined;`.
  /// \p isReturningThis is true for `return this;` (already checked/object).
  void emitConstructorReturn(
      uint32_t retReg,
      bool isUndefinedConst,
      bool isReturningThis);

  /// Emit environment creation, special binding init, parameters, global vars,
  /// and hoisted function declarations.
  void emitPrologue();

  /// Emit formal parameter loads (including default, rest, and destructuring
  /// parameters) into their assigned registers or env slots.
  void emitParameters();

  /// Emit declarations (DeclareGlobalVar, Empty/undefined init, separate body
  /// `var` init from param when hasParameterExpressions, and hoisted functions)
  /// for \p scope.
  void emitScopeDeclarations(sema::LexicalScope *scope);

  /// Emit the function's implicit return epilogue.
  void emitEpilogue();

  /// Build the prepended `constPrologue_` byte buffer from the strict
  /// non-allocating allowlist (GetGlobalObject, short GetParentEnvironment,
  /// and non-string/non-BigInt LoadConst*).
  std::vector<opcode_atom_t> buildConstPrologue() const;

  /// Compute final frameSize, check overflow, patch callArgFixups_, build and
  /// prepend constPrologue_, shift exception handlers & debug locations by +P,
  /// finalize switch tables & alignment padding, and report bytecodeSize = P+B.
  /// \return false on overflow or encoding error.
  bool finalizeBytecode(uint32_t &outFrameSize, uint32_t &outBytecodeSize);

  /// Patch a UIntSwitchImm or StringSwitchImm table offset operand while
  /// bcGen_.opcodes().size() == P + B (before appending padding/tables).
  void updateTableOffset(uint32_t loc, uint32_t tableOffset, uint32_t instLoc);

  /// Build the final FunctionHeader for this function.
  FunctionHeader buildFunctionHeader(uint32_t frameSize, uint32_t bytecodeSize);

  /// Count expected arguments including `this` (for
  /// FunctionHeader::ParamCount).
  uint32_t countExpectedArgumentsIncludingThis() const;

  // === TDZ lattice helpers ===

  /// \return packed unique physical binding ID for \p st.
  static uint64_t packPhysicalBindingID(const DeclStorage &st) {
    uint32_t sid = (st.kind == DeclStorage::Kind::LocalReg) ? 0u : st.scopeID;
    return (static_cast<uint64_t>(sid) << 32) | st.index;
  }

  /// \return true if \p decl obeys TDZ checks under current settings.
  bool declObeysTDZ(const sema::Decl *decl) const;

  /// Join \p src into \p dst element-wise using the 3-state TDZ lattice.
  static void joinTdzState(TdzStateMap &dst, const TdzStateMap &src);

  /// Degrade all Uninit entries in \p map to MaybeInit (for single-pass
  /// unvisited predecessors such as loop back-edges or forward switch cases).
  static void degradeUninitToMaybeInit(TdzStateMap &map);

  /// Propagate curTdzState_ into every enclosing SurroundingTry's
  /// catchTdzState.
  void recordTdzAtPossibleThrow();

  /// Emit TDZ diagnostic + ThrowIfEmpty(Empty) for a provably Uninit access.
  /// Both use curLoc_, like IRGen, so the compile-time and runtime errors
  /// agree.
  void
  emitTdzUninitThrow(const sema::Decl *decl, bool isWrite, uint32_t dstReg);

  // === Register allocation and ExprVal materialization ===

  /// Allocate a temporary register, preferring the 16-reg wide-mode
  /// `shortFreeTemps_` pool before `freeTempRegs_` or monotonic `nextReg_`.
  uint32_t allocTemp();

  /// Return an owned temporary register to `shortFreeTemps_` (when in wide mode
  /// and within `[wideShortTempStart_, wideShortTempEnd_)`) or `freeTempRegs_`.
  void freeTemp(uint32_t r);

  /// Release any owned temporary register held by \p val.
  void releaseVal(const ExprVal &val);

  /// \return true if \p reg falls in the fixed user-local range
  /// `[localStart_, fixedLocalEnd_)`.
  bool isUserLocalReg(uint32_t reg) const {
    return reg != kInvalidReg && reg >= localStart_ && reg < fixedLocalEnd_;
  }

  /// \return the register of \p decl if it is a mutable local held in a
  /// register and already initialized, so that storing to it is a plain write
  /// of the register; kInvalidReg otherwise.
  uint32_t directStoreLocalReg(const sema::Decl *decl);

  /// \return true if \c GetGlobalObject may allocate a new short prologue reg.
  bool canAllocGlobalObjCacheReg() const {
    return wideMode_ ? (widePrologueNext_ < widePrologueLimit_)
                     : (nextReg_ < kGlobalObjCacheLimitNormal);
  }

  /// \return true if a constant may allocate a new short prologue reg.
  bool canAllocConstCacheReg() const {
    return wideMode_ ? (widePrologueNext_ < widePrologueLimit_)
                     : (nextReg_ < kConstCacheLimitNormal);
  }

  /// \return true if a short GetParentEnvironment may allocate a prologue reg.
  bool canAllocParentEnvCacheReg() const {
    return wideMode_ ? (widePrologueNext_ < widePrologueLimit_)
                     : (nextReg_ < kGlobalObjCacheLimitNormal);
  }

  /// Allocate a strictly monotonic short (<256) immutable prologue register
  /// (from `[widePrologueStart_, widePrologueLimit_)` in wide mode, or
  /// `nextReg_++` in normal mode), never from temp pools.
  uint32_t allocPrologueReg();

  /// Return an immutable cached prologue register for non-string constant \p
  /// val if cached or eligible for caching under the loop/second-use policy and
  /// register budget, otherwise kInvalidReg.
  uint32_t tryGetCachedConstReg(const ExprVal &val);

  /// Materialize a read-only constant \p val into a register (returning a
  /// cached prologue register with \p outIsTemp = false when eligible, else a
  /// fresh temp register with \p outIsTemp = true).
  uint32_t getConstReg(const ExprVal &val, bool &outIsTemp);

  /// Obtain a register holding the global object (cached in `constPrologue_`
  /// when within budget with \p outIsTemp = false, else an uncached temp with
  /// \p outIsTemp = true).
  uint32_t getGlobalObjectReg(bool &outIsTemp);

  /// Obtain a register holding the parent environment at \p parentDelta levels
  /// above entry (hoisted into `constPrologue_` when `parentDelta <
  /// incomingEnvDepth_` and within budget, else emitted uncached into a temp).
  uint32_t getParentEnvReg(uint8_t parentDelta, bool &outIsTemp);

  /// \return current byte offset in `bodyOpcodes_` (`bcGen_`).
  offset_t getCurrentLocation() {
    return bcGen_.getCurrentLocation();
  }

  // === Wide-mode-safe register spilling & HBC instruction emitters ===

  /// Prepare a read-only Reg8 input operand: returns \p reg directly if <= 255,
  /// otherwise loads it via MovLong into the next scratch reg (`r0..r4`).
  uint8_t shortIn(uint32_t reg, uint8_t &nextScratch);

  /// Prepare a write-only Reg8 output operand (NO prior reload!): returns
  /// \p dst directly if <= 255, otherwise reserves a scratch reg and records
  /// a post-instruction MovLong write-back in \p out.
  uint8_t shortOut(uint32_t dst, uint8_t &nextScratch, PendingSpill &out);

  /// Prepare an InOut Reg8 operand: loads \p reg into a scratch reg before the
  /// instruction and records a post-instruction MovLong write-back in \p out.
  uint8_t shortInOut(uint32_t reg, uint8_t &nextScratch, PendingSpill &out);

  /// Emit the post-instruction `MovLong wideReg, scratchReg` if \p sp is
  /// active.
  void flushSpill(const PendingSpill &sp);

  /// \return the active DebugScopingInfo on entry to the next instruction under
  /// DebugInfoSetting::ALL, or llvh::None before root env publication.
  llvh::Optional<DebugScopingInfo> currentScopingInfo() const;

  /// Record a staged debug location at the current bytecode offset before
  /// emitting an instruction.
  void recordDebugLoc(
      bool canThrow,
      bool forceValid = false,
      SMLoc explicitLoc = {});

  /// Emit a debug record on lexical/physical scope transition under ALL so the
  /// previous envIdx never leaks across subsequent PCs.
  void recordScopeTransitionDebugLoc();

  /// Debug-location flags packed into shape-generic opcode specs.
  enum EmitDbgFlags : uint8_t {
    kDbgNone = 0,
    kDbgThrow = 1,
    kDbgForce = 2,
    kDbgThrowForce = 3,
  };

  /// Bit of the result of packOpSpec that is set for an instruction in the
  /// second level of opcodes.
  static constexpr uint32_t kExtOpSpec = 1u << 8;

  /// Pack opcode, debug flags, and up to three immediate operand byte widths
  /// (1/2/4) into one uint32_t so every shape-generic emitter stays <= 6 args.
  /// Bits 0-7 are the last byte of the encoded opcode, and kExtOpSpec is set if
  /// the prefix comes before it. The callers evaluate this at compile time.
  static constexpr uint32_t packOpSpec(
      Operator op,
      uint8_t dbgFlags,
      uint8_t s1 = 0,
      uint8_t s2 = 0,
      uint8_t s3 = 0) {
    uint8_t opCode[inst::kMaxOpCodeSize]{};
    const unsigned size =
        inst::encodeOpCode(static_cast<inst::OpCode>(op), opCode);
    return opCode[size - 1] | (size == 2 ? kExtOpSpec : 0) |
        (static_cast<uint32_t>(dbgFlags) << 16) |
        (static_cast<uint32_t>(s1) << 20) | (static_cast<uint32_t>(s2) << 24) |
        (static_cast<uint32_t>(s3) << 28);
  }

  /// Shape-generic wide-mode-safe instruction emitters.
  /// Record the debug location of the instruction with \p spec, which has to be
  /// emitted next, and emit the prefix of its opcode if it has one.
  void startInst(uint32_t spec) {
    recordDebugLoc(
        (spec & (static_cast<uint32_t>(kDbgThrow) << 16)) != 0,
        (spec & (static_cast<uint32_t>(kDbgForce) << 16)) != 0);
    if (LLVM_UNLIKELY(spec & kExtOpSpec))
      bcGen_.emitUInt8(static_cast<uint8_t>(inst::OpCode::ExtPrefix));
  }
  void emitOp0(uint32_t spec);
  void emitIn1(uint32_t spec, uint32_t r1);
  void emitOut1(uint32_t spec, uint32_t dst);
  void emitOut1Imm(uint32_t spec, uint32_t dst, uint32_t a1);
  void emitOut1Imm2(uint32_t spec, uint32_t dst, uint32_t a1, uint32_t a2);
  void emitOut1Imm3(
      uint32_t spec,
      uint32_t dst,
      uint32_t a1,
      uint32_t a2,
      uint32_t a3);
  void emitOut1In1(uint32_t spec, uint32_t dst, uint32_t src);
  void emitOut1In1Imm(uint32_t spec, uint32_t dst, uint32_t src, uint32_t a1);
  void emitOut1In1Imm2(
      uint32_t spec,
      uint32_t dst,
      uint32_t src,
      uint32_t a1,
      uint32_t a2);
  void emitOut1In2(uint32_t spec, uint32_t dst, uint32_t a, uint32_t b);
  void emitOut1In2Imm(
      uint32_t spec,
      uint32_t dst,
      uint32_t a,
      uint32_t b,
      uint32_t a1);
  void
  emitOut1In3(uint32_t spec, uint32_t dst, uint32_t a, uint32_t b, uint32_t c);
  void emitIn2Imm(uint32_t spec, uint32_t r1, uint32_t r2, uint32_t a1);
  void emitIn2Imm2(
      uint32_t spec,
      uint32_t r1,
      uint32_t r2,
      uint32_t a1,
      uint32_t a2);
  void emitIn3(uint32_t spec, uint32_t r1, uint32_t r2, uint32_t r3);
  void emitIn4Imm(
      uint32_t spec,
      uint32_t r1,
      uint32_t r2,
      uint32_t r3,
      uint32_t r4,
      uint32_t a1);
  void
  emitStoreToEnvSized(uint32_t spec, uint32_t env, uint32_t slot, uint32_t val);
  void emitThrowErrorBuiltin(BuiltinMethod::Enum builtin, llvh::StringRef msg);

  void emitDebugger() {
    emitOp0(packOpSpec(DebuggerOp, kDbgForce));
  }
  void emitAsyncBreakCheck() {
    emitOp0(packOpSpec(AsyncBreakCheckOp, kDbgForce));
  }
  void emitDeclareGlobalVar(uint32_t id);
  void emitMov(uint32_t dst, uint32_t src);
  offset_t emitMovLong(uint32_t dst, uint32_t src);

  void emitLoadConstEmpty(uint32_t dst) {
    emitOut1(packOpSpec(LoadConstEmptyOp, kDbgNone), dst);
  }
  void emitLoadConstUndefined(uint32_t dst) {
    emitOut1(packOpSpec(LoadConstUndefinedOp, kDbgNone), dst);
  }
  void emitLoadConstNull(uint32_t dst) {
    emitOut1(packOpSpec(LoadConstNullOp, kDbgNone), dst);
  }
  void emitLoadConstTrue(uint32_t dst) {
    emitOut1(packOpSpec(LoadConstTrueOp, kDbgNone), dst);
  }
  void emitLoadConstFalse(uint32_t dst) {
    emitOut1(packOpSpec(LoadConstFalseOp, kDbgNone), dst);
  }
  void emitLoadConstZero(uint32_t dst) {
    emitOut1(packOpSpec(LoadConstZeroOp, kDbgNone), dst);
  }
  void emitLoadConstString(uint32_t dst, uint16_t id) {
    emitOut1Imm(packOpSpec(LoadConstStringOp, kDbgNone, 2), dst, id);
  }
  void emitLoadConstStringLongIndex(uint32_t dst, uint32_t id) {
    emitOut1Imm(packOpSpec(LoadConstStringLongIndexOp, kDbgNone, 4), dst, id);
  }
  void emitLoadConstBigInt(uint32_t dst, uint32_t id) {
    emitOut1Imm(packOpSpec(LoadConstBigIntOp, kDbgThrowForce, 4), dst, id);
  }
  void emitLoadParam(uint32_t dst, uint8_t idx) {
    emitOut1Imm(packOpSpec(LoadParamOp, kDbgNone, 1), dst, idx);
  }
  void emitLoadParamLong(uint32_t dst, uint32_t idx) {
    emitOut1Imm(packOpSpec(LoadParamLongOp, kDbgNone, 4), dst, idx);
  }
  void emitLoadThisNS(uint32_t dst) {
    emitOut1(packOpSpec(LoadThisNSOp, kDbgThrowForce), dst);
  }
  void emitGetGlobalObject(uint32_t dst) {
    emitOut1(packOpSpec(GetGlobalObjectOp, kDbgNone), dst);
  }
  void emitGetNewTarget(uint32_t dst) {
    emitOut1(packOpSpec(GetNewTargetOp, kDbgNone), dst);
  }
  void emitGetParentEnvironment(uint32_t dst, uint8_t delta) {
    emitOut1Imm(packOpSpec(GetParentEnvironmentOp, kDbgNone, 1), dst, delta);
  }
  void emitCreateTopLevelEnvironment(uint32_t dst, uint32_t size);
  void emitCreateFunctionEnvironment(uint32_t dst, uint8_t size) {
    emitOut1Imm(
        packOpSpec(CreateFunctionEnvironmentOp, kDbgNone, 1), dst, size);
  }
  void emitCreateEnvironment(uint32_t dst, uint32_t parentEnv, uint32_t size);
  void emitLoadFromEnvironment(uint32_t dst, uint32_t env, uint8_t slot) {
    emitOut1In1Imm(
        packOpSpec(LoadFromEnvironmentOp, kDbgNone, 1), dst, env, slot);
  }
  void emitLoadFromEnvironmentL(uint32_t dst, uint32_t env, uint16_t slot) {
    emitOut1In1Imm(
        packOpSpec(LoadFromEnvironmentLOp, kDbgNone, 2), dst, env, slot);
  }
  void emitStoreToEnvironment(uint32_t env, uint8_t slot, uint32_t val) {
    emitStoreToEnvSized(
        packOpSpec(StoreToEnvironmentOp, kDbgNone, 1), env, slot, val);
  }
  void emitStoreToEnvironmentL(uint32_t env, uint16_t slot, uint32_t val) {
    emitStoreToEnvSized(
        packOpSpec(StoreToEnvironmentLOp, kDbgNone, 2), env, slot, val);
  }
  void emitCreateClosure(uint32_t dst, uint32_t env, uint16_t funcID) {
    emitOut1In1Imm(packOpSpec(CreateClosureOp, kDbgNone, 2), dst, env, funcID);
  }
  void emitCreateClosureLongIndex(uint32_t dst, uint32_t env, uint32_t funcID) {
    emitOut1In1Imm(
        packOpSpec(CreateClosureLongIndexOp, kDbgNone, 4), dst, env, funcID);
  }
  void emitCreateGenerator(uint32_t dst, uint32_t envReg, uint32_t funcID) {
    emitOut1In1Imm(
        packOpSpec(CreateGeneratorOp, kDbgThrowForce, 4), dst, envReg, funcID);
  }
  void emitCreateBaseClass(
      uint32_t clsOut,
      uint32_t homeObjOut,
      uint32_t envReg,
      uint32_t funcID);
  void emitCreateDerivedClass(
      uint32_t clsOut,
      uint32_t homeObjOut,
      uint32_t envReg,
      uint32_t superClsReg,
      uint32_t funcID);
  void emitCreatePrivateName(uint32_t dst, uint32_t descStrID) {
    emitOut1Imm(
        packOpSpec(CreatePrivateNameOp, kDbgThrowForce, 4), dst, descStrID);
  }
  void emitAddOwnPrivateBySym(uint32_t obj, uint32_t val, uint32_t sym) {
    emitIn3(packOpSpec(AddOwnPrivateBySymOp, kDbgThrowForce), obj, val, sym);
  }
  void emitGetOwnPrivateBySym(uint32_t dst, uint32_t obj, uint32_t sym);
  void emitPutOwnPrivateBySym(uint32_t obj, uint32_t val, uint32_t sym);
  void emitPrivateIsIn(uint32_t dst, uint32_t sym, uint32_t obj) {
    emitOut1In2Imm(
        packOpSpec(PrivateIsInOp, kDbgThrowForce, 1),
        dst,
        sym,
        obj,
        acquirePrivateNameCacheIdx());
  }
  void emitLoadParentNoTraps(uint32_t dst, uint32_t obj) {
    emitOut1In1(packOpSpec(LoadParentNoTrapsOp, kDbgNone), dst, obj);
  }
  void emitNewObject(uint32_t dst) {
    emitOut1(packOpSpec(NewObjectOp, kDbgThrowForce), dst);
  }
  void emitNewObjectWithParent(uint32_t dst, uint32_t parent, uint32_t shape) {
    emitOut1In1Imm(
        packOpSpec(NewObjectWithParentOp, kDbgThrowForce, 4),
        dst,
        parent,
        shape);
  }
  void emitNewObjectWithBuffer(uint32_t dst, uint16_t shape, uint16_t valOff) {
    emitOut1Imm2(
        packOpSpec(NewObjectWithBufferOp, kDbgThrowForce, 2, 2),
        dst,
        shape,
        valOff);
  }
  void
  emitNewObjectWithBufferLong(uint32_t dst, uint32_t shape, uint32_t valOff) {
    emitOut1Imm2(
        packOpSpec(NewObjectWithBufferLongOp, kDbgThrowForce, 4, 4),
        dst,
        shape,
        valOff);
  }
  void emitNewObjectWithBufferAndParent(
      uint32_t dst,
      uint32_t parent,
      uint32_t shape,
      uint32_t valOff) {
    emitOut1In1Imm2(
        packOpSpec(NewObjectWithBufferAndParentOp, kDbgThrowForce, 4, 4),
        dst,
        parent,
        shape,
        valOff);
  }
  void emitNewArray(uint32_t dst, uint16_t sizeHint) {
    emitOut1Imm(packOpSpec(NewArrayOp, kDbgThrowForce, 2), dst, sizeHint);
  }
  void emitNewArrayWithBuffer(
      uint32_t dst,
      uint16_t sizeHint,
      uint16_t numElems,
      uint16_t valOff) {
    emitOut1Imm3(
        packOpSpec(NewArrayWithBufferOp, kDbgThrowForce, 2, 2, 2),
        dst,
        sizeHint,
        numElems,
        valOff);
  }
  void emitNewArrayWithBufferLong(
      uint32_t dst,
      uint16_t sizeHint,
      uint16_t numElems,
      uint32_t valOff) {
    emitOut1Imm3(
        packOpSpec(NewArrayWithBufferLongOp, kDbgThrowForce, 2, 2, 4),
        dst,
        sizeHint,
        numElems,
        valOff);
  }
  void emitCreateRegExp(
      uint32_t dst,
      uint32_t patID,
      uint32_t flagsID,
      uint32_t reID) {
    emitOut1Imm3(
        packOpSpec(CreateRegExpOp, kDbgThrowForce, 4, 4, 4),
        dst,
        patID,
        flagsID,
        reID);
  }
  void emitGetBuiltinClosure(uint32_t dst, uint8_t builtin) {
    emitOut1Imm(packOpSpec(GetBuiltinClosureOp, kDbgNone, 1), dst, builtin);
  }
  void emitCallBuiltin(uint32_t dst, uint8_t builtin, uint8_t argCount) {
    emitOut1Imm2(
        packOpSpec(CallBuiltinOp, kDbgThrowForce, 1, 1),
        dst,
        builtin,
        argCount);
  }
  void emitCallBuiltinLong(uint32_t dst, uint8_t builtin, uint32_t argCount) {
    emitOut1Imm2(
        packOpSpec(CallBuiltinLongOp, kDbgThrowForce, 1, 4),
        dst,
        builtin,
        argCount);
  }
  void emitCall(uint32_t dst, uint32_t callee, uint8_t argCount) {
    emitOut1In1Imm(
        packOpSpec(CallOp, kDbgThrowForce, 1), dst, callee, argCount);
  }
  void emitConstruct(uint32_t dst, uint32_t callee, uint8_t argCount) {
    emitOut1In1Imm(
        packOpSpec(ConstructOp, kDbgThrowForce, 1), dst, callee, argCount);
  }
  void emitCall1(uint32_t dst, uint32_t callee, uint32_t a0) {
    emitOut1In2(packOpSpec(Call1Op, kDbgThrowForce), dst, callee, a0);
  }
  void emitCall2(uint32_t dst, uint32_t callee, uint32_t a0, uint32_t a1) {
    emitOut1In3(packOpSpec(Call2Op, kDbgThrowForce), dst, callee, a0, a1);
  }
  void emitCall3(
      uint32_t dst,
      uint32_t callee,
      uint32_t a0,
      uint32_t a1,
      uint32_t a2);
  void emitCall4(
      uint32_t dst,
      uint32_t callee,
      uint32_t a0,
      uint32_t a1,
      uint32_t a2,
      uint32_t a3);
  void emitCallWithNewTarget(
      uint32_t dst,
      uint32_t callee,
      uint32_t newTarget,
      uint32_t argCount);
  void emitCallWithNewTargetLong(
      uint32_t dst,
      uint32_t callee,
      uint32_t newTarget,
      uint32_t argCountReg) {
    emitOut1In3(
        packOpSpec(CallWithNewTargetLongOp, kDbgThrowForce),
        dst,
        callee,
        newTarget,
        argCountReg);
  }
  void emitCreateThisForNew(
      uint32_t dst,
      uint32_t callee,
      uint8_t cacheIdx,
      uint16_t shapeIdx) {
    emitOut1In1Imm2(
        packOpSpec(CreateThisForNewOp, kDbgThrowForce, 1, 2),
        dst,
        callee,
        cacheIdx,
        shapeIdx);
  }
  void
  emitCreateThisForSuper(uint32_t dst, uint32_t closure, uint32_t newTarget);
  void emitSelectObject(uint32_t dst, uint32_t thisObj, uint32_t retVal) {
    emitOut1In2(packOpSpec(SelectObjectOp, kDbgNone), dst, thisObj, retVal);
  }
  void emitDirectEval(uint32_t dst, uint32_t arg, uint8_t strictMode) {
    emitOut1In1Imm(
        packOpSpec(DirectEvalOp, kDbgThrowForce, 1), dst, arg, strictMode);
  }
  void emitCatch(uint32_t dst) {
    emitOut1(packOpSpec(CatchOp, kDbgForce), dst);
  }
  void emitThrow(uint32_t src);
  void emitThrowIfEmpty(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(ThrowIfEmptyOp, kDbgThrowForce), dst, src);
  }
  void emitThrowIfThisInitialized(uint32_t checkedThis) {
    emitIn1(packOpSpec(ThrowIfThisInitializedOp, kDbgThrowForce), checkedThis);
  }
  void emitThrowTypeError(llvh::StringRef msg) {
    emitThrowErrorBuiltin(BuiltinMethod::HermesBuiltin_throwTypeError, msg);
  }
  void emitThrowReferenceError(llvh::StringRef msg) {
    emitThrowErrorBuiltin(
        BuiltinMethod::HermesBuiltin_throwReferenceError, msg);
  }
  void emitRet(uint32_t src);
  void emitNegate(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(NegateOp, kDbgThrowForce), dst, src);
  }
  void emitNot(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(NotOp, kDbgNone), dst, src);
  }
  void emitBitNot(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(BitNotOp, kDbgThrowForce), dst, src);
  }
  void emitTypeOf(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(TypeOfOp, kDbgNone), dst, src);
  }
  void emitToNumber(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(ToNumberOp, kDbgThrowForce), dst, src);
  }
  void emitToNumeric(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(ToNumericOp, kDbgThrowForce), dst, src);
  }
  void emitToInt32(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(ToInt32Op, kDbgThrowForce), dst, src);
  }
  void emitToUint32(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(ToUint32Op, kDbgThrowForce), dst, src);
  }
  void emitToPropertyKey(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(ToPropertyKeyOp, kDbgThrowForce), dst, src);
  }
  void emitInc(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(IncOp, kDbgThrowForce), dst, src);
  }
  void emitDec(uint32_t dst, uint32_t src) {
    emitOut1In1(packOpSpec(DecOp, kDbgThrowForce), dst, src);
  }
  void emitAdd(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(AddOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitSub(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(SubOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitMul(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(MulOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitImul(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(ImulOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitDiv(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(DivOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitMod(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(ModOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitLShift(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(LShiftOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitRShift(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(RShiftOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitURshift(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(URshiftOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitBitAnd(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(BitAndOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitBitOr(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(BitOrOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitBitXor(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(BitXorOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitEq(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(EqOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitNeq(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(NeqOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitStrictEq(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(StrictEqOp, kDbgNone), dst, lhs, rhs);
  }
  void emitStrictNeq(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(StrictNeqOp, kDbgNone), dst, lhs, rhs);
  }
  void emitLess(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(LessOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitLessEq(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(LessEqOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitGreater(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(GreaterOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitGreaterEq(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(GreaterEqOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitIsIn(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(IsInOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitInstanceOf(uint32_t dst, uint32_t lhs, uint32_t rhs) {
    emitOut1In2(packOpSpec(InstanceOfOp, kDbgThrowForce), dst, lhs, rhs);
  }
  void emitGetByIdShort(uint32_t dst, uint32_t obj, uint8_t cache, uint8_t id) {
    emitOut1In1Imm2(
        packOpSpec(GetByIdShortOp, kDbgThrowForce, 1, 1), dst, obj, cache, id);
  }
  void emitGetById(uint32_t dst, uint32_t obj, uint8_t cache, uint16_t id) {
    emitOut1In1Imm2(
        packOpSpec(GetByIdOp, kDbgThrowForce, 1, 2), dst, obj, cache, id);
  }
  void emitGetByIdLong(uint32_t dst, uint32_t obj, uint8_t cache, uint32_t id) {
    emitOut1In1Imm2(
        packOpSpec(GetByIdLongOp, kDbgThrowForce, 1, 4), dst, obj, cache, id);
  }
  void
  emitTryGetByIdShort(uint32_t dst, uint32_t obj, uint8_t cache, uint8_t id) {
    emitOut1In1Imm2(
        packOpSpec(TryGetByIdShortOp, kDbgThrowForce, 1, 1),
        dst,
        obj,
        cache,
        id);
  }
  void emitTryGetById(uint32_t dst, uint32_t obj, uint8_t cache, uint16_t id) {
    emitOut1In1Imm2(
        packOpSpec(TryGetByIdOp, kDbgThrowForce, 1, 2), dst, obj, cache, id);
  }
  void
  emitTryGetByIdLong(uint32_t dst, uint32_t obj, uint8_t cache, uint32_t id) {
    emitOut1In1Imm2(
        packOpSpec(TryGetByIdLongOp, kDbgThrowForce, 1, 4),
        dst,
        obj,
        cache,
        id);
  }
  void emitGetByIndex(uint32_t dst, uint32_t obj, uint8_t idx) {
    emitOut1In1Imm(packOpSpec(GetByIndexOp, kDbgThrowForce, 1), dst, obj, idx);
  }
  void emitGetByVal(uint32_t dst, uint32_t obj, uint32_t prop) {
    emitOut1In2(packOpSpec(GetByValOp, kDbgThrowForce), dst, obj, prop);
  }
  void emitGetByIdWithReceiverLong(
      uint32_t dst,
      uint32_t obj,
      uint32_t receiver,
      uint32_t strID);
  void emitGetByValWithReceiver(
      uint32_t dst,
      uint32_t obj,
      uint32_t prop,
      uint32_t receiver) {
    emitOut1In3(
        packOpSpec(GetByValWithReceiverOp, kDbgThrowForce),
        dst,
        obj,
        prop,
        receiver);
  }
  void emitPutByValWithReceiver(
      uint32_t obj,
      uint32_t prop,
      uint32_t val,
      uint32_t receiver,
      bool isStrict) {
    emitIn4Imm(
        packOpSpec(PutByValWithReceiverOp, kDbgThrowForce, 1),
        obj,
        prop,
        val,
        receiver,
        isStrict ? 1 : 0);
  }
  void
  emitPutByIdLoose(uint32_t obj, uint32_t val, uint8_t cache, uint16_t id) {
    emitIn2Imm2(
        packOpSpec(PutByIdLooseOp, kDbgThrowForce, 1, 2), obj, val, cache, id);
  }
  void
  emitPutByIdStrict(uint32_t obj, uint32_t val, uint8_t cache, uint16_t id) {
    emitIn2Imm2(
        packOpSpec(PutByIdStrictOp, kDbgThrowForce, 1, 2), obj, val, cache, id);
  }
  void
  emitPutByIdLooseLong(uint32_t obj, uint32_t val, uint8_t cache, uint32_t id) {
    emitIn2Imm2(
        packOpSpec(PutByIdLooseLongOp, kDbgThrowForce, 1, 4),
        obj,
        val,
        cache,
        id);
  }
  void emitPutByIdStrictLong(
      uint32_t obj,
      uint32_t val,
      uint8_t cache,
      uint32_t id) {
    emitIn2Imm2(
        packOpSpec(PutByIdStrictLongOp, kDbgThrowForce, 1, 4),
        obj,
        val,
        cache,
        id);
  }
  void
  emitTryPutByIdLoose(uint32_t obj, uint32_t val, uint8_t cache, uint32_t id) {
    emitIn2Imm2(
        packOpSpec(TryPutByIdLooseOp, kDbgThrowForce, 1, 4),
        obj,
        val,
        cache,
        id);
  }
  void
  emitTryPutByIdStrict(uint32_t obj, uint32_t val, uint8_t cache, uint32_t id) {
    emitIn2Imm2(
        packOpSpec(TryPutByIdStrictOp, kDbgThrowForce, 1, 4),
        obj,
        val,
        cache,
        id);
  }
  void
  emitDefineOwnById(uint32_t obj, uint32_t val, uint8_t cache, uint16_t id) {
    emitIn2Imm2(
        packOpSpec(DefineOwnByIdOp, kDbgThrowForce, 1, 2), obj, val, cache, id);
  }
  void emitDefineOwnByIdLong(
      uint32_t obj,
      uint32_t val,
      uint8_t cache,
      uint32_t id) {
    emitIn2Imm2(
        packOpSpec(DefineOwnByIdLongOp, kDbgThrowForce, 1, 4),
        obj,
        val,
        cache,
        id);
  }
  void emitPutOwnBySlotIdx(uint32_t obj, uint32_t val, uint8_t slot) {
    emitIn2Imm(
        packOpSpec(PutOwnBySlotIdxOp, kDbgThrowForce, 1), obj, val, slot);
  }
  void emitPutOwnBySlotIdxLong(uint32_t obj, uint32_t val, uint32_t slot) {
    emitIn2Imm(
        packOpSpec(PutOwnBySlotIdxLongOp, kDbgThrowForce, 4), obj, val, slot);
  }
  void emitDefineOwnByIndex(uint32_t obj, uint32_t val, uint32_t idx) {
    emitIn2Imm(
        packOpSpec(DefineOwnByIndexOp, kDbgThrowForce, 4), obj, val, idx);
  }
  void emitDefineOwnInDenseArray(uint32_t arr, uint32_t val, uint8_t idx) {
    emitIn2Imm(
        packOpSpec(DefineOwnInDenseArrayOp, kDbgThrowForce, 1), arr, val, idx);
  }
  void emitDefineOwnInDenseArrayL(uint32_t arr, uint32_t val, uint16_t idx) {
    emitIn2Imm(
        packOpSpec(DefineOwnInDenseArrayLOp, kDbgThrowForce, 2), arr, val, idx);
  }
  void emitPutByValLoose(uint32_t obj, uint32_t prop, uint32_t val) {
    emitIn3(packOpSpec(PutByValLooseOp, kDbgThrowForce), obj, prop, val);
  }
  void emitPutByValStrict(uint32_t obj, uint32_t prop, uint32_t val) {
    emitIn3(packOpSpec(PutByValStrictOp, kDbgThrowForce), obj, prop, val);
  }
  void
  emitDefineOwnByVal(uint32_t obj, uint32_t val, uint32_t prop, uint8_t en);
  void emitDefineOwnGetterSetterByVal(
      uint32_t obj,
      uint32_t prop,
      uint32_t getter,
      uint32_t setter,
      uint8_t en) {
    emitIn4Imm(
        packOpSpec(DefineOwnGetterSetterByValOp, kDbgThrowForce, 1),
        obj,
        prop,
        getter,
        setter,
        en);
  }
  void emitDelByVal(uint32_t dst, uint32_t obj, uint32_t prop, uint8_t strict) {
    emitOut1In2Imm(
        packOpSpec(DelByValOp, kDbgThrowForce, 1), dst, obj, prop, strict);
  }
  void
  emitGetPNameList(uint32_t iter, uint32_t base, uint32_t idx, uint32_t size);
  void emitGetNextPName(
      uint32_t prop,
      uint32_t iter,
      uint32_t base,
      uint32_t idx,
      uint32_t size);
  void emitIteratorBegin(uint32_t iter, uint32_t srcOrNext);
  void emitIteratorNext(uint32_t dst, uint32_t iter, uint32_t srcOrNext);
  void
  emitIteratorClose(uint32_t iter, uint32_t srcOrNext, uint8_t ignoreInner);
  void emitGetArgumentsLength(uint32_t dst, uint32_t args) {
    assert(args <= UINT8_MAX && "canonical r_args must always be < 256");
    emitOut1In1(packOpSpec(GetArgumentsLengthOp, kDbgThrowForce), dst, args);
  }
  void
  emitGetArgumentsPropByValStrict(uint32_t dst, uint32_t key, uint32_t args) {
    assert(args <= UINT8_MAX && "canonical r_args must always be < 256");
    assert(
        (hitWideModeLimit_ || dst != args) &&
        "GetArgumentsPropByVal dst must never alias r_args");
    emitOut1In2(
        packOpSpec(GetArgumentsPropByValStrictOp, kDbgThrowForce),
        dst,
        key,
        args);
  }
  void
  emitGetArgumentsPropByValLoose(uint32_t dst, uint32_t key, uint32_t args) {
    assert(args <= UINT8_MAX && "canonical r_args must always be < 256");
    assert(
        (hitWideModeLimit_ || dst != args) &&
        "GetArgumentsPropByVal dst must never alias r_args");
    emitOut1In2(
        packOpSpec(GetArgumentsPropByValLooseOp, kDbgThrowForce),
        dst,
        key,
        args);
  }
  void emitReifyArgumentsStrict(uint32_t args) {
    assert(args <= UINT8_MAX && "canonical r_args must always be < 256");
    emitIn1(packOpSpec(ReifyArgumentsStrictOp, kDbgNone), args);
  }
  void emitReifyArgumentsLoose(uint32_t args) {
    assert(args <= UINT8_MAX && "canonical r_args must always be < 256");
    emitIn1(packOpSpec(ReifyArgumentsLooseOp, kDbgNone), args);
  }
  offset_t emitUIntSwitchImm(
      uint32_t discr,
      uint32_t tableOff,
      int32_t defaultOff,
      uint32_t minVal,
      uint32_t maxVal);
  offset_t emitStringSwitchImm(
      uint32_t discr,
      uint32_t swIdx,
      uint32_t tableOff,
      int32_t defaultOff,
      uint32_t tableSize);

  /// Choose a destination register: returns \p dstReg if valid (setting
  /// \p dstIsTemp = false), otherwise allocates a fresh temp (\p dstIsTemp =
  /// true).
  uint32_t chooseDst(uint32_t dstReg, bool &dstIsTemp);

  /// Ensure \p val is held in a register and return that register. Sets
  /// \p outIsTemp to true iff the caller now owns the returned register as a
  /// temp and must free it.
  uint32_t materializeToReg(
      const ExprVal &val,
      bool &outIsTemp,
      uint32_t preferredDst = kNoReg);

  /// Emit bytecode to place \p val directly into \p dst.
  void emitMaterializeInto(const ExprVal &val, uint32_t dst);

  /// Copy \p val into a freshly owned temporary register (used by the
  /// mutable-local alias guard and switch discriminator snapshot).
  ExprVal copyToTemp(const ExprVal &val);

  /// Emit a numeric constant load into \p dst, preserving -0.0 via
  /// LoadConstDouble.
  void emitLoadConstNumber(uint32_t dst, double val);

  /// Emit a string literal load into \p dst.
  void emitLoadConstStringByID(uint32_t dst, uint32_t strID);

  // === Environments, globals, and closures ===

  /// Emit CreateTopLevelEnvironment / CreateEnvironment for a per-iteration
  /// inner loop environment, using GetParentEnvironment 0 when S_root was
  /// unmaterialized and incomingEnvDepth_ > 0.
  void emitCreateInnerLoopEnv(uint32_t envReg, uint32_t envSize);

  /// Emit CreateTopLevelEnvironment / CreateEnvironment for a sibling loop
  /// body environment whose parent is the frame immediately beneath the top
  /// `outerEnv` on \c envStack_, keeping `curScopingInfo()` pointing to the
  /// live `outerEnv` during CreateEnvironment + wide spill.
  void emitCreateSiblingLoopEnv(uint32_t envReg, uint32_t envSize);

  /// Push an active materialized environment frame onto envStack_.
  void pushActiveEnv(uint32_t envDepth, uint32_t envReg, DirectScopeID scopeID);

  /// Replace the topmost active environment frame on envStack_ (used when
  /// switching between sibling outer/body `for (let)` environments).
  void replaceTopActiveEnv(
      uint32_t envDepth,
      uint32_t envReg,
      DirectScopeID scopeID);

  /// Pop the topmost active environment frame from envStack_.
  void popActiveEnv();

  /// Resolve \p id to its expression Decl or declaration Decl.
  const sema::Decl *resolveIdentDecl(ESTree::IdentifierNode *id) const;

  /// Look up \p decl in enclosing materialized scopes via DirectScopeTable.
  EnvSlotRef lookupOuterDecl(const sema::Decl *decl);

  /// Look up private method/accessor slot descriptors for \p decl across
  /// active same-function class environments and enclosing DirectScopeTables.
  DirectPrivateSlotInfo lookupPrivateSlotInfo(const sema::Decl *decl);

  /// Obtain a register holding the Environment at materialized \p targetDepth.
  uint32_t loadEnvRegForDepth(uint32_t targetDepth, bool &outIsTemp);

  /// Obtain a register holding the Environment for physical \p scopeID at
  /// materialized \p targetDepth (matching active `envStack_` entries by exact
  /// `DirectScopeID` first, then falling back to `loadEnvRegForDepth`).
  uint32_t loadEnvRegForScope(
      DirectScopeID scopeID,
      uint32_t targetDepth,
      bool &outIsTemp);

  /// Populate the non-emitting parent-environment metadata tuple
  /// `(incomingEnvDepth, parentDirectScopeID, parentScopeTable)` for a nested
  /// child at the current PC without emitting instructions or allocating temps.
  void getClosureParentEnvMetadata(
      uint32_t &outIncomingEnvDepth,
      DirectScopeID &outParentDirectScopeID,
      const DirectScopeTable *&outParentScopeTable) const;

  /// Return the coherent `(envReg, incomingEnvDepth, parentDirectScopeID,
  /// parentScopeTable)` tuple for creating a nested closure at the current PC.
  ClosureParentEnv getClosureParentEnv();

  /// Reserve or reuse the child function ID for \p fn keyed by
  /// `compiledChildIDs_` without emitting `CreateClosure`.
  uint32_t reserveChildForNode(
      ESTree::FunctionLikeNode *fn,
      Identifier nameHint,
      EnvSlotRef homeObjectSlot,
      ESTree::Node *parentNode,
      uint32_t childIncomingDepth,
      DirectScopeID childParentScopeID,
      const DirectScopeTable *childParentTable);

  /// Emit LoadFromEnvironment or LoadFromEnvironmentL.
  void emitLoadFromEnv(uint32_t dst, uint32_t envReg, uint32_t slot);

  /// Emit StoreToEnvironment or StoreToEnvironmentL.
  void emitStoreToEnv(uint32_t envReg, uint32_t slot, uint32_t valReg);

  /// Load a value from \p decl (local reg, env slot, global, or arguments),
  /// enforcing TDZ checks when enabled.
  ExprVal
  emitDeclLoad(const sema::Decl *decl, bool inhibitThrow, uint32_t dstReg);

  /// Store \p valReg into \p decl, enforcing TDZ (before constness) and
  /// constness rules when \p isDeclInit is false.
  void emitDeclStore(const sema::Decl *decl, uint32_t valReg, bool isDeclInit);

  /// Emit GetById[Short|Long] or TryGetById[Short|Long].
  void emitPropGetById(uint32_t dst, uint32_t obj, uint32_t id, bool tryGet);

  /// Emit PutById{Loose,Strict}[Long] or TryPutById{Loose,Strict}.
  void emitPropPutById(uint32_t obj, uint32_t val, uint32_t id, bool tryPut);

  /// Emit DefineOwnById or DefineOwnByIdLong.
  void emitPropDefineOwnById(uint32_t obj, uint32_t val, uint32_t id);

  /// Emit CreateClosure[LongIndex] for nested function \p fn into \p dst.
  void emitClosureForNode(
      uint32_t dst,
      ESTree::FunctionLikeNode *fn,
      Identifier nameHint,
      EnvSlotRef homeObjectSlot = {},
      ESTree::Node *parentNode = nullptr);

  /// Acquire the next property read inline cache index (0..254 or 255).
  uint8_t acquireReadCacheIdx();

  /// Acquire the next property write inline cache index (0..254 or 255).
  uint8_t acquireWriteCacheIdx();

  /// Acquire the next private name inline cache index (0..254 or 255).
  uint8_t acquirePrivateNameCacheIdx();

  // === Labels, branch fixups, and SurroundingTry ===

  /// Bind \p label to the current bytecode offset and patch all forward jumps.
  void bindLabel(DirectLabel &label);

  /// Emit an unconditional jump to \p target (short Addr8 if backward & in
  /// range, else JmpLong).
  void emitJmpTo(DirectLabel &target);

  /// Emit a 1-register conditional jump (\p shortOp / \p longOp) to \p target.
  void emitCondJmp1(
      Operator shortOp,
      Operator longOp,
      DirectLabel &target,
      uint32_t r1);

  /// Emit a 2-register conditional jump (\p shortOp / \p longOp) to \p target.
  void emitCondJmp2(
      Operator shortOp,
      Operator longOp,
      DirectLabel &target,
      uint32_t r1,
      uint32_t r2);

  /// Emit JmpTypeOfIs or JmpTypeOfIsLong to \p target.
  void emitJmpTypeOfIsTo(DirectLabel &target, uint32_t reg, uint16_t typesRaw);

  /// Emit JStrictEqual / JStrictEqualLong to \p target.
  void emitJStrictEqualTo(DirectLabel &target, uint32_t r1, uint32_t r2) {
    emitCondJmp2(JStrictEqualOp, JStrictEqualLongOp, target, r1, r2);
  }

  /// Emit JStrictNotEqual / JStrictNotEqualLong to \p target.
  void emitJStrictNotEqualTo(DirectLabel &target, uint32_t r1, uint32_t r2) {
    emitCondJmp2(JStrictNotEqualOp, JStrictNotEqualLongOp, target, r1, r2);
  }

  /// Emit JmpBuiltinIsNot / JmpBuiltinIsNotLong to \p target when \p valReg is
  /// not the builtin callable \p builtinIdx.
  void emitJmpBuiltinIsNotTo(
      DirectLabel &target,
      BuiltinMethod::Enum builtinIdx,
      uint32_t valReg);

  /// Patch a 4-byte little-endian uint32_t at byte offset \p byteOff.
  void patchUInt32(uint32_t byteOff, uint32_t val);

  /// Patch an Addr32 operand at \p instLoc + 1 to target \p targetOff.
  void patchAddr32(uint32_t instLoc, uint32_t targetOff);

  /// Begin a SurroundingTry region on the stack.
  void enterTry(
      SurroundingTry &tryObj,
      std::function<void(ControlFlowChange, DirectLabel *)> genFinalizer = {});

  /// Close the current protected range of \p tryObj and pop it from the stack.
  void leaveTry(SurroundingTry &tryObj);

  /// Record all collected ranges of \p tryObj against its bound catchLabel.
  void finalizeTryHandlers(const SurroundingTry &tryObj);

  /// Unwind SurroundingTry regions from surroundingTry_ up to \p targetTry
  /// sequentially, emit the transfer via \p emitTransfer, restore emitter
  /// state, and reopen all exited tries.
  void emitUnwindAndTransfer(
      SurroundingTry *targetTry,
      ControlFlowChange cfc,
      DirectLabel *continueTarget,
      llvh::function_ref<void()> emitTransfer);

  /// Emit optional default initialization (`if (val === undefined) val = init`)
  /// using JmpUndefined.
  void
  emitOptionalInit(uint32_t valReg, ESTree::Node *init, Identifier nameHint);

  /// Emit JmpUndefined guard + IteratorClose on \p iterReg.
  /// \param srcOrNextReg the register that IteratorBegin and IteratorNext used
  ///   for the source array or the next method.
  void emitGuardedIteratorClose(
      uint32_t iterReg,
      uint32_t srcOrNextReg,
      bool ignoreInnerException);

  // === Constant folding & AST helpers ===

  /// Attempt to constant-fold pure literal expression \p node into \p out.
  bool tryEvalConstExpr(ESTree::Node *node, ExprVal &out);

  /// \return JS truthiness of a constant ExprVal.
  static bool isConstTruthy(const ExprVal &val);

  /// \return true if \p node is a numeric constant equal to 0 (for `| 0` /
  /// `>>> 0` peepholes).
  bool isConstZeroNumber(ESTree::Node *node);

  /// Convert a non-computed ObjectExpression / ObjectPattern property key to
  /// its string representation (matching ESTreeIRGen::propertyKeyAsString).
  static llvh::StringRef propertyKeyAsString(
      llvh::SmallVectorImpl<char> &storage,
      ESTree::Node *key);

  /// Convert a constant ExprVal to a DirectLiteralElem if serializable in
  /// literal buffers (excludes BigInt; \p allowUndefined controls whether
  /// `undefined` is serializable).
  bool constValToLiteralElem(
      const ExprVal &val,
      bool allowUndefined,
      DirectLiteralElem &out);

  /// \return the local variable registers of the current function that
  /// evaluating \p node may assign (stops at nested function boundaries).
  LocalMutationSet collectLocalMutations(const ESTree::Node *node);

  /// Populate \p out with `nodes.size() + 1` suffix mutation sets so `out[i]`
  /// holds the union of mutations across `nodes[i..]`.
  void collectSuffixMutations(
      llvh::ArrayRef<ESTree::Node *> nodes,
      llvh::SmallVectorImpl<LocalMutationSet> &out);

  /// \return true if \p val is a mutable local that evaluating \p later may
  /// assign, so it must be copied before \p later is evaluated.
  bool laterMayClobber(const ExprVal &val, const ESTree::Node *later);

  // === Expressions (DirectFuncEmitter-expr.cpp) ===

  /// Emit expression \p node, optionally writing directly into \p dstReg.
  ExprVal genExpr(
      ESTree::Node *node,
      uint32_t dstReg = kNoReg,
      Identifier nameHint = {});

  /// Emit expression \p node for side effects only, discarding its result.
  void genExprVoid(ESTree::Node *node);

  /// Emit a conditional branch on \p expr, jumping to \p onTrue or \p onFalse
  /// with fused comparisons, NaN-safe negation, `&&`/`||`/`!`, and
  /// `JmpTypeOfIs`.
  void genCondBranch(
      ESTree::Node *expr,
      DirectLabel &onTrue,
      DirectLabel &onFalse,
      bool fallthroughTrue);

  /// Emit an IdentifierNode load.
  ExprVal genIdentifierExpr(
      ESTree::IdentifierNode *id,
      bool inhibitThrow,
      uint32_t dstReg);

  /// Search the objects of the `with` statements between the reference \p id
  /// and its declaration.
  /// \return a temp with the first object having a binding for the name, or
  ///   undefined if none has it, so \p id refers to its declaration.
  uint32_t emitWithResolve(ESTree::IdentifierNode *id);

  /// Load the identifier \p name, for which emitWithResolve() returned
  /// \p withReg: from that object, or from \p decl if it is undefined.
  ExprVal emitWithLoad(
      uint32_t withReg,
      UniqueString *name,
      const sema::Decl *decl,
      bool inhibitThrow,
      uint32_t dstReg);

  /// Store \p valReg to the identifier \p name, for which emitWithResolve()
  /// returned \p withReg.
  void emitWithStore(
      uint32_t withReg,
      UniqueString *name,
      const sema::Decl *decl,
      uint32_t valReg,
      bool isDeclInit);

  /// If \p callee is an identifier behind a `with`, load it into \p outCallee,
  /// set \p outThisReg to a temp with its `this`, and return true.
  bool tryGenWithCallee(
      ESTree::Node *callee,
      ExprVal &outCallee,
      uint32_t &outThisReg);

  /// Emit `this`.
  ExprVal genThisExpr(uint32_t dstReg);

  /// Emit `new.target`.
  ExprVal genMetaProperty(ESTree::MetaPropertyNode *mp, uint32_t dstReg);

  /// Load `new.target` into \p dst (GetNewTarget for non-arrows, captured
  /// `newTargetSlot` or `undefined` for arrow-like functions).
  void emitLoadNewTarget(uint32_t dst);

  /// Load `homeObjectSlot`'s prototype (`LoadParentNoTraps`) into a fresh owned
  /// temp register and return it.
  uint32_t emitLoadSuperObject();

  /// Evaluate a `super.prop` or `super[k]` callee for a call/tagged-template
  /// expression, returning the receiver `this` and resolved callee register.
  void emitSuperMemberCalleeAndThis(
      ESTree::MemberExpressionNode *mem,
      uint32_t &outCalleeReg,
      bool &outCalleeIsTemp,
      uint32_t &outThisReg,
      bool &outThisIsTemp);

  /// Emit a `super(...)` call inside a derived constructor or inner arrow.
  ExprVal genSuperCallExpr(ESTree::CallExpressionNode *call, uint32_t dstReg);

  /// Load the PrivateName symbol for PrivateField \p decl into a fresh owned
  /// temp register.
  uint32_t emitLoadPrivateFieldSym(const sema::Decl *decl);

  /// Load the PrivateName symbol (for PrivateField) or class brand symbol (for
  /// private method/accessor) for \p decl into a fresh owned temp register.
  uint32_t emitLoadPrivateNameOrBrand(const sema::Decl *decl);

  /// Emit a private brand check (`PrivateIsIn(brand, objReg)` -> throw
  /// TypeError "Private element not found" if false).
  void emitPrivateBrandCheck(uint32_t objReg, EnvSlotRef brandSlot);

  /// Emit a private element read (`obj.#x` for field, method, or accessor).
  ExprVal
  emitPrivateLoad(uint32_t objReg, const sema::Decl *decl, uint32_t dstReg);

  /// Emit a private element write (`obj.#x = val` for field, method, or
  /// accessor).
  void
  emitPrivateStore(uint32_t objReg, const sema::Decl *decl, uint32_t valReg);

  // === ES6 Classes (DirectFuncEmitter-class.cpp) ===

  /// Emit a `ClassDeclarationNode` or `ClassExpressionNode` in exact ES-spec
  /// evaluation order, returning the created class constructor.
  /// When \p computedNameReg is not `kNoReg`, sets the class constructor's
  /// `name` property via `HermesBuiltin_setFunctionName` immediately after
  /// class creation (before methods, static fields, and static blocks run).
  ExprVal genClassLike(
      ESTree::ClassLikeNode *classNode,
      Identifier nameHint,
      uint32_t dstReg,
      uint32_t computedNameReg = kNoReg);

  /// Emit a `ClassExpressionNode`.
  ExprVal genClassExpression(
      ESTree::ClassExpressionNode *node,
      uint32_t dstReg,
      Identifier nameHint,
      uint32_t computedNameReg = kNoReg);

  /// Emit a `ClassDeclarationNode` and initialize its outer `Class` binding.
  void genClassDeclaration(ESTree::ClassDeclarationNode *node);

  /// Emit a single public `ClassPropertyNode` initializer on \p targetReg.
  void emitClassFieldInit(uint32_t targetReg, ESTree::ClassPropertyNode *prop);

  /// Emit a unary expression (`-`, `+`, `!`, `~`, `typeof`, `void`, `delete`).
  ExprVal genUnaryExpr(ESTree::UnaryExpressionNode *u, uint32_t dstReg);

  /// Emit a binary expression (including `| 0` -> ToInt32, `>>> 0` -> ToUint32,
  /// and literal constant folding).
  ExprVal genBinaryExpr(ESTree::BinaryExpressionNode *bin, uint32_t dstReg);

  /// Emit the HBC instruction(s) for binary operator \p op on \p lhs and
  /// \p rhs into \p dst.
  void
  emitBinaryOp(llvh::StringRef op, uint32_t dst, uint32_t lhs, uint32_t rhs);

  /// Emit a logical expression (`&&`, `||`, `??`).
  ExprVal genLogicalExpr(ESTree::LogicalExpressionNode *log, uint32_t dstReg);

  /// Emit a conditional expression (`?:`).
  ExprVal genConditionalExpr(
      ESTree::ConditionalExpressionNode *cond,
      uint32_t dstReg);

  /// Emit a comma sequence expression.
  ExprVal genSequenceExpr(ESTree::SequenceExpressionNode *seq, uint32_t dstReg);

  /// Emit a non-optional member property read (`obj.prop` / `obj[key]`).
  ExprVal genMemberExpr(ESTree::MemberExpressionNode *mem, uint32_t dstReg);

  /// Emit an optional member chain (`a?.b`, `delete a?.b`).
  ExprVal genOptionalMemberExpr(
      ESTree::OptionalMemberExpressionNode *mem,
      DirectLabel *shortCircuit,
      bool isDelete,
      uint32_t *outBaseReg,
      bool *outBaseIsTemp,
      uint32_t dstReg);

  /// Emit an optional call chain (`a?.()`, `a?.b()`).
  ExprVal genOptionalCallExpr(
      ESTree::OptionalCallExpressionNode *call,
      DirectLabel *shortCircuit,
      uint32_t dstReg);

  /// Emit an assignment expression (`=`, compound, logical, or destructuring).
  ExprVal genAssignmentExpr(
      ESTree::AssignmentExpressionNode *ae,
      uint32_t dstReg);

  /// Emit a long right-associative `=` chain iteratively (O(1) stack frames).
  ExprVal genLongAssignmentChain(
      ESTree::AssignmentExpressionNode *ae,
      uint32_t dstReg);

  /// Emit an update expression (`++` / `--`, prefix or postfix). When \p
  /// resultUnused is true, postfix updates behave identically to prefix updates
  /// and skip saving the old numeric value.
  ExprVal genUpdateExpr(
      ESTree::UpdateExpressionNode *ue,
      uint32_t dstReg,
      bool resultUnused = false);

  /// Emit a call expression (including direct `eval(...)`, `$SHBuiltin.*`,
  /// spread calls, and syntactic `.call`, `.apply(thisVal, arguments)`, and
  /// `Math.imul` fast paths).
  ExprVal genCallExpr(ESTree::CallExpressionNode *call, uint32_t dstReg);

  /// Emit an untyped `$SHBuiltin.<builtin>(...)` call (matching IRGen for
  /// untyped-safe builtins and safely rejecting typed-only intrinsics).
  ExprVal genSHBuiltin(
      ESTree::CallExpressionNode *call,
      ESTree::IdentifierNode *builtin,
      uint32_t dstReg);

  /// Attempt to lower a non-spread `Math.imul(...)` call under `staticBuiltins`
  /// directly to `Imul` (or `0` for 0 arguments). Returns true and sets
  /// \p outVal if handled.
  bool tryGenStaticMathImul(
      ESTree::CallExpressionNode *call,
      uint32_t dstReg,
      ExprVal &outVal);

  /// Emit a direct `eval(...)` call (non-spread or spread) with runtime
  /// identity check.
  ExprVal genCallEvalExpr(ESTree::CallExpressionNode *call, uint32_t dstReg);

  /// Emit a `new C(...)` expression (non-spread CreateThisForNew+Construct+
  /// SelectObject, or spread HermesBuiltin_apply).
  ExprVal genNewExpr(ESTree::NewExpressionNode *ne, uint32_t dstReg);

  /// Emit an ArrayExpression literal.
  ExprVal genArrayExpr(ESTree::ArrayExpressionNode *arr, uint32_t dstReg);

  /// Construct a JSArray from a NodeList of elements/spreads/holes into \p dst.
  uint32_t genArrayFromNodeList(
      ESTree::NodeList &list,
      uint32_t dstReg,
      bool &outIsTemp);

  /// Emit an ObjectExpression literal.
  ExprVal genObjectExpr(ESTree::ObjectExpressionNode *obj, uint32_t dstReg);

  /// Emit a RegExpLiteral (with named capture groups if present).
  ExprVal genRegExpLiteral(ESTree::RegExpLiteralNode *re, uint32_t dstReg);

  /// Emit a BigIntLiteral (with tooManyBytes warning).
  ExprVal genBigIntLiteral(ESTree::BigIntLiteralNode *bi, uint32_t dstReg);

  /// Emit an untagged TemplateLiteral.
  ExprVal genTemplateLiteral(ESTree::TemplateLiteralNode *tl, uint32_t dstReg);

  /// Emit a TaggedTemplateExpression (tag before substitutions per ES spec).
  ExprVal genTaggedTemplateExpr(
      ESTree::TaggedTemplateExpressionNode *tt,
      uint32_t dstReg);

  /// Emit a FunctionExpression closure creation.
  ExprVal genFunctionExpr(
      ESTree::FunctionExpressionNode *fe,
      uint32_t dstReg,
      Identifier nameHint,
      EnvSlotRef homeObjectSlot = {},
      ESTree::Node *parentNode = nullptr);

  /// Emit an ArrowFunctionExpression closure creation.
  ExprVal genArrowFunctionExpr(
      ESTree::ArrowFunctionExpressionNode *af,
      uint32_t dstReg,
      Identifier nameHint);

  /// Emit Call1..4, Call, or CallWithNewTargetLong for the given callee,
  /// receiver, and explicit argument values (materializing Const args lazily in
  /// the outgoing MovLong loop to save body registers on >255-arg calls).
  void emitCallSequenceVals(
      uint32_t dst,
      uint32_t calleeReg,
      uint32_t thisReg,
      llvh::ArrayRef<ExprVal> explicitArgs);

  /// Emit CallBuiltin / CallBuiltinLong for \p builtin with \p explicitArgs.
  void emitBuiltinCall(
      uint32_t dst,
      BuiltinMethod::Enum builtin,
      llvh::ArrayRef<uint32_t> explicitArgs);

  /// Emit CallBuiltin / CallBuiltinLong with ExprVal arguments (materializing
  /// Const values via one reused scratch register).
  void emitBuiltinCallVals(
      uint32_t dst,
      BuiltinMethod::Enum builtin,
      llvh::ArrayRef<ExprVal> explicitArgs);

  /// Emit destructuring assignment/initialization from \p srcReg into \p target
  /// (Identifier, MemberExpression, ArrayPattern, or ObjectPattern).
  void emitDestructuringStore(
      ESTree::Node *target,
      uint32_t srcReg,
      bool isDeclInit);

  /// Emit ArrayPattern destructuring with per-pattern SurroundingTry iterator
  /// close (temporarily closing ONLY this pattern around IteratorNext).
  void emitDestructuringArray(
      ESTree::ArrayPatternNode *pat,
      uint32_t srcReg,
      bool isDeclInit);

  /// Emit ObjectPattern destructuring (including RestElement via
  /// HermesBuiltin_copyDataProperties).
  void emitDestructuringObject(
      ESTree::ObjectPatternNode *pat,
      uint32_t srcReg,
      bool isDeclInit);

  /// Create an evaluated DirectLRef for an assignment or update target.
  /// Mutable-local object and property registers that code evaluated after the
  /// target may assign (\p later) are copied to temps.
  DirectLRef createLRef(ESTree::Node *target, const LocalMutationSet &later);

  /// Load the current value of \p lref into a register / ExprVal.
  ExprVal loadLRef(const DirectLRef &lref, uint32_t dstReg = kNoReg);

  /// Store \p valReg into \p lref.
  void storeLRef(const DirectLRef &lref, uint32_t valReg, bool isDeclInit);

  /// Release any temporary registers held by \p lref.
  void releaseLRef(const DirectLRef &lref);

  // === Statements (DirectFuncEmitter-stmt.cpp) ===

  /// Emit bytecode for statement \p stmt.
  void genStatement(ESTree::Node *stmt);

  /// Emit a WithStatementNode.
  void genWithStatement(ESTree::WithStatementNode *with);

  /// Emit a BlockStatementNode (entering its lexical scope if present).
  void genBlockStatement(ESTree::BlockStatementNode *block);

  /// Emit a VariableDeclarationNode (supporting destructuring and TDZ).
  void genVariableDeclaration(ESTree::VariableDeclarationNode *vd);

  /// Emit an ExpressionStatementNode (updating globalReturnReg_ if top-level).
  void genExpressionStatement(ESTree::ExpressionStatementNode *es);

  /// Emit a ReturnStatementNode (unwinding SurroundingTry finalizers).
  void genReturnStatement(ESTree::ReturnStatementNode *ret);

  /// Emit an IfStatementNode (with Annex-B-safe constant branch elimination).
  void genIfStatement(ESTree::IfStatementNode *ifStmt);

  /// Emit the body of a while or do-while loop.
  /// \param scope the scope of the body, or null if it needs none.
  void genWhileLoopBody(sema::LexicalScope *scope, ESTree::Node *body);

  /// Emit a WhileStatementNode (including per-iteration block-scoped env).
  void genWhileStatement(ESTree::WhileStatementNode *loop);

  /// Emit a DoWhileStatementNode (including per-iteration block-scoped env).
  void genDoWhileStatement(ESTree::DoWhileStatementNode *loop);

  /// Emit a ForStatementNode (fast path, body-only env path, or full scoped
  /// header-capture path).
  void genForStatement(ESTree::ForStatementNode *loop);

  /// Emit a header-capturing `for (let/const ...)` loop matching
  /// ESTreeIRGen::genScopedForLoop.
  void genScopedForStatement(
      ESTree::ForStatementNode *loop,
      const LoopEnvInfo &info);

  /// Emit a ForInStatementNode (GetPNameList/GetNextPName + optional head TDZ
  /// & per-iteration envs).
  void genForInStatement(ESTree::ForInStatementNode *loop);

  /// Emit a ForOfStatementNode (IteratorBegin/IteratorNext/IteratorClose +
  /// SurroundingTry leaving iterator open on same-loop continue).
  void genForOfStatement(ESTree::ForOfStatementNode *loop);

  /// Emit a SwitchStatementNode (UIntSwitchImm, StringSwitchImm, or comparison
  /// chain with mutable-local discriminator snapshot).
  void genSwitchStatement(ESTree::SwitchStatementNode *sw);

  /// Emit a TryStatementNode (try-catch or try-finally; Sema splits
  /// try-catch-finally).
  void genTryStatement(ESTree::TryStatementNode *tryStmt);

  /// Emit a ThrowStatementNode.
  void genThrowStatement(ESTree::ThrowStatementNode *throwStmt);

  /// Emit a LabeledStatementNode.
  void genLabeledStatement(ESTree::LabeledStatementNode *labeled);

  /// Emit a BreakStatementNode (unwinding SurroundingTry finalizers).
  void genBreakStatement(ESTree::BreakStatementNode *brk);

  /// Emit a ContinueStatementNode (unwinding SurroundingTry finalizers).
  void genContinueStatement(ESTree::ContinueStatementNode *cont);
};

/// Immutable layout shared between a generator/async outer function and its
/// synchronous inner state-machine function (computed once before emitting
/// `inner` and never mutated across wide-mode retries; prepass maps are
/// swapped directly between outer and inner with zero copies).
struct DirectFuncEmitter::GeneratorLayout {
  DirectScopeID genScopeID{kInvalidDirectScopeID};
  uint32_t genEnvDepth{0};
  bool hasSuspensions{false};
  TdzStateMap initialBodyTdz{};

  /// Generator hidden slot indices in `genEnv` (all allocated past
  /// `numVisibleSlots`).
  uint32_t stateSlot{UINT32_MAX};
  uint32_t resumeIdxSlot{UINT32_MAX};
  uint32_t handoffValSlot{UINT32_MAX};
  llvh::SmallVector<uint32_t, 4> rawParamSlots{};
  uint32_t rawRestSlot{UINT32_MAX};
  /// Pre-order list of `(astNode, CleanupSlotPair)` allocated by
  /// buildGeneratorLayout().
  llvh::SmallVector<std::pair<const ESTree::Node *, CleanupSlotPair>, 4>
      cleanupSlots{};
  uint32_t spillBaseSlot{0};
  uint32_t fixedEnvSize{0};
};

} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_DIRECTBCGEN_DIRECTFUNCEMITTER_H
