/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifdef HERMES_ENABLE_DIRECT_BCGEN

#include "hermes/AST/TransformAST.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/Bytecode.h"
#include "hermes/BCGen/HBC/BytecodeDisassembler.h"
#include "hermes/BCGen/HBC/BytecodeInstructionGenerator.h"
#include "hermes/BCGen/HBC/BytecodeStream.h"
#include "hermes/BCGen/HBC/DebugInfo.h"
#include "hermes/BCGen/HBC/DirectBCGen.h"
#include "hermes/BCGen/HBC/DirectMeta.h"
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/BCGen/HBC/UniquingStringLiteralTable.h"
#include "hermes/BCGen/SerializedLiteralParser.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/Parser/JSParser.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Sema/SemResolve.h"
#include "hermes/Support/MemoryBuffer.h"
#include "hermes/Utils/Options.h"

#include "llvh/ADT/ScopeExit.h"

#include "gtest/gtest.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

namespace {

using namespace hermes;
using namespace hermes::hbc;

struct DecodedLiteral {
  enum class Kind { Null, Undefined, Bool, Number, StringID, PrivateName };
  Kind kind;
  bool boolVal = false;
  double numVal = 0.0;
  uint32_t strID = 0;
};

struct LiteralCollectorVisitor {
  std::vector<DecodedLiteral> items;

  void visitStringID(uint32_t id) {
    items.push_back({DecodedLiteral::Kind::StringID, false, 0.0, id});
  }
  void visitPrivateName() {
    items.push_back({DecodedLiteral::Kind::PrivateName, false, 0.0, 0});
  }
  void visitNumber(double d) {
    items.push_back({DecodedLiteral::Kind::Number, false, d, 0});
  }
  void visitNull() {
    items.push_back({DecodedLiteral::Kind::Null, false, 0.0, 0});
  }
  void visitUndefined() {
    items.push_back({DecodedLiteral::Kind::Undefined, false, 0.0, 0});
  }
  void visitBool(bool b) {
    items.push_back({DecodedLiteral::Kind::Bool, b, 0.0, 0});
  }
};

std::unique_ptr<BytecodeFunction> makeDummyBytecodeFunction(uint32_t nameID) {
  FunctionHeader header(
      /* size */ 0,
      /* paramCount */ 1,
      /* loopDepth */ 0,
      /* frameSize */ 0,
      /* numberRegCount */ 0,
      /* nonPtrRegCount */ 0,
      /* functionNameID */ nameID,
      /* readCacheSize */ 0,
      /* writeCacheSize */ 0,
      /* privateCacheSize */ 0);
  return std::make_unique<BytecodeFunction>(
      std::vector<opcode_atom_t>{},
      std::move(header),
      std::vector<HBCExceptionHandlerInfo>{});
}

TEST(DirectInfraTest, AddStringAndGetID) {
  StringLiteralTable table;

  // Fresh insertions.
  uint32_t fooId = table.addStringAndGetID("foo", /* isIdentifier */ false);
  uint32_t barId = table.addStringAndGetID("bar", /* isIdentifier */ true);
  uint32_t bazId = table.addStringAndGetID("baz", /* isIdentifier */ false);
  EXPECT_EQ(fooId, 0u);
  EXPECT_EQ(barId, 1u);
  EXPECT_EQ(bazId, 2u);

  // Same-unit non-identifier -> identifier upgrade keeps the existing ID.
  uint32_t fooIdentId = table.addStringAndGetID("foo", /* isIdentifier */ true);
  EXPECT_EQ(fooIdentId, fooId);
  EXPECT_EQ(table.getIdentifierID("foo"), 0u);

  // Re-adding an identifier as non-identifier preserves its ID.
  EXPECT_EQ(table.addStringAndGetID("foo", /* isIdentifier */ false), 0u);

  // Commit batch 1 with OptimizeMode::None.
  table.populateStorage(StringLiteralTable::OptimizeMode::None);
  EXPECT_EQ(table.count(), 3u);

  // Cross-batch non-identifier -> identifier upgrade appends a new ID while
  // keeping the previously committed non-identifier ID valid.
  uint32_t bazIdentId = table.addStringAndGetID("baz", /* isIdentifier */ true);
  EXPECT_EQ(bazIdentId, 3u);
  EXPECT_EQ(table.getIdentifierID("baz"), 3u);
  EXPECT_EQ(table.getStringID("baz"), 3u);
  EXPECT_EQ(table.addStringAndGetID("baz", /* isIdentifier */ true), 3u);

  table.populateStorage(StringLiteralTable::OptimizeMode::None);
  EXPECT_EQ(table.count(), 4u);

  auto kinds = table.getStringKinds();
  ASSERT_EQ(kinds.size(), 3u);
  EXPECT_EQ(kinds[0].kind(), StringKind::Identifier);
  EXPECT_EQ(kinds[0].count(), 2u); // foo, bar
  EXPECT_EQ(kinds[1].kind(), StringKind::String);
  EXPECT_EQ(kinds[1].count(), 1u); // baz (old non-ident at ID 2)
  EXPECT_EQ(kinds[2].kind(), StringKind::Identifier);
  EXPECT_EQ(kinds[2].count(), 1u); // baz (upgraded ident at ID 3)
}

TEST(DirectInfraTest, VariableScopeAssignFixedSlotIndices) {
  auto ctx = std::make_shared<Context>();
  Module M(ctx);
  IRBuilder builder(&M);

  VariableScope *vs = builder.createVariableScope(nullptr);
  Variable *a = builder.createVariable(vs, "a", Type::createAnyType(), false);
  Variable *b = builder.createVariable(vs, "b", Type::createAnyType(), false);
  Variable *h = builder.createVariable(vs, "h", Type::createAnyType(), true);

  M.assignFixedSlotIndices(vs, /* numVisible */ 2);

  EXPECT_TRUE(vs->hasAssignedIndices());
  EXPECT_EQ(vs->getNumVisibleVariables(), 2u);
  EXPECT_TRUE(a->hasIndexInVariableList());
  EXPECT_TRUE(b->hasIndexInVariableList());
  EXPECT_TRUE(h->hasIndexInVariableList());
  EXPECT_EQ(a->getIndexInVariableList(), 0u);
  EXPECT_EQ(b->getIndexInVariableList(), 1u);
  EXPECT_EQ(h->getIndexInVariableList(), 2u);

  // Idempotent across subsequent assignIndexToVariables() calls.
  vs->assignIndexToVariables();
  M.assignIndexToVariables();
  EXPECT_EQ(vs->getNumVisibleVariables(), 2u);
  EXPECT_EQ(a->getIndexInVariableList(), 0u);
  EXPECT_EQ(b->getIndexInVariableList(), 1u);
  EXPECT_EQ(h->getIndexInVariableList(), 2u);
}

TEST(DirectInfraTest, AssignFixedSlotIndicesPreservesVariableScopesInvariant) {
  auto ctx = std::make_shared<Context>();
  Module M(ctx);
  IRBuilder builder(&M);

  // Create an unassigned IR VariableScope BEFORE the bridged VariableScope.
  VariableScope *vsIR = builder.createVariableScope(nullptr);
  Variable *irHidden =
      builder.createVariable(vsIR, "irH", Type::createAnyType(), true);
  Variable *irVisible =
      builder.createVariable(vsIR, "irV", Type::createAnyType(), false);

  VariableScope *vsBridge = builder.createVariableScope(nullptr);
  Variable *brVisible =
      builder.createVariable(vsBridge, "brV", Type::createAnyType(), false);
  Variable *brHidden =
      builder.createVariable(vsBridge, "brH", Type::createAnyType(), true);

  // Assigning fixed slots on the newer bridged scope must splice it to the
  // front of Module::variableScopes_ so Module::assignIndexToVariables() does
  // not break early before visiting vsIR.
  M.assignFixedSlotIndices(vsBridge, /* numVisible */ 1);
  EXPECT_TRUE(vsBridge->hasAssignedIndices());
  EXPECT_FALSE(vsIR->hasAssignedIndices());

  M.assignIndexToVariables();

  EXPECT_TRUE(vsBridge->hasAssignedIndices());
  EXPECT_EQ(vsBridge->getNumVisibleVariables(), 1u);
  ASSERT_TRUE(brVisible->hasIndexInVariableList());
  ASSERT_TRUE(brHidden->hasIndexInVariableList());
  EXPECT_EQ(brVisible->getIndexInVariableList(), 0u);
  EXPECT_EQ(brHidden->getIndexInVariableList(), 1u);

  ASSERT_TRUE(vsIR->hasAssignedIndices());
  EXPECT_EQ(vsIR->getNumVisibleVariables(), 1u);
  ASSERT_TRUE(irVisible->hasIndexInVariableList());
  ASSERT_TRUE(irHidden->hasIndexInVariableList());
  EXPECT_EQ(irVisible->getIndexInVariableList(), 0u);
  EXPECT_EQ(irHidden->getIndexInVariableList(), 1u);
}

TEST(DirectInfraTest, ModuleUnpinAndDestroyScopeIfUnused) {
  auto ctx = std::make_shared<Context>();
  Module M(ctx);
  IRBuilder builder(&M);

  VariableScope *pinnedScope = builder.createVariableScope(nullptr);
  pinnedScope->setPinned(true);
  EXPECT_TRUE(pinnedScope->isPinned());

  VariableScope *unpinnedScope = builder.createVariableScope(pinnedScope);
  EXPECT_FALSE(unpinnedScope->isPinned());
  ASSERT_EQ(M.getVariableScopes().size(), 2u);

  // Pinned scope survives resetForMoreCompilation(); unpinned is destroyed.
  M.resetForMoreCompilation();
  ASSERT_EQ(M.getVariableScopes().size(), 1u);
  EXPECT_EQ(&M.getVariableScopes().front(), pinnedScope);
  EXPECT_TRUE(pinnedScope->isPinned());

  // Unpinning destroys immediately when unused.
  M.unpinAndDestroyScopeIfUnused(pinnedScope);
  EXPECT_TRUE(M.getVariableScopes().empty());
}

TEST(DirectInfraTest, ModuleEraseFunctionFromAnyListAndBridgeCache) {
  auto ctx = std::make_shared<Context>();
  Module M(ctx);
  IRBuilder builder(&M);

  Function *fMain = builder.createFunction(
      "fMain", Function::DefinitionKind::ES5Function, true);
  Function *fCompiled = builder.createFunction(
      "fCompiled", Function::DefinitionKind::ES5Function, true);
  fCompiled->moveToCompiledFunctionList();
  EXPECT_FALSE(fMain->isInCompiledFunctions());
  EXPECT_TRUE(fCompiled->isInCompiledFunctions());
  ASSERT_EQ(M.getFunctionList().size(), 1u);
  ASSERT_EQ(M.getCompiledFunctionList().size(), 1u);

  M.eraseFunctionFromAnyList(fMain);
  EXPECT_TRUE(M.getFunctionList().empty());
  M.eraseFunctionFromAnyList(fCompiled);
  EXPECT_TRUE(M.getCompiledFunctionList().empty());

  // DirectBridgeCache lookup across ancestor chain + globalProps.
  sema::SemContext semCtx(*ctx);
  sema::FunctionInfo *fnInfo = semCtx.newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::None,
      /* parentFunction */ nullptr,
      /* parentScope */ nullptr,
      /* strict */ false,
      /* customDirectives */ {});
  sema::LexicalScope *outerLex = semCtx.newScope(fnInfo, nullptr);
  sema::LexicalScope *innerLex = semCtx.newScope(fnInfo, outerLex);
  sema::LexicalScope *foldedLex = semCtx.newScope(fnInfo, innerLex);
  Identifier xId = ctx->getIdentifier("x");
  Identifier yId = ctx->getIdentifier("y");
  Identifier gId = ctx->getIdentifier("g");
  sema::Decl *xDecl = semCtx.newDeclInScope(
      xId.getUnderlyingPointer(), sema::Decl::Kind::Let, outerLex);
  sema::Decl *innerXDecl = semCtx.newDeclInScope(
      xId.getUnderlyingPointer(), sema::Decl::Kind::Let, innerLex);
  sema::Decl *foldedDecl = semCtx.newDeclInScope(
      yId.getUnderlyingPointer(), sema::Decl::Kind::Let, foldedLex);
  sema::Decl *gDecl = semCtx.newGlobal(
      gId.getUnderlyingPointer(), sema::Decl::Kind::GlobalProperty);

  VariableScope *outerVS = builder.createVariableScope(nullptr);
  VariableScope *innerVS = builder.createVariableScope(outerVS);
  Variable *outerX =
      builder.createVariable(outerVS, xId, Type::createAnyType(), false);
  Variable *innerX =
      builder.createVariable(innerVS, xId, Type::createAnyType(), false);
  Variable *innerY =
      builder.createVariable(innerVS, yId, Type::createAnyType(), false);
  GlobalObjectProperty *gProp = builder.createGlobalObjectProperty(gId, true);

  int dummyTable = 0;
  outerVS->setBridgedFromDirect(&dummyTable, 1);
  innerVS->setBridgedFromDirect(&dummyTable, 2);
  EXPECT_TRUE(outerVS->isBridgedFromDirect());
  EXPECT_EQ(outerVS->getBridgeScopeTable(), &dummyTable);
  EXPECT_EQ(outerVS->getBridgeScopeID(), 1u);

  auto &cache = M.getOrCreateDirectBridgeCache();
  cache.bridgeScopes[{&dummyTable, 1}] = outerVS;
  cache.bridgeScopes[{&dummyTable, 2}] = innerVS;
  cache.declMaps[outerVS][xDecl] = outerX;
  cache.declMaps[innerVS][innerXDecl] = innerX;
  cache.declMaps[innerVS][foldedDecl] = innerY;
  cache.scopeMaps[outerVS].insert(outerLex);
  cache.scopeMaps[innerVS].insert(innerLex);
  cache.globalProps[gDecl] = gProp;

  EXPECT_EQ(M.lookupBridgedDecl(innerVS, innerXDecl), innerX);
  EXPECT_EQ(M.lookupBridgedDecl(innerVS, xDecl), outerX);
  EXPECT_EQ(M.lookupBridgedDecl(outerVS, xDecl), outerX);
  EXPECT_EQ(M.lookupBridgedDecl(nullptr, gDecl), gProp);
  EXPECT_EQ(M.lookupBridgedScope(innerVS, innerLex), innerVS);
  EXPECT_EQ(M.lookupBridgedScope(innerVS, outerLex), outerVS);
  // foldedLex is not in scopeMaps[innerVS], so lookupBridgedScope must fall
  // back to scanning declMaps[innerVS] and find innerVS via foldedDecl->scope.
  EXPECT_EQ(M.lookupBridgedScope(innerVS, foldedLex), innerVS);

  // Atomically erase innerVS from bridgeScopes, declMaps, and scopeMaps.
  cache.eraseBridgedScope(&dummyTable, 2, innerVS);
  EXPECT_EQ(cache.bridgeScopes.count({&dummyTable, 2}), 0u);
  EXPECT_EQ(cache.declMaps.count(innerVS), 0u);
  EXPECT_EQ(cache.scopeMaps.count(innerVS), 0u);
  EXPECT_EQ(M.lookupBridgedDecl(innerVS, innerXDecl), nullptr);
  EXPECT_EQ(M.lookupBridgedScope(innerVS, innerLex), nullptr);
  EXPECT_EQ(M.lookupBridgedScope(innerVS, foldedLex), nullptr);
  // outerVS entries remain intact and reachable via ancestor walk.
  EXPECT_EQ(cache.bridgeScopes.count({&dummyTable, 1}), 1u);
  EXPECT_EQ(M.lookupBridgedScope(innerVS, outerLex), outerVS);
  EXPECT_EQ(M.lookupBridgedDecl(innerVS, xDecl), outerX);
}

TEST(DirectInfraTest, ModuleEmplaceTemplateObjectSharedCounter) {
  auto ctx = std::make_shared<Context>();
  Module M(ctx);
  IRBuilder builder(&M);
  BytecodeModule bm;

  // DirectBCGen allocates template object ID 0 for site0 and reuses it on
  // repeated emission of the same syntactic site (e.g., finally blocks).
  const char *site0 = "site0";
  const char *site1 = "site1";
  const char *irSiteA = "irSiteA";
  const char *irSiteB = "irSiteB";
  const char *irSiteLocal = "irSiteLocal";
  EXPECT_EQ(bm.getOrCreateDirectTemplateObjectID(site0), 0u);
  EXPECT_EQ(bm.getOrCreateDirectTemplateObjectID(site0), 0u);
  EXPECT_EQ(bm.nextTemplateObjectIDMut(), 1u);

  LiteralString *litA = builder.getLiteralString("a");
  LiteralString *litB = builder.getLiteralString("b");

  {
    ScopedTemplateObjectIDCounter guard(M, bm);

    // First IR template site must receive ID 1 (no collision with Direct 0),
    // even though templateObjects_ deque index is 0.
    auto resA1 =
        M.emplaceTemplateObject(SMLoc::getFromPointer(irSiteA), {litA});
    EXPECT_EQ(resA1.second, 1u);
    ASSERT_EQ(resA1.first.size(), 1u);
    EXPECT_EQ(resA1.first[0], litA);
    EXPECT_EQ(bm.nextTemplateObjectIDMut(), 2u);

    // Same IR syntactic site reuses ID 1 and returns the stored raw strings
    // via dequeIdx 0 (not out-of-bounds id 1) without advancing the counter.
    auto resA2 =
        M.emplaceTemplateObject(SMLoc::getFromPointer(irSiteA), {litA});
    EXPECT_EQ(resA2.second, 1u);
    ASSERT_EQ(resA2.first.size(), 1u);
    EXPECT_EQ(resA2.first[0], litA);
    EXPECT_EQ(bm.nextTemplateObjectIDMut(), 2u);

    // Distinct syntactic site gets ID 2 even with identical raw strings.
    auto resB = M.emplaceTemplateObject(SMLoc::getFromPointer(irSiteB), {litA});
    EXPECT_EQ(resB.second, 2u);
    EXPECT_EQ(bm.nextTemplateObjectIDMut(), 3u);

    // Next Direct site continues monotonically at ID 3.
    EXPECT_EQ(bm.getOrCreateDirectTemplateObjectID(site1), 3u);
    EXPECT_EQ(bm.nextTemplateObjectIDMut(), 4u);
  }

  // After guard exits, M allocates from its own local counter again.
  auto resLocal =
      M.emplaceTemplateObject(SMLoc::getFromPointer(irSiteLocal), {litB});
  EXPECT_EQ(resLocal.second, 0u);
  ASSERT_EQ(resLocal.first.size(), 1u);
  EXPECT_EQ(resLocal.first[0], litB);
  EXPECT_EQ(bm.nextTemplateObjectIDMut(), 4u);
}

TEST(DirectInfraTest, BytecodeModuleMergeFunctionSources) {
  BytecodeModule bm;

  // Unsorted initial merge produces ascending funcID order.
  std::vector<std::pair<uint32_t, uint32_t>> batch1{{5, 50}, {1, 10}, {3, 30}};
  bm.mergeFunctionSources(batch1);
  const std::vector<std::pair<uint32_t, uint32_t>> expected1{
      {1, 10}, {3, 30}, {5, 50}};
  EXPECT_EQ(bm.getFunctionSourceTable().vec(), expected1);

  // Subsequent merge replaces prior entries, deduplicates duplicates within
  // the incoming batch, and preserves strict ascending order.
  std::vector<std::pair<uint32_t, uint32_t>> batch2{
      {3, 300}, {2, 20}, {6, 60}, {2, 200}};
  bm.mergeFunctionSources(batch2);
  const std::vector<std::pair<uint32_t, uint32_t>> expected2{
      {1, 10}, {2, 200}, {3, 300}, {5, 50}, {6, 60}};
  EXPECT_EQ(bm.getFunctionSourceTable().vec(), expected2);
}

TEST(DirectInfraTest, BytecodeModuleTruncateFunctions) {
  BytecodeModule bm;
  for (uint32_t i = 0; i < 4; ++i) {
    bm.addFunction();
    bm.setFunction(i, makeDummyBytecodeFunction(i + 10));
  }
  ASSERT_EQ(bm.getNumFunctions(), 4u);

  // Truncates cleanly past completed non-null child functions.
  bm.truncateFunctions(2);
  ASSERT_EQ(bm.getNumFunctions(), 2u);
  EXPECT_EQ(bm.getFunction(0).getHeader().getFunctionName(), 10u);
  EXPECT_EQ(bm.getFunction(1).getHeader().getFunctionName(), 11u);
}

TEST(DirectInfraTest, BytecodeModuleLiteralBufferAppendHelpers) {
  BytecodeModule bm;
  EXPECT_FALSE(bm.isDirectMode());
  bm.setDirectMode(true);
  EXPECT_TRUE(bm.isDirectMode());

  // 1. Array literal buffer with all element kinds + a >15-element run.
  std::vector<DirectLiteralElem> arrElems{
      DirectLiteralElem::makeNull(),
      DirectLiteralElem::makeTrue(),
      DirectLiteralElem::makeFalse(),
      DirectLiteralElem::makeUndefined(),
      DirectLiteralElem::makeInteger(42),
      DirectLiteralElem::makeNumber(-0.0),
      DirectLiteralElem::makeNumber(3.5),
      DirectLiteralElem::makeString(5),
      DirectLiteralElem::makeString(70000),
  };
  for (int32_t i = 0; i < 20; ++i) {
    arrElems.push_back(DirectLiteralElem::makeInteger(100 + i));
  }

  uint32_t arrOffset = bm.appendArrayLiteralBuffer(arrElems);
  EXPECT_EQ(arrOffset, 0u);

  // objShapeTable_[0] must be initialized to {0, 0}.
  ASSERT_EQ(bm.getObjectShapeTableSize(), 1u);
  EXPECT_EQ(bm.getObjectShapeTable()[0].keyBufferOffset, 0u);
  EXPECT_EQ(bm.getObjectShapeTable()[0].numProps, 0u);

  LiteralCollectorVisitor arrVisitor;
  size_t arrBytes = SerializedLiteralParser::parseValueBuffer(
      bm.getLiteralValueBuffer().slice(arrOffset), arrElems.size(), arrVisitor);
  EXPECT_EQ(arrBytes, bm.getLiteralValueBufferSize());
  ASSERT_EQ(arrVisitor.items.size(), arrElems.size());
  EXPECT_EQ(arrVisitor.items[0].kind, DecodedLiteral::Kind::Null);
  EXPECT_EQ(arrVisitor.items[1].kind, DecodedLiteral::Kind::Bool);
  EXPECT_TRUE(arrVisitor.items[1].boolVal);
  EXPECT_EQ(arrVisitor.items[2].kind, DecodedLiteral::Kind::Bool);
  EXPECT_FALSE(arrVisitor.items[2].boolVal);
  EXPECT_EQ(arrVisitor.items[3].kind, DecodedLiteral::Kind::Undefined);
  EXPECT_EQ(arrVisitor.items[4].kind, DecodedLiteral::Kind::Number);
  EXPECT_EQ(arrVisitor.items[4].numVal, 42.0);
  EXPECT_EQ(arrVisitor.items[5].kind, DecodedLiteral::Kind::Number);
  EXPECT_EQ(arrVisitor.items[5].numVal, 0.0);
  EXPECT_TRUE(std::signbit(arrVisitor.items[5].numVal));
  EXPECT_EQ(arrVisitor.items[6].kind, DecodedLiteral::Kind::Number);
  EXPECT_EQ(arrVisitor.items[6].numVal, 3.5);
  EXPECT_EQ(arrVisitor.items[7].kind, DecodedLiteral::Kind::StringID);
  EXPECT_EQ(arrVisitor.items[7].strID, 5u);
  EXPECT_EQ(arrVisitor.items[8].kind, DecodedLiteral::Kind::StringID);
  EXPECT_EQ(arrVisitor.items[8].strID, 70000u);
  for (int32_t i = 0; i < 20; ++i) {
    EXPECT_EQ(arrVisitor.items[9 + i].kind, DecodedLiteral::Kind::Number);
    EXPECT_EQ(arrVisitor.items[9 + i].numVal, static_cast<double>(100 + i));
  }

  // 2. Object literal buffer (keys + values + shape table entry).
  std::vector<DirectLiteralElem> objKeys{
      DirectLiteralElem::makeString(7),
      DirectLiteralElem::makeString(80000),
      DirectLiteralElem::makeInteger(0),
  };
  std::vector<DirectLiteralElem> objVals{
      DirectLiteralElem::makeInteger(123),
      DirectLiteralElem::makeTrue(),
      DirectLiteralElem::makeString(9),
  };
  auto [shapeIdx, valOff] = bm.appendObjectLiteralBuffer(objKeys, objVals);
  EXPECT_EQ(shapeIdx, 1u);
  EXPECT_EQ(valOff, arrBytes);
  ASSERT_EQ(bm.getObjectShapeTableSize(), 2u);
  EXPECT_EQ(bm.getObjectShapeTable()[0].keyBufferOffset, 0u);
  EXPECT_EQ(bm.getObjectShapeTable()[0].numProps, 0u);
  EXPECT_EQ(bm.getObjectShapeTable()[1].keyBufferOffset, 0u);
  EXPECT_EQ(bm.getObjectShapeTable()[1].numProps, 3u);

  LiteralCollectorVisitor keyVisitor;
  size_t keyBytes = SerializedLiteralParser::parseKeyBuffer(
      bm.getObjectKeyBuffer().slice(
          bm.getObjectShapeTable()[shapeIdx].keyBufferOffset),
      objKeys.size(),
      keyVisitor);
  EXPECT_EQ(keyBytes, bm.getObjectKeyBufferSize());
  ASSERT_EQ(keyVisitor.items.size(), 3u);
  EXPECT_EQ(keyVisitor.items[0].kind, DecodedLiteral::Kind::StringID);
  EXPECT_EQ(keyVisitor.items[0].strID, 7u);
  EXPECT_EQ(keyVisitor.items[1].kind, DecodedLiteral::Kind::StringID);
  EXPECT_EQ(keyVisitor.items[1].strID, 80000u);
  EXPECT_EQ(keyVisitor.items[2].kind, DecodedLiteral::Kind::Number);
  EXPECT_EQ(keyVisitor.items[2].numVal, 0.0);

  LiteralCollectorVisitor valVisitor;
  SerializedLiteralParser::parseValueBuffer(
      bm.getLiteralValueBuffer().slice(valOff), objVals.size(), valVisitor);
  ASSERT_EQ(valVisitor.items.size(), 3u);
  EXPECT_EQ(valVisitor.items[0].kind, DecodedLiteral::Kind::Number);
  EXPECT_EQ(valVisitor.items[0].numVal, 123.0);
  EXPECT_EQ(valVisitor.items[1].kind, DecodedLiteral::Kind::Bool);
  EXPECT_TRUE(valVisitor.items[1].boolVal);
  EXPECT_EQ(valVisitor.items[2].kind, DecodedLiteral::Kind::StringID);
  EXPECT_EQ(valVisitor.items[2].strID, 9u);

  // 3. addEmptyObjectShape appends {0, 0} while size <= UINT16_MAX, else 0.
  uint32_t emptyShapeIdx = bm.addEmptyObjectShape();
  EXPECT_EQ(emptyShapeIdx, 2u);
  ASSERT_EQ(bm.getObjectShapeTableSize(), 3u);
  EXPECT_EQ(bm.getObjectShapeTable()[2].keyBufferOffset, 0u);
  EXPECT_EQ(bm.getObjectShapeTable()[2].numProps, 0u);

  // Verify cap at UINT16_MAX returns SHAPE_TABLE_CACHING_DISABLED (0).
  BytecodeModule fullShapesBm;
  std::vector<ShapeTableEntry> maxShapes(UINT16_MAX, ShapeTableEntry{0, 0});
  fullShapesBm.initializeSerializedLiterals({}, {}, std::move(maxShapes));
  EXPECT_EQ(fullShapesBm.addEmptyObjectShape(), UINT16_MAX);
  EXPECT_EQ(fullShapesBm.getObjectShapeTableSize(), UINT16_MAX + 1u);
  EXPECT_EQ(fullShapesBm.addEmptyObjectShape(), 0u);
  EXPECT_EQ(fullShapesBm.getObjectShapeTableSize(), UINT16_MAX + 1u);

  // Verify BytecodeGenerationOptions::preserveStringIDs defaults to false.
  EXPECT_FALSE(BytecodeGenerationOptions::defaults().preserveStringIDs);
}

TEST(DirectInfraTest, DebugScopingInfoDirectScopeIDKeyDistinction) {
  // Identical (envLocation, lexicalScopeIdx) with distinct directScopeIDs
  // must produce distinct MapKeyTy keys and distinct DebugInfo table indices.
  DebugScopingInfo regDefault = DebugScopingInfo::forRegister(3, 1);
  DebugScopingInfo regScope1 = DebugScopingInfo::forRegister(3, 1, 1);
  DebugScopingInfo regScope2 = DebugScopingInfo::forRegister(3, 1, 2);
  DebugScopingInfo regScope1Dup = DebugScopingInfo::forRegister(3, 1, 1);

  EXPECT_EQ(regDefault.getDirectScopeID(), 0u);
  EXPECT_EQ(regScope1.getDirectScopeID(), 1u);
  EXPECT_EQ(regScope2.getDirectScopeID(), 2u);
  EXPECT_NE(regDefault.asKey(), regScope1.asKey());
  EXPECT_NE(regScope1.asKey(), regScope2.asKey());
  EXPECT_EQ(regScope1.asKey(), regScope1Dup.asKey());

  DebugScopingInfo spillScope1 = DebugScopingInfo::forSpilledSlot(2, 4, 1);
  DebugScopingInfo spillScope2 = DebugScopingInfo::forSpilledSlot(2, 4, 2);
  EXPECT_EQ(spillScope1.getDirectScopeID(), 1u);
  EXPECT_EQ(spillScope2.getDirectScopeID(), 2u);
  EXPECT_NE(spillScope1.asKey(), spillScope2.asKey());

  DebugInfo debugInfo;
  DebugInfoGenerator gen(debugInfo);
  uint32_t idx0 = gen.addScopingInfo(regDefault);
  uint32_t idx1 = gen.addScopingInfo(regScope1);
  uint32_t idx2 = gen.addScopingInfo(regScope2);
  uint32_t idx1Dup = gen.addScopingInfo(regScope1Dup);
  uint32_t idxSpill1 = gen.addScopingInfo(spillScope1);
  uint32_t idxSpill2 = gen.addScopingInfo(spillScope2);

  EXPECT_EQ(idx0, 1u);
  EXPECT_EQ(idx1, 2u);
  EXPECT_EQ(idx2, 3u);
  EXPECT_EQ(idx1Dup, idx1);
  EXPECT_EQ(idxSpill1, 4u);
  EXPECT_EQ(idxSpill2, 5u);

  EXPECT_EQ(debugInfo.getScopingInfoAt(idx0).getDirectScopeID(), 0u);
  EXPECT_EQ(debugInfo.getScopingInfoAt(idx1).getDirectScopeID(), 1u);
  EXPECT_EQ(debugInfo.getScopingInfoAt(idx2).getDirectScopeID(), 2u);
  EXPECT_EQ(debugInfo.getScopingInfoAt(idxSpill1).getDirectScopeID(), 1u);
  EXPECT_EQ(debugInfo.getScopingInfoAt(idxSpill2).getDirectScopeID(), 2u);
}

TEST(DirectInfraTest, SemContextDirectScopeTableTeardownErasesBridgeCache) {
  auto ctx = std::make_shared<Context>();
  auto fallbackMod = std::make_shared<Module>(ctx);
  IRBuilder builder(fallbackMod.get());

  // Keep fallbackMod alive across SemContext destruction so we can verify
  // ~DirectScopeTable() cleaned up every cache entry and VariableScope without
  // ASan UAF or leaks.
  const void *rawTablePtr = nullptr;
  VariableScope *parentVS = nullptr;
  VariableScope *childVS = nullptr;

  {
    auto semCtx = std::make_shared<sema::SemContext>(*ctx);
    sema::FunctionInfo *fnInfo = semCtx->newFunction(
        sema::FuncIsArrow::No,
        sema::FunctionInfo::ConstructorKind::None,
        /* parentFunction */ nullptr,
        /* parentScope */ nullptr,
        /* strict */ false,
        /* customDirectives */ {});
    sema::LexicalScope *outerLex = semCtx->newScope(fnInfo, nullptr);
    sema::LexicalScope *innerLex = semCtx->newScope(fnInfo, outerLex);
    Identifier xId = ctx->getIdentifier("x");
    Identifier yId = ctx->getIdentifier("y");
    sema::Decl *xDecl = semCtx->newDeclInScope(
        xId.getUnderlyingPointer(), sema::Decl::Kind::Let, outerLex);
    sema::Decl *yDecl = semCtx->newDeclInScope(
        yId.getUnderlyingPointer(), sema::Decl::Kind::Let, innerLex);

    auto table = std::make_shared<DirectScopeTable>();
    rawTablePtr = table.get();
    table->fallbackModule = fallbackMod;

    // Create bridged parent and child VariableScopes in creation order.
    parentVS = builder.createVariableScope(nullptr);
    parentVS->setPinned(true);
    parentVS->setBridgedFromDirect(table.get(), 1);
    Variable *vX =
        builder.createVariable(parentVS, xId, Type::createAnyType(), false);

    childVS = builder.createVariableScope(parentVS);
    childVS->setPinned(true);
    childVS->setBridgedFromDirect(table.get(), 2);
    Variable *vY =
        builder.createVariable(childVS, yId, Type::createAnyType(), false);

    auto &cache = fallbackMod->getOrCreateDirectBridgeCache();
    cache.bridgeScopes[{table.get(), 1}] = parentVS;
    cache.bridgeScopes[{table.get(), 2}] = childVS;
    cache.declMaps[parentVS][xDecl] = vX;
    cache.declMaps[childVS][yDecl] = vY;
    cache.scopeMaps[parentVS].insert(outerLex);
    cache.scopeMaps[childVS].insert(innerLex);

    table->ownedBridgeScopes.push_back(
        {fallbackMod.get(), table.get(), 1, parentVS});
    table->ownedBridgeScopes.push_back(
        {fallbackMod.get(), table.get(), 2, childVS});

    // Hand sole ownership of DirectScopeTable to SemContext.
    semCtx->setDirectScopeTable(std::move(table));
    ASSERT_EQ(fallbackMod->getVariableScopes().size(), 2u);
    ASSERT_EQ(cache.bridgeScopes.size(), 2u);
    ASSERT_EQ(cache.declMaps.size(), 2u);
    ASSERT_EQ(cache.scopeMaps.size(), 2u);

    // Pinned scopes survive resetForMoreCompilation() while SemContext lives.
    fallbackMod->resetForMoreCompilation();
    ASSERT_EQ(fallbackMod->getVariableScopes().size(), 2u);
  }

  // After SemContext destruction, ~DirectScopeTable() must have run BEFORE
  // SemContext's decl/scope arenas tore down, erasing bridgeScopes, declMaps,
  // and scopeMaps and unpinning/destroying childVS then parentVS in strict
  // reverse order.
  const DirectBridgeCache *cache = fallbackMod->getDirectBridgeCache();
  ASSERT_NE(cache, nullptr);
  EXPECT_EQ(cache->bridgeScopes.count({rawTablePtr, 1}), 0u);
  EXPECT_EQ(cache->bridgeScopes.count({rawTablePtr, 2}), 0u);
  EXPECT_TRUE(cache->bridgeScopes.empty());
  EXPECT_EQ(cache->declMaps.count(parentVS), 0u);
  EXPECT_EQ(cache->declMaps.count(childVS), 0u);
  EXPECT_TRUE(cache->declMaps.empty());
  EXPECT_EQ(cache->scopeMaps.count(parentVS), 0u);
  EXPECT_EQ(cache->scopeMaps.count(childVS), 0u);
  EXPECT_TRUE(cache->scopeMaps.empty());
  EXPECT_TRUE(fallbackMod->getVariableScopes().empty());
}

TEST(DirectInfraTest, BytecodeFunctionDirectMetaAndVariableInspection) {
  auto ctx = std::make_shared<Context>();
  ctx->setLazyCompilation(true);
  auto semCtx = std::make_shared<sema::SemContext>(*ctx);
  sema::FunctionInfo *fnInfo = semCtx->newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::None,
      /* parentFunction */ nullptr,
      /* parentScope */ nullptr,
      /* strict */ false,
      /* customDirectives */ {});
  sema::LexicalScope *rootLex = semCtx->newScope(fnInfo, nullptr);
  sema::LexicalScope *loopLex = semCtx->newScope(fnInfo, rootLex);

  Identifier aId = ctx->getIdentifier("a");
  Identifier iId = ctx->getIdentifier("i");
  sema::Decl *aDecl = semCtx->newDeclInScope(
      aId.getUnderlyingPointer(), sema::Decl::Kind::Let, rootLex);
  sema::Decl *iDecl = semCtx->newDeclInScope(
      iId.getUnderlyingPointer(), sema::Decl::Kind::Let, loopLex);

  auto table = std::make_shared<DirectScopeTable>();
  // Scope 1: root env (envDepth = 1), holds `a` at slot 0.
  DirectScopeTable::ScopeEntry rootEntry;
  rootEntry.id = 1;
  rootEntry.parentID = kInvalidDirectScopeID;
  rootEntry.parentTable = nullptr;
  rootEntry.envDepth = 1;
  rootEntry.numVisibleSlots = 1;
  rootEntry.envSize = 1;
  rootEntry.slotDecls.push_back(aDecl);
  table->scopes.push_back(rootEntry);
  table->declSlots[{1, aDecl}] = 0;

  // Scope 2: `for (let)` outer env (envDepth = 2), holds `i` at slot 0.
  DirectScopeTable::ScopeEntry loopOuterEntry;
  loopOuterEntry.id = 2;
  loopOuterEntry.parentID = 1;
  loopOuterEntry.parentTable = table.get();
  loopOuterEntry.envDepth = 2;
  loopOuterEntry.numVisibleSlots = 1;
  loopOuterEntry.envSize = 1;
  loopOuterEntry.slotDecls.push_back(iDecl);
  table->scopes.push_back(loopOuterEntry);
  table->declSlots[{2, iDecl}] = 0;

  // Scope 3: `for (let)` body env (envDepth = 3), holds `i` at slot 1.
  DirectScopeTable::ScopeEntry loopBodyEntry;
  loopBodyEntry.id = 3;
  loopBodyEntry.parentID = 2;
  loopBodyEntry.parentTable = table.get();
  loopBodyEntry.envDepth = 3;
  loopBodyEntry.numVisibleSlots = 2;
  loopBodyEntry.envSize = 2;
  loopBodyEntry.slotDecls.push_back(nullptr);
  loopBodyEntry.slotDecls.push_back(iDecl);
  table->scopes.push_back(loopBodyEntry);
  table->declSlots[{3, iDecl}] = 1;

  semCtx->setDirectScopeTable(table);

  auto bm = std::make_unique<BytecodeModule>();
  bm->setDirectMode(true);
  bm->addFunction();
  bm->addFunction();

  auto compiledFn = makeDummyBytecodeFunction(0);
  auto compiledMeta = std::make_unique<DirectFunctionMeta>();
  compiledMeta->kind = DirectFunctionMeta::Kind::CompiledEval;
  compiledMeta->semInfo = fnInfo;
  compiledFn->setDirectMeta(std::move(compiledMeta));
  EXPECT_FALSE(compiledFn->isLazy());
  bm->setFunction(0, std::move(compiledFn));

  auto lazyFn = makeDummyBytecodeFunction(0);
  auto lazyMeta = std::make_unique<DirectFunctionMeta>();
  lazyMeta->kind = DirectFunctionMeta::Kind::Lazy;
  lazyMeta->semInfo = fnInfo;
  lazyFn->setDirectMeta(std::move(lazyMeta));
  EXPECT_TRUE(lazyFn->isLazy());
  bm->setFunction(1, std::move(lazyFn));

  // Verify allowPersistent() returns false when M == nullptr but astContext is
  // lazy.
  auto provider = BCProviderFromSrc::createFromBytecodeModule(
      std::move(bm),
      BCProviderFromSrc::CompilationData{
          BytecodeGenerationOptions::defaults(),
          /* M */ nullptr,
          semCtx,
          ctx});
  EXPECT_FALSE(provider->allowPersistent());

  // Lexical scope 1 (loopLex) has 1 var (`i`), parent scope 0 (rootLex) has 1
  // var (`a`).
  auto counts = hbc::getVariableCounts(provider.get(), 0, 1, 2);
  ASSERT_EQ(counts.size(), 2u);
  EXPECT_EQ(counts[0], 1u);
  EXPECT_EQ(counts[1], 1u);

  // Same lexicalScopeIdx (1) with directScopeID=2 vs directScopeID=3 must
  // resolve `i` to distinct physical slots (0 vs 1) and `a` to distinct
  // envDepth hops (1 vs 2).
  auto iOuter = hbc::getVariableInfoAtDepth(provider.get(), 0, 0, 0, 1, 2);
  EXPECT_EQ(iOuter.name, "i");
  EXPECT_EQ(iOuter.envDepth, 0u);
  EXPECT_EQ(iOuter.slotInEnv, 0u);

  auto aFromOuter = hbc::getVariableInfoAtDepth(provider.get(), 0, 1, 0, 1, 2);
  EXPECT_EQ(aFromOuter.name, "a");
  EXPECT_EQ(aFromOuter.envDepth, 1u);
  EXPECT_EQ(aFromOuter.slotInEnv, 0u);

  auto iBody = hbc::getVariableInfoAtDepth(provider.get(), 0, 0, 0, 1, 3);
  EXPECT_EQ(iBody.name, "i");
  EXPECT_EQ(iBody.envDepth, 0u);
  EXPECT_EQ(iBody.slotInEnv, 1u);

  auto aFromBody = hbc::getVariableInfoAtDepth(provider.get(), 0, 1, 0, 1, 3);
  EXPECT_EQ(aFromBody.name, "a");
  EXPECT_EQ(aFromBody.envDepth, 2u);
  EXPECT_EQ(aFromBody.slotInEnv, 0u);
}

TEST(DirectInfraTest, GetVariableInfoAtDepthIRBridgedToDirectScopeTable) {
  auto ctx = std::make_shared<Context>();
  auto M = std::make_shared<Module>(ctx);
  IRBuilder builder(M.get());

  // Outer Direct SemContext owns root DirectScopeTable (grandparent scope 1).
  auto parentSemCtx = std::make_shared<sema::SemContext>(*ctx);
  sema::FunctionInfo *directFnInfo = parentSemCtx->newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::None,
      /* parentFunction */ nullptr,
      /* parentScope */ nullptr,
      /* strict */ false,
      /* customDirectives */ {});
  sema::LexicalScope *rootLex = parentSemCtx->newScope(directFnInfo, nullptr);
  sema::LexicalScope *midLex = parentSemCtx->newScope(directFnInfo, rootLex);
  sema::LexicalScope *bridgedLex = parentSemCtx->newScope(directFnInfo, midLex);

  Identifier gpId = ctx->getIdentifier("gp");
  Identifier midId = ctx->getIdentifier("mid");
  Identifier brId = ctx->getIdentifier("br");
  Identifier irAId = ctx->getIdentifier("irA");
  Identifier irBId = ctx->getIdentifier("irB");

  sema::Decl *gpDecl = parentSemCtx->newDeclInScope(
      gpId.getUnderlyingPointer(), sema::Decl::Kind::Let, rootLex);
  sema::Decl *midDecl = parentSemCtx->newDeclInScope(
      midId.getUnderlyingPointer(), sema::Decl::Kind::Let, midLex);
  sema::Decl *brDecl = parentSemCtx->newDeclInScope(
      brId.getUnderlyingPointer(), sema::Decl::Kind::Let, bridgedLex);

  // Root DirectScopeTable holds scope 1 (`gp` at slot 2).
  auto rootTable = std::make_shared<DirectScopeTable>();
  DirectScopeTable::ScopeEntry rootEntry;
  rootEntry.id = 1;
  rootEntry.parentID = kInvalidDirectScopeID;
  rootEntry.parentTable = nullptr;
  rootEntry.envDepth = 1;
  rootEntry.numVisibleSlots = 3;
  rootEntry.envSize = 3;
  rootEntry.slotDecls.assign({nullptr, nullptr, gpDecl});
  rootTable->scopes.push_back(rootEntry);
  rootTable->declSlots[{1, gpDecl}] = 2;
  parentSemCtx->setDirectScopeTable(rootTable);

  // Child SemContext for an IR function whose VariableScope chain crosses into
  // a bridged Direct VariableScope with parentScope == nullptr, requiring the
  // lookup to continue through DirectScopeTable ancestor entries (both
  // intra-table to scope 1 `mid` and cross-table to rootTable scope 1 `gp`).
  auto semCtx =
      std::make_shared<sema::SemContext>(*ctx, parentSemCtx, bridgedLex);
  sema::FunctionInfo *irFnInfo = semCtx->newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::None,
      /* parentFunction */ directFnInfo,
      /* parentScope */ bridgedLex,
      /* strict */ false,
      /* customDirectives */ {});
  sema::LexicalScope *irLex = semCtx->newScope(irFnInfo, bridgedLex);
  sema::Decl *irADecl = semCtx->newDeclInScope(
      irAId.getUnderlyingPointer(), sema::Decl::Kind::Let, irLex);
  sema::Decl *irBDecl = semCtx->newDeclInScope(
      irBId.getUnderlyingPointer(), sema::Decl::Kind::Let, irLex);

  auto childTable = std::make_shared<DirectScopeTable>();
  // Scope 1 in childTable: `mid` at slot 1, parent links cross-table to
  // rootTable scope 1 (`gp`).
  DirectScopeTable::ScopeEntry midEntry;
  midEntry.id = 1;
  midEntry.parentID = 1;
  midEntry.parentTable = rootTable.get();
  midEntry.envDepth = 2;
  midEntry.numVisibleSlots = 2;
  midEntry.envSize = 2;
  midEntry.slotDecls.assign({nullptr, midDecl});
  childTable->scopes.push_back(midEntry);
  childTable->declSlots[{1, midDecl}] = 1;

  // Scope 2 in childTable: `br` at slot 3, parent links intra-table to
  // childTable scope 1 (`mid`).
  DirectScopeTable::ScopeEntry bridgedEntry;
  bridgedEntry.id = 2;
  bridgedEntry.parentID = 1;
  bridgedEntry.parentTable = childTable.get();
  bridgedEntry.envDepth = 3;
  bridgedEntry.numVisibleSlots = 4;
  bridgedEntry.envSize = 4;
  bridgedEntry.slotDecls.assign({nullptr, nullptr, nullptr, brDecl});
  childTable->scopes.push_back(bridgedEntry);
  childTable->declSlots[{2, brDecl}] = 3;
  semCtx->setDirectScopeTable(childTable);

  // Bridged Direct VariableScope terminates the IR VariableScope parent chain
  // (parentScope == nullptr).
  VariableScope *bridgedVS = builder.createVariableScope(nullptr);
  bridgedVS->setBridgedFromDirect(childTable.get(), 2);

  // IR VariableScope whose parent is the bridged Direct VariableScope.
  VariableScope *irVS = builder.createVariableScope(bridgedVS);
  Variable *irVarA =
      builder.createVariable(irVS, irAId, Type::createAnyType(), false);
  Variable *irVarB =
      builder.createVariable(irVS, irBId, Type::createAnyType(), false);
  M->assignIndexToVariables();

  irLex->customData = irVS;
  irADecl->customData = irVarA;
  irBDecl->customData = irVarB;

  Function *irFunc = builder.createFunction(
      "irChild", Function::DefinitionKind::ES5Function, true);
  BasicBlock *bb = builder.createBasicBlock(irFunc);
  builder.setInsertionBlock(bb);
  builder.createEvalCompilationDataInst(
      EvalCompilationData{irFnInfo},
      /* capturedThis */ nullptr,
      /* capturedNewTarget */ nullptr,
      /* capturedArguments */ nullptr,
      /* homeObject */ nullptr,
      /* classCtxConstructor */ nullptr,
      /* classCtxInitFuncVar */ nullptr,
      {irVS});
  irFunc->moveToCompiledFunctionList();

  auto bm = std::make_unique<BytecodeModule>();
  bm->addFunction();
  auto irBcFunc = makeDummyBytecodeFunction(0);
  irBcFunc->setFunctionIR(irFunc);
  bm->setFunction(0, std::move(irBcFunc));

  auto provider = BCProviderFromSrc::createFromBytecodeModule(
      std::move(bm),
      BCProviderFromSrc::CompilationData{
          BytecodeGenerationOptions::defaults(), M, semCtx, ctx});

  // Lexical chain: irLex (2 vars) -> bridgedLex (1) -> midLex (1) -> rootLex
  // (1).
  auto counts = hbc::getVariableCounts(provider.get(), 0, 0, 0);
  const std::vector<uint32_t> expectedCounts{2u, 1u, 1u, 1u};
  EXPECT_EQ(counts, expectedCounts);

  // Depth 0: IR-native VariableScope (`irA` slot 0, `irB` slot 1).
  auto infoIrB = hbc::getVariableInfoAtDepth(provider.get(), 0, 0, 1, 0, 0);
  EXPECT_EQ(infoIrB.name, "irB");
  EXPECT_EQ(infoIrB.envDepth, 0u);
  EXPECT_EQ(infoIrB.slotInEnv, 1u);

  // Depth 1: crosses into bridged Direct VariableScope (childTable scope 2).
  auto infoBr = hbc::getVariableInfoAtDepth(provider.get(), 0, 1, 0, 0, 0);
  EXPECT_EQ(infoBr.name, "br");
  EXPECT_EQ(infoBr.envDepth, 1u);
  EXPECT_EQ(infoBr.slotInEnv, 3u);

  // Depth 2: continues across !curVS->getParentScope() into childTable scope 1.
  auto infoMid = hbc::getVariableInfoAtDepth(provider.get(), 0, 2, 0, 0, 0);
  EXPECT_EQ(infoMid.name, "mid");
  EXPECT_EQ(infoMid.envDepth, 2u);
  EXPECT_EQ(infoMid.slotInEnv, 1u);

  // Depth 3: continues cross-table into rootTable scope 1.
  auto infoGp = hbc::getVariableInfoAtDepth(provider.get(), 0, 3, 0, 0, 0);
  EXPECT_EQ(infoGp.name, "gp");
  EXPECT_EQ(infoGp.envDepth, 3u);
  EXPECT_EQ(infoGp.slotInEnv, 2u);
}

TEST(DirectInfraTest, DirectLazyCompilationAndBreakpointResolution) {
  const std::string src =
      "function outerFn(x) {\n"
      "  var captured = x + 1;\n"
      "  function lazyChild(a) {\n"
      "    var padding = "
      "'make this function body definitely exceed threshold';\n"
      "    let b = a + captured;\n"
      "    return b + padding.length;\n"
      "  }\n"
      "  return lazyChild;\n"
      "}\n";

  auto ctx = std::make_shared<Context>();
  ctx->setLazyCompilation(true);
  ctx->setPreemptiveFileCompilationThreshold(0);
  ctx->setPreemptiveFunctionCompilationThreshold(1);
  ctx->setDebugInfoSetting(DebugInfoSetting::ALL);

  int fileBufId = ctx->getSourceErrorManager().addNewSourceBuffer(
      llvh::MemoryBuffer::getMemBufferCopy(src, "lazy_direct.js"));

  auto preParser = parser::JSParser::preParseBuffer(*ctx, fileBufId);
  ASSERT_NE(preParser, nullptr);
  preParser->registerMagicURLs();

  parser::JSParser jsParser(*ctx, fileBufId, parser::LazyParse);
  auto parsed = jsParser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto semCtx = std::make_shared<sema::SemContext>(*ctx);
  parsed = llvh::cast_or_null<ESTree::ProgramNode>(
      hermes::transformASTForCompilation(*ctx, /* typed */ false, *parsed));
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(hermes::sema::resolveAST(*ctx, *semCtx, *parsed));

  auto *program = parsed.getValue();
  BytecodeGenerationOptions opts = BytecodeGenerationOptions::defaults();
  FileAndSourceMapIdCache debugIdCache{};
  auto bm = generateBytecodeModuleDirect(
      ctx, *semCtx, program, "global", opts, debugIdCache);
  ASSERT_NE(bm, nullptr);

  auto provider = BCProviderFromSrc::createFromBytecodeModule(
      std::move(bm),
      BCProviderFromSrc::CompilationData{
          opts, nullptr, semCtx, ctx, program->getSourceRange()});
  provider->getFileAndSourceMapIdCache() = std::move(debugIdCache);

  BytecodeModule *mod = provider->getBytecodeModule();
  // Find the lazy outerFn stub (funcID 1) and verify it is a Direct lazy stub.
  uint32_t outerID = UINT32_MAX;
  for (uint32_t i = 1; i < mod->getNumFunctions(); ++i) {
    if (mod->getFunction(i).isLazy()) {
      outerID = i;
      break;
    }
  }
  ASSERT_NE(outerID, UINT32_MAX);
  {
    BytecodeFunction &stub = mod->getFunction(outerID);
    ASSERT_NE(stub.getDirectMeta(), nullptr);
    EXPECT_EQ(stub.getDirectMeta()->kind, DirectFunctionMeta::Kind::Lazy);
    EXPECT_EQ(stub.getFunctionIR(), nullptr);
    EXPECT_EQ(stub.getHeader().getBytecodeSizeInBytes(), 0u);
    EXPECT_EQ(stub.getHeader().getFrameSize(), 0u);
  }

  // Lazy breakpoint lookup for line 5 (`let b = a + captured;`) must match
  // outerFn's lazy range first.
  SMRange line5Range = hbc::findSMRangeForLine(provider.get(), 5);
  ASSERT_TRUE(line5Range.isValid());
  EXPECT_TRUE(
      hbc::coordsInLazyFunction(
          provider.get(), outerID, line5Range.Start, line5Range.End));

  // Compile outerFn lazily -> should succeed and install a Direct lazy stub for
  // lazyChild.
  auto [okOuter, errOuter] = hbc::compileLazyFunction(provider.get(), outerID);
  ASSERT_TRUE(okOuter) << errOuter.str();
  {
    BytecodeFunction &compiledOuter = mod->getFunction(outerID);
    EXPECT_FALSE(compiledOuter.isLazy());
    ASSERT_NE(compiledOuter.getDirectMeta(), nullptr);
    EXPECT_EQ(
        compiledOuter.getDirectMeta()->kind,
        DirectFunctionMeta::Kind::CompiledEval);
    EXPECT_EQ(compiledOuter.getFunctionIR(), nullptr);
    EXPECT_GT(compiledOuter.getHeader().getBytecodeSizeInBytes(), 0u);
  }

  // Locate lazyChild stub and verify coordsInLazyFunction matches line 5.
  uint32_t childID = UINT32_MAX;
  for (uint32_t i = 1; i < mod->getNumFunctions(); ++i) {
    if (mod->getFunction(i).isLazy()) {
      childID = i;
      break;
    }
  }
  ASSERT_NE(childID, UINT32_MAX);
  EXPECT_NE(mod->getFunction(childID).getDirectMeta(), nullptr);
  EXPECT_EQ(mod->getFunction(childID).getFunctionIR(), nullptr);
  EXPECT_TRUE(
      hbc::coordsInLazyFunction(
          provider.get(), childID, line5Range.Start, line5Range.End));

  // Compile lazyChild lazily and verify line 5 resolves in DebugInfo!
  auto [okChild, errChild] = hbc::compileLazyFunction(provider.get(), childID);
  ASSERT_TRUE(okChild) << errChild.str();
  EXPECT_FALSE(mod->getFunction(childID).isLazy());
  EXPECT_EQ(mod->getFunction(childID).getFunctionIR(), nullptr);
  ASSERT_NE(mod->getFunction(childID).getDirectMeta(), nullptr);
  EXPECT_EQ(
      mod->getFunction(childID).getDirectMeta()->kind,
      DirectFunctionMeta::Kind::CompiledEval);

  auto resolved = mod->getDebugInfo().getAddressForLocation(0, 5, llvh::None);
  ASSERT_TRUE(resolved.hasValue());
  EXPECT_EQ(resolved->functionIndex, childID);
  EXPECT_EQ(resolved->line, 5u);
}

TEST(DirectInfraTest, DirectLazyCompilationRollbackLeavesStubUntouched) {
  // Duplicate `let x` inside the lazy body triggers a Sema error during lazy
  // re-parse, verifying clean rollback and cached error on the untouched stub.
  const std::string src =
      "function badLazy() {\n"
      "  let x = 'padding to make this function body lazy';\n"
      "  let x = 2;\n"
      "  return x;\n"
      "}\n";

  auto ctx = std::make_shared<Context>();
  ctx->setLazyCompilation(true);
  ctx->setPreemptiveFileCompilationThreshold(0);
  ctx->setPreemptiveFunctionCompilationThreshold(1);
  ctx->setDebugInfoSetting(DebugInfoSetting::ALL);

  int fileBufId = ctx->getSourceErrorManager().addNewSourceBuffer(
      llvh::MemoryBuffer::getMemBufferCopy(src, "bad_lazy.js"));

  auto preParser = parser::JSParser::preParseBuffer(*ctx, fileBufId);
  ASSERT_NE(preParser, nullptr);
  preParser->registerMagicURLs();

  parser::JSParser jsParser(*ctx, fileBufId, parser::LazyParse);
  auto parsed = jsParser.parse();
  ASSERT_TRUE(parsed.hasValue());

  auto semCtx = std::make_shared<sema::SemContext>(*ctx);
  parsed = llvh::cast_or_null<ESTree::ProgramNode>(
      hermes::transformASTForCompilation(*ctx, /* typed */ false, *parsed));
  ASSERT_TRUE(parsed.hasValue());
  ASSERT_TRUE(hermes::sema::resolveAST(*ctx, *semCtx, *parsed));

  BytecodeGenerationOptions opts = BytecodeGenerationOptions::defaults();
  FileAndSourceMapIdCache debugIdCache{};
  auto bm = generateBytecodeModuleDirect(
      ctx, *semCtx, parsed.getValue(), "global", opts, debugIdCache);
  ASSERT_NE(bm, nullptr);

  auto provider = BCProviderFromSrc::createFromBytecodeModule(
      std::move(bm),
      BCProviderFromSrc::CompilationData{
          opts, nullptr, semCtx, ctx, parsed.getValue()->getSourceRange()});
  provider->getFileAndSourceMapIdCache() = std::move(debugIdCache);

  BytecodeModule *mod = provider->getBytecodeModule();
  const uint32_t numFuncsBefore = mod->getNumFunctions();
  const size_t debugSizeBefore = mod->getDebugInfo().viewData().size();
  const size_t cacheSizeBefore = provider->getFileAndSourceMapIdCache().size();

  uint32_t lazyID = UINT32_MAX;
  for (uint32_t i = 1; i < mod->getNumFunctions(); ++i) {
    if (mod->getFunction(i).isLazy()) {
      lazyID = i;
      break;
    }
  }
  ASSERT_NE(lazyID, UINT32_MAX);

  auto [ok, err] = hbc::compileLazyFunction(provider.get(), lazyID);
  EXPECT_FALSE(ok);
  EXPECT_FALSE(err.empty());
  EXPECT_EQ(mod->getNumFunctions(), numFuncsBefore);
  EXPECT_TRUE(mod->getFunction(lazyID).isLazy());
  ASSERT_NE(mod->getFunction(lazyID).getDirectMeta(), nullptr);
  EXPECT_EQ(
      mod->getFunction(lazyID).getDirectMeta()->kind,
      DirectFunctionMeta::Kind::Lazy);
  EXPECT_TRUE(mod->getFunction(lazyID).getLazyCompileError().hasValue());
  EXPECT_EQ(mod->getDebugInfo().viewData().size(), debugSizeBefore);
  EXPECT_EQ(provider->getFileAndSourceMapIdCache().size(), cacheSizeBefore);

  // Calling compileLazyFunction a second time must return the cached error
  // immediately without re-parsing or emitting another diagnostic.
  const unsigned errCountAfterFirst =
      ctx->getSourceErrorManager().getErrorCount();
  auto [okRetry, errRetry] = hbc::compileLazyFunction(provider.get(), lazyID);
  EXPECT_FALSE(okRetry);
  EXPECT_EQ(errRetry, err);
  EXPECT_EQ(errRetry.data(), err.data());
  EXPECT_EQ(ctx->getSourceErrorManager().getErrorCount(), errCountAfterFirst);

  // Also test rollback AFTER DirectBCGen prepassEnvScopes() has populated
  // DirectScopeTable (`scopes`, `declSlots`, `primaryScopeID`): >65536
  // environment slots at nesting depth 1 pass Parser+Sema (even under
  // HERMES_LIMIT_STACK_DEPTH / ASan) and fail inside DirectFuncEmitter with
  // an encoding overflow.
  std::string envOverflowSrc =
      "function badLazyEnvOverflow() {\n"
      "  let pad = 'padding to make this function body lazy';\n"
      "  let ";
  envOverflowSrc.reserve(700000);
  for (int i = 0; i < 65537; ++i) {
    if (i > 0)
      envOverflowSrc += ',';
    envOverflowSrc += "v" + std::to_string(i);
  }
  envOverflowSrc += ";\n  return pad;\n}\n";
  auto ctx2 = std::make_shared<Context>();
  ctx2->setLazyCompilation(true);
  ctx2->setPreemptiveFileCompilationThreshold(0);
  ctx2->setPreemptiveFunctionCompilationThreshold(1);
  ctx2->setDebugInfoSetting(DebugInfoSetting::ALL);

  int bufId2 = ctx2->getSourceErrorManager().addNewSourceBuffer(
      llvh::MemoryBuffer::getMemBufferCopy(
          envOverflowSrc, "bad_lazy_env_overflow.js"));
  auto preParser2 = parser::JSParser::preParseBuffer(*ctx2, bufId2);
  ASSERT_NE(preParser2, nullptr);
  preParser2->registerMagicURLs();

  parser::JSParser jsParser2(*ctx2, bufId2, parser::LazyParse);
  auto parsed2 = jsParser2.parse();
  ASSERT_TRUE(parsed2.hasValue());

  auto semCtx2 = std::make_shared<sema::SemContext>(*ctx2);
  parsed2 = llvh::cast_or_null<ESTree::ProgramNode>(
      hermes::transformASTForCompilation(*ctx2, /* typed */ false, *parsed2));
  ASSERT_TRUE(parsed2.hasValue());
  ASSERT_TRUE(hermes::sema::resolveAST(*ctx2, *semCtx2, *parsed2));

  FileAndSourceMapIdCache debugIdCache2{};
  auto bm2 = generateBytecodeModuleDirect(
      ctx2, *semCtx2, parsed2.getValue(), "global", opts, debugIdCache2);
  ASSERT_NE(bm2, nullptr);

  auto provider2 = BCProviderFromSrc::createFromBytecodeModule(
      std::move(bm2),
      BCProviderFromSrc::CompilationData{
          opts, nullptr, semCtx2, ctx2, parsed2.getValue()->getSourceRange()});
  provider2->getFileAndSourceMapIdCache() = std::move(debugIdCache2);

  BytecodeModule *mod2 = provider2->getBytecodeModule();
  auto *scopeTable2 =
      static_cast<DirectScopeTable *>(semCtx2->getDirectScopeTable().get());
  ASSERT_NE(scopeTable2, nullptr);
  const size_t scopesBefore2 = scopeTable2->scopes.size();
  const uint32_t numFuncsBefore2 = mod2->getNumFunctions();

  uint32_t lazyID2 = UINT32_MAX;
  for (uint32_t i = 1; i < mod2->getNumFunctions(); ++i) {
    if (mod2->getFunction(i).isLazy()) {
      lazyID2 = i;
      break;
    }
  }
  ASSERT_NE(lazyID2, UINT32_MAX);

  auto [ok2, err2] = hbc::compileLazyFunction(provider2.get(), lazyID2);
  EXPECT_FALSE(ok2);
  EXPECT_NE(err2.find("Error encoding bytecode"), llvh::StringRef::npos)
      << err2.str();
  EXPECT_EQ(mod2->getNumFunctions(), numFuncsBefore2);
  EXPECT_TRUE(mod2->getFunction(lazyID2).isLazy());
  EXPECT_TRUE(mod2->getFunction(lazyID2).getLazyCompileError().hasValue());
  EXPECT_EQ(scopeTable2->scopes.size(), scopesBefore2);
  for (const auto &[key, slot] : scopeTable2->declSlots) {
    (void)slot;
    EXPECT_LE(key.first, scopesBefore2)
        << "Leaked declSlots entry for rolled-back DirectScopeID " << key.first;
  }
  for (const auto &[lexScope, scopeID] : scopeTable2->primaryScopeID) {
    (void)lexScope;
    EXPECT_LE(scopeID, scopesBefore2)
        << "Leaked primaryScopeID entry for rolled-back DirectScopeID "
        << scopeID;
  }

  // Second invocation must return the cached error from setLazyCompileError
  // without re-entering generateBytecodeFunctionLazyDirect.
  const unsigned errCountAfterFirst2 =
      ctx2->getSourceErrorManager().getErrorCount();
  auto [ok2Retry, err2Retry] =
      hbc::compileLazyFunction(provider2.get(), lazyID2);
  EXPECT_FALSE(ok2Retry);
  EXPECT_EQ(err2Retry, err2);
  EXPECT_EQ(err2Retry.data(), err2.data());
  EXPECT_EQ(ctx2->getSourceErrorManager().getErrorCount(), errCountAfterFirst2);
  EXPECT_TRUE(mod2->getFunction(lazyID2).isLazy());
  EXPECT_EQ(mod2->getNumFunctions(), numFuncsBefore2);
  EXPECT_EQ(scopeTable2->scopes.size(), scopesBefore2);
}

TEST(DirectInfraTest, DirectAllFourDebugInfoSettings) {
  const std::string src =
      "function f(a) {\n"
      "  let b = a + 1;\n"
      "  return b;\n"
      "}\n"
      "f(2);\n"
      "//# sourceURL=custom.js\n"
      "//# sourceMappingURL=custom.js.map\n";

  auto compileWith = [&](DebugInfoSetting setting, bool stripSMUrl) {
    auto ctx = std::make_shared<Context>();
    ctx->setDebugInfoSetting(setting);
    int bufId = ctx->getSourceErrorManager().addNewSourceBuffer(
        llvh::MemoryBuffer::getMemBufferCopy(src, "orig.js"));
    parser::JSParser jsParser(*ctx, bufId, parser::FullParse);
    auto parsed = jsParser.parse();
    EXPECT_TRUE(parsed.hasValue());
    jsParser.registerMagicURLs();

    auto semCtx = std::make_shared<sema::SemContext>(*ctx);
    EXPECT_TRUE(hermes::sema::resolveAST(*ctx, *semCtx, *parsed));

    BytecodeGenerationOptions opts = BytecodeGenerationOptions::defaults();
    opts.stripSourceMappingURL = stripSMUrl;
    FileAndSourceMapIdCache cache{};
    auto bm = generateBytecodeModuleDirect(
        ctx, *semCtx, parsed.getValue(), "global", opts, cache);
    EXPECT_NE(bm, nullptr);
    return bm;
  };

  // 1. NONE: no debug locations emitted.
  {
    auto bm = compileWith(DebugInfoSetting::NONE, false);
    const BytecodeFunction &fn = bm->getFunction(1);
    EXPECT_EQ(fn.getDebugOffsets()->sourceLocations, DebugOffsets::NO_OFFSET);
    EXPECT_FALSE(fn.getHeader().flags.getHasDebugInfo());
    EXPECT_EQ(fn.getDirectMeta(), nullptr);
  }

  // 2. THROWING: locations for throwing ops only; statement == 0, envIdx == 0.
  {
    auto bm = compileWith(DebugInfoSetting::THROWING, false);
    const BytecodeFunction &fn = bm->getFunction(1);
    ASSERT_TRUE(fn.getHeader().flags.getHasDebugInfo());
    EXPECT_EQ(fn.getDirectMeta(), nullptr);
    hbc::detail::FunctionDebugInfoDeserializer fdid(
        bm->getDebugInfo().viewData().getData(),
        fn.getDebugOffsets()->sourceLocations);
    bool sawLoc = false;
    while (!fdid.isDone()) {
      if (auto loc = fdid.next()) {
        sawLoc = true;
        EXPECT_EQ(loc->statement, 0u);
        EXPECT_EQ(loc->envIdx, 0u);
      }
    }
    EXPECT_TRUE(sawLoc);
    ASSERT_FALSE(bm->getDebugInfo().viewFiles().empty());
    EXPECT_EQ(
        bm->getDebugInfo().getUTF8FilenameByID(
            bm->getDebugInfo().viewFiles()[0].filenameId),
        "custom.js");
    EXPECT_EQ(
        bm->getDebugInfo().viewFiles()[0].sourceMappingUrlId,
        kInvalidSourceMappingUrlId);
  }

  // 3. SOURCE_MAP: 1-based statement, envIdx == 0.
  {
    auto bm = compileWith(DebugInfoSetting::SOURCE_MAP, false);
    const BytecodeFunction &fn = bm->getFunction(1);
    ASSERT_TRUE(fn.getHeader().flags.getHasDebugInfo());
    EXPECT_EQ(fn.getDirectMeta(), nullptr);
    hbc::detail::FunctionDebugInfoDeserializer fdid(
        bm->getDebugInfo().viewData().getData(),
        fn.getDebugOffsets()->sourceLocations);
    bool sawNonZeroStmt = false;
    while (!fdid.isDone()) {
      if (auto loc = fdid.next()) {
        if (loc->statement > 0)
          sawNonZeroStmt = true;
        EXPECT_EQ(loc->envIdx, 0u);
      }
    }
    EXPECT_TRUE(sawNonZeroStmt);
  }

  // 4. ALL: 1-based statement, envIdx > 0, CompiledEval meta, sourceMappingURL
  //    honored & strippable via stripSourceMappingURL.
  {
    auto bm = compileWith(DebugInfoSetting::ALL, false);
    const BytecodeFunction &fn = bm->getFunction(1);
    ASSERT_TRUE(fn.getHeader().flags.getHasDebugInfo());
    ASSERT_NE(fn.getDirectMeta(), nullptr);
    EXPECT_EQ(fn.getDirectMeta()->kind, DirectFunctionMeta::Kind::CompiledEval);
    hbc::detail::FunctionDebugInfoDeserializer fdid(
        bm->getDebugInfo().viewData().getData(),
        fn.getDebugOffsets()->sourceLocations);
    bool sawEnv = false;
    bool sawStmt = false;
    while (!fdid.isDone()) {
      if (auto loc = fdid.next()) {
        if (loc->statement > 0)
          sawStmt = true;
        if (loc->envIdx > 0)
          sawEnv = true;
      }
    }
    EXPECT_TRUE(sawStmt);
    EXPECT_TRUE(sawEnv);
    ASSERT_FALSE(bm->getDebugInfo().viewFiles().empty());
    uint32_t smUrlId = bm->getDebugInfo().viewFiles()[0].sourceMappingUrlId;
    EXPECT_NE(smUrlId, kInvalidSourceMappingUrlId);
    EXPECT_EQ(bm->getDebugInfo().getUTF8FilenameByID(smUrlId), "custom.js.map");
  }
  {
    auto bm = compileWith(DebugInfoSetting::ALL, /* stripSMUrl */ true);
    ASSERT_FALSE(bm->getDebugInfo().viewFiles().empty());
    EXPECT_EQ(
        bm->getDebugInfo().viewFiles()[0].sourceMappingUrlId,
        kInvalidSourceMappingUrlId);
  }
}

#ifndef NDEBUG
TEST(DirectInfraTest, FallbackBatchRollbackAndFuncIDReuse) {
  auto resetGenMode = llvh::make_scope_exit([]() {
    setDirectGeneratorModeForTest(DirectGeneratorMode::Default);
    resetDirectBatchStatsForTest();
  });
  resetDirectBatchStatsForTest();
  setDirectGeneratorModeForTest(DirectGeneratorMode::ForceFallback);

  // Smart compilation: file > 100 B, lazy parents P & P2 > 200 B, eager
  // fallback siblings C1 & C2 (< 200 B) inside P, eager child C3 (< 200 B)
  // inside P2.
  const std::string src =
      "function P(a) {\n" // line 1
      "  let x = a + 1;\n" // line 2
      "  const pad1 = 'padding to ensure lazy parent P exceeds 200 bytes';\n"
      "  const pad2 = 'more padding so P is lazily parsed while C1/C2 stay "
      "eager';\n"
      "  async function C1() { 'show source'; return x + 10; }\n" // line 5
      "  async function C2() { return x + 20; }\n" // line 6
      "  return [C1, C2, pad1, pad2];\n" // line 7
      "}\n" // line 8
      "function P2(b) {\n" // line 9
      "  let y = b + 2;\n" // line 10
      "  const pad3 = 'padding to ensure lazy parent P2 exceeds 200 bytes';\n"
      "  const pad4 = 'more padding so P2 is lazily parsed while C3 stays "
      "eager';\n"
      "  function C3() { 'show source'; return y + 30; }\n" // line 13
      "  return [C3, pad3, pad4];\n" // line 14
      "}\n"; // line 15

  CompileFlags flags{};
  flags.lazy = true;
  flags.debug = true;
  flags.enableTDZ = true;
  flags.directBCGen = true;
  flags.preemptiveFileCompilationThreshold = 100;
  flags.preemptiveFunctionCompilationThreshold = 200;

  auto [baseProvider, err] = createBCProviderFromSrc(
      std::make_unique<OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(src, "rollback_reuse.js")),
      "rollback_reuse.js",
      {},
      flags);
  ASSERT_NE(baseProvider, nullptr) << err;
  auto *provider = llvh::cast<BCProviderFromSrc>(baseProvider.get());
  BytecodeModule &bm = *provider->getBytecodeModule();
  ASSERT_TRUE(bm.isDirectMode());

  uint32_t pID = UINT32_MAX;
  uint32_t p2ID = UINT32_MAX;
  for (uint32_t i = 1; i < bm.getNumFunctions(); ++i) {
    const BytecodeFunction &fn = bm.getFunction(i);
    ASSERT_TRUE(fn.isLazy());
    ASSERT_NE(fn.getDirectMeta(), nullptr);
    llvh::StringRef name = fn.getDirectMeta()->originalName.isValid()
        ? fn.getDirectMeta()->originalName.str()
        : llvh::StringRef("");
    if (name == "P") {
      pID = i;
    } else if (name == "P2") {
      p2ID = i;
    }
  }
  ASSERT_NE(pID, UINT32_MAX);
  ASSERT_NE(p2ID, UINT32_MAX);

  const uint32_t numFuncsBefore = bm.getNumFunctions();
  const uint32_t oldC1FuncID = numFuncsBefore;
  const size_t numSourcesBefore = bm.getFunctionSourceTable().size();
  const size_t debugDataSizeBefore = bm.getDebugInfo().viewData().size();
  const size_t debugFilesSizeBefore = bm.getDebugInfo().viewFiles().size();

  auto resetHook = llvh::make_scope_exit(
      []() { setFailOnFallbackRootIndexForTest(llvh::None); });
  setFailOnFallbackRootIndexForTest(1);

  auto [okP, errP] = compileLazyFunction(provider, pID);
  EXPECT_FALSE(okP);
  EXPECT_FALSE(errP.empty());

  // Immediately after P fails (BEFORE compiling P2/C3): zero leaked functions,
  // zero leaked FunctionSourceTable entries, zero leaked DebugInfo bytes/files!
  EXPECT_EQ(bm.getNumFunctions(), numFuncsBefore);
  EXPECT_EQ(bm.getFunctionSourceTable().size(), numSourcesBefore);
  EXPECT_EQ(bm.getDebugInfo().viewData().size(), debugDataSizeBefore);
  EXPECT_EQ(bm.getDebugInfo().viewFiles().size(), debugFilesSizeBefore);
  EXPECT_TRUE(bm.getFunction(pID).isLazy());
  EXPECT_TRUE(bm.getFunction(pID).getLazyCompileError().hasValue());

  // Clear hook and compile P2, introducing eager child C3 reusing oldC1FuncID.
  setFailOnFallbackRootIndexForTest(llvh::None);
  auto [okP2, errP2] = compileLazyFunction(provider, p2ID);
  ASSERT_TRUE(okP2) << errP2.str();
  ASSERT_GT(bm.getNumFunctions(), oldC1FuncID);

  const BytecodeFunction &c3Func = bm.getFunction(oldC1FuncID);
  ASSERT_NE(c3Func.getDirectMeta(), nullptr);
  EXPECT_EQ(c3Func.getDirectMeta()->originalName.str(), "C3");

  // Verify FunctionSourceTable at oldC1FuncID reflects C3 (not C1).
  auto srcTable = bm.getFunctionSourceTable();
  uint32_t c3SourceStrID = UINT32_MAX;
  for (const auto &[fid, sid] : srcTable) {
    if (fid == oldC1FuncID) {
      c3SourceStrID = sid;
      break;
    }
  }
  ASSERT_NE(c3SourceStrID, UINT32_MAX);
  std::string c3Source = provider->getStringRefFromID(c3SourceStrID).str();
  EXPECT_NE(c3Source.find("function C3"), std::string::npos) << c3Source;
  EXPECT_EQ(c3Source.find("C1"), std::string::npos) << c3Source;

  // Verify DebugInfo for oldC1FuncID reflects C3's line (line 13, not C1's 5).
  ASSERT_TRUE(c3Func.getHeader().flags.getHasDebugInfo());
  hbc::detail::FunctionDebugInfoDeserializer fdid(
      bm.getDebugInfo().viewData().getData(),
      c3Func.getDebugOffsets()->sourceLocations);
  bool sawC3Line = false;
  while (!fdid.isDone()) {
    if (auto loc = fdid.next()) {
      EXPECT_NE(loc->line, 5u) << "Leaked C1 debug location into C3";
      if (loc->line == 13u) {
        sawC3Line = true;
      }
    }
  }
  EXPECT_TRUE(sawC3Line);
}
#endif

TEST(DirectInfraTest, DirectScopeTablePrivateDeclsRollback) {
  auto ctx = std::make_shared<Context>();
  sema::SemContext semCtx(*ctx);
  sema::FunctionInfo *fnInfo = semCtx.newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::None,
      /* parentFunction */ nullptr,
      /* parentScope */ nullptr,
      /* strict */ true,
      /* customDirectives */ {});
  sema::LexicalScope *clsScope1 = semCtx.newScope(fnInfo, nullptr);
  sema::LexicalScope *clsScope2 = semCtx.newScope(fnInfo, clsScope1);

  sema::Decl *m1 = semCtx.newDeclInScope(
      ctx->getIdentifier("#m1").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateMethod,
      clsScope1);
  sema::Decl *g2 = semCtx.newDeclInScope(
      ctx->getIdentifier("#g2").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateGetter,
      clsScope2);
  sema::Decl *s2 = semCtx.newDeclInScope(
      ctx->getIdentifier("#s2").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateSetter,
      clsScope2);
  sema::Decl *gs2 = semCtx.newDeclInScope(
      ctx->getIdentifier("#gs2").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateGetterSetter,
      clsScope2);

  DirectScopeTable table{};
  DirectScopeTable::ScopeEntry e1{};
  e1.id = 1;
  e1.envDepth = 1;
  e1.numVisibleSlots = 0;
  e1.envSize = 2;
  e1.slotDecls.assign(2, nullptr);
  e1.lexScopes.push_back(clsScope1);
  table.scopes.push_back(e1);
  table.primaryScopeID[clsScope1] = 1;
  table.privateDecls[{1, m1}] =
      DirectPrivateSlotInfo{EnvSlotRef{1, 0}, EnvSlotRef{1, 1}, EnvSlotRef{}};

  DirectScopeTable::ScopeEntry e2{};
  e2.id = 2;
  e2.parentID = 1;
  e2.parentTable = &table;
  e2.envDepth = 2;
  e2.numVisibleSlots = 0;
  e2.envSize = 5;
  e2.slotDecls.assign(5, nullptr);
  e2.lexScopes.push_back(clsScope2);
  table.scopes.push_back(e2);
  table.primaryScopeID[clsScope2] = 2;
  table.privateDecls[{2, g2}] =
      DirectPrivateSlotInfo{EnvSlotRef{2, 0}, EnvSlotRef{2, 1}, EnvSlotRef{}};
  table.privateDecls[{2, s2}] =
      DirectPrivateSlotInfo{EnvSlotRef{2, 0}, EnvSlotRef{2, 2}, EnvSlotRef{}};
  table.privateDecls[{2, gs2}] = DirectPrivateSlotInfo{
      EnvSlotRef{2, 0}, EnvSlotRef{2, 3}, EnvSlotRef{2, 4}};

  ASSERT_EQ(table.scopes.size(), 2u);
  ASSERT_EQ(table.privateDecls.size(), 4u);

  rollbackScopeTableEntries(table, /* scopesBefore */ 1);

  EXPECT_EQ(table.scopes.size(), 1u);
  EXPECT_EQ(table.privateDecls.size(), 1u);
  EXPECT_EQ(table.privateDecls.count({1, m1}), 1u);
  EXPECT_EQ(table.privateDecls.count({2, g2}), 0u);
  EXPECT_EQ(table.privateDecls.count({2, s2}), 0u);
  EXPECT_EQ(table.privateDecls.count({2, gs2}), 0u);
  EXPECT_EQ(table.primaryScopeID.count(clsScope1), 1u);
  EXPECT_EQ(table.primaryScopeID.count(clsScope2), 0u);
}

TEST(DirectInfraTest, DirectBridgeCachePrivateEntriesAndDerivedThis) {
  auto ctx = std::make_shared<Context>();
  Module M(ctx);
  sema::SemContext semCtx(*ctx);

  sema::FunctionInfo *outerFn = semCtx.newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::None,
      /* parentFunction */ nullptr,
      /* parentScope */ nullptr,
      /* strict */ true,
      /* customDirectives */ {});
  sema::LexicalScope *clsScope = semCtx.newScope(outerFn, nullptr);

  sema::FunctionInfo *derivedCtor = semCtx.newFunction(
      sema::FuncIsArrow::No,
      sema::FunctionInfo::ConstructorKind::Derived,
      /* parentFunction */ outerFn,
      /* parentScope */ clsScope,
      /* strict */ true,
      /* customDirectives */ {});
  sema::LexicalScope *ctorScope = semCtx.newScope(derivedCtor, clsScope);

  sema::Decl *fieldDecl = semCtx.newDeclInScope(
      ctx->getIdentifier("#f").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateField,
      clsScope);
  sema::Decl *methodDecl = semCtx.newDeclInScope(
      ctx->getIdentifier("#m").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateMethod,
      clsScope);
  sema::Decl *getterDecl = semCtx.newDeclInScope(
      ctx->getIdentifier("#g").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateGetter,
      clsScope);
  sema::Decl *setterDecl = semCtx.newDeclInScope(
      ctx->getIdentifier("#s").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateSetter,
      clsScope);
  sema::Decl *gsDecl = semCtx.newDeclInScope(
      ctx->getIdentifier("#gs").getUnderlyingPointer(),
      sema::Decl::Kind::PrivateGetterSetter,
      clsScope);

  DirectScopeTable table{};
  // Scope 1: class scope with:
  //   slot 0: #f (PrivateField)
  //   slot 1: instance brand
  //   slot 2: #m closure
  //   slot 3: #g closure
  //   slot 4: standalone #s closure (in funcOrGetterSlot)
  //   slot 5: #gs getter closure
  //   slot 6: #gs setter closure
  DirectScopeTable::ScopeEntry clsEntry{};
  clsEntry.id = 1;
  clsEntry.envDepth = 1;
  clsEntry.numVisibleSlots = 0;
  clsEntry.envSize = 7;
  clsEntry.slotDecls.assign(7, nullptr);
  clsEntry.slotDecls[0] = fieldDecl;
  clsEntry.lexScopes.push_back(clsScope);
  table.scopes.push_back(clsEntry);
  table.declSlots[{1, fieldDecl}] = 0;
  table.privateDecls[{1, methodDecl}] =
      DirectPrivateSlotInfo{EnvSlotRef{1, 1}, EnvSlotRef{1, 2}, EnvSlotRef{}};
  table.privateDecls[{1, getterDecl}] =
      DirectPrivateSlotInfo{EnvSlotRef{1, 1}, EnvSlotRef{1, 3}, EnvSlotRef{}};
  table.privateDecls[{1, setterDecl}] =
      DirectPrivateSlotInfo{EnvSlotRef{1, 1}, EnvSlotRef{1, 4}, EnvSlotRef{}};
  table.privateDecls[{1, gsDecl}] = DirectPrivateSlotInfo{
      EnvSlotRef{1, 1}, EnvSlotRef{1, 5}, EnvSlotRef{1, 6}};

  // Scope 2: derived constructor root scope with ?CHECKED_this at slot 0.
  DirectScopeTable::ScopeEntry ctorEntry{};
  ctorEntry.id = 2;
  ctorEntry.parentID = 1;
  ctorEntry.parentTable = &table;
  ctorEntry.envDepth = 2;
  ctorEntry.numVisibleSlots = 0;
  ctorEntry.envSize = 1;
  ctorEntry.slotDecls.assign(1, nullptr);
  ctorEntry.lexScopes.push_back(ctorScope);
  table.scopes.push_back(ctorEntry);

  DirectCapturedState captured{};
  captured.thisSlot = EnvSlotRef{2, 0};

  DirectFallbackCapturedState bridgedCaptured{};
  VariableScope *ctorVS = buildDirectIRBridge(
      M,
      semCtx,
      &table,
      /* scopeID */ 2,
      captured,
      /* ownerScopeTable */ nullptr,
      bridgedCaptured);
  ASSERT_NE(ctorVS, nullptr);
  VariableScope *clsVS = ctorVS->getParentScope();
  ASSERT_NE(clsVS, nullptr);

  // Derived constructor's ?CHECKED_this must have Object|Empty type so IR
  // passes never fold away ThrowIfInst checks.
  ASSERT_NE(bridgedCaptured.thisVal, nullptr);
  EXPECT_EQ(
      bridgedCaptured.thisVal->getType(),
      M.getTypeContext().unionTy(Type::createObject(), Type::createEmpty()));

  // PrivateField must be bridged into declMaps with Type::createPrivateName().
  Value *bridgedField = M.lookupBridgedDecl(ctorVS, fieldDecl);
  ASSERT_NE(bridgedField, nullptr);
  EXPECT_EQ(bridgedField->getType(), Type::createPrivateName());

  // Walk from child ctorVS up to parent clsVS for all 4 private method/accessor
  // kinds.
  const auto *mEntry = M.lookupBridgedPrivate(ctorVS, methodDecl);
  ASSERT_NE(mEntry, nullptr);
  ASSERT_NE(mEntry->classBrand, nullptr);
  ASSERT_NE(mEntry->funcOrGetter, nullptr);
  EXPECT_EQ(mEntry->setter, nullptr);
  EXPECT_EQ(mEntry->classBrand->getIndexInVariableList(), 1u);
  EXPECT_EQ(mEntry->funcOrGetter->getIndexInVariableList(), 2u);
  EXPECT_EQ(mEntry->classBrand->getType(), Type::createPrivateName());
  EXPECT_EQ(mEntry->funcOrGetter->getType(), Type::createObject());

  const auto *gEntry = M.lookupBridgedPrivate(ctorVS, getterDecl);
  ASSERT_NE(gEntry, nullptr);
  ASSERT_NE(gEntry->funcOrGetter, nullptr);
  EXPECT_EQ(gEntry->setter, nullptr);
  EXPECT_EQ(gEntry->classBrand, mEntry->classBrand);
  EXPECT_EQ(gEntry->funcOrGetter->getIndexInVariableList(), 3u);
  EXPECT_EQ(gEntry->funcOrGetter->getType(), Type::createObject());

  // Standalone PrivateSetter lives in funcOrGetter with setter == nullptr.
  const auto *sEntry = M.lookupBridgedPrivate(ctorVS, setterDecl);
  ASSERT_NE(sEntry, nullptr);
  ASSERT_NE(sEntry->funcOrGetter, nullptr);
  EXPECT_EQ(sEntry->setter, nullptr);
  EXPECT_EQ(sEntry->classBrand, mEntry->classBrand);
  EXPECT_EQ(sEntry->funcOrGetter->getIndexInVariableList(), 4u);
  EXPECT_EQ(sEntry->funcOrGetter->getType(), Type::createObject());

  // PrivateGetterSetter populates both funcOrGetter (getter) and setter.
  const auto *gsEntry = M.lookupBridgedPrivate(ctorVS, gsDecl);
  ASSERT_NE(gsEntry, nullptr);
  ASSERT_NE(gsEntry->funcOrGetter, nullptr);
  ASSERT_NE(gsEntry->setter, nullptr);
  EXPECT_EQ(gsEntry->classBrand, mEntry->classBrand);
  EXPECT_EQ(gsEntry->funcOrGetter->getIndexInVariableList(), 5u);
  EXPECT_EQ(gsEntry->setter->getIndexInVariableList(), 6u);
  EXPECT_EQ(gsEntry->funcOrGetter->getType(), Type::createObject());
  EXPECT_EQ(gsEntry->setter->getType(), Type::createObject());

  // Erasing clsVS must erase privateEntries[clsVS] as well.
  auto *cache = M.getDirectBridgeCache();
  ASSERT_NE(cache, nullptr);
  EXPECT_EQ(cache->privateEntries.count(clsVS), 1u);
  cache->eraseBridgedScope(&table, 1, clsVS);
  EXPECT_EQ(cache->privateEntries.count(clsVS), 0u);
  EXPECT_EQ(M.lookupBridgedPrivate(ctorVS, methodDecl), nullptr);
  EXPECT_EQ(M.lookupBridgedPrivate(ctorVS, getterDecl), nullptr);
  EXPECT_EQ(M.lookupBridgedPrivate(ctorVS, setterDecl), nullptr);
  EXPECT_EQ(M.lookupBridgedPrivate(ctorVS, gsDecl), nullptr);
}

TEST(DirectInfraTest, DirectEnvSlotOverflow) {
  std::string src = "(function() {\n";
  src.reserve(1 << 20);
  for (uint32_t i = 0; i < 65537; ++i) {
    src += "var v";
    src += std::to_string(i);
    src += "=0;\n";
  }
  src += "})();\n";

  CompileFlags flags{};
  flags.debug = true;
  flags.directBCGen = true;

  auto [provider, err] = BCProviderFromSrc::create(
      std::make_unique<OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(src, "env_slot_overflow.js")),
      "env_slot_overflow.js",
      {},
      flags);
  EXPECT_EQ(provider, nullptr);
  EXPECT_NE(err.find("Error encoding bytecode"), std::string::npos) << err;
}

TEST(DirectInfraTest, DirectOptInDefault) {
  EXPECT_FALSE(CompileFlags{}.directBCGen);

  const std::string src = "function f(a) {\n  var pad = '" +
      std::string(200, 'x') + "';\n  return a + pad.length;\n}\nf(1);\n";

  // Default CompileFlags{} stays on IR.
  {
    CompileFlags flags{};
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "default_ir.js")),
        "default_ir.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_FALSE(provider->getBytecodeModule()->isDirectMode());
  }

  // Explicit flags.directBCGen = true (eager) routes to DirectBCGen.
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "direct_eager.js")),
        "direct_eager.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_TRUE(provider->getBytecodeModule()->isDirectMode());
  }

  // Explicit flags.directBCGen = true (lazy with threshold 0) routes to
  // DirectBCGen.
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    flags.lazy = true;
    flags.preemptiveFileCompilationThreshold = 0;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "direct_lazy.js")),
        "direct_lazy.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_TRUE(provider->getBytecodeModule()->isDirectMode());
  }

  // Non-empty runOptimizationPasses stays on IR even when directBCGen = true.
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "direct_opt.js")),
        "direct_opt.js",
        {},
        flags,
        "global",
        {},
        nullptr,
        [](Module &) {});
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_FALSE(provider->getBytecodeModule()->isDirectMode());
  }

  // requireSingleFunction routes valid function expressions to DirectBCGen and
  // rejects non-single-function inputs with "Invalid function expression".
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    flags.requireSingleFunction = true;
    const std::string fnSrc = "(function anonymous(a, b) { return a + b; })";
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(fnSrc, "single_fn.js")),
        "single_fn.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_TRUE(provider->getBytecodeModule()->isDirectMode());
  }
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    flags.requireSingleFunction = true;
    const std::string badSrc = "(function a() {}); (function b() {});";
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(badSrc, "bad_single_fn.js")),
        "bad_single_fn.js",
        {},
        flags);
    EXPECT_EQ(provider, nullptr);
    EXPECT_EQ(err, "Invalid function expression");
  }
  // Disabled generators/async functions must error immediately in Sema with
  // their distinct diagnostics, even under lazy compilation with thresholds at
  // 0 or inside dead constant-false branches.
  struct DisabledGenCase {
    const char *src;
    const char *expectedErr;
    bool lazy;
  };
  const DisabledGenCase disabledGenCases[] = {
      {"(function* () { yield 1; })",
       "generator compilation is disabled",
       /* lazy */ true},
      {"(async function () { return 1; })",
       "async function compilation requires enabling generator",
       /* lazy */ true},
      {"(function () { if (false) (function* () {}); })",
       "generator compilation is disabled",
       /* lazy */ false},
      {"(function () { if (false) (async function () {}); })",
       "async function compilation requires enabling generator",
       /* lazy */ false},
  };
  for (const auto &tc : disabledGenCases) {
    CompileFlags flags{};
    flags.directBCGen = true;
    flags.requireSingleFunction = true;
    flags.enableGenerator = false;
    flags.lazy = tc.lazy;
    if (tc.lazy) {
      flags.preemptiveFileCompilationThreshold = 0;
      flags.preemptiveFunctionCompilationThreshold = 0;
    }
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(tc.src, "disabled_gen.js")),
        "disabled_gen.js",
        {},
        flags);
    EXPECT_EQ(provider, nullptr);
    EXPECT_NE(err.find(tc.expectedErr), std::string::npos) << err;
  }
}

TEST(DirectInfraTest, LazyAsyncGeneratorHeaderKindAndFallbackStats) {
  resetDirectBatchStatsForTest();
  // Lazy async function* stub must get FuncKind::Async (async takes precedence
  // over generator, matching ESTreeIRGen-func.cpp:104-110).
  const std::string src =
      "async function* ag() {\n"
      "  const pad = 'padding so async generator ag stays a lazy stub';\n"
      "  yield pad;\n"
      "}\n"
      "function* sg() { yield 1; }\n";
  CompileFlags flags{};
  flags.directBCGen = true;
  flags.enableAsyncGenerators = true;
  flags.lazy = true;
  flags.preemptiveFileCompilationThreshold = 0;
  flags.preemptiveFunctionCompilationThreshold = 0;

  auto [provider, err] = BCProviderFromSrc::create(
      std::make_unique<OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(src, "lazy_async_gen.js")),
      "lazy_async_gen.js",
      {},
      flags);
  ASSERT_NE(provider, nullptr) << err;
  BytecodeModule &bm = *provider->getBytecodeModule();
  ASSERT_TRUE(bm.isDirectMode());

  bool foundAG = false;
  bool foundSG = false;
  for (uint32_t i = 1; i < bm.getNumFunctions(); ++i) {
    const BytecodeFunction &fn = bm.getFunction(i);
    ASSERT_TRUE(fn.isLazy());
    ASSERT_NE(fn.getDirectMeta(), nullptr);
    llvh::StringRef name = fn.getDirectMeta()->originalName.isValid()
        ? fn.getDirectMeta()->originalName.str()
        : llvh::StringRef("");
    if (name == "ag") {
      foundAG = true;
      EXPECT_EQ(
          static_cast<FuncKind>(fn.getHeader().flags.getKind()),
          FuncKind::Async);
    } else if (name == "sg") {
      foundSG = true;
      EXPECT_EQ(
          static_cast<FuncKind>(fn.getHeader().flags.getKind()),
          FuncKind::Generator);
    }
  }
  EXPECT_TRUE(foundAG);
  EXPECT_TRUE(foundSG);

  // Forced fallback on eager generator increments DirectBatchStats counter.
  auto resetMode = llvh::make_scope_exit([]() {
    setDirectGeneratorModeForTest(DirectGeneratorMode::Default);
    resetDirectBatchStatsForTest();
  });
  resetDirectBatchStatsForTest();
  setDirectGeneratorModeForTest(DirectGeneratorMode::ForceFallback);
  CompileFlags eagerFlags{};
  eagerFlags.directBCGen = true;
  auto [eagerProv, eagerErr] = BCProviderFromSrc::create(
      std::make_unique<OwnedMemoryBuffer>(llvh::MemoryBuffer::getMemBufferCopy(
          "function* g() { yield 1; }", "fb_stat.js")),
      "fb_stat.js",
      {},
      eagerFlags);
  ASSERT_NE(eagerProv, nullptr) << eagerErr;
  EXPECT_GE(getDirectBatchStatsForTest().fallbackReservations, 1u);
}

TEST(DirectInfraTest, DisassemblerSingletonAndBackwardUIntSwitchImm) {
  // Construct a tiny BytecodeFunction whose UIntSwitchImm sits AFTER its case 0
  // label (negative signed int32_t displacement) with singleton range [0, 0].
  BytecodeInstructionGenerator gen{};
  uint32_t targetOff = static_cast<uint32_t>(gen.getCurrentLocation());
  gen.emitLoadConstUndefined(0);
  gen.emitRet(0);

  gen.emitLoadConstZero(1);
  uint32_t swInstOff = static_cast<uint32_t>(gen.getCurrentLocation());
  // Reserve UIntSwitchImm with placeholder table offset, default -> targetOff.
  int32_t defaultDisp =
      static_cast<int32_t>(targetOff) - static_cast<int32_t>(swInstOff);
  gen.emitUIntSwitchImm(1, 0, defaultDisp, 0, 0);

  std::vector<opcode_atom_t> code = gen.acquireBytecode();
  const uint32_t bodySize = static_cast<uint32_t>(code.size());
  // Align to 4 bytes for jump table and patch op2 (UInt32 at swInstOff + 2).
  while (code.size() % sizeof(int32_t) != 0) {
    code.push_back(0);
  }
  uint32_t tableRel = static_cast<uint32_t>(code.size()) - swInstOff;
  std::memcpy(code.data() + swInstOff + 2, &tableRel, sizeof(uint32_t));
  // Append 1 signed int32_t backward displacement for case 0 -> targetOff.
  int32_t case0Disp =
      static_cast<int32_t>(targetOff) - static_cast<int32_t>(swInstOff);
  size_t entryOff = code.size();
  code.resize(entryOff + sizeof(int32_t));
  std::memcpy(code.data() + entryOff, &case0Disp, sizeof(int32_t));

  FunctionHeader header(
      bodySize,
      /* paramCount */ 1,
      /* loopDepth */ 0,
      /* frameSize */ 2,
      /* numberRegCount */ 0,
      /* nonPtrRegCount */ 0,
      /* functionNameID */ 0,
      /* readCacheSize */ 0,
      /* writeCacheSize */ 0,
      /* privateCacheSize */ 0);
  auto bm = std::make_unique<BytecodeModule>(1);
  bm->setFunction(
      0,
      std::make_unique<BytecodeFunction>(
          std::move(code),
          std::move(header),
          std::vector<HBCExceptionHandlerInfo>{}));
  bm->getStringLiteralTableMut().addString(
      "testSwitch", /* isIdentifier */ true);
  bm->getStringLiteralTableMut().populateStorage(
      StringLiteralTable::OptimizeMode::None);
  bm->populateStringMetadataFromStringTable();

  llvh::SmallVector<char, 256> hbcBytes;
  llvh::raw_svector_ostream hbcOS(hbcBytes);
  serializeBytecodeModule(*bm, SHA1{}, hbcOS);
  auto [bufProv, bufErr] = BCProviderFromBuffer::createBCProviderFromBuffer(
      std::make_unique<OwnedMemoryBuffer>(llvh::MemoryBuffer::getMemBufferCopy(
          llvh::StringRef(hbcBytes.data(), hbcBytes.size()), "sw.hbc")));
  ASSERT_NE(bufProv, nullptr) << bufErr;

  std::string disasmStr;
  llvh::raw_string_ostream disasmOS(disasmStr);
  BytecodeDisassembler disasm(std::shared_ptr<BCProvider>(std::move(bufProv)));
  disasm.setOptions(DisassemblyOptions::Pretty);
  disasm.disassemble(disasmOS);
  disasmOS.flush();
  EXPECT_NE(disasmStr.find("UIntSwitchImm"), std::string::npos) << disasmStr;
  EXPECT_NE(disasmStr.find("L2:\n    LoadConstUndefined r0"), std::string::npos)
      << disasmStr;
  EXPECT_NE(disasmStr.find("0 : L2"), std::string::npos) << disasmStr;
}

TEST(DirectInfraTest, NativeGeneratorHeadersRetriesAndSlotBounds) {
  auto resetMode = llvh::make_scope_exit([]() {
    setDirectGeneratorModeForTest(DirectGeneratorMode::Default);
    resetDirectBatchStatsForTest();
  });
  setDirectGeneratorModeForTest(DirectGeneratorMode::Default);

  // 1. Header contract: GeneratorOuter, AsyncOuter, and GeneratorInner
  //    (FuncKind::Normal, ProhibitInvoke::Construct, ParamCount == 3) with zero
  //    IR fallback reservations.
  {
    resetDirectBatchStatsForTest();
    const std::string src =
        "function* sg(a, b) { yield a + b; }\n"
        "async function af(x) { return x + 1; }\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "gen_headers.js")),
        "gen_headers.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    BytecodeModule &bm = *provider->getBytecodeModule();
    ASSERT_TRUE(bm.isDirectMode());
    EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);
    // global (0), sg outer (1), af outer (2), sg inner (3), af inner (4).
    ASSERT_EQ(bm.getNumFunctions(), 5u);

    auto checkHeader = [&](uint32_t id,
                           FuncKind kind,
                           ProhibitInvoke prohibit,
                           uint32_t paramCount) {
      const FunctionHeader &h = bm.getFunction(id).getHeader();
      EXPECT_EQ(static_cast<FuncKind>(h.flags.getKind()), kind) << "id=" << id;
      EXPECT_EQ(
          static_cast<ProhibitInvoke>(h.flags.getProhibitInvoke()), prohibit)
          << "id=" << id;
      EXPECT_EQ(h.getParamCount(), paramCount) << "id=" << id;
    };
    checkHeader(1, FuncKind::Generator, ProhibitInvoke::Construct, 3);
    checkHeader(2, FuncKind::Async, ProhibitInvoke::Construct, 2);
    checkHeader(3, FuncKind::Normal, ProhibitInvoke::Construct, 3);
    checkHeader(4, FuncKind::Normal, ProhibitInvoke::Construct, 3);
  }

  // 2. Sequential yields must NOT leak iterator-result temps into liveTempRegs_
  //    (spill slots stay O(1)).
  {
    resetDirectBatchStatsForTest();
    std::string src = "function* seq() {\n";
    for (int i = 0; i < 30; ++i) {
      src += "  yield " + std::to_string(i) + ";\n";
    }
    src += "}\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "seq_yields.js")),
        "seq_yields.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);
    // 30 sequential yields must stay narrow (zero retries) AND reuse O(1)
    // spill slots (envSize stays small instead of growing linearly with 30
    // yields).
    EXPECT_EQ(getDirectBatchStatsForTest().innerWideRetries, 0u);
    BytecodeModule &seqBm = *provider->getBytecodeModule();
    // Inspect outer `seq`'s environment creation size
    // (CreateTopLevelEnvironment or CreateFunctionEnvironment).
    const BytecodeFunction &seqOuter = seqBm.getFunction(1);
    const auto &ops = seqOuter.getOpcodeArray();
    uint32_t seqEnvSize = UINT32_MAX;
    for (size_t pc = 0; pc + 2 < ops.size(); ++pc) {
      if (ops[pc] ==
          static_cast<uint8_t>(
              hermes::inst::OpCode::CreateFunctionEnvironment)) {
        seqEnvSize = ops[pc + 2];
        break;
      }
      if (ops[pc] ==
              static_cast<uint8_t>(
                  hermes::inst::OpCode::CreateTopLevelEnvironment) &&
          pc + 5 < ops.size()) {
        seqEnvSize = llvh::support::endian::read32le(&ops[pc + 2]);
        break;
      }
    }
    // 4 fixed hidden slots ($this, $state, $resumeIdx, $handoffVal) + at most
    // O(1) spill slots across 30 sequential yields (never >= 30!).
    EXPECT_LE(seqEnvSize, 8u);
  }

  // 3. Inner normal->wide retry AFTER an earlier try/catch + yield succeeds.
  {
    resetDirectBatchStatsForTest();
    std::string src =
        "function* wideInner(f, h) {\n"
        "  try { yield 1; } catch (e) { yield e; }\n"
        "  return f(";
    for (int i = 0; i < 260; ++i) {
      if (i > 0)
        src += ",";
      src += "h()";
    }
    src += ");\n}\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "wide_inner.js")),
        "wide_inner.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);
    EXPECT_EQ(getDirectBatchStatsForTest().innerWideRetries, 1u);
    EXPECT_EQ(getDirectBatchStatsForTest().outerWideRetries, 0u);
  }

  // 4. Outer-only normal->wide retry with 260 independently materialized args
  //    in outer default while inner stays narrow and yields an object literal.
  {
    resetDirectBatchStatsForTest();
    std::string src = "function* wideOuter(f, h, a = f(";
    for (int i = 0; i < 260; ++i) {
      if (i > 0)
        src += ",";
      src += "h()";
    }
    src += ")) { yield {a: a}; }\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [provider, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "wide_outer.js")),
        "wide_outer.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);
    EXPECT_EQ(getDirectBatchStatsForTest().outerWideRetries, 1u);
    EXPECT_EQ(getDirectBatchStatsForTest().innerWideRetries, 0u);
  }

  // 5. Slot-limit boundary: 65,536 total slots succeeds, 65,537 fails cleanly
  //    with "Error encoding bytecode".
  //    Non-arrow sync generator with no params/arguments/cleanup/spills has 4
  //    hidden slots ($this, $state, $resumeIdx, $handoffVal), so 65532 `var`s
  //    gives exactly 65536 slots, and 65533 `var`s gives 65537 slots.
  auto makeVarGen = [](uint32_t numVars) {
    std::string s = "function* big() {\nvar ";
    s.reserve(numVars * 9 + 64);
    for (uint32_t i = 0; i < numVars; ++i) {
      if (i > 0)
        s += ',';
      s += 'v';
      s += std::to_string(i);
    }
    s += ";\nreturn 1;\n}\n";
    return s;
  };
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [okProv, okErr] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(
                makeVarGen(65532), "gen_65536.js")),
        "gen_65536.js",
        {},
        flags);
    EXPECT_NE(okProv, nullptr) << okErr;
  }
  {
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [badProv, badErr] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(
                makeVarGen(65533), "gen_65537.js")),
        "gen_65537.js",
        {},
        flags);
    EXPECT_EQ(badProv, nullptr);
    EXPECT_NE(badErr.find("Error encoding bytecode"), std::string::npos)
        << badErr;
  }

  // 6. 65,530 vars + 4 fixed ($this/$state/$resumeIdx/$handoffVal) +
  //    2 live yield* regs (iter, nextMethod) = exact 65,536 slots succeeds
  //    (receivedReg and innerResultReg are excluded during delegated yield).
  {
    std::string src = "function* ysExact() {\n  var ";
    for (int i = 0; i < 65530; ++i) {
      if (i > 0)
        src += ",";
      src += "v" + std::to_string(i);
    }
    src += ";\n  yield* [1];\n}\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [okProv, okErr] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "ys_65536.js")),
        "ys_65536.js",
        {},
        flags);
    EXPECT_NE(okProv, nullptr) << okErr;
  }

  // 7. Sync generator with destructuring param `[p]` and a class private field
  //    initializer `#q = ([v0] = [1])` + 65,531 vars (65,532 user slots + 4
  //    hidden = exact 65,536) succeeds because neither outer's param
  //    ArrayPattern nor ClassPrivateProperty._value reserves genEnv cleanup
  //    slots.
  {
    std::string src = "function* paramArrExact([p]) {\n  var ";
    for (int i = 0; i < 65531; ++i) {
      if (i > 0)
        src += ",";
      src += "v" + std::to_string(i);
    }
    src += ";\n  return class { #q = ([v0] = [1]); };\n}\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [okProv, okErr] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "param_arr_65536.js")),
        "param_arr_65536.js",
        {},
        flags);
    EXPECT_NE(okProv, nullptr) << okErr;
  }

  // 8. Oversized 65,537-binding capturing while-loop env inside a generator
  //    fails cleanly with "Error encoding bytecode" without asserting on an
  //    unwritten loop envReg.
  {
    std::string src = "function* bigLoopEnv() {\n  while (true) {\n    let ";
    for (int i = 0; i < 65537; ++i) {
      if (i > 0)
        src += ",";
      src += "v" + std::to_string(i) + "=0";
    }
    src += ";\n    yield () => v0;\n  }\n}\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    flags.enableES6BlockScoping = true;
    auto [badProv, badErr] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "big_loop_65537.js")),
        "big_loop_65537.js",
        {},
        flags);
    EXPECT_EQ(badProv, nullptr);
    EXPECT_NE(badErr.find("Error encoding bytecode"), std::string::npos)
        << badErr;
  }

  // 9. Single-body cleanup state machine keeps bytecode size O(N) for deeply
  //    nested try/finally (10 nested levels with yield in both try and finally
  //    would blow up exponentially under duplicated finalizers).
  {
    std::string src = "function* deepFin() {\n  var s = 0;\n";
    for (int i = 0; i < 10; ++i) {
      src += "  try { yield " + std::to_string(i) + ";\n";
    }
    src += "  return s;\n";
    for (int i = 9; i >= 0; --i) {
      src += "  } finally { s += " + std::to_string(i) + "; yield " +
          std::to_string(100 + i) + "; }\n";
    }
    src += "}\n";
    CompileFlags flags{};
    flags.directBCGen = true;
    auto [prov, err] = BCProviderFromSrc::create(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "deep_fin.js")),
        "deep_fin.js",
        {},
        flags);
    ASSERT_NE(prov, nullptr) << err;
    uint32_t maxFuncBytes = 0;
    for (uint32_t i = 0; i < prov->getFunctionCount(); ++i) {
      maxFuncBytes = std::max(
          maxFuncBytes, prov->getFunctionHeader(i).getBytecodeSizeInBytes());
    }
    EXPECT_GT(maxFuncBytes, 0u);
    EXPECT_LT(maxFuncBytes, 8192u);
  }
}

TEST(DirectInfraTest, NativeGeneratorBatchRollbackAndFuncIDReuse) {
  resetDirectBatchStatsForTest();
  const std::string pad600(500, 'p');
  const std::string src =
      "function P(a) {\n"
      "  let x = a + 1;\n"
      "  const pad1 = '" +
      pad600 +
      "';\n"
      "  function* C1(k) { 'show source';\n"
      "    switch (k) {\n"
      "      case 's0': yield 0; break; case 's1': yield 1; break;\n"
      "      case 's2': yield 2; break; case 's3': yield 3; break;\n"
      "      case 's4': yield 4; break; case 's5': yield 5; break;\n"
      "      case 's6': yield 6; break; case 's7': yield 7; break;\n"
      "      case 's8': yield 8; break; case 's9': yield 9; break;\n"
      "    }\n"
      "    yield x + 10;\n"
      "  }\n"
      "  async function C2() { return y; let y = 1; }\n"
      "  return [C1, C2, pad1];\n"
      "}\n"
      "function P2(b) {\n"
      "  let y = b + 2;\n"
      "  const pad2 = '" +
      pad600 +
      "';\n"
      "  function* C3(k) { 'show source';\n"
      "    switch (k) {\n"
      "      case 'a0': yield 0; break; case 'a1': yield 1; break;\n"
      "      case 'a2': yield 2; break; case 'a3': yield 3; break;\n"
      "      case 'a4': yield 4; break; case 'a5': yield 5; break;\n"
      "      case 'a6': yield 6; break; case 'a7': yield 7; break;\n"
      "      case 'a8': yield 8; break; case 'a9': yield 9; break;\n"
      "    }\n"
      "    yield y + 30;\n"
      "  }\n"
      "  return [C3, pad2];\n"
      "}\n";

  CompileFlags flags{};
  flags.lazy = true;
  flags.debug = true;
  flags.enableTDZ = true;
  flags.enableES6BlockScoping = true;
  flags.directBCGen = true;
  // Threshold > C1/C3 (~360 B) and < P/P2 (> 600 B) so P/P2 are lazy while
  // C1/C3 compile eagerly and actually allocate a StringSwitchImm index!
  flags.preemptiveFileCompilationThreshold = 100;
  flags.preemptiveFunctionCompilationThreshold = 550;

  auto [baseProvider, err] = createBCProviderFromSrc(
      std::make_unique<OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(src, "native_rollback.js")),
      "native_rollback.js",
      {},
      flags);
  ASSERT_NE(baseProvider, nullptr) << err;
  auto *provider = llvh::cast<BCProviderFromSrc>(baseProvider.get());
  BytecodeModule &bm = *provider->getBytecodeModule();
  ASSERT_TRUE(bm.isDirectMode());

  uint32_t pID = UINT32_MAX;
  uint32_t p2ID = UINT32_MAX;
  for (uint32_t i = 1; i < bm.getNumFunctions(); ++i) {
    const BytecodeFunction &fn = bm.getFunction(i);
    ASSERT_TRUE(fn.isLazy());
    llvh::StringRef name = fn.getDirectMeta()->originalName.isValid()
        ? fn.getDirectMeta()->originalName.str()
        : llvh::StringRef("");
    if (name == "P")
      pID = i;
    else if (name == "P2")
      p2ID = i;
  }
  ASSERT_NE(pID, UINT32_MAX);
  ASSERT_NE(p2ID, UINT32_MAX);

  const uint32_t numFuncsBefore = bm.getNumFunctions();
  const size_t numSourcesBefore = bm.getFunctionSourceTable().size();
  const size_t debugDataBefore = bm.getDebugInfo().viewData().size();
  const uint32_t litValBefore = bm.getLiteralValueBufferSize();
  const uint32_t objKeyBefore = bm.getObjectKeyBufferSize();
  const uint32_t objShapeBefore = bm.getObjectShapeTableSize();
  const uint32_t strSwitchBefore = bm.getNumStringSwitchImmInstrs();

  auto [okP, errP] = compileLazyFunction(provider, pID);
  EXPECT_FALSE(okP);
  EXPECT_NE(errP.find("TDZ"), std::string::npos) << errP.str();
  EXPECT_EQ(bm.getNumFunctions(), numFuncsBefore);
  EXPECT_EQ(bm.getFunctionSourceTable().size(), numSourcesBefore);
  EXPECT_EQ(bm.getDebugInfo().viewData().size(), debugDataBefore);
  EXPECT_EQ(bm.getLiteralValueBufferSize(), litValBefore);
  EXPECT_EQ(bm.getObjectKeyBufferSize(), objKeyBefore);
  EXPECT_EQ(bm.getObjectShapeTableSize(), objShapeBefore);
  EXPECT_EQ(bm.getNumStringSwitchImmInstrs(), strSwitchBefore);
  EXPECT_TRUE(bm.getFunction(pID).isLazy());
  EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);

  auto [okP2, errP2] = compileLazyFunction(provider, p2ID);
  ASSERT_TRUE(okP2) << errP2.str();
  EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);
  // P2 adds C3 outer + C3 inner reusing C1's rolled-back funcIDs, and C3's
  // eager 10-case string switch proves the same body size eagerly allocates
  // StringSwitchImm (so C1 did too before rollback!).
  EXPECT_EQ(bm.getNumFunctions(), numFuncsBefore + 2u);
  EXPECT_EQ(bm.getNumStringSwitchImmInstrs(), strSwitchBefore + 1u);
}

TEST(DirectInfraTest, NativeGeneratorZeroFallbackCompileProof) {
  auto guard = llvh::make_scope_exit([]() {
#ifndef NDEBUG
    setFailOnFallbackRootIndexForTest(llvh::None);
#endif
    resetDirectBatchStatsForTest();
  });
  resetDirectBatchStatsForTest();
#ifndef NDEBUG
  setFailOnFallbackRootIndexForTest(0);
#endif

  const std::string src = R"JS(
    function* syncGen(a = 1) {
      var pad = "padding so lazy mode produces a lazy stub for syncGen";
      var pad2 = "more padding for syncGen lazy stub threshold check";
      void (pad + pad2);
      yield a;
      yield* [2, 3];
    }
    async function asyncFn(x) {
      var pad = "padding so lazy mode produces a lazy stub for asyncFn";
      var pad2 = "more padding for asyncFn lazy stub threshold check";
      void (pad + pad2);
      for await (const v of [x]) return await v;
    }
    async function* asyncGen(x) {
      var pad = "padding so lazy mode produces a lazy stub for asyncGen";
      var pad2 = "more padding for asyncGen lazy stub threshold check";
      void (pad + pad2);
      yield await x;
    }
  )JS";

  for (bool lazy : {false, true}) {
    resetDirectBatchStatsForTest();
    CompileFlags flags{};
    flags.directBCGen = true;
    flags.enableAsyncGenerators = true;
    flags.enableTDZ = true;
    flags.enableES6BlockScoping = true;
    flags.lazy = lazy;
    flags.preemptiveFileCompilationThreshold = 0;
    flags.preemptiveFunctionCompilationThreshold = 0;

    auto [baseProv, err] = createBCProviderFromSrc(
        std::make_unique<OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "zero_fallback.js")),
        "zero_fallback.js",
        {},
        flags);
    ASSERT_NE(baseProv, nullptr) << err;
    auto *prov = llvh::cast<BCProviderFromSrc>(baseProv.get());
    BytecodeModule &bm = *prov->getBytecodeModule();
    ASSERT_TRUE(bm.isDirectMode());
    EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);

    if (lazy) {
      uint32_t lazyCount = 0;
      uint32_t initialFuncs = bm.getNumFunctions();
      for (uint32_t id = 1; id < initialFuncs; ++id) {
        if (bm.getFunction(id).isLazy()) {
          ++lazyCount;
          auto [ok, lerr] = compileLazyFunction(prov, id);
          ASSERT_TRUE(ok) << lerr.str();
          EXPECT_FALSE(bm.getFunction(id).isLazy());
        }
      }
      EXPECT_GE(lazyCount, 3u);
      EXPECT_EQ(getDirectBatchStatsForTest().fallbackReservations, 0u);
    }
  }
}

} // namespace

#endif // HERMES_ENABLE_DIRECT_BCGEN
