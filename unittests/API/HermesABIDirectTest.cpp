/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Tests for the C-API on the Direct-only VM (hermesabidirect).

#include <gtest/gtest.h>
#include <hermes_abi/HermesABIHelpers.h>
#include <hermes_abi/HermesABIRuntimeWrapper.h>
#include <hermes_abi/hermes_abi.h>
#include <hermes_abi/hermes_vtable.h>
#include <jsi/jsi.h>

#include <memory>
#include <string>

using namespace facebook::jsi;
using namespace facebook::hermes;
// Plain `abi` is ambiguous with the C++ ABI namespace.
namespace habi = facebook::hermes::abi;

namespace {

/// Runs JS through the JSI wrapper around the C-API.
class HermesABIDirectTest : public ::testing::Test {
 protected:
  Value eval(const std::string &src) {
    return rt->evaluateJavaScript(
        std::make_unique<StringBuffer>(src), "test.js");
  }

  std::string evalString(const std::string &src) {
    return eval(src).asString(*rt).utf8(*rt);
  }

  /// Evaluate \p src, which must fail to compile.
  /// \return the message of the native exception.
  std::string compileError(const std::string &src) {
    try {
      eval(src);
    } catch (const JSINativeException &e) {
      return e.what();
    }
    ADD_FAILURE() << "No native exception from: " << src;
    return "";
  }

  std::unique_ptr<Runtime> rt =
      makeHermesABIRuntimeWrapper(get_hermes_abi_vtable());
};

/// The C-API does not ask for DirectBCGen, so with the IR compiler present this
/// source would be compiled by IRGen, which has a different error message.
/// hbc::hasIRCompiler() is not visible here when hermesabidirect is shared.
TEST_F(HermesABIDirectTest, CompiledByDirectBCGen) {
  EXPECT_EQ(
      evalString("try { var {a} = null; } catch (e) { e.message; }"),
      "Cannot destructure 'undefined' or 'null'.");
}

TEST_F(HermesABIDirectTest, EvaluateSource) {
  EXPECT_EQ(
      evalString(R"(
        class Box {
          #v = 3;
          inc(d) { this.#v += d; return this.#v; }
        }
        function *seq(n) {
          for (let i = 1; i <= n; ++i) yield i * 10;
        }
        var add = a => b => a + b;
        var asyncResult = 0;
        (async function() { asyncResult = 2 * await 21; })();
        [add(10)(5), new Box().inc(4), ...seq(3)].join();
      )"),
      "15,7,10,20,30");
  EXPECT_EQ(eval("asyncResult").asNumber(), 0);
  EXPECT_TRUE(rt->drainMicrotasks());
  EXPECT_EQ(eval("asyncResult").asNumber(), 42);
}

TEST_F(HermesABIDirectTest, EvalAndFunctionConstructor) {
  EXPECT_EQ(eval("eval('var x = 20; x + 1') * 2").asNumber(), 42);
  EXPECT_EQ(
      eval("new Function('a', 'b', 'return a * b')(6, 7)").asNumber(), 42);
  EXPECT_EQ(
      evalString("try { eval('('); } catch (e) { e.name; }"), "SyntaxError");
}

TEST_F(HermesABIDirectTest, Errors) {
  // Rejected by the parser, by Sema and by DirectBCGen respectively.
  EXPECT_NE(compileError("var = 1;").find("identifier"), std::string::npos);
  EXPECT_NE(
      compileError("let a; let a;").find("already declared"),
      std::string::npos);
  EXPECT_NE(
      compileError("import('x');").find("Invalid expression"),
      std::string::npos);

  // An error thrown by running code is a JS error instead.
  try {
    eval("throw new RangeError('boom');");
    FAIL() << "No JS error";
  } catch (const JSError &e) {
    EXPECT_EQ(e.getMessage(), "boom");
  }

  // The runtime is still usable.
  EXPECT_EQ(eval("40 + 2").asNumber(), 42);
}

/// A source buffer that counts how many times it was released.
struct CountingBuffer : HermesABIBuffer {
  static void releaseImpl(HermesABIBuffer *self) {
    ++static_cast<CountingBuffer *>(self)->numReleased;
  }
  static constexpr HermesABIBufferVTable vt{releaseImpl};

  explicit CountingBuffer(const std::string &src)
      : HermesABIBuffer{
            &vt,
            reinterpret_cast<const uint8_t *>(src.c_str()),
            src.size()} {}

  int numReleased{0};
};

/// Call the C-API directly, to check what the JSI wrapper hides.
TEST(HermesABIDirectRawTest, SourceBufferOwnership) {
  std::string goodSrc = "6 * 7";
  CountingBuffer good(goodSrc);
  std::string badSrc = "import('x');";
  CountingBuffer bad(badSrc);

  // Declared after the buffers because destroying it may release them.
  auto release = [](HermesABIRuntime *rt) { rt->vt->release(rt); };
  std::unique_ptr<HermesABIRuntime, decltype(release)> rt(
      get_hermes_abi_vtable()->make_hermes_runtime(nullptr), release);
  auto evaluate = [&rt](CountingBuffer &buf) {
    return rt->vt->evaluate_javascript_source(rt.get(), &buf, "test.js", 7);
  };

  HermesABIValueOrError goodRes = evaluate(good);
  ASSERT_FALSE(habi::isError(goodRes));
  EXPECT_EQ(habi::getNumberValue(habi::getValue(goodRes)), 42);

  // A failed compilation has no code left that could need the source.
  HermesABIValueOrError badRes = evaluate(bad);
  ASSERT_TRUE(habi::isError(badRes));
  EXPECT_EQ(habi::getError(badRes), HermesABIErrorCodeNativeException);
  EXPECT_EQ(bad.numReleased, 1);

  rt.reset();
  EXPECT_EQ(good.numReleased, 1);
  EXPECT_EQ(bad.numReleased, 1);
}

} // namespace
