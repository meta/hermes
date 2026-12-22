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

TEST(RuntimeTest, DirectEvalOptInRouting) {
  EXPECT_FALSE(RuntimeConfig::Builder().build().getDirectBCGen());

  auto verifyEvalRouting = [](const RuntimeConfig &config,
                              bool expectedDirect) {
    auto rt = Runtime::create(config);
    Runtime &runtime = *rt;

    std::unordered_set<const RuntimeModule *> initialModules;
    for (const RuntimeModule &rm : runtime.getRuntimeModules()) {
      initialModules.insert(&rm);
    }

    // Compile the driver script with Direct disabled so the eval RuntimeModules
    // strictly reflect RuntimeConfig::DirectBCGen for both global and direct
    // eval.
    CompileFlags driverFlags{};
    driverFlags.directBCGen = false;
    const char *script =
        "globalThis.__evalGlobal = "
        "(0, eval)('function g() { return 1; } g;');\n"
        "globalThis.__evalDirect = (function() {\n"
        "  return eval('function h() { return 2; } h;');\n"
        "})();\n"
        "globalThis.__evalGlobal() + globalThis.__evalDirect();\n";
    auto res = runtime.run(script, "eval_driver.js", driverFlags);
    ASSERT_RETURNED(res.getStatus());
    EXPECT_EQ(res->getNumberAs<int>(), 3);

    unsigned evalModuleCount = 0;
    for (RuntimeModule &rm : runtime.getRuntimeModules()) {
      if (initialModules.count(&rm) || rm.getSourceURL() == "eval_driver.js") {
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
    EXPECT_EQ(evalModuleCount, 2u);
  };

  verifyEvalRouting(RuntimeConfig::Builder().build(), false);
  verifyEvalRouting(
      RuntimeConfig::Builder().withDirectBCGen(true).build(),
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      true
#else
      false
#endif
  );
}

} // anonymous namespace
