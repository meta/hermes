/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/DirectBCGen.h"

#include "../BytecodeGenerator.h"
#include "DirectFuncEmitter.h"

#include "hermes/AST/RecursiveVisitor.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IRGen/IRGen.h"
#include "hermes/Support/UTF8.h"

#include "llvh/ADT/SmallPtrSet.h"

namespace hermes {
namespace hbc {

namespace {

#ifndef NDEBUG
llvh::Optional<uint32_t> sFailOnFallbackRootIndexForTest{llvh::None};
#endif

/// Encode a Unicode codepoint into a UTF-8 sequence and append it to \p
/// storage. Code points above 0xFFFF are encoded into UTF-16, and the
/// resulting surrogate pair values are encoded individually into UTF-8
/// (matching BytecodeGenerator.cpp).
inline void appendUnicodeToStorage(
    uint32_t cp,
    llvh::SmallVectorImpl<char> &storage) {
  char buf[8];
  char *d = buf;
  if (LLVM_LIKELY(cp < 0x10000)) {
    hermes::encodeUTF8(d, cp);
  } else {
    assert(cp <= UNICODE_MAX_VALUE && "invalid Unicode value");
    cp -= 0x10000;
    hermes::encodeUTF8(d, UTF16_HIGH_SURROGATE + ((cp >> 10) & 0x3FF));
    hermes::encodeUTF8(d, UTF16_LOW_SURROGATE + (cp & 0x3FF));
  }
  storage.append(buf, d);
}

/// Fast AST visitor verifying whether a SINGLE function's own body (stopping at
/// nested FunctionLikeNode boundaries) uses only constructs supported by
/// DirectBCGen. Nested unsupported functions route through per-function IR
/// fallback without rejecting their enclosing Direct function.
class DirectFunctionSupportChecker
    : public ESTree::RecursionDepthTracker<DirectFunctionSupportChecker> {
 public:
  ESTree::FunctionLikeNode *rootFn{nullptr};
  bool supported{true};

  explicit DirectFunctionSupportChecker(ESTree::FunctionLikeNode *rootFn)
      : rootFn(rootFn) {}

  void recursionDepthExceeded(ESTree::Node *) {
    supported = false;
  }

  void visit(ESTree::Node *node) {
    if (!supported)
      return;
    switch (node->getKind()) {
      case ESTree::NodeKind::Empty:
      case ESTree::NodeKind::Program:
      case ESTree::NodeKind::FunctionDeclaration:
      case ESTree::NodeKind::FunctionExpression:
      case ESTree::NodeKind::ArrowFunctionExpression:
      case ESTree::NodeKind::EmptyStatement:
      case ESTree::NodeKind::DebuggerStatement:
      case ESTree::NodeKind::BlockStatement:
      case ESTree::NodeKind::ExpressionStatement:
      case ESTree::NodeKind::VariableDeclaration:
      case ESTree::NodeKind::VariableDeclarator:
      case ESTree::NodeKind::ReturnStatement:
      case ESTree::NodeKind::IfStatement:
      case ESTree::NodeKind::WhileStatement:
      case ESTree::NodeKind::DoWhileStatement:
      case ESTree::NodeKind::ForStatement:
      case ESTree::NodeKind::ForInStatement:
      case ESTree::NodeKind::ForOfStatement:
      case ESTree::NodeKind::SwitchStatement:
      case ESTree::NodeKind::SwitchCase:
      case ESTree::NodeKind::LabeledStatement:
      case ESTree::NodeKind::BreakStatement:
      case ESTree::NodeKind::ContinueStatement:
      case ESTree::NodeKind::TryStatement:
      case ESTree::NodeKind::CatchClause:
      case ESTree::NodeKind::ThrowStatement:
      case ESTree::NodeKind::NullLiteral:
      case ESTree::NodeKind::BooleanLiteral:
      case ESTree::NodeKind::NumericLiteral:
      case ESTree::NodeKind::StringLiteral:
      case ESTree::NodeKind::RegExpLiteral:
      case ESTree::NodeKind::BigIntLiteral:
      case ESTree::NodeKind::Identifier:
      case ESTree::NodeKind::ThisExpression:
      case ESTree::NodeKind::MetaProperty:
      case ESTree::NodeKind::UnaryExpression:
      case ESTree::NodeKind::BinaryExpression:
      case ESTree::NodeKind::LogicalExpression:
      case ESTree::NodeKind::ConditionalExpression:
      case ESTree::NodeKind::SequenceExpression:
      case ESTree::NodeKind::MemberExpression:
      case ESTree::NodeKind::OptionalMemberExpression:
      case ESTree::NodeKind::OptionalCallExpression:
      case ESTree::NodeKind::AssignmentExpression:
      case ESTree::NodeKind::UpdateExpression:
      case ESTree::NodeKind::CallExpression:
      case ESTree::NodeKind::NewExpression:
      case ESTree::NodeKind::ArrayExpression:
      case ESTree::NodeKind::ObjectExpression:
      case ESTree::NodeKind::Property:
      case ESTree::NodeKind::SpreadElement:
      case ESTree::NodeKind::TemplateLiteral:
      case ESTree::NodeKind::TaggedTemplateExpression:
      case ESTree::NodeKind::TemplateElement:
      case ESTree::NodeKind::ArrayPattern:
      case ESTree::NodeKind::ObjectPattern:
      case ESTree::NodeKind::RestElement:
      case ESTree::NodeKind::AssignmentPattern:
      case ESTree::NodeKind::Directive:
      case ESTree::NodeKind::DirectiveLiteral:
      case ESTree::NodeKind::ClassDeclaration:
      case ESTree::NodeKind::ClassExpression:
      case ESTree::NodeKind::ClassBody:
      case ESTree::NodeKind::ClassProperty:
      case ESTree::NodeKind::ClassPrivateProperty:
      case ESTree::NodeKind::MethodDefinition:
      case ESTree::NodeKind::StaticBlock:
      case ESTree::NodeKind::PrivateName:
      case ESTree::NodeKind::Super:
        break;
      default:
        supported = false;
        return;
    }
    ESTree::visitESTreeChildren(*this, node);
  }

  void checkFunctionLike(ESTree::FunctionLikeNode *fn) {
    if (!supported)
      return;
    // Stop at nested FunctionLikeNode boundaries: each nested function decides
    // independently whether to emit Direct, build a lazy stub, or fall back to
    // IR.
    if (fn != rootFn)
      return;
    sema::FunctionInfo *info = fn->getSemInfo();
    if (!info || info->hasDirectBCUnsupported || ESTree::isGenerator(fn) ||
        ESTree::isAsync(fn)) {
      supported = false;
      return;
    }
    if (auto *block = ESTree::getBlockStatement(fn);
        block && block->isLazyFunctionBody) {
      return;
    }
    ESTree::visitESTreeChildren(*this, fn);
  }

  void visit(ESTree::ProgramNode *n) {
    checkFunctionLike(n);
  }
  void visit(ESTree::FunctionDeclarationNode *n) {
    checkFunctionLike(n);
  }
  void visit(ESTree::FunctionExpressionNode *n) {
    checkFunctionLike(n);
  }
  void visit(ESTree::ArrowFunctionExpressionNode *n) {
    checkFunctionLike(n);
  }

  void visit(ESTree::ForOfStatementNode *n) {
    if (!supported)
      return;
    if (n->_await) {
      supported = false;
      return;
    }
    ESTree::visitESTreeChildren(*this, n);
  }

  void visit(ESTree::VariableDeclarationNode *n) {
    if (!supported)
      return;
    llvh::StringRef kind = n->_kind->str();
    if (kind != "var" && kind != "let" && kind != "const") {
      supported = false;
      return;
    }
    ESTree::visitESTreeChildren(*this, n);
  }

  void visit(ESTree::UpdateExpressionNode *n) {
    if (!supported)
      return;
    if (!llvh::isa<ESTree::IdentifierNode>(n->_argument) &&
        !llvh::isa<ESTree::MemberExpressionNode>(n->_argument)) {
      supported = false;
      return;
    }
    ESTree::visitESTreeChildren(*this, n);
  }

  void visit(ESTree::MetaPropertyNode *n) {
    if (!supported)
      return;
    auto *meta = llvh::dyn_cast<ESTree::IdentifierNode>(n->_meta);
    auto *prop = llvh::dyn_cast<ESTree::IdentifierNode>(n->_property);
    if (!meta || !prop || meta->_name->str() != "new" ||
        prop->_name->str() != "target") {
      supported = false;
      return;
    }
  }
};

/// Intern the filename and optional sourceMappingUrl for \p bufId into
/// \p debugInfoGen using per-module \p cache, honoring stripSourceMappingURL
/// and magic `//# sourceURL` / `//# sourceMappingURL` comments (matching
/// ISel.cpp:551-596).
FileAndSourceMapId obtainFileAndSourceMapId(
    Context &context,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &cache,
    DebugInfoGenerator &debugInfoGen,
    unsigned bufId) {
  auto it = cache.find(bufId);
  if (LLVM_LIKELY(it != cache.end())) {
    return it->second;
  }

  SourceErrorManager &sm = context.getSourceErrorManager();
  llvh::StringRef filename = sm.getSourceUrl(bufId);
  uint32_t currentFilenameId = debugInfoGen.addFilename(filename);
  uint32_t currentSourceMappingUrlId = kInvalidSourceMappingUrlId;

  llvh::StringRef sourceMappingUrl{};
  if (!options.stripSourceMappingURL &&
      context.getDebugInfoSetting() >= DebugInfoSetting::ALL) {
    sourceMappingUrl = sm.getSourceMappingUrl(bufId);
  }
  if (!sourceMappingUrl.empty()) {
    currentSourceMappingUrlId =
        debugInfoGen.addFilename(context.getIdentifier(sourceMappingUrl).str());
  }

  it = cache
           .try_emplace(
               bufId,
               FileAndSourceMapId{currentFilenameId, currentSourceMappingUrlId})
           .first;
  return it->second;
}

/// Resolve \p loc to a DebugSourceLocation's line, column, filenameId, and
/// sourceMappingUrlId (matching ISel.cpp:532-549).
bool getDebugSourceLocation(
    Context &context,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &cache,
    DebugInfoGenerator &debugInfoGen,
    SMLoc loc,
    DebugSourceLocation *out) {
  SourceErrorManager::SourceCoords coords{};
  if (!context.getSourceErrorManager().findBufferLineAndLoc(loc, coords)) {
    return false;
  }
  auto ids = obtainFileAndSourceMapId(
      context, options, cache, debugInfoGen, coords.bufId);
  out->line = coords.line;
  out->column = coords.col;
  out->filenameId = ids.filenameId;
  out->sourceMappingUrlId = ids.sourceMappingUrlId;
  return true;
}

/// Drain \p modCtx.worklist, emitting each eager Direct function or building
/// each lazy stub and staging it into \p modCtx.tx.
bool drainDirectWorklist(DirectModuleContext &modCtx) {
  while (!modCtx.worklist.empty()) {
    DirectPendingFunc pending = std::move(modCtx.worklist.front());
    modCtx.worklist.pop_front();

    std::unique_ptr<BytecodeFunction> bcFunc;
    if (pending.isLazyStub) {
      bcFunc = DirectFuncEmitter::buildLazyStubFunction(modCtx, pending);
    } else {
      DirectFuncEmitter emitter{modCtx, pending};
      bcFunc = emitter.emit();
    }
    if (!bcFunc) {
      return false;
    }

    DirectBatchTransaction::StagedFunction staged{};
    staged.funcID = pending.funcID;
    staged.bcFunc = std::move(bcFunc);
    staged.retainedIR = nullptr;
    if (pending.isLazyRoot) {
      modCtx.tx.lazyRootReplacement = std::move(staged);
    } else {
      modCtx.tx.stagedFunctions.push_back(std::move(staged));
    }
  }
  return true;
}

/// \return true if \p decl obeys TDZ checks in IR under \p enableTDZ.
bool bridgedDeclObeysTDZ(const sema::Decl *decl, bool enableTDZ) {
  if (!enableTDZ || !decl)
    return false;
  switch (decl->kind) {
    case sema::Decl::Kind::Let:
    case sema::Decl::Kind::Const:
    case sema::Decl::Kind::Class:
    case sema::Decl::Kind::TypedBuiltin:
    case sema::Decl::Kind::Catch:
    case sema::Decl::Kind::ClassExprName:
      return true;
    case sema::Decl::Kind::Parameter:
      return decl->scope && decl->scope->parentFunction &&
          !decl->scope->parentFunction->simpleParameterList;
    default:
      return false;
  }
}

/// Resolve an EnvSlotRef relative to \p leafVS (at materialized depth
/// \p leafDepth) into its bridged Variable*, or nullptr if invalid.
Variable *resolveBridgedSlotRef(
    VariableScope *leafVS,
    uint32_t leafDepth,
    EnvSlotRef ref) {
  if (!ref.isValid() || !leafVS)
    return nullptr;
  assert(
      ref.envDepth <= leafDepth &&
      "Captured slot envDepth cannot exceed leaf scope envDepth");
  VariableScope *cur = leafVS;
  for (uint32_t d = leafDepth; d > ref.envDepth && cur; --d) {
    cur = cur->getParentScope();
  }
  assert(cur && "Bridged VariableScope ancestor chain too short");
  assert(
      ref.slot < cur->getVariables().size() &&
      "Captured slot index out of bounds in bridged VariableScope");
  return cur->getVariables()[ref.slot];
}

/// Obtain or lazily create the fallback IR Module owned by \p scopeTable
/// (never borrowing an ancestor SemContext's fallbackModule so standalone eval
/// modules remain completely isolated from parent lifetime).
std::shared_ptr<Module> getOrCreateFallbackModule(
    const std::shared_ptr<Context> &context,
    DirectScopeTable &scopeTable,
    std::shared_ptr<Module> *inOutFallbackModule) {
  if (inOutFallbackModule && *inOutFallbackModule) {
    if (!scopeTable.fallbackModule) {
      scopeTable.fallbackModule = *inOutFallbackModule;
    }
    return *inOutFallbackModule;
  }
  if (scopeTable.fallbackModule) {
    if (inOutFallbackModule) {
      *inOutFallbackModule = scopeTable.fallbackModule;
    }
    return scopeTable.fallbackModule;
  }
  auto mod = std::make_shared<Module>(context);
  scopeTable.fallbackModule = mod;
  if (inOutFallbackModule) {
    *inOutFallbackModule = mod;
  }
  return mod;
}

/// Compile all pending per-function IR fallback roots queued in \p tx via ONE
/// single-pass lowerModuleIR + generateFallbackFunctions pass inside a
/// ScopedTemplateObjectIDCounter guard.
bool compilePendingFallbacks(
    BytecodeModule &bm,
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    DirectScopeTable &scopeTable,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    DirectBatchTransaction &tx,
    unsigned errorsBefore,
    std::shared_ptr<Module> *inOutFallbackModule,
    std::shared_ptr<Module> &outUsedFallbackMod,
    OptValue<uint32_t> lazyRootFuncID = llvh::None) {
  if (tx.pendingFallbacks.empty())
    return true;

  outUsedFallbackMod =
      getOrCreateFallbackModule(context, scopeTable, inOutFallbackModule);
  Module &fallbackMod = *outUsedFallbackMod;
  fallbackMod.getOrCreateDirectDummyTopLevel();

  ScopedTemplateObjectIDCounter templateIDCounter(fallbackMod, bm);

  for (const DirectBatchTransaction::DirectPendingFallback &fb :
       tx.pendingFallbacks) {
    DirectFallbackCapturedState bridgedCaptured{};
    VariableScope *bridgedParent = buildDirectIRBridge(
        fallbackMod,
        semCtx,
        fb.parentScopeTable,
        fb.parentDirectScopeID,
        fb.incomingCapturedState,
        /* ownerScopeTable */ &scopeTable,
        bridgedCaptured);

    Function *rootIR = generateDirectFallbackFunctionIR(
        &fallbackMod,
        fb.funcNode,
        semCtx,
        fb.originalName,
        bridgedParent,
        bridgedCaptured,
        &tx.batchFallbackIRFuncs,
        fb.parentNode,
        fb.overrideSourceRange);
    if (!rootIR ||
        context->getSourceErrorManager().getErrorCount() > errorsBefore) {
      return false;
    }
    tx.reservedFallbackFuncIDs[rootIR] = fb.funcID;
  }

  BytecodeGenerationOptions fallbackOpts = options;
  fallbackOpts.preserveStringIDs = true;
  fallbackOpts.optimizationEnabled = false;

  bool ok =
      BytecodeModuleGenerator{
          bm, &fallbackMod, debugIdCache, fallbackOpts, nullptr}
          .generateFallbackFunctions(
              tx.reservedFallbackFuncIDs,
              tx.batchFallbackIRFuncs,
              tx,
              lazyRootFuncID);
  return ok && context->getSourceErrorManager().getErrorCount() == errorsBefore;
}

/// Unwind newly appended DirectScopeTable::ownedBridgeScopes back to
/// \p ownedBridgesBefore in strict reverse order, erasing each entry's
/// {keyTable, scopeID} from its owning Module's DirectBridgeCache and
/// destroying it if unused.
void unwindOwnedBridgeScopes(
    DirectScopeTable &scopeTable,
    size_t ownedBridgesBefore) {
  while (scopeTable.ownedBridgeScopes.size() > ownedBridgesBefore) {
    DirectScopeTable::OwnedBridgeScope entry =
        scopeTable.ownedBridgeScopes.back();
    scopeTable.ownedBridgeScopes.pop_back();
    if (!entry.ownerMod || !entry.vs)
      continue;
    if (DirectBridgeCache *cache = entry.ownerMod->getDirectBridgeCache()) {
      cache->eraseBridgedScope(entry.keyTable, entry.scopeID, entry.vs);
    }
    entry.ownerMod->unpinAndDestroyScopeIfUnused(entry.vs);
  }
}

/// \return true if \p entry owns any LexicalScope whose parentFunction is a
/// derived class constructor.
bool isDerivedConstructorScopeEntry(const DirectScopeTable::ScopeEntry *entry) {
  if (!entry)
    return false;
  for (const sema::LexicalScope *lexScope : entry->lexScopes) {
    if (lexScope && lexScope->parentFunction &&
        lexScope->parentFunction->constructorKind ==
            sema::FunctionInfo::ConstructorKind::Derived) {
      return true;
    }
  }
  return false;
}

} // namespace

void rollbackScopeTableEntries(
    DirectScopeTable &scopeTable,
    size_t scopesBefore) {
  for (size_t i = scopesBefore, e = scopeTable.scopes.size(); i < e; ++i) {
    const DirectScopeTable::ScopeEntry &entry = scopeTable.scopes[i];
    for (const sema::Decl *decl : entry.slotDecls) {
      if (decl) {
        scopeTable.declSlots.erase({entry.id, decl});
      }
    }
  }
  llvh::SmallVector<std::pair<DirectScopeID, const sema::Decl *>, 8>
      stalePrivateDecls;
  for (const auto &[key, _] : scopeTable.privateDecls) {
    if (key.first > scopesBefore) {
      stalePrivateDecls.push_back(key);
    }
  }
  for (const auto &key : stalePrivateDecls) {
    scopeTable.privateDecls.erase(key);
  }
  llvh::SmallVector<const sema::LexicalScope *, 8> stalePrimaryScopes;
  for (const auto &[lexScope, scopeID] : scopeTable.primaryScopeID) {
    if (scopeID > scopesBefore) {
      stalePrimaryScopes.push_back(lexScope);
    }
  }
  for (const sema::LexicalScope *lexScope : stalePrimaryScopes) {
    scopeTable.primaryScopeID.erase(lexScope);
  }
  scopeTable.scopes.resize(scopesBefore);
}

#ifndef NDEBUG
void setFailOnFallbackRootIndexForTest(llvh::Optional<uint32_t> rootIdx) {
  sFailOnFallbackRootIndexForTest = rootIdx;
}

llvh::Optional<uint32_t> getFailOnFallbackRootIndexForTest() {
  return sFailOnFallbackRootIndexForTest;
}
#endif

void commitDirectBatchTransaction(
    BytecodeModule &bm,
    Context &context,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    Module *fallbackMod,
    DirectBatchTransaction &tx) {
  // Publish staged debug info ONLY at commit, patching each staged
  // BytecodeFunction's DebugOffsets before installing it into bm.
  if (!tx.stagedDebugData.empty()) {
    llvh::DenseMap<uint32_t, BytecodeFunction *> stagedByID;
    for (DirectBatchTransaction::StagedFunction &sf : tx.stagedFunctions) {
      stagedByID[sf.funcID] = sf.bcFunc.get();
    }
    if (tx.lazyRootReplacement) {
      stagedByID[tx.lazyRootReplacement->funcID] =
          tx.lazyRootReplacement->bcFunc.get();
    }

    const DebugInfoSetting dbgSetting = context.getDebugInfoSetting();
    const bool needStatement =
        (dbgSetting == DebugInfoSetting::ALL ||
         dbgSetting == DebugInfoSetting::SOURCE_MAP);
    const bool needScoping = (dbgSetting == DebugInfoSetting::ALL);

    DebugInfoGenerator debugInfoGen{bm.getDebugInfo()};
    for (const DirectBatchTransaction::StagedFunctionDebugData &fd :
         tx.stagedDebugData) {
      auto fnIt = stagedByID.find(fd.funcID);
      if (fnIt == stagedByID.end() || !fnIt->second)
        continue;

      std::vector<DebugSourceLocation> resolvedLocs;
      resolvedLocs.reserve(fd.locations.size());
      DebugSourceLocation info{};
      bool hasDebugInfo = false;

      for (const DirectBatchTransaction::StagedDebugLocation &raw :
           fd.locations) {
        if (!raw.loc.isValid() && !hasDebugInfo)
          continue;

        hasDebugInfo = true;
        if (raw.loc.isValid()) {
          if (LLVM_UNLIKELY(!getDebugSourceLocation(
                  context,
                  options,
                  debugIdCache,
                  debugInfoGen,
                  raw.loc,
                  &info))) {
            hermes_fatal("Unable to get source location");
          }
          info.statement = needStatement ? raw.statement : 0;
        } else {
          info.line = 0;
          info.column = 0;
          info.statement = 0;
        }
        info.address = raw.address;
        info.envIdx = (needScoping && raw.scopingInfo.hasValue())
            ? debugInfoGen.addScopingInfo(*raw.scopingInfo)
            : 0;

        // Deduplicate repeated bytecode addresses (BytecodeGenerator.cpp:72).
        if (!resolvedLocs.empty() &&
            resolvedLocs.back().address == info.address) {
          resolvedLocs.back() = info;
        } else {
          resolvedLocs.push_back(info);
        }
      }

      if (hasDebugInfo && !resolvedLocs.empty()) {
        DebugSourceLocation startInfo{};
        if (fd.startLoc.isValid() &&
            getDebugSourceLocation(
                context,
                options,
                debugIdCache,
                debugInfoGen,
                fd.startLoc,
                &startInfo)) {
          startInfo.address = 0;
          startInfo.statement = 0;
          startInfo.envIdx = 0;
        } else {
          startInfo = {};
        }
        uint32_t sourceLocOffset = debugInfoGen.appendSourceLocations(
            startInfo, fd.funcID, resolvedLocs);
        fnIt->second->setDebugOffsets({sourceLocOffset});
      }
    }

    std::move(debugInfoGen).generate();
    tx.stagedDebugData.clear();
  }

  for (DirectBatchTransaction::StagedFunction &sf : tx.stagedFunctions) {
    if (sf.retainedIR) {
      sf.bcFunc->setFunctionIR(sf.retainedIR);
    }
    bm.setFunction(sf.funcID, std::move(sf.bcFunc));
  }
  tx.stagedFunctions.clear();

  if (tx.lazyRootReplacement) {
    auto &root = *tx.lazyRootReplacement;
    if (root.retainedIR) {
      root.bcFunc->setFunctionIR(root.retainedIR);
    }
    bm.setFunction(root.funcID, std::move(root.bcFunc));
    tx.lazyRootReplacement.reset();
  }

  if (!tx.stagedFunctionSources.empty()) {
    bm.mergeFunctionSources(tx.stagedFunctionSources);
    tx.stagedFunctionSources.clear();
  }

  StringLiteralTable &strings = bm.getStringLiteralTableMut();
  uint32_t startIdx = strings.getStringTableView().size();
  strings.populateStorage(StringLiteralTable::OptimizeMode::None);
  bm.appendStringMetadataFromStringTable(startIdx);

  if (BCProviderFromSrc *provider = bm.getBCProviderFromSrc()) {
    provider->setBytecodeModuleRefs();
  }

  tx.pendingFallbacks.clear();
  tx.reservedFallbackFuncIDs.clear();
  tx.batchFallbackIRFuncs.clear();

  if (fallbackMod) {
    fallbackMod->resetForMoreCompilation();
  }
}

void rollbackDirectBatchTransaction(
    BytecodeModule &bm,
    Module *fallbackMod,
    DirectBatchTransaction &tx) {
  tx.stagedFunctions.clear();
  tx.lazyRootReplacement.reset();
  tx.stagedFunctionSources.clear();
  tx.stagedDebugData.clear();
  tx.pendingFallbacks.clear();
  tx.reservedFallbackFuncIDs.clear();

  bm.truncateFunctions(tx.numFuncsBefore);

  if (fallbackMod && !tx.batchFallbackIRFuncs.empty()) {
    llvh::SmallPtrSet<Function *, 16> erased;
    for (Function *F : tx.batchFallbackIRFuncs) {
      if (!F || !erased.insert(F).second)
        continue;
      fallbackMod->eraseFunctionFromAnyList(F);
    }
  }
  tx.batchFallbackIRFuncs.clear();

  if (fallbackMod) {
    fallbackMod->resetForMoreCompilation();
  }

  StringLiteralTable &strings = bm.getStringLiteralTableMut();
  uint32_t startIdx = strings.getStringTableView().size();
  strings.populateStorage(StringLiteralTable::OptimizeMode::None);
  bm.appendStringMetadataFromStringTable(startIdx);

  if (BCProviderFromSrc *provider = bm.getBCProviderFromSrc()) {
    provider->setBytecodeModuleRefs();
  }
}

VariableScope *buildDirectIRBridge(
    Module &destMod,
    sema::SemContext &semCtx,
    const DirectScopeTable *table,
    DirectScopeID scopeID,
    const DirectCapturedState &capturedState,
    DirectScopeTable *ownerScopeTable,
    DirectFallbackCapturedState &outCaptured) {
  outCaptured = DirectFallbackCapturedState{};

  DirectBridgeCache &cache = destMod.getOrCreateDirectBridgeCache();
  IRBuilder builder(&destMod);

  // Bridge declared and undeclared global properties into destMod's cache
  // without mutating shared sema::Decl::customData (prefix-closed reverse walk
  // matching ESTreeIRGen::emitLazyGlobalDeclarations).
  if (sema::LexicalScope *globalScope = semCtx.getGlobalScope()) {
    for (sema::Decl *decl : llvh::reverse(globalScope->decls)) {
      if (cache.globalProps.count(decl))
        break;
      bool declared = (decl->kind == sema::Decl::Kind::GlobalProperty);
      cache.globalProps[decl] =
          builder.createGlobalObjectProperty(decl->name, declared);
    }
  }

  if (!table || scopeID == kInvalidDirectScopeID) {
    return nullptr;
  }

  // Walk ScopeEntry::parentID across parentTable links to build ancestor chain
  // [rootAncestor, ..., leaf].
  llvh::SmallVector<
      std::pair<const DirectScopeTable *, const DirectScopeTable::ScopeEntry *>,
      8>
      chain;
  const DirectScopeTable *curTable = table;
  DirectScopeID curID = scopeID;
  while (curTable && curID != kInvalidDirectScopeID) {
    const DirectScopeTable::ScopeEntry *entry = curTable->getScopeEntry(curID);
    assert(entry && "DirectScopeID must resolve to valid ScopeEntry");
    chain.emplace_back(curTable, entry);
    curTable = entry->parentTable;
    curID = entry->parentID;
  }

  const bool enableTDZ =
      destMod.getContext().getCodeGenerationSettings().enableTDZ;
  VariableScope *parentVS = nullptr;
  for (auto it = chain.rbegin(), e = chain.rend(); it != e; ++it) {
    const DirectScopeTable *entryTable = it->first;
    const DirectScopeTable::ScopeEntry *entry = it->second;

    auto existingIt = cache.bridgeScopes.find({entryTable, entry->id});
    if (existingIt != cache.bridgeScopes.end()) {
      parentVS = existingIt->second;
      continue;
    }

    VariableScope *vs = builder.createVariableScope(parentVS);
    vs->setBridgedFromDirect(entryTable, entry->id);

    assert(
        entry->slotDecls.size() == entry->envSize &&
        "ScopeEntry::slotDecls size must match envSize");
    auto &declMap = cache.declMaps[vs];
    auto &scopeSet = cache.scopeMaps[vs];

    for (uint32_t i = 0; i < entry->envSize; ++i) {
      const bool isHidden = (i >= entry->numVisibleSlots);
      const sema::Decl *decl = entry->slotDecls[i];
      if (decl) {
        const bool isArguments =
            (decl->special == sema::Decl::Special::Arguments);
        const bool isPrivateName = sema::Decl::isKindPrivateName(decl->kind);
        const bool tdz = !isArguments && !isPrivateName &&
            bridgedDeclObeysTDZ(decl, enableTDZ);
        Type varType = isPrivateName
            ? Type::createPrivateName()
            : (isArguments
                   ? Type::createObject()
                   : (tdz ? destMod.getTypeContext().unionTy(
                                Type::createAnyType(), Type::createEmpty())
                          : Type::createAnyType()));
        Variable *var =
            builder.createVariable(vs, decl->name, varType, isHidden);
        var->setObeysTDZ(tdz);
        var->setConstness(sema::Decl::getKindConstness(decl->kind));
        declMap[decl] = var;
        if (decl->scope) {
          scopeSet.insert(decl->scope);
        }
      } else {
        assert(isHidden && "synthetic null slot must be in hidden suffix");
        builder.createVariable(
            vs,
            builder.createIdentifier("?direct_synth"),
            Type::createAnyType(),
            /* hidden */ true);
      }
    }

    for (const sema::LexicalScope *lexScope : entry->lexScopes) {
      if (lexScope) {
        scopeSet.insert(lexScope);
      }
    }

    destMod.assignFixedSlotIndices(vs, entry->numVisibleSlots);
    cache.bridgeScopes[{entryTable, entry->id}] = vs;

    if (ownerScopeTable) {
      vs->setPinned(true);
      ownerScopeTable->ownedBridgeScopes.push_back(
          DirectScopeTable::OwnedBridgeScope{
              &destMod, entryTable, entry->id, vs});
    }

    for (const auto &[key, info] : entryTable->privateDecls) {
      if (key.first != entry->id)
        continue;
      DirectBridgeCache::BridgedPrivateEntry bridged{};
      bridged.classBrand =
          resolveBridgedSlotRef(vs, entry->envDepth, info.brandSlot);
      bridged.funcOrGetter =
          resolveBridgedSlotRef(vs, entry->envDepth, info.funcOrGetterSlot);
      bridged.setter =
          resolveBridgedSlotRef(vs, entry->envDepth, info.setterSlot);
      if (bridged.classBrand) {
        bridged.classBrand->setType(Type::createPrivateName());
      }
      if (bridged.funcOrGetter) {
        bridged.funcOrGetter->setType(Type::createObject());
      }
      if (bridged.setter) {
        bridged.setter->setType(Type::createObject());
      }
      cache.privateEntries[vs][key.second] = bridged;
    }

    parentVS = vs;
  }

  const uint32_t leafDepth = chain.front().second->envDepth;
  outCaptured.thisVal =
      resolveBridgedSlotRef(parentVS, leafDepth, capturedState.thisSlot);
  if (outCaptured.thisVal) {
    for (const auto &[_, entry] : chain) {
      if (entry->envDepth == capturedState.thisSlot.envDepth) {
        if (isDerivedConstructorScopeEntry(entry)) {
          outCaptured.thisVal->setType(destMod.getTypeContext().unionTy(
              Type::createObject(), Type::createEmpty()));
        }
        break;
      }
    }
  }
  outCaptured.newTarget =
      resolveBridgedSlotRef(parentVS, leafDepth, capturedState.newTargetSlot);
  outCaptured.arguments =
      resolveBridgedSlotRef(parentVS, leafDepth, capturedState.argumentsSlot);
  outCaptured.homeObject =
      resolveBridgedSlotRef(parentVS, leafDepth, capturedState.homeObjectSlot);
  outCaptured.clsConstructor = resolveBridgedSlotRef(
      parentVS, leafDepth, capturedState.clsConstructorSlot);
  outCaptured.clsInstElemInitFunc = resolveBridgedSlotRef(
      parentVS, leafDepth, capturedState.clsInstElemInitSlot);

  if (outCaptured.arguments) {
    outCaptured.arguments->setType(Type::createObject());
  }
  if (outCaptured.homeObject) {
    outCaptured.homeObject->setType(Type::createObject());
  }
  if (outCaptured.clsConstructor) {
    outCaptured.clsConstructor->setType(Type::createObject());
  }
  if (outCaptured.clsInstElemInitFunc) {
    outCaptured.clsInstElemInitFunc->setType(Type::createObject());
  }

  return parentVS;
}

DirectScopeTable::~DirectScopeTable() {
  // Erase bridged scopes from each owning Module's DirectBridgeCache using
  // {keyTable, scopeID} and unpin / destroy them in strict reverse creation
  // order (children before parents) while fallbackModule is still alive.
  for (auto it = ownedBridgeScopes.rbegin(), e = ownedBridgeScopes.rend();
       it != e;
       ++it) {
    const OwnedBridgeScope &entry = *it;
    if (!entry.ownerMod || !entry.vs)
      continue;
    if (DirectBridgeCache *cache = entry.ownerMod->getDirectBridgeCache()) {
      cache->eraseBridgedScope(entry.keyTable, entry.scopeID, entry.vs);
    }
    entry.ownerMod->unpinAndDestroyScopeIfUnused(entry.vs);
  }
  ownedBridgeScopes.clear();
}

void DirectModuleContext::initCachedIdents() {
  identCall = context.getIdentifier("call").getUnderlyingPointer();
  identApply = context.getIdentifier("apply").getUnderlyingPointer();
  identMath = context.getIdentifier("Math").getUnderlyingPointer();
  identImul = context.getIdentifier("imul").getUnderlyingPointer();
}

uint32_t DirectModuleContext::getOrAddIdentifierID(UniqueString *str) {
  auto it = identIDCache.find(str);
  if (it != identIDCache.end())
    return it->second;
  uint32_t id =
      bm.getStringLiteralTableMut().addStringAndGetID(str->str(), true);
  identIDCache[str] = id;
  return id;
}

uint32_t DirectModuleContext::getOrAddIdentifierID(llvh::StringRef str) {
  return bm.getStringLiteralTableMut().addStringAndGetID(str, true);
}

uint32_t DirectModuleContext::getOrAddStringID(UniqueString *str) {
  auto it = stringIDCache.find(str);
  if (it != stringIDCache.end())
    return it->second;
  uint32_t id =
      bm.getStringLiteralTableMut().addStringAndGetID(str->str(), false);
  stringIDCache[str] = id;
  return id;
}

uint32_t DirectModuleContext::getOrAddStringID(llvh::StringRef str) {
  return bm.getStringLiteralTableMut().addStringAndGetID(str, false);
}

uint32_t DirectModuleContext::reserveChildFunction(DirectPendingFunc pending) {
  uint32_t id = bm.getNumFunctions();
  bm.addFunction();
  pending.funcID = id;
  worklist.push_back(std::move(pending));
  return id;
}

void DirectModuleContext::recordFunctionSource(
    uint32_t funcID,
    ESTree::FunctionLikeNode *funcNode,
    SMRange sourceRange,
    bool isGlobalProgram) {
  if (isGlobalProgram)
    return;

  SourceVisibility vis =
      funcNode->getSemInfo()->customDirectives.sourceVisibility;
  switch (vis) {
    case SourceVisibility::ShowSource: {
      SMRange range = sourceRange;
      assert(range.isValid() && "Function does not have source available");
      const char *start = range.Start.getPointer();
      const char *end = range.End.getPointer();
      llvh::StringRef raw{start, static_cast<size_t>(end - start)};
      uint32_t strID = 0;
      if (hermes::isAllASCII(raw.begin(), raw.end())) {
        strID = getOrAddStringID(raw);
      } else {
        llvh::SmallVector<char, 64> storage;
        for (const char *cur = raw.begin(), *e = raw.end(); cur != e;) {
          if (LLVM_UNLIKELY(isUTF8Start(*cur))) {
            appendUnicodeToStorage(
                hermes::_decodeUTF8SlowPath<false>(
                    cur, [](const llvh::Twine &) {}),
                storage);
          } else {
            storage.push_back(*cur);
            ++cur;
          }
        }
        strID =
            getOrAddStringID(llvh::StringRef{storage.data(), storage.size()});
      }
      tx.stagedFunctionSources.emplace_back(funcID, strID);
      break;
    }
    case SourceVisibility::HideSource:
    case SourceVisibility::Sensitive: {
      uint32_t emptyID = getOrAddStringID(llvh::StringRef(""));
      tx.stagedFunctionSources.emplace_back(funcID, emptyID);
      break;
    }
    case SourceVisibility::Default:
      break;
  }
}

bool isDirectBCFunctionSupported(ESTree::FunctionLikeNode *funcNode) {
  if (!funcNode)
    return false;
  DirectFunctionSupportChecker checker{funcNode};
  ESTree::visitESTreeNodeNoReplace(checker, funcNode);
  return checker.supported;
}

std::unique_ptr<BytecodeModule> generateBytecodeModuleDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::ProgramNode *program,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    std::shared_ptr<Module> *outFallbackModule) {
  assert(context && "Context must not be null");
  assert(program && "ProgramNode must not be null");

  auto bm = std::make_unique<BytecodeModule>();
  bm->setDirectMode(true);
  bm->setSegmentID(0);
  bm->getBytecodeOptionsMut().setStaticBuiltins(options.staticBuiltinsEnabled);

  auto scopeTable = std::make_shared<DirectScopeTable>();

  DirectBatchTransaction tx{};
  tx.numFuncsBefore = bm->getNumFunctions();

  DirectModuleContext modCtx{
      *context, semCtx, *bm, *scopeTable, options, debugIdCache, tx};
  modCtx.initCachedIdents();

  const unsigned errorsBefore =
      context->getSourceErrorManager().getErrorCount();

  // Reserve and enqueue the top-level global ProgramNode as function 0.
  DirectPendingFunc root{};
  root.funcNode = program;
  root.originalName = topLevelFunctionName.empty()
      ? Identifier{}
      : context->getIdentifier(topLevelFunctionName);
  root.incomingEnvDepth = 0;
  root.parentDirectScopeID = kInvalidDirectScopeID;
  root.parentScopeTable = nullptr;
  root.isGlobalProgram = true;
  uint32_t globalFuncID = modCtx.reserveChildFunction(std::move(root));
  bm->setGlobalFunctionIndex(globalFuncID);

  std::shared_ptr<Module> usedFallbackMod{};
  if (!drainDirectWorklist(modCtx) ||
      context->getSourceErrorManager().getErrorCount() > errorsBefore ||
      !compilePendingFallbacks(
          *bm,
          context,
          semCtx,
          *scopeTable,
          options,
          debugIdCache,
          tx,
          errorsBefore,
          outFallbackModule,
          usedFallbackMod)) {
    rollbackDirectBatchTransaction(*bm, usedFallbackMod.get(), tx);
    return nullptr;
  }

  commitDirectBatchTransaction(
      *bm, *context, options, debugIdCache, usedFallbackMod.get(), tx);
  semCtx.setDirectScopeTable(std::move(scopeTable));
  return bm;
}

bool generateBytecodeFunctionLazyDirect(
    BytecodeModule &bm,
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::FunctionLikeNode *funcNode,
    uint32_t lazyFuncID,
    FileAndSourceMapIdCache &debugIdCache,
    const BytecodeGenerationOptions &options,
    std::shared_ptr<Module> *inOutFallbackModule) {
  assert(context && "Context must not be null");
  assert(funcNode && "Lazy FunctionLikeNode must not be null");

  BytecodeFunction &stubFunc = bm.getFunction(lazyFuncID);
  const DirectFunctionMeta *lazyMeta = stubFunc.getDirectMeta();
  assert(
      lazyMeta && lazyMeta->kind == DirectFunctionMeta::Kind::Lazy &&
      "generateBytecodeFunctionLazyDirect requires a Direct lazy stub");

  auto *scopeTable =
      static_cast<DirectScopeTable *>(semCtx.getDirectScopeTable().get());
  assert(scopeTable && "DirectScopeTable must exist on SemContext");
  const size_t scopesBefore = scopeTable->scopes.size();
  const size_t ownedBridgesBefore = scopeTable->ownedBridgeScopes.size();
  const unsigned errorsBefore =
      context->getSourceErrorManager().getErrorCount();

  DirectBatchTransaction tx{};
  tx.numFuncsBefore = bm.getNumFunctions();

  DirectModuleContext modCtx{
      *context, semCtx, bm, *scopeTable, options, debugIdCache, tx};
  modCtx.initCachedIdents();

  if (!isDirectBCFunctionSupported(funcNode)) {
    // Reparsed lazy body requires IR fallback (e.g. async/generator):
    // route directly into per-function IR fallback replacing lazyFuncID.
    DirectBatchTransaction::DirectPendingFallback fb{};
    fb.funcID = lazyFuncID;
    fb.funcNode = funcNode;
    fb.overrideSourceRange = lazyMeta->sourceRange;
    fb.originalName = lazyMeta->originalName;
    fb.parentDirectScopeID = lazyMeta->parentDirectScopeID;
    fb.parentScopeTable = lazyMeta->parentScopeTable;
    fb.incomingCapturedState = lazyMeta->capturedState;
    fb.isLazyRoot = true;
    tx.pendingFallbacks.push_back(std::move(fb));
  } else {
    DirectPendingFunc root{};
    root.funcID = lazyFuncID;
    root.funcNode = funcNode;
    root.overrideSourceRange = lazyMeta->sourceRange;
    root.originalName = lazyMeta->originalName;
    root.incomingEnvDepth = lazyMeta->incomingEnvDepth;
    root.parentDirectScopeID = lazyMeta->parentDirectScopeID;
    root.parentScopeTable = lazyMeta->parentScopeTable;
    root.incomingCapturedState = lazyMeta->capturedState;
    root.isGlobalProgram = false;
    root.isLazyRoot = true;
    modCtx.worklist.push_back(std::move(root));
  }

  std::shared_ptr<Module> usedFallbackMod{};
  if (!drainDirectWorklist(modCtx) ||
      context->getSourceErrorManager().getErrorCount() > errorsBefore ||
      !compilePendingFallbacks(
          bm,
          context,
          semCtx,
          *scopeTable,
          options,
          debugIdCache,
          tx,
          errorsBefore,
          inOutFallbackModule,
          usedFallbackMod,
          lazyFuncID)) {
    rollbackDirectBatchTransaction(bm, usedFallbackMod.get(), tx);
    unwindOwnedBridgeScopes(*scopeTable, ownedBridgesBefore);
    rollbackScopeTableEntries(*scopeTable, scopesBefore);
    return false;
  }

  commitDirectBatchTransaction(
      bm, *context, options, debugIdCache, usedFallbackMod.get(), tx);
  return true;
}

std::unique_ptr<BytecodeModule> generateBytecodeModuleForEvalDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &evalSemCtx,
    ESTree::ProgramNode *program,
    const DirectFunctionMeta &enclosingEvalMeta,
    uint32_t lexicalScopeIdxInParentFunction,
    DirectScopeID stoppedDirectScopeID,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    std::shared_ptr<Module> *outFallbackModule) {
  (void)lexicalScopeIdxInParentFunction;
  assert(context && "Context must not be null");
  assert(program && "Eval ProgramNode must not be null");

  const DirectScopeTable *enclosingTable = nullptr;
  if (sema::SemContext *parentSemCtx = evalSemCtx.getParent()) {
    enclosingTable = static_cast<const DirectScopeTable *>(
        parentSemCtx->getDirectScopeTable().get());
  }
  const DirectScopeTable::ScopeEntry *stoppedEntry = enclosingTable
      ? enclosingTable->getScopeEntry(stoppedDirectScopeID)
      : nullptr;
  if (!stoppedEntry && enclosingEvalMeta.parentScopeTable) {
    enclosingTable = enclosingEvalMeta.parentScopeTable;
    stoppedEntry = enclosingTable->getScopeEntry(stoppedDirectScopeID);
  }
  if (!stoppedEntry) {
    return nullptr;
  }

  auto bm = std::make_unique<BytecodeModule>();
  bm->setDirectMode(true);
  bm->setSegmentID(0);
  bm->getBytecodeOptionsMut().setStaticBuiltins(options.staticBuiltinsEnabled);

  auto evalScopeTable = std::make_shared<DirectScopeTable>();

  DirectBatchTransaction tx{};
  tx.numFuncsBefore = bm->getNumFunctions();

  DirectModuleContext modCtx{
      *context, evalSemCtx, *bm, *evalScopeTable, options, debugIdCache, tx};
  modCtx.initCachedIdents();

  const unsigned errorsBefore =
      context->getSourceErrorManager().getErrorCount();

  DirectPendingFunc root{};
  root.funcNode = program;
  root.originalName = Identifier{};
  root.incomingEnvDepth = stoppedEntry->envDepth;
  root.parentDirectScopeID = stoppedEntry->id;
  root.parentScopeTable = enclosingTable;
  root.incomingCapturedState = enclosingEvalMeta.capturedState;
  root.isGlobalProgram = true;
  root.isEval = true;
  root.isEvalArrow = enclosingEvalMeta.capturedState.thisSlot.isValid();
  uint32_t evalFuncID = modCtx.reserveChildFunction(std::move(root));
  bm->setGlobalFunctionIndex(evalFuncID);

  // Always allocate a standalone evalMod owned solely by evalScopeTable and
  // the eval BCProviderFromSrc (never reusing an ancestor Module).
  std::shared_ptr<Module> evalStandaloneMod{};
  std::shared_ptr<Module> usedFallbackMod{};
  if (!drainDirectWorklist(modCtx) ||
      context->getSourceErrorManager().getErrorCount() > errorsBefore ||
      !compilePendingFallbacks(
          *bm,
          context,
          evalSemCtx,
          *evalScopeTable,
          options,
          debugIdCache,
          tx,
          errorsBefore,
          &evalStandaloneMod,
          usedFallbackMod)) {
    rollbackDirectBatchTransaction(*bm, usedFallbackMod.get(), tx);
    return nullptr;
  }

  commitDirectBatchTransaction(
      *bm, *context, options, debugIdCache, usedFallbackMod.get(), tx);
  if (outFallbackModule) {
    *outFallbackModule = std::move(evalStandaloneMod);
  }
  evalSemCtx.setDirectScopeTable(std::move(evalScopeTable));
  return bm;
}

} // namespace hbc
} // namespace hermes
