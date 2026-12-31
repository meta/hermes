/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifdef HERMES_ENABLE_DEBUGGER

#include <gtest/gtest.h>
#include <hermes/CompileJS.h>
#include <hermes/DebuggerAPI.h>
#include <hermes/hermes.h>
#include <jsi/instrumentation.h>
#include <chrono>
#include <deque>
#include <memory>
#include <thread>

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/BytecodeStream.h"
#include "hermes/BCGen/HBC/DebugInfo.h"
#ifdef HERMES_ENABLE_DIRECT_BCGEN
#include "hermes/BCGen/HBC/DirectBCGen.h"
#include "hermes/BCGen/HBC/DirectMeta.h"
#include "hermes/IRGen/IRGen.h"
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
           PauseReason::Exception,
           PauseReason::Exception}),
      observer.pauseReasons);

  ASSERT_EQ(3, observer.stackTraces[3].callFrameCount());
  ASSERT_EQ(
      "jsThrower", observer.stackTraces[3].callFrameForIndex(0).functionName);
  ASSERT_EQ(
      "(native)", observer.stackTraces[3].callFrameForIndex(1).functionName);
  ASSERT_EQ(
      "tester", observer.stackTraces[3].callFrameForIndex(2).functionName);
}

// Every exception causes one pause, also if native code between the functions
// passes it on, and if the exception before it was not caught in JavaScript.
TEST_F(DebuggerAPITest, PauseOnUncaughtExceptions) {
  using namespace facebook;

  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);
  rt->global().setProperty(
      *rt,
      "callThrower",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "callThrower"),
          0,
          [](jsi::Runtime &rt, const jsi::Value &, const jsi::Value *, size_t)
              -> jsi::Value {
            return rt.global().getPropertyAsFunction(rt, "thrower").call(rt);
          }));
  eval(
      "globalThis.thrower = function () { throw new Error('test'); };\n"
      "globalThis.main = function () { callThrower(); };");

  jsi::Function main = rt->global().getPropertyAsFunction(*rt, "main");
  for (size_t i = 1; i <= 2; ++i) {
    EXPECT_THROW(main.call(*rt), jsi::JSError);
    EXPECT_EQ(
        std::vector<PauseReason>(i, PauseReason::Exception),
        observer.pauseReasons);
  }
}

// Native code can catch an exception, or throw it on, without telling the
// debugger. Every exception causes one pause, whatever native code does.
TEST_F(DebuggerAPITest, PauseOnExceptionsAfterNativeCatch) {
  using namespace facebook;

  // Install a global function \p name that calls its first argument, and in the
  // case of an exception calls \p handler with it and the arguments.
  auto addCaller =
      [this](
          const char *name,
          std::function<void(
              jsi::Runtime &, jsi::JSError &, const jsi::Value *)> handler) {
        rt->global().setProperty(
            *rt,
            name,
            jsi::Function::createFromHostFunction(
                *rt,
                jsi::PropNameID::forAscii(*rt, name),
                1,
                [handler = std::move(handler)](
                    jsi::Runtime &rt,
                    const jsi::Value &,
                    const jsi::Value *args,
                    size_t) -> jsi::Value {
                  try {
                    return args[0].asObject(rt).asFunction(rt).call(rt);
                  } catch (jsi::JSError &e) {
                    handler(rt, e, args);
                  }
                  return jsi::Value::undefined();
                }));
      };
  addCaller(
      "ignoreError", [](jsi::Runtime &, jsi::JSError &, const jsi::Value *) {});
  addCaller("rethrow", [](jsi::Runtime &, jsi::JSError &e, const jsi::Value *) {
    throw jsi::JSError(e);
  });
  addCaller("wrap", [](jsi::Runtime &rt, jsi::JSError &, const jsi::Value *) {
    throw jsi::JSError(rt, jsi::String::createFromAscii(rt, "wrapped"));
  });
  // Call the second argument before throwing the exception on.
  addCaller(
      "cleanUp", [](jsi::Runtime &rt, jsi::JSError &e, const jsi::Value *args) {
        try {
          args[1].asObject(rt).asFunction(rt).call(rt);
        } catch (jsi::JSError &) {
        }
        throw jsi::JSError(e);
      });
  rt->global().setProperty(
      *rt,
      "throw2Natively",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "throw2Natively"),
          0,
          [](jsi::Runtime &rt, const jsi::Value &, const jsi::Value *, size_t)
              -> jsi::Value { throw jsi::JSError(rt, jsi::Value(2)); }));
  rt->global().setProperty(
      *rt,
      "resetMode",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "resetMode"),
          0,
          [this](jsi::Runtime &, const jsi::Value &, const jsi::Value *, size_t)
              -> jsi::Value {
            rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::None);
            rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);
            return {};
          }));
  eval(
      "globalThis.throw1 = function () { throw 1; };"
      "globalThis.throw2 = function () { throw 2; };"
      "globalThis.catch2 = function () { try { throw 2; } catch (e) {} };");

  auto run = [this](PauseOnThrowMode mode, const char *code) {
    rt->getDebugger().setPauseOnThrowMode(mode);
    observer.thrownValueStrings.clear();
    try {
      eval(std::string("(function () {") + code + "})();");
    } catch (jsi::JSError &) {
    }
    return observer.thrownValueStrings;
  };
  using Values = std::vector<std::string>;
  const auto All = PauseOnThrowMode::All;

  EXPECT_EQ(Values({"1", "3"}), run(All, "ignoreError(throw1); throw 3;"));
  // The same value again.
  EXPECT_EQ(Values({"1", "1"}), run(All, "ignoreError(throw1); throw 1;"));
  EXPECT_EQ(
      Values({"1", "1", "2"}),
      run(All, "ignoreError(throw1); ignoreError(throw1); throw2();"));
  EXPECT_EQ(
      Values({"1", "3"}),
      run(All, "try { rethrow(throw1); } catch (e) {} throw 3;"));
  EXPECT_EQ(
      Values({"1"}), run(All, "rethrow(function () { rethrow(throw1); });"));
  EXPECT_EQ(Values({"1", "wrapped"}), run(All, "wrap(throw1);"));
  // An exception that is thrown while another one unwinds.
  EXPECT_EQ(Values({"1", "2"}), run(All, "cleanUp(throw1, throw2);"));
  EXPECT_EQ(Values({"1", "2"}), run(All, "cleanUp(throw1, catch2);"));
  EXPECT_EQ(Values({"1", "1"}), run(All, "cleanUp(throw1, throw1);"));
  EXPECT_EQ(
      Values({"1", "1"}),
      run(All,
          "cleanUp(throw1, function () { try { throw 1; } catch (e) {} });"));
  // The VM catches exceptions too: that of return(), and of the getter.
  EXPECT_EQ(
      Values({"1", "2", "3"}),
      run(All,
          "try {"
          "  Array.from({"
          "    [Symbol.iterator]() {"
          "      return {next() { return {}; }, return: throw2};"
          "    }"
          "  }, throw1);"
          "} catch (e) {}"
          "throw 3;"));
  EXPECT_EQ(
      Values({"1", "3"}),
      run(All,
          "var e = new Error();"
          "Object.defineProperty(e, 'message', {get: throw1});"
          "e.stack;"
          "throw 3;"));

  // Array.from() ignores an exception from return().
  EXPECT_EQ(
      Values({"1", "2", "2"}),
      run(All,
          "try {"
          "  Array.from({"
          "    [Symbol.iterator]() {"
          "      return {next() { return {}; }, return: throw2};"
          "    }"
          "  }, throw1);"
          "} catch (e) {}"
          "throw2Natively();"));
  EXPECT_EQ(
      Values({"2", "2"}),
      run(All, "ignoreError(throw2); resetMode(); throw2Natively();"));

  // The debugger doesn't know that native code will catch the first one.
  EXPECT_EQ(
      Values({"1", "3"}),
      run(PauseOnThrowMode::Uncaught,
          "catch2(); ignoreError(throw1); catch2(); throw 3;"));
  EXPECT_EQ(
      Values({"1"}),
      run(PauseOnThrowMode::Uncaught,
          "cleanUp(throw1, function () { try { throw 1; } catch (e) {} });"));
  // The loop ignores an exception from return(). Later a native function throws
  // the same value. The loop also catches the first exception and throws it
  // again, which causes a second pause (dz `01a2c5a0-0e16`).
  EXPECT_EQ(
      Values({"1", "2", "1", "2"}),
      run(All,
          "try {"
          "  for (var x of {[Symbol.iterator]() {"
          "    return {next() { return {}; }, return: throw2};"
          "  }}) throw 1;"
          "} catch (e) {}"
          "throw2Natively();"));
}

// The debugger keeps the exceptions alive that it has reported.
TEST_F(DebuggerAPITest, PauseOnExceptionsWithGC) {
  using namespace facebook;

  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);
  rt->global().setProperty(
      *rt,
      "collectAndRethrow",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "collectAndRethrow"),
          1,
          [](jsi::Runtime &rt,
             const jsi::Value &,
             const jsi::Value *args,
             size_t) -> jsi::Value {
            try {
              return args[0].asObject(rt).asFunction(rt).call(rt);
            } catch (jsi::JSError &) {
              rt.instrumentation().collectGarbage("test");
              throw;
            }
          }));
  EXPECT_THROW(
      eval(
          "(function () {"
          "  collectAndRethrow(function () { throw {toString() { return 'x'; }}; });"
          "})();"),
      jsi::JSError);
  EXPECT_EQ(std::vector<std::string>({"x"}), observer.thrownValueStrings);
}

// Code that is evaluated during a pause doesn't affect the exception.
TEST_F(DebuggerAPITest, EvalWhilePausedOnException) {
  using namespace facebook;

  struct : public EventObserver {
    std::vector<PauseReason> reasons;
    Command didPause(Debugger &debugger) override {
      reasons.push_back(debugger.getProgramState().getPauseReason());
      return reasons.back() == PauseReason::Exception
          ? Command::eval("try { throw 1; } catch (e) {}", 0)
          : Command::continueExecution();
    }
  } evaluator;
  rt->getDebugger().setEventObserver(&evaluator);
  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);
  rt->global().setProperty(
      *rt,
      "call",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "call"),
          1,
          [](jsi::Runtime &rt,
             const jsi::Value &,
             const jsi::Value *args,
             size_t) -> jsi::Value {
            return args[0].asObject(rt).asFunction(rt).call(rt);
          }));
  EXPECT_THROW(
      eval("(function () { call(function () { throw 1; }); })();"),
      jsi::JSError);
  EXPECT_EQ(
      std::vector<PauseReason>(
          {PauseReason::Exception, PauseReason::EvalComplete}),
      evaluator.reasons);
}

// The debugger doesn't keep all exceptions alive that native code has caught.
TEST_F(DebuggerAPITest, PauseOnManyExceptionsAfterNativeCatch) {
  using namespace facebook;

  std::vector<jsi::WeakObject> objects;
  auto addFunction = [this](const char *name, jsi::HostFunctionType fn) {
    rt->global().setProperty(
        *rt,
        name,
        jsi::Function::createFromHostFunction(
            *rt, jsi::PropNameID::forAscii(*rt, name), 0, std::move(fn)));
  };
  addFunction(
      "create",
      [&objects](
          jsi::Runtime &rt, const jsi::Value &, const jsi::Value *, size_t) {
        jsi::Object object(rt);
        objects.emplace_back(rt, object);
        return object;
      });
  addFunction(
      "ignoreError",
      [](jsi::Runtime &rt, const jsi::Value &, const jsi::Value *args, size_t)
          -> jsi::Value {
        try {
          args[0].asObject(rt).asFunction(rt).call(rt);
        } catch (jsi::JSError &) {
        }
        return jsi::Value::undefined();
      });
  int numAliveAtEnd = 0;
  addFunction(
      "collect",
      [&objects, &numAliveAtEnd](
          jsi::Runtime &rt, const jsi::Value &, const jsi::Value *, size_t) {
        rt.instrumentation().collectGarbage("test");
        for (const auto &object : objects) {
          if (object.lock(rt).isObject())
            ++numAliveAtEnd;
        }
        return jsi::Value::undefined();
      });

  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);
  eval(
      "(function () {"
      "  for (var i = 0; i < 1000; ++i)"
      "    ignoreError(function () { throw {toString: String, o: create()}; });"
      "  collect();"
      "})();");
  EXPECT_LT(0, numAliveAtEnd);
  EXPECT_GT(100, numAliveAtEnd);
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

TEST(DebuggerScopeTest, EvalInForAwait) {
  // With block scoping, the loop has a scope for its head and one for each
  // iteration. Code evaluated in a paused frame finds the variables in these
  // and around the loop, also after the function was suspended.
  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withES6BlockScoping(true)
          .withEnableAsyncGenerators(true)
          .withMicrotaskQueue(true)
          .build());
  const std::string src = R"JS(
    function pause(value) {
      debugger;
      return value;
    }
    async function f(param) {
      let outer = "outer";
      for await (let item of pause([1, 2])) {
        let local = "local" + item;
        let capture = () => local + item;
        pause();
        await 0;
        pause();
      }
      pause();
    }
    f("param");
  )JS";

  std::vector<std::string> results;
  CallbackEventObserver observer([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      const EvalResult result = state.getEvalResult();
      results.push_back(
          result.isException ? result.exceptionDetails.text
                             : result.value.asString(*rt).utf8(*rt));
      return Command::continueExecution();
    }
    return Command::eval(
        "[param, outer, typeof item, typeof local == 'string' && local].join()",
        1);
  });
  rt->getDebugger().setEventObserver(&observer);
  rt->debugJavaScript(src, "for_await.js", {});
  rt->drainMicrotasks();

  const std::vector<std::string> expected{
      "param,outer,undefined,false",
      "param,outer,number,local1",
      "param,outer,number,local1",
      "param,outer,number,local2",
      "param,outer,number,local2",
      "param,outer,undefined,false"};
  EXPECT_EQ(results, expected);
}

TEST_F(DebuggerAPITest, StepOutOfUnloadedScriptTest) {
  // Step over the last statement of a script. The step continues past the end
  // of the script, so it finishes in the next script that runs, even if the
  // first one has been garbage collected by then.
  std::vector<std::pair<PauseReason, std::string>> pauses;
  CallbackEventObserver stepper([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    pauses.emplace_back(
        state.getPauseReason(),
        state.getStackTrace().callFrameForIndex(0).location.fileName);
    return pauses.size() == 1 ? Command::step(StepMode::Over)
                              : Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&stepper);
  auto restoreObserver = llvh::make_scope_exit(
      [&] { rt->getDebugger().setEventObserver(&observer); });
  auto isLoaded = [&](const std::string &fileName) {
    for (const auto &script : rt->getDebugger().getLoadedScripts())
      if (script.fileName == fileName)
        return true;
    return false;
  };

  rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>("debugger;"), "first.js");
  EXPECT_TRUE(isLoaded("first.js"));
  rt->instrumentation().collectGarbage("unload first.js");
  ASSERT_FALSE(isLoaded("first.js"));
  rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>("var x = 5;"), "second.js");

  EXPECT_EQ(
      (std::vector<std::pair<PauseReason, std::string>>{
          {PauseReason::DebuggerStatement, "first.js"},
          {PauseReason::StepFinish, "second.js"}}),
      pauses);
}

/// Run a script that calls a native function twice, which evaluates
/// "callee.js", calls the function that this returns, and then calls \p
/// beforeReturn. The first time, the function stops at a breakpoint on its
/// return and continues from there, so \p beforeReturn can remove a breakpoint
/// that was just passed.
/// \return the reasons for all pauses.
static std::vector<PauseReason> removePassedBreakpoint(
    HermesRuntime &rt,
    const std::function<void(BreakpointID)> &beforeReturn) {
  std::vector<PauseReason> pauseReasons;
  BreakpointID id = kInvalidBreakpoint;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    pauseReasons.push_back(state.getPauseReason());
    if (id == kInvalidBreakpoint) {
      // Stopped at the debugger statement of callee.js.
      SourceLocation loc = state.getStackTrace().callFrameForIndex(0).location;
      loc.line = 3;
      loc.column = 1;
      id = dbg.setBreakpoint(loc);
    }
    return Command::continueExecution();
  });
  rt.getDebugger().setEventObserver(&obs);
  auto resetObserver = llvh::make_scope_exit(
      [&] { rt.getDebugger().setEventObserver(nullptr); });

  rt.global().setProperty(
      rt,
      "native",
      facebook::jsi::Function::createFromHostFunction(
          rt,
          facebook::jsi::PropNameID::forAscii(rt, "native"),
          0,
          [&](facebook::jsi::Runtime &,
              const facebook::jsi::Value &,
              const facebook::jsi::Value *,
              size_t) {
            rt.evaluateJavaScript(
                  std::make_shared<facebook::jsi::StringBuffer>(
                      "debugger;\n(function(a) {\nreturn a;\n});"),
                  "callee.js")
                .asObject(rt)
                .asFunction(rt)
                .call(rt, 1);
            beforeReturn(id);
            return facebook::jsi::Value();
          }));
  rt.evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>("native(); native();"),
      "caller.js");
  return pauseReasons;
}

TEST_F(DebuggerAPITest, DeletePassedBreakpoint) {
  EXPECT_EQ(
      (std::vector<PauseReason>{
          PauseReason::DebuggerStatement,
          PauseReason::Breakpoint,
          PauseReason::DebuggerStatement}),
      removePassedBreakpoint(*rt, [&](BreakpointID id) {
        rt->getDebugger().deleteBreakpoint(id);
      }));
}

TEST_F(DebuggerAPITest, UnloadPassedBreakpoint) {
  EXPECT_EQ(
      (std::vector<PauseReason>{
          PauseReason::DebuggerStatement,
          PauseReason::Breakpoint,
          PauseReason::DebuggerStatement}),
      removePassedBreakpoint(*rt, [&](BreakpointID) {
        rt->instrumentation().collectGarbage("unload callee.js");
        for (const auto &script : rt->getDebugger().getLoadedScripts()) {
          ASSERT_NE("callee.js", script.fileName);
        }
      }));
}

/// Stop at a breakpoint at \p line and \p column of a script, request an async
/// pause there, and run \p command when it comes.
/// \return the reasons and the lines of all pauses.
static std::vector<std::pair<PauseReason, uint32_t>> asyncPauseAtBreakpoint(
    HermesRuntime &rt,
    uint32_t line,
    uint32_t column,
    const std::function<Command()> &command) {
  std::vector<std::pair<PauseReason, uint32_t>> pauses;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    SourceLocation loc = state.getStackTrace().callFrameForIndex(0).location;
    pauses.emplace_back(state.getPauseReason(), loc.line);
    switch (state.getPauseReason()) {
      case PauseReason::DebuggerStatement:
        loc.line = line;
        loc.column = column;
        dbg.setBreakpoint(loc);
        break;
      case PauseReason::Breakpoint:
        dbg.triggerAsyncPause(AsyncPauseKind::Explicit);
        break;
      case PauseReason::AsyncTriggerExplicit:
        return command();
      default:
        break;
    }
    return Command::continueExecution();
  });
  rt.getDebugger().setEventObserver(&obs);
  auto resetObserver = llvh::make_scope_exit(
      [&] { rt.getDebugger().setEventObserver(nullptr); });

  rt.evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(
          "var numCalls = 0;\n"
          "function callee() { ++numCalls; }\n"
          "function caller() {\n"
          "  callee();\n"
          "  return 1;\n"
          "}\n"
          "debugger;\n"
          "caller();\n"),
      "test.js");
  EXPECT_EQ(1, rt.global().getProperty(rt, "numCalls").asNumber());
  return pauses;
}

// The async pause comes before the call or the return executes, but the
// debugger must not stop at the breakpoint there again.
TEST_F(DebuggerAPITest, AsyncPauseAtBreakpointOnCallOrReturn) {
  using Pauses = std::vector<std::pair<PauseReason, uint32_t>>;
  // The call.
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 7},
          {PauseReason::Breakpoint, 4},
          {PauseReason::AsyncTriggerExplicit, 4}}),
      asyncPauseAtBreakpoint(*rt, 4, 9, Command::continueExecution));
  // The return.
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 7},
          {PauseReason::Breakpoint, 5},
          {PauseReason::AsyncTriggerExplicit, 5}}),
      asyncPauseAtBreakpoint(*rt, 5, 3, Command::continueExecution));
}

TEST_F(DebuggerAPITest, StepFromAsyncPauseAtBreakpointOnCall) {
  using Pauses = std::vector<std::pair<PauseReason, uint32_t>>;
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 7},
          {PauseReason::Breakpoint, 4},
          {PauseReason::AsyncTriggerExplicit, 4},
          {PauseReason::StepFinish, 5}}),
      asyncPauseAtBreakpoint(
          *rt, 4, 9, [] { return Command::step(StepMode::Over); }));
}

// JIT code doesn't support the debugger, so the JIT must not compile a function
// that was compiled for debugging, even if it is forced to compile everything.
struct DebuggerForceJITTest : public ::testing::Test {
  std::unique_ptr<HermesRuntime> rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withEnableJIT(true)
          .withForceJIT(true)
          .build());
};

TEST_F(DebuggerForceJITTest, DebugCodeStaysInInterpreter) {
  auto &debugger = rt->getDebugger();
  std::vector<std::pair<PauseReason, uint32_t>> pauses;
  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    PauseReason reason = state.getPauseReason();
    pauses.emplace_back(
        reason, state.getStackTrace().callFrameForIndex(0).location.line);
    if (reason == PauseReason::AsyncTriggerExplicit) {
      // Stop the infinite loop.
      rt->asyncTriggerTimeout();
    }
    return reason == PauseReason::Breakpoint ? Command::step(StepMode::Into)
                                             : Command::continueExecution();
  });
  debugger.setEventObserver(&obs);
  using Pauses = decltype(pauses);

  // The JIT compiles a function when it is called for the first time. All of
  // these but `fresh` are called before the debugger gets involved.
  rt->debugJavaScript(
      R"(function callee(x) {
  return x + 1;
}
function caller(x) {
  return callee(x);
}
function fresh(x) {
  return callee(x);
}
function statement(x) {
  debugger;
  return x;
}
function thrower(x) {
  try {
    if (x) throw x;
  } catch (e) {
    return e;
  }
}
function loop(x) {
  for (var i = x * 1e9; i > 0; --i) {}
}
caller(0);
thrower(0);
loop(0);
statement(0);
)",
      "test.js",
      {});
  EXPECT_EQ((Pauses{{PauseReason::DebuggerStatement, 11}}), pauses);
  pauses.clear();
  auto call = [&](const char *name) {
    return rt->global()
        .getPropertyAsFunction(*rt, name)
        .call(*rt, 1)
        .asNumber();
  };

  // A breakpoint, and a step into another function from there. When `fresh` is
  // called for the first time, its bytecode already contains the breakpoint.
  for (auto [name, line] : {std::pair("caller", 5u), std::pair("fresh", 8u)}) {
    SourceLocation loc;
    loc.fileName = "test.js";
    loc.line = line;
    BreakpointID id = debugger.setBreakpoint(loc);
    EXPECT_EQ(2, call(name));
    EXPECT_EQ(
        (Pauses{{PauseReason::Breakpoint, line}, {PauseReason::StepFinish, 2}}),
        pauses);
    debugger.deleteBreakpoint(id);
    pauses.clear();
  }

  // A pause on a throw.
  debugger.setPauseOnThrowMode(PauseOnThrowMode::All);
  EXPECT_EQ(1, call("thrower"));
  EXPECT_EQ((Pauses{{PauseReason::Exception, 16}}), pauses);
  debugger.setPauseOnThrowMode(PauseOnThrowMode::None);
  pauses.clear();

  // A pause requested by another thread while a long loop without calls runs.
  std::thread t([&debugger]() {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    debugger.triggerAsyncPause(AsyncPauseKind::Explicit);
  });
  EXPECT_THROW(call("loop"), facebook::jsi::JSError);
  t.join();
  EXPECT_EQ((Pauses{{PauseReason::AsyncTriggerExplicit, 22}}), pauses);
}

/// Compile a script whose value is a function of `x` with one statement, which
/// is on line 2 and returns \p expr. The bytecode has source locations, but not
/// full debug info.
static std::shared_ptr<const facebook::jsi::PreparedJavaScript> prepareFunction(
    HermesRuntime &rt,
    const std::string &expr) {
  std::string bytecode;
  EXPECT_TRUE(
      hermes::compileJS(
          "(function f(x) {\n  return " + expr + ";\n})",
          "test.js",
          bytecode,
          /* optimize */ false,
          /* emitAsyncBreakCheck */ false,
          /* diagHandler */ nullptr));
  return rt.prepareJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(std::move(bytecode)),
      "test.js");
}

// Two CodeBlocks for the same bytecode share its breakpoints, no matter which
// of them a breakpoint was set through.
TEST_F(DebuggerForceJITTest, BreakpointInSharedBytecode) {
  uint32_t numPauses = 0;
  CallbackEventObserver obs([&](Debugger &) {
    ++numPauses;
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  auto script = prepareFunction(*rt, "x + 1");
  auto evaluate = [&]() {
    return rt->evaluatePreparedJavaScript(script).asObject(*rt).asFunction(*rt);
  };
  facebook::jsi::Function first = evaluate();
  facebook::jsi::Function second = evaluate();

  SourceLocation loc;
  loc.fileName = "test.js";
  loc.line = 2;
  for (uint32_t i = 1; i <= 2; ++i) {
    numPauses = 0;
    BreakpointID id = rt->getDebugger().setBreakpoint(loc);
    EXPECT_EQ(2, first.call(*rt, 1).asNumber());
    EXPECT_EQ(1, numPauses);
    EXPECT_EQ(2, second.call(*rt, 1).asNumber());
    EXPECT_EQ(2, numPauses);
    rt->getDebugger().deleteBreakpoint(id);
    EXPECT_EQ(2, first.call(*rt, 1).asNumber());
    EXPECT_EQ(2, second.call(*rt, 1).asNumber());
    EXPECT_EQ(2, numPauses);
  }
}

// The same for a breakpoint on a call. When the callee returns, the interpreter
// needs the opcode of the call, which the breakpoint has replaced.
TEST_F(DebuggerForceJITTest, BreakpointOnCallInSharedBytecode) {
  uint32_t numPauses = 0;
  CallbackEventObserver obs([&](Debugger &) {
    ++numPauses;
    return Command::continueExecution();
  });
  rt->getDebugger().setEventObserver(&obs);

  auto script = prepareFunction(*rt, "x(1) + 1");
  auto evaluate = [&]() {
    return rt->evaluatePreparedJavaScript(script).asObject(*rt).asFunction(*rt);
  };
  facebook::jsi::Function first = evaluate();
  facebook::jsi::Function second = evaluate();
  // The JIT doesn't compile a function with full debug info, so the interpreter
  // runs the callee and returns from it.
  auto callee = rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(
          "(function (x) { debugger; return x; })"),
      "callee.js");

  SourceLocation loc;
  loc.fileName = "test.js";
  loc.line = 2;
  loc.column = 11;
  BreakpointID id = rt->getDebugger().setBreakpoint(loc);
  EXPECT_EQ(
      11, rt->getDebugger().getBreakpointInfo(id).resolvedLocation.column);
  for (auto *f : {&first, &second}) {
    numPauses = 0;
    EXPECT_EQ(2, f->call(*rt, callee).asNumber());
    // The breakpoint and the debugger statement.
    EXPECT_EQ(2, numPauses);
  }
}

/// \return the bytecode of \p source without any debug info.
static std::string compileWithoutDebugInfo(const std::string &source) {
  auto provider =
      hermes::hbc::createBCProviderFromSrc(
          std::make_unique<hermes::Buffer>(
              reinterpret_cast<const uint8_t *>(source.c_str()), source.size()),
          "",
          "",
          {})
          .first;
  hermes::BytecodeGenerationOptions options{hermes::EmitBundle};
  options.stripDebugInfoSection = true;
  std::string bytecode;
  llvh::raw_string_ostream os{bytecode};
  hermes::hbc::serializeBytecodeModule(
      *provider->getBytecodeModule(), {}, os, options);
  return os.str();
}

// A step does not stop at the statements of a function without full debug info,
// but it stops at a debugger statement there.
TEST_F(DebuggerAPITest, StepToDebuggerStatementWithoutFullDebugInfo) {
  using Pauses = std::vector<std::pair<PauseReason, std::string>>;
  Pauses pauses;
  std::deque<StepMode> steps;
  CallbackEventObserver obs{[&](Debugger &debugger) {
    const auto &state = debugger.getProgramState();
    SourceLocation loc = state.getStackTrace().callFrameForIndex(0).location;
    pauses.emplace_back(
        state.getPauseReason(),
        loc.line == kInvalidLocation
            ? "unknown"
            : loc.fileName + ":" + std::to_string(loc.line));
    if (steps.empty())
      return Command::continueExecution();
    StepMode mode = steps.front();
    steps.pop_front();
    return Command::step(mode);
  }};
  rt->getDebugger().setEventObserver(&obs);

  rt->debugJavaScript(
      R"(function main(f) {
  debugger;
  f();
  return 1;
})",
      "main.js",
      {});
  const std::string expr = "(function () { x; debugger; x; debugger; })()";
  facebook::jsi::Function withLocations =
      rt->evaluatePreparedJavaScript(prepareFunction(*rt, expr))
          .asObject(*rt)
          .asFunction(*rt);
  facebook::jsi::Function withoutLocations =
      rt->evaluateJavaScript(
            std::make_shared<facebook::jsi::StringBuffer>(
                compileWithoutDebugInfo("(function (x) { " + expr + " })")),
            "")
          .asObject(*rt)
          .asFunction(*rt);

  auto run = [&](const facebook::jsi::Function &f) {
    pauses.clear();
    steps = {StepMode::Over, StepMode::Into, StepMode::Into, StepMode::Over};
    rt->global().getPropertyAsFunction(*rt, "main").call(*rt, f);
    return pauses;
  };
  auto expected = [](const char *location) {
    return Pauses{
        {PauseReason::DebuggerStatement, "main.js:2"},
        {PauseReason::StepFinish, "main.js:3"},
        {PauseReason::StepFinish, location},
        {PauseReason::StepFinish, location},
        {PauseReason::StepFinish, "main.js:3"}};
  };
  EXPECT_EQ(expected("test.js:2"), run(withLocations));
  EXPECT_EQ(expected("unknown"), run(withoutLocations));

  // Step from one debugger statement to the other.
  pauses.clear();
  steps = {StepMode::Over};
  withoutLocations.call(*rt);
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, "unknown"},
          {PauseReason::StepFinish, "unknown"}}),
      pauses);
}

// A step over a recursive call ends after the call. The inner calls also run
// the instruction there. They must pause at a debugger statement or a
// breakpoint, but not because of the step.
TEST_F(DebuggerAPITest, StepOverRecursiveCall) {
  // The reasons for all pauses, the lines, and how many calls are active.
  using Pauses = std::vector<std::tuple<PauseReason, uint32_t, uint32_t>>;
  Pauses pauses;
  std::deque<StepMode> steps;
  CallbackEventObserver obs{[&](Debugger &debugger) {
    const auto &state = debugger.getProgramState();
    StackTrace stack = state.getStackTrace();
    pauses.emplace_back(
        state.getPauseReason(),
        stack.callFrameForIndex(0).location.line,
        stack.callFrameCount());
    if (steps.empty())
      return Command::continueExecution();
    StepMode mode = steps.front();
    steps.pop_front();
    return Command::step(mode);
  }};
  Debugger &debugger = rt->getDebugger();
  debugger.setEventObserver(&obs);

  rt->debugJavaScript(
      R"(function f(n) {
  if (n === 2) debugger;
  if (n)
    f(n - 1);
  debugger;
}
function g(n) {
  if (n === 2) debugger;
  if (n)
    g(n - 1);
  n + 1;
})",
      "f.js",
      {});
  // Step to the call, and then over it.
  auto run = [&](const char *name) {
    pauses.clear();
    steps = {StepMode::Over, StepMode::Over, StepMode::Over};
    rt->global().getPropertyAsFunction(*rt, name).call(*rt, 2);
    return pauses;
  };

  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 2, 1},
          {PauseReason::StepFinish, 3, 1},
          {PauseReason::StepFinish, 4, 1},
          {PauseReason::DebuggerStatement, 5, 3},
          {PauseReason::DebuggerStatement, 5, 2},
          {PauseReason::DebuggerStatement, 5, 1}}),
      run("f"));

  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 8, 1},
          {PauseReason::StepFinish, 9, 1},
          {PauseReason::StepFinish, 10, 1},
          {PauseReason::StepFinish, 11, 1}}),
      run("g"));

  SourceLocation loc;
  loc.fileName = "f.js";
  loc.line = 11;
  debugger.setBreakpointCondition(debugger.setBreakpoint(loc), "n === 1");
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 8, 1},
          {PauseReason::StepFinish, 9, 1},
          {PauseReason::StepFinish, 10, 1},
          {PauseReason::Breakpoint, 11, 2}}),
      run("g"));
}

#if HERMESVM_JIT
/// \return the JIT code that a call of the global function \p name of \p rt
/// runs, or null.
static hermes::vm::JITCompiledFunctionPtr getJITCode(
    HermesRuntime &rt,
    const char *name) {
  using namespace hermes::vm;
  auto &runtime = *static_cast<hermes::vm::Runtime *>(rt.getVMRuntimeUnsafe());
  struct : public Locals {
    PinnedValue<SymbolID> sym;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.sym =
      *runtime.getIdentifierTable().getSymbolID(runtime, createASCIIRef(name));
  auto fn = JSObject::getNamed_RJS(runtime.getGlobal(), runtime, *lv.sym);
  return vmcast<JSFunction>(fn->get())->getCodeBlock()->getJITCompiled();
}

/// The JIT compiles functions without full debug info. These tests use the
/// debugger on functions that have been compiled already.
struct DebuggerCompiledCodeTest : public DebuggerForceJITTest {
  using Pauses = std::vector<std::pair<PauseReason, uint32_t>>;

  /// The reasons for all pauses, and the lines where they were.
  Pauses pauses;
  /// The commands for the next pauses. After that, the program continues.
  std::deque<StepMode> steps;
  /// If set, every pause changes the mode for the following exceptions to this.
  llvh::Optional<PauseOnThrowMode> pauseOnThrowMode;
  CallbackEventObserver observer{[this](Debugger &debugger) {
    const auto &state = debugger.getProgramState();
    pauses.emplace_back(
        state.getPauseReason(),
        state.getStackTrace().callFrameForIndex(0).location.line);
    if (pauseOnThrowMode)
      debugger.setPauseOnThrowMode(*pauseOnThrowMode);
    if (steps.empty())
      return Command::continueExecution();
    StepMode mode = steps.front();
    steps.pop_front();
    return Command::step(mode);
  }};

  DebuggerCompiledCodeTest() {
    rt->getDebugger().setEventObserver(&observer);
  }

  /// Define the global function \p name with the parameter `x`, which returns
  /// \p expr on line 2. Call it with \p arg, so that it is compiled.
  void defineCompiled(
      const char *name,
      const std::string &expr,
      const facebook::jsi::Value &arg) {
    auto fn = rt->evaluatePreparedJavaScript(prepareFunction(*rt, expr))
                  .asObject(*rt)
                  .asFunction(*rt);
    rt->global().setProperty(*rt, name, fn);
    fn.call(*rt, arg);
    // Without AVX the x86-64 JIT is off.
    EXPECT_EQ(
        static_cast<hermes::vm::Runtime *>(rt->getVMRuntimeUnsafe())
            ->getJITContext()
            .isEnabled(),
        getJITCode(*rt, name) != nullptr);
  }

  /// Call the global function \p name with \p arg.
  /// \return the result, which must be a number.
  double call(const char *name, const facebook::jsi::Value &arg) {
    return rt->global()
        .getPropertyAsFunction(*rt, name)
        .call(*rt, arg)
        .asNumber();
  }

  /// \return the global variable \p name.
  facebook::jsi::Value global(const char *name) {
    return rt->global().getProperty(*rt, name);
  }
};

TEST_F(DebuggerCompiledCodeTest, Breakpoint) {
  defineCompiled("fn", "x + 1", 1);
  SourceLocation loc;
  loc.fileName = "test.js";
  loc.line = 2;
  for (int i = 0; i < 2; ++i) {
    BreakpointID id = rt->getDebugger().setBreakpoint(loc);
    EXPECT_EQ(2, call("fn", 1));
    EXPECT_EQ((Pauses{{PauseReason::Breakpoint, 2}}), pauses);
    pauses.clear();
    rt->getDebugger().deleteBreakpoint(id);
    EXPECT_EQ(2, call("fn", 1));
    EXPECT_EQ(Pauses{}, pauses);
  }
}

TEST_F(DebuggerCompiledCodeTest, PauseOnThrow) {
  defineCompiled("fn", "x.a", facebook::jsi::Object(*rt));
  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::All);
  EXPECT_THROW(
      call("fn", facebook::jsi::Value::undefined()), facebook::jsi::JSError);
  EXPECT_EQ((Pauses{{PauseReason::Exception, 2}}), pauses);
}

// JIT code that is already running throws a value again after native code has
// caught it.
TEST_F(DebuggerCompiledCodeTest, ThrowAfterNativeCatch) {
  using namespace facebook;

  rt->global().setProperty(
      *rt,
      "ignoreError",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "ignoreError"),
          1,
          [](jsi::Runtime &rt,
             const jsi::Value &,
             const jsi::Value *args,
             size_t) -> jsi::Value {
            try {
              args[0].asObject(rt).asFunction(rt).call(rt);
            } catch (jsi::JSError &) {
            }
            return jsi::Value::undefined();
          }));
  rt->debugJavaScript(
      R"(function callback() {
  if (stop) debugger;
  throw 1;
}
function caller(f) {
  return f(callback);
}
var stop = false;)",
      "caller.js",
      {});
  defineCompiled(
      "fn",
      "(function () {"
      "  ignoreError(x); ignoreError(x); if (stop) throw 1; return 1;"
      "})()",
      global("callback"));
  // JIT code doesn't pause itself, but its caller does.
  uint32_t line = getJITCode(*rt, "fn") ? 6 : 2;
  rt->global().setProperty(*rt, "stop", true);
  pauseOnThrowMode = PauseOnThrowMode::All;
  EXPECT_THROW(call("caller", global("fn")), jsi::JSError);
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 2},
          {PauseReason::Exception, 3},
          {PauseReason::DebuggerStatement, 2},
          {PauseReason::Exception, 3},
          {PauseReason::Exception, line}}),
      pauses);
}

// JIT code that is already running closes an iterator, and ignores an exception
// from that. Later native code throws the same value.
TEST_F(DebuggerCompiledCodeTest, ThrowAfterIteratorClose) {
  using namespace facebook;

  rt->global().setProperty(
      *rt,
      "throw2Natively",
      jsi::Function::createFromHostFunction(
          *rt,
          jsi::PropNameID::forAscii(*rt, "throw2Natively"),
          0,
          [](jsi::Runtime &rt, const jsi::Value &, const jsi::Value *, size_t)
              -> jsi::Value { throw jsi::JSError(rt, jsi::Value(2)); }));
  rt->debugJavaScript(
      R"(var stop = false;
var iterable = {
  [Symbol.iterator]() { return this; },
  next() {
    if (stop) debugger;
    return {done: !stop};
  },
  return() {
    throw 2;
  },
};
function caller(f) {
  try {
    f(iterable);
  } catch (e) {}
  throw2Natively();
})",
      "caller.js",
      {});
  defineCompiled(
      "fn",
      "(function () { for (var y of x) throw 1; })()",
      global("iterable"));
  if (!getJITCode(*rt, "fn"))
    return;
  rt->global().setProperty(*rt, "stop", true);
  pauseOnThrowMode = PauseOnThrowMode::All;
  EXPECT_THROW(call("caller", global("fn")), jsi::JSError);
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 5},
          {PauseReason::Exception, 9},
          {PauseReason::Exception, 14},
          {PauseReason::Exception, 16}}),
      pauses);
}

TEST_F(DebuggerCompiledCodeTest, DebuggerStatement) {
  // The inner function has been compiled if it can be. The outer one has been.
  defineCompiled("fn", "(function () { debugger; return x; })()", 1);
  pauses.clear();
  EXPECT_EQ(1, call("fn", 1));
  EXPECT_EQ((Pauses{{PauseReason::DebuggerStatement, 2}}), pauses);
}

// Steps through a function without full debug info don't stop in it, but in the
// functions that it calls or that called it.
TEST_F(DebuggerCompiledCodeTest, Step) {
  rt->debugJavaScript(
      R"(function callback() {
  return 1;
}
function caller(f) {
  debugger;
  var result = f(callback);
  return result;
})",
      "caller.js",
      {});
  defineCompiled("fn", "x() + 1", global("callback"));
  steps = {StepMode::Into, StepMode::Into, StepMode::Out, StepMode::Over};
  EXPECT_EQ(2, call("caller", global("fn")));
  EXPECT_EQ(
      (Pauses{
          {PauseReason::DebuggerStatement, 5},
          {PauseReason::StepFinish, 6},
          {PauseReason::StepFinish, 2},
          {PauseReason::StepFinish, 6},
          {PauseReason::StepFinish, 7}}),
      pauses);
}

// JIT code that is already running when the debugger stops for the first time
// can't stop, but a step out of a function that it called ends in its caller.
TEST_F(DebuggerCompiledCodeTest, StepOutThroughRunningCode) {
  rt->debugJavaScript(
      R"(function callback() {
  if (stop) debugger;
  return 1;
}
function caller(f) {
  var result = f(callback);
  return result;
}
var stop = false;)",
      "caller.js",
      {});
  defineCompiled("fn", "x() + 1", global("callback"));
  rt->global().setProperty(*rt, "stop", true);
  // Afterwards the function runs in the interpreter, with the same result.
  for (int i = 0; i < 2; ++i) {
    pauses.clear();
    steps = {StepMode::Out};
    EXPECT_EQ(2, call("caller", global("fn")));
    EXPECT_EQ(
        (Pauses{
            {PauseReason::DebuggerStatement, 2}, {PauseReason::StepFinish, 6}}),
        pauses);
    EXPECT_EQ(nullptr, getJITCode(*rt, "fn"));
  }
}

// A step from the end of a function that native code called sets no breakpoint.
// It ends in a function that native code calls later, and must go through all
// others in the interpreter until then.
TEST_F(DebuggerCompiledCodeTest, StepOutToNativeCode) {
  rt->global().setProperty(
      *rt,
      "pause",
      facebook::jsi::Function::createFromHostFunction(
          *rt,
          facebook::jsi::PropNameID::forAscii(*rt, "pause"),
          0,
          [this](
              facebook::jsi::Runtime &,
              const facebook::jsi::Value &,
              const facebook::jsi::Value *,
              size_t) {
            rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
            return facebook::jsi::Value::undefined();
          }));
  rt->debugJavaScript(
      R"(function callback() {
  return 1;
})",
      "callback.js",
      {});
  defineCompiled("fn", "x() + 1", global("callback"));

  // The JIT leaves this function to the interpreter because of the debugger
  // statement. There is no AsyncBreakCheck, so the pause is at the Ret.
  std::string bytecode;
  EXPECT_TRUE(
      hermes::compileJS(
          "(function f(x) {\n  if (x) debugger;\n  pause();\n})",
          "test.js",
          bytecode,
          /* optimize */ false));
  steps = {StepMode::Over};
  rt->evaluateJavaScript(
        std::make_shared<facebook::jsi::StringBuffer>(std::move(bytecode)),
        "test.js")
      .asObject(*rt)
      .asFunction(*rt)
      .call(*rt);
  EXPECT_EQ((Pauses{{PauseReason::AsyncTriggerExplicit, 3}}), pauses);
  pauses.clear();

  // The step goes through this function, which has no full debug info, and over
  // its call.
  EXPECT_EQ(2, call("fn", global("callback")));
  EXPECT_EQ(Pauses{}, pauses);
  EXPECT_EQ(1, call("callback", facebook::jsi::Value::undefined()));
  EXPECT_EQ((Pauses{{PauseReason::StepFinish, 2}}), pauses);
}

/// JIT code that is already running when the debugger stops for the first time,
/// and catches an exception that an interpreted function throws after that.
struct DebuggerCatchInRunningCodeTest : public DebuggerCompiledCodeTest {
  DebuggerCatchInRunningCodeTest() {
    using namespace facebook;

    rt->global().setProperty(
        *rt,
        "throw1Natively",
        jsi::Function::createFromHostFunction(
            *rt,
            jsi::PropNameID::forAscii(*rt, "throw1Natively"),
            0,
            [](jsi::Runtime &rt, const jsi::Value &, const jsi::Value *, size_t)
                -> jsi::Value { throw jsi::JSError(rt, jsi::Value(1)); }));
    rt->debugJavaScript(
        R"(function thrower() {
  if (stop) debugger;
  throw 1;
}
function callback() {
  thrower();
}
function caller(f) {
  var result = f(callback);
  try {
    throw1Natively();
  } catch (e) {
    result += e;
  }
  return result;
}
var stop = false;)",
        "caller.js",
        {});
    // Both functions are compiled, and neither has full debug info.
    defineCompiled(
        "fn",
        "(function () { try { x(); } catch (e) { return e; } })()",
        global("callback"));
    rt->global().setProperty(*rt, "stop", true);
  }

  /// Run the program with the commands \p steps, and expect that it pauses at
  /// \p expected. JIT code runs only the first time. The interpreter must do
  /// the same.
  void expectPauses(
      const Pauses &expected,
      const std::deque<StepMode> &steps = {}) {
    for (int i = 0; i < 2; ++i) {
      pauses.clear();
      this->steps = steps;
      EXPECT_EQ(2, call("caller", global("fn")));
      EXPECT_EQ(expected, pauses);
      EXPECT_EQ(nullptr, getJITCode(*rt, "fn"));
    }
  }
};

// The JIT code with the handler can't stop, so a step over the exception ends
// in the first caller that can.
TEST_F(DebuggerCatchInRunningCodeTest, Step) {
  expectPauses(
      {{PauseReason::DebuggerStatement, 2},
       {PauseReason::StepFinish, 3},
       {PauseReason::StepFinish, 9}},
      {StepMode::Over, StepMode::Over});
}

TEST_F(DebuggerCatchInRunningCodeTest, IsCaught) {
  pauseOnThrowMode = PauseOnThrowMode::Uncaught;
  expectPauses({{PauseReason::DebuggerStatement, 2}});
}

TEST_F(DebuggerCatchInRunningCodeTest, NextException) {
  pauseOnThrowMode = PauseOnThrowMode::All;
  expectPauses(
      {{PauseReason::DebuggerStatement, 2},
       {PauseReason::Exception, 3},
       {PauseReason::Exception, 11}});
}
#endif // HERMESVM_JIT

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

  // Pause 1: Arrow function whose enclosing function captures arguments under
  // DebugInfoSetting::ALL even without syntactic references (Spec §10.1).
  pausePlans.push_back({
      {"arguments[0]",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 7.0);
       }},
      {"(() => arguments)().length",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 1.0);
       }},
      {"(() => arguments[0])()",
       [](const EvalResult &r) {
         ASSERT_FALSE(r.isException);
         EXPECT_EQ(r.value.asNumber(), 7.0);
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

TEST(DirectDebuggerTest, SmartCompilationNativeRollbackAndReuse) {
  auto resetStats = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();
#ifndef NDEBUG
  hermes::resetIRGenEntryCountForTest();
#endif

  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withCompilationMode(hermes::vm::CompilationMode::SmartCompilation)
          .build());

  // Pad overall script > 64 KiB for SmartCompilation, pad P & P2 > 160 B
  // (lazy), keep C1/C2/C3 strictly < 160 B (eager inside their parents' lazy
  // batches). C1 allocates object literal + source + debug before C2 hits TDZ.
  std::string src =
      "function P(a) {\n" // line 1
      "  let x = a + 1;\n" // line 2
      "  const p1 = 'padding to make lazy parent P exceed 160 bytes cleanly';\n"
      "  const p2 = 'more padding so P is lazy while C1 and C2 stay eager';\n"
      "  function C1() { 'show source'; return {a: x, b: 10}.a; }\n" // line 5
      "  function C2() { return bad; let bad = 1; }\n" // line 6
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

  // Calling P() compiles eager C1 then fails natively on C2 -> rollback +
  // cached error.
  bool pThrewFirst = false;
  try {
    rt->global().getPropertyAsFunction(*rt, "P").call(*rt, 5);
  } catch (const facebook::jsi::JSError &) {
    pThrewFirst = true;
  }
  EXPECT_TRUE(pThrewFirst);

  // Calling P() again must still throw the cached error.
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
  EXPECT_EQ(
      c3Src,
      "function C3() {\n"
      "    'show source';\n"
      "    return y + 30;\n"
      "  }");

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
#ifndef NDEBUG
  EXPECT_EQ(hermes::getIRGenEntryCountForTest(), 0u);
#endif
}

TEST(
    DirectDebuggerTest,
    NativeAsyncGeneratorInspectionAndEvalUnderDirectAncestors) {
  auto resetGenMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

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

TEST(DirectDebuggerTest, DirectRootEvalWithNestedGeneratorStandaloneTeardown) {
  auto resetGenMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  // Pure Direct module: pausing inside `f` and running a Direct-root eval
  // containing a nested async function must tear down cleanly under ASan.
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

TEST(DirectDebuggerTest, EvalRootNativeArrowArguments) {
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
  // Pause 2 (arrow `inner` inside `outer(10, 20)`): reads captured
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
  auto resetGenMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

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
  // nested async arrow eval reading `this` & `new.target`.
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

TEST(DirectDebuggerTest, DirectClassPrivateEvalInFrame) {
  auto resetGenMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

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
      // Nested async arrow eval exercising private field, private method,
      // standalone private getter, standalone private setter, getter/setter
      // pair, and `#x in this`:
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
  bpLoc.line = 2; // `if (typeof x === "symbol")` emits a taken jump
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

/// Compile a function with the optimizer that contains one branch on typeof,
/// check that the branch is \p expected, and step over it in \p rt with an
/// argument that makes it jump.
/// \param skipped statements that the jump goes over, on a single line.
static void stepOverOptimizedJmpTypeOfIs(
    HermesRuntime &rt,
    const std::string &skipped,
    hermes::inst::OpCode expected) {
  using hermes::inst::OpCode;

  const std::string src =
      "function testJmpTypeOfIsOpt(x) {\n" // line 1
      "  var y = 0;\n" // line 2
      "  if (typeof x === \"number\") {\n" // line 3
      "    y = 1;\n" // line 4
      "  } else {\n" // line 5
      "    y = 2; " +
      skipped +
      "\n" // line 6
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

  // Verify that the IR optimizer and HBC ISel emitted the expected jump, so
  // that stepping over line 3 exercises Debugger::findJumpTarget for it even
  // when HERMES_ENABLE_DIRECT_BCGEN is OFF.
  std::vector<OpCode> typeOfJumps;
  for (uint32_t i = 0, e = bm->getNumFunctions(); i < e; ++i) {
    auto opcodes = bm->getFunction(i).getOpcodeArray();
    for (size_t off = 0; off < opcodes.size();) {
      const auto *ip =
          reinterpret_cast<const hermes::inst::Inst *>(&opcodes[off]);
      if (ip->getOpCode() == OpCode::JmpTypeOfIs ||
          ip->getOpCode() == OpCode::JmpTypeOfIsLong) {
        typeOfJumps.push_back(ip->getOpCode());
      }
      off += hermes::inst::getInstSize(ip->getOpCode());
    }
  }
  ASSERT_EQ(typeOfJumps, std::vector<OpCode>{expected});

  std::string bytecode;
  llvh::raw_string_ostream bcStream{bytecode};
  hermes::hbc::serializeBytecodeModule(*bm, {}, bcStream, opts);
  bcStream.flush();

  rt.evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(std::move(bytecode)),
      "jmp_typeof_is_opt.js");

  SourceLocation bpLoc;
  bpLoc.fileName = "jmp_typeof_is_opt.js";
  bpLoc.line = 3; // `if (typeof x === "number")`
  BreakpointID bpId = rt.getDebugger().setBreakpoint(bpLoc);
  ASSERT_NE(bpId, kInvalidBreakpoint);
  ASSERT_TRUE(rt.getDebugger().getBreakpointInfo(bpId).resolved);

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
  rt.getDebugger().setEventObserver(&obs);
  auto restoreObserver = llvh::make_scope_exit(
      [&]() { rt.getDebugger().setEventObserver(nullptr); });

  // Pass a number so the jump goes directly to line 8 (`sink(y)`).
  double res = rt.global()
                   .getPropertyAsFunction(rt, "testJmpTypeOfIsOpt")
                   .call(rt, 42)
                   .asNumber();
  EXPECT_EQ(res, 1.0);

  const std::vector<PauseReason> expectedReasons{
      PauseReason::Breakpoint, PauseReason::StepFinish};
  const std::vector<uint32_t> expectedLines{3u, 8u};
  EXPECT_EQ(reasons, expectedReasons);
  EXPECT_EQ(lines, expectedLines);
}

TEST_F(DebuggerAPITest, StepOverJmpTypeOfIsOptimized) {
  eval("function sink(v) { return v; }");
  stepOverOptimizedJmpTypeOfIs(*rt, "", hermes::inst::OpCode::JmpTypeOfIs);
}

TEST_F(DebuggerAPITest, StepOverJmpTypeOfIsLongOptimized) {
  eval("function sink(v) { return v; }");
  // More than 127 bytes of bytecode.
  std::string skipped;
  for (int i = 0; i < 20; ++i)
    skipped += "sink(x); ";
  stepOverOptimizedJmpTypeOfIs(
      *rt, skipped, hermes::inst::OpCode::JmpTypeOfIsLong);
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

#ifdef HERMES_ENABLE_DIRECT_BCGEN
TEST(DirectDebuggerTest, NativeGeneratorAndAsyncTask2Execution) {
  auto resetMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withMicrotaskQueue(true)
          .build());

  const std::string src = R"JS(
    var out = [];

    // 1. Basic sync generator + expression spilling + resume values.
    function sum3(a, b, c) { return a * 100 + b * 10 + c; }
    function* genBasic() {
      var r = sum3(yield 1, yield 2, yield 3);
      return r;
    }
    var it1 = genBasic();
    out.push(it1.next().value);      // 1
    out.push(it1.next(4).value);     // 2
    out.push(it1.next(5).value);     // 3
    var fin1 = it1.next(6);
    out.push(fin1.value, fin1.done); // 456, true
    // Completed state: .next() -> undefined, .return(9) -> 9, .throw(7) throws 7.
    out.push(it1.next().value === undefined);
    out.push(it1.return(9).value);
    try { it1.throw(7); out.push("bad"); } catch (e) { out.push(e); }

    // 2. Zero-suspension generator + SuspendedStart .return/.throw.
    function* genZero() { return 42; }
    out.push(genZero().next().value);
    out.push(genZero().return(11).value);
    try { genZero().throw(12); out.push("bad"); } catch (e) { out.push(e); }

    // 3. Two consecutive caught re-entries do NOT mark state Completed.
    var reIt;
    function* genReentry() {
      var e1 = false, e2 = false;
      try { reIt.next(); } catch (e) { e1 = e instanceof TypeError; }
      try { reIt.next(); } catch (e) { e2 = e instanceof TypeError; }
      yield (e1 && e2);
      return "ok";
    }
    reIt = genReentry();
    out.push(reIt.next().value);
    out.push(reIt.next().value);

    // 4. try/catch across yield + .throw() + .return().
    function* genCatch() {
      try {
        yield 10;
      } catch (e) {
        yield e + 1;
      }
      return 99;
    }
    var itC = genCatch();
    out.push(itC.next().value);
    out.push(itC.throw(50).value);
    out.push(itC.next().value);

    // 5. Call-time declaration instantiation snapshot (ES2023 §10.2.11).
    var setA;
    function* genSnap(a = 1, b = (setA = function(x) { a = x; })) {
      var a;
      yield a;
    }
    var itS = genSnap();
    setA(9);
    out.push(itS.next().value); // 1 (NOT 9!)

    // 6. `this` in default param + `eval` + `arguments` + non-simple sloppy callee.
    function* genThis(a = this.x) { yield a; yield this.x; }
    var itT = genThis.call({x: 77});
    out.push(itT.next().value, itT.next().value);

    function* genEval() { eval("1"); yield 5; }
    out.push(genEval().next().value);

    function add2(a, b) { return a + b; }
    function* genArgs() {
      yield arguments.length;
      yield arguments[1];
      yield add2.apply(null, arguments);
    }
    var itA = genArgs(3, 4);
    out.push(itA.next().value, itA.next().value, itA.next().value);

    function* genCallee(a = 1) {
      try { yield arguments.callee; } catch (e) { yield e.name; }
    }
    out.push(genCallee().next().value); // "TypeError"

    // 7. Outer-only wide-mode retry executes and decodes inner's object literal.
    function sumArgs() { return arguments.length; }
    function one() { return 1; }
    var bigArgs = [];
    for (var i = 0; i < 260; ++i) bigArgs.push("one()");
    var wideOuterFn = eval("(function* wo(a = sumArgs(" + bigArgs.join(",") + ")) { yield {a: a}; })");
    out.push(wideOuterFn().next().value.a);

    // 8. Async functions, async arrows, rest args, parameter default throw,
    //    and derived constructor `async () => super()`.
    var asyncOut = [];
    async function afBasic(a, b, ...rest) {
      return a + b + rest.length + rest[0];
    }
    afBasic(1, 2, 10, 20).then(function(v) { asyncOut.push("af:" + v); });

    var afArrow = async () => 42;
    afArrow().then(function(v) { asyncOut.push("arrow:" + v); });

    async function afThrowParam(x = (function() { throw "badParam"; })()) {
      return x;
    }
    afThrowParam().catch(function(e) { asyncOut.push("catch:" + e); });

    class Base { constructor(v) { this.v = v; } }
    class Derived extends Base {
      constructor(v) {
        var init = async () => { super(v); return this.v; };
        return init();
      }
    }
    new Derived(88).then(function(v) { asyncOut.push("super:" + v); });

    globalThis.syncResult = out.join(",");
    globalThis.getAsyncResult = function() { return asyncOut.join(","); };
  )JS";

  rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(src), "task2_native.js");
  rt->drainMicrotasks();

  EXPECT_EQ(
      rt->global().getProperty(*rt, "syncResult").asString(*rt).utf8(*rt),
      "1,2,3,456,true,true,9,7,42,11,12,true,ok,10,51,99,1,77,77,5,2,4,7,TypeError,260");
  EXPECT_EQ(
      rt->global()
          .getPropertyAsFunction(*rt, "getAsyncResult")
          .call(*rt)
          .asString(*rt)
          .utf8(*rt),
      "af:15,arrow:42,catch:badParam,super:88");
}

TEST(DirectDebuggerTest, NativeGeneratorCleanupTask3Execution) {
  auto resetMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withMicrotaskQueue(true)
          .build());

  const std::string src = R"JS(
    var out = [];

    // 1. Nested try/finally return preservation when inner finally cancels
    //    intervening .return(2) with break L -> outer return 1 MUST survive!
    function* genNestedReturn() {
      try {
        return 1;
      } finally {
        L: try {
          yield 0;
        } finally {
          break L;
        }
      }
    }
    var itR = genNestedReturn();
    out.push(itR.next().value);      // 0
    out.push(itR.return(2).value);   // 1

    // 2. Labeled break crossing try/finally -> intervening try/catch -> try/finally
    //    with BOTH finalizers suspending!
    function* genCrossCatch() {
      var trace = [];
      outer: try {
        try {
          try {
            trace.push("b");
            break outer;
          } finally {
            yield "f1";
            trace.push("f1");
          }
        } catch (e) {
          trace.push("catch");
        }
      } finally {
        yield "f2";
        trace.push("f2");
      }
      return trace.join("-");
    }
    var itX = genCrossCatch();
    out.push(itX.next().value, itX.next().value, itX.next().value);

    // 3. Switch break crossing try/finally.
    function* genSwitch(x) {
      switch (x) {
        case 1:
          try {
            break;
          } finally {
            yield "swFin";
          }
      }
      return "afterSw";
    }
    var itSw = genSwitch(1);
    out.push(itSw.next().value, itSw.next().value);

    // 4. Live for-of iterator preserved across L_transferDispatch on continue +
    //    same-loop continue skips close while break/return/throw close iterator.
    function makeIter(vals, log, closeThrow, nextThrowAt) {
      var i = 0;
      return {
        [Symbol.iterator]() { return this; },
        next() {
          if (nextThrowAt === i) throw "nextErr";
          if (i < vals.length) return { value: vals[i++], done: false };
          return { value: undefined, done: true };
        },
        return() {
          log.push("close");
          if (closeThrow) throw "closeErr";
          return { value: undefined, done: true };
        }
      };
    }

    var logCont = [];
    function* genForOfCont(xs) {
      for (const x of xs) {
        try {
          continue;
        } finally {
          yield x;
        }
      }
      return "done";
    }
    var itFC = genForOfCont(makeIter([10, 20], logCont, false, -1));
    out.push(itFC.next().value, itFC.next().value, itFC.next().value, logCont.length);

    // 5. Competing close errors: throw wins over close error; return/break lets
    //    close error propagate; throwing next() does NOT invoke close.
    var logThrow = [];
    function* genForOfThrow(xs) {
      for (const x of xs) {
        yield x;
        throw "bodyErr";
      }
    }
    var itFT = genForOfThrow(makeIter([1, 2], logThrow, true, -1));
    itFT.next();
    try { itFT.next(); out.push("bad"); } catch (e) { out.push(e, logThrow.length); }

    var logRet = [];
    function* genForOfRet(xs) {
      for (const x of xs) {
        yield x;
        return "retVal";
      }
    }
    var itFR = genForOfRet(makeIter([1, 2], logRet, true, -1));
    itFR.next();
    try { itFR.next(); out.push("bad"); } catch (e) { out.push(e, logRet.length); }

    var logNextErr = [];
    function* genForOfNextErr(xs) {
      for (const x of xs) yield x;
    }
    var itFN = genForOfNextErr(makeIter([1, 2], logNextErr, false, 1));
    out.push(itFN.next().value);
    try { itFN.next(); out.push("bad"); } catch (e) { out.push(e, logNextErr.length); }

    // 6. ArrayPattern: partially consumed custom iterator calls return() ONCE on
    //    normal completion; exhausted iterator does NOT call return() on .return();
    //    short array pattern [a, b] = [1] succeeds.
    var logPatPartial = [];
    function* genPatPartial(xs) {
      let [a = yield "def"] = xs;
      return a;
    }
    out.push(genPatPartial(makeIter([77, 88], logPatPartial, false, -1)).next().value, logPatPartial.length);

    var logPatExh = [];
    function* genPatExh(xs) {
      let [a = yield "wait"] = xs;
      return a;
    }
    var itPE = genPatExh(makeIter([], logPatExh, false, -1));
    out.push(itPE.next().value, itPE.return("done").value, logPatExh.length);

    function* genShortArr() {
      const [a, b] = [1];
      return [a, b === undefined].join(":");
    }
    out.push(genShortArr().next().value);

    // 7. Capturing for (let i = 0; i < (yield); i++) with ForBodyEnv header env.
    function* genCapFor() {
      var fns = [];
      for (let i = 0; i < (yield i); i++) {
        fns.push(() => i);
      }
      return fns.map(f => f()).join(":");
    }
    var itCF = genCapFor();
    itCF.next();         // yield 0
    itCF.next(2);        // 0 < 2 -> push ()=>0, i++, yield 1
    itCF.next(2);        // 1 < 2 -> push ()=>1, i++, yield 2
    out.push(itCF.next(2).value); // 2 < 2 false -> "0:1"

    globalThis.cleanupResult = out.join(",");
  )JS";

  rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(src), "task3_cleanup.js");
  rt->drainMicrotasks();

  EXPECT_EQ(
      rt->global().getProperty(*rt, "cleanupResult").asString(*rt).utf8(*rt),
      "0,1,f1,f2,b-f1-f2,swFin,afterSw,10,20,done,0,bodyErr,1,closeErr,1,1,nextErr,0,77,1,wait,done,0,1:true,0:1");
}

TEST(DirectDebuggerTest, NativeYieldStarAwaitForAwaitTask4Execution) {
  auto resetMode = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableAsyncGenerators(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withMicrotaskQueue(true)
          .build());

  const std::string src = R"JS(
    var out = [];

    // 1. yield* 1-arg next(received), delegated identity, .throw(), .return().
    var sentinel = { value: "raw", done: false };
    var recvLog = [];
    var customDel = {
      [Symbol.iterator]() { return this; },
      next(v) {
        recvLog.push(arguments.length + ":" + v);
        if (recvLog.length === 1) return sentinel;
        return { value: "fin:" + v, done: true };
      }
    };
    function* gStar1() { return yield* customDel; }
    var it1 = gStar1();
    var r1 = it1.next("ignored");
    out.push(r1 === sentinel);
    out.push(it1.next("hi").value);
    out.push(recvLog.join("|"));

    // yield* .throw() with absent delegate .throw() closes delegate then throws TypeError.
    var noThrowClosed = 0;
    var noThrowDel = {
      [Symbol.iterator]() { return this; },
      next() { return { value: 1, done: false }; },
      return() { noThrowClosed++; return { value: undefined, done: true }; }
    };
    function* gStarNoThrow() { yield* noThrowDel; }
    var itNT = gStarNoThrow();
    itNT.next();
    try { itNT.throw("boom"); out.push("bad"); }
    catch (e) { out.push(e instanceof TypeError, noThrowClosed); }

    // yield* .return() with done:false then done:true + enclosing finally.
    var retTrace = [];
    var retDel = {
      [Symbol.iterator]() { return this; },
      next() { return { value: "n1", done: false }; },
      return(v) {
        retTrace.push("r:" + v);
        if (retTrace.length === 1) return { value: "hold", done: false };
        return { value: "final:" + v, done: true };
      }
    };
    function* gStarRet() {
      try { yield* retDel; } finally { retTrace.push("fin"); }
    }
    var itSR = gStarRet();
    out.push(itSR.next().value);
    out.push(itSR.return("A").value);
    out.push(itSR.return("B").value);
    out.push(retTrace.join("|"));

    // yield* uses intrinsic Symbol.iterator even when globalThis.Symbol is clobbered.
    var origSymbol = globalThis.Symbol;
    globalThis.Symbol = undefined;
    function* gIntrinsicSym() { yield* [7, 8]; }
    var itSym = gIntrinsicSym();
    out.push(itSym.next().value, itSym.next().value);
    globalThis.Symbol = origSymbol;

    // 2. Async await + for-await-of + async function*.
    var asyncOut = [];

    // 2a. Basic await + expression spilling + rejected promise catch.
    async function testAwait() {
      var a = (await Promise.resolve(10)) + (await Promise.resolve(20));
      var caught = "";
      try { await Promise.reject("rej"); } catch (e) { caught = e; }
      asyncOut.push("aw:" + a + ":" + caught);
    }

    // 2b. Throwing .value getter does NOT close iterator ([42, false]).
    async function testThrowValGetter() {
      var closed = false;
      var xs = {
        [Symbol.asyncIterator]() { return this; },
        next() { return { done: false, get value() { throw 42; } }; },
        return() { closed = true; return { done: true }; }
      };
      try { for await (const x of xs) {} }
      catch (e) { asyncOut.push("vg:" + e + ":" + closed); }
    }

    // 2c. Absent .return method on for-await return fulfills without TypeError.
    async function testNoReturnMethod() {
      var xs = {
        [Symbol.asyncIterator]() { return this; },
        next() { return { done: false, value: 99 }; }
      };
      for await (const x of xs) return x;
    }

    // 2d. Same-loop continue skips AsyncIteratorClose.
    async function testSameLoopContinue() {
      var closed = false, i = 0, sum = 0;
      var xs = {
        [Symbol.asyncIterator]() { return this; },
        next() { return i < 2 ? { done: false, value: ++i } : { done: true }; },
        return() { closed = true; return { done: true }; }
      };
      outer: for await (const x of xs) {
        try { sum += x; continue outer; } finally { await 0; }
      }
      asyncOut.push("cont:" + sum + ":" + closed);
    }

    // 2e. Post-await EnsureObject on primitive raw result + throw vs return close precedence.
    async function testPostAwaitAndClosePrec() {
      var badXs = { [Symbol.asyncIterator]() { return this; }, next() { return 5; } };
      try { for await (const x of badXs) {} asyncOut.push("bad"); }
      catch (e) { asyncOut.push("eo:" + (e instanceof TypeError)); }

      var xsThrow = {
        [Symbol.asyncIterator]() { return this; },
        next() { return { done: false, value: 1 }; },
        return() { return Promise.reject("closeRej"); }
      };
      try { for await (const x of xsThrow) throw "bodyErr"; }
      catch (e) { asyncOut.push("tp:" + e); }

      var xsRet = {
        [Symbol.asyncIterator]() { return this; },
        next() { return { done: false, value: 1 }; },
        return() { return Promise.reject("closeRej"); }
      };
      try {
        await (async function() { for await (const x of xsRet) return "r"; })();
      } catch (e) { asyncOut.push("rp:" + e); }
    }

    // 2f. Non-lexical LHS + per-iteration TDZ ReferenceError.
    async function testNonLexAndIterTdz() {
      var v, vals = [];
      for await (v of [Promise.resolve(3), Promise.resolve(4)]) vals.push(v);
      var tdzErr = "";
      try {
        for await (let [x = (() => x)()] of [[]]) {}
      } catch (e) { tdzErr = e.name; }
      asyncOut.push("nl:" + vals.join("+") + ":" + tdzErr);
    }

    // 2g. Eager async function* using yield, await, and for-await-of.
    async function* ag(xs) {
      for await (const x of xs) {
        yield (await Promise.resolve(x * 10));
      }
    }
    async function testAsyncGen() {
      var got = [];
      for await (const v of ag([1, 2, 3])) got.push(v);
      asyncOut.push("ag:" + got.join("-"));
    }

    testAwait();
    testThrowValGetter();
    testNoReturnMethod().then(function(v) { asyncOut.push("nr:" + v); });
    testSameLoopContinue();
    testPostAwaitAndClosePrec();
    testNonLexAndIterTdz();
    testAsyncGen();

    globalThis.syncOut = out.join(",");
    globalThis.getAsyncOut = function() {
      return asyncOut.slice().sort().join(",");
    };
  )JS";

  rt->evaluateJavaScript(
      std::make_shared<facebook::jsi::StringBuffer>(src), "task4_async.js");
  rt->drainMicrotasks();

  EXPECT_EQ(
      rt->global().getProperty(*rt, "syncOut").asString(*rt).utf8(*rt),
      "true,fin:hi,1:undefined|1:hi,true,1,n1,hold,final:B,r:A|r:B|fin,7,8");
  EXPECT_EQ(
      rt->global()
          .getPropertyAsFunction(*rt, "getAsyncOut")
          .call(*rt)
          .asString(*rt)
          .utf8(*rt),
      "ag:10-20-30,aw:30:rej,cont:3:false,eo:true,nl:3+4:ReferenceError,nr:99,rp:closeRej,tp:bodyErr,vg:42:false");
}

TEST(DirectDebuggerTest, ZeroFallbackEagerAndLazyExecutionProof) {
  auto guard = llvh::make_scope_exit(
      []() { hermes::hbc::resetDirectBatchStatsForTest(); });
  hermes::hbc::resetDirectBatchStatsForTest();

  const std::string src = R"JS(
    function* g(a) {
      var pad = "padding for lazy generator execution proof over threshold";
      var pad2 = "second padding string ensuring ForceLazy creates a stub";
      void (pad + pad2);
      yield a + 1;
      yield* [a + 2, a + 3];
    }
    async function af(x) {
      var pad = "padding for lazy async execution proof over threshold";
      var pad2 = "second padding string ensuring ForceLazy creates a stub";
      void (pad + pad2);
      var sum = 0;
      for await (const v of [Promise.resolve(x), Promise.resolve(x * 2)]) {
        sum += v;
      }
      return sum;
    }
    async function* ag(x) {
      var pad = "padding for lazy async generator proof over threshold";
      var pad2 = "second padding string ensuring ForceLazy creates a stub";
      void (pad + pad2);
      yield await Promise.resolve(x + 100);
    }
    var it = g(10);
    globalThis.syncAns = [it.next().value, it.next().value, it.next().value].join(",");
    globalThis.asyncAns = "";
    af(7).then(async function(s) {
      var agVals = [];
      for await (const v of ag(s)) agVals.push(v);
      globalThis.asyncAns = s + ":" + agVals.join(",");
    });
  )JS";

  for (auto mode :
       {hermes::vm::CompilationMode::ForceEagerCompilation,
        hermes::vm::CompilationMode::ForceLazyCompilation}) {
    hermes::hbc::resetDirectBatchStatsForTest();
#ifndef NDEBUG
    hermes::resetIRGenEntryCountForTest();
#endif
    auto rt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder()
            .withDirectBCGen(true)
            .withDirectEval(true)
            .withEnableAsyncGenerators(true)
            .withEnableTDZ(true)
            .withES6BlockScoping(true)
            .withMicrotaskQueue(true)
            .withCompilationMode(mode)
            .build());
    rt->evaluateJavaScript(
        std::make_shared<facebook::jsi::StringBuffer>(src), "zero_fb_exec.js");
    rt->drainMicrotasks();
#ifndef NDEBUG
    EXPECT_EQ(hermes::getIRGenEntryCountForTest(), 0u);
#endif
    EXPECT_EQ(
        rt->global().getProperty(*rt, "syncAns").asString(*rt).utf8(*rt),
        "11,12,13");
    EXPECT_EQ(
        rt->global().getProperty(*rt, "asyncAns").asString(*rt).utf8(*rt),
        "21:121");
  }
}

TEST(DirectDebuggerTest, TriggerAsyncPauseExplicitInGeneratorInner) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  const std::string src = R"JS(
    function* g(a) {
      yield 0;
      yield a;
    }
    globalThis.it = g(42);
    globalThis.genNext = Object.getPrototypeOf(it).next;
    globalThis.firstVal = it.next().value;
  )JS";

  rt->debugJavaScript(src, "async_pause_gen.js", {});
  EXPECT_EQ(rt->global().getProperty(*rt, "firstVal").asNumber(), 0.0);

  bool pausedInInner = false;
  bool didEval = false;
  bool evalWasException = true;
  double evalA = -1.0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      auto r = state.getEvalResult();
      evalWasException = r.isException;
      if (!r.isException && r.value.isNumber()) {
        evalA = r.value.asNumber();
      }
      return Command::continueExecution();
    }
    if (state.getPauseReason() == PauseReason::AsyncTriggerExplicit &&
        !didEval) {
      const auto &st = state.getStackTrace();
      // Sync generator inner shares the outer name ("g") and pauses at
      // L_dispatch's AsyncBreakCheck with statement == 0 and valid root scope.
      if (st.callFrameCount() > 0 &&
          st.callFrameForIndex(0).functionName == "g" &&
          st.callFrameForIndex(0).location.line == 2) {
        pausedInInner = true;
      }
      didEval = true;
      return Command::eval("a", 0);
    }
    return Command::continueExecution();
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
  auto itObj = rt->global().getPropertyAsObject(*rt, "it");
  auto genNextFn = rt->global().getPropertyAsFunction(*rt, "genNext");
  auto resObj = genNextFn.callWithThis(*rt, itObj).asObject(*rt);
  EXPECT_EQ(resObj.getProperty(*rt, "value").asNumber(), 42.0);
  EXPECT_TRUE(pausedInInner);
  EXPECT_TRUE(didEval);
  EXPECT_FALSE(evalWasException);
  EXPECT_EQ(evalA, 42.0);
}

TEST(DirectDebuggerTest, PauseOnThrowUncaughtInGeneratorInner) {
  auto rt = makeDirectDebugRuntime(
      /* enableTDZ */ true, /* enableES6BlockScoping */ true);

  bool sawUncaughtPause = false;
  uint32_t pauseLine = 0;
  bool evalOk = false;
  double evalVal = 0.0;
  bool sentEval = false;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    if (state.getPauseReason() == PauseReason::EvalComplete) {
      auto r = state.getEvalResult();
      if (!r.isException && r.value.isNumber()) {
        evalOk = true;
        evalVal = r.value.asNumber();
      }
      return Command::continueExecution();
    }
    if (state.getPauseReason() == PauseReason::Exception && !sentEval) {
      sawUncaughtPause = true;
      pauseLine = state.getStackTrace().callFrameForIndex(0).location.line;
      sentEval = true;
      return Command::eval("x", 0);
    }
    return Command::continueExecution();
  });

  rt->getDebugger().setEventObserver(&obs);
  rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::Uncaught);

  const std::string src =
      "function* g(x) {\n" // line 1
      "  yield 1;\n" // line 2
      "  throw 2;\n" // line 3
      "}\n" // line 4
      "var it = g(99);\n" // line 5
      "it.next();\n" // line 6
      "it.next();\n"; // line 7

  bool caught = false;
  try {
    rt->debugJavaScript(src, "gen_uncaught.js", {});
  } catch (const facebook::jsi::JSError &) {
    caught = true;
  }
  EXPECT_TRUE(caught);
  EXPECT_TRUE(sawUncaughtPause);
  EXPECT_GT(pauseLine, 0u);
  EXPECT_TRUE(evalOk);
  EXPECT_EQ(evalVal, 99.0);
}

TEST(DirectDebuggerTest, GeneratorHeaderAndBodyBreakpointsAndEvalInFrame) {
  auto rt = makeHermesRuntime(
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withEnableTDZ(true)
          .withES6BlockScoping(true)
          .withMicrotaskQueue(true)
          .withCompilationMode(
              hermes::vm::CompilationMode::ForceEagerCompilation)
          .build());

  std::vector<std::string> hitEvents;
  std::string evalSummary;
  int evalStep = 0;

  CallbackEventObserver obs([&](Debugger &dbg) {
    const auto &state = dbg.getProgramState();
    auto reason = state.getPauseReason();
    if (reason == PauseReason::DebuggerStatement) {
      auto scriptId =
          state.getStackTrace().callFrameForIndex(0).location.fileId;
      // 1) Multi-line generator header line (line 2) -> must bind to outer `g`!
      SourceLocation locHeader;
      locHeader.fileId = scriptId;
      locHeader.line = 2;
      dbg.setBreakpoint(locHeader);
      // 2) Cached-constant `yield 1;` (line 3) -> must fire BEFORE suspending!
      SourceLocation locYield;
      locYield.fileId = scriptId;
      locYield.line = 3;
      dbg.setBreakpoint(locYield);
      // 3) Post-await line in async function (line 7) -> eval `this.x + arg`.
      SourceLocation locAsync;
      locAsync.fileId = scriptId;
      locAsync.line = 7;
      dbg.setBreakpoint(locAsync);
      return Command::continueExecution();
    }
    if (reason == PauseReason::EvalComplete) {
      auto r = state.getEvalResult();
      if (!r.isException && r.value.isString()) {
        if (!evalSummary.empty())
          evalSummary += ",";
        evalSummary += r.value.asString(*rt).utf8(*rt);
      }
      return Command::continueExecution();
    }
    if (reason == PauseReason::Breakpoint) {
      const auto &cf = state.getStackTrace().callFrameForIndex(0);
      hitEvents.push_back(
          cf.functionName + ":" + std::to_string(cf.location.line));
      if (cf.location.line == 3 && evalStep == 0) {
        evalStep = 1;
        return Command::eval("'' + this.x + ':' + a + ':' + arguments[0]", 0);
      }
      if (cf.location.line == 7 && evalStep == 1) {
        evalStep = 2;
        return Command::eval("'' + this.x + ':' + v + ':' + r", 0);
      }
      return Command::continueExecution();
    }
    return Command::continueExecution();
  });

  rt->getDebugger().setEventObserver(&obs);

  const std::string src =
      "var headerPad = 0;\n" // line 1
      "function* g(a) {\n" // line 2
      "  yield 1;\n" // line 3
      "}\n" // line 4
      "async function af(v) {\n" // line 5
      "  var r = await Promise.resolve(v + 1);\n" // line 6
      "  return r;\n" // line 7
      "}\n" // line 8
      "debugger;\n" // line 9
      "var it = g.call({x: 7}, 42);\n" // line 10
      "globalThis.y1 = it.next().value;\n" // line 11
      "af.call({x: 9}, 10).then(function(z) { globalThis.az = z; });\n";

  rt->debugJavaScript(src, "gen_bp_eval.js", {});
  rt->drainMicrotasks();

  EXPECT_EQ(rt->global().getProperty(*rt, "y1").asNumber(), 1.0);
  EXPECT_EQ(rt->global().getProperty(*rt, "az").asNumber(), 11.0);
  ASSERT_GE(hitEvents.size(), 3u);
  EXPECT_EQ(hitEvents[0], "g:2");
  EXPECT_EQ(hitEvents[1], "g:3");
  EXPECT_EQ(hitEvents[2], "?anon_0_af:7");
  EXPECT_EQ(evalSummary, "7:42:42,9:10:11");
}

TEST(DirectDebuggerTest, StandaloneEvalRootNativeWithLazyMethod) {
  hermes::hbc::resetDirectBatchStatsForTest();
#ifndef NDEBUG
  hermes::resetIRGenEntryCountForTest();
#endif
  auto config =
      hermes::vm::RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withDirectEval(true)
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
      "function* eagerNative() { yield x; }\n"
      "class C {\n"
      "  lazyMethod() {\n"
      "    const p0 = 'padding to make lazyMethod exceed 200 bytes for lazy';\n"
      "    const p1 = 'more padding so lazyMethod stays a lazy CodeBlock';\n"
      "    const p2 = 'even more padding inside lazyMethod body';\n"
      "    return p0.length > 0 && p1.length > 0 && p2.length > 0 ? x + 1 : 0;\n"
      "  }\n"
      "  *lazyGen() {\n"
      "    const p0 = 'padding to make lazyGen exceed 200 bytes for lazy';\n"
      "    const p1 = 'more padding so lazyGen stays a lazy CodeBlock';\n"
      "    const p2 = 'even more padding inside lazyGen generator body';\n"
      "    yield p0.length > 0 && p1.length > 0 && p2.length > 0 ? x + 1 : 0;\n"
      "  }\n"
      "}\n"
      "new C();\n"
      "// " +
      std::string(66 * 1024, 'e') + "\n";

  bool verifiedMethod = false;
  bool verifiedGen = false;
  runtime->getDebugger().setDidPauseCallback(
      [&](hermes::vm::InterpreterState state,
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
          hermes::vm::PinnedValue<hermes::vm::StringPrimitive> sym;
          hermes::vm::PinnedValue<hermes::vm::Callable> fn;
          hermes::vm::PinnedValue<hermes::vm::JSObject> genObj;
          hermes::vm::PinnedValue<hermes::vm::StringPrimitive> nextSym;
          hermes::vm::PinnedValue<hermes::vm::Callable> nextFn;
          hermes::vm::PinnedValue<hermes::vm::JSObject> nextRes;
          hermes::vm::PinnedValue<hermes::vm::StringPrimitive> valSym;
          hermes::vm::PinnedValue<hermes::vm::StringPrimitive> doneSym;
        } lv;
        hermes::vm::LocalsRAII lraii(*runtime, &lv);
        lv.inst.castAndSetHermesValue<hermes::vm::JSObject>(evalVal);

        // 1. Non-generator lazyMethod() compiles lazily with zero IR Module.
        lv.sym =
            hermes::vm::StringPrimitive::createNoThrow(*runtime, "lazyMethod");
        auto mProp =
            hermes::vm::JSObject::getComputed_RJS(lv.inst, *runtime, lv.sym);
        EXPECT_NE(mProp, hermes::vm::ExecutionStatus::EXCEPTION);
        if (mProp != hermes::vm::ExecutionStatus::EXCEPTION) {
          auto *mFn = hermes::vm::vmcast<hermes::vm::JSFunction>(mProp->get());
          lv.fn = mFn;
          hermes::vm::CodeBlock *mCB = mFn->getCodeBlock();
          auto *evalProvider = llvh::cast<hermes::hbc::BCProviderFromSrc>(
              mCB->getRuntimeModule()->getBytecode());
          EXPECT_NE(evalProvider, nullptr);
          if (!evalProvider)
            return hermes::vm::DebugCommand::makeContinue();
          EXPECT_EQ(evalProvider->getModule(), nullptr);
          EXPECT_TRUE(mCB->isLazy());
          auto mCall =
              hermes::vm::Callable::executeCall0(lv.fn, *runtime, lv.inst);
          EXPECT_NE(mCall, hermes::vm::ExecutionStatus::EXCEPTION);
          if (mCall != hermes::vm::ExecutionStatus::EXCEPTION) {
            EXPECT_FALSE(mCB->isLazy());
            EXPECT_EQ(evalProvider->getModule(), nullptr);
            EXPECT_EQ(mCall->get().getNumber(), 42.0);
            verifiedMethod = true;
          }
        }

        // 2. Generator *lazyGen() compiles lazily with zero IR Module and
        //    yields {value: 42, done: false}.
        lv.sym =
            hermes::vm::StringPrimitive::createNoThrow(*runtime, "lazyGen");
        auto propRes =
            hermes::vm::JSObject::getComputed_RJS(lv.inst, *runtime, lv.sym);
        EXPECT_NE(propRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (propRes == hermes::vm::ExecutionStatus::EXCEPTION)
          return hermes::vm::DebugCommand::makeContinue();
        auto *lazyFn =
            hermes::vm::vmcast<hermes::vm::JSFunction>(propRes->get());
        lv.fn = lazyFn;
        hermes::vm::CodeBlock *cb = lazyFn->getCodeBlock();
        auto *evalProvider = llvh::cast<hermes::hbc::BCProviderFromSrc>(
            cb->getRuntimeModule()->getBytecode());
        EXPECT_NE(evalProvider, nullptr);
        if (!evalProvider)
          return hermes::vm::DebugCommand::makeContinue();
        EXPECT_EQ(evalProvider->getModule(), nullptr);
        EXPECT_TRUE(cb->isLazy());
        auto callRes =
            hermes::vm::Callable::executeCall0(lv.fn, *runtime, lv.inst);
        EXPECT_NE(callRes, hermes::vm::ExecutionStatus::EXCEPTION);
        if (callRes != hermes::vm::ExecutionStatus::EXCEPTION) {
          EXPECT_FALSE(cb->isLazy());
          EXPECT_EQ(evalProvider->getModule(), nullptr);
          lv.genObj.castAndSetHermesValue<hermes::vm::JSObject>(callRes->get());
          lv.nextSym =
              hermes::vm::StringPrimitive::createNoThrow(*runtime, "next");
          auto nextProp = hermes::vm::JSObject::getComputed_RJS(
              lv.genObj, *runtime, lv.nextSym);
          if (nextProp != hermes::vm::ExecutionStatus::EXCEPTION) {
            lv.nextFn.castAndSetHermesValue<hermes::vm::Callable>(
                nextProp->get());
            auto stepRes = hermes::vm::Callable::executeCall0(
                lv.nextFn, *runtime, lv.genObj);
            if (stepRes != hermes::vm::ExecutionStatus::EXCEPTION) {
              lv.nextRes.castAndSetHermesValue<hermes::vm::JSObject>(
                  stepRes->get());
              lv.valSym =
                  hermes::vm::StringPrimitive::createNoThrow(*runtime, "value");
              auto valProp = hermes::vm::JSObject::getComputed_RJS(
                  lv.nextRes, *runtime, lv.valSym);
              lv.doneSym =
                  hermes::vm::StringPrimitive::createNoThrow(*runtime, "done");
              auto doneProp = hermes::vm::JSObject::getComputed_RJS(
                  lv.nextRes, *runtime, lv.doneSym);
              if (valProp != hermes::vm::ExecutionStatus::EXCEPTION &&
                  doneProp != hermes::vm::ExecutionStatus::EXCEPTION) {
                EXPECT_EQ(valProp->get().getNumber(), 42.0);
                EXPECT_TRUE(doneProp->get().isBool());
                EXPECT_FALSE(doneProp->get().getBool());
                verifiedGen = true;
              }
            }
          }
        }
        return hermes::vm::DebugCommand::makeContinue();
      });

  hermes::hbc::CompileFlags cflags{};
  cflags.directBCGen = true;
  cflags.debug = true;
  cflags.lazy = true;
  cflags.enableTDZ = true;
  cflags.enableES6BlockScoping = true;
  auto [parentProvider, perr] = hermes::hbc::BCProviderFromSrc::create(
      std::make_unique<hermes::OwnedMemoryBuffer>(
          llvh::MemoryBuffer::getMemBufferCopy(
              parentSrc, "native_eval_parent.js")),
      "native_eval_parent.js",
      {},
      cflags);
  ASSERT_NE(parentProvider, nullptr) << perr;
  auto runRes = runtime->runBytecode(
      std::move(parentProvider),
      hermes::vm::RuntimeModuleFlags{},
      "native_eval_parent.js",
      hermes::vm::Runtime::makeNullHandle<hermes::vm::Environment>());
  EXPECT_NE(runRes, hermes::vm::ExecutionStatus::EXCEPTION);
  EXPECT_TRUE(verifiedMethod);
  EXPECT_TRUE(verifiedGen);
#ifndef NDEBUG
  EXPECT_EQ(hermes::getIRGenEntryCountForTest(), 0u);
#endif
}

TEST(DirectDebuggerTest, GeneratorDetailedStepColumnBraceArrowAndAsyncBreak) {
  // Verify exact AsyncBreakCheck opcode + statement == 0 on explicit async
  // pause (via VM callback), pauseOnThrow uncaught + step, single-line body
  // column breakpoint, closing-brace breakpoint, step-into initial/subsequent
  // .next(), async-arrow eval of [this.x, arguments[0]], and routed continue
  // trampoline preserving loop binding `i`.

  // Part 1: VM-level exact AsyncBreakCheck opcode & statement == 0 verification
  // + routed continue trampoline loop-binding scope check.
  {
    auto config = hermes::vm::RuntimeConfig::Builder()
                      .withDirectBCGen(true)
                      .withEnableTDZ(true)
                      .withES6BlockScoping(true)
                      .build();
    std::shared_ptr<hermes::vm::Runtime> runtime =
        hermes::vm::Runtime::create(config);

    bool sawDispatchAsyncBreak = false;
    bool sawRoutedContinueScope = false;
    bool requestedRoutedPause = false;
    bool pendingContEval = false;
    double contEvalI = -1.0;

    runtime->getDebugger().setDidPauseCallback(
        [&](hermes::vm::InterpreterState state,
            PauseReason pauseReason,
            hermes::vm::HermesValue evalVal,
            const hermes::vm::Debugger::EvalResultMetadata &evalMeta,
            BreakpointID) {
          if (pauseReason == PauseReason::EvalComplete && pendingContEval) {
            pendingContEval = false;
            if (!evalMeta.isException && evalVal.isNumber()) {
              contEvalI = evalVal.getNumber();
            }
            return hermes::vm::DebugCommand::makeContinue();
          }
          if (pauseReason == PauseReason::DebuggerStatement &&
              !requestedRoutedPause) {
            requestedRoutedPause = true;
            runtime->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
            return hermes::vm::DebugCommand::makeContinue();
          }
          if (pauseReason == PauseReason::AsyncTriggerExplicit) {
            auto *cb = state.codeBlock;
            auto *op = cb->getOffsetPtr(state.offset);
            const auto *bc = cb->getRuntimeModule()->getBytecode();
            auto dbgOff = cb->getDebugSourceLocationsOffset();
            auto loc = dbgOff.hasValue()
                ? bc->getDebugInfo()->getLocationForAddress(
                      *dbgOff, state.offset)
                : llvh::None;
            if (op->getOpCode() == hermes::inst::OpCode::AsyncBreakCheck &&
                loc.hasValue() && loc->statement == 0) {
              if (!requestedRoutedPause) {
                sawDispatchAsyncBreak = true;
              } else {
                sawRoutedContinueScope = true;
                pendingContEval = true;
                return hermes::vm::DebugCommand::makeEval(0, "i");
              }
            }
          }
          return hermes::vm::DebugCommand::makeContinue();
        });

    const std::string src =
        "function* g(a) { yield 0; yield a; }\n"
        "globalThis.it1 = g(42);\n"
        "globalThis.nextFn = Object.getPrototypeOf(it1).next;\n"
        "it1.next();\n"
        "function* routedCont() {\n"
        "  for (let i = 0; i < 2; i++) {\n"
        "    try {\n"
        "      if (i === 1) { debugger; }\n"
        "      continue;\n"
        "    } finally {}\n"
        "  }\n"
        "  return 'ok';\n"
        "}\n"
        "globalThis.routedCont = routedCont;\n";

    hermes::hbc::CompileFlags cflags{};
    cflags.directBCGen = true;
    cflags.debug = true;
    cflags.enableTDZ = true;
    cflags.enableES6BlockScoping = true;
    auto [prov, err] = hermes::hbc::BCProviderFromSrc::create(
        std::make_unique<hermes::OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(src, "vm_async_brk.js")),
        "vm_async_brk.js",
        {},
        cflags);
    ASSERT_NE(prov, nullptr) << err;
    ASSERT_NE(
        runtime->runBytecode(
            std::move(prov),
            hermes::vm::RuntimeModuleFlags{},
            "vm_async_brk.js",
            hermes::vm::Runtime::makeNullHandle<hermes::vm::Environment>()),
        hermes::vm::ExecutionStatus::EXCEPTION);

    // Trigger explicit async pause right before resuming it1.next() via native
    // GeneratorPrototype.next -> must hit L_dispatch's AsyncBreakCheck with
    // statement == 0!
    struct : hermes::vm::Locals {
      hermes::vm::PinnedValue<hermes::vm::StringPrimitive> sIt;
      hermes::vm::PinnedValue<hermes::vm::StringPrimitive> sNext;
      hermes::vm::PinnedValue<hermes::vm::StringPrimitive> sRC;
      hermes::vm::PinnedValue<hermes::vm::JSObject> itObj;
      hermes::vm::PinnedValue<hermes::vm::Callable> nextFn;
      hermes::vm::PinnedValue<hermes::vm::Callable> rcFn;
      hermes::vm::PinnedValue<hermes::vm::JSObject> rcIt;
    } lv;
    hermes::vm::LocalsRAII lraii(*runtime, &lv);
    lv.sIt = hermes::vm::StringPrimitive::createNoThrow(*runtime, "it1");
    lv.sNext = hermes::vm::StringPrimitive::createNoThrow(*runtime, "nextFn");
    lv.sRC = hermes::vm::StringPrimitive::createNoThrow(*runtime, "routedCont");
    auto itRes = hermes::vm::JSObject::getComputed_RJS(
        runtime->getGlobal(), *runtime, lv.sIt);
    auto nextRes = hermes::vm::JSObject::getComputed_RJS(
        runtime->getGlobal(), *runtime, lv.sNext);
    ASSERT_NE(itRes, hermes::vm::ExecutionStatus::EXCEPTION);
    ASSERT_NE(nextRes, hermes::vm::ExecutionStatus::EXCEPTION);
    lv.itObj.castAndSetHermesValue<hermes::vm::JSObject>(itRes->get());
    lv.nextFn.castAndSetHermesValue<hermes::vm::Callable>(nextRes->get());

    runtime->getDebugger().triggerAsyncPause(AsyncPauseKind::Explicit);
    ASSERT_NE(
        hermes::vm::Callable::executeCall0(lv.nextFn, *runtime, lv.itObj),
        hermes::vm::ExecutionStatus::EXCEPTION);
    EXPECT_TRUE(sawDispatchAsyncBreak);

    // Now run routedCont() -> hits `debugger;` at i === 1, triggers async pause
    // on routed `continue` trampoline -> AsyncBreakCheck sees `i === 1`!
    auto rcRes = hermes::vm::JSObject::getComputed_RJS(
        runtime->getGlobal(), *runtime, lv.sRC);
    ASSERT_NE(rcRes, hermes::vm::ExecutionStatus::EXCEPTION);
    lv.rcFn.castAndSetHermesValue<hermes::vm::Callable>(rcRes->get());
    auto rcItRes = hermes::vm::Callable::executeCall0(
        lv.rcFn, *runtime, runtime->getGlobal());
    ASSERT_NE(rcItRes, hermes::vm::ExecutionStatus::EXCEPTION);
    lv.rcIt.castAndSetHermesValue<hermes::vm::JSObject>(rcItRes->get());
    ASSERT_NE(
        hermes::vm::Callable::executeCall0(lv.nextFn, *runtime, lv.rcIt),
        hermes::vm::ExecutionStatus::EXCEPTION);
    EXPECT_TRUE(sawRoutedContinueScope);
    EXPECT_EQ(contEvalI, 1.0);
  }

  // Part 2: Single-line body-column BP, closing-brace BP, step-into initial &
  // subsequent .next(), async-arrow eval [this.x, arguments[0]], and
  // pauseOnThrow uncaught + step.
  {
    auto rt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder()
            .withDirectBCGen(true)
            .withEnableTDZ(true)
            .withES6BlockScoping(true)
            .withMicrotaskQueue(true)
            .withCompilationMode(
                hermes::vm::CompilationMode::ForceEagerCompilation)
            .build());

    bool hitSingleCol = false;
    bool hitClosingBrace = false;
    bool steppedFirstNext = false;
    bool steppedSecondNext = false;
    bool sawSecondNextReStopOnLine7 = false;
    bool sawUncaughtException = false;
    std::string arrowEval;
    int dbgStage = 0;

    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      auto reason = state.getPauseReason();
      const auto &cf = state.getStackTrace().callFrameForIndex(0);
      if (reason == PauseReason::DebuggerStatement) {
        ++dbgStage;
        if (dbgStage == 1) {
          auto fid = cf.location.fileId;
          // Single-line `function* single(a) { yield a; }` (line 2), column 23
          // points directly into the body (`yield a;`) rather than outer.
          SourceLocation colLoc;
          colLoc.fileId = fid;
          colLoc.line = 2;
          colLoc.column = 23;
          dbg.setBreakpoint(colLoc);
          // Closing brace `}` of multi-line `function* braceGen()` (line 5).
          SourceLocation braceLoc;
          braceLoc.fileId = fid;
          braceLoc.line = 5;
          dbg.setBreakpoint(braceLoc);
          return Command::continueExecution();
        }
        if (dbgStage == 2 || dbgStage == 3) {
          // Step into `itStep.next()` (initial and subsequent resumes).
          return Command::step(StepMode::Into);
        }
        if (dbgStage == 4) {
          // Inside `async () =>` after `await` -> evaluate this.x &
          // arguments[0].
          return Command::eval("'' + this.x + ':' + arguments[0]", 0);
        }
      }
      if (reason == PauseReason::EvalComplete) {
        auto r = state.getEvalResult();
        if (!r.isException && r.value.isString()) {
          arrowEval = r.value.asString(*rt).utf8(*rt);
        }
        return Command::continueExecution();
      }
      if (reason == PauseReason::Breakpoint) {
        if (cf.location.line == 2 && cf.location.column >= 20) {
          hitSingleCol = true;
        }
        if (cf.location.line == 5) {
          hitClosingBrace = true;
        }
        return Command::continueExecution();
      }
      if (reason == PauseReason::StepFinish) {
        if (dbgStage == 2 && cf.functionName == "stepGen" &&
            cf.location.line == 7) {
          steppedFirstNext = true;
          return Command::continueExecution();
        }
        if (dbgStage == 3 && cf.functionName == "stepGen") {
          if (cf.location.line == 7) {
            sawSecondNextReStopOnLine7 = true;
          }
          if (cf.location.line == 8) {
            steppedSecondNext = true;
            return Command::continueExecution();
          }
        }
        // Keep stepping from `debugger;` into `itStep.next()` body.
        return Command::step(StepMode::Into);
      }
      if (reason == PauseReason::Exception) {
        sawUncaughtException = true;
        // Verify stepping from an uncaught throw inside GeneratorInner does not
        // violate Debugger.cpp:367-369!
        return Command::step(StepMode::Over);
      }
      return Command::continueExecution();
    });

    rt->getDebugger().setEventObserver(&obs);
    rt->getDebugger().setPauseOnThrowMode(PauseOnThrowMode::Uncaught);

    const std::string src =
        "var pad = 0;\n" // line 1
        "function* single(a) { yield a; }\n" // line 2
        "function* braceGen() {\n" // line 3
        "  yield 1;\n" // line 4
        "}\n" // line 5
        "function* stepGen() {\n" // line 6
        "  yield 10;\n" // line 7
        "  yield 20;\n" // line 8
        "}\n" // line 9
        "function host(arg) {\n" // line 10
        "  var fn = async () => {\n" // line 11
        "    await Promise.resolve();\n" // line 12
        "    debugger;\n" // line 13
        "  };\n" // line 14
        "  return fn();\n" // line 15
        "}\n" // line 16
        "function* throwGen() { yield 1; throw 2; }\n" // line 17
        "debugger;\n" // line 18
        "single(7).next();\n" // line 19
        "var bi = braceGen(); bi.next(); bi.next();\n" // line 20
        "var itStep = stepGen();\n" // line 21
        "debugger; itStep.next();\n" // line 22
        "debugger; itStep.next();\n" // line 23
        "host.call({x: 33}, 88);\n" // line 24
        "var ti = throwGen(); ti.next(); ti.next();\n"; // line 25

    bool caught = false;
    try {
      rt->debugJavaScript(src, "gen_detailed_dbg.js", {});
    } catch (const facebook::jsi::JSError &) {
      caught = true;
    }
    rt->drainMicrotasks();

    EXPECT_TRUE(caught);
    EXPECT_TRUE(sawUncaughtException);
    EXPECT_TRUE(hitSingleCol);
    EXPECT_TRUE(hitClosingBrace);
    EXPECT_TRUE(steppedFirstNext);
    EXPECT_TRUE(steppedSecondNext);
    EXPECT_FALSE(sawSecondNextReStopOnLine7);
    EXPECT_EQ(arrowEval, "33:88");
  }

  // Part 3: Outer-only wide-mode retry executes narrow inner's yielded object
  // literal `{a: 1}` and completed value without corruption.
  {
    hermes::hbc::resetDirectBatchStatsForTest();
    auto rt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder().withDirectBCGen(true).build());
    std::string wideOuterSrc =
        "function sink() { return arguments.length; }\n"
        "function one() { return 1; }\n"
        "function* wideOuter(x = sink(";
    for (int i = 0; i < 260; ++i) {
      if (i > 0)
        wideOuterSrc += ",";
      wideOuterSrc += "one()";
    }
    wideOuterSrc +=
        ")) {\n"
        "  yield { a: 1 };\n"
        "  return x;\n"
        "}\n"
        "var wo = wideOuter();\n"
        "var r1 = wo.next();\n"
        "var r2 = wo.next();\n"
        "globalThis.woRes = '' + r1.value.a + ':' + r1.done + ':' + r2.value + "
        "':' + r2.done;\n";
    rt->evaluateJavaScript(
        std::make_shared<facebook::jsi::StringBuffer>(wideOuterSrc),
        "wide_outer_exec.js");
    auto stats = hermes::hbc::getDirectBatchStatsForTest();
    EXPECT_EQ(stats.outerWideRetries, 1u);
    EXPECT_EQ(stats.innerWideRetries, 0u);
    EXPECT_EQ(
        rt->global().getProperty(*rt, "woRes").asString(*rt).utf8(*rt),
        "1:false:260:true");
  }

  // Part 4: Rollback of a failed native Direct lazy compilation inside a
  // generator parent preserves existing live module literal buffers and shape
  // table entries.
  {
    auto resetStats = llvh::make_scope_exit(
        []() { hermes::hbc::resetDirectBatchStatsForTest(); });
    hermes::hbc::resetDirectBatchStatsForTest();
#ifndef NDEBUG
    hermes::resetIRGenEntryCountForTest();
#endif

    auto rt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder()
            .withDirectBCGen(true)
            .withEnableTDZ(true)
            .withES6BlockScoping(true)
            .withCompilationMode(
                hermes::vm::CompilationMode::ForceLazyCompilation)
            .build());
    const std::string src = R"JS(
      function liveLiterals() {
        return { alpha: 10, beta: 20 };
      }
      function* nativeParent() {
        const pad0 = "padding so nativeParent stays lazy under ForceLazy";
        const pad1 = "more padding so innerBad is a lazy function too";
        void (pad0 + pad1);
        function innerBad() {
          const pad2 = "padding so innerBad stays lazy until invoked directly";
          const pad3 = "more padding so native Direct lazy rollback runs";
          void (pad2 + pad3);
          return tdzVar;
          let tdzVar = 1;
        }
        yield innerBad;
      }
      globalThis.beforeLit = liveLiterals();
      var badFn = nativeParent().next().value;
      globalThis.rollbackThrew = false;
      try { badFn(); } catch (e) {
        globalThis.rollbackThrew = (e instanceof SyntaxError);
      }
      var afterLit = liveLiterals();
      globalThis.afterSum = afterLit.alpha + afterLit.beta;
    )JS";
    rt->evaluateJavaScript(
        std::make_shared<facebook::jsi::StringBuffer>(src),
        "native_lazy_rollback.js");
    EXPECT_TRUE(rt->global().getProperty(*rt, "rollbackThrew").getBool());
    EXPECT_EQ(rt->global().getProperty(*rt, "afterSum").asNumber(), 30.0);
#ifndef NDEBUG
    EXPECT_EQ(hermes::getIRGenEntryCountForTest(), 0u);
#endif
  }
}

TEST(DirectDebuggerTest, ZeroIREntryRuntimeEvalAndLazyClassRollback) {
#ifndef NDEBUG
  // 1. Positive control: IR runtime increments ESTreeIRGen entry counter.
  hermes::resetIRGenEntryCountForTest();
  {
    auto irRt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder()
            .withDirectBCGen(false)
            .withDirectEval(false)
            .build());
    irRt->evaluateJavaScript(
        std::make_shared<facebook::jsi::StringBuffer>("eval('1 + 2');"),
        "ir_rt_ctrl.js");
    EXPECT_GT(hermes::getIRGenEntryCountForTest(), 0u);
  }
  hermes::resetIRGenEntryCountForTest();
#endif

  // 2. Runtime eval(), new Function(), debugger evalInFrame() (positive and
  //    negative import("x")), and failed lazy class rollback followed by
  //    sibling class execution all complete with zero IRGen entry.
  {
    auto rt = makeHermesRuntime(
        hermes::vm::RuntimeConfig::Builder()
            .withDirectBCGen(true)
            .withDirectEval(true)
            .withEnableTDZ(true)
            .withES6BlockScoping(true)
            .withMicrotaskQueue(true)
            .withCompilationMode(hermes::vm::CompilationMode::SmartCompilation)
            .build());

    std::vector<std::string> dbgEvalResults;
    int dbgEvalIdx = 0;
    CallbackEventObserver obs([&](Debugger &dbg) {
      const auto &state = dbg.getProgramState();
      if (state.getPauseReason() == PauseReason::EvalComplete) {
        const auto &res = state.getEvalResult();
        if (res.isException) {
          dbgEvalResults.push_back("ERR:" + res.exceptionDetails.text);
        } else {
          dbgEvalResults.push_back(
              "OK:" + std::to_string(static_cast<int>(res.value.asNumber())));
        }
        ++dbgEvalIdx;
      }
      if (dbgEvalIdx == 0) {
        return Command::eval("x + 1", 0);
      }
      if (dbgEvalIdx == 1) {
        return Command::eval("import('x')", 0);
      }
      return Command::continueExecution();
    });
    rt->getDebugger().setEventObserver(&obs);

    std::string src = R"JS(
      function liveObj() { return {k: 10, v: 32}; }
      function badClassParent() {
        const p0 = "padding so badClassParent stays a lazy function cleanly";
        const p1 = "more padding inside badClassParent over 160 byte cap";
        class Bad {
          #x = 1;
          #m() { return this.#x; }
          bad() { return import('x'); }
        }
        return [Bad, p0, p1];
      }
      function goodClassParent() {
        const p0 = "padding so goodClassParent stays a lazy function cleanly";
        const p1 = "more padding inside goodClassParent over 160 byte cap";
        class Good {
          #y = 42;
          #read() { return this.#y; }
          val() { return this.#read(); }
        }
        return [Good, p0, p1];
      }
      function pauseFrame() {
        let x = 41;
        debugger;
        return x;
      }
      globalThis.evalOk = eval("$SHBuiltin.call(function(a){ return this.n + a; }, {n: 40}, 2)");
      globalThis.evalNeg = false;
      try { eval("import('x')"); } catch (e) { globalThis.evalNeg = (e instanceof SyntaxError); }
      globalThis.fnOk = new Function("a", "return a + 1;")(41);
      globalThis.fnNeg = false;
      try { new Function("return import('x');")(); } catch (e) { globalThis.fnNeg = (e instanceof SyntaxError); }
      globalThis.beforeLive = liveObj();
      globalThis.badClassThrew = false;
      try { badClassParent(); } catch (e) { globalThis.badClassThrew = (e instanceof SyntaxError); }
      var Good = goodClassParent()[0];
      globalThis.goodVal = new Good().val();
      var afterLive = liveObj();
      globalThis.liveSum = afterLive.k + afterLive.v;
      pauseFrame();
    )JS";
    src += "\n// " + std::string(66 * 1024, 'z') + "\n";
    rt->debugJavaScript(src, "zero_ir_runtime.js", {});
    rt->drainMicrotasks();

    EXPECT_EQ(rt->global().getProperty(*rt, "evalOk").asNumber(), 42.0);
    EXPECT_TRUE(rt->global().getProperty(*rt, "evalNeg").getBool());
    EXPECT_EQ(rt->global().getProperty(*rt, "fnOk").asNumber(), 42.0);
    EXPECT_TRUE(rt->global().getProperty(*rt, "fnNeg").getBool());
    EXPECT_TRUE(rt->global().getProperty(*rt, "badClassThrew").getBool());
    EXPECT_EQ(rt->global().getProperty(*rt, "goodVal").asNumber(), 42.0);
    EXPECT_EQ(rt->global().getProperty(*rt, "liveSum").asNumber(), 42.0);
    ASSERT_EQ(dbgEvalResults.size(), 2u);
    EXPECT_EQ(dbgEvalResults[0], "OK:42");
    EXPECT_EQ(dbgEvalResults[1].rfind("ERR:", 0), 0u) << dbgEvalResults[1];
#ifndef NDEBUG
    EXPECT_EQ(hermes::getIRGenEntryCountForTest(), 0u);
#endif
  }

#if HERMES_PARSE_TS
  // 3. Debugger eval with non-erasable TypeScript on a retained enableTS=true
  //    Direct parent provider reports a clean error (no null-AST crash) with
  //    zero IRGen entry.
  {
#ifndef NDEBUG
    hermes::resetIRGenEntryCountForTest();
#endif
    auto config = hermes::vm::RuntimeConfig::Builder()
                      .withDirectBCGen(true)
                      .withDirectEval(true)
                      .build();
    std::shared_ptr<hermes::vm::Runtime> runtime =
        hermes::vm::Runtime::create(config);

    bool sawTSError = false;
    runtime->getDebugger().setDidPauseCallback(
        [&](hermes::vm::InterpreterState,
            PauseReason pauseReason,
            hermes::vm::HermesValue,
            const hermes::vm::Debugger::EvalResultMetadata &evalMeta,
            BreakpointID) {
          if (pauseReason != PauseReason::EvalComplete) {
            return hermes::vm::DebugCommand::makeEval(0, "enum E { A }");
          }
          EXPECT_TRUE(evalMeta.isException);
          EXPECT_NE(
              evalMeta.exceptionDetails.text.find(
                  "TypeScript enums are not supported"),
              std::string::npos)
              << evalMeta.exceptionDetails.text;
          sawTSError = evalMeta.isException &&
              evalMeta.exceptionDetails.text.find(
                  "TypeScript enums are not supported") != std::string::npos;
          return hermes::vm::DebugCommand::makeContinue();
        });

    hermes::hbc::CompileFlags cflags{};
    cflags.directBCGen = true;
    cflags.debug = true;
    cflags.enableTS = true;
    const std::string tsParent =
        "function tsPause(x: number): number { debugger; return x; }\n"
        "tsPause(42);\n";
    auto [parentProv, perr] = hermes::hbc::BCProviderFromSrc::create(
        std::make_unique<hermes::OwnedMemoryBuffer>(
            llvh::MemoryBuffer::getMemBufferCopy(tsParent, "ts_parent.ts")),
        "ts_parent.ts",
        {},
        cflags);
    ASSERT_NE(parentProv, nullptr) << perr;
    auto runRes = runtime->runBytecode(
        std::move(parentProv),
        hermes::vm::RuntimeModuleFlags{},
        "ts_parent.ts",
        hermes::vm::Runtime::makeNullHandle<hermes::vm::Environment>());
    EXPECT_NE(runRes, hermes::vm::ExecutionStatus::EXCEPTION);
    EXPECT_TRUE(sawTSError);
#ifndef NDEBUG
    EXPECT_EQ(hermes::getIRGenEntryCountForTest(), 0u);
#endif
  }
#endif
}
#endif // HERMES_ENABLE_DIRECT_BCGEN

#endif
