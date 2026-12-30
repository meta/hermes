/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <gtest/gtest.h>
#include <hermes/DebuggerAPI.h>
#include <hermes/hermes.h>
#include <jsi/jsi.h>

using namespace facebook::jsi;
using namespace facebook::hermes;

/// Generated from sh/CallsBytecode.js by shermes; see CMakeLists.txt and BUCK.
extern "C" SHUnit *sh_export_sh_unit_test_calls_bytecode(void);

namespace {

/// Installs `evaluateUnit()`, a host function that evaluates the unit with
/// IHermes::evaluateSHUnit, so JS can evaluate it while bytecode frames are on
/// the stack.
std::unique_ptr<HermesRuntime> makeRuntime() {
  auto rt = makeHermesRuntime();
  auto *ih = castInterface<IHermes>(rt.get());
  rt->global().setProperty(
      *rt,
      "evaluateUnit",
      Function::createFromHostFunction(
          *rt,
          PropNameID::forAscii(*rt, "evaluateUnit"),
          0,
          [ih](Runtime &, const Value &, const Value *, size_t) {
            return ih->evaluateSHUnit(sh_export_sh_unit_test_calls_bytecode);
          }));
  return rt;
}

TEST(SHUnitTest, EvaluateFromHostFunction) {
  auto rt = makeRuntime();
  // The unit's top level calls onUnit(), a bytecode function. The bytecode
  // frame that called evaluateUnit() must then resume where it left off.
  auto res = rt->evaluateJavaScript(
      std::make_shared<StringBuffer>(R"(
        var calls = 0;
        function onUnit(n) { calls += n; }
        function run() {
          var before = 'before';
          var r = evaluateUnit();
          return before + ':' + r + ':' + calls;
        }
        run() + ':' + run();
      )"),
      "test.js");
  EXPECT_EQ("before:42:1:before:42:2", res.getString(*rt).utf8(*rt));
}

TEST(SHUnitTest, EvaluateFromHostFunctionThrows) {
  auto rt = makeRuntime();
  auto res = rt->evaluateJavaScript(
      std::make_shared<StringBuffer>(R"(
        var calls = 0;
        function onUnit(n) { calls += n; }
        globalThis.shUnitShouldThrow = true;
        function run() {
          try {
            evaluateUnit();
            return 'no exception';
          } catch (e) {
            return e.message + ':' + calls;
          }
        }
        run() + ':' + run();
      )"),
      "test.js");
  EXPECT_EQ("from unit:1:from unit:2", res.getString(*rt).utf8(*rt));
}

#ifdef HERMES_ENABLE_DEBUGGER
// The debugger can't pause in the unit, but it pauses in the bytecode that
// calls it. It must not take a new exception for an old one with the same
// value, which the unit or a host function has caught.
TEST(SHUnitTest, PauseOnExceptions) {
  struct : public debugger::EventObserver {
    int numPauses = 0;
    /// Code to evaluate during each pause on an exception.
    std::string evalCode;
    debugger::Command didPause(debugger::Debugger &debugger) override {
      auto reason = debugger.getProgramState().getPauseReason();
      if (reason == debugger::PauseReason::EvalComplete)
        return debugger::Command::continueExecution();
      EXPECT_EQ(debugger::PauseReason::Exception, reason);
      ++numPauses;
      return evalCode.empty() ? debugger::Command::continueExecution()
                              : debugger::Command::eval(evalCode, 0);
    }
  } observer;

  auto rt = makeRuntime();
  auto addFunction = [&rt](const char *name, HostFunctionType fn) {
    rt->global().setProperty(
        *rt,
        name,
        Function::createFromHostFunction(
            *rt, PropNameID::forAscii(*rt, name), 1, std::move(fn)));
  };
  addFunction(
      "catchInHost",
      [](Runtime &rt, const Value &, const Value *args, size_t) -> Value {
        try {
          args[0].asObject(rt).asFunction(rt).call(rt);
        } catch (const JSError &) {
        }
        return {};
      });
  addFunction(
      "callInHost",
      [](Runtime &rt, const Value &, const Value *args, size_t) -> Value {
        return args[0].asObject(rt).asFunction(rt).call(rt);
      });
  addFunction(
      "throwInHost",
      [](Runtime &rt, const Value &, const Value *args, size_t) -> Value {
        throw JSError(rt, Value(rt, args[0]));
      });
  rt->evaluateJavaScript(
      std::make_shared<StringBuffer>(R"(
        function onUnit() {}
        evaluateUnit();
        function throw7() { throw 7; }
      )"),
      "setup.js");
  rt->getDebugger().setEventObserver(&observer);
  rt->getDebugger().setPauseOnThrowMode(debugger::PauseOnThrowMode::All);

  auto countPauses = [&](const char *code) {
    observer.numPauses = 0;
    EXPECT_THROW(
        rt->evaluateJavaScript(std::make_shared<StringBuffer>(code), "test.js"),
        JSError);
    return observer.numPauses;
  };
  EXPECT_EQ(
      2,
      countPauses("(function () { catchInUnit(throw7); throwInHost(7); })();"));
  EXPECT_EQ(
      2,
      countPauses("(function () { catchInHost(throw7); throwInUnit(7); })();"));
  // Code that is evaluated during a pause doesn't affect the exception.
  observer.evalCode = "try { throwInUnit(7); } catch (e) {}";
  EXPECT_EQ(1, countPauses("(function () { callInHost(throw7); })();"));

  rt->getDebugger().setEventObserver(nullptr);
}
#endif // HERMES_ENABLE_DEBUGGER

} // namespace
