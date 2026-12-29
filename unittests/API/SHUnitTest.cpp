/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <gtest/gtest.h>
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

} // namespace
