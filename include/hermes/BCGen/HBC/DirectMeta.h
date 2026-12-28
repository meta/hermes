/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_HBC_DIRECTMETA_H
#define HERMES_BCGEN_HBC_DIRECTMETA_H

#include "hermes/AST/Context.h"
#include "hermes/AST/ESTree.h"
#include "hermes/BCGen/HBC/Bytecode.h"
#include "hermes/BCGen/HBC/DebugInfo.h"
#include "hermes/IR/IR.h"
#include "hermes/Sema/SemContext.h"

#include "llvh/ADT/DenseMap.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/SMLoc.h"

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace hermes {
namespace hbc {

/// Opaque ID for a distinct physical Direct Environment layout within a
/// DirectScopeTable (0 = invalid / none). Two physical environments for the
/// same LexicalScope (e.g. a `for (let)` header/outer env vs. its body/inner
/// env) receive distinct DirectScopeIDs.
using DirectScopeID = uint32_t;
static constexpr DirectScopeID kInvalidDirectScopeID = 0;

/// Location of a Decl or synthetic capture inside a materialized Environment.
struct EnvSlotRef {
  /// 1-based materialized environment depth of the owning ScopeEntry.
  /// 0 means not present / unset.
  uint32_t envDepth = 0;

  /// Slot index inside that Environment.
  uint32_t slot = UINT32_MAX;

  /// \return true if this slot reference refers to a materialized environment.
  bool isValid() const {
    return envDepth != 0;
  }
};

/// Environment slot descriptors for a private method, getter, setter, or
/// getter/setter pair owned by a Direct-compiled class scope.
/// For PrivateMethod, PrivateGetter, and standalone PrivateSetter, the
/// closure lives in `funcOrGetterSlot` (matching IRGen's
/// SingleFunctionEntry::functionObject). For PrivateGetterSetter, the
/// getter lives in `funcOrGetterSlot` and the setter in `setterSlot`.
struct DirectPrivateSlotInfo {
  EnvSlotRef brandSlot{};
  EnvSlotRef funcOrGetterSlot{};
  EnvSlotRef setterSlot{};
};

/// Scope/Decl storage layout for all Direct-compiled functions in one
/// SemContext. Each SemContext owns its own DirectScopeTable via
/// SemContext::directScopeTable_ (declared last so ~DirectScopeTable() runs
/// before SemContext's semantic arenas and parent_ are destroyed).
struct DirectScopeTable {
  /// One entry per materialized physical Environment.
  /// Visible user Decls occupy slots [0 .. numVisibleSlots - 1]; hidden /
  /// synthetic slots occupy [numVisibleSlots .. envSize - 1], matching
  /// VariableScope::assignIndexToVariables()'s partition invariant.
  struct ScopeEntry {
    /// 1-based physical scope ID within the owning DirectScopeTable.
    DirectScopeID id = kInvalidDirectScopeID;

    /// Parent physical scope ID, or kInvalidDirectScopeID if top-level.
    DirectScopeID parentID = kInvalidDirectScopeID;

    /// Owning table of parentID (this table, or an ancestor SemContext's table
    /// when a debugger eval child links into its enclosing SemContext).
    const DirectScopeTable *parentTable = nullptr;

    /// 1-based materialized environment depth.
    uint32_t envDepth = 0;

    /// Number of visible user Decl slots [0 .. numVisibleSlots).
    uint32_t numVisibleSlots = 0;

    /// Total number of slots (visible + hidden/synthetic).
    uint32_t envSize = 0;

    /// Ordered slot descriptors [0 .. envSize - 1]: Decl* for user decls or
    /// hidden `arguments` / `FunctionExprName`, nullptr for other hidden
    /// synthetic slots (`this`, `new.target`, `homeObject`, etc.).
    llvh::SmallVector<const sema::Decl *, 8> slotDecls{};

    /// LexicalScopes mapped to this physical ScopeEntry (populated during
    /// prepassEnvScopes so buildDirectIRBridge populates scopeMaps in O(1)).
    llvh::SmallVector<const sema::LexicalScope *, 4> lexScopes{};
  };

  /// Per-DirectScopeID entries (1-based index: scopes[id - 1]).
  std::vector<ScopeEntry> scopes{};

  /// Map from (DirectScopeID, Decl*) -> slot index in that physical
  /// environment. Keyed by physical DirectScopeID so outer/inner `for (let)`
  /// copies never collide on a single Decl*.
  llvh::DenseMap<std::pair<DirectScopeID, const sema::Decl *>, uint32_t>
      declSlots{};

  /// Map from (DirectScopeID, Decl*) -> environment slot descriptors for a
  /// private method/accessor owned by that physical class environment.
  llvh::DenseMap<
      std::pair<DirectScopeID, const sema::Decl *>,
      DirectPrivateSlotInfo>
      privateDecls{};

  /// Default mapping from LexicalScope* -> primary DirectScopeID for non-split
  /// scopes (and for `for (let)` outer scope; body scope uses its own ID).
  llvh::DenseMap<const sema::LexicalScope *, DirectScopeID> primaryScopeID{};

  /// Record of one bridged VariableScope created inside an owning fallback
  /// Module, keyed in DirectBridgeCache::bridgeScopes by {keyTable, scopeID}.
  struct OwnedBridgeScope {
    Module *ownerMod = nullptr;
    const DirectScopeTable *keyTable = nullptr;
    DirectScopeID scopeID = kInvalidDirectScopeID;
    VariableScope *vs = nullptr;
  };

  /// Lazily created fallback IR Module owned by this DirectScopeTable.
  /// MUST be declared BEFORE ownedBridgeScopes so C++ destroys
  /// ownedBridgeScopes (unpinning & erasing entries) while fallbackModule is
  /// still alive.
  std::shared_ptr<Module> fallbackModule{};

  /// Bridged VariableScopes created for this DirectScopeTable inside
  /// fallbackModule in creation order (including bridged ancestor entries).
  /// ~DirectScopeTable() erases each entry's {keyTable, scopeID} from
  /// ownerMod's DirectBridgeCache and destroys unused ones in strict reverse
  /// creation order via Module::unpinAndDestroyScopeIfUnused().
  std::vector<OwnedBridgeScope> ownedBridgeScopes{};

  DirectScopeTable() = default;
  DirectScopeTable(const DirectScopeTable &) = delete;
  DirectScopeTable &operator=(const DirectScopeTable &) = delete;

  /// Unpins and tears down ownedBridgeScopes in strict reverse creation order.
  ~DirectScopeTable();

  /// \return the ScopeEntry for 1-based \p id, or nullptr if invalid.
  const ScopeEntry *getScopeEntry(DirectScopeID id) const {
    if (id == kInvalidDirectScopeID || id > scopes.size())
      return nullptr;
    return &scopes[id - 1];
  }

  /// \return mutable ScopeEntry for 1-based \p id, or nullptr if invalid.
  ScopeEntry *getScopeEntry(DirectScopeID id) {
    if (id == kInvalidDirectScopeID || id > scopes.size())
      return nullptr;
    return &scopes[id - 1];
  }
};

/// Synthetic captured state propagated into lazy children and debugger eval.
struct DirectCapturedState {
  /// Materialized slot for captured `this`.
  EnvSlotRef thisSlot{};

  /// Materialized slot for captured `new.target` (invalid if constant
  /// undefined).
  EnvSlotRef newTargetSlot{};

  /// Materialized slot for captured reified `arguments`.
  EnvSlotRef argumentsSlot{};

  /// Materialized slot for captured class/method home object (`super`).
  EnvSlotRef homeObjectSlot{};

  /// Materialized slot for captured class constructor.
  EnvSlotRef clsConstructorSlot{};

  /// Materialized slot for captured class instance element initializer.
  EnvSlotRef clsInstElemInitSlot{};
};

/// Non-IR metadata attached to a BytecodeFunction for lazy compilation and/or
/// DebugInfoSetting::ALL inspection & local eval.
struct DirectFunctionMeta {
  enum class Kind : uint8_t { CompiledEval, Lazy };

  /// Whether this metadata describes a compiled function (for eval/debug) or
  /// a lazy stub awaiting compilation.
  Kind kind = Kind::CompiledEval;

  /// Source range of this function in SourceErrorManager.
  SMRange sourceRange{};

  /// Semantic function info owned by SemContext.
  sema::FunctionInfo *semInfo = nullptr;

  /// For Lazy functions: parser restart parameters.
  uint32_t bufferId = 0;
  ESTree::NodeKind nodeKind = ESTree::NodeKind::Empty;
  bool strictMode = false;
  bool paramYield = false;
  bool paramAwait = false;

  /// 1-based materialized envDepth visible to this function on entry (0 if
  /// none).
  uint32_t incomingEnvDepth = 0;

  /// Enclosing materialized DirectScopeID visible on entry, if any.
  DirectScopeID parentDirectScopeID = kInvalidDirectScopeID;

  /// Owning DirectScopeTable for parentDirectScopeID, if any.
  const DirectScopeTable *parentScopeTable = nullptr;

  /// Function's original/inferred name (needed when compiling a lazy function).
  Identifier originalName{};

  /// Captured state inherited from parent (for Lazy) or persisted for debugger
  /// eval (for CompiledEval).
  DirectCapturedState capturedState{};

  /// Whether this function is an arrow function.
  bool isArrow = false;

  /// Whether this function has a super binding (homeObjectSlot valid).
  bool hasSuperBinding = false;
};

/// Staging transaction for eager and lazy DirectBCGen batches (including mixed
/// per-function IR fallback). Nothing is published into BytecodeModule's
/// function slots, function source table, or DebugInfoGenerator until every
/// function in the batch succeeds.
struct DirectBatchTransaction {
  /// Staged BytecodeFunction with optional retained IR Function* whose
  /// ownership transfers to bcFunc only at commit (bcFunc->getFunctionIR()
  /// remains nullptr while staged so rollback never double-destroys IR).
  struct StagedFunction {
    uint32_t funcID = 0;
    std::unique_ptr<BytecodeFunction> bcFunc{};
    Function *retainedIR = nullptr;
  };

  /// Raw debug location staged prior to DebugInfoGenerator publication.
  struct StagedDebugLocation {
    uint32_t address = 0;
    SMLoc loc{};
    uint32_t statement = 0;
    llvh::Optional<DebugScopingInfo> scopingInfo{};
  };

  /// Per-function raw debug data staged prior to commit.
  struct StagedFunctionDebugData {
    uint32_t funcID = 0;
    SMLoc startLoc{};
    std::vector<StagedDebugLocation> locations{};
  };

  /// Deferred per-function IR fallback request queued during a DirectBCGen
  /// batch so all Direct functions finish first, followed by one single-pass
  /// lowerModuleIR + generateFallbackFunctions pass over all fallback roots.
  struct DirectPendingFallback {
    /// Pre-reserved function ID in BytecodeModule (or lazyFuncID for a lazy
    /// root).
    uint32_t funcID = 0;

    /// AST node for the fallback function.
    ESTree::FunctionLikeNode *funcNode = nullptr;

    /// Optional enclosing PropertyNode / MethodDefinitionNode whose sourceRange
    /// covers this method or accessor.
    ESTree::Node *parentNode = nullptr;

    /// Optional explicit sourceRange override (used when compiling a Direct
    /// lazy stub whose reparsed AST no longer includes the enclosing Property /
    /// MethodDefinition node).
    SMRange overrideSourceRange{};

    /// Original or inferred function name.
    Identifier originalName{};

    /// Enclosing materialized DirectScopeID visible on entry, if any.
    DirectScopeID parentDirectScopeID = kInvalidDirectScopeID;

    /// Owning DirectScopeTable for parentDirectScopeID, if any.
    const DirectScopeTable *parentScopeTable = nullptr;

    /// Synthetic captured state inherited from the enclosing Direct function.
    DirectCapturedState incomingCapturedState{};

    /// True when replacing lazyFuncID directly (a lazy stub whose reparsed body
    /// requires IR fallback).
    bool isLazyRoot = false;
  };

  /// Number of functions in BytecodeModule before the batch started, used to
  /// truncate on rollback.
  uint32_t numFuncsBefore = 0;

  /// Append-only literal buffer, shape table, and StringSwitchImm counts before
  /// the batch started, restored on rollback so failed batches leave zero
  /// leaked entries.
  uint32_t literalValSizeBefore = 0;
  uint32_t objKeySizeBefore = 0;
  uint32_t objShapeSizeBefore = 0;
  uint32_t numStringSwitchImmBefore = 0;
  bool hasSnapshot = false;

  /// Detached newly generated BytecodeFunctions (non-root functions in the
  /// batch) staged for commit.
  std::vector<StagedFunction> stagedFunctions{};

  /// Optional replacement BytecodeFunction for the lazy root function ID,
  /// installed last on commit.
  llvh::Optional<StagedFunction> lazyRootReplacement{};

  /// Staged FunctionSourceTable entries {funcID, stringID}.
  std::vector<std::pair<uint32_t, uint32_t>> stagedFunctionSources{};

  /// Staged raw debug location records per function.
  std::vector<StagedFunctionDebugData> stagedDebugData{};

  /// Deferred per-function IR fallback roots queued during this batch.
  std::vector<DirectPendingFallback> pendingFallbacks{};

  /// Mapping from IR fallback root Function* to its pre-reserved funcID in
  /// BytecodeModule.
  llvh::DenseMap<Function *, uint32_t> reservedFallbackFuncIDs{};

  /// Sole cleanup owner of every unpublished IR Function* created in
  /// fallbackModule by this batch until commit transfers retained ones.
  llvh::SmallVector<Function *, 8> batchFallbackIRFuncs{};

  DirectBatchTransaction() = default;
  DirectBatchTransaction(DirectBatchTransaction &&) = default;
  DirectBatchTransaction &operator=(DirectBatchTransaction &&) = default;
  DirectBatchTransaction(const DirectBatchTransaction &) = delete;
  DirectBatchTransaction &operator=(const DirectBatchTransaction &) = delete;
};

} // namespace hbc
} // namespace hermes

#endif // HERMES_BCGEN_HBC_DIRECTMETA_H
