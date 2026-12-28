/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <gtest/gtest.h>

// Disambiguate headers that are also exported by legacy Hermes targets.
#include "hermes/BCGen/HBC/BCProvider.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/DebugInfo.h" // @manual=:HermesAPI
#include "hermes/BCGen/HBC/HBC.h" // @manual=:HermesAPI
#include "hermes/CompileJS.h" // @manual=:HermesAPI
#include "hermes/VM/Callable.h" // @manual=:HermesAPI
#include "hermes/VM/CodeBlock.h" // @manual=:HermesAPI
#include "hermes/VM/JIT/Config.h"
#include "hermes/VM/Runtime.h" // @manual=:HermesAPI
#include "hermes/VM/RuntimeModule.h" // @manual=:HermesAPI
#include "hermes/VM/StackFrame-inline.h" // @manual=:HermesAPI
#include "hermes/hermes.h"

#ifdef HERMES_ENABLE_DEBUGGER
#include "hermes/DebuggerAPI.h"
#endif

#ifdef HERMES_TEST_DIRECT_NAPI
#include "hermes_napi.h"
#include "hermes_napi_compile.h"
#endif

#include <jsi/jsi.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace facebook::jsi;
using namespace facebook::hermes;

namespace {

constexpr const char *kOptUnavailableMsg =
    "IR optimization pipeline is not available in Direct-only build";
constexpr const char *kIRUnavailableMsg =
    "IR compiler is not available in Direct-only build";

std::unique_ptr<::hermes::Buffer> makeOwnedBuffer(const std::string &src) {
  return std::make_unique<::hermes::StdStringBuffer>(std::string(src));
}

#ifdef HERMES_ENABLE_DEBUGGER
/// RAII helper ensuring debugger event observers are always cleared before
/// stack-allocated observers are destroyed, including on exception unwind.
class EventObserverGuard {
 public:
  EventObserverGuard(HermesRuntime &rt, debugger::EventObserver *observer)
      : rt_(rt) {
    rt_.getDebugger().setEventObserver(observer);
  }
  ~EventObserverGuard() {
    rt_.getDebugger().setEventObserver(nullptr);
  }
  EventObserverGuard(const EventObserverGuard &) = delete;
  EventObserverGuard &operator=(const EventObserverGuard &) = delete;

 private:
  HermesRuntime &rt_;
};
#endif

TEST(APIDirectTest, HasIRCompilerFalse) {
  EXPECT_FALSE(::hermes::hbc::hasIRCompiler());
}

TEST(APIDirectTest, DefaultRuntimeDirectEvalAndVmRun) {
  const std::string src = R"(
    function makeAdder(base) {
      return (x) => base + x;
    }
    class Box {
      #v;
      constructor(v) { this.#v = v; }
      inc(d) { this.#v += d; return this.#v; }
    }
    function* seq(n) {
      for (let i = 1; i <= n; ++i) yield i * 10;
    }
    var asyncResult = 0;
    (async function() {
      const x = await Promise.resolve(21);
      asyncResult = x * 2;
    })();
    var chainPlus = eval('0' + '+1'.repeat(2000));
    var chainEq = eval('var a = 0; ' + 'a='.repeat(2000) + '7; a');
    var shRes = $SHBuiltin.call(function(y) { return this.k + y; }, {k: 30}, 12);
    var genSum = 0;
    for (var g of seq(3)) genSum += g;
    var fnRes = new Function('a', 'b', 'return a * b;')(6, 7);
    ({
      adder: makeAdder(10)(5),
      box: new Box(3).inc(4),
      genSum: genSum,
      chainPlus: chainPlus,
      chainEq: chainEq,
      shRes: shRes,
      fnRes: fnRes,
    });
  )";

  for (bool directEval : {true, false}) {
    auto cfg = ::hermes::vm::RuntimeConfig::Builder()
                   .withDirectBCGen(false)
                   .withDirectEval(directEval)
                   .withES6BlockScoping(true)
                   .build();
    auto rt = makeHermesRuntime(cfg);
    Value v = rt->evaluateJavaScript(
        std::make_unique<StringBuffer>(src), "default_direct.js");
    ASSERT_TRUE(v.isObject());
    Object o = v.asObject(*rt);
    EXPECT_EQ(o.getProperty(*rt, "adder").getNumber(), 15);
    EXPECT_EQ(o.getProperty(*rt, "box").getNumber(), 7);
    EXPECT_EQ(o.getProperty(*rt, "genSum").getNumber(), 60);
    EXPECT_EQ(o.getProperty(*rt, "chainPlus").getNumber(), 2000);
    EXPECT_EQ(o.getProperty(*rt, "chainEq").getNumber(), 7);
    EXPECT_EQ(o.getProperty(*rt, "shRes").getNumber(), 42);
    EXPECT_EQ(o.getProperty(*rt, "fnRes").getNumber(), 42);

    rt->drainMicrotasks();
    EXPECT_EQ(rt->global().getProperty(*rt, "asyncResult").getNumber(), 42);
  }

  // Exercise vm::Runtime::run() directly (independent of JSI
  // evaluateJavaScript).
  {
    auto rt = ::hermes::vm::Runtime::create(
        ::hermes::vm::RuntimeConfig::Builder().withDirectBCGen(false).build());
    ::hermes::hbc::CompileFlags flags{};
    flags.directBCGen = false;
    auto res = rt->run("eval('20 + 22')", "vm_run.js", flags);
    ASSERT_NE(res, ::hermes::vm::ExecutionStatus::EXCEPTION);
    EXPECT_TRUE(res->isNumber());
    EXPECT_EQ(res->getNumber(), 42.0);
  }
}

TEST(APIDirectTest, LazyCompilationDeferredErrorsAndCaching) {
  // Build a >= 65,536-byte file with three functions whose bodies each exceed
  // the 160-byte preemptive function compilation threshold:
  //   1. badSema: deferred Sema duplicate `let` error
  //   2. badDirect: deferred DirectBCGen unsupported `import("x")` error
  //   3. okFn: valid sibling function
  std::string bodyPad(240, 'p');
  std::string src;
  src += "function badSema() {\n";
  src += "  var pad = '" + bodyPad + "';\n";
  src += "  let dup = 1;\n";
  src += "  let dup = 2;\n";
  src += "  return pad.length + dup;\n";
  src += "}\n";
  src += "function badDirect() {\n";
  src += "  var pad = '" + bodyPad + "';\n";
  src += "  return import(pad);\n";
  src += "}\n";
  src += "function okFn(x) {\n";
  src += "  var pad = '" + bodyPad + "';\n";
  src += "  return pad.length + x;\n";
  src += "}\n";
  src += "/* " + std::string(66000, 'x') + " */\n";
  ASSERT_GE(src.size(), 65536u);

  // 1. Direct provider-level check: pre-call isLazy(), no cached error, and
  //    exact cached pointer identity on repeated compileLazyFunction().
  {
    ::hermes::hbc::CompileFlags flags{};
    flags.lazy = true;
    flags.enableES6BlockScoping = true;
    auto [provBase, err] = ::hermes::hbc::createBCProviderFromSrc(
        makeOwnedBuffer(src), "lazy_direct.js", "", flags);
    ASSERT_NE(provBase, nullptr) << err;
    auto *prov = llvh::cast<::hermes::hbc::BCProviderFromSrc>(provBase.get());
    auto *bm = prov->getBytecodeModule();
    ASSERT_NE(bm, nullptr);
    EXPECT_TRUE(bm->isDirectMode());

    uint32_t badSemaID = UINT32_MAX;
    uint32_t badDirectID = UINT32_MAX;
    uint32_t okFnID = UINT32_MAX;
    for (uint32_t i = 0; i < bm->getNumFunctions(); ++i) {
      auto name = prov->getStringRefFromID(
          bm->getFunction(i).getHeader().getFunctionName());
      if (name == "badSema")
        badSemaID = i;
      else if (name == "badDirect")
        badDirectID = i;
      else if (name == "okFn")
        okFnID = i;
    }
    ASSERT_NE(badSemaID, UINT32_MAX);
    ASSERT_NE(badDirectID, UINT32_MAX);
    ASSERT_NE(okFnID, UINT32_MAX);

    EXPECT_TRUE(bm->getFunction(badSemaID).isLazy());
    EXPECT_FALSE(bm->getFunction(badSemaID).getLazyCompileError().hasValue());
    EXPECT_TRUE(bm->getFunction(badDirectID).isLazy());
    EXPECT_FALSE(bm->getFunction(badDirectID).getLazyCompileError().hasValue());
    EXPECT_TRUE(bm->getFunction(okFnID).isLazy());

    auto [ok1, err1] = ::hermes::hbc::compileLazyFunction(prov, badSemaID);
    EXPECT_FALSE(ok1);
    EXPECT_NE(err1.find("already declared"), std::string::npos) << err1.str();
    EXPECT_TRUE(bm->getFunction(badSemaID).isLazy());
    auto [ok1b, err1b] = ::hermes::hbc::compileLazyFunction(prov, badSemaID);
    EXPECT_FALSE(ok1b);
    EXPECT_EQ(err1.data(), err1b.data()) << "Expected cached error pointer hit";

    auto [ok2, err2] = ::hermes::hbc::compileLazyFunction(prov, badDirectID);
    EXPECT_FALSE(ok2);
    EXPECT_NE(err2.find("Invalid expression"), std::string::npos) << err2.str();
    EXPECT_TRUE(bm->getFunction(badDirectID).isLazy());
    auto [ok2b, err2b] = ::hermes::hbc::compileLazyFunction(prov, badDirectID);
    EXPECT_FALSE(ok2b);
    EXPECT_EQ(err2.data(), err2b.data()) << "Expected cached error pointer hit";

    auto [ok3, err3] = ::hermes::hbc::compileLazyFunction(prov, okFnID);
    EXPECT_TRUE(ok3) << err3.str();
    EXPECT_FALSE(bm->getFunction(okFnID).isLazy());
  }

  // 2. End-to-end JS runtime execution: invoke each failing function TWICE,
  //    assert SyntaxError and identical cached messages on both calls, and
  //    verify sibling runs before and after both deferred failures.
  {
    auto rt = makeHermesRuntime(
        ::hermes::vm::RuntimeConfig::Builder()
            .withCompilationMode(::hermes::vm::SmartCompilation)
            .withES6BlockScoping(true)
            .build());
    rt->evaluateJavaScript(
        std::make_unique<StringBuffer>(src), "lazy_direct_rt.js");
    auto okFn = rt->global().getPropertyAsFunction(*rt, "okFn");
    EXPECT_EQ(okFn.call(*rt, 5).getNumber(), 245);

    auto expectRepeatedSyntaxError = [&](const char *fnName,
                                         const char *expectedSubstr) {
      auto fn = rt->global().getPropertyAsFunction(*rt, fnName);
      std::string firstMsg;
      for (int attempt = 0; attempt < 2; ++attempt) {
        bool caught = false;
        try {
          fn.call(*rt);
        } catch (const JSError &e) {
          caught = true;
          ASSERT_TRUE(e.value().isObject());
          std::string errName = e.value()
                                    .asObject(*rt)
                                    .getProperty(*rt, "name")
                                    .asString(*rt)
                                    .utf8(*rt);
          EXPECT_EQ(errName, "SyntaxError");
          EXPECT_NE(e.getMessage().find(expectedSubstr), std::string::npos)
              << e.getMessage();
          if (attempt == 0) {
            firstMsg = e.getMessage();
          } else {
            EXPECT_EQ(e.getMessage(), firstMsg);
          }
        }
        EXPECT_TRUE(caught) << fnName << " attempt " << attempt;
      }
    };

    expectRepeatedSyntaxError("badSema", "already declared");
    expectRepeatedSyntaxError("badDirect", "Invalid expression");

    // Sibling still executes cleanly after both deferred failures.
    EXPECT_EQ(okFn.call(*rt, 10).getNumber(), 250);
  }
}

TEST(APIDirectTest, PreparedJavaScriptEagerAndDeferred) {
  const std::string dbgStmtBody =
      "function compute(a) {\n"
      "  var localVar = a + 10;\n"
      "  debugger;\n"
      "  return localVar * 2;\n"
      "}\n"
      "compute(11);\n";
  const std::string bpBody =
      "function compute(a) {\n"
      "  var localVar = a + 10;\n"
      "  return localVar * 2;\n"
      "}\n"
      "globalThis.runCompute = function() { return compute(11); };\n";

  // Build exact 65,535-byte (eager -> serialized BCProviderFromBuffer) and
  // 65,536-byte (deferred -> source BCProviderFromSrc) scripts.
  auto makeExactSizeScript = [](const std::string &prefix, size_t targetSize) {
    std::string s = prefix;
    assert(targetSize > s.size() + 6);
    size_t fill = targetSize - s.size() - 5;
    s += "/*" + std::string(fill, 'a') + "*/\n";
    return s;
  };
  const std::string eagerDbgSrc = makeExactSizeScript(dbgStmtBody, 65535);
  const std::string deferredBpSrc = makeExactSizeScript(bpBody, 65536);
  ASSERT_EQ(eagerDbgSrc.size(), 65535u);
  ASSERT_EQ(deferredBpSrc.size(), 65536u);

  // General (debugger-independent) execution of both prepared scripts via JSI.
  {
    const std::string noDbgBody =
        "function compute(a) { var localVar = a + 10; return localVar * 2; }\n"
        "compute(11);\n";
    std::string smallSrc = makeExactSizeScript(noDbgBody, 65535);
    std::string largeSrc = makeExactSizeScript(noDbgBody, 65536);

    auto rt = makeHermesRuntime();
    auto prepSmall = rt->prepareJavaScript(
        std::make_shared<StringBuffer>(smallSrc), "prep_small.js");
    EXPECT_EQ(rt->evaluatePreparedJavaScript(prepSmall).getNumber(), 42);

    auto prepLarge = rt->prepareJavaScript(
        std::make_shared<StringBuffer>(largeSrc), "prep_large.js");
    EXPECT_EQ(rt->evaluatePreparedJavaScript(prepLarge).getNumber(), 42);
  }

#ifdef HERMES_ENABLE_DEBUGGER
  // 1. Direct internal check of the 65,535-byte eager prepared script's
  //    BCProviderFromBuffer: verify envIdx > 0, !hasScopingInfoAt(envIdx), and
  //    getLexicalInfoInFrame(0) returns 1 empty scope without OOB crash.
  {
    ::hermes::hbc::CompileFlags flags{};
    flags.debug = true;
    flags.lazy = false;
    auto [srcProv, err] = ::hermes::hbc::createBCProviderFromSrc(
        makeOwnedBuffer(eagerDbgSrc), "prep_eager_dbg.js", "", flags);
    ASSERT_NE(srcProv, nullptr) << err;
    std::string bcBytes;
    llvh::raw_string_ostream os(bcBytes);
    ::hermes::BytecodeGenerationOptions opts(::hermes::EmitBundle);
    ::hermes::hbc::serializeBytecodeModule(
        *srcProv->getBytecodeModule(), {}, os, opts);
    os.flush();

    auto [bufProv, bufErr] =
        ::hermes::hbc::BCProviderFromBuffer::createBCProviderFromBuffer(
            makeOwnedBuffer(bcBytes));
    ASSERT_NE(bufProv, nullptr) << bufErr;
    ASSERT_FALSE(llvh::isa<::hermes::hbc::BCProviderFromSrc>(bufProv.get()));

    auto rt = ::hermes::vm::Runtime::create(
        ::hermes::vm::RuntimeConfig::Builder().build());
    bool verifiedGuard = false;
    rt->getDebugger().setIsDebuggerAttached(true);
    rt->getDebugger().setDidPauseCallback([&](::hermes::vm::InterpreterState,
                                              ::facebook::hermes::debugger::
                                                  PauseReason,
                                              ::hermes::vm::HermesValue,
                                              const ::hermes::vm::Debugger::
                                                  EvalResultMetadata &,
                                              ::facebook::hermes::debugger::
                                                  BreakpointID) {
      auto frameInfo = rt->stackFrameInfoByIndex(0);
      EXPECT_TRUE(frameInfo.hasValue());
      if (frameInfo.hasValue() && !frameInfo->isGlobal) {
        const auto *cb = frameInfo->frame.getCalleeCodeBlock();
        EXPECT_NE(cb, nullptr);
        if (cb) {
          auto *bc = cb->getRuntimeModule()->getBytecode();
          EXPECT_FALSE(llvh::isa<::hermes::hbc::BCProviderFromSrc>(bc));
          auto offset = cb->getOffsetOf(rt->getCurrentIP());
          auto loc = cb->getSourceLocation(offset);
          EXPECT_TRUE(loc.hasValue());
          if (loc.hasValue()) {
            EXPECT_GT(loc->envIdx, 0u)
                << "Paused location must carry non-zero envIdx to hit guard";
            const auto *dbgInfo = bc->getDebugInfo();
            EXPECT_NE(dbgInfo, nullptr);
            EXPECT_FALSE(dbgInfo->hasScopingInfoAt(loc->envIdx));
            auto lexInfo = rt->getDebugger().getLexicalInfoInFrame(0);
            EXPECT_EQ(lexInfo.getScopesCount(), 1u);
            EXPECT_EQ(lexInfo.getVariablesCountInScope(0), 0u);
            verifiedGuard = true;
          }
        }
      }
      return ::hermes::vm::DebugCommand::makeContinue();
    });
    auto runRes = rt->runBytecode(
        std::move(bufProv),
        ::hermes::vm::RuntimeModuleFlags{},
        "prep_eager_dbg.js",
        ::hermes::vm::Runtime::makeNullHandle<::hermes::vm::Environment>());
    rt->getDebugger().setDidPauseCallback(nullptr);
    ASSERT_NE(runRes, ::hermes::vm::ExecutionStatus::EXCEPTION);
    EXPECT_EQ(runRes->getNumber(), 42.0);
    EXPECT_TRUE(verifiedGuard);
  }

  // 2. JSI prepareJavaScript() on the 65,535-byte eager buffer-backed script:
  //    install a real source breakpoint, verify Breakpoint pause reason & ID,
  //    empty lexical scope, and that evalInFrame returns undefined without
  //    evaluating `"1 + 1"` when the serialized scoping side table is absent.
  {
    const std::string eagerBpSrc = makeExactSizeScript(bpBody, 65535);
    ASSERT_EQ(eagerBpSrc.size(), 65535u);

    struct EagerPrepObserver : public debugger::EventObserver {
      debugger::BreakpointID expectedBpID = debugger::kInvalidBreakpoint;
      bool hitBreakpoint = false;
      bool sawEval = false;
      bool evalWasUndefined = false;
      uint32_t localVarCount = UINT32_MAX;

      debugger::Command didPause(debugger::Debugger &dbg) override {
        const auto &state = dbg.getProgramState();
        if (state.getPauseReason() == debugger::PauseReason::EvalComplete) {
          auto res = state.getEvalResult();
          EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
          evalWasUndefined = res.value.isUndefined();
          sawEval = true;
          return debugger::Command::continueExecution();
        }
        if (state.getPauseReason() == debugger::PauseReason::Breakpoint) {
          EXPECT_EQ(state.getBreakpoint(), expectedBpID);
          hitBreakpoint = true;
          auto lex = state.getLexicalInfo(0);
          EXPECT_EQ(lex.getScopesCount(), 1u);
          localVarCount = lex.getVariablesCountInScope(0);
          return debugger::Command::eval("1 + 1", 0);
        }
        return debugger::Command::continueExecution();
      }
    };

    auto rt = makeHermesRuntime();
    EagerPrepObserver obs;
    EventObserverGuard guard(*rt, &obs);
    auto prep = rt->prepareJavaScript(
        std::make_shared<StringBuffer>(eagerBpSrc), "jsi_prep_eager.js");
    rt->evaluatePreparedJavaScript(prep);

    debugger::SourceLocation loc;
    loc.fileName = "jsi_prep_eager.js";
    loc.line = 3; // `  return localVar * 2;`
    auto bpID = rt->getDebugger().setBreakpoint(loc);
    ASSERT_NE(bpID, debugger::kInvalidBreakpoint);
    obs.expectedBpID = bpID;

    auto runCompute = rt->global().getPropertyAsFunction(*rt, "runCompute");
    EXPECT_EQ(runCompute.call(*rt).getNumber(), 42);
    EXPECT_TRUE(obs.hitBreakpoint);
    EXPECT_EQ(obs.localVarCount, 0u);
    EXPECT_TRUE(obs.sawEval);
    EXPECT_TRUE(obs.evalWasUndefined);
  }

  // 3. JSI prepareJavaScript() on the 65,536-byte deferred script: install a
  //    real source breakpoint, verify Breakpoint pause reason & ID, read
  //    `localVar` == 21 via getVariableInfo(), and eval `localVar + 100` ==
  //    121.
  {
    struct DeferredPrepObserver : public debugger::EventObserver {
      HermesRuntime &rt;
      debugger::BreakpointID expectedBpID = debugger::kInvalidBreakpoint;
      bool hitBreakpoint = false;
      bool sawLocalVar21 = false;
      bool sawEval = false;
      std::string evalVal;

      explicit DeferredPrepObserver(HermesRuntime &rt) : rt(rt) {}

      debugger::Command didPause(debugger::Debugger &dbg) override {
        const auto &state = dbg.getProgramState();
        if (state.getPauseReason() == debugger::PauseReason::EvalComplete) {
          auto res = state.getEvalResult();
          EXPECT_FALSE(res.isException) << res.exceptionDetails.text;
          evalVal = res.value.toString(rt).utf8(rt);
          sawEval = true;
          return debugger::Command::continueExecution();
        }
        if (state.getPauseReason() == debugger::PauseReason::Breakpoint) {
          EXPECT_EQ(state.getBreakpoint(), expectedBpID);
          hitBreakpoint = true;
          auto lex = state.getLexicalInfo(0);
          for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
            for (uint32_t i = 0; i < lex.getVariablesCountInScope(s); ++i) {
              auto vi = state.getVariableInfo(0, s, i);
              if (vi.name == "localVar" && vi.value.isNumber() &&
                  vi.value.getNumber() == 21) {
                sawLocalVar21 = true;
              }
            }
          }
          return debugger::Command::eval("localVar + 100", 0);
        }
        return debugger::Command::continueExecution();
      }
    };

    auto rt = makeHermesRuntime();
    DeferredPrepObserver obs(*rt);
    EventObserverGuard guard(*rt, &obs);
    auto prep = rt->prepareJavaScript(
        std::make_shared<StringBuffer>(deferredBpSrc), "jsi_prep_deferred.js");
    rt->evaluatePreparedJavaScript(prep);

    debugger::SourceLocation loc;
    loc.fileName = "jsi_prep_deferred.js";
    loc.line = 3; // `  return localVar * 2;`
    auto bpID = rt->getDebugger().setBreakpoint(loc);
    ASSERT_NE(bpID, debugger::kInvalidBreakpoint);
    obs.expectedBpID = bpID;

    auto runCompute = rt->global().getPropertyAsFunction(*rt, "runCompute");
    EXPECT_EQ(runCompute.call(*rt).getNumber(), 42);
    EXPECT_TRUE(obs.hitBreakpoint);
    EXPECT_TRUE(obs.sawLocalVar21);
    EXPECT_TRUE(obs.sawEval);
    EXPECT_EQ(obs.evalVal, "121");
  }
#endif
}

TEST(APIDirectTest, CompileJSDirectAndEarlyRejectionPrecedence) {
  // 1. Unoptimized compileJS succeeds and produces runnable HBC.
  {
    std::string bytecode;
    ASSERT_TRUE(
        ::hermes::compileJS(
            "var x = 20; x + 22;",
            "compile_ok.js",
            bytecode,
            /* optimize */ false));
    ASSERT_FALSE(bytecode.empty());
    auto rt = makeHermesRuntime();
    Value v = rt->evaluateJavaScript(
        std::make_unique<StringBuffer>(bytecode), "compile_ok.hbc");
    EXPECT_EQ(v.getNumber(), 42);
  }

  // 2. Optimized compileJS rejects BOTH valid JS (control) and malformed JS
  //    BEFORE parsing, delivering 1 Error at 0:0 with the exact message.
  {
    std::string bytecode;
    // Valid JS control with no DiagnosticHandler must still fail.
    EXPECT_FALSE(
        ::hermes::compileJS(
            "1 + 2",
            "valid_opt.js",
            bytecode,
            /* optimize */ true,
            /* emitAsyncBreakCheck */ false,
            /* diagHandler */ nullptr));
    EXPECT_FALSE(
        ::hermes::compileJS(
            "function (",
            "bad_opt.js",
            bytecode,
            /* optimize */ true,
            /* emitAsyncBreakCheck */ false,
            /* diagHandler */ nullptr));

    struct CaptureDiagHandler : public ::hermes::DiagnosticHandler {
      std::vector<Diagnostic> diags;
      void handle(const Diagnostic &d) override {
        diags.push_back(d);
      }
    };
    CaptureDiagHandler handler;
    EXPECT_FALSE(
        ::hermes::compileJS(
            "function (",
            "bad_opt.js",
            bytecode,
            /* optimize */ true,
            /* emitAsyncBreakCheck */ false,
            &handler));
    ASSERT_EQ(handler.diags.size(), 1u);
    EXPECT_EQ(handler.diags[0].kind, ::hermes::DiagnosticHandler::Error);
    EXPECT_EQ(handler.diags[0].line, 0);
    EXPECT_EQ(handler.diags[0].column, 0);
    EXPECT_EQ(handler.diags[0].message, kOptUnavailableMsg);
  }

  // 3. Direct createBCProviderFromSrc early rejection precedence on malformed
  //    source (must reject before parsing, never invoke optimizer callback,
  //    return "error" when diagHandler != nullptr and exact full message when
  //    null).
  {
    struct RawDiagCapture {
      std::vector<std::pair<llvh::SourceMgr::DiagKind, std::string>> entries;
      static void cb(const llvh::SMDiagnostic &d, void *ctx) {
        static_cast<RawDiagCapture *>(ctx)->entries.emplace_back(
            d.getKind(), d.getMessage().str());
      }
    };

    bool optimizerCalled = false;
    auto optCb = [&](::hermes::Module &) { optimizerCalled = true; };

    // 3a. Both runOptimizationPasses and requireIR -> optimization rejection
    //     takes precedence, without handler.
    {
      ::hermes::hbc::CompileFlags flags{};
      flags.requireIR = true;
      auto [prov, err] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("function ("),
          "prec.js",
          "",
          flags,
          "global",
          nullptr,
          nullptr,
          optCb);
      EXPECT_EQ(prov, nullptr);
      EXPECT_FALSE(optimizerCalled);
      EXPECT_EQ(err, kOptUnavailableMsg);
    }

    // 3b. Both runOptimizationPasses and requireIR -> with raw diagHandler.
    {
      RawDiagCapture cap;
      ::hermes::hbc::CompileFlags flags{};
      flags.requireIR = true;
      auto [prov, err] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("function ("),
          "prec.js",
          "",
          flags,
          "global",
          RawDiagCapture::cb,
          &cap,
          optCb);
      EXPECT_EQ(prov, nullptr);
      EXPECT_FALSE(optimizerCalled);
      EXPECT_EQ(err, "error");
      ASSERT_EQ(cap.entries.size(), 1u);
      EXPECT_EQ(cap.entries[0].first, llvh::SourceMgr::DK_Error);
      EXPECT_EQ(cap.entries[0].second, kOptUnavailableMsg);
    }

    // 3c. requireIR alone (no optimizer), without and with raw diagHandler.
    {
      ::hermes::hbc::CompileFlags flags{};
      flags.requireIR = true;
      auto [prov, err] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("function ("), "reqir.js", "", flags);
      EXPECT_EQ(prov, nullptr);
      EXPECT_EQ(err, kIRUnavailableMsg);

      RawDiagCapture cap;
      auto [prov2, err2] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("function ("),
          "reqir.js",
          "",
          flags,
          "global",
          RawDiagCapture::cb,
          &cap);
      EXPECT_EQ(prov2, nullptr);
      EXPECT_EQ(err2, "error");
      ASSERT_EQ(cap.entries.size(), 1u);
      EXPECT_EQ(cap.entries[0].first, llvh::SourceMgr::DK_Error);
      EXPECT_EQ(cap.entries[0].second, kIRUnavailableMsg);
    }

    // 3d. Engaged empty source maps ("", "\0") and malformed JSON in compileJS:
    //     - optimize=true rejects BEFORE source map parsing with exact 0:0
    //       Direct-only diagnostic (no UB on empty string_view::back()).
    //     - optimize=false rejects in SourceMapParser and delivers diagnostics
    //       to DiagnosticHandler.
    {
      struct CaptureDiagHandler : public ::hermes::DiagnosticHandler {
        std::vector<Diagnostic> diags;
        void handle(const Diagnostic &d) override {
          diags.push_back(d);
        }
      };
      const std::pair<std::string_view, const char *> cases[] = {
          {std::string_view(""),
           "Error parsing source map: 1:1:JSON object or array expected"},
          {std::string_view("\0", 1),
           "Error parsing source map: 1:1:JSON object or array expected"},
          {std::string_view("{bad"),
           "Error parsing source map: 1:2:expected a string"},
      };
      for (const auto &[sm, expectedUnoptMsg] : cases) {
        CaptureDiagHandler optHandler;
        std::string bytecode;
        EXPECT_FALSE(
            ::hermes::compileJS(
                "1 + 2",
                "sm_opt.js",
                bytecode,
                /* optimize */ true,
                /* emitAsyncBreakCheck */ false,
                &optHandler,
                sm));
        ASSERT_EQ(optHandler.diags.size(), 1u);
        EXPECT_EQ(optHandler.diags[0].kind, ::hermes::DiagnosticHandler::Error);
        EXPECT_EQ(optHandler.diags[0].line, 0);
        EXPECT_EQ(optHandler.diags[0].column, 0);
        EXPECT_EQ(optHandler.diags[0].message, kOptUnavailableMsg);

        CaptureDiagHandler unoptHandler;
        EXPECT_FALSE(
            ::hermes::compileJS(
                "1 + 2",
                "sm_unopt.js",
                bytecode,
                /* optimize */ false,
                /* emitAsyncBreakCheck */ false,
                &unoptHandler,
                sm));
        ASSERT_EQ(unoptHandler.diags.size(), 1u);
        EXPECT_EQ(
            unoptHandler.diags[0].kind, ::hermes::DiagnosticHandler::Error);
        EXPECT_EQ(unoptHandler.diags[0].line, 0);
        EXPECT_EQ(unoptHandler.diags[0].column, 0);
        EXPECT_EQ(unoptHandler.diags[0].message, expectedUnoptMsg);
      }
    }

    // 3e. Raw createBCProviderFromSrc with requireSingleFunction and malformed
    //     source map delivers diagnostics to diagHandler + returns "error",
    //     while preserving full messages when diagHandler is null.
    {
      ::hermes::hbc::CompileFlags flags{};
      flags.requireSingleFunction = true;
      auto [p1, err1] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("1 + 2"), "single_direct.js", "", flags);
      EXPECT_EQ(p1, nullptr);
      EXPECT_EQ(err1, "Invalid function expression");

      RawDiagCapture cap;
      auto [p2, err2] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("1 + 2"),
          "single_direct.js",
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

      const char badSm[] = "{bad";
      llvh::StringRef badSmRef(badSm, sizeof(badSm));
      ::hermes::hbc::CompileFlags smFlags{};
      auto [p3, err3] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("1 + 2"), "sm_direct.js", badSmRef, smFlags);
      EXPECT_EQ(p3, nullptr);
      EXPECT_EQ(err3, "Error parsing source map: 1:2:expected a string");

      RawDiagCapture smCap;
      auto [p4, err4] = ::hermes::hbc::createBCProviderFromSrc(
          makeOwnedBuffer("1 + 2"),
          "sm_direct.js",
          badSmRef,
          smFlags,
          "global",
          RawDiagCapture::cb,
          &smCap);
      EXPECT_EQ(p4, nullptr);
      EXPECT_EQ(err4, "error");
      ASSERT_EQ(smCap.entries.size(), 1u);
      EXPECT_EQ(smCap.entries[0].first, llvh::SourceMgr::DK_Error);
      EXPECT_EQ(
          smCap.entries[0].second,
          "Error parsing source map: 1:2:expected a string");
    }
  }
}

TEST(APIDirectTest, NonDebugLocalEvalReturnsScopeDataError) {
  // Runs in BOTH debugger-enabled and debugger-disabled builds.
  // Compile a non-debug Direct source-backed module, verify the function has
  // neither DirectFunctionMeta nor FunctionIR, and verify compileEvalModule
  // reports "Unable to find scope data" (not "IR compiler is not available"
  // and not "Code compiled without support for eval").
  ::hermes::hbc::CompileFlags flags{};
  flags.debug = false;
  flags.lazy = false;
  auto [provBase, err] = ::hermes::hbc::createBCProviderFromSrc(
      makeOwnedBuffer("function f(x) { return x + 1; } f(1);"),
      "non_dbg.js",
      "",
      flags);
  ASSERT_NE(provBase, nullptr) << err;
  auto *prov = llvh::cast<::hermes::hbc::BCProviderFromSrc>(provBase.get());
  auto *bm = prov->getBytecodeModule();
  ASSERT_NE(bm, nullptr);
  EXPECT_TRUE(bm->isDirectMode());
  uint32_t fID = UINT32_MAX;
  for (uint32_t i = 0; i < bm->getNumFunctions(); ++i) {
    if (prov->getStringRefFromID(
            bm->getFunction(i).getHeader().getFunctionName()) == "f") {
      fID = i;
      break;
    }
  }
  ASSERT_NE(fID, UINT32_MAX);
  EXPECT_EQ(bm->getFunction(fID).getDirectMeta(), nullptr);
  EXPECT_EQ(bm->getFunction(fID).getFunctionIR(), nullptr);

  auto [evalProv, evalErr] = ::hermes::hbc::compileEvalModule(
      makeOwnedBuffer("x + 2"),
      prov,
      fID,
      flags,
      /* lexicalScopeIdxInParentFunction */ 0,
      /* directScopeID */ 0);
  EXPECT_EQ(evalProv, nullptr);
  EXPECT_NE(evalErr.find("Unable to find scope data"), std::string::npos)
      << evalErr;
  EXPECT_EQ(evalErr.find("IR compiler is not available"), std::string::npos)
      << evalErr;
}

#ifdef HERMES_ENABLE_DEBUGGER
TEST(APIDirectTest, DebuggerSteppingVariablesEvalAndLazyBreakpoint) {
  auto rt = makeHermesRuntime(
      ::hermes::vm::RuntimeConfig::Builder()
          .withCompilationMode(::hermes::vm::SmartCompilation)
          .withES6BlockScoping(true)
          .build());

  // 1. Stepping, variable inspection, and evalInFrame in eager Direct code.
  {
    struct StepEvalObserver : public debugger::EventObserver {
      HermesRuntime &rt;
      int pauses = 0;
      bool sawVar = false;
      bool sawEval = false;
      std::string evalResult;
      explicit StepEvalObserver(HermesRuntime &rt) : rt(rt) {}

      debugger::Command didPause(debugger::Debugger &dbg) override {
        const auto &state = dbg.getProgramState();
        if (state.getPauseReason() == debugger::PauseReason::EvalComplete) {
          auto r = state.getEvalResult();
          EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
          evalResult = r.value.toString(rt).utf8(rt);
          sawEval = true;
          return debugger::Command::continueExecution();
        }
        ++pauses;
        if (pauses <= 2) {
          // Pause 1 is at `debugger;`, pause 2 is at `var b = a * 2;` before
          // executing it; pause 3 lands at `return b;` with `b === 42`.
          return debugger::Command::step(debugger::StepMode::Over);
        }
        // Inspect variable `b` and evaluate expression in frame 0.
        auto lex = state.getLexicalInfo(0);
        for (uint32_t s = 0; s < lex.getScopesCount(); ++s) {
          for (uint32_t i = 0; i < lex.getVariablesCountInScope(s); ++i) {
            auto vi = state.getVariableInfo(0, s, i);
            if (vi.name == "b" && vi.value.isNumber() &&
                vi.value.getNumber() == 42) {
              sawVar = true;
            }
          }
        }
        return debugger::Command::eval("a + b", 0);
      }
    };

    StepEvalObserver obs(*rt);
    EventObserverGuard guard(*rt, &obs);
    const std::string src =
        "function work(a) {\n"
        "  debugger;\n"
        "  var b = a * 2;\n"
        "  return b;\n"
        "}\n"
        "work(21);\n";
    Value res = rt->evaluateJavaScript(
        std::make_unique<StringBuffer>(src), "dbg_step.js");
    EXPECT_EQ(res.getNumber(), 42);
    EXPECT_EQ(obs.pauses, 3);
    EXPECT_TRUE(obs.sawVar);
    EXPECT_TRUE(obs.sawEval);
    EXPECT_EQ(obs.evalResult, "63");
  }

  // 2. Breakpoint resolution inside a lazy Direct function (> 65,536-byte
  //    script with > 160-byte function body).
  {
    struct LazyBpObserver : public debugger::EventObserver {
      HermesRuntime &rt;
      bool hitBp = false;
      std::string evalVal;
      explicit LazyBpObserver(HermesRuntime &rt) : rt(rt) {}

      debugger::Command didPause(debugger::Debugger &dbg) override {
        const auto &state = dbg.getProgramState();
        if (state.getPauseReason() == debugger::PauseReason::EvalComplete) {
          auto r = state.getEvalResult();
          EXPECT_FALSE(r.isException) << r.exceptionDetails.text;
          evalVal = r.value.toString(rt).utf8(rt);
          return debugger::Command::continueExecution();
        }
        if (state.getPauseReason() == debugger::PauseReason::Breakpoint) {
          hitBp = true;
          return debugger::Command::eval("localX + 1", 0);
        }
        return debugger::Command::continueExecution();
      }
    };

    std::string bodyPad(240, 'z');
    std::string lazySrc =
        "function lazyTarget(n) {\n"
        "  var pad = '" +
        bodyPad +
        "';\n"
        "  var localX = n + pad.length;\n"
        "  return localX;\n"
        "}\n"
        "/* " +
        std::string(66000, 'q') + " */\n";

    LazyBpObserver obs(*rt);
    EventObserverGuard guard(*rt, &obs);
    rt->evaluateJavaScript(
        std::make_unique<StringBuffer>(lazySrc), "dbg_lazy_bp.js");
    debugger::SourceLocation loc;
    loc.fileName = "dbg_lazy_bp.js";
    loc.line = 4; // `  return localX;`
    auto bpID = rt->getDebugger().setBreakpoint(loc);
    EXPECT_NE(bpID, debugger::kInvalidBreakpoint);

    auto fn = rt->global().getPropertyAsFunction(*rt, "lazyTarget");
    EXPECT_EQ(fn.call(*rt, 5).getNumber(), 245);
    EXPECT_TRUE(obs.hitBp);
    EXPECT_EQ(obs.evalVal, "246");
  }
}
#endif // HERMES_ENABLE_DEBUGGER

#ifdef HERMES_TEST_DIRECT_NAPI
TEST(APIDirectTest, NapiRunScriptAndCompileToBytecode) {
  auto checkExceptionContains = [](napi_env env,
                                   const char *expectedName,
                                   const char *expectedSubstr) {
    bool isPending = false;
    ASSERT_EQ(napi_ok, napi_is_exception_pending(env, &isPending));
    ASSERT_TRUE(isPending);
    napi_value exc = nullptr;
    ASSERT_EQ(napi_ok, napi_get_and_clear_last_exception(env, &exc));
    napi_value nameVal = nullptr;
    ASSERT_EQ(napi_ok, napi_get_named_property(env, exc, "name", &nameVal));
    char nameBuf[64] = {};
    size_t nameLen = 0;
    ASSERT_EQ(
        napi_ok,
        napi_get_value_string_utf8(
            env, nameVal, nameBuf, sizeof(nameBuf), &nameLen));
    EXPECT_STREQ(nameBuf, expectedName);

    napi_value msgVal = nullptr;
    ASSERT_EQ(napi_ok, napi_get_named_property(env, exc, "message", &msgVal));
    char msgBuf[256] = {};
    size_t msgLen = 0;
    ASSERT_EQ(
        napi_ok,
        napi_get_value_string_utf8(
            env, msgVal, msgBuf, sizeof(msgBuf), &msgLen));
    EXPECT_NE(std::string(msgBuf).find(expectedSubstr), std::string::npos)
        << msgBuf;
  };

  // 1. hermes_run_script default (with both DirectEval=true and false) and
  //    explicit hermes_compiler_direct succeed.
  for (bool directEval : {true, false}) {
    auto rt = ::hermes::vm::Runtime::create(
        ::hermes::vm::RuntimeConfig::Builder()
            .withDirectEval(directEval)
            .build());
    napi_env env = hermes_napi_create_env(&*rt);
    napi_handle_scope scope;
    ASSERT_EQ(napi_ok, napi_open_handle_scope(env, &scope));

    const char *js = "20 + 22";
    for (uint32_t mode :
         {static_cast<uint32_t>(hermes_compiler_default),
          static_cast<uint32_t>(hermes_compiler_direct)}) {
      hermes_run_script_flags flags{};
      flags.struct_size = sizeof(flags);
      flags.compiler_mode = mode;
      napi_value out = nullptr;
      ASSERT_EQ(
          napi_ok,
          hermes_run_script(
              env,
              reinterpret_cast<const uint8_t *>(js),
              std::strlen(js) + 1,
              nullptr,
              nullptr,
              "napi_ok.js",
              &flags,
              &out));
      double num = 0;
      ASSERT_EQ(napi_ok, napi_get_value_double(env, out, &num));
      EXPECT_EQ(num, 42.0);
    }

    // 2. hermes_compiler_ir with a NUL-inclusive buffer (ownership transfer
    //    via WeirdZeroTerminatedBuffer): raises SyntaxError AND invokes
    //    finalize callback exactly once with original (data, size, hint).
    struct FinalizeRecord {
      int calls = 0;
      const uint8_t *gotData = nullptr;
      size_t gotSize = 0;
      void *gotHint = nullptr;
      static void cb(const uint8_t *data, size_t size, void *hint) {
        auto *rec = static_cast<FinalizeRecord *>(hint);
        ++rec->calls;
        rec->gotData = data;
        rec->gotSize = size;
        rec->gotHint = hint;
      }
    };
    {
      const std::string bufStr = "1 + 2";
      const auto *ptr = reinterpret_cast<const uint8_t *>(bufStr.c_str());
      const size_t nulInclusiveSize = bufStr.size() + 1;
      FinalizeRecord rec{};
      hermes_run_script_flags irFlags{};
      irFlags.struct_size = sizeof(irFlags);
      irFlags.compiler_mode = hermes_compiler_ir;
      napi_value out = nullptr;
      EXPECT_EQ(
          napi_pending_exception,
          hermes_run_script(
              env,
              ptr,
              nulInclusiveSize,
              FinalizeRecord::cb,
              &rec,
              "napi_ir.js",
              &irFlags,
              &out));
      checkExceptionContains(env, "SyntaxError", kIRUnavailableMsg);
      EXPECT_EQ(rec.calls, 1);
      EXPECT_EQ(rec.gotData, ptr);
      EXPECT_EQ(rec.gotSize, nulInclusiveSize);
      EXPECT_EQ(rec.gotHint, &rec);
    }

    // 3. Invalid compiler_mode = 99u returns napi_invalid_arg BEFORE taking
    //    ownership (finalize callback must NOT be invoked).
    {
      const std::string bufStr = "1 + 2";
      FinalizeRecord rec{};
      hermes_run_script_flags badFlags{};
      badFlags.struct_size = sizeof(badFlags);
      badFlags.compiler_mode = 99u;
      napi_value out = nullptr;
      EXPECT_EQ(
          napi_invalid_arg,
          hermes_run_script(
              env,
              reinterpret_cast<const uint8_t *>(bufStr.c_str()),
              bufStr.size() + 1,
              FinalizeRecord::cb,
              &rec,
              "napi_bad_mode.js",
              &badFlags,
              &out));
      EXPECT_EQ(rec.calls, 0);
    }

    // 4. hermes_compile_to_bytecode: optimize=false succeeds (for both
    //    direct_bcgen=false and true) and produces runnable bytecode owned by
    //    the runtime via hermes_free_bytecode finalize callback;
    //    optimize=true && direct_bcgen=true returns napi_invalid_arg;
    //    optimize=true && direct_bcgen=false raises SyntaxError.
    auto freeBytecodeCb = [](const uint8_t *, size_t, void *hint) {
      hermes_free_bytecode(static_cast<uint8_t *>(hint));
    };
    for (bool directFlag : {false, true}) {
      hermes_compile_flags cflags{};
      cflags.struct_size = sizeof(cflags);
      cflags.optimize = false;
      cflags.direct_bcgen = directFlag;
      uint8_t *bc = nullptr;
      size_t bcSize = 0;
      ASSERT_EQ(
          napi_ok,
          hermes_compile_to_bytecode(
              env,
              reinterpret_cast<const uint8_t *>(js),
              std::strlen(js) + 1,
              "napi_compile.js",
              &cflags,
              &bc,
              &bcSize));
      ASSERT_NE(bc, nullptr);
      ASSERT_GT(bcSize, 0u);
      napi_value runRes = nullptr;
      ASSERT_EQ(
          napi_ok,
          hermes_run_bytecode(
              env,
              bc,
              bcSize,
              freeBytecodeCb,
              bc,
              "napi_compile.hbc",
              nullptr,
              &runRes));
      double num = 0;
      ASSERT_EQ(napi_ok, napi_get_value_double(env, runRes, &num));
      EXPECT_EQ(num, 42.0);
    }

    // Invalid bytecode control: ownership transfers to CallbackBuffer before
    // validation, so finalize callback runs exactly once on failure.
    {
      const uint8_t bogusBc[16] = {0};
      FinalizeRecord rec{};
      napi_value runRes = nullptr;
      EXPECT_EQ(
          napi_pending_exception,
          hermes_run_bytecode(
              env,
              bogusBc,
              sizeof(bogusBc),
              FinalizeRecord::cb,
              &rec,
              "bogus.hbc",
              nullptr,
              &runRes));
      bool isPending = false;
      ASSERT_EQ(napi_ok, napi_is_exception_pending(env, &isPending));
      ASSERT_TRUE(isPending);
      napi_value exc = nullptr;
      ASSERT_EQ(napi_ok, napi_get_and_clear_last_exception(env, &exc));
      EXPECT_EQ(rec.calls, 1);
      EXPECT_EQ(rec.gotData, bogusBc);
      EXPECT_EQ(rec.gotSize, sizeof(bogusBc));
      EXPECT_EQ(rec.gotHint, &rec);
    }

    {
      hermes_compile_flags conflictFlags{};
      conflictFlags.struct_size = sizeof(conflictFlags);
      conflictFlags.optimize = true;
      conflictFlags.direct_bcgen = true;
      uint8_t *bc = nullptr;
      size_t bcSize = 0;
      EXPECT_EQ(
          napi_invalid_arg,
          hermes_compile_to_bytecode(
              env,
              reinterpret_cast<const uint8_t *>(js),
              std::strlen(js) + 1,
              "napi_conflict.js",
              &conflictFlags,
              &bc,
              &bcSize));
      EXPECT_EQ(bc, nullptr);
    }

    {
      hermes_compile_flags optFlags{};
      optFlags.struct_size = sizeof(optFlags);
      optFlags.optimize = true;
      optFlags.direct_bcgen = false;
      uint8_t *bc = nullptr;
      size_t bcSize = 0;
      EXPECT_EQ(
          napi_pending_exception,
          hermes_compile_to_bytecode(
              env,
              reinterpret_cast<const uint8_t *>(js),
              std::strlen(js) + 1,
              "napi_opt.js",
              &optFlags,
              &bc,
              &bcSize));
      EXPECT_EQ(bc, nullptr);
      checkExceptionContains(env, "SyntaxError", kOptUnavailableMsg);
    }

    napi_close_handle_scope(env, scope);
  }
}
#endif // HERMES_TEST_DIRECT_NAPI

#if !defined(HERMES_ENABLE_DEBUGGER) && HERMESVM_JIT
TEST(APIDirectTest, DirectOnlyJITExecution) {
  auto rt = ::hermes::vm::Runtime::create(
      ::hermes::vm::RuntimeConfig::Builder()
          .withEnableJIT(true)
          .withForceJIT(true)
          .withAsyncBreakCheckInEval(false)
          .build());
  struct : public ::hermes::vm::Locals {
    ::hermes::vm::PinnedValue<::hermes::vm::JSFunction> fn;
  } lv;
  ::hermes::vm::LocalsRAII lraii(*rt, &lv);

  ::hermes::hbc::CompileFlags flags{};
  flags.emitAsyncBreakCheck = false;
  auto res = rt->run(
      "(function hot(n) { var s = 0; for (var i = 0; i < n; ++i) s += i; return s; })",
      "jit_direct.js",
      flags);
  ASSERT_NE(res, ::hermes::vm::ExecutionStatus::EXCEPTION);
  ASSERT_TRUE(::hermes::vm::vmisa<::hermes::vm::JSFunction>(*res));
  lv.fn = ::hermes::vm::vmcast<::hermes::vm::JSFunction>(*res);

  // First call triggers ForceJIT compilation of `hot`.
  auto r1 = ::hermes::vm::Callable::executeCall1(
      lv.fn,
      *rt,
      ::hermes::vm::Runtime::getUndefinedValue(),
      ::hermes::vm::HermesValue::encodeTrustedNumberValue(10));
  ASSERT_NE(r1, ::hermes::vm::ExecutionStatus::EXCEPTION);
  EXPECT_EQ(r1->get().getNumber(), 45.0);

  // Assert native JIT entry is installed BEFORE the second invocation.
  auto *cb = lv.fn->getCodeBlock();
  ASSERT_NE(cb, nullptr);
  EXPECT_NE(cb->getJITCompiled(), nullptr)
      << "Direct-only bytecode must compile natively when JIT is forced";

  // Second call runs through the installed native JIT entry.
  auto r2 = ::hermes::vm::Callable::executeCall1(
      lv.fn,
      *rt,
      ::hermes::vm::Runtime::getUndefinedValue(),
      ::hermes::vm::HermesValue::encodeTrustedNumberValue(100));
  ASSERT_NE(r2, ::hermes::vm::ExecutionStatus::EXCEPTION);
  EXPECT_EQ(r2->get().getNumber(), 4950.0);
}
#endif

} // namespace
