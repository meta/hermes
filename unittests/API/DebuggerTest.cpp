/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifdef HERMES_ENABLE_DEBUGGER

#include <gtest/gtest.h>
#include <hermes/DebuggerAPI.h>
#include <hermes/hermes.h>
#include <memory>

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/BytecodeStream.h"
#include "hermes/BCGen/HBC/DebugInfo.h"
#ifdef HERMES_ENABLE_DIRECT_BCGEN
#include "hermes/BCGen/HBC/DirectBCGen.h"
#include "hermes/BCGen/HBC/DirectMeta.h"
#endif
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/BCGen/HBC/SimpleBytecodeBuilder.h"
#include "hermes/Inst/Inst.h"
#include "hermes/Inst/InstDecode.h"
#include "hermes/Support/MemoryBuffer.h"
#include "hermes/VM/Callable.h"
#include "hermes/VM/CodeBlock.h"
#include "hermes/VM/Debugger/Debugger.h"
#include "hermes/VM/JSObject.h"
#include "hermes/VM/Runtime.h"
#include "hermes/VM/RuntimeModule.h"

#include <llvh/ADT/ScopeExit.h>
#include <llvh/Support/raw_ostream.h>

using namespace facebook::hermes;
using namespace facebook::hermes::debugger;

struct TestEventObserver : public debugger::EventObserver {
  std::vector<PauseReason> pauseReasons;
  std::vector<StackTrace> stackTraces;
  std::vector<LexicalInfo> lexicalInfos;
  std::vector<std::string> thrownValueStrings;
  bool useCaptureStackTrace = false;

  Command didPause(Debugger &debugger) override {
    auto &state = debugger.getProgramState();
    pauseReasons.push_back(state.getPauseReason());
    if (useCaptureStackTrace) {
      stackTraces.push_back(debugger.captureStackTrace());
    } else {
      stackTraces.push_back(state.getStackTrace());
    }

    auto &stackTrace = stackTraces.back();
    uint32_t frameCount = stackTrace.callFrameCount();
    for (uint32_t i = 0; i < frameCount; i++) {
      lexicalInfos.push_back(debugger.getProgramState().getLexicalInfo(i));
    }

    thrownValueStrings.push_back(
        debugger.getThrownValue().toString(*runtime_).utf8(*runtime_));

    return Command::continueExecution();
  }

  void setRuntime(std::shared_ptr<HermesRuntime> runtime) {
    runtime_ = runtime;
  }

 private:
  std::shared_ptr<HermesRuntime> runtime_;
};

struct DebuggerAPITest : public ::testing::Test {
  void eval(const std::string &code) {
    rt->global().getPropertyAsFunction(*rt, "eval").call(*rt, code);
  }

  std::shared_ptr<HermesRuntime> rt;
  TestEventObserver observer;

  DebuggerAPITest() : rt(makeHermesRuntime()) {
    rt->getDebugger().setEventObserver(&observer);
    observer.setRuntime(rt);
  }
};

TEST_F(DebuggerAPITest, SetAgentTest) {
  // A basic test that exercises setting the debugger event observer by virtue
  // of running the DebuggerAPITest constructor.
}

TEST_F(DebuggerAPITest, BasicPauseTest) {
  // Test that a basic Pause scenario works.
  eval("var x = 5; debugger; x=8; debugger;");
  EXPECT_EQ(
      std::vector<PauseReason>(
          {PauseReason::DebuggerStatement, PauseReason::DebuggerStatement}),
      observer.pauseReasons);
}

TEST_F(DebuggerAPITest, SingleFrameStackTraceTest) {
  using namespace facebook;

  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);

  jsi::Function nativeThrower = jsi::Function::createFromHostFunction(
      *rt,
      jsi::PropNameID::forAscii(*rt, "nativeThrower"),
      0,
      [](jsi::Runtime &rt,
         const jsi::Value &thisVal,
         const jsi::Value *args,
         size_t count) -> jsi::Value {
        throw jsi::JSINativeException("NativeException");
      });
  rt->global().setProperty(*rt, "nativeThrower", nativeThrower);

  jsi::Function caller = jsi::Function::createFromHostFunction(
      *rt,
      jsi::PropNameID::forAscii(*rt, "caller"),
      0,
      [](jsi::Runtime &rt,
         const jsi::Value &thisVal,
         const jsi::Value *args,
         size_t count) -> jsi::Value {
        jsi::Function jsThrower =
            rt.global().getPropertyAsFunction(rt, "jsThrower");
        return jsThrower.call(rt);
      });
  rt->global().setProperty(*rt, "caller", caller);

  eval(
      "globalThis.jsThrower = function jsThrower() { throw 1; };\n"
      "globalThis.tester = function tester() {"
      "  try { throw 2; }"
      "  catch (e) { caller(); } };"
      "");

  jsi::Function tester =
      rt->global().getProperty(*rt, "tester").asObject(*rt).asFunction(*rt);
  try {
    tester.call(*rt);
  } catch (jsi::JSIException &) {
    try {
      tester.call(*rt);
    } catch (jsi::JSError &err) {
      EXPECT_EQ(1, err.value().getNumber());
    }
  }

  ASSERT_EQ(
      std::vector<PauseReason>(
          {PauseReason::Exception,
           PauseReason::Exception,
           PauseReason::Exception}),
      observer.pauseReasons);

  ASSERT_EQ(3, observer.stackTraces[2].callFrameCount());
  ASSERT_EQ(
      "jsThrower", observer.stackTraces[2].callFrameForIndex(0).functionName);
  ASSERT_EQ(
      "(native)", observer.stackTraces[2].callFrameForIndex(1).functionName);
  ASSERT_EQ(
      "tester", observer.stackTraces[2].callFrameForIndex(2).functionName);
}

TEST_F(DebuggerAPITest, ExceptionDetailsFromDidPauseTest) {
  using namespace facebook;

  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);

  try {
    eval(R"(
      try {
        throw new Error('test');
      } catch (e) {
        throw 123;
      }
    )");
  } catch (jsi::JSError &err) {
    EXPECT_EQ(123, err.value().getNumber());
  }

  ASSERT_EQ(
      std::vector<PauseReason>(
          {PauseReason::Exception, PauseReason::Exception}),
      observer.pauseReasons);

  ASSERT_EQ(
      std::vector<std::string>({"Error: test", "123"}),
      observer.thrownValueStrings);
}

TEST_F(DebuggerAPITest, GetEmptyThownValueTest) {
  using namespace facebook;

  // Before execution
  EXPECT_TRUE(rt->getDebugger().getThrownValue().isUndefined());

  eval(R"(
    debugger;

    try {
      throw new Error('test');
    } catch (e) {
      debugger;
    }

    debugger;
  )");

  // During execution: before throwing, while catching, and after try/catch
  ASSERT_EQ(
      std::vector<std::string>({"undefined", "undefined", "undefined"}),
      observer.thrownValueStrings);

  // After execution
  EXPECT_TRUE(rt->getDebugger().getThrownValue().isUndefined());
}

TEST_F(DebuggerAPITest, CaptureStackTraceTest) {
  auto setCaptureStackTraceFlag =
      llvh::make_scope_exit([this] { observer.useCaptureStackTrace = false; });
  using namespace facebook;

  // Make sure when we're not in the interpreter loop, captureStackTrace() works
  // and just return 0 call frames.
  StackTrace stackTrace = rt->getDebugger().captureStackTrace();
  ASSERT_EQ(stackTrace.callFrameCount(), 0);

  jsi::Function captureStackTrace = jsi::Function::createFromHostFunction(
      *rt,
      jsi::PropNameID::forAscii(*rt, "captureStackTrace"),
      0,
      [&stackTrace](
          jsi::Runtime &runtime, const jsi::Value &, const jsi::Value *, size_t)
          -> jsi::Value {
        stackTrace = static_cast<HermesRuntime &>(runtime)
                         .getDebugger()
                         .captureStackTrace();
        return jsi::Value::undefined();
      });
  rt->global().setProperty(*rt, "captureStackTrace", captureStackTrace);

  // Test for using captureStackTrace from a HostFunction
  eval(R"(
    function level4() {
      captureStackTrace();      // line 3
    }

    function level3() {
      level4(...arguments);     // line 7
    }

    function level2() {
      level3.call();            // line 11
    }

    function level1() {
      var lvl2 = level2.bind();
      lvl2();                   // line 16
    }

    level1();                   // line 19
  )");

  ASSERT_EQ(stackTrace.callFrameCount(), 9);

  uint32_t frameIndex = 0;

  // Even though the JavaScript looks like it should have the top frame being
  // the level3() function, the top call frame is actually a
  // FinalizedNativeFunction corresponding to the HostFunction. It'll be
  // displayed as "(native)".
  CallFrameInfo frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "(native)");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, kInvalidLocation);
  ASSERT_EQ(frame.location.line, kInvalidLocation);

  // Next 2 frames are for the `level4(...arguments)` call. This causes the
  // JSFunction to be called through hermesBuiltinApply, which creates an
  // additional native call frame.
  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level4");
  ASSERT_EQ(frame.location.fileName, "");
  // Capture the fileId from the first JS frame - don't hardcode it since
  // internal modules may be added/removed.
  uint32_t firstEvalFileId = frame.location.fileId;
  ASSERT_NE(firstEvalFileId, kInvalidLocation);
  ASSERT_EQ(frame.location.line, 3);
  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "(native)");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, kInvalidLocation);
  ASSERT_EQ(frame.location.line, kInvalidLocation);

  // Next 2 frames are for the `level3.call()` call. This causes the JSFunction
  // to be called through functionPrototypeCall, which creates an additional
  // native call frame.
  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level3");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, firstEvalFileId);
  ASSERT_EQ(frame.location.line, 7);
  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "(native)");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, kInvalidLocation);
  ASSERT_EQ(frame.location.line, kInvalidLocation);

  // This is for the `lvl2()` BoundFuntion call after creating the bound
  // function via function.prototype.bind. This doesn't create additional native
  // call frame, but it does have the characteristic that it has a null
  // savedCodeBlock. This is handled in getStackTrace() when getting savedIP and
  // savedCodeBlock to properly transition to the correct CodeBlock for the
  // "level1" frame.
  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level2");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, firstEvalFileId);
  ASSERT_EQ(frame.location.line, 11);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level1");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, firstEvalFileId);
  ASSERT_EQ(frame.location.line, 16);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "eval");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, firstEvalFileId);
  ASSERT_EQ(frame.location.line, 19);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "(native)");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, kInvalidLocation);
  ASSERT_EQ(frame.location.line, kInvalidLocation);

  // Test for using captureStackTrace while in didPause()
  observer.useCaptureStackTrace = true;
  eval(R"(
    function level3() {
      debugger;            // line 3
    }

    function level2() {
      level3();            // line 7
    }

    function level1() {
      level2();            // line 11
    }

    level1();              // line 14
  )");

  stackTrace = observer.stackTraces[0];

  frameIndex = 0;

  // When called from didPause() due to the debugger; statement, there isn't an
  // extra indirection like the HostFunction case. The top frame is the level3()
  // call frame.
  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level3");
  ASSERT_EQ(frame.location.fileName, "");
  // Capture the fileId for this eval - it should be different from
  // firstEvalFileId since this is a new eval.
  uint32_t secondEvalFileId = frame.location.fileId;
  ASSERT_NE(secondEvalFileId, kInvalidLocation);
  ASSERT_NE(secondEvalFileId, firstEvalFileId);
  ASSERT_EQ(frame.location.line, 3);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level2");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, secondEvalFileId);
  ASSERT_EQ(frame.location.line, 7);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "level1");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, secondEvalFileId);
  ASSERT_EQ(frame.location.line, 11);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "eval");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, secondEvalFileId);
  ASSERT_EQ(frame.location.line, 14);

  frame = stackTrace.callFrameForIndex(frameIndex++);
  ASSERT_EQ(frame.functionName, "(native)");
  ASSERT_EQ(frame.location.fileName, "");
  ASSERT_EQ(frame.location.fileId, kInvalidLocation);
  ASSERT_EQ(frame.location.line, kInvalidLocation);
}

TEST_F(DebuggerAPITest, GetLoadedScriptsTest) {
  // Don't use the member runtime, as we don't want to
  // trigger the observer on script loads.
  std::unique_ptr<HermesRuntime> runtime = makeHermesRuntime(
      ((hermes::vm::RuntimeConfig::Builder())
           .withCompilationMode(
               hermes::vm::CompilationMode::ForceLazyCompilation)
           .build()));

  auto scripts = runtime->getDebugger().getLoadedScripts();
  EXPECT_EQ(scripts.size(), 0);

  runtime->global()
      .getPropertyAsFunction(*runtime, "eval")
      .call(*runtime, "var x = 1;");
  scripts = runtime->getDebugger().getLoadedScripts();
  EXPECT_EQ(scripts.size(), 1);
  EXPECT_EQ(scripts[0].line, 1);
  EXPECT_EQ(scripts[0].column, 1);
  EXPECT_EQ(scripts[0].fileName, "");

  bool foundJavaScript = false;
  bool foundTestJs = false;
  // Use a script containing a function (in combination with forced lazy
  // compilation in the test setup) to cause multiple runtime modules for this
  // single script, allowing this test to verify we don't get duplicate
  // results.
  runtime->debugJavaScript("(function(){var x = 2;})()", "Test.js", {});
  scripts = runtime->getDebugger().getLoadedScripts();
  EXPECT_EQ(scripts.size(), 2);
  for (auto script : scripts) {
    if (script.fileName == "") {
      EXPECT_EQ(script.line, 1);
      EXPECT_EQ(script.column, 1);
      foundJavaScript = true;
    } else if (script.fileName == "Test.js") {
      EXPECT_EQ(script.line, 1);
      EXPECT_EQ(script.column, 1);
      foundTestJs = true;
    }
  }
  EXPECT_TRUE(foundJavaScript);
  EXPECT_TRUE(foundTestJs);

  bool foundGC = false;
  bool foundAfterGC = false;
  runtime->debugJavaScript("gc();", "gc.js", {});
  runtime->debugJavaScript("var y = 1;", "after-gc.js", {});
  scripts = runtime->getDebugger().getLoadedScripts();
  // The 2 scripts prior to gc(); got cleaned up
  EXPECT_EQ(scripts.size(), 2);
  for (auto script : scripts) {
    if (script.fileName == "gc.js") {
      foundGC = true;
    } else if (script.fileName == "after-gc.js") {
      foundAfterGC = true;
    }
  }
  EXPECT_TRUE(foundGC);
  EXPECT_TRUE(foundAfterGC);
}

// Regression test: the source passed to Runtime::run must not be borrowed when
// the compiled module retains its source buffer, which it does under the
// debugger (full debug info). Here the source string is destroyed right after
// debugJavaScript returns. A later by-line breakpoint resolution walks every
// runtime module's source; with eager compilation this used to borrow the
// source string, so the read hit freed memory (ASan: heap-use-after-free in
// SourceErrorManager::findForCoordsImpl). The buffer must own its bytes.
TEST_F(DebuggerAPITest, RunDoesNotBorrowTransientSourceTest) {
  // Force eager compilation so Runtime::run takes the (previously) borrowing
  // path; lazy compilation already copied the source.
  std::unique_ptr<HermesRuntime> runtime = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withCompilationMode(
              hermes::vm::CompilationMode::ForceEagerCompilation)
          .build());

  {
    // Heap-allocated (non-SSO) source that is freed at the end of this scope,
    // immediately after compilation completes.
    std::string transientSource =
        "function foo() {\n  var x = 1;\n  return x;\n}\nfoo();\n";
    runtime->debugJavaScript(transientSource, "transient.js", {});
  }

  // Resolving a by-line breakpoint (no column) walks each module's source via
  // findSMRangeForLine; if the module borrowed the now-freed source, this reads
  // freed memory. With the fix the buffer is owned, so this is safe.
  SourceLocation loc;
  loc.line = 3; // 'return x;'
  runtime->getDebugger().setBreakpoint(loc);

  // Reaching here without an ASan failure is the assertion; also confirm the
  // runtime is still usable.
  EXPECT_EQ(
      7,
      runtime->global()
          .getPropertyAsFunction(*runtime, "eval")
          .call(*runtime, "3 + 4")
          .asNumber());
}

TEST_F(DebuggerAPITest, GetScriptSourceTest) {
  const std::string source = "var sourceTestValue = 1;\n";
  rt->debugJavaScript(source, "source.js", {});

  std::optional<uint32_t> scriptId;
  for (const auto &script : rt->getDebugger().getLoadedScripts()) {
    if (script.fileName == "source.js") {
      scriptId = script.fileId;
    }
  }
  ASSERT_TRUE(scriptId.has_value());

  EXPECT_EQ(rt->getDebugger().getScriptSource(*scriptId), source);
  EXPECT_EQ(rt->getDebugger().getScriptSource(9999), std::nullopt);
}

TEST_F(DebuggerAPITest, GetScriptSourceWithEagerCompilationTest) {
  std::unique_ptr<HermesRuntime> runtime = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withCompilationMode(
              hermes::vm::CompilationMode::ForceEagerCompilation)
          .build());
  const std::string source = "function f() { return 1; }\nf();\n";
  runtime->debugJavaScript(source, "eager.js", {});

  std::optional<uint32_t> scriptId;
  for (const auto &script : runtime->getDebugger().getLoadedScripts()) {
    if (script.fileName == "eager.js") {
      scriptId = script.fileId;
    }
  }
  ASSERT_TRUE(scriptId.has_value());
  EXPECT_EQ(runtime->getDebugger().getScriptSource(*scriptId), source);
}

TEST_F(DebuggerAPITest, ImplicitAsyncPauseTest) {
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Implicit);
  eval("var x = 5;");
  EXPECT_EQ(
      std::vector<PauseReason>({PauseReason::AsyncTriggerImplicit}),
      observer.pauseReasons);
}

TEST_F(DebuggerAPITest, ExplicitAsyncPauseTest) {
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
  eval("var x = 5;");
  EXPECT_EQ(
      std::vector<PauseReason>({PauseReason::AsyncTriggerExplicit}),
      observer.pauseReasons);
}

TEST_F(DebuggerAPITest, ImplicitAndExplicitAsyncPauseTest) {
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Implicit);
  eval("var x = 5;");
  // Current implementation uses flags to track if Implicit or Explicit has been
  // requested, so there is no ordering information. This test just demonstrates
  // that the order the PauseReason gets process could be in different order.
  EXPECT_EQ(
      std::vector<PauseReason>(
          {PauseReason::AsyncTriggerImplicit,
           PauseReason::AsyncTriggerExplicit}),
      observer.pauseReasons);
}

TEST_F(DebuggerAPITest, GetScopes) {
  // Pause with 4 variables in scope.
  eval(R"(
    (function testFunction(one) {
      let two = 2;
      if (one > 0) {
        let three = 3;
        try {
          let four = 4;
          debugger;
        } catch (err) {}
      }
    })(1);
  )");

  EXPECT_EQ(
      std::vector<PauseReason>({PauseReason::DebuggerStatement}),
      observer.pauseReasons);

  EXPECT_GT(observer.lexicalInfos.size(), 0);
  auto &lexicalInfo = observer.lexicalInfos[0];
  EXPECT_GT(lexicalInfo.getScopesCount(), 0);
  EXPECT_EQ(lexicalInfo.getVariablesCountInScope(0), 1);
}

namespace {
// A class which adapts a Hermes buffer to a jsi buffer.
class BufferAdapter final : public facebook::jsi::Buffer {
 public:
  BufferAdapter(std::unique_ptr<hermes::Buffer> buf) : buf_(std::move(buf)) {}

  const uint8_t *data() const override {
    return buf_->data();
  }

  size_t size() const override {
    return buf_->size();
  }

 private:
  std::unique_ptr<hermes::Buffer> buf_;
};

/// \return the bytecode buffer for the async break test.
static std::unique_ptr<hermes::Buffer> makeAsyncBreakCode() {
  using Loc = hermes::hbc::DebugSourceLocation;
  hermes::hbc::SimpleBytecodeBuilder builder;
  hermes::hbc::BytecodeInstructionGenerator instGen;

  hermes::hbc::DebugInfo debugInfo{};
  hermes::hbc::DebugInfoGenerator debugGen{debugInfo};
  debugGen.addFilename("test.js");

  instGen.emitAsyncBreakCheck();
  uint32_t offset = instGen.getCurrentLocation();
  instGen.emitAddEmptyString(0, 0);
  instGen.emitRet(0);

  debugGen.appendSourceLocations(
      Loc{0, 1, 0, 0, 0}, // Use filename 1 to generate a region.
      0,
      {
          // AsyncBreakCheck, offset 0 has no source location
          Loc{0, 0, 0, 0, 0},
          // AddEmptyString, offset 1 has statement 1
          Loc{offset, 0, 1, 1, 1},
      });
  std::move(debugGen).generate();
  builder.setDebugInfo(&debugInfo);

  EXPECT_FALSE(debugInfo.getLocationForAddress(0, 0).hasValue());
  EXPECT_TRUE(debugInfo.getLocationForAddress(0, offset).hasValue());

  builder.addFunction(1, 1, instGen.acquireBytecode());

  return builder.generateBytecodeBuffer();
};

/// \return the bytecode buffer for a module in which no instruction has a
/// source location, so that servicing an async break has to walk all the way
/// to the Ret to look for a valid pause location.
static std::unique_ptr<hermes::Buffer> makeAsyncBreakAtRetCode() {
  using Loc = hermes::hbc::DebugSourceLocation;
  hermes::hbc::SimpleBytecodeBuilder builder;
  hermes::hbc::BytecodeInstructionGenerator instGen;

  hermes::hbc::DebugInfo debugInfo{};
  hermes::hbc::DebugInfoGenerator debugGen{debugInfo};
  debugGen.addFilename("ret.js");

  instGen.emitAsyncBreakCheck();
  uint32_t addOffset = instGen.getCurrentLocation();
  instGen.emitAddEmptyString(0, 0);
  uint32_t retOffset = instGen.getCurrentLocation();
  instGen.emitRet(0);

  debugGen.appendSourceLocations(
      Loc{0, 1, 0, 0, 0}, // Use filename 1 to generate a region.
      0,
      {
          // AsyncBreakCheck, offset 0 has no source location.
          Loc{0, 0, 0, 0, 0},
      });
  std::move(debugGen).generate();
  builder.setDebugInfo(&debugInfo);

  EXPECT_FALSE(debugInfo.getLocationForAddress(0, 0).hasValue());
  EXPECT_FALSE(debugInfo.getLocationForAddress(0, addOffset).hasValue());
  EXPECT_FALSE(debugInfo.getLocationForAddress(0, retOffset).hasValue());

  builder.addFunction(1, 1, instGen.acquireBytecode());

  return builder.generateBytecodeBuffer();
};

} // namespace

TEST_F(DebuggerAPITest, ExplicitAsyncBreakLocationTest) {
  observer.useCaptureStackTrace = true;
  auto buffer = makeAsyncBreakCode();
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
  rt->evaluateJavaScript(
      std::make_shared<BufferAdapter>(std::move(buffer)), "test.js");
  EXPECT_EQ(
      std::vector<PauseReason>({PauseReason::AsyncTriggerExplicit}),
      observer.pauseReasons);
  ASSERT_EQ(observer.stackTraces.size(), 1);
  EXPECT_EQ(observer.stackTraces.front().callFrameForIndex(0).location.line, 1);
}

TEST_F(DebuggerAPITest, ImplicitAsyncBreakLocationTest) {
  observer.useCaptureStackTrace = true;
  auto buffer = makeAsyncBreakCode();
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Implicit);
  rt->evaluateJavaScript(
      std::make_shared<BufferAdapter>(std::move(buffer)), "test.js");
  EXPECT_EQ(
      std::vector<PauseReason>({PauseReason::AsyncTriggerImplicit}),
      observer.pauseReasons);
  ASSERT_EQ(observer.stackTraces.size(), 1);
  EXPECT_EQ(observer.stackTraces.front().callFrameForIndex(0).location.line, 1);
}

TEST_F(DebuggerAPITest, ImplicitAsyncBreakAtRetTest) {
  // Looking for a valid pause location walks to a Ret, which must not
  // synthesize a step out: there is no step in progress, so preStepState_
  // holds no meaningful value and the pending implicit trigger, not
  // StepFinish, is the reason for the pause that eventually happens.
  auto buffer = makeAsyncBreakAtRetCode();
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Implicit);
  rt->evaluateJavaScript(
      std::make_shared<BufferAdapter>(std::move(buffer)), "ret.js");

  // Walking to the Ret leaves every code block breakpointed, so the next
  // script pauses on entry. That is where the trigger gets delivered.
  eval("var x = 5;");

  EXPECT_EQ(
      std::vector<PauseReason>({PauseReason::AsyncTriggerImplicit}),
      observer.pauseReasons);
}

namespace {

/// EventObserver delegating didPause to a user-provided callback.
struct CallbackEventObserver : public debugger::EventObserver {
  std::function<Command(Debugger &)> onPause;

  explicit CallbackEventObserver(std::function<Command(Debugger &)> cb)
      : onPause(std::move(cb)) {}

  Command didPause(Debugger &debugger) override {
    return onPause(debugger);
  }
};

#ifdef HERMES_ENABLE_DIRECT_BCGEN
/// Create a HermesRuntime configured with DirectBCGen enabled.
std::unique_ptr<HermesRuntime> makeDirectDebugRuntime(
    bool enableTDZ = false,
    bool enableES6BlockScoping = false) {
  return makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(enableTDZ)
          .withES6BlockScoping(enableES6BlockScoping)
          .withCompilationMode(
              hermes::vm::CompilationMode::ForceEagerCompilation)
          .build());
}
#endif

} // namespace

#ifdef HERMES_ENABLE_DIRECT_BCGEN

TEST(DirectDebuggerTest, EagerBreakpointsTransientSourceAndEvalSourceURL) {
  auto rt = makeDirectDebugRuntime();

  std::vector<PauseReason> reasons;
  std::vector<std::pair<std::string, uint32_t>> hitLocs;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    reasons.push_back(state.getPauseReason());
    auto frame = state.getStackTrace().callFrameForIndex(0);
    hitLocs.emplace_back(frame.location.fileName, frame.location.line);
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  // 1. Eager breakpoint after caller destroys the transient heap source buffer.
  {
    std::string transientSource =
        "function foo(n) {\n"
        "  var x = n + 1;\n"
        "  return x * 2;\n"
        "}\n";
    rt->debugJavaScript(transientSource, "direct_transient.js", {});
  }
  SourceLocation bpLoc;
  bpLoc.fileName = "direct_transient.js";
  bpLoc.line = 3; // `return x * 2;`
  BreakpointID bpId = rt->getDebugger().setBreakpoint(bpLoc);
  ASSERT_NE(bpId, kInvalidBreakpoint);
  auto bpInfo = rt->getDebugger().getBreakpointInfo(bpId);
  ASSERT_TRUE(bpInfo.resolved);
  EXPECT_EQ(bpInfo.resolvedLocation.line, 3u);

  double fooRes =
      rt->global().getPropertyAsFunction(*rt, "foo").call(*rt, 20).asNumber();
  EXPECT_EQ(fooRes, 42.0);
  ASSERT_EQ(reasons.size(), 1u);
  EXPECT_EQ(reasons[0], PauseReason::Breakpoint);
  EXPECT_EQ(hitLocs[0].first, "direct_transient.js");
  EXPECT_EQ(hitLocs[0].second, 3u);

  // 2. Eval breakpoint with `//# sourceURL=myeval.js`.
  rt->global()
      .getPropertyAsFunction(*rt, "eval")
      .call(
          *rt,
          "globalThis.evalTarget = function evalTarget(a) {\n"
          "  var b = a + 5;\n"
          "  return b * 3;\n"
          "};\n"
          "//# sourceURL=myeval.js");

  uint32_t evalFileId = kInvalidLocation;
  for (const auto &script : rt->getDebugger().getLoadedScripts()) {
    if (script.fileName == "myeval.js") {
      evalFileId = script.fileId;
      break;
    }
  }
  ASSERT_NE(evalFileId, kInvalidLocation);

  SourceLocation evalBpLoc;
  evalBpLoc.fileId = evalFileId;
  evalBpLoc.line = 3;
  BreakpointID evalBpId = rt->getDebugger().setBreakpoint(evalBpLoc);
  ASSERT_NE(evalBpId, kInvalidBreakpoint);
  EXPECT_TRUE(rt->getDebugger().getBreakpointInfo(evalBpId).resolved);

  double evalRes = rt->global()
                       .getPropertyAsFunction(*rt, "evalTarget")
                       .call(*rt, 5)
                       .asNumber();
  EXPECT_EQ(evalRes, 30.0);
  ASSERT_EQ(reasons.size(), 2u);
  EXPECT_EQ(reasons[1], PauseReason::Breakpoint);
  EXPECT_EQ(hitLocs[1].first, "myeval.js");
  EXPECT_EQ(hitLocs[1].second, 3u);
}

TEST(DirectDebuggerTest, StatementSteppingDeclaratorsAndForLoop) {
  // 1. Per-declarator stepping on `let a = f(), b = g();`.
  {
    auto rt = makeDirectDebugRuntime();
    std::vector<uint32_t> steppedLines;
    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
      steppedLines.push_back(line);
      if (steppedLines.size() < 4) {
        return Command::step(StepMode::Over);
      }
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    const std::string src =
        "function f() { return 10; }\n"
        "function g() { return 20; }\n"
        "function declStep() {\n"
        "  debugger;\n"
        "  let a = f(),\n"
        "      b = g();\n"
        "  return a + b;\n"
        "}\n"
        "declStep();\n";
    rt->debugJavaScript(src, "decl_step.js", {});

    const std::vector<uint32_t> expected{4u, 5u, 6u, 7u};
    EXPECT_EQ(steppedLines, expected);
  }

  // 2. `for (var i = 0; i < 3; ++i)` single header stop between body visits.
  {
    auto rt = makeDirectDebugRuntime();
    std::vector<uint32_t> steppedLines;
    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
      steppedLines.push_back(line);
      if (line == 7) {
        return Command::continueExecution();
      }
      return Command::step(StepMode::Over);
    });
    rt->getDebugger().setEventObserver(&obs);

    const std::string src =
        "function forStep() {\n"
        "  var sum = 0;\n"
        "  debugger;\n"
        "  for (var i = 0; i < 3; ++i) {\n"
        "    sum += i;\n"
        "  }\n"
        "  return sum;\n"
        "}\n"
        "forStep();\n";
    rt->debugJavaScript(src, "for_step.js", {});

    // Line 3 (`debugger;`) -> line 4 (`var i = 0`) -> line 5 (iter 0, NO extra
    // stop on `i < 3`) -> line 4 (`++i`) -> line 5 (iter 1) -> line 4 (`++i`)
    // -> line 5 (iter 2) -> line 4 (`++i` + exit) -> line 7 (`return sum;`).
    const std::vector<uint32_t> expected{3u, 4u, 5u, 4u, 5u, 4u, 5u, 4u, 7u};
    EXPECT_EQ(steppedLines, expected);
  }
}

TEST(DirectDebuggerTest, DecodedRetLocationAndAsyncBreakAtRet) {
  // Part A: Decode raw delta-encoded DebugInfo::viewData() records to prove an
  // EXPLICIT record exists at address == retPC with closing-brace line (L+2)
  // and outer function's envIdx (distinct from inner block's envIdx on line L).
  const std::string src =
      "function retLocTest() {\n" // line 1
      "  let outer = 1;\n" // line 2
      "  {\n" // line 3
      "    let inner = 2;\n" // line 4
      "    outer = inner + 1;\n" // line 5 (L)
      "  }\n" // line 6
      "}\n"; // line 7 (L + 2)

  hermes::hbc::CompileFlags flags{};
  flags.debug = true;
  flags.directBCGen = true;
  auto [provider, err] = hermes::hbc::createBCProviderFromSrc(
      std::make_unique<hermes::OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(src)),
      "ret_loc.js",
      {},
      flags);
  ASSERT_NE(provider, nullptr) << err;

  auto *providerFromSrc =
      llvh::cast<hermes::hbc::BCProviderFromSrc>(provider.get());
  hermes::hbc::BytecodeModule *bm = providerFromSrc->getBytecodeModule();
  ASSERT_GE(bm->getNumFunctions(), 2u);

  hermes::hbc::BytecodeFunction &fn = bm->getFunction(1);
  ASSERT_NE(fn.getDirectMeta(), nullptr);
  EXPECT_EQ(fn.getFunctionIR(), nullptr);
  ASSERT_TRUE(fn.getHeader().flags.getHasDebugInfo());

  auto opcodes = fn.getOpcodesOnly();
  ASSERT_GE(opcodes.size(), 2u);
  const uint32_t retPC = static_cast<uint32_t>(opcodes.size() - 2);
  EXPECT_EQ(opcodes[retPC], static_cast<uint8_t>(hermes::inst::OpCode::Ret));

  const hermes::hbc::DebugInfo &debugInfo = bm->getDebugInfo();
  hermes::hbc::detail::FunctionDebugInfoDeserializer fdid(
      debugInfo.viewData().getData(), fn.getDebugOffsets()->sourceLocations);

  bool foundExplicitRetRecord = false;
  hermes::hbc::DebugSourceLocation retRecord{};
  uint32_t innerBlockEnvIdx = 0;

  while (!fdid.isDone()) {
    if (auto loc = fdid.next()) {
      if (loc->line == 5 && loc->envIdx != 0) {
        innerBlockEnvIdx = loc->envIdx;
      }
      if (loc->address == retPC) {
        foundExplicitRetRecord = true;
        retRecord = *loc;
      }
    }
  }

  ASSERT_TRUE(foundExplicitRetRecord)
      << "Expected an explicit DebugSourceLocation record at address == retPC";
  EXPECT_EQ(retRecord.line, 7u);
  ASSERT_GT(retRecord.envIdx, 0u);
  ASSERT_GT(innerBlockEnvIdx, 0u);
  EXPECT_NE(retRecord.envIdx, innerBlockEnvIdx);
  auto retScoping = debugInfo.getScopingInfoAt(retRecord.envIdx);
  auto innerScoping = debugInfo.getScopingInfoAt(innerBlockEnvIdx);
  EXPECT_NE(
      retScoping.lexicalScopeIdxInParentFunction(),
      innerScoping.lexicalScopeIdxInParentFunction());

  // Part B: Runtime test pausing inside the body, calling triggerAsyncPause,
  // continuing, and verifying the async pause fires at Ret (line 7).
  auto rt = makeDirectDebugRuntime();
  std::vector<PauseReason> reasons;
  std::vector<uint32_t> pauseLines;
  double inspectedOuterAtRet = -1;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    reasons.push_back(state.getPauseReason());
    pauseLines.push_back(
        state.getStackTrace().callFrameForIndex(0).location.line);
    if (reasons.size() == 1) {
      dbg.triggerAsyncPause(AsyncPauseKind::Explicit);
    } else if (reasons.size() == 2) {
      auto lex = state.getLexicalInfo(0);
      for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
        for (uint32_t v = 0; v < lex.getVariablesCountInScope(s); ++v) {
          auto info = state.getVariableInfo(0, s, v);
          if (info.name == "outer" && info.value.isNumber()) {
            inspectedOuterAtRet = info.value.asNumber();
          }
        }
      }
    }
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  const std::string runtimeSrc =
      "function asyncRetFn() {\n" // line 1
      "  let outer = 41;\n" // line 2
      "  {\n" // line 3
      "    let inner = 1;\n" // line 4
      "    debugger;\n" // line 5
      "  }\n" // line 6
      "}\n" // line 7
      "asyncRetFn();\n";
  rt->debugJavaScript(runtimeSrc, "async_ret.js", {});

  ASSERT_EQ(reasons.size(), 2u);
  EXPECT_EQ(reasons[0], PauseReason::DebuggerStatement);
  EXPECT_EQ(pauseLines[0], 5u);
  EXPECT_EQ(reasons[1], PauseReason::AsyncTriggerExplicit);
  EXPECT_EQ(pauseLines[1], 7u);
  EXPECT_EQ(inspectedOuterAtRet, 41.0);
}

TEST(DirectDebuggerTest, PauseOnThrowAndThrowIfEmpty) {
  // 1. Pause-on-throw at explicit `Throw`.
  {
    auto rt = makeDirectDebugRuntime();
    rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);

    std::vector<PauseReason> reasons;
    std::vector<uint32_t> lines;
    std::string thrownStr;
    double inspectedLocal = -1;

    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      reasons.push_back(state.getPauseReason());
      lines.push_back(state.getStackTrace().callFrameForIndex(0).location.line);
      thrownStr = dbg.getThrownValue().toString(*rt).utf8(*rt);
      auto lex = state.getLexicalInfo(0);
      for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
        for (uint32_t v = 0; v < lex.getVariablesCountInScope(s); ++v) {
          auto info = state.getVariableInfo(0, s, v);
          if (info.name == "local" && info.value.isNumber()) {
            inspectedLocal = info.value.asNumber();
          }
        }
      }
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    const std::string src =
        "function thrower(v) {\n" // line 1
        "  let local = v + 1;\n" // line 2
        "  throw new Error('boom-' + local);\n" // line 3
        "}\n"
        "try { thrower(41); } catch (e) {}\n";
    rt->debugJavaScript(src, "throw_test.js", {});

    ASSERT_EQ(reasons.size(), 1u);
    EXPECT_EQ(reasons[0], PauseReason::Exception);
    EXPECT_EQ(lines[0], 3u);
    EXPECT_NE(thrownStr.find("boom-42"), std::string::npos);
    EXPECT_EQ(inspectedLocal, 42.0);
  }

  // 2. Pause-on-throw at runtime `ThrowIfEmpty` (TDZ enabled).
  {
    auto rt = makeDirectDebugRuntime(/* enableTDZ */ true);
    rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);

    std::vector<PauseReason> reasons;
    std::vector<uint32_t> lines;
    std::string thrownStr;

    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      reasons.push_back(state.getPauseReason());
      lines.push_back(state.getStackTrace().callFrameForIndex(0).location.line);
      thrownStr = dbg.getThrownValue().toString(*rt).utf8(*rt);
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    const std::string src =
        "function tdzOuter() {\n" // line 1
        "  function readBeforeInit() {\n" // line 2
        "    return secret;\n" // line 3 (ThrowIfEmpty)
        "  }\n" // line 4
        "  readBeforeInit();\n" // line 5
        "  let secret = 123;\n" // line 6
        "}\n"
        "try { tdzOuter(); } catch (e) {}\n";
    rt->debugJavaScript(src, "tdz_throw.js", {});

    ASSERT_EQ(reasons.size(), 1u);
    EXPECT_EQ(reasons[0], PauseReason::Exception);
    EXPECT_EQ(lines[0], 3u);
    EXPECT_NE(thrownStr.find("ReferenceError"), std::string::npos);
  }
}

TEST(DirectDebuggerTest, VariableInspectionBlocksForLetClosuresAndWide) {
  auto collectVars = [](const ProgramState &state, uint32_t frameIdx = 0) {
    std::map<std::string, double> vars;
    auto lex = state.getLexicalInfo(frameIdx);
    for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
      for (uint32_t v = 0; v < lex.getVariablesCountInScope(s); ++v) {
        auto info = state.getVariableInfo(frameIdx, s, v);
        if (info.value.isNumber()) {
          vars.emplace(info.name, info.value.asNumber());
        }
      }
    }
    return vars;
  };

  // 1. Nested block scopes + closures.
  {
    auto rt = makeDirectDebugRuntime(
        /* enableTDZ */ false, /* enableES6BlockScoping */ true);
    std::vector<std::map<std::string, double>> snapshots;
    CallbackEventObserver obs([&](Debugger &dbg) {
      snapshots.push_back(collectVars(dbg.getProgramState()));
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    const std::string src =
        "function outer(a) {\n"
        "  let x = a + 1;\n"
        "  {\n"
        "    let y = x + 1;\n"
        "    {\n"
        "      let z = y + 1;\n"
        "      debugger;\n"
        "    }\n"
        "    debugger;\n"
        "  }\n"
        "  function inner(k) {\n"
        "    let w = k + x;\n"
        "    debugger;\n"
        "    return w;\n"
        "  }\n"
        "  return inner(100);\n"
        "}\n"
        "outer(10);\n";
    rt->debugJavaScript(src, "blocks_closures.js", {});

    ASSERT_EQ(snapshots.size(), 3u);
    EXPECT_EQ(snapshots[0]["a"], 10.0);
    EXPECT_EQ(snapshots[0]["x"], 11.0);
    EXPECT_EQ(snapshots[0]["y"], 12.0);
    EXPECT_EQ(snapshots[0]["z"], 13.0);

    EXPECT_EQ(snapshots[1]["y"], 12.0);
    EXPECT_EQ(snapshots[1].count("z"), 0u);

    EXPECT_EQ(snapshots[2]["k"], 100.0);
    EXPECT_EQ(snapshots[2]["w"], 111.0);
    EXPECT_EQ(snapshots[2]["x"], 11.0);
    EXPECT_EQ(snapshots[2]["a"], 10.0);
  }

  // 2. `for (let)` header vs body distinct physical environments.
  {
    const std::string src =
        "function forLetInspect() {\n" // line 1
        "  var sum = 0;\n" // line 2
        "  debugger;\n" // line 3
        "  for (let i = 0; i < 2; ++i) {\n" // line 4
        "    let b = i * 10;\n" // line 5
        "    sum += b;\n" // line 6
        "  }\n" // line 7
        "  return sum;\n" // line 8
        "}\n"
        "forLetInspect();\n";

    // Verify header and body PCs carry distinct non-zero DirectScopeIDs.
    hermes::hbc::CompileFlags flags{};
    flags.debug = true;
    flags.directBCGen = true;
    flags.enableES6BlockScoping = true;
    auto [provider, err] = hermes::hbc::createBCProviderFromSrc(
        std::make_unique<hermes::OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src)),
        "for_let.js",
        {},
        flags);
    ASSERT_NE(provider, nullptr) << err;
    auto *pfs = llvh::cast<hermes::hbc::BCProviderFromSrc>(provider.get());
    hermes::hbc::BytecodeModule *bm = pfs->getBytecodeModule();
    const hermes::hbc::BytecodeFunction &fn = bm->getFunction(1);
    const hermes::hbc::DebugInfo &dbgInfo = bm->getDebugInfo();
    hermes::hbc::detail::FunctionDebugInfoDeserializer fdid(
        dbgInfo.viewData().getData(), fn.getDebugOffsets()->sourceLocations);
    uint32_t headerDirectScopeID = 0;
    uint32_t bodyDirectScopeID = 0;
    while (!fdid.isDone()) {
      if (auto loc = fdid.next()) {
        if (loc->envIdx == 0)
          continue;
        auto sc = dbgInfo.getScopingInfoAt(loc->envIdx);
        if (loc->line == 4 && sc.getDirectScopeID() != 0) {
          headerDirectScopeID = sc.getDirectScopeID();
        } else if (loc->line == 6 && sc.getDirectScopeID() != 0) {
          bodyDirectScopeID = sc.getDirectScopeID();
        }
      }
    }
    EXPECT_GT(headerDirectScopeID, 0u);
    EXPECT_GT(bodyDirectScopeID, 0u);
    EXPECT_NE(headerDirectScopeID, bodyDirectScopeID);

    // Step through the loop and inspect `i` in header vs `i` and `b` in body.
    auto rt = makeDirectDebugRuntime(
        /* enableTDZ */ false, /* enableES6BlockScoping */ true);
    std::vector<std::pair<uint32_t, std::map<std::string, double>>> trace;
    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
      trace.emplace_back(line, collectVars(state));
      if (line == 8) {
        return Command::continueExecution();
      }
      return Command::step(StepMode::Over);
    });
    rt->getDebugger().setEventObserver(&obs);
    rt->debugJavaScript(src, "for_let.js", {});

    bool sawBodyIter0 = false;
    bool sawHeaderAfterIter0 = false;
    bool sawBodyIter1 = false;
    for (const auto &[line, vars] : trace) {
      if (line == 6 && vars.count("i") && vars.count("b")) {
        if (vars.at("i") == 0.0 && vars.at("b") == 0.0)
          sawBodyIter0 = true;
        if (vars.at("i") == 1.0 && vars.at("b") == 10.0)
          sawBodyIter1 = true;
      }
      if (line == 4 && sawBodyIter0 && !sawBodyIter1 && vars.count("i") &&
          vars.at("i") == 0.0 && !vars.count("b")) {
        sawHeaderAfterIter0 = true;
      }
    }
    EXPECT_TRUE(sawBodyIter0);
    EXPECT_TRUE(sawHeaderAfterIter0);
    EXPECT_TRUE(sawBodyIter1);
  }

  // 3. `> 256`-register wide functions (both temp spill retry and envReg>=256).
  {
    auto rt = makeDirectDebugRuntime(
        /* enableTDZ */ false, /* enableES6BlockScoping */ true);
    std::vector<std::map<std::string, double>> snapshots;
    CallbackEventObserver obs([&](Debugger &dbg) {
      snapshots.push_back(collectVars(dbg.getProgramState()));
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    // (a) Wide-mode retry via 265 live expression temps.
    std::string wideSrc = "function sink() { return arguments.length; }\n";
    wideSrc += "function wideTemps(base) {\n  let kept = base + 5;\n";
    wideSrc += "  let cnt = sink(";
    for (int i = 0; i < 265; ++i) {
      if (i > 0)
        wideSrc += ",";
      wideSrc += "(base+" + std::to_string(i) + ")";
    }
    wideSrc += ");\n  debugger;\n  return cnt + kept;\n}\n";
    wideSrc += "wideTemps(10);\n";

    // (b) 260 sequential while loops so the 260th loop's envReg >= 256.
    wideSrc += "function wideEnvs() {\n  let flag = true;\n";
    for (int i = 0; i < 260; ++i) {
      wideSrc += "  while (flag) { let v" + std::to_string(i) + " = " +
          std::to_string(i) + "; flag = false; }\n";
    }
    wideSrc +=
        "  flag = true;\n"
        "  while (flag) { let lastVal = 777; debugger; flag = false; }\n"
        "}\n"
        "wideEnvs();\n";

    rt->debugJavaScript(wideSrc, "wide_debug.js", {});

    ASSERT_EQ(snapshots.size(), 2u);
    EXPECT_EQ(snapshots[0]["base"], 10.0);
    EXPECT_EQ(snapshots[0]["kept"], 15.0);
    EXPECT_EQ(snapshots[0]["cnt"], 265.0);
    EXPECT_EQ(snapshots[1]["lastVal"], 777.0);
  }
}

TEST(DirectDebuggerTest, EvalInFrameLocalsCapturesThisAndNewTarget) {
  auto rt = makeDirectDebugRuntime();

  // Script a queue of eval commands per debugger pause.
  struct EvalStep {
    std::string expr;
    std::function<void(const EvalResult &)> check;
  };
  std::vector<std::vector<EvalStep>> pausePlans;
  size_t curPauseIdx = 0;
  size_t curEvalIdx = 0;
  size_t totalChecks = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const auto &step = pausePlans[curPauseIdx][curEvalIdx];
      step.check(state.getEvalResult());
      ++totalChecks;
      ++curEvalIdx;
      if (curEvalIdx < pausePlans[curPauseIdx].size()) {
        return Command::eval(pausePlans[curPauseIdx][curEvalIdx].expr, 0);
      }
      ++curPauseIdx;
      curEvalIdx = 0;
      return Command::continueExecution();
    }
    EXPECT_EQ(state.getPauseReason(), PauseReason::DebuggerStatement);
    if (curPauseIdx < pausePlans.size() && !pausePlans[curPauseIdx].empty()) {
      curEvalIdx = 0;
      return Command::eval(pausePlans[curPauseIdx][0].expr, 0);
    }
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  // Pause 0: Regular sloppy function with a child arrow capturing `this`,
  // invoked as `Ctor.call(42, 10)`.
  pausePlans.push_back({
      {"local",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 11.0);
       }},
      {"cap",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 10.0);
       }},
      {"local = 100; cap = 50; local + cap",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 150.0);
       }},
      {"this.valueOf()",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 42.0);
       }},
      {"new.target === undefined",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.getBool());
       }},
  });

  // Pause 1: Same regular constructor invoked via `new Ctor(20)`.
  pausePlans.push_back({
      {"new.target === Ctor",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.getBool());
       }},
      {"typeof this",
       [&](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asString(*rt).utf8(*rt), "object");
       }},
  });

  // Pause 2: Strict regular function with a child arrow invoked via
  // `strictRegular.call(42)` -> `this` stays primitive number 42.
  pausePlans.push_back({
      {"typeof this",
       [&](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asString(*rt).utf8(*rt), "number");
       }},
      {"this",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 42.0);
       }},
  });

  // Pause 3: Arrow function inside `new ArrowHost(100)`.
  pausePlans.push_back({
      {"inner",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 8.0);
       }},
      {"hostVar",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 100.0);
       }},
      {"hostVar = 200; inner = 30; hostVar + inner",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 230.0);
       }},
      {"this.tag",
       [&](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asString(*rt).utf8(*rt), "host-100");
       }},
      {"new.target === ArrowHost",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.getBool());
       }},
  });

  const std::string src =
      "function makeOuter(a) {\n"
      "  let cap = a * 2;\n"
      "  function RegularCtor(x) {\n"
      "    let local = x + 1;\n"
      "    const childArrow = () => this;\n"
      "    debugger;\n"
      "    this.sum = local + cap;\n"
      "    return local + cap;\n"
      "  }\n"
      "  return RegularCtor;\n"
      "}\n"
      "var Ctor = makeOuter(5);\n"
      "globalThis.callRes = Ctor.call(42, 10);\n"
      "globalThis.newObj = new Ctor(20);\n"
      "function strictRegular() {\n"
      "  'use strict';\n"
      "  const childArrow = () => this;\n"
      "  debugger;\n"
      "  return childArrow();\n"
      "}\n"
      "strictRegular.call(42);\n"
      "function ArrowHost(base) {\n"
      "  let hostVar = base;\n"
      "  this.tag = 'host-' + base;\n"
      "  const arrow = (k) => {\n"
      "    let inner = k + 1;\n"
      "    debugger;\n"
      "    return hostVar + inner;\n"
      "  };\n"
      "  this.res = arrow(7);\n"
      "}\n"
      "globalThis.ah = new ArrowHost(100);\n";

  rt->debugJavaScript(src, "eval_in_frame.js", {});

  EXPECT_EQ(curPauseIdx, pausePlans.size());
  EXPECT_EQ(totalChecks, 14u);
  EXPECT_EQ(rt->global().getProperty(*rt, "callRes").asNumber(), 150.0);
  EXPECT_EQ(
      rt->global()
          .getProperty(*rt, "ah")
          .asObject(*rt)
          .getProperty(*rt, "res")
          .asNumber(),
      230.0);

  // Entry-pause proof: ordinary function with a child arrow capturing `this`
  // leaves CompiledEval::thisSlot INVALID so `eval("this.marker")` at entry
  // AsyncBreakCheck reads the incoming frame's `this` (99) instead of the
  // not-yet-stored `thisSlot` (undefined).
  auto rtEntry = makeDirectDebugRuntime();
  rtEntry->debugJavaScript(
      "function regularWithArrow() {\n"
      "  const arr = () => this;\n"
      "  return arr().marker;\n"
      "}\n",
      "regular_entry_this.js",
      {});

  double evalMarker = -1;
  bool evalWasException = true;
  bool didEval = false;
  CallbackEventObserver entryObs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      auto r = state.getEvalResult();
      evalWasException = r.isException;
      if (!r.isException && r.value.isNumber()) {
        evalMarker = r.value.asNumber();
      }
      return Command::continueExecution();
    }
    if (!didEval) {
      didEval = true;
      return Command::eval("this.marker", 0);
    }
    return Command::continueExecution();
  });
  rtEntry->getDebugger().setEventObserver(&entryObs);
  rtEntry->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
  auto receiver = facebook::jsi::Object(*rtEntry);
  receiver.setProperty(*rtEntry, "marker", 99);
  double ret = rtEntry->global()
                   .getPropertyAsFunction(*rtEntry, "regularWithArrow")
                   .callWithThis(*rtEntry, receiver)
                   .asNumber();
  EXPECT_EQ(ret, 99.0);
  EXPECT_TRUE(didEval);
  EXPECT_FALSE(evalWasException);
  EXPECT_EQ(evalMarker, 99.0);
}

TEST(DirectDebuggerTest, EvalInFrameArgumentsInRegularAndArrow) {
  auto rt = makeDirectDebugRuntime();

  struct EvalStep {
    std::string expr;
    std::function<void(const EvalResult &)> check;
  };
  std::vector<std::vector<EvalStep>> pausePlans;
  size_t curPauseIdx = 0;
  size_t curEvalIdx = 0;
  size_t totalChecks = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      pausePlans[curPauseIdx][curEvalIdx].check(state.getEvalResult());
      ++totalChecks;
      ++curEvalIdx;
      if (curEvalIdx < pausePlans[curPauseIdx].size()) {
        return Command::eval(pausePlans[curPauseIdx][curEvalIdx].expr, 0);
      }
      ++curPauseIdx;
      curEvalIdx = 0;
      return Command::continueExecution();
    }
    EXPECT_EQ(state.getPauseReason(), PauseReason::DebuggerStatement);
    if (curPauseIdx < pausePlans.size() && !pausePlans[curPauseIdx].empty()) {
      curEvalIdx = 0;
      return Command::eval(pausePlans[curPauseIdx][0].expr, 0);
    }
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  // Pause 0: Regular function without captured arguments.
  pausePlans.push_back({
      {"arguments[0]",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.isUndefined());
       }},
      {"(() => arguments)().length",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 0.0);
       }},
      {"(() => arguments[0])()",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.isUndefined());
       }},
  });

  // Pause 1: Arrow function whose enclosing function did NOT capture arguments.
  pausePlans.push_back({
      {"arguments[0]",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.isUndefined());
       }},
      {"(() => arguments)().length",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 0.0);
       }},
      {"(() => arguments[0])()",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_TRUE(r.value.isUndefined());
       }},
  });

  // Pause 2: Arrow function whose enclosing function DID capture arguments.
  pausePlans.push_back({
      {"arguments[0]",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 55.0);
       }},
      {"(() => arguments[0])()",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 55.0);
       }},
  });

  const std::string src =
      "function regularFn(a, b) {\n"
      "  debugger;\n"
      "  return a + b;\n"
      "}\n"
      "regularFn(10, 20);\n"
      "function arrowHostNoArgs(a) {\n"
      "  const arr = () => {\n"
      "    debugger;\n"
      "    return a;\n"
      "  };\n"
      "  return arr();\n"
      "}\n"
      "arrowHostNoArgs(7);\n"
      "function arrowHostWithArgs(a) {\n"
      "  const arr = () => {\n"
      "    let first = arguments[0];\n"
      "    debugger;\n"
      "    return first;\n"
      "  };\n"
      "  return arr();\n"
      "}\n"
      "arrowHostWithArgs(55);\n";

  rt->debugJavaScript(src, "eval_arguments.js", {});
  EXPECT_EQ(curPauseIdx, pausePlans.size());
  EXPECT_EQ(totalChecks, 8u);
}

TEST(DirectDebuggerTest, ScopedForLoopStepAndEvalInFrame) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ false, /* enableES6BlockScoping */ true);

  const std::string src =
      "function scopedForStep() {\n" // line 1
      "  var sum = 0;\n" // line 2
      "  debugger;\n" // line 3
      "  for (let i = 0, g = () => i; i < 2; ++i) {\n" // line 4
      "    let v = g();\n" // line 5
      "    sum += v;\n" // line 6
      "  }\n" // line 7
      "  return sum;\n" // line 8
      "}\n"
      "globalThis.scopedForRes = scopedForStep();\n";

  bool sawBody = false;
  bool awaitingEval = false;
  std::vector<double> backEdgeHeaderVarI;
  std::vector<double> backEdgeHeaderEvalI;
  std::vector<double> bodyEvalI;
  uint32_t pendingEvalLine = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      awaitingEval = false;
      const auto &res = state.getEvalResult();
      EXPECT_FALSE(res.isException)
          << "evalInFrame('i') threw at line " << pendingEvalLine;
      if (!res.isException && res.value.isNumber()) {
        if (pendingEvalLine == 4) {
          backEdgeHeaderEvalI.push_back(res.value.asNumber());
        } else if (pendingEvalLine == 5) {
          bodyEvalI.push_back(res.value.asNumber());
        }
      }
      return Command::step(StepMode::Over);
    }

    uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
    if (line == 8) {
      return Command::continueExecution();
    }
    if (line == 5) {
      sawBody = true;
    }

    // On every back-edge pause at the `for` header (line 4 after visiting the
    // body) and at the start of the body (line 5), verify BOTH getLexicalInfo/
    // getVariableInfo AND evalInFrame("i") resolve `i` cleanly.
    if ((line == 4 && sawBody) || line == 5) {
      auto lex = state.getLexicalInfo(0);
      bool foundI = false;
      double valI = -1.0;
      for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
        for (uint32_t v = 0; v < lex.getVariablesCountInScope(s); ++v) {
          auto info = state.getVariableInfo(0, s, v);
          if (info.name == "i") {
            foundI = true;
            EXPECT_TRUE(info.value.isNumber())
                << "Expected numeric `i` at line " << line;
            if (info.value.isNumber()) {
              valI = info.value.asNumber();
            }
          }
        }
      }
      EXPECT_TRUE(foundI) << "Missing `i` in getLexicalInfo at line " << line;
      if (line == 4 && foundI) {
        backEdgeHeaderVarI.push_back(valI);
      }
      awaitingEval = true;
      pendingEvalLine = line;
      return Command::eval("i", 0);
    }

    return Command::step(StepMode::Over);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "scoped_for_step.js", {});

  EXPECT_FALSE(awaitingEval);
  // `g = () => i` captures the `for`-init environment (`i === 0`), so both
  // iterations add `0`.
  EXPECT_EQ(rt->global().getProperty(*rt, "scopedForRes").asNumber(), 0.0);
  const std::vector<double> expectedBody{0.0, 1.0};
  // After iteration 0's body: `++i` header (`i == 0`), iteration 1's `{`
  // block entry (`i == 1`), and iteration 1's `++i` header (`i == 1`).
  const std::vector<double> expectedBackEdge{0.0, 1.0, 1.0};
  EXPECT_EQ(bodyEvalI, expectedBody);
  EXPECT_EQ(backEdgeHeaderVarI, expectedBackEdge);
  EXPECT_EQ(backEdgeHeaderEvalI, expectedBackEdge);
}

TEST(DirectDebuggerTest, ObjectMethodHomeObjectAndHasSuperBinding) {
  const std::string src =
      "var o = {\n"
      "  m() {\n"
      "    let arr = () => {\n"
      "      debugger;\n"
      "    };\n"
      "    function inner() {\n"
      "      debugger;\n"
      "    }\n"
      "    arr();\n"
      "    inner();\n"
      "  },\n"
      "  get prop() {\n"
      "    let gArr = () => 1;\n"
      "    return gArr();\n"
      "  },\n"
      "};\n"
      "o.m();\n";

  // 1. Inspect CompiledEval DirectFunctionMeta on every function in the module.
  hermes::hbc::CompileFlags flags{};
  flags.debug = true;
  flags.directBCGen = true;
  auto [provider, err] = hermes::hbc::createBCProviderFromSrc(
      std::make_unique<hermes::OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(src)),
      "obj_method_super.js",
      {},
      flags);
  ASSERT_NE(provider, nullptr) << err;
  auto *pfs = llvh::cast<hermes::hbc::BCProviderFromSrc>(provider.get());
  hermes::hbc::BytecodeModule *bm = pfs->getBytecodeModule();

  const hermes::hbc::DirectFunctionMeta *mMeta = nullptr;
  const hermes::hbc::DirectFunctionMeta *arrMeta = nullptr;
  const hermes::hbc::DirectFunctionMeta *innerMeta = nullptr;
  const hermes::hbc::DirectFunctionMeta *getterMeta = nullptr;
  const hermes::hbc::DirectFunctionMeta *gArrMeta = nullptr;
  for (uint32_t i = 0; i < bm->getNumFunctions(); ++i) {
    const hermes::hbc::BytecodeFunction &fn = bm->getFunction(i);
    const hermes::hbc::DirectFunctionMeta *meta = fn.getDirectMeta();
    ASSERT_NE(meta, nullptr);
    llvh::StringRef name = meta->originalName.isValid()
        ? meta->originalName.str()
        : llvh::StringRef("");
    if (name == "m") {
      mMeta = meta;
    } else if (name == "arr") {
      arrMeta = meta;
    } else if (name == "inner") {
      innerMeta = meta;
    } else if (name == "get prop") {
      getterMeta = meta;
    } else if (name == "gArr") {
      gArrMeta = meta;
    }
  }

  ASSERT_NE(mMeta, nullptr);
  ASSERT_NE(arrMeta, nullptr);
  ASSERT_NE(innerMeta, nullptr);
  ASSERT_NE(getterMeta, nullptr);
  ASSERT_NE(gArrMeta, nullptr);

  EXPECT_TRUE(mMeta->hasSuperBinding);
  EXPECT_TRUE(mMeta->capturedState.homeObjectSlot.isValid());
  EXPECT_TRUE(arrMeta->hasSuperBinding);
  EXPECT_TRUE(arrMeta->capturedState.homeObjectSlot.isValid());
  EXPECT_EQ(
      arrMeta->capturedState.homeObjectSlot.envDepth,
      mMeta->capturedState.homeObjectSlot.envDepth);
  EXPECT_EQ(
      arrMeta->capturedState.homeObjectSlot.slot,
      mMeta->capturedState.homeObjectSlot.slot);

  EXPECT_FALSE(innerMeta->hasSuperBinding);
  EXPECT_FALSE(innerMeta->capturedState.homeObjectSlot.isValid());

  EXPECT_TRUE(getterMeta->hasSuperBinding);
  EXPECT_TRUE(getterMeta->capturedState.homeObjectSlot.isValid());
  EXPECT_TRUE(gArrMeta->hasSuperBinding);
  EXPECT_TRUE(gArrMeta->capturedState.homeObjectSlot.isValid());
  EXPECT_EQ(
      gArrMeta->capturedState.homeObjectSlot.envDepth,
      getterMeta->capturedState.homeObjectSlot.envDepth);
  EXPECT_EQ(
      gArrMeta->capturedState.homeObjectSlot.slot,
      getterMeta->capturedState.homeObjectSlot.slot);

  // 2. Verify live debugger evalInFrame Sema `hasSuperBinding` propagation:
  //    in `arr` (`hasSuperBinding == true`), `super.x` succeeds via native
  //    Direct eval (returning undefined on Object.prototype), while in
  //    non-arrow `inner` (`hasSuperBinding == false`), Sema rejects `super.x`.
  auto rt = makeDirectDebugRuntime();
  std::vector<std::pair<bool, std::string>> evalResults;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const auto &res = state.getEvalResult();
      evalResults.emplace_back(
          res.isException, res.isException ? res.exceptionDetails.text : "");
      return Command::continueExecution();
    }
    return Command::eval("super.x", 0);
  });
  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "obj_method_super.js", {});

  ASSERT_EQ(evalResults.size(), 2u);
  EXPECT_FALSE(evalResults[0].first)
      << "arr inside method m() should evaluate super.x via Direct eval, "
         "got error: "
      << evalResults[0].second;
  EXPECT_TRUE(evalResults[1].first);
  EXPECT_NE(evalResults[1].second.find("super"), std::string::npos)
      << "non-arrow inner() must have hasSuperBinding == false, got: "
      << evalResults[1].second;
}

#ifndef NDEBUG
TEST(DirectDebuggerTest, SmartCompilationFallbackRollbackAndReuse) {
  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withCompilationMode(hermes::vm::CompilationMode::SmartCompilation)
          .build());

  // Pad overall script > 64 KiB for SmartCompilation, pad P & P2 > 160 B
  // (lazy), keep C1/C2/C3 < 160 B (eager inside their parents' lazy batches).
  std::string src =
      "function P(a) {\n" // line 1
      "  let x = a + 1;\n" // line 2
      "  const p1 = 'padding to make lazy parent P exceed 160 bytes cleanly';\n"
      "  const p2 = 'more padding so P is lazy while C1 and C2 stay eager';\n"
      "  async function C1() { 'show source'; return x + 10; }\n" // line 5
      "  async function C2() { return x + 20; }\n" // line 6
      "  return [C1, C2, p1, p2];\n" // line 7
      "}\n" // line 8
      "function P2(b) {\n" // line 9
      "  let y = b + 2;\n" // line 10
      "  const p3 = 'padding to make lazy parent P2 exceed '"
      " + '160 bytes cleanly';\n"
      "  const p4 = 'more padding so P2 is lazy while C3 stays eager';\n"
      "  function C3() {\n" // line 13
      "    'show source';\n" // line 14
      "    return y + 30;\n" // line 15
      "  }\n" // line 16
      "  return C3;\n" // line 17
      "}\n"; // line 18
  src += "// " + std::string(66 * 1024, 'x') + "\n";

  std::vector<uint32_t> bpHitLines;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    bpHitLines.push_back(
        state.getStackTrace().callFrameForIndex(0).location.line);
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "smart_rollback.js", {});

  auto resetHook = llvh::make_scope_exit(
      []() { hermes::hbc::setFailOnFallbackRootIndexForTest(llvh::None); });
  hermes::hbc::setFailOnFallbackRootIndexForTest(1);

  // Calling P() triggers injected failure on C2 -> rollback + cached error.
  bool pThrewFirst = false;
  try {
    rt->global().getPropertyAsFunction(*rt, "P").call(*rt, 5);
  } catch (const facebook::jsi::JSError &) {
    pThrewFirst = true;
  }
  EXPECT_TRUE(pThrewFirst);

  // Clear hook: calling P() again must still throw the cached error.
  hermes::hbc::setFailOnFallbackRootIndexForTest(llvh::None);
  bool pThrewCached = false;
  try {
    rt->global().getPropertyAsFunction(*rt, "P").call(*rt, 5);
  } catch (const facebook::jsi::JSError &) {
    pThrewCached = true;
  }
  EXPECT_TRUE(pThrewCached);

  // Invoke P2() -> compiles C3 reusing old C1's funcID.
  auto c3Val = rt->global().getPropertyAsFunction(*rt, "P2").call(*rt, 10);
  ASSERT_TRUE(c3Val.isObject());
  auto c3Fn = c3Val.asObject(*rt).asFunction(*rt);
  std::string c3Src = c3Fn.getPropertyAsFunction(*rt, "toString")
                          .callWithThis(*rt, c3Fn)
                          .asString(*rt)
                          .utf8(*rt);
  EXPECT_NE(c3Src.find("function C3"), std::string::npos) << c3Src;
  EXPECT_EQ(c3Src.find("C1"), std::string::npos) << c3Src;

  // Set breakpoint on C3's return line (line 15) and verify it resolves & hits.
  SourceLocation bpLoc{};
  bpLoc.fileName = "smart_rollback.js";
  bpLoc.line = 15;
  bpLoc.column = kInvalidLocation;
  auto bpId = rt->getDebugger().setBreakpoint(bpLoc);
  auto bpInfo = rt->getDebugger().getBreakpointInfo(bpId);
  ASSERT_TRUE(bpInfo.resolved);
  EXPECT_EQ(bpInfo.resolvedLocation.line, 15u);

  auto c3Res = c3Fn.call(*rt);
  EXPECT_EQ(c3Res.asNumber(), 42.0);
  ASSERT_EQ(bpHitLines.size(), 1u);
  EXPECT_EQ(bpHitLines[0], 15u);
}
#endif

TEST(
    DirectDebuggerTest,
    IRFallbackAsyncGeneratorInspectionAndEvalUnderDirectAncestors) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  const std::string src =
      "function outerDirect(base) {\n"
      "  let outerX = base;\n"
      "  const gens = [];\n"
      "  const asyncs = [];\n"
      "  for (let i = 0; i < 2; ++i) {\n"
      "    gens.push(function* gen(step) {\n"
      "      debugger;\n"
      "      yield outerX + i + step;\n"
      "    });\n"
      "    asyncs.push(async function afn(step) {\n"
      "      await Promise.resolve();\n"
      "      debugger;\n"
      "      return outerX + i + step;\n"
      "    });\n"
      "  }\n"
      "  const g1 = gens[1](3).next().value;\n"
      "  asyncs[1](4).then(v => {\n"
      "    globalThis.asyncRes = v; globalThis.finalOuterX = outerX;\n"
      "  });\n"
      "  return g1;\n"
      "}\n"
      "globalThis.genRes = outerDirect(100);\n";

  struct PauseRecord {
    std::map<std::string, double> vars;
    double evalSum = -1;
    double evalMutated = -1;
  };
  std::vector<PauseRecord> records;
  int evalPhase = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const auto &res = state.getEvalResult();
      EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
      if (evalPhase == 0) {
        records.back().evalSum = res.value.asNumber();
        evalPhase = 1;
        return Command::eval("outerX += 10; outerX", 0);
      }
      records.back().evalMutated = res.value.asNumber();
      evalPhase = 0;
      return Command::continueExecution();
    }

    PauseRecord rec{};
    auto lex = state.getLexicalInfo(0);
    for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
      for (uint32_t v = 0; v < lex.getVariablesCountInScope(s); ++v) {
        auto info = state.getVariableInfo(0, s, v);
        if (info.value.isNumber()) {
          rec.vars[info.name] = info.value.asNumber();
        }
      }
    }
    records.push_back(std::move(rec));
    evalPhase = 0;
    return Command::eval("outerX + i + step", 0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "fallback_inspect.js", {});
  rt->drainMicrotasks();

  ASSERT_EQ(records.size(), 2u);
  // Pause 0: inside generator `gens[1](3)` with outerX=100, i=1, step=3.
  EXPECT_EQ(records[0].vars["outerX"], 100.0);
  EXPECT_EQ(records[0].vars["i"], 1.0);
  EXPECT_EQ(records[0].vars["step"], 3.0);
  EXPECT_EQ(records[0].evalSum, 104.0);
  EXPECT_EQ(records[0].evalMutated, 110.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "genRes").asNumber(), 114.0);

  // Pause 1: inside async `asyncs[1](4)` with outerX=110, i=1, step=4.
  EXPECT_EQ(records[1].vars["outerX"], 110.0);
  EXPECT_EQ(records[1].vars["i"], 1.0);
  EXPECT_EQ(records[1].vars["step"], 4.0);
  EXPECT_EQ(records[1].evalSum, 115.0);
  EXPECT_EQ(records[1].evalMutated, 120.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "asyncRes").asNumber(), 125.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "finalOuterX").asNumber(), 120.0);
}

TEST(
    DirectDebuggerTest,
    DerivedConstructorEvalBeforeAfterSuperAndObjectMethodSuper) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  const std::string src =
      "function runDerived(k) {\n"
      "  function makeClasses() {\n"
      "    class Base {\n"
      "      constructor(v) { this.v = v; }\n"
      "    }\n"
      "    class Derived extends Base {\n"
      "      constructor(v) {\n"
      "        debugger;\n"
      "        super(v + k);\n"
      "        debugger;\n"
      "      }\n"
      "    }\n"
      "    return new Derived(5);\n"
      "  }\n"
      "  return makeClasses();\n"
      "}\n"
      "runDerived(37);\n"
      "var o = {\n"
      "  __proto__: { prop: 42 },\n"
      "  m1() {\n"
      "    let arr = () => {\n"
      "      debugger;\n"
      "    };\n"
      "    arr();\n"
      "    debugger;\n"
      "  }\n"
      "};\n"
      "o.m1();\n";

  struct EvalCheck {
    std::string expr;
    std::function<void(const EvalResult &)> check;
  };
  std::vector<std::vector<EvalCheck>> plans;
  // Pause 0: derived constructor BEFORE super().
  plans.push_back({
      {"this",
       [](const EvalResult &r) {
         EXPECT_TRUE(r.isException);
         EXPECT_NE(
             r.exceptionDetails.text.find("ReferenceError"), std::string::npos)
             << r.exceptionDetails.text;
       }},
      {"new.target === Derived",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_TRUE(r.value.isBool() && r.value.getBool());
       }},
      {"k",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 37.0);
       }},
  });
  // Pause 1: derived constructor AFTER super().
  plans.push_back({
      {"this.v",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 42.0);
       }},
      {"new.target === Derived",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_TRUE(r.value.isBool() && r.value.getBool());
       }},
  });
  // Pause 2: arrow inside object method m1() evaluating super.prop natively.
  plans.push_back({
      {"super.prop",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 42.0);
       }},
  });
  // Pause 3: directly inside object method m1() evaluating super.prop natively.
  plans.push_back({
      {"super.prop",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 42.0);
       }},
  });

  size_t pauseIdx = 0;
  size_t evalIdx = 0;
  size_t checksRan = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      plans[pauseIdx][evalIdx].check(state.getEvalResult());
      ++checksRan;
      ++evalIdx;
      if (evalIdx < plans[pauseIdx].size()) {
        return Command::eval(plans[pauseIdx][evalIdx].expr, 0);
      }
      ++pauseIdx;
      evalIdx = 0;
      return Command::continueExecution();
    }
    EXPECT_LT(pauseIdx, plans.size());
    evalIdx = 0;
    return Command::eval(plans[pauseIdx][0].expr, 0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "derived_and_super.js", {});

  EXPECT_EQ(pauseIdx, plans.size());
  EXPECT_EQ(checksRan, 7u);
}

TEST(DirectDebuggerTest, StandaloneEvalRootIRFallbackWithLazyMethod) {
  auto config =
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withCompilationMode(hermes::vm::CompilationMode::SmartCompilation)
          .build();
  std::shared_ptr<hermes::vm::Runtime> runtime =
      hermes::vm::Runtime::create(config);

  // Parent Direct script padded > 64 KiB so SmartCompilation enables lazy mode
  // on the parent Context (context.isLazyCompilation() == true).
  std::string parentSrc =
      "function directPause() {\n"
      "  let x = 41;\n"
      "  debugger;\n"
      "  return x;\n"
      "}\n"
      "directPause();\n"
      "// " +
      std::string(66 * 1024, 'p') + "\n";

  // With Phase 2a native classes, the eval root itself compiles via DirectBCGen
  // while `evalMod` is materialized via nested IR fallback for the generator
  // functions/methods (`eagerFallback`, `*lazyGen`) inside the eval. Padded
  // > 64 KiB so SmartCompilation keeps >200B methods lazy.
  std::string evalSrc =
      "function* eagerFallback() { yield x; }\n"
      "class C {\n"
      "  m() { return x; }\n"
      "  lazyMethod() {\n"
      "    const p0 = 'padding to make lazyMethod exceed 200 bytes for lazy';\n"
      "    const p1 = 'more padding so lazyMethod stays a lazy CodeBlock';\n"
      "    const p2 = 'even more padding inside lazyMethod body';\n"
      "    return p0.length > 0 && p1.length > 0 && p2.length > 0\n"
      "        ? x + 1 : 0;\n"
      "  }\n"
      "  *lazyGen() {\n"
      "    const p0 = 'padding to make lazyGen exceed 200 bytes for lazy IR';\n"
      "    const p1 = 'more padding so lazyGen stays a lazy IR CodeBlock';\n"
      "    const p2 = 'even more padding inside lazyGen generator body';\n"
      "    yield p0.length > 0 && p1.length > 0 && p2.length > 0\n"
      "        ? x + 1 : 0;\n"
      "  }\n"
      "}\n"
      "new C();\n"
      "// " +
      std::string(66 * 1024, 'e') + "\n";

  bool verifiedEval = false;
  hermes::hbc::BCProviderFromSrc *parentProviderPtr = nullptr;
  runtime->getDebugger().setDidPauseCallback(
      [&](hermes::vm::InterpreterState state,
          PauseReason pauseReason,
          hermes::vm::HermesValue evalVal,
          const hermes::vm::Debugger::EvalResultMetadata &evalMeta,
          BreakpointID) {
        if (pauseReason != PauseReason::EvalComplete) {
          parentProviderPtr = llvh::cast<hermes::hbc::BCProviderFromSrc>(
              state.codeBlock->getRuntimeModule()->getBytecode());
          return hermes::vm::DebugCommand::makeEval(0, evalSrc);
        }

        EXPECT_NE(parentProviderPtr, nullptr);
        EXPECT_FALSE(evalMeta.isException) << evalMeta.exceptionDetails.text;
        EXPECT_TRUE(evalVal.isObject());
        if (!parentProviderPtr || evalMeta.isException || !evalVal.isObject()) {
          return hermes::vm::DebugCommand::makeContinue();
        }

        struct : hermes::vm::Locals {
          hermes::vm::PinnedValue<hermes::vm::JSObject> inst;
          hermes::vm::PinnedValue<hermes::vm::StringPrimitive> lazySym;
          hermes::vm::PinnedValue<hermes::vm::Callable> lazyCallable;
          hermes::vm::PinnedValue<hermes::vm::JSObject> genObj;
          hermes::vm::PinnedValue<hermes::vm::JSObject> nextResObj;
        } lv;
        hermes::vm::LocalsRAII lraii(*runtime, &lv);

        lv.inst.castAndSetHermesValue<hermes::vm::JSObject>(evalVal);
        lv.lazySym =
            hermes::vm::StringPrimitive::createNoThrow(*runtime, "lazyMethod");

        auto lazyPropRes = hermes::vm::JSObject::getComputed_RJS(
            lv.inst, *runtime, lv.lazySym);
        EXPECT_NE(lazyPropRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (lazyPropRes == hermes::vm::ExecutionStatus::EXCEPTION) {
          return hermes::vm::DebugCommand::makeContinue();
        }

        auto *lazyFn =
            hermes::vm::vmcast<hermes::vm::JSFunction>(lazyPropRes->get());
        lv.lazyCallable = lazyFn;
        hermes::vm::CodeBlock *lazyCB = lazyFn->getCodeBlock();
        auto *evalProvider = llvh::cast<hermes::hbc::BCProviderFromSrc>(
            lazyCB->getRuntimeModule()->getBytecode());
        EXPECT_NE(evalProvider, nullptr);
        if (!evalProvider) {
          return hermes::vm::DebugCommand::makeContinue();
        }

        // Standalone evalMod must exist and be distinct from parent's Module!
        EXPECT_NE(evalProvider->getModule(), nullptr);
        EXPECT_NE(evalProvider->getModule(), parentProviderPtr->getModule());

        // `lazyMethod` must initially be lazy before first call!
        EXPECT_TRUE(lazyCB->isLazy());

        // Invoke `inst.lazyMethod()` -> triggers Direct lazy compilation
        // using bridged `x` and returns 42!
        auto callRes = hermes::vm::Callable::executeCall0(
            lv.lazyCallable, *runtime, lv.inst);
        EXPECT_NE(callRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (callRes != hermes::vm::ExecutionStatus::EXCEPTION) {
          EXPECT_FALSE(lazyCB->isLazy());
          EXPECT_EQ(callRes->get().getNumber(), 42.0);
        }

        // Also verify `inst.lazyGen()` is initially lazy, compiles via nested
        // IR fallback inside standalone `evalMod`, and executing `.next()`
        // yields `{value: 42, done: false}` using bridged `x`.
        lv.lazySym =
            hermes::vm::StringPrimitive::createNoThrow(*runtime, "lazyGen");
        auto genPropRes = hermes::vm::JSObject::getComputed_RJS(
            lv.inst, *runtime, lv.lazySym);
        EXPECT_NE(genPropRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (genPropRes != hermes::vm::ExecutionStatus::EXCEPTION) {
          auto *genFn =
              hermes::vm::vmcast<hermes::vm::JSFunction>(genPropRes->get());
          lv.lazyCallable = genFn;
          hermes::vm::CodeBlock *genCB = genFn->getCodeBlock();
          EXPECT_TRUE(genCB->isLazy());
          auto genCallRes = hermes::vm::Callable::executeCall0(
              lv.lazyCallable, *runtime, lv.inst);
          EXPECT_NE(genCallRes, hermes::vm::ExecutionStatus::EXCEPTION);
          if (genCallRes != hermes::vm::ExecutionStatus::EXCEPTION) {
            EXPECT_FALSE(genCB->isLazy());
            EXPECT_TRUE(genCallRes->get().isObject());
            if (genCallRes->get().isObject()) {
              lv.genObj.castAndSetHermesValue<hermes::vm::JSObject>(
                  genCallRes->get());
              lv.lazySym =
                  hermes::vm::StringPrimitive::createNoThrow(*runtime, "next");
              auto nextPropRes = hermes::vm::JSObject::getComputed_RJS(
                  lv.genObj, *runtime, lv.lazySym);
              EXPECT_NE(nextPropRes, hermes::vm::ExecutionStatus::EXCEPTION);
              if (nextPropRes != hermes::vm::ExecutionStatus::EXCEPTION) {
                lv.lazyCallable.castAndSetHermesValue<hermes::vm::Callable>(
                    nextPropRes->get());
                auto nextCallRes = hermes::vm::Callable::executeCall0(
                    lv.lazyCallable, *runtime, lv.genObj);
                EXPECT_NE(nextCallRes, hermes::vm::ExecutionStatus::EXCEPTION);
                if (nextCallRes != hermes::vm::ExecutionStatus::EXCEPTION) {
                  EXPECT_TRUE(nextCallRes->get().isObject());
                  if (nextCallRes->get().isObject()) {
                    lv.nextResObj.castAndSetHermesValue<hermes::vm::JSObject>(
                        nextCallRes->get());
                    lv.lazySym = hermes::vm::StringPrimitive::createNoThrow(
                        *runtime, "value");
                    auto valRes = hermes::vm::JSObject::getComputed_RJS(
                        lv.nextResObj, *runtime, lv.lazySym);
                    EXPECT_NE(valRes, hermes::vm::ExecutionStatus::EXCEPTION);
                    if (valRes != hermes::vm::ExecutionStatus::EXCEPTION) {
                      EXPECT_TRUE(valRes->get().isNumber());
                      if (valRes->get().isNumber()) {
                        EXPECT_EQ(valRes->get().getNumber(), 42.0);
                      }
                    }
                    lv.lazySym = hermes::vm::StringPrimitive::createNoThrow(
                        *runtime, "done");
                    auto doneRes = hermes::vm::JSObject::getComputed_RJS(
                        lv.nextResObj, *runtime, lv.lazySym);
                    EXPECT_NE(doneRes, hermes::vm::ExecutionStatus::EXCEPTION);
                    if (doneRes != hermes::vm::ExecutionStatus::EXCEPTION) {
                      EXPECT_TRUE(doneRes->get().isBool());
                      if (doneRes->get().isBool()) {
                        EXPECT_FALSE(doneRes->get().getBool());
                      }
                    }
                  }
                }
              }
            }
          }
        }

        verifiedEval = true;
        return hermes::vm::DebugCommand::makeContinue();
      });

  hermes::hbc::CompileFlags parentFlags{};
  parentFlags.debug = true;
  parentFlags.lazy = true;
  parentFlags.directBCGen = true;
  parentFlags.enableTDZ = true;
  parentFlags.enableES6BlockScoping = true;

  auto [parentProvider, compileErr] = hermes::hbc::createBCProviderFromSrc(
      std::make_unique<hermes::OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(
              parentSrc, "eval_root_parent.js")),
      "eval_root_parent.js",
      {},
      parentFlags);
  ASSERT_NE(parentProvider, nullptr) << compileErr;

  auto runRes = runtime->runBytecode(
      std::move(parentProvider),
      hermes::vm::RuntimeModuleFlags{},
      "eval_root_parent.js",
      hermes::vm::Runtime::makeNullHandle<hermes::vm::Environment>());
  EXPECT_NE(runRes, hermes::vm::ExecutionStatus::EXCEPTION);
  EXPECT_TRUE(verifiedEval);
}

TEST(DirectDebuggerTest, DirectRootEvalWithNestedIRFallbackStandaloneTeardown) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  // Pure Direct module with NO prior fallback Module: pausing inside `f` and
  // running a Direct-root eval containing a nested async IR-fallback function
  // must allocate a standalone evalMod and tear down cleanly under ASan
  // without pushing raw evalMod* onto the parent's DirectScopeTable.
  const std::string src =
      "function f() {\n"
      "  let x = 41;\n"
      "  debugger;\n"
      "  return x;\n"
      "}\n"
      "f();\n";

  bool evaluated = false;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const auto &res = state.getEvalResult();
      EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
      EXPECT_EQ(res.value.asNumber(), 123.0);
      evaluated = true;
      return Command::continueExecution();
    }
    return Command::eval(
        "(function() { async function f() { return x + 1; } return 123; })()",
        0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "direct_eval_nested_fallback.js", {});
  EXPECT_TRUE(evaluated);
}

TEST(DirectDebuggerTest, EvalRootIRFallbackArrowArguments) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  const std::string src =
      "function outerNoArrows(a, b) {\n"
      "  debugger;\n"
      "}\n"
      "outerNoArrows(10, 20);\n"
      "function outer(a, b) {\n"
      "  debugger;\n"
      "  const inner = () => {\n"
      "    debugger;\n"
      "    return arguments[0] + arguments[1];\n"
      "  };\n"
      "  return inner();\n"
      "}\n"
      "globalThis.outerRes = outer(10, 20);\n";

  const std::string evalExpr =
      "class C { m() { return arguments[0]; } }; (() => arguments[0])()";

  std::vector<bool> evalIsUndef;
  std::vector<double> evalNums;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const auto &res = state.getEvalResult();
      EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
      evalIsUndef.push_back(res.value.isUndefined());
      evalNums.push_back(res.value.isNumber() ? res.value.asNumber() : -1.0);
      return Command::continueExecution();
    }
    return Command::eval(evalExpr, 0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "eval_root_arrow_args.js", {});
  ASSERT_EQ(evalIsUndef.size(), 3u);
  // Pause 0 (outerNoArrows) & Pause 1 (outer): non-arrow frame eval invokes
  // with 0 args so `arguments[0]` is undefined (matching IRGen), without
  // crashing in ESTreeIRGen::getDeclData.
  EXPECT_TRUE(evalIsUndef[0]);
  EXPECT_TRUE(evalIsUndef[1]);
  // Pause 2 (arrow `inner` inside `outer(10, 20)`): reads bridged captured
  // `arguments[0] === 10`.
  EXPECT_FALSE(evalIsUndef[2]);
  EXPECT_EQ(evalNums[2], 10.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "outerRes").asNumber(), 30.0);
}

TEST(DirectDebuggerTest, DirectClassNativeNoIRModuleAndLazyEval) {
  // 1. Top-level script with classes, super, fields, private elements, and
  //    static blocks must compile natively on DirectBCGen with ZERO IR Module.
  const std::string classSrc =
      "class Base {\n"
      "  static baseS = 10;\n"
      "  constructor(v) { this.v = v; }\n"
      "  getVal() { return this.v; }\n"
      "}\n"
      "class Sub extends Base {\n"
      "  #x = 5;\n"
      "  #sink = 0;\n"
      "  static #sf = 20;\n"
      "  static { this.init = super.baseS + this.#sf; }\n"
      "  constructor(v) { super(v); }\n"
      "  #m(k) { return this.#x * k; }\n"
      "  set #s(v) { this.#sink = v; }\n"
      "  run() {\n"
      "    this.#s = 7;\n"
      "    return super.getVal() + this.#m(2) + this.#sink;\n"
      "  }\n"
      "}\n"
      "new Sub(3).run() + Sub.init;\n";

  hermes::hbc::CompileFlags flags{};
  flags.debug = true;
  flags.directBCGen = true;
  flags.enableTDZ = true;
  flags.enableES6BlockScoping = true;
  auto [provider, err] = hermes::hbc::createBCProviderFromSrc(
      std::make_unique<hermes::OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(classSrc)),
      "direct_class_no_ir.js",
      {},
      flags);
  ASSERT_NE(provider, nullptr) << err;
  auto *pfs = llvh::cast<hermes::hbc::BCProviderFromSrc>(provider.get());
  EXPECT_EQ(pfs->getModule(), nullptr)
      << "Pure ES6 classes must compile natively without creating an IR Module";
  hermes::hbc::BytecodeModule *bm = pfs->getBytecodeModule();
  ASSERT_GT(bm->getNumFunctions(), 0u);
  for (uint32_t i = 0; i < bm->getNumFunctions(); ++i) {
    EXPECT_NE(bm->getFunction(i).getDirectMeta(), nullptr)
        << "Function " << i << " must have DirectFunctionMeta";
  }

  // 2. Debugger evalInFrame with a class containing a >200B lazyMethod() must
  //    also compile natively with ZERO IR Module and lazily compile on call.
  auto config =
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withCompilationMode(hermes::vm::CompilationMode::SmartCompilation)
          .build();
  std::shared_ptr<hermes::vm::Runtime> runtime =
      hermes::vm::Runtime::create(config);

  std::string parentSrc =
      "function directPause() {\n"
      "  let x = 41;\n"
      "  debugger;\n"
      "  return x;\n"
      "}\n"
      "directPause();\n"
      "// " +
      std::string(66 * 1024, 'p') + "\n";

  std::string evalSrc =
      "class EvalC {\n"
      "  #delta = 1;\n"
      "  lazyMethod() {\n"
      "    const p0 = 'padding to make lazyMethod exceed 200 bytes for lazy';\n"
      "    const p1 = 'more padding so lazyMethod stays a Direct lazy stub';\n"
      "    const p2 = 'even more padding inside Direct lazyMethod body';\n"
      "    return p0.length > 0 && p1.length > 0 && p2.length > 0\n"
      "        ? x + this.#delta : 0;\n"
      "  }\n"
      "}\n"
      "new EvalC();\n"
      "// " +
      std::string(66 * 1024, 'e') + "\n";

  bool verifiedEval = false;
  runtime->getDebugger().setDidPauseCallback(
      [&](hermes::vm::InterpreterState,
          PauseReason pauseReason,
          hermes::vm::HermesValue evalVal,
          const hermes::vm::Debugger::EvalResultMetadata &evalMeta,
          BreakpointID) {
        if (pauseReason != PauseReason::EvalComplete) {
          return hermes::vm::DebugCommand::makeEval(0, evalSrc);
        }
        EXPECT_FALSE(evalMeta.isException) << evalMeta.exceptionDetails.text;
        EXPECT_TRUE(evalVal.isObject());
        if (evalMeta.isException || !evalVal.isObject()) {
          return hermes::vm::DebugCommand::makeContinue();
        }
        struct : hermes::vm::Locals {
          hermes::vm::PinnedValue<hermes::vm::JSObject> inst;
          hermes::vm::PinnedValue<hermes::vm::StringPrimitive> lazySym;
          hermes::vm::PinnedValue<hermes::vm::Callable> lazyCallable;
        } lv;
        hermes::vm::LocalsRAII lraii(*runtime, &lv);

        lv.inst.castAndSetHermesValue<hermes::vm::JSObject>(evalVal);
        lv.lazySym =
            hermes::vm::StringPrimitive::createNoThrow(*runtime, "lazyMethod");
        auto propRes = hermes::vm::JSObject::getComputed_RJS(
            lv.inst, *runtime, lv.lazySym);
        EXPECT_NE(propRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (propRes == hermes::vm::ExecutionStatus::EXCEPTION) {
          return hermes::vm::DebugCommand::makeContinue();
        }
        auto *lazyFn =
            hermes::vm::vmcast<hermes::vm::JSFunction>(propRes->get());
        lv.lazyCallable = lazyFn;
        hermes::vm::CodeBlock *lazyCB = lazyFn->getCodeBlock();
        auto *evalProvider = llvh::cast<hermes::hbc::BCProviderFromSrc>(
            lazyCB->getRuntimeModule()->getBytecode());
        EXPECT_EQ(evalProvider->getModule(), nullptr)
            << "Class evalInFrame must compile with ZERO IR Module";
        EXPECT_TRUE(lazyCB->isLazy());

        auto callRes = hermes::vm::Callable::executeCall0(
            lv.lazyCallable, *runtime, lv.inst);
        EXPECT_NE(callRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (callRes != hermes::vm::ExecutionStatus::EXCEPTION) {
          EXPECT_FALSE(lazyCB->isLazy());
          EXPECT_EQ(callRes->get().getNumber(), 42.0);
        }
        verifiedEval = true;
        return hermes::vm::DebugCommand::makeContinue();
      });

  hermes::hbc::CompileFlags parentFlags{};
  parentFlags.debug = true;
  parentFlags.lazy = true;
  parentFlags.directBCGen = true;
  parentFlags.enableTDZ = true;
  parentFlags.enableES6BlockScoping = true;
  auto [parentProvider, compileErr] = hermes::hbc::createBCProviderFromSrc(
      std::make_unique<hermes::OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(
              parentSrc, "direct_class_eval_parent.js")),
      "direct_class_eval_parent.js",
      {},
      parentFlags);
  ASSERT_NE(parentProvider, nullptr) << compileErr;
  auto runRes = runtime->runBytecode(
      std::move(parentProvider),
      hermes::vm::RuntimeModuleFlags{},
      "direct_class_eval_parent.js",
      hermes::vm::Runtime::makeNullHandle<hermes::vm::Environment>());
  EXPECT_NE(runRes, hermes::vm::ExecutionStatus::EXCEPTION);
  EXPECT_TRUE(verifiedEval);
}

TEST(DirectDebuggerTest, DirectClassBreakpointsSteppingAndStaticBlockDebug) {
  auto runTest = [](hermes::vm::CompilationMode compMode) {
    auto rt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder()
            .withDirectBCGen(true)
            .withEnableTDZ(true)
            .withES6BlockScoping(true)
            .withCompilationMode(compMode)
            .build());

    // Pad constructor and method > 200B so ForceLazyCompilation compiles them
    // lazily, while keeping clear statement lines for breakpoints and stepping.
    const std::string src =
        "class SBase {\n" // 1
        "  static baseS = 10;\n" // 2
        "  constructor(a) {\n" // 3
        "    this.a = a;\n" // 4
        "  }\n" // 5
        "}\n" // 6
        "class SSub extends SBase {\n" // 7
        "  static #sPriv = 20;\n" // 8
        "  static #sMethod(k) { return this.#sPriv + k; }\n" // 9
        "  static {\n" // 10
        "    var sbVal = super.baseS + this.#sMethod(5);\n" // 11
        "    this.sbOut = sbVal;\n" // 12
        "  }\n" // 13
        "  pubField = this.a + 1;\n" // 14
        "  constructor(a) {\n" // 15
        "    const p0 = 'padding to make constructor exceed "
        "200 bytes for lazy';\n" // 16
        "    const p1 = 'more padding inside SSub constructor "
        "for lazy debug';\n" // 17
        "    super(p0.length > 0 && p1.length > 0 ? a : 0);\n" // 18
        "    this.after = this.pubField * 2;\n" // 19
        "  }\n" // 20
        "  compute(x) {\n" // 21
        "    const p0 = 'padding to make compute exceed "
        "200 bytes for lazy';\n" // 22
        "    const p1 = 'more padding inside compute method "
        "for lazy debug';\n" // 23
        "    let r = this.after + x;\n" // 24
        "    return p0.length > 0 && p1.length > 0 "
        "? r + SSub.sbOut : 0;\n" // 25
        "  }\n" // 26
        "}\n" // 27
        "function runAll() {\n" // 28
        "  let o = new SSub(4);\n" // 29
        "  return o.compute(3);\n" // 30
        "}\n"; // 31

    const std::string wrappedSrc =
        "function defineAndRun() {\n" + src + "  return runAll();\n}\n";
    rt->debugJavaScript(wrappedSrc, "class_bp_step.js", {});

    // Line numbers shift by +1 due to `function defineAndRun() {`.
    // 12: static block line `var sbVal = super.baseS + this.#sMethod(5);`
    // 15: instance field initializer `pubField = this.a + 1;`
    // 20: derived constructor `this.after = this.pubField * 2;`
    // 25: method `let r = this.after + x;`
    for (uint32_t ln : {12u, 15u, 20u, 25u}) {
      SourceLocation loc{};
      loc.fileName = "class_bp_step.js";
      loc.line = ln;
      loc.column = kInvalidLocation;
      auto bpId = rt->getDebugger().setBreakpoint(loc);
      ASSERT_NE(bpId, kInvalidBreakpoint);
    }

    std::vector<uint32_t> hitLines;
    bool steppedFromSb = false;
    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
      hitLines.push_back(line);
      if (line == 12 && !steppedFromSb) {
        steppedFromSb = true;
        return Command::step(StepMode::Over);
      }
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    auto res =
        rt->global().getPropertyAsFunction(*rt, "defineAndRun").call(*rt);
    // SSub.sbOut = 10 + 25 = 35; pubField = 5; after = 10; r = 13; total = 48.
    EXPECT_EQ(res.asNumber(), 48.0);
    // Must hit static block (12), step to (13), hit field init (15),
    // constructor (20), and method (25).
    const std::vector<uint32_t> expectedLines = {12u, 13u, 15u, 20u, 25u};
    EXPECT_EQ(hitLines, expectedLines);
  };

  runTest(hermes::vm::CompilationMode::ForceEagerCompilation);
  runTest(hermes::vm::CompilationMode::ForceLazyCompilation);
}

TEST(DirectDebuggerTest, DirectClassBaseAndDerivedConstructorEvalInFrame) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  const std::string cleanSrc =
      "class Base {\n"
      "  constructor(v) {\n"
      "    this.v = v;\n"
      "    this.tag = 'B';\n"
      "    debugger;\n"
      "  }\n"
      "}\n"
      "class BaseClean {\n"
      "  constructor(v) { this.v = v; }\n"
      "  get baseProp() { return this.v * 10; }\n"
      "}\n"
      "class SubEvalSuper extends BaseClean {\n"
      "  constructor() {\n"
      "    debugger;\n"
      "  }\n"
      "}\n"
      "class SubNormal extends BaseClean {\n"
      "  constructor(v) {\n"
      "    super(v);\n"
      "    debugger;\n"
      "  }\n"
      "}\n"
      "globalThis.baseInst = new Base(7);\n"
      "globalThis.subEvalInst = new SubEvalSuper();\n"
      "globalThis.subNormInst = new SubNormal(3);\n";

  struct EvalStep {
    std::string expr;
    std::function<void(const EvalResult &)> check;
  };
  std::vector<std::vector<EvalStep>> plans;

  // Pause 0: inside Base constructor (new Base(7)) — Direct eval AND
  // IR-fallback async arrow eval reading `this` & `new.target` (P1!).
  plans.push_back({
      {"this.tag + ':' + this.v",
       [&rt](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asString(*rt).utf8(*rt), "B:7");
       }},
      {"new.target === Base",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_TRUE(r.value.isBool() && r.value.getBool());
       }},
      {"(async () => this.tag + ':' + this.v + ':' + (new.target === Base))()"
       ".then(v => { globalThis.baseAsyncEval = v; }), 1",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 1.0);
       }},
  });

  // Pause 1: inside SubEvalSuper constructor BEFORE super().
  plans.push_back({
      {"this",
       [](const EvalResult &r) {
         EXPECT_TRUE(r.isException);
         EXPECT_NE(
             r.exceptionDetails.text.find("ReferenceError"), std::string::npos)
             << r.exceptionDetails.text;
       }},
      {"new.target === SubEvalSuper",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_TRUE(r.value.isBool() && r.value.getBool());
       }},
      {"super(10), this.v",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 10.0);
       }},
      {"super.baseProp",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 100.0);
       }},
  });

  // Pause 2: inside SubNormal constructor AFTER super(3).
  plans.push_back({
      {"this.v + super.baseProp",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 33.0);
       }},
      {"(async () => this.v + super.baseProp + "
       "(new.target === SubNormal ? 1 : 0))()"
       ".then(v => { globalThis.subAsyncEval = v; }), 1",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 1.0);
       }},
  });

  size_t pauseIdx = 0;
  size_t evalIdx = 0;
  size_t checksRan = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      plans[pauseIdx][evalIdx].check(state.getEvalResult());
      ++checksRan;
      ++evalIdx;
      if (evalIdx < plans[pauseIdx].size()) {
        return Command::eval(plans[pauseIdx][evalIdx].expr, 0);
      }
      ++pauseIdx;
      evalIdx = 0;
      return Command::continueExecution();
    }
    EXPECT_LT(pauseIdx, plans.size());
    evalIdx = 0;
    return Command::eval(plans[pauseIdx][0].expr, 0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(cleanSrc, "ctor_eval_in_frame.js", {});
  rt->drainMicrotasks();

  EXPECT_EQ(pauseIdx, plans.size());
  EXPECT_EQ(checksRan, 9u);
  EXPECT_EQ(
      rt->global().getProperty(*rt, "baseAsyncEval").asString(*rt).utf8(*rt),
      "B:7:true");
  EXPECT_EQ(
      rt->global()
          .getProperty(*rt, "subEvalInst")
          .asObject(*rt)
          .getProperty(*rt, "v")
          .asNumber(),
      10.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "subAsyncEval").asNumber(), 34.0);
}

TEST(DirectDebuggerTest, DirectClassHeritageComputedKeyAndPostClassScopeEval) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  // Verify evalInFrame inside heritage, inside computed key, and immediately
  // after class evaluation (confirming curLexScope_ & curDirectScopeID_
  // restoration per P7!).
  const std::string src =
      "function makeAndCheck(outerVal) {\n" // 1
      "  class HBase {\n" // 2
      "    static tag = 'HB';\n" // 3
      "  }\n" // 4
      "  function pickBase() { debugger; return HBase; }\n" // 5
      "  function pickKey() { debugger; return 'dyn'; }\n" // 6
      "  let before = outerVal + 1;\n" // 7
      "  class Sub extends pickBase() {\n" // 8
      "    #priv = 99;\n" // 9
      "    [pickKey()]() { return this.#priv + outerVal; }\n" // 10
      "  }\n" // 11
      "  let after = before + 2;\n" // 12
      "  debugger;\n" // 13
      "  return new Sub().dyn() + after;\n" // 14
      "}\n" // 15
      "globalThis.outVal = makeAndCheck(10);\n"; // 16

  // Pause 0: inside pickBase() -> inspect caller frame 1 (heritage eval inside
  //          classScope: `outerVal` & `before` visible, `Sub` in TDZ!).
  // Pause 1: inside pickKey() -> inspect caller frame 1 (computed key eval
  //          inside classScope: `outerVal` & `#priv in {}` works!).
  // Pause 2: at line 13 immediately after class Sub -> frame 0 must have
  //          restored outer `curLexScope_` & `curDirectScopeID_` (`outerVal`,
  //          `before`, `after`, `Sub.name` visible; `#priv in new Sub()` must
  //          FAIL Sema because we are no longer inside classScope!).
  struct FrameEval {
    uint32_t frame;
    std::string expr;
    std::function<void(const EvalResult &)> check;
  };
  std::vector<std::vector<FrameEval>> plans;
  plans.push_back({
      {1,
       "outerVal + before",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 21.0);
       }},
      {1,
       "Sub",
       [](const EvalResult &r) {
         EXPECT_TRUE(r.isException);
         EXPECT_NE(
             r.exceptionDetails.text.find("ReferenceError"), std::string::npos)
             << r.exceptionDetails.text;
       }},
  });
  plans.push_back({
      {1,
       "outerVal + before",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 21.0);
       }},
      {1,
       "#priv in {}",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_TRUE(r.value.isBool() && !r.value.getBool());
       }},
  });
  plans.push_back({
      {0,
       "outerVal + before + after",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 34.0);
       }},
      {0,
       "Sub.name",
       [&rt](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asString(*rt).utf8(*rt), "Sub");
       }},
      {0,
       "#priv in new Sub()",
       [](const EvalResult &r) {
         EXPECT_TRUE(r.isException)
             << "Post-class scope must not leak classScope private names";
       }},
  });

  size_t pauseIdx = 0;
  size_t evalIdx = 0;
  size_t checksRan = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      plans[pauseIdx][evalIdx].check(state.getEvalResult());
      ++checksRan;
      ++evalIdx;
      if (evalIdx < plans[pauseIdx].size()) {
        const auto &next = plans[pauseIdx][evalIdx];
        return Command::eval(next.expr, next.frame);
      }
      ++pauseIdx;
      evalIdx = 0;
      return Command::continueExecution();
    }
    EXPECT_LT(pauseIdx, plans.size());
    evalIdx = 0;
    const auto &first = plans[pauseIdx][0];
    return Command::eval(first.expr, first.frame);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "class_scope_restore.js", {});

  EXPECT_EQ(pauseIdx, plans.size());
  EXPECT_EQ(checksRan, 7u);
  // new Sub().dyn() = 99 + 10 = 109; after = 13; total = 122.
  EXPECT_EQ(rt->global().getProperty(*rt, "outVal").asNumber(), 122.0);
}

TEST(DirectDebuggerTest, DirectClassPrivateEvalDirectAndIRFallback) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  const std::string src =
      "class Secret {\n"
      "  #x = 10;\n"
      "  #sink = 0;\n"
      "  #gsVal = 20;\n"
      "  #m(k) { return this.#x * k; }\n"
      "  get #getOnly() { return this.#x + 1; }\n"
      "  set #setOnly(v) { this.#sink = v; }\n"
      "  get #gs() { return this.#gsVal; }\n"
      "  set #gs(v) { this.#gsVal = v; }\n"
      "  inspect() {\n"
      "    debugger;\n"
      "    return this.#sink + this.#gsVal;\n"
      "  }\n"
      "}\n"
      "globalThis.finalVal = new Secret().inspect();\n";

  struct EvalStep {
    std::string expr;
    std::function<void(const EvalResult &)> check;
  };
  std::vector<EvalStep> steps = {
      // Direct evals:
      {"this.#x + this.#m(3) + this.#getOnly",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         // 10 + 30 + 11 = 51
         EXPECT_EQ(r.value.asNumber(), 51.0);
       }},
      {"this.#setOnly = 42; this.#sink",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 42.0);
       }},
      {"this.#gs = this.#gs + 5; this.#gs",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 25.0);
       }},
      {"(#x in this) && (#m in this) && (#setOnly in this) && (#gs in this)",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_TRUE(r.value.isBool() && r.value.getBool());
       }},
      // IR-fallback eval via nested async arrow exercising bridged private
      // field, private method, standalone private getter, standalone private
      // setter (P2), getter/setter pair, and `#x in this`:
      {"(async () => {\n"
       "  this.#setOnly = 5;\n"
       "  this.#gs = this.#gs + 10;\n"
       "  return this.#x + this.#m(2) + this.#getOnly + this.#sink + this.#gs "
       "+ ((#x in this) ? 1 : 0);\n"
       "})().then(v => { globalThis.asyncPrivRes = v; }), 1",
       [](const EvalResult &r) {
         EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
         EXPECT_EQ(r.value.asNumber(), 1.0);
       }},
  };

  size_t stepIdx = 0;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      steps[stepIdx].check(state.getEvalResult());
      ++stepIdx;
      if (stepIdx < steps.size()) {
        return Command::eval(steps[stepIdx].expr, 0);
      }
      return Command::continueExecution();
    }
    return Command::eval(steps[0].expr, 0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "private_eval.js", {});
  rt->drainMicrotasks();

  EXPECT_EQ(stepIdx, steps.size());
  // Async body ran synchronously up to return:
  // #setOnly = 5 -> #sink = 5; #gs = 25 + 10 = 35;
  // return 10 + 20 + 11 + 5 + 35 + 1 = 82.
  EXPECT_EQ(rt->global().getProperty(*rt, "asyncPrivRes").asNumber(), 82.0);
  // inspect() returns this.#sink + this.#gsVal = 5 + 35 = 40.
  EXPECT_EQ(rt->global().getProperty(*rt, "finalVal").asNumber(), 40.0);
}

TEST(DirectDebuggerTest, StepOverJmpTypeOfIs) {
  auto rt = makeDirectDebugRuntime();

  const std::string src =
      "function testJmpTypeOfIs(x) {\n" // line 1
      "  if (typeof x === \"symbol\") {\n" // line 2
      "    return 1;\n" // line 3
      "  }\n" // line 4
      "  return 2;\n" // line 5
      "}\n"; // line 6

  rt->debugJavaScript(src, "jmp_typeof_is.js", {});

  SourceLocation bpLoc;
  bpLoc.fileName = "jmp_typeof_is.js";
  bpLoc.line = 2; // `if (typeof x === "symbol")` emits a taken JmpTypeOfIs
  BreakpointID bpId = rt->getDebugger().setBreakpoint(bpLoc);
  ASSERT_NE(bpId, kInvalidBreakpoint);
  ASSERT_TRUE(rt->getDebugger().getBreakpointInfo(bpId).resolved);

  std::vector<PauseReason> reasons;
  std::vector<uint32_t> lines;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    reasons.push_back(state.getPauseReason());
    uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
    lines.push_back(line);
    if (line < 5) {
      return Command::step(StepMode::Over);
    }
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  double res = rt->global()
                   .getPropertyAsFunction(*rt, "testJmpTypeOfIs")
                   .call(*rt, 1)
                   .asNumber();
  EXPECT_EQ(res, 2.0);

  const std::vector<PauseReason> expectedReasons{
      PauseReason::Breakpoint, PauseReason::StepFinish};
  const std::vector<uint32_t> expectedLines{2u, 5u};
  EXPECT_EQ(reasons, expectedReasons);
  EXPECT_EQ(lines, expectedLines);
}

#endif // HERMES_ENABLE_DIRECT_BCGEN

TEST_F(DebuggerAPITest, StepOverJmpTypeOfIsOptimized) {
  eval("function sink(v) { return v; }");

  const std::string src =
      "function testJmpTypeOfIsOpt(x) {\n" // line 1
      "  var y = 0;\n" // line 2
      "  if (typeof x === \"number\") {\n" // line 3
      "    y = 1;\n" // line 4
      "  } else {\n" // line 5
      "    y = 2;\n" // line 6
      "  }\n" // line 7
      "  sink(y);\n" // line 8
      "  return y;\n" // line 9
      "}\n"; // line 10

  hermes::hbc::CompileFlags flags{};
  flags.debug = true;
  flags.format = hermes::EmitBundle;

  hermes::BytecodeGenerationOptions opts{hermes::EmitBundle};
  opts.optimizationEnabled = true;

  auto [bcProvider, err] = hermes::hbc::createBCProviderFromSrc(
      std::make_unique<hermes::Buffer>(
          reinterpret_cast<const uint8_t *>(src.data()), src.size()),
      "jmp_typeof_is_opt.js",
      "",
      flags,
      "global",
      nullptr,
      nullptr,
      hermes::hbc::fullOptimizationPipeline,
      opts);
  ASSERT_NE(bcProvider, nullptr) << err;
  auto *bm = bcProvider->getBytecodeModule();
  ASSERT_NE(bm, nullptr);

  // Verify the IR optimizer + HBC ISel actually emitted OpCode::JmpTypeOfIs
  // in testJmpTypeOfIsOpt so stepping over line 3 exercises
  // Debugger::findJumpTarget's OpCode::JmpTypeOfIs branch even when
  // HERMES_ENABLE_DIRECT_BCGEN is OFF.
  bool foundJmpTypeOfIs = false;
  for (uint32_t i = 0, e = bm->getNumFunctions(); i < e; ++i) {
    auto opcodes = bm->getFunction(i).getOpcodeArray();
    for (size_t off = 0; off < opcodes.size();) {
      const auto *ip =
          reinterpret_cast<const hermes::inst::Inst *>(&opcodes[off]);
      if (ip->opCode == hermes::inst::OpCode::JmpTypeOfIs) {
        foundJmpTypeOfIs = true;
        break;
      }
      off += hermes::inst::getInstSize(ip->opCode);
    }
    if (foundJmpTypeOfIs)
      break;
  }
  ASSERT_TRUE(foundJmpTypeOfIs);

  std::string bytecode;
  llvh::raw_string_ostream bcStream{bytecode};
  hermes::hbc::serializeBytecodeModule(*bm, {}, bcStream, opts);
  bcStream.flush();

  rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(std::move(bytecode)),
      "jmp_typeof_is_opt.js");

  SourceLocation bpLoc;
  bpLoc.fileName = "jmp_typeof_is_opt.js";
  bpLoc.line = 3; // `if (typeof x === "number")` -> JmpTypeOfIs
  BreakpointID bpId = rt->getDebugger().setBreakpoint(bpLoc);
  ASSERT_NE(bpId, kInvalidBreakpoint);
  ASSERT_TRUE(rt->getDebugger().getBreakpointInfo(bpId).resolved);

  std::vector<PauseReason> reasons;
  std::vector<uint32_t> lines;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    reasons.push_back(state.getPauseReason());
    uint32_t line = state.getStackTrace().callFrameForIndex(0).location.line;
    lines.push_back(line);
    if (line < 8) {
      return Command::step(StepMode::Over);
    }
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);
  auto restoreObserver = llvh::make_scope_exit(
      [&]() { rt->getDebugger().setEventObserver(nullptr); });

  // Pass a number so JmpTypeOfIs takes the jump directly to line 8 (`sink(y)`).
  double res = rt->global()
                   .getPropertyAsFunction(*rt, "testJmpTypeOfIsOpt")
                   .call(*rt, 42)
                   .asNumber();
  EXPECT_EQ(res, 1.0);

  const std::vector<PauseReason> expectedReasons{
      PauseReason::Breakpoint, PauseReason::StepFinish};
  const std::vector<uint32_t> expectedLines{3u, 8u};
  EXPECT_EQ(reasons, expectedReasons);
  EXPECT_EQ(lines, expectedLines);
}

TEST(DebuggerTest, EvalNestedArrowThisInArrowFrame) {
  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder().withDirectBCGen(false).build());

  const std::string src =
      "function outer() {\n"
      "  const arr = () => {\n"
      "    debugger;\n"
      "    return this.a;\n"
      "  };\n"
      "  return arr();\n"
      "}\n"
      "globalThis.res = outer.call({a: 40});\n";

  std::vector<std::string> evalExprs = {
      "this.a",
      "(() => this.a)()",
  };
  size_t idx = 0;
  std::vector<double> results;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const auto &res = state.getEvalResult();
      EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
      if (!res.isException && res.value.isNumber()) {
        results.push_back(res.value.asNumber());
      }
      ++idx;
      if (idx < evalExprs.size()) {
        return Command::eval(evalExprs[idx], 0);
      }
      return Command::continueExecution();
    }
    return Command::eval(evalExprs[0], 0);
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->debugJavaScript(src, "ir_eval_arrow_this.js", {});
  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(results[0], 40.0);
  EXPECT_EQ(results[1], 40.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "res").asNumber(), 40.0);
}

namespace {

/// Names and values of the variables in one frame, innermost scope first.
using FrameVariables = std::vector<std::pair<std::string, std::string>>;

/// \return all the variables visible in frame \p frameIdx of \p state. Numbers
/// and undefined are shown by value, anything else as "other".
FrameVariables listVariables(const ProgramState &state, uint32_t frameIdx) {
  FrameVariables vars;
  auto lex = state.getLexicalInfo(frameIdx);
  for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
    for (uint32_t v = 0; v < lex.getVariablesCountInScope(s); ++v) {
      auto info = state.getVariableInfo(frameIdx, s, v);
      std::string value = "other";
      if (info.value.isUndefined())
        value = "undefined";
      else if (info.value.isNumber())
        value = std::to_string((int)info.value.asNumber());
      vars.emplace_back(info.name, std::move(value));
    }
  }
  return vars;
}

/// Run \p test for every way of compiling the debugged code, with and without
/// TDZ. \p test receives the new runtime and whether TDZ is enabled.
void forEachDebugRuntime(
    const std::function<void(HermesRuntime &, bool)> &test) {
  using hermes::vm::CompilationMode;
  for (bool direct : {false, true}) {
    for (auto mode :
         {CompilationMode::ForceEagerCompilation,
          CompilationMode::ForceLazyCompilation}) {
      for (bool enableTDZ : {false, true}) {
        SCOPED_TRACE(
            ::testing::Message()
            << "direct=" << direct
            << " lazy=" << (mode == CompilationMode::ForceLazyCompilation)
            << " tdz=" << enableTDZ);
        auto rt = makeHermesRuntime(
            hermes::vm::RuntimeConfig::Builder()
                .withDirectBCGen(direct)
                .withEnableTDZ(enableTDZ)
                .withCompilationMode(mode)
                .build());
        test(*rt, enableTDZ);
      }
    }
  }
}

} // namespace

// Parameter expressions put the parameters in a lexical scope of their own,
// outside the scope of the body.
TEST(DebuggerTest, ParameterScopeOfEveryFunctionKind) {
  // The arrow function pauses with `p` initialized but not `a`. The body has
  // its own `p`, separate from the parameter.
  const std::string params =
      "(p = 5, a = (() => { debugger; return 10; })(), get = () => p)";
  const std::string body =
      "var p; p = p + 1; debugger; globalThis.res = get();";
  const std::vector<std::string> sources{
      "function f" + params + " {" + body + "} f();",
      "function* f" + params + " {" + body + "} f().next();",
      "async function f" + params + " {" + body + "} f();",
      "var f = " + params + " => {" + body + "}; f();",
      "var f = async " + params + " => {" + body + "}; f();",
      "({ *m" + params + " {" + body + "} }).m().next();",
      "class C extends Object { constructor" + params + " { super(); " + body +
          "} } new C();",
  };

  // Evaluated in the frame of the function initializing its parameters.
  const std::vector<std::pair<std::string, double>> evals{
      {"p", 5},
      {"(() => p + 1)()", 6},
      {"(function* (z = p + 2) { yield z; })().next().value", 7},
      {"p = 8", 8},
  };

  forEachDebugRuntime([&](HermesRuntime &rt, bool enableTDZ) {
    for (const std::string &src : sources) {
      SCOPED_TRACE(src);
      size_t numPauses = 0;
      size_t numEvals = 0;
      CallbackEventObserver obs([&](Debugger &dbg) {
        const auto &state = dbg.getProgramState();
        if (state.getPauseReason() == PauseReason::DebuggerStatement) {
          if (++numPauses == 2) {
            const FrameVariables expected{
                {"p", "9"}, {"p", "8"}, {"a", "10"}, {"get", "other"}};
            EXPECT_EQ(listVariables(state, 0), expected);
            return Command::continueExecution();
          }
          const FrameVariables expected{
              {"p", "5"}, {"a", "undefined"}, {"get", "undefined"}};
          EXPECT_EQ(listVariables(state, 0), expected);
          EXPECT_EQ(listVariables(state, 1), expected);
          return Command::eval(evals[0].first, 1);
        }

        const auto &res = state.getEvalResult();
        if (numEvals == evals.size()) {
          // The last eval reads `a`, which is not initialized.
          EXPECT_EQ(res.isException, enableTDZ);
          EXPECT_TRUE(enableTDZ || res.value.isUndefined());
          return Command::continueExecution();
        }
        EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
        EXPECT_TRUE(
            res.value.isNumber() &&
            res.value.asNumber() == evals[numEvals].second)
            << evals[numEvals].first;
        ++numEvals;
        return Command::eval(
            numEvals == evals.size() ? "a" : evals[numEvals].first, 1);
      });
      rt.getDebugger().setEventObserver(&obs);
      rt.debugJavaScript(src, "params.js", {});
      rt.getDebugger().setEventObserver(nullptr);

      EXPECT_EQ(numPauses, 2u);
      EXPECT_EQ(numEvals, evals.size());
      // The closure in the parameters sees the parameter, not the body's `p`.
      EXPECT_EQ(rt.global().getProperty(rt, "res").asNumber(), 8.0);
      rt.global().setProperty(rt, "res", facebook::jsi::Value::undefined());
    }
  });
}

TEST(DebuggerTest, PauseInParameterExpressionOfGenerator) {
  const std::string src =
      "function* g(p = {k: 5},\n"
      "    a = p.none.none) {\n" // Throws.
      "  yield a;\n"
      "}\n"
      "debugger;\n"
      "try { g(); } catch (e) { }\n";

  forEachDebugRuntime([&](HermesRuntime &rt, bool) {
    std::vector<PauseReason> reasons;
    std::vector<double> results;
    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      switch (state.getPauseReason()) {
        case PauseReason::EvalComplete: {
          const auto &res = state.getEvalResult();
          EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
          if (res.value.isNumber())
            results.push_back(res.value.asNumber());
          const FrameVariables expected{{"p", "other"}, {"a", "undefined"}};
          EXPECT_EQ(listVariables(state, 0), expected);
          return Command::continueExecution();
        }
        case PauseReason::DebuggerStatement: {
          reasons.push_back(state.getPauseReason());
          SourceLocation loc;
          loc.fileName = "params_throw.js";
          loc.line = 2;
          EXPECT_NE(dbg.setBreakpoint(loc), kInvalidBreakpoint);
          dbg.setPauseOnThrowMode(PauseOnThrowMode::All);
          return Command::continueExecution();
        }
        default: {
          reasons.push_back(state.getPauseReason());
          // Do not pause again in the outer function of the generator.
          if (state.getPauseReason() == PauseReason::Exception)
            dbg.setPauseOnThrowMode(PauseOnThrowMode::None);
          EXPECT_EQ(
              state.getStackTrace().callFrameForIndex(0).location.line, 2u);
          return Command::eval("p.k", 0);
        }
      }
    });
    rt.getDebugger().setEventObserver(&obs);
    rt.debugJavaScript(src, "params_throw.js", {});
    rt.getDebugger().setEventObserver(nullptr);

    const std::vector<PauseReason> expectedReasons{
        PauseReason::DebuggerStatement,
        PauseReason::Breakpoint,
        PauseReason::Exception};
    EXPECT_EQ(reasons, expectedReasons);
    const std::vector<double> expectedResults{5, 5};
    EXPECT_EQ(results, expectedResults);
  });
}

#endif
