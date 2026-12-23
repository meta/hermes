/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "NapiTestFixture.h"
#include "hermes_napi_compile.h"

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/Bytecode.h"

#include <cstddef>
#include <cstring>
#include <unordered_set>

namespace hermes {
namespace napi {

class NapiRunScriptTest : public NapiTestFixture {};

TEST_F(NapiRunScriptTest, SimpleExpression) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  // Create the script string.
  napi_value script;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(env_, "1 + 2", NAPI_AUTO_LENGTH, &script));

  // Run the script.
  napi_value result;
  ASSERT_EQ(napi_ok, napi_run_script(env_, script, &result));

  // Verify the result is 3.
  double val;
  ASSERT_EQ(napi_ok, napi_get_value_double(env_, result, &val));
  EXPECT_EQ(3.0, val);

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, ObjectExpression) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  napi_value script;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(
          env_, "({a: 42, b: 'hello'})", NAPI_AUTO_LENGTH, &script));

  napi_value result;
  ASSERT_EQ(napi_ok, napi_run_script(env_, script, &result));

  // Verify it's an object.
  napi_valuetype type;
  ASSERT_EQ(napi_ok, napi_typeof(env_, result, &type));
  EXPECT_EQ(napi_object, type);

  // Verify property 'a' is 42.
  napi_value aProp;
  ASSERT_EQ(napi_ok, napi_get_named_property(env_, result, "a", &aProp));
  double aVal;
  ASSERT_EQ(napi_ok, napi_get_value_double(env_, aProp, &aVal));
  EXPECT_EQ(42.0, aVal);

  // Verify property 'b' is 'hello'.
  napi_value bProp;
  ASSERT_EQ(napi_ok, napi_get_named_property(env_, result, "b", &bProp));
  char buf[32];
  size_t len;
  ASSERT_EQ(
      napi_ok, napi_get_value_string_utf8(env_, bProp, buf, sizeof(buf), &len));
  EXPECT_STREQ("hello", buf);

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, StringResult) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  napi_value script;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(
          env_, "'foo' + 'bar'", NAPI_AUTO_LENGTH, &script));

  napi_value result;
  ASSERT_EQ(napi_ok, napi_run_script(env_, script, &result));

  char buf[32];
  size_t len;
  ASSERT_EQ(
      napi_ok,
      napi_get_value_string_utf8(env_, result, buf, sizeof(buf), &len));
  EXPECT_STREQ("foobar", buf);

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, NonStringScript) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  // Pass a number instead of a string.
  napi_value notAString;
  ASSERT_EQ(napi_ok, napi_create_double(env_, 42.0, &notAString));

  napi_value result;
  EXPECT_EQ(napi_string_expected, napi_run_script(env_, notAString, &result));

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, SyntaxError) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  napi_value script;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(env_, "function(", NAPI_AUTO_LENGTH, &script));

  napi_value result;
  EXPECT_EQ(napi_pending_exception, napi_run_script(env_, script, &result));

  // Verify there's a pending exception.
  bool hasPending;
  ASSERT_EQ(napi_ok, napi_is_exception_pending(env_, &hasPending));
  EXPECT_TRUE(hasPending);

  // Clear the exception so TearDown doesn't fail.
  napi_value exception;
  napi_get_and_clear_last_exception(env_, &exception);

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, RuntimeException) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  napi_value script;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(
          env_, "throw new Error('test error')", NAPI_AUTO_LENGTH, &script));

  napi_value result;
  EXPECT_EQ(napi_pending_exception, napi_run_script(env_, script, &result));

  bool hasPending;
  ASSERT_EQ(napi_ok, napi_is_exception_pending(env_, &hasPending));
  EXPECT_TRUE(hasPending);

  // Clear the exception.
  napi_value exception;
  napi_get_and_clear_last_exception(env_, &exception);

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, GlobalScopeAccess) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  // Run a script that sets a global variable.
  napi_value script1;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(
          env_, "var testGlobal = 99", NAPI_AUTO_LENGTH, &script1));
  napi_value result1;
  ASSERT_EQ(napi_ok, napi_run_script(env_, script1, &result1));

  // Run another script that reads the global variable.
  napi_value script2;
  ASSERT_EQ(
      napi_ok,
      napi_create_string_utf8(
          env_, "testGlobal + 1", NAPI_AUTO_LENGTH, &script2));
  napi_value result2;
  ASSERT_EQ(napi_ok, napi_run_script(env_, script2, &result2));

  double val;
  ASSERT_EQ(napi_ok, napi_get_value_double(env_, result2, &val));
  EXPECT_EQ(100.0, val);

  napi_close_handle_scope(env_, scope);
}

TEST_F(NapiRunScriptTest, NullArgs) {
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));

  napi_value script;
  ASSERT_EQ(
      napi_ok, napi_create_string_utf8(env_, "1", NAPI_AUTO_LENGTH, &script));

  // Null result.
  EXPECT_EQ(napi_invalid_arg, napi_run_script(env_, script, nullptr));

  // Null script.
  napi_value result;
  EXPECT_EQ(napi_invalid_arg, napi_run_script(env_, nullptr, &result));

  // Null env.
  EXPECT_EQ(napi_invalid_arg, napi_run_script(nullptr, script, &result));

  napi_close_handle_scope(env_, scope);
}

namespace {

/// Exact frozen legacy ABI layouts prior to appending compiler_mode and
/// direct_bcgen. New fields must start at or past sizeof(Legacy*) on both
/// 32-bit and 64-bit targets so uninitialized legacy tail padding is never
/// read as a new field.
struct LegacyRunScriptFlags {
  size_t struct_size;
  bool strict;
  bool enable_ts;
  bool persistent;
};

struct LegacyCompileFlags {
  size_t struct_size;
  bool strict;
  bool optimize;
  bool emit_async_break_check;
  bool enable_ts;
};

static_assert(
    offsetof(hermes_run_script_flags, compiler_mode) >=
        sizeof(LegacyRunScriptFlags),
    "compiler_mode must not overlap legacy hermes_run_script_flags padding");
static_assert(
    offsetof(hermes_compile_flags, direct_bcgen) >= sizeof(LegacyCompileFlags),
    "direct_bcgen must not overlap legacy hermes_compile_flags padding");

void verifyNewModuleDirectMode(
    vm::Runtime &rt,
    const std::unordered_set<const vm::RuntimeModule *> &before,
    bool expectedDirect) {
  unsigned newMods = 0;
  for (vm::RuntimeModule &rm : rt.getRuntimeModules()) {
    if (before.count(&rm))
      continue;
    ++newMods;
    auto *provider = llvh::dyn_cast<hbc::BCProviderFromSrc>(rm.getBytecode());
    ASSERT_NE(provider, nullptr);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    EXPECT_EQ(provider->getBytecodeModule()->isDirectMode(), expectedDirect);
#else
    (void)expectedDirect;
#endif
  }
  EXPECT_EQ(newMods, 1u);
}

} // namespace

TEST_F(NapiRunScriptTest, CompilerModeRoutingAndOldABI) {
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  constexpr bool kDirectBuilt = true;
#else
  constexpr bool kDirectBuilt = false;
#endif

  auto checkRunScriptMode = [](const vm::RuntimeConfig &config,
                               const hermes_run_script_flags *flags,
                               const char *src,
                               bool expectedDirect,
                               double expectedNum) {
    auto rt = vm::Runtime::create(config);
    napi_env env = hermes_napi_create_env(&*rt);
    napi_handle_scope scope;
    ASSERT_EQ(napi_ok, napi_open_handle_scope(env, &scope));

    std::unordered_set<const vm::RuntimeModule *> before;
    for (const vm::RuntimeModule &rm : rt->getRuntimeModules()) {
      before.insert(&rm);
    }

    napi_value res = nullptr;
    ASSERT_EQ(
        napi_ok,
        hermes_run_script(
            env,
            reinterpret_cast<const uint8_t *>(src),
            std::strlen(src) + 1,
            nullptr,
            nullptr,
            "napi_direct_test.js",
            flags,
            &res));
    double val = 0;
    ASSERT_EQ(napi_ok, napi_get_value_double(env, res, &val));
    EXPECT_EQ(expectedNum, val);

    verifyNewModuleDirectMode(*rt, before, expectedDirect);

    napi_close_handle_scope(env, scope);
  };

  // Pin the global function so its RuntimeModule stays alive for inspection.
  const char *src = "globalThis.__f = function(x) { return x + 1; }; __f(41);";
  auto defaultCfg = vm::RuntimeConfig::Builder().build();
  auto optOutCfg = vm::RuntimeConfig::Builder().withDirectEval(false).build();

  // Default (flags == nullptr) follows RuntimeConfig::DirectEval.
  checkRunScriptMode(defaultCfg, nullptr, src, kDirectBuilt, 42.0);
  checkRunScriptMode(optOutCfg, nullptr, src, false, 42.0);

  // Zero-initialized flags (hermes_compiler_default) also follows DirectEval.
  hermes_run_script_flags defFlags{};
  defFlags.struct_size = sizeof(defFlags);
  checkRunScriptMode(defaultCfg, &defFlags, src, kDirectBuilt, 42.0);
  checkRunScriptMode(optOutCfg, &defFlags, src, false, 42.0);

  // Explicit hermes_compiler_direct overrides DirectEval=false.
  hermes_run_script_flags directFlags{};
  directFlags.struct_size = sizeof(directFlags);
  directFlags.compiler_mode = hermes_compiler_direct;
  checkRunScriptMode(optOutCfg, &directFlags, src, kDirectBuilt, 42.0);

  // Explicit hermes_compiler_ir overrides DirectEval=true.
  hermes_run_script_flags irFlags{};
  irFlags.struct_size = sizeof(irFlags);
  irFlags.compiler_mode = hermes_compiler_ir;
  checkRunScriptMode(defaultCfg, &irFlags, src, false, 42.0);

  // TypeScript stripping works under hermes_compiler_direct.
  hermes_run_script_flags tsDirectFlags{};
  tsDirectFlags.struct_size = sizeof(tsDirectFlags);
  tsDirectFlags.enable_ts = true;
  tsDirectFlags.compiler_mode = hermes_compiler_direct;
  const char *tsSrc =
      "globalThis.__tsFn = function(a: number): number { return a * 2; }; "
      "__tsFn(21);";
  checkRunScriptMode(defaultCfg, &tsDirectFlags, tsSrc, kDirectBuilt, 42.0);

  // Real legacy caller struct with poisoned (0xFF) tail padding: passing
  // sizeof(LegacyRunScriptFlags) must ignore compiler_mode and preserve strict,
  // enable_ts, and persistent.
  LegacyRunScriptFlags oldFlags;
  std::memset(&oldFlags, 0xFF, sizeof(oldFlags));
  oldFlags.struct_size = sizeof(oldFlags);
  oldFlags.strict = true;
  oldFlags.enable_ts = true;
  oldFlags.persistent = true;
  const char *strictTsSrc =
      "globalThis.__strictTs = function(x: number): boolean { "
      "return this === undefined; }; __strictTs(1) ? 7 : 0;";
  checkRunScriptMode(
      defaultCfg,
      reinterpret_cast<const hermes_run_script_flags *>(&oldFlags),
      strictTsSrc,
      kDirectBuilt,
      7.0);

  // Invalid compiler_mode returns napi_invalid_arg without calling finalize_cb.
  {
    napi_handle_scope scope;
    ASSERT_EQ(napi_ok, napi_open_handle_scope(env_, &scope));
    hermes_run_script_flags badFlags{};
    badFlags.struct_size = sizeof(badFlags);
    badFlags.compiler_mode = 99u;
    bool finalized = false;
    auto fin = [](const uint8_t *, size_t, void *hint) {
      *static_cast<bool *>(hint) = true;
    };
    napi_value res = nullptr;
    EXPECT_EQ(
        napi_invalid_arg,
        hermes_run_script(
            env_,
            reinterpret_cast<const uint8_t *>("1"),
            2,
            fin,
            &finalized,
            "bad.js",
            &badFlags,
            &res));
    EXPECT_FALSE(finalized);
    napi_close_handle_scope(env_, scope);
  }
}

TEST_F(NapiRunScriptTest, NapiRunScriptFollowsDirectEval) {
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  constexpr bool kDirectBuilt = true;
#else
  constexpr bool kDirectBuilt = false;
#endif

  auto runCheck = [](bool directEval, bool expectedDirect) {
    auto rt = vm::Runtime::create(
        vm::RuntimeConfig::Builder().withDirectEval(directEval).build());
    napi_env env = hermes_napi_create_env(&*rt);
    napi_handle_scope scope;
    ASSERT_EQ(napi_ok, napi_open_handle_scope(env, &scope));

    std::unordered_set<const vm::RuntimeModule *> before;
    for (const vm::RuntimeModule &rm : rt->getRuntimeModules()) {
      before.insert(&rm);
    }

    napi_value script = nullptr;
    ASSERT_EQ(
        napi_ok,
        napi_create_string_utf8(
            env,
            "globalThis.__ns = function() { return 123; }; __ns();",
            NAPI_AUTO_LENGTH,
            &script));
    napi_value res = nullptr;
    ASSERT_EQ(napi_ok, napi_run_script(env, script, &res));
    double val = 0;
    ASSERT_EQ(napi_ok, napi_get_value_double(env, res, &val));
    EXPECT_EQ(123.0, val);

    verifyNewModuleDirectMode(*rt, before, expectedDirect);

    napi_close_handle_scope(env, scope);
  };

  runCheck(true, kDirectBuilt);
  runCheck(false, false);
}

TEST_F(NapiRunScriptTest, CompileToBytecodeDirectBCGenAndOldABI) {
  // Use a fresh runtime with default heap size and explicit 128K register stack
  // (the 66,000-arg call check below relies on 128K MaxNumRegisters).
  auto rt = vm::Runtime::create(
      vm::RuntimeConfig::Builder().withMaxNumRegisters(128 * 1024).build());
  napi_env env = hermes_napi_create_env(&*rt);
  napi_handle_scope scope;
  ASSERT_EQ(napi_ok, napi_open_handle_scope(env, &scope));

  // Mutually exclusive optimize + direct_bcgen returns napi_invalid_arg.
  {
    hermes_compile_flags badFlags{};
    badFlags.struct_size = sizeof(badFlags);
    badFlags.optimize = true;
    badFlags.direct_bcgen = true;
    uint8_t *bc = nullptr;
    size_t bcSize = 0;
    EXPECT_EQ(
        napi_invalid_arg,
        hermes_compile_to_bytecode(
            env,
            reinterpret_cast<const uint8_t *>("1 + 1"),
            6,
            "bad.js",
            &badFlags,
            &bc,
            &bcSize));
    EXPECT_EQ(bc, nullptr);
  }

  // DirectBCGen + TypeScript compiles to valid bytecode and executes cleanly.
  {
    hermes_compile_flags flags{};
    flags.struct_size = sizeof(flags);
    flags.enable_ts = true;
    flags.direct_bcgen = true;
    const char *tsSrc =
        "function add(a: number, b: number): number { return a + b; } "
        "add(19, 23);";
    uint8_t *bc = nullptr;
    size_t bcSize = 0;
    ASSERT_EQ(
        napi_ok,
        hermes_compile_to_bytecode(
            env,
            reinterpret_cast<const uint8_t *>(tsSrc),
            std::strlen(tsSrc) + 1,
            "ts_direct.ts",
            &flags,
            &bc,
            &bcSize));
    ASSERT_NE(bc, nullptr);
    ASSERT_GT(bcSize, 0u);

    napi_value res = nullptr;
    ASSERT_EQ(
        napi_ok,
        hermes_run_bytecode(
            env,
            bc,
            bcSize,
            [](const uint8_t *p, size_t, void *) {
              hermes_free_bytecode(const_cast<uint8_t *>(p));
            },
            nullptr,
            "ts_direct.hbc",
            nullptr,
            &res));
    double val = 0;
    ASSERT_EQ(napi_ok, napi_get_value_double(env, res, &val));
    EXPECT_EQ(42.0, val);
  }

  // Real legacy caller struct with poisoned (0xFF) tail padding: passing
  // sizeof(LegacyCompileFlags) must ignore direct_bcgen (never triggering
  // optimize + direct_bcgen conflict) while honoring strict, optimize, and
  // enable_ts.
  {
    LegacyCompileFlags oldFlags;
    std::memset(&oldFlags, 0xFF, sizeof(oldFlags));
    oldFlags.struct_size = sizeof(oldFlags);
    oldFlags.strict = true;
    oldFlags.optimize = true;
    oldFlags.emit_async_break_check = false;
    oldFlags.enable_ts = true;
    const char *src =
        "(function(x: number) { return this === undefined; })(1);";
    uint8_t *bc = nullptr;
    size_t bcSize = 0;
    ASSERT_EQ(
        napi_ok,
        hermes_compile_to_bytecode(
            env,
            reinterpret_cast<const uint8_t *>(src),
            std::strlen(src) + 1,
            "old_abi.ts",
            reinterpret_cast<const hermes_compile_flags *>(&oldFlags),
            &bc,
            &bcSize));
    ASSERT_NE(bc, nullptr);

    napi_value res = nullptr;
    ASSERT_EQ(
        napi_ok,
        hermes_run_bytecode(
            env,
            bc,
            bcSize,
            [](const uint8_t *p, size_t, void *) {
              hermes_free_bytecode(const_cast<uint8_t *>(p));
            },
            nullptr,
            "old_abi.hbc",
            nullptr,
            &res));
    bool bval = false;
    ASSERT_EQ(napi_ok, napi_get_value_bool(env, res, &bval));
    EXPECT_TRUE(bval);
  }

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  // Prove hermes_compile_to_bytecode switches backends between
  // direct_bcgen=false (IR -O0 -> RangeError entering `run()` under 128K
  // MaxNumRegisters) and direct_bcgen=true (DirectBCGen -> returns 10).
  std::string bigCall =
      "function run() { return (function(a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10){return a10;})(";
  bigCall.reserve(400000);
  for (int i = 0; i < 66000; ++i) {
    if (i > 0)
      bigCall += ',';
    bigCall += std::to_string(i);
  }
  bigCall += "); } try { run(); } catch (e) { e.name; }";

  auto compileAndRun = [&](bool directBCGen, std::string &out) {
    hermes_compile_flags cflags{};
    cflags.struct_size = sizeof(cflags);
    cflags.direct_bcgen = directBCGen;
    uint8_t *bc = nullptr;
    size_t bcSize = 0;
    ASSERT_EQ(
        napi_ok,
        hermes_compile_to_bytecode(
            env,
            reinterpret_cast<const uint8_t *>(bigCall.c_str()),
            bigCall.size() + 1,
            "big_call.js",
            &cflags,
            &bc,
            &bcSize));
    ASSERT_NE(bc, nullptr);
    napi_value res = nullptr;
    ASSERT_EQ(
        napi_ok,
        hermes_run_bytecode(
            env,
            bc,
            bcSize,
            [](const uint8_t *p, size_t, void *) {
              hermes_free_bytecode(const_cast<uint8_t *>(p));
            },
            nullptr,
            "big_call.hbc",
            nullptr,
            &res));
    napi_value str = nullptr;
    ASSERT_EQ(napi_ok, napi_coerce_to_string(env, res, &str));
    char buf[64]{};
    size_t len = 0;
    ASSERT_EQ(
        napi_ok, napi_get_value_string_utf8(env, str, buf, sizeof(buf), &len));
    out.assign(buf, len);
  };

  std::string irOut;
  compileAndRun(/* directBCGen */ false, irOut);
  EXPECT_EQ(irOut, "RangeError");

  std::string directOut;
  compileAndRun(/* directBCGen */ true, directOut);
  EXPECT_EQ(directOut, "10");
#endif

  napi_close_handle_scope(env, scope);
}

} // namespace napi
} // namespace hermes
