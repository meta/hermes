/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "VMRuntimeTestHelpers.h"

#include "hermes/BCGen/HBC/Bytecode.h"

#include "gtest/gtest.h"

#include <unordered_set>

using namespace hermes::vm;
using namespace hermes::hbc;

namespace {

TEST(RuntimeTest, configRegisterCountOverflow) {
  EXPECT_DEATH_IF_SUPPORTED(
      {
        Runtime::create(
            RuntimeConfig::Builder().withMaxNumRegisters(UINT32_MAX).build());
      },
      "RuntimeConfig maxNumRegisters too big");
  EXPECT_DEATH_IF_SUPPORTED(
      {
        Runtime::create(
            RuntimeConfig::Builder()
                .withMaxNumRegisters(UINT32_MAX - 1)
                .build());
      },
      "RuntimeConfig maxNumRegisters too big");
}

TEST(RuntimeTest, DirectEvalDefaultRouting) {
  // Top-level source execution remains opt-in via RuntimeConfig::DirectBCGen,
  // while eval() / new Function() default to DirectBCGen via DirectEval.
  EXPECT_FALSE(RuntimeConfig::Builder().build().getDirectBCGen());
  EXPECT_TRUE(RuntimeConfig::Builder().build().getDirectEval());

  auto verifyEvalRouting = [](const RuntimeConfig &baseConfig,
                              bool expectedDirect) {
    auto config = baseConfig.rebuild()
                      .withMicrotaskQueue(true)
                      .withEnableAsyncGenerators(true)
                      .build();
    auto rt = Runtime::create(config);
    Runtime &runtime = *rt;

    std::unordered_set<const RuntimeModule *> initialModules;
    for (const RuntimeModule &rm : runtime.getRuntimeModules()) {
      initialModules.insert(&rm);
    }

    // Compile the driver script with Direct disabled so the dynamically created
    // RuntimeModules reflect eval() / new Function() routing directly.
    CompileFlags driverFlags{};
    driverFlags.directBCGen = false;
    const char *script =
        "globalThis.__evalGlobal = "
        "(0, eval)('function g() { return 1; } g;');\n"
        "globalThis.__evalDirect = (function() {\n"
        "  return eval('function h() { return 2; } h;');\n"
        "})();\n"
        "globalThis.__newFunc = new Function('a', 'b', 'return a + b;');\n"
        "globalThis.__lazyFunc = new Function("
        "  '/*' + 'x'.repeat(65536) + '*/ return 42;');\n"
        "globalThis.__genFunc = "
        "(function*(){}).constructor('yield 10;');\n"
        "globalThis.__asyncFunc = "
        "(async function(){}).constructor('return 20;');\n"
        "globalThis.__asyncGenFunc = "
        "eval('(async function*() { yield 30; })');\n"
        "globalThis.__asyncResult = 0;\n"
        "globalThis.__asyncFunc().then(v => { globalThis.__asyncResult += v; });\n"
        "globalThis.__asyncGenFunc().next().then("
        "  r => { globalThis.__asyncResult += r.value; });\n"
        "function expectSyntaxErr(fn, substr) {\n"
        "  try {\n"
        "    fn();\n"
        "    throw new Error('Expected SyntaxError: ' + substr);\n"
        "  } catch (e) {\n"
        "    if (e.name !== 'SyntaxError' || e.message.indexOf(substr) === -1) {\n"
        "      throw new Error('Unexpected: ' + e.name + ':' + e.message);\n"
        "    }\n"
        "  }\n"
        "}\n"
        "expectSyntaxErr(\n"
        "  () => new Function('a', '}); (function(){'),\n"
        "  'Invalid function expression');\n"
        "expectSyntaxErr(\n"
        "  () => eval('if (false) ({__proto__: null, __proto__: null}); 42'),\n"
        "  '__proto__ was set multiple times');\n"
        "expectSyntaxErr(\n"
        "  () => new Function('if (false) ({__proto__: null, __proto__: null});'),\n"
        "  '__proto__ was set multiple times');\n"
        "expectSyntaxErr(\n"
        "  () => new Function('}); ({__proto__:null,__proto__:null}); (function(){'),\n"
        "  '__proto__ was set multiple times');\n"
        "globalThis.__evalGlobal() + globalThis.__evalDirect() + "
        "globalThis.__newFunc(3, 4) + globalThis.__lazyFunc() + "
        "globalThis.__genFunc().next().value;\n";
    auto res = runtime.run(script, "eval_driver.js", driverFlags);
    ASSERT_RETURNED(res.getStatus());
    EXPECT_EQ(res->getNumberAs<int>(), 62);
    ASSERT_RETURNED(runtime.drainJobs());
    auto asyncRes =
        runtime.run("globalThis.__asyncResult", "check.js", driverFlags);
    ASSERT_RETURNED(asyncRes.getStatus());
    EXPECT_EQ(asyncRes->getNumberAs<int>(), 50);

    unsigned evalModuleCount = 0;
    for (RuntimeModule &rm : runtime.getRuntimeModules()) {
      if (initialModules.count(&rm) || rm.getSourceURL() == "eval_driver.js" ||
          rm.getSourceURL() == "check.js") {
        continue;
      }
      ++evalModuleCount;
      auto *provider = llvh::dyn_cast<BCProviderFromSrc>(rm.getBytecode());
      ASSERT_NE(provider, nullptr);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      EXPECT_EQ(provider->getBytecodeModule()->isDirectMode(), expectedDirect);
#else
      (void)expectedDirect;
#endif
    }
    EXPECT_EQ(evalModuleCount, 7u);
  };

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  constexpr bool kDirectBuilt = true;
#else
  constexpr bool kDirectBuilt = false;
#endif

  // Default RuntimeConfig (DirectBCGen=false) uses DirectBCGen for eval() and
  // new Function() whenever HERMES_ENABLE_DIRECT_BCGEN is enabled.
  verifyEvalRouting(RuntimeConfig::Builder().build(), kDirectBuilt);

  // Explicit DirectBCGen=true also routes eval() and new Function() to Direct.
  verifyEvalRouting(
      RuntimeConfig::Builder().withDirectBCGen(true).build(), kDirectBuilt);

  // Explicit DirectEval=false opts eval() and new Function() back out to IR,
  // even when top-level DirectBCGen=true.
  verifyEvalRouting(
      RuntimeConfig::Builder().withDirectEval(false).build(), false);
  verifyEvalRouting(
      RuntimeConfig::Builder()
          .withDirectBCGen(true)
          .withDirectEval(false)
          .build(),
      false);

  // VerifyEvalIR (default on in HERMES_SLOW_DEBUG / CMake Debug builds) must
  // not disable DirectBCGen for eval() / new Function().
  verifyEvalRouting(
      RuntimeConfig::Builder().withVerifyEvalIR(true).build(), kDirectBuilt);

  // optimizedEval forces the IR optimization pipeline when runtime optimization
  // is compiled in; otherwise DirectBCGen is still used.
  verifyEvalRouting(
      RuntimeConfig::Builder().withOptimizedEval(true).build(),
#ifdef HERMESVM_ENABLE_OPTIMIZATION_AT_RUNTIME
      false
#else
      kDirectBuilt
#endif
  );
}

} // anonymous namespace
