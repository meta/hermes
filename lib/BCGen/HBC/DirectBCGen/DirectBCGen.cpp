/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/DirectBCGen.h"

#include "DirectFuncEmitter.h"

#include "hermes/AST/RecursiveVisitor.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/Support/UTF8.h"

#include <atomic>

namespace hermes {
namespace hbc {

namespace {

std::atomic<uint64_t> sOrdinaryWideRetriesForTest{0};
std::atomic<uint64_t> sOuterWideRetriesForTest{0};
std::atomic<uint64_t> sInnerWideRetriesForTest{0};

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

/// Verified ESTree node kinds with ZERO child `NodePtr`/`NodeList` fields in
/// `include/hermes/AST/ESTree.def`. (`Identifier` has optional
/// `_typeAnnotation` and is checked separately in `hasNoChildrenToVisit`.)
constexpr DirectNodeKindMask kLeafNodeMask{
    ESTree::NodeKind::Empty,
    ESTree::NodeKind::Metadata,
    ESTree::NodeKind::DebuggerStatement,
    ESTree::NodeKind::EmptyStatement,
    ESTree::NodeKind::NullLiteral,
    ESTree::NodeKind::BooleanLiteral,
    ESTree::NodeKind::StringLiteral,
    ESTree::NodeKind::NumericLiteral,
    ESTree::NodeKind::RegExpLiteral,
    ESTree::NodeKind::BigIntLiteral,
    ESTree::NodeKind::ThisExpression,
    ESTree::NodeKind::Super,
    ESTree::NodeKind::DirectiveLiteral,
    ESTree::NodeKind::TemplateElement,
#if HERMES_PARSE_JSX
    ESTree::NodeKind::JSXIdentifier,
    ESTree::NodeKind::JSXEmptyExpression,
    ESTree::NodeKind::JSXStringLiteral,
    ESTree::NodeKind::JSXText,
    ESTree::NodeKind::JSXOpeningFragment,
    ESTree::NodeKind::JSXClosingFragment,
#endif
};

/// ESTree node kinds representing nested execution boundaries stopped at by
/// `walkDirectExecutableAST` (all `FunctionLikeNode` subclasses plus class
/// executable boundaries).
constexpr DirectNodeKindMask kExecBoundaryMask{
    ESTree::NodeKind::Program,
    ESTree::NodeKind::FunctionExpression,
    ESTree::NodeKind::ArrowFunctionExpression,
    ESTree::NodeKind::FunctionDeclaration,
#if HERMES_PARSE_FLOW
    ESTree::NodeKind::ComponentDeclaration,
    ESTree::NodeKind::HookDeclaration,
#endif
    ESTree::NodeKind::StaticBlock,
    ESTree::NodeKind::ClassPrivateProperty,
    ESTree::NodeKind::ClassProperty,
    ESTree::NodeKind::MethodDefinition,
};

/// Default always-false stop flag when callers do not pass a `stopFlag`.
constexpr bool kNeverStop = false;

/// Single compiled ESTree visitor backing both `walkDirectESTree` and
/// `walkDirectExecutableAST` so all of DirectBCGen instantiates only ONE
/// `ESTree::RecursiveVisitorDispatch<DirectTreeWalker>`.
class DirectTreeWalker
    : public ESTree::RecursionDepthTracker<DirectTreeWalker> {
 public:
  DirectNodeKindMask interestMask_;
  DirectNodeKindMask hotMask_;
  llvh::function_ref<bool(ESTree::Node *)> onEnter;
  llvh::function_ref<void(ESTree::Node *)> onLeave;
  llvh::function_ref<void(ESTree::Node *)> onDepthExceeded;
  const bool *stopFlag_;
  bool executableOnly;

  DirectTreeWalker(
      const DirectNodeKindMask &interestMask,
      llvh::function_ref<bool(ESTree::Node *)> onEnter,
      llvh::function_ref<void(ESTree::Node *)> onLeave,
      llvh::function_ref<void(ESTree::Node *)> onDepthExceeded,
      const bool *stopFlag,
      bool executableOnly)
      : interestMask_(interestMask),
        hotMask_(
            executableOnly ? (interestMask | kExecBoundaryMask) : interestMask),
        onEnter(onEnter),
        onLeave(onLeave),
        onDepthExceeded(onDepthExceeded),
        stopFlag_(stopFlag ? stopFlag : &kNeverStop),
        executableOnly(executableOnly) {}

  void recursionDepthExceeded(ESTree::Node *n) {
    if (onDepthExceeded)
      onDepthExceeded(n);
  }

  static bool hasNoChildrenToVisit(ESTree::Node *node, uint32_t k) {
    if (kLeafNodeMask.test(k))
      return true;
    if (k == static_cast<uint32_t>(ESTree::NodeKind::Identifier)) {
      return llvh::cast<ESTree::IdentifierNode>(node)->_typeAnnotation ==
          nullptr;
    }
    return false;
  }

  static bool isLinearizablePlusMinus(const ESTree::Node *n) {
    auto *bin = llvh::dyn_cast_or_null<ESTree::BinaryExpressionNode>(n);
    if (!bin || !bin->_operator)
      return false;
    llvh::StringRef op = bin->_operator->str();
    return op == "+" || op == "-";
  }

  static bool isLinearizableAssign(const ESTree::Node *n) {
    auto *ae = llvh::dyn_cast_or_null<ESTree::AssignmentExpressionNode>(n);
    return ae && ae->_operator && ae->_operator->str() == "=";
  }

  void visit(ESTree::Node *node) {
    if (LLVM_UNLIKELY(*stopFlag_))
      return;
    const uint32_t k = static_cast<uint32_t>(node->getKind());
    assert(k < DirectNodeKindMask::kNumKinds && "invalid ESTree::NodeKind");

    // Handle left-nested `+`/`-` chains iteratively (matching SemanticResolver
    // up to MAX_NESTED_BINARY = 30,000) before the cold-node early return so
    // every Direct prepass stays O(1) stack depth on long binary chains.
    if (k == static_cast<uint32_t>(ESTree::NodeKind::BinaryExpression)) {
      auto *bin = llvh::cast<ESTree::BinaryExpressionNode>(node);
      if (isLinearizablePlusMinus(bin) && isLinearizablePlusMinus(bin->_left)) {
        llvh::SmallVector<ESTree::BinaryExpressionNode *, 32> spine;
        for (ESTree::BinaryExpressionNode *cur = bin;
             isLinearizablePlusMinus(cur);
             cur = llvh::dyn_cast_or_null<ESTree::BinaryExpressionNode>(
                 cur->_left)) {
          spine.push_back(cur);
        }
        const bool isHot = hotMask_.test(k);
        size_t enteredCount = spine.size();
        if (isHot) {
          enteredCount = 0;
          for (ESTree::BinaryExpressionNode *cur : spine) {
            if (LLVM_UNLIKELY(*stopFlag_) || !onEnter(cur))
              break;
            ++enteredCount;
          }
        }
        if (enteredCount == spine.size() && LLVM_LIKELY(!*stopFlag_)) {
          ESTree::visitESTreeNodeNoReplace(*this, spine.back()->_left);
        }
        for (size_t i = enteredCount; i > 0; --i) {
          ESTree::BinaryExpressionNode *cur = spine[i - 1];
          if (LLVM_LIKELY(!*stopFlag_)) {
            ESTree::visitESTreeNodeNoReplace(*this, cur->_right);
          }
          if (isHot && onLeave) {
            onLeave(cur);
          }
        }
        return;
      }
    }

    // Handle right-nested `=` assignment chains iteratively (matching
    // SemanticResolver up to MAX_NESTED_ASSIGNMENTS = 30,000).
    if (k == static_cast<uint32_t>(ESTree::NodeKind::AssignmentExpression)) {
      auto *ae = llvh::cast<ESTree::AssignmentExpressionNode>(node);
      if (isLinearizableAssign(ae) && isLinearizableAssign(ae->_right)) {
        llvh::SmallVector<ESTree::AssignmentExpressionNode *, 32> spine;
        for (ESTree::AssignmentExpressionNode *cur = ae;
             isLinearizableAssign(cur);
             cur = llvh::dyn_cast_or_null<ESTree::AssignmentExpressionNode>(
                 cur->_right)) {
          spine.push_back(cur);
        }
        const bool isHot = hotMask_.test(k);
        size_t enteredCount = 0;
        for (ESTree::AssignmentExpressionNode *cur : spine) {
          if (LLVM_UNLIKELY(*stopFlag_))
            break;
          if (isHot && !onEnter(cur))
            break;
          ++enteredCount;
          ESTree::visitESTreeNodeNoReplace(*this, cur->_left);
        }
        if (enteredCount == spine.size() && LLVM_LIKELY(!*stopFlag_)) {
          ESTree::visitESTreeNodeNoReplace(*this, spine.back()->_right);
        }
        if (isHot && onLeave) {
          for (size_t i = enteredCount; i > 0; --i) {
            onLeave(spine[i - 1]);
          }
        }
        return;
      }
    }

    if (!hotMask_.test(k)) {
      if (!hasNoChildrenToVisit(node, k)) {
        ESTree::visitESTreeChildren(*this, node);
      }
      return;
    }
    if (executableOnly) {
      if (llvh::isa<ESTree::FunctionLikeNode>(node) ||
          llvh::isa<ESTree::StaticBlockNode>(node) ||
          llvh::isa<ESTree::ClassPrivatePropertyNode>(node)) {
        if (interestMask_.test(k))
          onEnter(node);
        return;
      }
      if (auto *prop = llvh::dyn_cast<ESTree::ClassPropertyNode>(node)) {
        const bool interested = interestMask_.test(k);
        if (!interested || onEnter(node)) {
          if (prop->_computed && prop->_key) {
            ESTree::visitESTreeNodeNoReplace(*this, prop->_key);
          }
          if (interested && onLeave)
            onLeave(node);
        }
        return;
      }
      if (auto *md = llvh::dyn_cast<ESTree::MethodDefinitionNode>(node)) {
        const bool interested = interestMask_.test(k);
        if (!interested || onEnter(node)) {
          if (md->_computed && md->_key) {
            ESTree::visitESTreeNodeNoReplace(*this, md->_key);
          }
          if (interested && onLeave)
            onLeave(node);
        }
        return;
      }
    }
    if (!onEnter(node))
      return;
    if (!hasNoChildrenToVisit(node, k)) {
      ESTree::visitESTreeChildren(*this, node);
    }
    if (onLeave)
      onLeave(node);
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
  while (modCtx.worklistHead < modCtx.worklist.size()) {
    DirectPendingFunc pending =
        std::move(modCtx.worklist[modCtx.worklistHead++]);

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
    if (pending.isLazyRoot) {
      modCtx.tx.lazyRootReplacement = std::move(staged);
    } else {
      modCtx.tx.stagedFunctions.push_back(std::move(staged));
    }
  }
  return true;
}

/// Populate pending string storage metadata on \p bm and refresh its
/// BCProviderFromSrc view if attached.
void finalizeModuleStringsAndProvider(BytecodeModule &bm) {
  StringLiteralTable &strings = bm.getStringLiteralTableMut();
  uint32_t startIdx = strings.getStringTableView().size();
  strings.populateStorage(StringLiteralTable::OptimizeMode::None);
  bm.appendStringMetadataFromStringTable(startIdx);

  if (BCProviderFromSrc *provider = bm.getBCProviderFromSrc()) {
    provider->setBytecodeModuleRefs();
  }
}

/// Allocate and initialize a fresh Direct-mode BytecodeModule for \p options.
std::unique_ptr<BytecodeModule> createDirectBytecodeModule(
    const BytecodeGenerationOptions &options) {
  auto bm = std::make_unique<BytecodeModule>();
  bm->setDirectMode(true);
  bm->setSegmentID(0);
  bm->getBytecodeOptionsMut().setStaticBuiltins(options.staticBuiltinsEnabled);
  return bm;
}

/// Drain \p modCtx.worklist and either commit or roll back \p modCtx.tx
/// atomically.
bool executeDirectBatch(
    DirectModuleContext &modCtx,
    const std::shared_ptr<Context> &context,
    unsigned errorsBefore) {
  if (!drainDirectWorklist(modCtx) ||
      context->getSourceErrorManager().getErrorCount() > errorsBefore) {
    rollbackDirectBatchTransaction(modCtx.bm, modCtx.tx);
    return false;
  }

  commitDirectBatchTransaction(
      modCtx.bm, *context, modCtx.options, modCtx.debugIdCache, modCtx.tx);
  return true;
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

void resetDirectBatchStatsForTest() {
  sOrdinaryWideRetriesForTest.store(0, std::memory_order_relaxed);
  sOuterWideRetriesForTest.store(0, std::memory_order_relaxed);
  sInnerWideRetriesForTest.store(0, std::memory_order_relaxed);
}

DirectBatchStats getDirectBatchStatsForTest() {
  DirectBatchStats stats{};
  stats.ordinaryWideRetries =
      sOrdinaryWideRetriesForTest.load(std::memory_order_relaxed);
  stats.outerWideRetries =
      sOuterWideRetriesForTest.load(std::memory_order_relaxed);
  stats.innerWideRetries =
      sInnerWideRetriesForTest.load(std::memory_order_relaxed);
  return stats;
}

void recordDirectOrdinaryWideRetry() {
  sOrdinaryWideRetriesForTest.fetch_add(1, std::memory_order_relaxed);
}

void recordDirectOuterWideRetry() {
  sOuterWideRetriesForTest.fetch_add(1, std::memory_order_relaxed);
}

void recordDirectInnerWideRetry() {
  sInnerWideRetriesForTest.fetch_add(1, std::memory_order_relaxed);
}

void commitDirectBatchTransaction(
    BytecodeModule &bm,
    Context &context,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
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
    bm.setFunction(sf.funcID, std::move(sf.bcFunc));
  }
  tx.stagedFunctions.clear();

  if (tx.lazyRootReplacement) {
    auto &root = *tx.lazyRootReplacement;
    bm.setFunction(root.funcID, std::move(root.bcFunc));
    tx.lazyRootReplacement.reset();
  }

  if (!tx.stagedFunctionSources.empty()) {
    bm.mergeFunctionSources(tx.stagedFunctionSources);
    tx.stagedFunctionSources.clear();
  }

  finalizeModuleStringsAndProvider(bm);
}

DirectBatchTransaction beginDirectBatchTransaction(const BytecodeModule &bm) {
  DirectBatchTransaction tx{};
  tx.numFuncsBefore = bm.getNumFunctions();
  auto litSnap = bm.snapshotLiteralBuffers();
  tx.literalValSizeBefore = static_cast<uint32_t>(litSnap.valSize);
  tx.objKeySizeBefore = static_cast<uint32_t>(litSnap.keySize);
  tx.objShapeSizeBefore = static_cast<uint32_t>(litSnap.shapeSize);
  tx.numStringSwitchImmBefore = bm.getNumStringSwitchImmInstrs();
  tx.hasSnapshot = true;
  return tx;
}

void rollbackDirectBatchTransaction(
    BytecodeModule &bm,
    DirectBatchTransaction &tx) {
  assert(
      tx.hasSnapshot &&
      "DirectBatchTransaction must be created via beginDirectBatchTransaction");
  tx.stagedFunctions.clear();
  tx.lazyRootReplacement.reset();
  tx.stagedFunctionSources.clear();
  tx.stagedDebugData.clear();

  bm.truncateFunctions(tx.numFuncsBefore);
  bm.restoreLiteralBuffers(
      BytecodeModule::LiteralBufferSnapshot{
          tx.literalValSizeBefore, tx.objKeySizeBefore, tx.objShapeSizeBefore});
  bm.truncateStringSwitchImm(tx.numStringSwitchImmBefore);

  finalizeModuleStringsAndProvider(bm);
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

void walkDirectESTree(
    ESTree::Node *root,
    const DirectNodeKindMask &interestMask,
    llvh::function_ref<bool(ESTree::Node *)> onEnter,
    llvh::function_ref<void(ESTree::Node *)> onLeave,
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded,
    const bool *stopFlag) {
  if (!root)
    return;
  DirectTreeWalker walker{
      interestMask,
      onEnter,
      onLeave,
      onDepthExceeded,
      stopFlag,
      /* executableOnly */ false};
  ESTree::visitESTreeNodeNoReplace(walker, root);
}

void walkDirectExecutableAST(
    ESTree::Node *root,
    const DirectNodeKindMask &interestMask,
    llvh::function_ref<bool(ESTree::Node *)> onEnter,
    llvh::function_ref<void(ESTree::Node *)> onLeave,
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded,
    const bool *stopFlag) {
  if (!root)
    return;
  DirectTreeWalker walker{
      interestMask,
      onEnter,
      onLeave,
      onDepthExceeded,
      stopFlag,
      /* executableOnly */ true};
  ESTree::visitESTreeNodeNoReplace(walker, root);
}

std::unique_ptr<BytecodeModule> generateBytecodeModuleDirect(
    const std::shared_ptr<Context> &context,
    sema::SemContext &semCtx,
    ESTree::ProgramNode *program,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache) {
  assert(context && "Context must not be null");
  assert(program && "ProgramNode must not be null");

  auto bm = createDirectBytecodeModule(options);
  auto scopeTable = std::make_shared<DirectScopeTable>();

  DirectBatchTransaction tx = beginDirectBatchTransaction(*bm);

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

  if (!executeDirectBatch(modCtx, context, errorsBefore)) {
    return nullptr;
  }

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
    const BytecodeGenerationOptions &options) {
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
  const unsigned errorsBefore =
      context->getSourceErrorManager().getErrorCount();

  DirectBatchTransaction tx = beginDirectBatchTransaction(bm);

  DirectModuleContext modCtx{
      *context, semCtx, bm, *scopeTable, options, debugIdCache, tx};
  modCtx.initCachedIdents();

  DirectPendingFunc root{};
  root.funcID = lazyFuncID;
  root.genRole = ESTree::isAsync(funcNode) ? DirectGenRole::AsyncOuter
      : ESTree::isGenerator(funcNode)      ? DirectGenRole::GeneratorOuter
                                           : DirectGenRole::None;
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

  if (!executeDirectBatch(modCtx, context, errorsBefore)) {
    rollbackScopeTableEntries(*scopeTable, scopesBefore);
    return false;
  }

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
    FileAndSourceMapIdCache &debugIdCache) {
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
    context->getSourceErrorManager().error(
        program->getStartLoc(),
        "Unable to find scope data for function in eval");
    return nullptr;
  }

  auto bm = createDirectBytecodeModule(options);
  auto evalScopeTable = std::make_shared<DirectScopeTable>();

  DirectBatchTransaction tx = beginDirectBatchTransaction(*bm);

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

  if (!executeDirectBatch(modCtx, context, errorsBefore)) {
    return nullptr;
  }

  evalSemCtx.setDirectScopeTable(std::move(evalScopeTable));
  return bm;
}

} // namespace hbc
} // namespace hermes
