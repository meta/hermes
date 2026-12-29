/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "llvh/Support/raw_ostream.h"

#include "hermes/BCGen/HBC/BCProvider.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/BytecodeDisassembler.h"
#include "hermes/BCGen/HBC/BytecodeStream.h"
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/BCGen/HBC/Passes.h"
#include "hermes/BCGen/HBC/SimpleBytecodeBuilder.h"
#include "hermes/BCGen/HBC/UniquingStringLiteralTable.h"
#include "hermes/BCGen/Lowering.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/SourceMap/SourceMapGenerator.h"
#include "hermes/Support/Buffer.h"

#include "TestHelpers.h"

#include "gtest/gtest.h"

#include <initializer_list>

#define DEBUG_TYPE "hbc-unittests"

using llvh::dbgs;

using namespace hermes;
using namespace hermes::hbc;

namespace {

class VectorBuffer : public Buffer {
 public:
  VectorBuffer(std::vector<uint8_t> buffer) : vec_(std::move(buffer)) {
    data_ = reinterpret_cast<const uint8_t *>(vec_.data());
    size_ = vec_.size();
  }

 private:
  std::vector<uint8_t> vec_;
};

TEST(HBCBytecodeGen, ArrayBufferTest) {
  auto src = R"(
var arr = [1, true, false, null, null, 'abc']
)";
  auto BM = bytecodeModuleForSource(src);
  ASSERT_EQ(BM->getLiteralValueBufferSize(), 11u);
}

TEST(HBCBytecodeGen, ObjectBufferTest) {
  auto src = R"(
var obj = {a:1, b:2, c:3};
)";
  // Need to optimize to populate the object buffer.
  auto BM = bytecodeModuleForSource(
      src, BytecodeGenerationOptions::defaults(), /* optimize */ true);
  ASSERT_EQ(BM->getObjectKeyBufferSize(), 7u);
  ASSERT_EQ(BM->getLiteralValueBufferSize(), 13u);
}

TEST(HBCBytecodeGen, SmallFuncHeaderOffsetTest) {
  // Ensure the roundtrip survives.
  SmallFuncHeader small{0xdeadbeef};
  ASSERT_EQ(small.getLargeHeaderOffset(), 0xdeadbeef);
}

// For the following 'easy' tests, exact duplicate literals are used. These will
// always be de-duplicated, so we don't have to turn optimizations on.
TEST(HBCBytecodeGen, EasyArrayDedupBufferTest) {
  auto singleArrCode = R"(
var arr = [1, null, undefined, 9n, 'hi', {}, Symbol('sym')];
)";
  auto dupArrCode = R"(
var arr1 = [1, null, undefined, 9n, 'hi', {}, Symbol('sym')];
var arr2 = [1, null, undefined, 9n, 'hi', {}, Symbol('sym')];
var arr3 = [1, null, undefined, 9n, 'hi', {}, Symbol('sym')];
var arr4 = [1, null, undefined, 9n, 'hi', {}, Symbol('sym')];
var s = arr1[0] + arr2[0] + arr3[0] + arr4[0];
)";
  auto singleArrBM = bytecodeModuleForSource(singleArrCode);
  auto manyArrBM = bytecodeModuleForSource(dupArrCode);
  // If de-duplication is working correctly, the amount of space that a single
  // array literal takes up should be the same amount of space that N identical
  // array literals take up.
  ASSERT_EQ(
      singleArrBM->getLiteralValueBufferSize(),
      manyArrBM->getLiteralValueBufferSize());
}

TEST(HBCBytecodeGen, EasyObjectDedupBufferTest) {
  auto singleObjCode = R"(
var obj = {a:1, b:null, c:undefined, d:9n, e:'hi', f:{}, g:Symbol('sym')};
)";
  auto dupObjsCode = R"(
var obj1 = {a:1, b:null, c:undefined, d:9n, e:'hi', f:{}, g:Symbol('sym')};
var obj2 = {a:1, b:null, c:undefined, d:9n, e:'hi', f:{}, g:Symbol('sym')};
var obj3 = {a:1, b:null, c:undefined, d:9n, e:'hi', f:{}, g:Symbol('sym')};
var obj4 = {a:1, b:null, c:undefined, d:9n, e:'hi', f:{}, g:Symbol('sym')};
var s = obj1.a + obj2.a + obj3.a + obj4.a;
)";
  auto singleObjBM = bytecodeModuleForSource(singleObjCode);
  auto dedupBM = bytecodeModuleForSource(dupObjsCode);
  // If de-duplication is working correctly, the amount of space that a single
  // object literal takes up should be the same amount of space that N identical
  // object literals take up.
  ASSERT_EQ(
      singleObjBM->getObjectKeyBufferSize(), dedupBM->getObjectKeyBufferSize());
  ASSERT_EQ(
      singleObjBM->getLiteralValueBufferSize(),
      dedupBM->getLiteralValueBufferSize());
}

// For the next 'hard' tests, the literals are not exact duplicates. If
// optimizations are off, we will simply give up there and not perform any
// de-duplications. However, if optimizations are on, then we perform a more
// advanced algorithm for de-duplicating, which will result in a smaller buffer
// size.
TEST(HBCBytecodeGen, HardArrayDedupBufferTest) {
  auto almostDupCode = R"(
var arr1 = [false,                  true, null, 'hi', null, true, false, 'bye'];
var arr2 = ['diff', 4, 5, 6, false, true, null, 'hi', null, true, false, 'bye'];
var s = arr1[0] + arr2[1];
)";
  auto dupBM = bytecodeModuleForSource(almostDupCode);
  auto dedupOpts = BytecodeGenerationOptions::defaults();
  dedupOpts.optimizationEnabled = true;
  auto dedupBM = bytecodeModuleForSource(almostDupCode, dedupOpts);
  // The bytecode module which performed optimizations should have a smaller
  // buffer size than the one that didn't.
  ASSERT_LT(
      dedupBM->getLiteralValueBufferSize(), dupBM->getLiteralValueBufferSize());
}

TEST(HBCBytecodeGen, HardObjectDedupBufferTest) {
  auto almostDupCode = R"(
var obj1 = {a:10,b:11,c:12,1:null,2:true,3:false};
var obj2 = {a:10,b:11,c:12};
var s = obj1.a + obj2.a;
)";
  auto dedupOpts = BytecodeGenerationOptions::defaults();
  auto dupBM =
      bytecodeModuleForSource(almostDupCode, dedupOpts, /* optimize */ true);
  dedupOpts.optimizationEnabled = true;
  auto dedupBM =
      bytecodeModuleForSource(almostDupCode, dedupOpts, /* optimize */ true);
  // The bytecode module which performed optimizations should have a smaller
  // buffer size than the one that didn't.
  ASSERT_LT(dedupBM->getObjectKeyBufferSize(), dupBM->getObjectKeyBufferSize());
  ASSERT_LT(
      dedupBM->getLiteralValueBufferSize(), dupBM->getLiteralValueBufferSize());
}

TEST(SpillRegisterTest, SpillsParameters) {
  auto Ctx = std::make_shared<Context>();
  Module M(Ctx);
  IRBuilder builder(&M);

  auto *F = builder.createTopLevelFunction("global", true);
  auto *BB = builder.createBasicBlock(F);
  builder.setInsertionBlock(BB);
  auto *undef = builder.getLiteralUndefined();
  auto *emptySen = builder.getEmptySentinel();

  // Create a 200 LoadConstInsts, requiring 200 registers
  std::vector<Value *> values;
  for (int i = 0; i < 200; i++) {
    values.push_back(builder.createLIRLoadConstInst(undef));
  }
  // Use them in a call to require 200 parameter registers.
  builder.createCallInst(
      undef, emptySen, false, emptySen, undef, undef, values);
  builder.createReturnInst(undef);

  HVMRegisterAllocator RA(F);
  auto PO = postOrderAnalysis(F);
  llvh::SmallVector<BasicBlock *, 16> order(PO.rbegin(), PO.rend());
  RA.allocate(order);

  PassManager PM;
  PM.addPass(new LowerCalls());
  // Due to Mov elimination, many LoadConstInsts will be reallocated
  PM.addPass(new MovElimination(RA));
  PM.addPass(new SpillRegisters(RA));
  PM.run(F);

  // Ensure that spilling takes care of that
  for (auto &inst : *BB) {
    auto *load = llvh::dyn_cast<LIRLoadConstInst>(&inst);
    if (!load)
      continue;
    EXPECT_LT(RA.getRegister(load).getIndexInClass(), 256u);
  }
}

TEST(SpillRegisterTest, NoStoreUnspilling) {
  auto Ctx = std::make_shared<Context>();
  Module M(Ctx);
  IRBuilder builder(&M);

  auto *F = builder.createTopLevelFunction("global", true);
  auto *BB = builder.createBasicBlock(F);
  builder.setInsertionBlock(BB);

  // Create a simple store
  auto *store = builder.createStorePropertyInst(
      builder.getLiteralUndefined(),
      builder.getLiteralUndefined(),
      builder.getLiteralUndefined());
  builder.createReturnInst(builder.getLiteralUndefined());

  // Allocate that store to a high register
  HVMRegisterAllocator RA(F);
  auto PO = postOrderAnalysis(F);
  llvh::SmallVector<BasicBlock *, 16> order(PO.rbegin(), PO.rend());
  RA.allocate(order);
  RA.allocateParameterCount(256);
  RA.updateRegister(store, Register(RegClass::Other, 256));

  // Ensure that spilling doesn't insert any additional instructions
  unsigned sizeBefore = BB->size();
  PassManager PM;
  PM.addPass(new SpillRegisters(RA));
  PM.run(F);
  EXPECT_EQ(sizeBefore, BB->size());
}

TEST(SpillRegisterTest, CreateClassSpillsOutputAfterHomeObject) {
  auto Ctx = std::make_shared<Context>();
  Module M(Ctx);
  IRBuilder builder(&M);

  auto *F = builder.createTopLevelFunction("global", true);
  auto *BB = builder.createBasicBlock(F);
  builder.setInsertionBlock(BB);

  // Create a minimal base class instruction. Its instruction result is the
  // constructor, and its home-object output is written through an AllocStack.
  auto *varScope = builder.createVariableScope(nullptr);
  auto *scope =
      builder.createCreateScopeInst(varScope, builder.getLiteralUndefined());
  auto *constructor = builder.createFunction(
      "C", Function::DefinitionKind::ES6BaseConstructor, true);
  auto *homeObject =
      builder.createAllocStackInst("homeObject", Type::createObject());
  auto *createClass = builder.createCreateClassInst(
      scope, constructor, builder.getEmptySentinel(), homeObject);
  builder.createReturnInst(createClass);

  HVMRegisterAllocator RA(F);
  auto PO = postOrderAnalysis(F);
  llvh::SmallVector<BasicBlock *, 16> order(PO.rbegin(), PO.rend());
  RA.allocate(order);
  RA.allocateParameterCount(256);

  // Reproduce the problematic allocation shape: both CreateClass outputs are
  // assigned to the same high register, so SpillRegisters must preserve the
  // instruction's write order when it inserts post-instruction stores.
  Register spilledReg(RegClass::Other, 256);
  RA.updateRegister(createClass, spilledReg);
  RA.updateRegister(homeObject, spilledReg);

  PassManager PM;
  PM.addPass(new SpillRegisters(RA));
  PM.run(F);

  auto *homeObjectSpill =
      llvh::cast<LIRSpillMovInst>(createClass->getHomeObjectOutput());
  std::vector<LIRSpillMovInst *> spillStores;
  bool afterCreateClass = false;
  // Collect the high-register stores emitted after CreateClass. Other
  // LIRSpillMovInsts can be low-register loads before the instruction.
  for (auto &inst : *BB) {
    if (&inst == createClass) {
      afterCreateClass = true;
      continue;
    }
    if (!afterCreateClass) {
      continue;
    }

    auto *spill = llvh::dyn_cast<LIRSpillMovInst>(&inst);
    if (spill &&
        !SpillRegisters::isShort(
            RA.getHVMRegisterIndex(RA.getRegister(spill)))) {
      spillStores.push_back(spill);
    }
  }

  ASSERT_EQ(2u, spillStores.size());
  EXPECT_EQ(RA.getRegister(spillStores[0]), RA.getRegister(spillStores[1]));
  EXPECT_FALSE(
      SpillRegisters::isShort(
          RA.getHVMRegisterIndex(RA.getRegister(spillStores[0]))));
  // The home object must be stored first and the constructor last, matching the
  // bytecode interpreter's behavior when the two outputs alias.
  EXPECT_EQ(homeObjectSpill, spillStores[0]->getValue());
  EXPECT_EQ(createClass, spillStores[1]->getValue());
}

TEST(HBCBytecodeGen, BytecodeFields) {
  std::string error;
  auto bytecode = bytecodeForSource("print('Hello World');");
  ConstBytecodeFileFields fields;
  bool populated = fields.populateFromBuffer(bytecode, &error);
  ASSERT_TRUE(populated);
  ASSERT_TRUE(error.empty());
  EXPECT_EQ(fields.header->magic, hbc::MAGIC);
  ASSERT_EQ(fields.functionHeaders.size(), 1); // global function
  // Three functions:  print, 'Hello World', file name
  ASSERT_EQ(fields.stringTableEntries.size(), 3);
  ASSERT_TRUE(fields.literalValueBuffer.empty());
  ASSERT_TRUE(fields.regExpTable.empty());
  ASSERT_TRUE(fields.regExpStorage.empty());
}

TEST(HBCBytecodeGen, BytecodeFieldsFail) {
  std::string error;
  std::vector<uint8_t> bytecode = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  ConstBytecodeFileFields fields;
  bool populated = fields.populateFromBuffer(bytecode, &error);
  EXPECT_FALSE(populated);
  EXPECT_FALSE(error.empty());
}

TEST(HBCBytecodeGen, SerializeBytecodeOptions) {
  BytecodeGenerationOptions opts = BytecodeGenerationOptions::defaults();
  opts.staticBuiltinsEnabled = false;
  auto bytecodeVecDefault = bytecodeForSource("print('hello world');", opts);
  opts.staticBuiltinsEnabled = true;
  auto bytecodeVecStaticBuiltins =
      bytecodeForSource("print('hello world');", opts);

  auto bytecodeDefault = hbc::BCProviderFromBuffer::createBCProviderFromBuffer(
                             std::make_unique<VectorBuffer>(bytecodeVecDefault))
                             .first;
  auto bytecodeStaticBuiltins =
      hbc::BCProviderFromBuffer::createBCProviderFromBuffer(
          std::make_unique<VectorBuffer>(bytecodeVecStaticBuiltins))
          .first;
  ASSERT_TRUE(bytecodeDefault);
  ASSERT_TRUE(bytecodeStaticBuiltins);
  EXPECT_FALSE(bytecodeDefault->getBytecodeOptions().getStaticBuiltins());
  EXPECT_TRUE(bytecodeStaticBuiltins->getBytecodeOptions().getStaticBuiltins());
}

TEST(HBCBytecodeGen, HasIRCompilerTrue) {
  EXPECT_TRUE(hbc::hasIRCompiler());
}

// A provider compiled from source keeps its compilation data (the SemContext,
// and the IR Module or, with DirectBCGen, the AST Context) only when it can
// compile more code later: with full debug info or lazy compilation.
TEST(HBCBytecodeGen, KeepsCompilationDataOnlyWhenNeeded) {
  // Compile with \p flags and check that the data is kept iff \p keep.
  auto check = [](const hbc::CompileFlags &flags, bool keep, const char *what) {
    auto [provider, err] = hbc::BCProviderFromSrc::create(
        std::make_unique<StdStringBuffer>(
            std::string("function f() { return 1; } f();")),
        "keep.js",
        "",
        flags);
    ASSERT_TRUE(provider) << what << ": " << err;
    EXPECT_EQ(provider->getSemCtx() != nullptr, keep) << what;
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    EXPECT_EQ(provider->getASTContext() != nullptr, keep) << what;
    EXPECT_EQ(provider->getBytecodeModule()->isDirectMode(), flags.directBCGen)
        << what;
    if (flags.directBCGen) {
      // DirectBCGen never builds an IR Module.
      EXPECT_EQ(provider->getModule(), nullptr) << what;
      return;
    }
#endif
    EXPECT_EQ(provider->getModule() != nullptr, keep) << what;
  };

  for (bool direct : {false, true}) {
#ifndef HERMES_ENABLE_DIRECT_BCGEN
    if (direct)
      continue;
#endif
    hbc::CompileFlags eager{};
    eager.directBCGen = direct;
    check(eager, false, direct ? "direct, eager" : "IR, eager");

    hbc::CompileFlags debug = eager;
    debug.debug = true;
    check(debug, true, direct ? "direct, debug" : "IR, debug");

    hbc::CompileFlags lazy = eager;
    lazy.lazy = true;
    lazy.preemptiveFileCompilationThreshold = 0;
    lazy.preemptiveFunctionCompilationThreshold = 0;
    check(lazy, true, direct ? "direct, lazy" : "IR, lazy");
  }
}

TEST(HBCBytecodeGen, SourceMapAndSingleFunctionDiagHandlerContract) {
  struct RawDiagCapture {
    std::vector<std::pair<llvh::SourceMgr::DiagKind, std::string>> entries;
    static void cb(const llvh::SMDiagnostic &d, void *ctx) {
      static_cast<RawDiagCapture *>(ctx)->entries.emplace_back(
          d.getKind(), d.getMessage().str());
    }
  };

  // Malformed source map: full message when diagHandler is null, diagnostic
  // delivered + "error" returned when diagHandler is supplied.
  {
    const char badSm[] = "{bad";
    llvh::StringRef badSmRef(badSm, sizeof(badSm));
    hbc::CompileFlags flags{};
    auto [p1, err1] = hbc::createBCProviderFromSrc(
        std::make_unique<StdStringBuffer>(std::string("1 + 2")),
        "sm.js",
        badSmRef,
        flags);
    EXPECT_EQ(p1, nullptr);
    EXPECT_EQ(err1, "Error parsing source map: 1:2:expected a string");

    RawDiagCapture cap;
    auto [p2, err2] = hbc::createBCProviderFromSrc(
        std::make_unique<StdStringBuffer>(std::string("1 + 2")),
        "sm.js",
        badSmRef,
        flags,
        "global",
        RawDiagCapture::cb,
        &cap);
    EXPECT_EQ(p2, nullptr);
    EXPECT_EQ(err2, "error");
    ASSERT_EQ(cap.entries.size(), 1u);
    EXPECT_EQ(cap.entries[0].first, llvh::SourceMgr::DK_Error);
    EXPECT_EQ(
        cap.entries[0].second,
        "Error parsing source map: 1:2:expected a string");
  }

  // requireSingleFunction: full message when diagHandler is null, diagnostic
  // delivered + "error" returned when diagHandler is supplied.
  {
    hbc::CompileFlags flags{};
    flags.requireSingleFunction = true;
    auto [p1, err1] = hbc::createBCProviderFromSrc(
        std::make_unique<StdStringBuffer>(std::string("1 + 2")),
        "single.js",
        "",
        flags);
    EXPECT_EQ(p1, nullptr);
    EXPECT_EQ(err1, "Invalid function expression");

    RawDiagCapture cap;
    auto [p2, err2] = hbc::createBCProviderFromSrc(
        std::make_unique<StdStringBuffer>(std::string("1 + 2")),
        "single.js",
        "",
        flags,
        "global",
        RawDiagCapture::cb,
        &cap);
    EXPECT_EQ(p2, nullptr);
    EXPECT_EQ(err2, "error");
    ASSERT_EQ(cap.entries.size(), 1u);
    EXPECT_EQ(cap.entries[0].first, llvh::SourceMgr::DK_Error);
    EXPECT_EQ(cap.entries[0].second, "Invalid function expression");
  }
}

} // end anonymous namespace
#undef DEBUG_TYPE
