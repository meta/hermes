/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of raw integers, the values of type bits32, in bytecode. No source
/// program needs them here: the tests build the IR. JavaScript code calls the
/// functions, so the compiler does not know their arguments.

#include "../Optimizer/Scalar/RawIntegersModule.h"
#include "VMRuntimeTestHelpers.h"

#include "hermes/BCGen/HBC/BytecodeStream.h"
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/BCGen/HBC/Passes/LowerBits32.h"
#include "hermes/IR/IREval.h"
#include "hermes/Optimizer/PassManager/Pass.h"
#include "hermes/Optimizer/PassManager/Pipeline.h"

#include "llvh/Support/Format.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace hermes;
using namespace hermes::vm;

namespace {

/// How to compile a module. The last three keep raw integers in bytecode.
enum class Level {
  /// The optimization levels O0 and Og.
  O0,
  Og,
  /// The level O if overflow is checked.
  OChecked,
  /// The lowering of the level O without the optimizer before it, so that it
  /// sees all instructions, and generators.
  OLoweringOnly,
  /// The levels O and O4.
  O,
  O4
};

/// A module with functions that JavaScript code can call.
class CallableModule : public RawIntegersModule {
  /// The only block of the top-level function.
  BasicBlock *const topLevelBlock_ = builder.getInsertionBlock();

  /// The functions, with the names of their properties in the global object.
  std::vector<std::pair<std::string, Function *>> functions_{};

 public:
  /// The scope of the top-level function.
  VariableScope *const globalVarScope = builder.createVariableScope(nullptr);
  CreateScopeInst *const globalScope =
      builder.createCreateScopeInst(globalVarScope, builder.getEmptySentinel());

  explicit CallableModule(CodeGenerationSettings settings = verifyingSettings())
      : RawIntegersModule(OptimizationSettings{}, std::move(settings)) {}

  /// Some types.
  const Type undefined = Type::createUndefined();
  const Type uint31 = Type::createUInt31();
  const Type noType = Type::createNoType();

  /// Start the function \p name.
  void start(const std::string &name) {
    startFunction(name.c_str());
    functions_.emplace_back(name, F);
  }

  /// Start the inner function of the generator \p name, like IRGen does.
  void startGenerator(const std::string &name) {
    F = builder.createFunction(
        name, Function::DefinitionKind::GeneratorInner, true);
    builder.createJSThisParam(F);
    F->setExpectedParamCountIncludingThis(1);
    BasicBlock *entry = block();
    builder.setInsertionBlock(entry);
    auto *isReturn = isReturnSlot();
    resume(entry, isReturn);
  }

  /// End the current block, and with it the generator, with the result
  /// \p value. Add its outer function.
  void endGenerator(Value *value) {
    ret(value);
    auto *inner = llvh::cast<NormalFunction>(F);
    const std::string name = inner->getOriginalOrInferredName().str().str();
    auto *outer = builder.createGeneratorFunction(
        builder.createIdentifier(name),
        Function::DefinitionKind::ES5Function,
        true,
        CustomDirectives{});
    builder.createJSThisParam(outer);
    outer->setExpectedParamCountIncludingThis(1);
    builder.setInsertionBlock(builder.createBasicBlock(outer));
    ret(builder.createCreateGeneratorInst(
        builder.createGetParentScopeInst(
            globalVarScope, outer->getParentScopeParam()),
        inner));
    functions_.emplace_back(name, outer);
  }

  /// End the current block with a yield of \p value, and start the next one.
  void yield(Value *value) {
    auto *isReturn = isReturnSlot();
    BasicBlock *next = block();
    builder.createSaveAndYieldInst(value, builder.getLiteralBool(false), next);
    resume(next, isReturn);
  }

  /// End the current block, and the function there, with the result \p value.
  void ret(Value *value) {
    builder.createReturnInst(value);
  }

  /// End the module: let the top-level function define the others.
  void finishModule() {
    builder.setInsertionBlock(topLevelBlock_);
    for (auto &entry : functions_) {
      builder.createStorePropertyInst(
          builder.createCreateFunctionInst(globalScope, entry.second),
          builder.getGlobalObject(),
          entry.first);
    }
    finish();
  }

  /// \return a new scope for the variables of the current function, whose
  ///   parent is that of the top-level function.
  CreateScopeInst *createScope() {
    return builder.createCreateScopeInst(
        builder.createVariableScope(globalVarScope),
        builder.createGetParentScopeInst(
            globalVarScope, F->getParentScopeParam()));
  }

  /// Add a variable of type \p type to \p scope.
  Variable *var(CreateScopeInst *scope, Type type) {
    return builder.createVariable(scope->getVariableScope(), "v", type, false);
  }

  /// Add an empty block to the current function.
  BasicBlock *block() {
    return builder.createBasicBlock(F);
  }

  /// The conversions, as IRBuilder creates them.
  Value *toBits(Value *value) {
    return builder.createNumberToBits(value);
  }
  Value *fromSigned(Value *value) {
    return builder.createSBitsToNumber(value);
  }
  Value *fromUnsigned(Value *value) {
    return builder.createUBitsToNumber(value);
  }

  /// Add a conversion that IRBuilder would not create, because it removes what
  /// needs no instruction, and derives the type from the operand.
  /// \param kind the kind of the conversion.
  /// \param type the type of the result.
  Instruction *convert(ValueKind kind, Value *value, Type type) {
    // Create it for an operand that needs it.
    Instruction *res = raw(number);
    if (kind == ValueKind::SBitsToNumberInstKind)
      res = llvh::cast<Instruction>(fromSigned(res));
    else if (kind == ValueKind::UBitsToNumberInstKind)
      res = llvh::cast<Instruction>(fromUnsigned(res));
    res->setOperand(value, 0);
    res->setType(type);
    return res;
  }

  /// \return the operation \p kind on two raw integers.
  Value *binary(ValueKind kind, Value *left, Value *right) {
    return builder.createBitsBinaryInst(kind, left, right);
  }
  /// \return the comparison \p kind of two raw integers.
  Value *compare(ValueKind kind, Value *left, Value *right) {
    return builder.createBitsCompareInst(kind, left, right);
  }

  /// \return a literal.
  LiteralBits32 *bits(uint32_t value) {
    return builder.getLiteralBits32(value);
  }

  /// \return \p value as an expression of literals and parameters, for example
  ///   `FAdd(p0, 1):number`. The types are those of the instructions.
  std::string expr(Value *value) {
    std::string text;
    llvh::raw_string_ostream os(text);
    if (auto *param = llvh::dyn_cast<LoadParamInst>(value)) {
      os << "p" << param->getParam()->getIndexInParamList() - 1;
    } else if (auto *number = llvh::dyn_cast<LiteralNumber>(value)) {
      os << llvh::format("%.17g", number->getValue());
    } else if (auto *literal = llvh::dyn_cast<LiteralBits32>(value)) {
      os << static_cast<int32_t>(literal->getData()) << ":bits32";
    } else if (auto *type = llvh::dyn_cast<LiteralIRType>(value)) {
      os << tc.fmt(type->getData());
    } else if (auto *inst = llvh::dyn_cast<Instruction>(value)) {
      os << inst->getName().drop_back(strlen("Inst")) << "(";
      const char *separator = "";
      for (unsigned i = 0, e = inst->getNumOperands(); i < e; ++i) {
        // The blocks of a phi.
        if (llvh::isa<BasicBlock>(inst->getOperand(i)))
          continue;
        os << separator << expr(inst->getOperand(i));
        separator = ", ";
      }
      os << "):" << tc.fmt(inst->getType());
    } else {
      os << value->getKindStr();
    }
    return os.str();
  }

  /// Run the lowering of raw integers alone. The result has no raw integers,
  /// and is valid in every mode of the verifier.
  void lower() {
    run([](PassManager &PM) { PM.addPass(hbc::createLowerBits32()); });
    EXPECT_FALSE(M.hasRawIntegers());
    verify();
  }

  /// Run the pass for bytecode with raw integers alone.
  void legalize() {
    run([](PassManager &PM) { PM.addPass(hbc::createLegalizeBits32()); });
    EXPECT_TRUE(M.hasRawIntegers());
    verify();
  }

 private:
  /// Check that the module is valid in every mode of the verifier.
  void verify() {
    for (auto mode :
         {VerificationMode::IR_VALID,
          VerificationMode::IR_OPTIMIZED,
          VerificationMode::IR_LOWERED}) {
      EXPECT_TRUE(verifyModule(M, &llvh::errs(), mode));
    }
  }

  /// \return a location for whether next() or return() was called.
  AllocStackInst *isReturnSlot() {
    return builder.createAllocStackInst("isReturn", Type::createBoolean());
  }

  /// Add the instructions to \p block that every block has where next()
  /// continues, and start a new one.
  void resume(BasicBlock *block, AllocStackInst *isReturn) {
    builder.setInsertionBlock(block);
    auto *value = builder.createResumeGeneratorInst(isReturn);
    BasicBlock *returnBlock = this->block();
    BasicBlock *next = this->block();
    builder.createCondBranchInst(
        builder.createLoadStackInst(isReturn), returnBlock, next);
    builder.setInsertionBlock(returnBlock);
    ret(value);
    builder.setInsertionBlock(next);
  }
};

/// Adds functions to a module.
using Build = llvh::function_ref<void(CallableModule &)>;

/// Compiles and runs modules with raw integers.
class LowerBits32Test : public LargeHeapRuntimeTestFixture {
 protected:
  /// The largest frame size of a function in the module that was loaded last.
  uint32_t maxFrameSize_ = 0;

  LowerBits32Test() {
    runSource(R"(
/// Describe the result of `f`.
function show(f) {
  try {
    var v = f();
  } catch (e) {
    return "throws " + e.name;
  }
  if (typeof v === "string")
    return JSON.stringify(v);
  return Object.is(v, -0) ? "-0" : String(v);
}
/// The same for `f` of each value in `list`.
function each(list, f) {
  return list.map(x => show(() => f(x))).join(" ");
}
/// A value of each type that is not a number.
var others = [undefined, null, true, "s", 5n, Symbol(), {}];
/// Numbers for which the conversions to integers are different.
var numbers = [
  0, -0, 0.5, -0.5, 1.5, -1.5, NaN, Infinity, -Infinity, 2 ** 31 - 1, 2 ** 31,
  -(2 ** 31), -(2 ** 31) - 1, 2 ** 32 - 1, 2 ** 32, 2 ** 32 + 5, 2 ** 53, 1e300,
];
)");
  }

  /// Run \p source.
  /// \return its last value, which is an ASCII string, or an empty string if it
  ///   is none.
  std::string runSource(const std::string &source) {
    auto res = runtime.run(source, "test", hbc::CompileFlags{});
    EXPECT_FALSE(isException(res)) << source;
    if (res == ExecutionStatus::EXCEPTION || !res->isString())
      return "";
    auto str = vmcast<StringPrimitive>(*res)->getStringRef<char>();
    return std::string(str.data(), str.size());
  }

  /// \return the JavaScript expression \p source as show() describes it.
  std::string eval(const std::string &source) {
    return runSource("show(() => " + source + ")");
  }

  /// Compile the module of \p CM at \p level, and run it to define its
  /// functions.
  void load(CallableModule &CM, Level level) {
    switch (level) {
      case Level::O0:
      case Level::OLoweringOnly:
        runNoOptimizationPasses(CM.M);
        break;
      case Level::Og:
        runDebugOptimizationPasses(CM.M);
        break;
      case Level::OChecked:
      case Level::O:
        runFullOptimizationPasses(CM.M);
        break;
      case Level::O4:
        runOptimizationPassesToFixedPoint(CM.M);
        break;
    }
    auto options = BytecodeGenerationOptions::defaults();
    options.optimizationEnabled = level > Level::Og;
    options.verifyIR = true;
    auto BM =
        hbc::generateBytecodeModule(&CM.M, CM.M.getTopLevelFunction(), options);
    ASSERT_TRUE(BM);
    EXPECT_EQ(CM.M.hasRawIntegers(), level >= Level::OLoweringOnly);
    maxFrameSize_ = 0;
    for (uint32_t i = 0; i < BM->getNumFunctions(); ++i) {
      maxFrameSize_ = std::max<uint32_t>(
          maxFrameSize_, BM->getFunction(i).getHeader().getFrameSize());
    }
    std::string bytecode;
    llvh::raw_string_ostream os(bytecode);
    hbc::serializeBytecodeModule(*BM, SHA1{}, os, options);
    auto provider = hbc::BCProviderFromBuffer::createBCProviderFromBuffer(
        std::make_unique<StdStringBuffer>(std::move(os.str())));
    ASSERT_TRUE(provider.first) << provider.second;
    auto res = runtime.runBytecode(
        std::move(provider.first),
        RuntimeModuleFlags{},
        "module",
        Runtime::makeNullHandle<Environment>());
    ASSERT_FALSE(isException(res));
  }

  /// Compile the module that \p build makes at each optimization level. Check
  /// the results of JavaScript expressions that call its functions.
  /// \param expected pairs of an expression and its result, as show() describes
  ///   it.
  void expectResults(
      Build build,
      llvh::ArrayRef<std::pair<std::string, std::string>> expected) {
    for (Level level :
         {Level::O0,
          Level::Og,
          Level::OChecked,
          Level::OLoweringOnly,
          Level::O,
          Level::O4}) {
      SCOPED_TRACE("level " + std::to_string(static_cast<int>(level)));
      auto settings = CallableModule::verifyingSettings();
      settings.checkIntegerOverflow = level == Level::OChecked;
      CallableModule CM{std::move(settings)};
      build(CM);
      CM.finishModule();
      load(CM, level);
      for (auto &entry : expected)
        EXPECT_EQ(eval(entry.first), entry.second) << entry.first;
    }
  }
};

/// Integers at the ends of the ranges, and others.
const uint32_t kIntegers[] = {
    0,
    1,
    2,
    5,
    31,
    32,
    33,
    0x7ffffffe,
    0x7fffffff,
    0x80000000,
    0x80000001,
    0x9e3779b9,
    0xffffffff};

/// A function of two raw integers.
struct TestOperation {
  /// The name of the function.
  std::string name;
  /// Whether the second operand has to be a literal other than 0.
  bool needsDivisor;
  /// Adds the operation.
  /// \return its result, a JavaScript value.
  std::function<Value *(CallableModule &CM, Value *left, Value *right)> add;
  /// \return its result for two integers, as show() describes it.
  std::function<std::string(uint32_t left, uint32_t right)> evaluate;
};

/// \return the kinds of all operations and comparisons.
std::vector<ValueKind> binaryKinds() {
  std::vector<ValueKind> kinds;
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BitsBinaryInst); ++i)
    kinds.push_back(HERMES_IR_OFFSET_TO_KIND(BitsBinaryInst, i));
  return kinds;
}
std::vector<ValueKind> compareKinds() {
  std::vector<ValueKind> kinds;
  for (int i = 0; i < HERMES_IR_CLASS_LENGTH(BitsCompareInst); ++i)
    kinds.push_back(HERMES_IR_OFFSET_TO_KIND(BitsCompareInst, i));
  return kinds;
}

/// \return the name of \p kind, the kind of an instruction.
std::string nameOf(ValueKind kind) {
  switch (kind) {
#define DEF_VALUE(CLASS, PARENT) \
  case ValueKind::CLASS##Kind:   \
    return #CLASS;
#define DEF_TAG(NAME, PARENT) \
  case ValueKind::NAME##Kind: \
    return #NAME;
#include "hermes/IR/Instrs.def"
    default:
      return "";
  }
}

/// Runs operations for all pairs of kIntegers.
class LowerBits32OperationsTest : public LowerBits32Test {
 protected:
  /// Check \p operations with two arguments, and with each operand as a
  /// literal.
  void check(const std::vector<TestOperation> &operations) {
    std::string integers;
    for (uint32_t value : kIntegers)
      integers += std::to_string(value) + ", ";
    runSource("var integers = [" + integers + "];");

    std::vector<std::pair<std::string, std::string>> expected;
    for (const TestOperation &op : operations) {
      std::string both;
      for (uint32_t literal : kIntegers) {
        std::string leftLiteral;
        std::string rightLiteral;
        for (uint32_t value : kIntegers) {
          if (!op.needsDivisor)
            leftLiteral += " " + op.evaluate(literal, value);
          if (!op.needsDivisor || literal != 0)
            rightLiteral += " " + op.evaluate(value, literal);
        }
        both += leftLiteral;
        const std::string suffix = std::to_string(literal);
        if (!leftLiteral.empty()) {
          expected.emplace_back(
              "each(integers, " + op.name + "Left" + suffix + ")",
              '"' + leftLiteral.substr(1) + '"');
        }
        if (!rightLiteral.empty()) {
          expected.emplace_back(
              "each(integers, " + op.name + "Right" + suffix + ")",
              '"' + rightLiteral.substr(1) + '"');
        }
      }
      if (!both.empty()) {
        expected.emplace_back(
            "integers.map(a => each(integers, b => " + op.name +
                "(a, b))).join(' ')",
            '"' + both.substr(1) + '"');
      }
    }

    expectResults(
        [&operations](CallableModule &CM) {
          for (const TestOperation &op : operations) {
            for (uint32_t literal : kIntegers) {
              const std::string suffix = std::to_string(literal);
              if (!op.needsDivisor) {
                CM.start(op.name + "Left" + suffix);
                CM.ret(op.add(CM, CM.bits(literal), CM.raw(CM.number)));
              }
              if (!op.needsDivisor || literal != 0) {
                CM.start(op.name + "Right" + suffix);
                CM.ret(op.add(CM, CM.raw(CM.number), CM.bits(literal)));
              }
            }
            if (!op.needsDivisor) {
              CM.start(op.name);
              Value *left = CM.raw(CM.number);
              CM.ret(op.add(CM, left, CM.raw(CM.number)));
            }
          }
        },
        expected);
  }
};

/// Bytecode keeps raw integers, except if something needs them as JavaScript
/// values.
TEST_F(LowerBits32Test, WhenRaw) {
  auto isRaw =
      [](bool optimize, bool checkOverflow, DebugInfoSetting debugInfo) {
        // Optimized code cannot have full debug information: the verifier wants
        // every scope then, and the optimizer removes some.
        const bool verify = !optimize || debugInfo != DebugInfoSetting::ALL;
        CodeGenerationSettings settings;
        settings.verifyIRBetweenPasses = verify;
        settings.checkIntegerOverflow = checkOverflow;
        CallableModule CM{std::move(settings)};
        CM.start("test");
        CM.ret(CM.fromSigned(
            CM.binary(ValueKind::BAddInstKind, CM.raw(CM.number), CM.bits(1))));
        CM.finishModule();
        CM.M.getContext().setDebugInfoSetting(debugInfo);
        auto options = BytecodeGenerationOptions::defaults();
        options.optimizationEnabled = optimize;
        options.verifyIR = verify;
        EXPECT_TRUE(
            hbc::generateBytecodeModule(
                &CM.M, CM.M.getTopLevelFunction(), options));
        return CM.M.hasRawIntegers();
      };
  EXPECT_TRUE(isRaw(true, false, DebugInfoSetting::THROWING));
  EXPECT_TRUE(isRaw(true, false, DebugInfoSetting::SOURCE_MAP));
  // The debugger reads and writes variables.
  EXPECT_FALSE(isRaw(true, false, DebugInfoSetting::ALL));
  EXPECT_FALSE(isRaw(true, true, DebugInfoSetting::THROWING));
  EXPECT_FALSE(isRaw(false, false, DebugInfoSetting::THROWING));
}

/// Every operation gives the result that InstSimplify computes for literals,
/// read as a signed and as an unsigned integer.
TEST_F(LowerBits32OperationsTest, Binary) {
  std::vector<TestOperation> operations;
  for (ValueKind kind : binaryKinds()) {
    const bool isMod = kind == ValueKind::UModInstKind;
    operations.push_back(
        {nameOf(kind) + "Signed",
         isMod,
         [kind](CallableModule &CM, Value *left, Value *right) {
           return CM.fromSigned(CM.binary(kind, left, right));
         },
         [kind](uint32_t left, uint32_t right) {
           return std::to_string(
               static_cast<int32_t>(evalBitsBinary(kind, left, right)));
         }});
    operations.push_back(
        {nameOf(kind) + "Unsigned",
         isMod,
         [kind](CallableModule &CM, Value *left, Value *right) {
           return CM.fromUnsigned(CM.binary(kind, left, right));
         },
         [kind](uint32_t left, uint32_t right) {
           return std::to_string(evalBitsBinary(kind, left, right));
         }});
  }
  check(operations);
}

/// The same for comparisons.
TEST_F(LowerBits32OperationsTest, Compare) {
  std::vector<TestOperation> operations;
  for (ValueKind kind : compareKinds()) {
    operations.push_back(
        {nameOf(kind),
         false,
         [kind](CallableModule &CM, Value *left, Value *right) {
           return CM.compare(kind, left, right);
         },
         [kind](uint32_t left, uint32_t right) {
           return evalBitsCompare(kind, left, right) ? "true" : "false";
         }});
  }
  check(operations);
}

/// The conversions do what `x | 0` and `x >>> 0` do for every number. They
/// leave a value of every other type in a union alone.
TEST_F(LowerBits32Test, Conversions) {
  expectResults(
      [](CallableModule &CM) {
        CM.start("toSigned");
        CM.ret(CM.fromSigned(CM.raw(CM.number)));
        CM.start("toUnsigned");
        CM.ret(CM.fromUnsigned(CM.raw(CM.number)));
        const Type others[] = {
            CM.undefined,
            CM.null,
            Type::createBoolean(),
            CM.string,
            Type::createBigInt(),
            Type::createSymbol(),
            Type::createObject(),
            CM.tc.subtractTy(CM.any, CM.number)};
        unsigned i = 0;
        for (Type other : others) {
          // Both conversions of a union in one block, and a second one of the
          // same value.
          CM.start("orOther" + std::to_string(i++));
          Value *raw = CM.toBits(CM.param(CM.either(CM.number, other)));
          CM.use(CM.fromSigned(raw));
          CM.ret(CM.fromUnsigned(raw));
        }
      },
      {
          {"numbers.every(x => Object.is(toSigned(x), x | 0))", "true"},
          {"numbers.every(x => Object.is(toUnsigned(x), x >>> 0))", "true"},
          {"others.every((o, i) => numbers.every(x => "
           "Object.is(globalThis['orOther' + i](x), x >>> 0) && "
           "Object.is(used, x | 0)))",
           "true"},
          {"others.every((o, i) => "
           "globalThis['orOther' + i](o) === o && used === o)",
           "true"},
          {"others.every(o => orOther7(o) === o && used === o)", "true"},
          {"numbers.every(x => Object.is(orOther7(x), x >>> 0) && "
           "Object.is(used, x | 0))",
           "true"},
      });
}

/// The conversion of a union splits its block. That does not disturb a phi in
/// the next block, which has a literal, nor other conversions in the block.
TEST_F(LowerBits32Test, UnionsBeforeLoop) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        CM.start("loop");
        Value *a = CM.toBits(CM.param(CM.either(CM.number, CM.string)));
        Value *b = CM.toBits(CM.param(CM.either(CM.number, CM.null)));
        Value *n = CM.raw(CM.number);
        CM.use(CM.fromUnsigned(a));
        BasicBlock *entry = builder.getInsertionBlock();
        BasicBlock *loop = CM.block();
        BasicBlock *exit = CM.block();
        builder.createBranchInst(loop);
        builder.setInsertionBlock(loop);
        auto *i = builder.createPhiInst({CM.bits(-2)}, {entry});
        auto *either = builder.createPhiInst({a}, {entry});
        auto *next = CM.binary(ValueKind::BAddInstKind, i, CM.bits(1));
        i->addEntry(next, loop);
        either->addEntry(b, loop);
        // The loop itself ends with such a conversion.
        CM.builder.createStorePropertyInst(
            CM.fromUnsigned(either), builder.getGlobalObject(), "last");
        builder.createCondBranchInst(
            CM.compare(ValueKind::SLessInstKind, next, n), loop, exit);
        builder.setInsertionBlock(exit);
        CM.ret(CM.fromSigned(i));
      },
      {
          {"[loop(-1, null, 5), used, last]", "4,4294967295,"},
          {"[loop('a', -5.5, -9), used, last]", "-2,a,a"},
          {"[loop('a', -5.5, 0), used, last]", "-1,a,4294967291"},
      });
}

/// Literals in all instructions that take them without computing.
TEST_F(LowerBits32Test, Literals) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        const Type orString = CM.either(CM.bits32, CM.string);
        CM.start("stored");
        CreateScopeInst *scope = CM.createScope();
        auto *plain = CM.var(scope, CM.bits32);
        auto *either = CM.var(scope, orString);
        auto *slot = builder.createAllocStackInst("s", orString);
        builder.createStoreFrameInst(scope, CM.bits(-1), plain);
        builder.createStoreFrameInst(scope, CM.bits(-2), either);
        builder.createStoreStackInst(CM.bits(-3), slot);
        CM.use(CM.fromUnsigned(builder.createLoadFrameInst(scope, plain)));
        builder.createStorePropertyInst(
            CM.fromSigned(builder.createLoadFrameInst(scope, either)),
            builder.getGlobalObject(),
            "second");
        CM.ret(CM.fromUnsigned(builder.createLoadStackInst(slot)));

        CM.start("moved");
        CM.ret(CM.fromUnsigned(builder.createMovInst(CM.bits(-1))));

        CM.start("cast");
        CM.use(CM.fromUnsigned(
            builder.createCheckedTypeCastInst(CM.bits(-1), orString)));
        CM.ret(CM.fromUnsigned(
            builder.createUnionNarrowTrustedInst(CM.bits(-4), CM.bits32)));

        CM.start("cannotBeString");
        CM.ret(builder.createCheckedTypeCastInst(CM.bits(1), CM.string));

        CM.start("tested");
        CM.use(builder.createTypeOfInst(CM.bits(0)));
        CM.ret(builder.createBinaryOperatorInst(
            builder.getLiteralNull(),
            CM.bits(0),
            ValueKind::BinaryEqualInstKind));
      },
      {
          {"[stored(), used, second]", "4294967293,4294967295,-2"},
          {"moved()", "4294967295"},
          {"[cast(), used]", "4294967292,4294967295"},
          {"cannotBeString()", "throws TypeError"},
          {"[tested(), used]", "false,number"},
      });
}

/// Casts, narrows and tests of the tag see a number where the IR has a raw
/// integer.
TEST_F(LowerBits32Test, Tags) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        const Type types[] = {
            CM.bits32,
            CM.string,
            CM.either(CM.bits32, CM.undefined),
            CM.either(CM.string, CM.undefined)};
        const Type wide = CM.either(CM.number, types[3]);
        for (unsigned i = 0; i < 4; ++i) {
          CM.start("cast" + std::to_string(i));
          CM.ret(CM.fromUnsigned(
              builder.createCheckedTypeCastInst(CM.raw(wide), types[i])));
          // The caller passes only values that the narrow promises.
          CM.start("narrow" + std::to_string(i));
          CM.ret(CM.fromUnsigned(
              builder.createUnionNarrowTrustedInst(CM.raw(wide), types[i])));
        }
        CM.start("isNumber");
        CM.ret(builder.createTypeOfIsInst(
            CM.raw(wide),
            builder.getLiteralTypeOfIsTypes(TypeOfIsTypes{}.withNumber(true))));
        CM.start("typeOf");
        CM.ret(builder.createTypeOfInst(CM.raw(wide)));
        const ValueKind kinds[] = {
            ValueKind::BinaryEqualInstKind,
            ValueKind::BinaryNotEqualInstKind,
            ValueKind::BinaryStrictlyEqualInstKind,
            ValueKind::BinaryStrictlyNotEqualInstKind};
        for (unsigned i = 0; i < 4; ++i) {
          CM.start("compare" + std::to_string(i));
          CM.ret(builder.createBinaryOperatorInst(
              CM.raw(wide), builder.getLiteralUndefined(), kinds[i]));
        }
      },
      {
          {"each([-1, 's', undefined], cast0)",
           "\"4294967295 throws TypeError throws TypeError\""},
          {"each([-1, 's', undefined], cast1)",
           "\"throws TypeError \\\"s\\\" throws TypeError\""},
          {"each([-1, 's', undefined], cast2)",
           "\"4294967295 throws TypeError undefined\""},
          {"each([-1, 's', undefined], cast3)",
           "\"throws TypeError \\\"s\\\" undefined\""},
          {"narrow0(-1)", "4294967295"},
          {"narrow1('s')", "\"s\""},
          {"each([-1, undefined], narrow2)", "\"4294967295 undefined\""},
          {"each(['s', undefined], narrow3)", "\"\\\"s\\\" undefined\""},
          {"[-1, 's', undefined].map(isNumber)", "true,false,false"},
          {"[-1, 's', undefined].map(typeOf)", "number,string,undefined"},
          {"[0, 's', undefined].map(compare0)", "false,false,true"},
          {"[0, 's', undefined].map(compare1)", "true,true,false"},
          {"[0, 's', undefined].map(compare2)", "false,false,true"},
          {"[0, 's', undefined].map(compare3)", "true,true,false"},
      });
}

/// The type of a conversion can say more than that of the raw integer, and a
/// store can rely on that.
TEST_F(LowerBits32Test, NarrowerTypes) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        const Type orString = CM.either(CM.uint31, CM.string);
        const std::pair<const char *, ValueKind> conversions[] = {
            {"signed", ValueKind::SBitsToNumberInstKind},
            {"unsigned", ValueKind::UBitsToNumberInstKind}};
        for (auto [name, kind] : conversions) {
          for (Type type : {CM.uint31, orString}) {
            CM.start(name + std::string(type == orString ? "OrString" : ""));
            // The type of the raw integer after it was in a stack location
            // does not say that it is a uint31.
            Value *raw = CM.toBits(CM.param(type));
            auto *rawSlot = builder.createAllocStackInst("r", raw->getType());
            builder.createStoreStackInst(raw, rawSlot);
            auto *slot = builder.createAllocStackInst("s", type);
            builder.createStoreStackInst(
                CM.convert(kind, builder.createLoadStackInst(rawSlot), type),
                slot);
            CM.ret(builder.createLoadStackInst(slot));
          }
        }
        // The remainder is computed as a number, which has a wider type.
        CM.start("remainder");
        auto *slot = builder.createAllocStackInst("s", CM.uint31);
        builder.createStoreStackInst(
            CM.convert(
                ValueKind::UBitsToNumberInstKind,
                CM.binary(
                    ValueKind::UModInstKind,
                    CM.raw(CM.number),
                    CM.bits(0xffffffff)),
                CM.uint31),
            slot);
        CM.ret(builder.createLoadStackInst(slot));
      },
      {
          {"[0, 2147483647].map(remainder)", "0,2147483647"},
          {"[0, 2147483647].map(signed)", "0,2147483647"},
          {"[0, 2147483647].map(unsigned)", "0,2147483647"},
          {"[0, 2147483647, 'a'].map(signedOrString)", "0,2147483647,a"},
          {"[0, 2147483647, 'a'].map(unsignedOrString)", "0,2147483647,a"},
      });
}

/// In code that is never reached, a conversion can have nothing to convert, a
/// type that is none of its operand's, and an operand without the type of a
/// cast or narrow.
TEST_F(LowerBits32Test, ContradictoryTypes) {
  /// Add a function whose first block goes to its second one if the argument is
  /// true. The second block returns what \p build returns.
  auto build = [](CallableModule &CM,
                  const std::string &name,
                  llvh::function_ref<Value *(CallableModule &)> build) {
    CM.start(name);
    Value *cond = CM.param(Type::createBoolean());
    BasicBlock *dead = CM.block();
    BasicBlock *exit = CM.block();
    CM.builder.createCondBranchInst(cond, dead, exit);
    CM.builder.setInsertionBlock(exit);
    CM.ret(CM.builder.getLiteralNumber(7));
    CM.builder.setInsertionBlock(dead);
    CM.ret(build(CM));
  };
  std::vector<std::pair<std::string, std::string>> expected;
  const ValueKind kinds[] = {
      ValueKind::NumberToBitsInstKind,
      ValueKind::SBitsToNumberInstKind,
      ValueKind::UBitsToNumberInstKind};
  for (int i = 0; i < 3 * 3 * 2; ++i)
    expected.emplace_back("convert" + std::to_string(i) + "(false)", "7");
  expected.emplace_back("[true, false].map(isNumber)", "false,7");
  expected.emplace_back("castNull(true)", "throws TypeError");
  expected.emplace_back("castNull(false)", "7");
  expected.emplace_back("narrowUndefined(false)", "7");

  expectResults(
      [&](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        int i = 0;
        for (ValueKind kind : kinds) {
          const bool toBits = kind == ValueKind::NumberToBitsInstKind;
          for (Type rest : {CM.noType, CM.null, CM.string}) {
            // The operand is a string, from a parameter or a literal. The type
            // of the result, or of its user, says something else.
            for (bool isLiteral : {false, true}) {
              build(CM, "convert" + std::to_string(i++), [&](CallableModule &) {
                Value *string = isLiteral ? builder.getLiteralString("s")
                                          : CM.param(CM.string);
                Type type = CM.either(
                    toBits                                         ? CM.bits32
                        : kind == ValueKind::SBitsToNumberInstKind ? CM.int32
                                                                   : CM.uint32,
                    toBits ? CM.either(rest, CM.string) : rest);
                Instruction *res = CM.convert(kind, string, type);
                if (!toBits) {
                  // The type of the result need not contain the operand.
                  // Here is a user that needs a value of that type.
                  auto *slot = builder.createAllocStackInst("s", type);
                  builder.createStoreStackInst(res, slot);
                  return (Value *)builder.createLoadStackInst(slot);
                }
                if (rest.isNoType()) {
                  // Another one that needs a raw integer.
                  return CM.fromSigned(CM.binary(
                      ValueKind::BAddInstKind,
                      builder.createUnionNarrowTrustedInst(res, CM.bits32),
                      CM.bits(1)));
                }
                return CM.fromSigned(res);
              });
            }
          }
        }
        // This one can be reached, because it needs no particular value.
        build(CM, "isNumber", [&](CallableModule &) {
          return builder.createTypeOfIsInst(
              CM.convert(
                  ValueKind::NumberToBitsInstKind,
                  builder.getLiteralNull(),
                  CM.either(CM.bits32, CM.null)),
              builder.getLiteralTypeOfIsTypes(
                  TypeOfIsTypes{}.withNumber(true)));
        });
        build(CM, "castNull", [&](CallableModule &) {
          return CM.fromSigned(builder.createCheckedTypeCastInst(
              builder.getLiteralNull(), CM.bits32));
        });
        build(CM, "narrowUndefined", [&](CallableModule &) {
          return CM.fromUnsigned(CM.binary(
              ValueKind::BMulInstKind,
              builder.createUnionNarrowTrustedInst(
                  builder.getLiteralUndefined(), CM.bits32),
              CM.bits(3)));
        });
      },
      expected);
}

/// A variable is changed in all functions.
TEST_F(LowerBits32Test, CapturedVariables) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        const Type orString = CM.either(CM.bits32, CM.string);
        // Return a closure that computes with the variables and changes them.
        CM.start("counter");
        CreateScopeInst *scope = CM.createScope();
        auto *plain = CM.var(scope, CM.bits32);
        auto *either = CM.var(scope, orString);
        builder.createStoreFrameInst(scope, CM.raw(CM.number), plain);
        builder.createStoreFrameInst(
            scope, CM.raw(CM.either(CM.number, CM.string)), either);
        BasicBlock *outerBlock = builder.getInsertionBlock();

        CM.startFunction("next");
        Function *inner = CM.F;
        auto *parentScope = builder.createGetParentScopeInst(
            scope->getVariableScope(), inner->getParentScopeParam());
        auto *next = CM.binary(
            ValueKind::BMulInstKind,
            builder.createLoadFrameInst(parentScope, plain),
            CM.bits(-3));
        CM.use(
            CM.fromUnsigned(builder.createLoadFrameInst(parentScope, either)));
        builder.createStoreFrameInst(parentScope, next, plain);
        builder.createStoreFrameInst(parentScope, next, either);
        CM.ret(CM.fromSigned(next));

        builder.setInsertionBlock(outerBlock);
        CM.ret(builder.createCreateFunctionInst(scope, inner));
      },
      {
          {"(() => { var f = counter(1, 'a'); "
           "return [f(), used, f(), used, f(), used]; })()",
           "-3,a,9,4294967293,-27,9"},
          {"(() => { var f = counter(2 ** 31, -1); return [f(), used]; })()",
           "-2147483648,4294967295"},
      });
}

/// The index of an element is a raw integer. One that is not an index throws.
TEST_F(LowerBits32Test, FastArrayIndex) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        CM.start("element");
        Value *index = CM.raw(CM.number);
        auto *array = builder.createAllocFastArrayInst(
            builder.getLiteralNumber(3), CM.param(Type::createObject()));
        for (double element : {10, 20, 30}) {
          builder.createFastArrayPushInst(
              builder.getLiteralNumber(element), array);
        }
        builder.createFastArrayStoreInst(
            builder.getLiteralNumber(40), array, index);
        CM.use(builder.createFastArrayLoadInst(array, index, CM.number));
        CM.ret(builder.createFastArrayLoadInst(array, CM.bits(1), CM.number));
      },
      {
          {"[element(0, {}), used]", "20,40"},
          {"[element(1, {}), used]", "40,40"},
          {"element(3, {})", "throws RangeError"},
          {"element(-1, {})", "throws RangeError"},
      });
}

/// Raw integers that are changed before a call throws are right in the handler.
TEST_F(LowerBits32Test, Try) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        CM.start("tryCall");
        Value *callee = CM.param(CM.any);
        Value *arg = CM.raw(CM.either(CM.number, CM.string));
        CreateScopeInst *scope = CM.createScope();
        auto *var = CM.var(scope, CM.bits32);
        auto *slot = builder.createAllocStackInst("s", arg->getType());
        builder.createStoreFrameInst(scope, CM.bits(1), var);
        builder.createStoreStackInst(CM.bits(-1), slot);
        BasicBlock *body = CM.block();
        BasicBlock *handler = CM.block();
        BasicBlock *exit = CM.block();
        builder.createTryStartInst(body, handler);

        builder.setInsertionBlock(body);
        builder.createStoreStackInst(arg, slot);
        builder.createStoreFrameInst(scope, CM.bits(-2), var);
        builder.createCallInst(
            callee,
            builder.getLiteralUndefined(),
            builder.getLiteralUndefined(),
            {CM.fromUnsigned(builder.createLoadStackInst(slot))});
        builder.createStoreFrameInst(scope, CM.bits(3), var);
        builder.createTryEndInst(handler, exit);

        builder.setInsertionBlock(handler);
        builder.createCatchInst();
        CM.use(CM.fromSigned(builder.createLoadStackInst(slot)));
        CM.ret(CM.fromUnsigned(builder.createLoadFrameInst(scope, var)));
        builder.setInsertionBlock(exit);
        CM.ret(CM.fromUnsigned(builder.createLoadFrameInst(scope, var)));
      },
      {
          {"(() => { var x; return [tryCall(y => { x = y; }, -5), x]; })()",
           "3,4294967291"},
          {"[tryCall(y => { throw y; }, -5), used]", "4294967294,-5"},
          {"[tryCall(y => { throw y; }, 'a'), used]", "4294967294,a"},
      });
}

/// Raw integers live across a yield in a variable of the function, in a stack
/// location, and as the result of an operation. Generators are lowered before
/// raw integers are, except without optimization.
TEST_F(LowerBits32Test, Generators) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        CM.startGenerator("generator");
        CreateScopeInst *scope = CM.createScope();
        auto *var = CM.var(scope, CM.either(CM.bits32, CM.string));
        Value *raw = CM.raw(CM.number);
        Value *sum = CM.binary(ValueKind::BAddInstKind, raw, CM.bits(1));
        auto *slot = builder.createAllocStackInst("s", CM.bits32);
        builder.createStoreStackInst(raw, slot);
        builder.createStoreFrameInst(scope, raw, var);
        for (int i = 0; i < 2; ++i) {
          CM.yield(CM.fromUnsigned(builder.createLoadFrameInst(scope, var)));
          builder.createStoreStackInst(
              CM.binary(
                  ValueKind::BMulInstKind,
                  builder.createLoadStackInst(slot),
                  sum),
              slot);
          builder.createStoreFrameInst(
              scope, builder.getLiteralString("a"), var);
        }
        CM.endGenerator(CM.fromSigned(builder.createLoadStackInst(slot)));
      },
      {
          {"(() => { var g = generator(-7), res = []; "
           "for (var i = 0; i < 4; ++i) res.push(g.next().value); "
           "return res; })()",
           "4294967289,a,-252,"},
      });
}

/// The result of a comparison can be a value, the condition of branches, or
/// both. In a generator, a condition can become a value: it lives in a variable
/// if there is a yield before the branch.
TEST_F(LowerBits32OperationsTest, CompareInBranchesAndValues) {
  /// End the current block with a branch, and start the block at the end of the
  /// function. Bytecode has the block for false directly after the branch.
  /// \return \p ifTrue or \p ifFalse, depending on \p condition.
  auto branch =
      [](CallableModule &CM, Value *condition, Value *ifTrue, Value *ifFalse) {
        BasicBlock *trueDest = CM.block();
        BasicBlock *falseDest = CM.block();
        CM.builder.createCondBranchInst(condition, trueDest, falseDest);
        CM.builder.setInsertionBlock(trueDest);
        CM.ret(ifTrue);
        CM.builder.setInsertionBlock(falseDest);
        return ifFalse;
      };
  /// The same, but the block for true comes first, and the one for false after
  /// it. So the jump is taken if the condition is false.
  auto invertedBranch = [](CallableModule &CM,
                           Value *condition,
                           Value *ifTrue,
                           Value *ifFalse) -> Value * {
    BasicBlock *entry = CM.builder.getInsertionBlock();
    BasicBlock *trueDest = CM.block();
    BasicBlock *exit = CM.block();
    CM.builder.createCondBranchInst(condition, trueDest, exit);
    CM.builder.setInsertionBlock(trueDest);
    CM.use(ifTrue);
    CM.builder.createBranchInst(exit);
    CM.builder.setInsertionBlock(exit);
    return CM.builder.createPhiInst({ifTrue, ifFalse}, {trueDest, entry});
  };
  std::vector<TestOperation> operations;
  std::vector<std::pair<std::string, std::string>> generators;
  for (ValueKind kind : compareKinds()) {
    auto result = [kind](uint32_t left, uint32_t right) {
      return evalBitsCompare(kind, left, right);
    };
    for (bool inverted : {false, true}) {
      operations.push_back(
          {nameOf(kind) + (inverted ? "InvertedBranch" : "Branch"),
           false,
           [=](CallableModule &CM, Value *left, Value *right) {
             Value *condition = CM.compare(kind, left, right);
             Value *one = CM.builder.getLiteralNumber(1);
             Value *two = CM.builder.getLiteralNumber(2);
             return inverted ? invertedBranch(CM, condition, one, two)
                             : branch(CM, condition, one, two);
           },
           [=](uint32_t left, uint32_t right) {
             return result(left, right) ? "1" : "2";
           }});
    }
    operations.push_back(
        {nameOf(kind) + "TwoBranches",
         false,
         [=](CallableModule &CM, Value *left, Value *right) {
           Value *condition = CM.compare(kind, left, right);
           Value *one = CM.builder.getLiteralNumber(1);
           Value *two = CM.builder.getLiteralNumber(2);
           // If only the second branch is wrong, the result is 3.
           Value *first = invertedBranch(
               CM, condition, one, CM.builder.getLiteralNumber(3));
           return branch(CM, condition, first, two);
         },
         [=](uint32_t left, uint32_t right) {
           return result(left, right) ? "1" : "2";
         }});
    operations.push_back(
        {nameOf(kind) + "BranchAndValue",
         false,
         [=](CallableModule &CM, Value *left, Value *right) {
           Value *condition = CM.compare(kind, left, right);
           return branch(
               CM, condition, condition, CM.builder.getLiteralNumber(2));
         },
         [=](uint32_t left, uint32_t right) {
           return result(left, right) ? "true" : "2";
         }});
    std::string expected;
    for (uint32_t value : kIntegers)
      expected += std::string(",") + (result(value, 5) ? "1" : "2");
    generators.emplace_back(
        "integers.map(x => { var g = generator" + nameOf(kind) +
            "(x); g.next(); return g.next().value; })",
        expected.substr(1));
  }
  check(operations);

  expectResults(
      [&](CallableModule &CM) {
        for (ValueKind kind : compareKinds()) {
          CM.startGenerator("generator" + nameOf(kind));
          Value *condition = CM.compare(kind, CM.raw(CM.number), CM.bits(5));
          CM.yield(CM.builder.getLiteralNull());
          CM.endGenerator(branch(
              CM,
              condition,
              CM.builder.getLiteralNumber(1),
              CM.builder.getLiteralNumber(2)));
        }
      },
      generators);
}

/// More raw integers are live than an instruction can name registers.
TEST_F(LowerBits32Test, ManyRegisters) {
  expectResults(
      [](CallableModule &CM) {
        CM.start("sums");
        Value *raw = CM.raw(CM.number);
        std::vector<Value *> values;
        for (uint32_t i = 0; i < 300; ++i)
          values.push_back(CM.binary(ValueKind::BMulInstKind, raw, CM.bits(i)));
        // The first sum needs the first values first, and the second one needs
        // them last, so all are live in between.
        auto add = [&CM](Value *sum, Value *value) {
          return CM.binary(
              ValueKind::BAddInstKind,
              CM.binary(ValueKind::BMulInstKind, sum, CM.bits(3)),
              value);
        };
        Value *sum = CM.bits(0);
        for (Value *value : values)
          sum = add(sum, value);
        for (Value *value : llvh::reverse(values))
          sum = add(sum, value);
        CM.ret(CM.fromUnsigned(sum));
      },
      {{"[1, -1, 0x12345678].map(x => { var sum = 0; "
        "for (var i = 0; i < 300; ++i) "
        "sum = Math.imul(sum, 3) + Math.imul(x, i) | 0; "
        "for (var i = 300; i-- > 0;) "
        "sum = Math.imul(sum, 3) + Math.imul(x, i) | 0; "
        "return sum >>> 0 === sums(x); })",
        "true,true,true"}});
  EXPECT_GT(maxFrameSize_, 300u);
}

/// LowerGeneratorFunction needs the block that starts a try before the blocks
/// in the try, also if the conversion of a union splits the first one.
TEST_F(LowerBits32Test, GeneratorWithTry) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        CM.startGenerator("generator");
        Value *callee = CM.param(CM.any);
        CM.use(CM.fromUnsigned(CM.raw(CM.either(CM.number, CM.string))));
        BasicBlock *outerBody = CM.block();
        BasicBlock *outerHandler = CM.block();
        BasicBlock *innerBody = CM.block();
        BasicBlock *innerHandler = CM.block();
        BasicBlock *afterInner = CM.block();
        BasicBlock *exit = CM.block();
        builder.createTryStartInst(outerBody, outerHandler);
        builder.setInsertionBlock(outerBody);
        builder.createTryStartInst(innerBody, innerHandler);
        builder.setInsertionBlock(innerBody);
        builder.createTryEndInst(innerHandler, afterInner);
        builder.setInsertionBlock(innerHandler);
        builder.createCatchInst();
        builder.createBranchInst(afterInner);
        builder.setInsertionBlock(afterInner);
        builder.createCallInst(
            callee,
            builder.getLiteralUndefined(),
            builder.getLiteralUndefined(),
            {});
        builder.createTryEndInst(outerHandler, exit);
        builder.setInsertionBlock(outerHandler);
        CM.ret(builder.createCatchInst());
        builder.setInsertionBlock(exit);
        CM.endGenerator(builder.getLiteralString("no exception"));
      },
      {
          {"[generator(() => { throw 'E'; }, -1).next().value, used]",
           "E,4294967295"},
          {"[generator(() => {}, 'a').next().value, used]", "no exception,a"},
      });
}

/// A block that is never reached can use values that it does not see, and be
/// the predecessor of one that is reached.
TEST_F(LowerBits32Test, UnreachableBlock) {
  CallableModule CM;
  IRBuilder &builder = CM.builder;
  CM.start("test");
  Value *a = CM.raw(CM.either(CM.number, CM.string));
  BasicBlock *entry = builder.getInsertionBlock();
  BasicBlock *exit = CM.block();
  builder.createBranchInst(exit);
  BasicBlock *dead = CM.block();
  BasicBlock *deadLoop = CM.block();
  builder.setInsertionBlock(deadLoop);
  auto *sum = CM.binary(ValueKind::BAddInstKind, CM.bits(1), CM.bits(2));
  auto *deadUnion = CM.fromUnsigned(CM.raw(CM.either(CM.number, CM.null)));
  builder.createBranchInst(dead);
  builder.setInsertionBlock(dead);
  auto *product = CM.binary(ValueKind::BMulInstKind, sum, sum);
  CM.use(deadUnion);
  builder.createCondBranchInst(
      CM.compare(ValueKind::BEqInstKind, product, sum), deadLoop, exit);
  builder.setInsertionBlock(exit);
  CM.ret(CM.fromUnsigned(builder.createPhiInst({a, product}, {entry, dead})));

  // The module is not valid before, because of the block.
  builder.setInsertionBlock(&*CM.M.getTopLevelFunction()->begin());
  CM.ret(builder.getLiteralUndefined());
  CM.lower();
}

/// Without raw integers, the pass does nothing. So it can run again on a
/// module that it has changed.
TEST_F(LowerBits32Test, SecondRun) {
  CallableModule CM;
  CM.start("test");
  Value *raw = CM.raw(CM.either(CM.number, CM.string));
  CM.ret(CM.fromUnsigned(raw));
  CM.finishModule();
  CM.lower();
  auto dump = [&CM]() {
    std::string text;
    llvh::raw_string_ostream os(text);
    CM.M.dump(os);
    return os.str();
  };
  const std::string text = dump();
  CM.lower();
  EXPECT_EQ(dump(), text);
}

/// Every operation becomes as few instructions as its operands allow.
TEST_F(LowerBits32Test, Instructions) {
  /// Builds the result of a function with two parameters.
  using BuildResult =
      llvh::function_ref<Value *(CallableModule & CM, Value * a, Value * b)>;
  /// Check the instructions for the result of \p build.
  auto check = [](int line, const char *expected, BuildResult build) {
    SCOPED_TRACE("line " + std::to_string(line));
    CallableModule CM;
    CM.start("test");
    // No conversion is needed for these.
    Value *a = CM.toBits(CM.param(CM.int32));
    Value *b = CM.toBits(CM.param(CM.int32));
    auto *user = CM.builder.createReturnInst(build(CM, a, b));
    CM.finishModule();
    CM.lower();
    EXPECT_EQ(CM.expr(user->getValue()), expected);
    for (BasicBlock &BB : *user->getFunction()) {
      for (Instruction &I : BB) {
        EXPECT_TRUE(I.hasUsers() || !llvh::isa<AsInt32Inst>(I))
            << "conversion that is not used";
      }
    }
  };
#define EXPECT_INSTRUCTIONS(EXPECTED, EXPR)                   \
  check(                                                      \
      __LINE__,                                               \
      EXPECTED,                                               \
      [](CallableModule &CM, Value *a, Value *b) -> Value * { \
        (void)b;                                              \
        return EXPR;                                          \
      })
#define EXPECT_BINARY(EXPECTED, KIND, RIGHT) \
  EXPECT_INSTRUCTIONS(                       \
      EXPECTED, CM.fromSigned(CM.binary(ValueKind::KIND, a, RIGHT)))
#define EXPECT_COMPARE(EXPECTED, KIND, RIGHT) \
  EXPECT_INSTRUCTIONS(EXPECTED, CM.compare(ValueKind::KIND, a, RIGHT))

  EXPECT_BINARY("AsInt32(FAdd(p0, p1):number):int32", BAddInstKind, b);
  EXPECT_BINARY("AsInt32(FSubtract(p0, p1):number):int32", BSubInstKind, b);
  EXPECT_BINARY("Imul(p0, p1):int32", BMulInstKind, b);
  EXPECT_BINARY("BinaryAnd(p0, p1):int32", BAndInstKind, b);
  EXPECT_BINARY("BinaryOr(p0, p1):int32", BOrInstKind, b);
  EXPECT_BINARY("BinaryXor(p0, -1):int32", BXorInstKind, CM.bits(-1));
  EXPECT_BINARY("BinaryLeftShift(p0, p1):int32", BShlInstKind, b);
  EXPECT_BINARY("BinaryRightShift(p0, 33):int32", SShrInstKind, CM.bits(33));
  EXPECT_BINARY(
      "AsInt32(BinaryUnsignedRightShift(p0, p1):uint32):int32",
      UShrInstKind,
      b);
  // The result is an int32 if at least one bit is shifted out.
  EXPECT_BINARY(
      "BinaryUnsignedRightShift(p0, 1):uint31", UShrInstKind, CM.bits(1));
  EXPECT_BINARY(
      "BinaryUnsignedRightShift(p0, -1):uint31", UShrInstKind, CM.bits(-1));
  EXPECT_BINARY(
      "AsInt32(BinaryUnsignedRightShift(p0, 32):uint32):int32",
      UShrInstKind,
      CM.bits(32));
  // The divisor is unsigned. The result is an int32 if it is at most 2^31.
  EXPECT_BINARY(
      "AsInt32(FModulo(AsUint32(p0):uint32, 4294967295):uint32):int32",
      UModInstKind,
      CM.bits(-1));
  EXPECT_BINARY(
      "FModulo(AsUint32(p0):uint32, 2147483648):uint31",
      UModInstKind,
      CM.bits(0x80000000));

  EXPECT_COMPARE("FEqual(p0, p1):boolean", BEqInstKind, b);
  EXPECT_COMPARE("FNotEqual(p0, -1):boolean", BNeqInstKind, CM.bits(-1));
  EXPECT_COMPARE("FLessThan(p0, p1):boolean", SLessInstKind, b);
  EXPECT_COMPARE(
      "FLessThanOrEqual(p0, -1):boolean", SLessEqInstKind, CM.bits(-1));
  EXPECT_COMPARE(
      "FLessThan(AsUint32(p0):uint32, AsUint32(p1):uint32):boolean",
      ULessInstKind,
      b);
  EXPECT_COMPARE(
      "FLessThanOrEqual(AsUint32(p0):uint32, 4294967295):boolean",
      ULessEqInstKind,
      CM.bits(-1));

  // The highest bit of the result is 0 if it is 0 in one of the operands.
  EXPECT_BINARY("BinaryAnd(p0, 255):uint31", BAndInstKind, CM.bits(255));
  EXPECT_BINARY("BinaryAnd(p0, -255):int32", BAndInstKind, CM.bits(-255));

  // A conversion of a number that needs none is the number, and its result
  // has a type that shows that.
  EXPECT_INSTRUCTIONS("p0", CM.fromSigned(a));
  EXPECT_INSTRUCTIONS("AsUint32(p0):uint32", CM.fromUnsigned(a));
  EXPECT_INSTRUCTIONS(
      "BinaryUnsignedRightShift(p0, 7):uint31",
      CM.fromUnsigned(CM.binary(ValueKind::UShrInstKind, a, CM.bits(7))));
  EXPECT_INSTRUCTIONS("AsInt32(p2):int32", CM.fromSigned(CM.raw(CM.uint32)));
  EXPECT_INSTRUCTIONS(
      "BinaryAnd(7, p0):uint31",
      CM.fromUnsigned(CM.binary(ValueKind::BAndInstKind, CM.bits(7), a)));
  EXPECT_INSTRUCTIONS(
      "4294967295",
      CM.convert(ValueKind::UBitsToNumberInstKind, CM.bits(-1), CM.uint32));

  // Only the last one of two conversions matters.
  EXPECT_INSTRUCTIONS(
      "BinaryUnsignedRightShift(p0, p1):uint32",
      CM.fromUnsigned(CM.binary(ValueKind::UShrInstKind, a, b)));
  EXPECT_INSTRUCTIONS(
      "AsUint32(FAdd(p0, p1):number):uint32",
      CM.fromUnsigned(CM.binary(ValueKind::BAddInstKind, a, b)));
  EXPECT_INSTRUCTIONS(
      "p2",
      CM.fromSigned(
          CM.toBits(CM.builder.createAsUint32Inst(CM.param(CM.int32)))));
  // The first one is needed for an object.
  EXPECT_INSTRUCTIONS(
      "AsInt32(AsUint32(p2):uint32):int32",
      CM.fromSigned(
          CM.toBits(CM.builder.createAsUint32Inst(CM.param(CM.any)))));

  // A conversion of a union knows the types of both parts.
  EXPECT_INSTRUCTIONS(
      "Phi(AsInt32(UnionNarrowTrusted(p2):number):int32, "
      "UnionNarrowTrusted(p2):string):string|int32",
      CM.fromSigned(CM.raw(CM.either(CM.number, CM.string))));

  // It does nothing if every number in the union is in the range already.
  EXPECT_INSTRUCTIONS(
      "p2",
      CM.convert(
          ValueKind::SBitsToNumberInstKind,
          CM.raw(CM.either(CM.int32, CM.null)),
          CM.either(CM.int32, CM.null)));
  EXPECT_INSTRUCTIONS(
      "Phi(AsUint32(UnionNarrowTrusted(p2):int32):uint32, "
      "UnionNarrowTrusted(p2):null):null|uint32",
      CM.fromUnsigned(CM.raw(CM.either(CM.int32, CM.null))));

  // A cast tests for a number, but its result is an int32.
  EXPECT_INSTRUCTIONS(
      "CheckedTypeCast(p0, number):int32",
      CM.fromSigned(CM.builder.createCheckedTypeCastInst(a, CM.bits32)));
#undef EXPECT_COMPARE
#undef EXPECT_BINARY
#undef EXPECT_INSTRUCTIONS
}

/// Bytecode has instructions for most operations on raw integers. The others
/// become operations on numbers.
TEST_F(LowerBits32Test, Legalize) {
  /// Check the instructions for the result of \p build, which gets two raw
  /// integers from `p0` and `p1`.
  auto check =
      [](const std::string &expected,
         llvh::function_ref<Value *(CallableModule & CM, Value * a, Value * b)>
             build) {
        CallableModule CM;
        CM.start("test");
        Value *a = CM.raw(CM.number);
        Value *b = CM.raw(CM.number);
        auto *user = CM.builder.createReturnInst(build(CM, a, b));
        CM.finishModule();
        CM.legalize();
        EXPECT_EQ(CM.expr(user->getValue()), expected);
      };
  const std::string a = "NumberToBits(p0):bits32";
  const std::string b = "NumberToBits(p1):bits32";
  const std::string signedA = "SBitsToNumber(" + a + "):int32";
  const std::string signedB = "SBitsToNumber(" + b + "):int32";
  const std::string unsignedA = "UBitsToNumber(" + a + "):uint32";
  const std::string unsignedB = "UBitsToNumber(" + b + "):uint32";

  check(signedA, [](CallableModule &CM, Value *a, Value *) {
    return CM.fromSigned(a);
  });
  for (ValueKind kind : binaryKinds()) {
    if (kind == ValueKind::UModInstKind)
      continue;
    const std::string name = nameOf(kind);
    check(
        "UBitsToNumber(" + name.substr(0, name.size() - strlen("Inst")) + "(" +
            a + ", -1:bits32):bits32):uint32",
        [kind](CallableModule &CM, Value *a, Value *) {
          return CM.fromUnsigned(CM.binary(kind, a, CM.bits(-1)));
        });
  }
  // The remainder is a number first. If it is used as one, that is all.
  const std::string mod = "FModulo(" + unsignedA + ", 4294967295):uint32";
  check(mod, [](CallableModule &CM, Value *a, Value *) {
    return CM.fromUnsigned(CM.binary(ValueKind::UModInstKind, a, CM.bits(-1)));
  });
  check(
      "SBitsToNumber(NumberToBits(" + mod + "):bits32):int32",
      [](CallableModule &CM, Value *a, Value *) {
        return CM.fromSigned(
            CM.binary(ValueKind::UModInstKind, a, CM.bits(-1)));
      });

  // A comparison whose result is a value.
  const std::pair<ValueKind, std::string> comparisons[] = {
      {ValueKind::BEqInstKind, "FEqual(" + signedA + ", " + signedB},
      {ValueKind::BNeqInstKind, "FNotEqual(" + signedA + ", " + signedB},
      {ValueKind::SLessInstKind, "FLessThan(" + signedA + ", " + signedB},
      {ValueKind::SLessEqInstKind,
       "FLessThanOrEqual(" + signedA + ", " + signedB},
      {ValueKind::ULessInstKind, "FLessThan(" + unsignedA + ", " + unsignedB},
      {ValueKind::ULessEqInstKind,
       "FLessThanOrEqual(" + unsignedA + ", " + unsignedB}};
  ASSERT_EQ(llvh::array_lengthof(comparisons), compareKinds().size());
  for (auto &entry : comparisons) {
    check(
        entry.second + "):boolean",
        [&entry](CallableModule &CM, Value *a, Value *b) {
          return CM.compare(entry.first, a, b);
        });
  }

  // The conversion of a union only converts the numbers in it.
  const std::string rawUnion =
      "Phi(NumberToBits(UnionNarrowTrusted(p2):number):bits32, "
      "UnionNarrowTrusted(p2):string):string|bits32";
  check(
      "Phi(UBitsToNumber(UnionNarrowTrusted(" + rawUnion +
          "):bits32):uint32, UnionNarrowTrusted(" + rawUnion +
          "):string):string|uint32",
      [](CallableModule &CM, Value *, Value *) {
        return CM.fromUnsigned(CM.raw(CM.either(CM.number, CM.string)));
      });

  // There can be nothing to convert, in code that is never reached.
  check("p2", [](CallableModule &CM, Value *, Value *) {
    return CM.convert(
        ValueKind::SBitsToNumberInstKind, CM.param(CM.string), CM.string);
  });
  check("p2", [](CallableModule &CM, Value *, Value *) {
    return CM.convert(
        ValueKind::NumberToBitsInstKind, CM.param(CM.string), CM.string);
  });
}

/// A function with `p2 ? x : y`, where `x` and `y` are raw integers. Only `x`
/// has a block of its own.
class Selection : public CallableModule {
 public:
  /// A raw integer that is known as the number `p0`, and one that is not.
  Value *known;
  Value *unknown;
  BasicBlock *entry;
  BasicBlock *ifTrue;
  /// The block of the phi, where instructions are inserted now.
  BasicBlock *exit;
  /// Whether the pass says that it changed something.
  bool changed = false;

  Selection() {
    start("test");
    known = toBits(param(int32));
    unknown = binary(ValueKind::BMulInstKind, known, raw(number));
    entry = builder.getInsertionBlock();
    ifTrue = block();
    exit = block();
    builder.createCondBranchInst(param(Type::createBoolean()), ifTrue, exit);
    builder.setInsertionBlock(ifTrue);
    use(builder.getLiteralNull());
    builder.createBranchInst(exit);
    builder.setInsertionBlock(exit);
  }

  /// \return the phi of \p x and \p y.
  PhiInst *phi(Value *x, Value *y) {
    return builder.createPhiInst({x, y}, {ifTrue, entry});
  }

  /// End the function with the result \p value, and run the pass.
  /// \return the new result, as expr() prints it.
  std::string legalized(Value *value) {
    auto *user = builder.createReturnInst(value);
    Function *test = F;
    finishModule();
    std::unique_ptr<Pass> pass{hbc::createLegalizeBits32()};
    changed = llvh::cast<FunctionPass>(pass.get())->runOnFunction(test);
    // It has nothing left to do, and the module is valid.
    EXPECT_FALSE(llvh::cast<FunctionPass>(pass.get())->runOnFunction(test));
    legalize();
    return expr(user->getValue());
  }
};

/// A phi of raw integers that is only needed as a number is a phi of numbers,
/// if that removes a conversion and adds at most one.
TEST_F(LowerBits32Test, LegalizePhis) {
  const std::string converted =
      "SBitsToNumber(BMul(NumberToBits(p0):bits32, "
      "NumberToBits(p1):bits32):bits32):int32";
  {
    Selection S;
    EXPECT_EQ(
        S.legalized(S.fromSigned(S.phi(S.unknown, S.known))),
        "Phi(" + converted + ", p0):int32");
    EXPECT_TRUE(S.changed);
  }
  {
    Selection S;
    EXPECT_EQ(
        S.legalized(S.fromSigned(S.phi(S.unknown, S.bits(-1)))),
        "Phi(" + converted + ", -1):int32");
  }
  {
    Selection S;
    EXPECT_EQ(
        S.legalized(S.fromUnsigned(S.phi(S.bits(3), S.bits(-1)))),
        "Phi(3, 4294967295):uint32");
  }
  {
    Selection S;
    S.builder.setInsertionPoint(S.entry->getTerminator());
    Value *number = S.param(S.uint32);
    Value *raw = S.toBits(number);
    S.builder.setInsertionBlock(S.exit);
    EXPECT_EQ(
        S.legalized(S.fromUnsigned(S.phi(S.unknown, raw))),
        "Phi(UBitsToNumber(BMul(NumberToBits(p0):bits32, "
        "NumberToBits(p1):bits32):bits32):uint32, p3):uint32");
  }
  {
    // The number is only needed for the condition of the branch.
    Selection S;
    PhiInst *phi = S.phi(S.unknown, S.known);
    auto *condition = S.builder.createFCompareInst(
        ValueKind::FLessThanInstKind,
        S.fromSigned(phi),
        S.builder.getLiteralNumber(0.5));
    BasicBlock *next = S.block();
    BasicBlock *end = S.block();
    auto *branch = S.builder.createCondBranchInst(condition, next, end);
    S.builder.setInsertionBlock(next);
    S.ret(S.builder.getLiteralNull());
    S.builder.setInsertionBlock(end);
    S.legalized(S.builder.getLiteralNull());
    EXPECT_EQ(
        S.expr(branch->getCondition()),
        "FLessThan(Phi(" + converted + ", p0):int32, 0.5):boolean");
  }
  {
    // Both conversions are replaced.
    Selection S;
    PhiInst *phi = S.phi(S.unknown, S.known);
    S.use(S.fromSigned(phi));
    EXPECT_EQ(
        S.legalized(S.fromSigned(phi)), "Phi(" + converted + ", p0):int32");
  }
  {
    // A conversion that comes before the branch is used again.
    Selection S;
    S.builder.setInsertionPoint(S.entry->getTerminator());
    Value *number = S.fromSigned(S.unknown);
    S.use(number);
    S.builder.setInsertionBlock(S.exit);
    PhiInst *phi = S.phi(S.bits(1), S.unknown);
    Value *result = S.fromSigned(phi);
    auto *user = S.use(result);
    S.legalized(result);
    auto *newPhi = llvh::dyn_cast<PhiInst>(
        user->getOperand(StorePropertyInst::StoredValueIdx));
    ASSERT_TRUE(newPhi);
    EXPECT_EQ(newPhi->getEntry(1).first, number);
  }
  {
    // The phi before it is only converted now, too.
    Selection S;
    PhiInst *first = S.phi(S.known, S.bits(1));
    BasicBlock *last = S.block();
    BasicBlock *other = S.block();
    S.builder.createCondBranchInst(
        S.param(Type::createBoolean()), other, S.block());
    BasicBlock *next =
        llvh::cast<CondBranchInst>(S.exit->getTerminator())->getFalseDest();
    S.builder.setInsertionBlock(next);
    S.use(S.builder.getLiteralNull());
    S.builder.createBranchInst(last);
    S.builder.setInsertionBlock(other);
    S.builder.createBranchInst(last);
    S.builder.setInsertionBlock(last);
    PhiInst *second =
        S.builder.createPhiInst({first, S.bits(2)}, {next, other});
    // The conversion of the first phi is in another block, so that one stays.
    EXPECT_EQ(
        S.legalized(S.fromSigned(second)),
        "Phi(SBitsToNumber(Phi(NumberToBits(p0):bits32, 1:bits32):bits32)"
        ":int32, 2):int32");
  }
  {
    Selection S;
    PhiInst *first = S.phi(S.known, S.bits(1));
    BasicBlock *last = S.block();
    S.builder.createBranchInst(last);
    S.builder.setInsertionBlock(last);
    BasicBlock *loop = S.block();
    PhiInst *second =
        S.builder.createPhiInst({first, S.bits(2)}, {S.exit, loop});
    Value *number = S.fromSigned(second);
    auto *user = S.use(number);
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), loop, end);
    S.builder.setInsertionBlock(loop);
    S.builder.createBranchInst(last);
    S.builder.setInsertionBlock(end);
    S.legalized(S.builder.getLiteralNull());
    EXPECT_EQ(
        S.expr(user->getOperand(StorePropertyInst::StoredValueIdx)),
        "Phi(Phi(p0, 1):int32, 2):int32");
  }
  {
    // The conversion can have a narrower type, on which a store relies.
    Selection S;
    PhiInst *phi = S.phi(S.known, S.bits(1));
    Value *result = S.convert(ValueKind::SBitsToNumberInstKind, phi, S.uint31);
    auto *slot = S.builder.createAllocStackInst("s", S.uint31);
    S.builder.createStoreStackInst(result, slot);
    EXPECT_EQ(
        S.legalized(result), "UnionNarrowTrusted(Phi(p0, 1):int32):uint31");
  }

  /// Check that the phi which \p build returns stays raw.
  auto expectRaw = [](int line,
                      llvh::function_ref<PhiInst *(Selection &)> build) {
    SCOPED_TRACE("line " + std::to_string(line));
    Selection S;
    PhiInst *phi = build(S);
    S.legalized(S.builder.getLiteralNull());
    EXPECT_FALSE(S.changed);
    // If the phi was replaced, it does not exist any more.
    std::vector<Instruction *> phis;
    for (BasicBlock &BB : *S.F) {
      for (Instruction &I : BB) {
        if (llvh::isa<PhiInst>(&I) && I.getType().isBits32Type())
          phis.push_back(&I);
      }
    }
    EXPECT_EQ(phis, std::vector<Instruction *>{phi});
  };
  // Nothing is known.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.unknown);
    S.use(S.fromSigned(phi));
    return phi;
  });
  // The conversion would be done before the branch, for both ways.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.known, S.unknown);
    S.use(S.fromSigned(phi));
    return phi;
  });
  // `p0` is negative, so it is not the unsigned number.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.known);
    S.use(S.fromUnsigned(phi));
    return phi;
  });
  // It is needed as a raw integer.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.known);
    S.use(S.fromSigned(phi));
    S.use(S.fromSigned(S.binary(ValueKind::BAddInstKind, phi, S.bits(1))));
    return phi;
  });
  // It is needed as two different numbers.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.bits(1), S.bits(2));
    S.use(S.fromSigned(phi));
    S.use(S.fromUnsigned(phi));
    return phi;
  });
  // The conversion is in a block that need not be reached.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.known);
    BasicBlock *next = S.block();
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), next, end);
    S.builder.setInsertionBlock(next);
    S.use(S.fromSigned(phi));
    S.builder.createBranchInst(end);
    S.builder.setInsertionBlock(end);
    return phi;
  });
  // The conversion that is there makes the other number.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.bits(1), S.unknown);
    S.use(S.fromSigned(phi));
    S.builder.setInsertionPoint(S.entry->getTerminator());
    S.use(S.fromUnsigned(S.unknown));
    S.builder.setInsertionBlock(S.exit);
    return phi;
  });
  // Another block needs the number, so CodeMotion can move the conversion
  // there.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.known);
    Value *number = S.fromSigned(phi);
    BasicBlock *next = S.block();
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), next, end);
    S.builder.setInsertionBlock(next);
    S.use(number);
    S.builder.createBranchInst(end);
    S.builder.setInsertionBlock(end);
    return phi;
  });
  // The same with a number that is computed from it, which can move too.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.known);
    Value *third = S.builder.createFBinaryMathInst(
        ValueKind::FDivideInstKind,
        S.fromSigned(phi),
        S.builder.getLiteralNumber(3));
    BasicBlock *next = S.block();
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), next, end);
    S.builder.setInsertionBlock(next);
    S.use(third);
    S.builder.createBranchInst(end);
    S.builder.setInsertionBlock(end);
    return phi;
  });
  // The same with more paths to the last one than can be followed.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.unknown, S.known);
    Value *product = S.fromSigned(phi);
    for (unsigned i = 0; i < 64; ++i) {
      product = S.builder.createFBinaryMathInst(
          ValueKind::FMultiplyInstKind, product, product);
    }
    BasicBlock *next = S.block();
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), next, end);
    S.builder.setInsertionBlock(next);
    S.use(product);
    S.builder.createBranchInst(end);
    S.builder.setInsertionBlock(end);
    return phi;
  });
  // The conversion that is there is only needed on another path.
  expectRaw(__LINE__, [](Selection &S) {
    S.builder.setInsertionPoint(S.entry->getTerminator());
    Value *number = S.fromSigned(S.unknown);
    S.builder.setInsertionBlock(S.exit);
    PhiInst *phi = S.phi(S.bits(1), S.unknown);
    S.use(S.fromSigned(phi));
    BasicBlock *next = S.block();
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), next, end);
    S.builder.setInsertionBlock(next);
    S.use(number);
    S.builder.createBranchInst(end);
    S.builder.setInsertionBlock(end);
    return phi;
  });
  // The same with a loop, and the number is only needed after it.
  expectRaw(__LINE__, [](Selection &S) {
    BasicBlock *header = S.block();
    BasicBlock *latch = S.block();
    BasicBlock *end = S.block();
    S.builder.createBranchInst(header);
    S.builder.setInsertionBlock(header);
    PhiInst *phi = S.builder.createPhiInst();
    phi->setType(S.bits32);
    Value *number = S.fromSigned(phi);
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), latch, end);
    S.builder.setInsertionBlock(latch);
    Value *next = S.binary(ValueKind::BAddInstKind, S.unknown, S.raw(S.number));
    S.builder.createBranchInst(header);
    phi->addEntry(S.bits(0), S.exit);
    phi->addEntry(next, latch);
    S.builder.setInsertionBlock(end);
    S.use(number);
    return phi;
  });
  // The same if only another phi in the same block needs it, in the next
  // iteration.
  expectRaw(__LINE__, [](Selection &S) {
    BasicBlock *header = S.block();
    BasicBlock *latch = S.block();
    BasicBlock *end = S.block();
    S.builder.createBranchInst(header);
    S.builder.setInsertionBlock(header);
    PhiInst *phi = S.builder.createPhiInst();
    phi->setType(S.bits32);
    PhiInst *previous = S.builder.createPhiInst();
    previous->setType(S.int32);
    Value *number = S.fromSigned(phi);
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), latch, end);
    S.builder.setInsertionBlock(latch);
    Value *next = S.binary(ValueKind::BAddInstKind, S.unknown, S.raw(S.number));
    S.builder.createBranchInst(header);
    phi->addEntry(S.bits(0), S.exit);
    phi->addEntry(next, latch);
    previous->addEntry(S.builder.getLiteralNumber(0), S.exit);
    previous->addEntry(number, latch);
    S.builder.setInsertionBlock(end);
    S.use(previous);
    return phi;
  });
  // Nothing uses it.
  expectRaw(__LINE__, [](Selection &S) { return S.phi(S.unknown, S.known); });
  // It has only one input, so nothing would be saved.
  expectRaw(__LINE__, [](Selection &S) {
    BasicBlock *next = S.block();
    BasicBlock *before = S.builder.getInsertionBlock();
    S.builder.createBranchInst(next);
    S.builder.setInsertionBlock(next);
    PhiInst *phi = S.builder.createPhiInst({S.unknown}, {before});
    S.use(S.fromSigned(phi));
    return phi;
  });
  // The other conversion is not done on the way here.
  expectRaw(__LINE__, [](Selection &S) {
    PhiInst *phi = S.phi(S.bits(1), S.unknown);
    S.use(S.fromSigned(phi));
    S.builder.setInsertionPoint(S.ifTrue->getTerminator());
    S.use(S.fromSigned(S.unknown));
    S.builder.setInsertionBlock(S.exit);
    return phi;
  });
  // Two conversions would be needed for the one that is there.
  expectRaw(__LINE__, [](Selection &S) {
    BasicBlock *next = S.block();
    BasicBlock *left = S.block();
    BasicBlock *right = S.block();
    BasicBlock *end = S.block();
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), end, next);
    S.builder.setInsertionBlock(next);
    S.builder.createCondBranchInst(S.param(Type::createBoolean()), left, right);
    for (BasicBlock *BB : {left, right}) {
      S.builder.setInsertionBlock(BB);
      S.builder.createBranchInst(end);
    }
    S.builder.setInsertionBlock(end);
    PhiInst *phi = S.builder.createPhiInst(
        {S.known, S.unknown, S.unknown}, {S.exit, left, right});
    S.use(S.fromSigned(phi));
    return phi;
  });
}

/// The same with values that show which conversion is done.
TEST_F(LowerBits32Test, PhisOfNumbers) {
  expectResults(
      [](CallableModule &CM) {
        IRBuilder &builder = CM.builder;
        for (bool isSigned : {false, true}) {
          CM.start(isSigned ? "signed" : "unsigned");
          Value *number = CM.param(isSigned ? CM.int32 : CM.uint32);
          Value *raw = CM.toBits(number);
          BasicBlock *entry = builder.getInsertionBlock();
          BasicBlock *next = CM.block();
          BasicBlock *exit = CM.block();
          builder.createCondBranchInst(
              CM.compare(
                  isSigned ? ValueKind::SLessInstKind
                           : ValueKind::ULessInstKind,
                  raw,
                  CM.bits(2)),
              exit,
              next);
          builder.setInsertionBlock(next);
          Value *product =
              CM.binary(ValueKind::BMulInstKind, raw, CM.bits(0x40000001));
          builder.createBranchInst(exit);
          builder.setInsertionBlock(exit);
          PhiInst *phi = builder.createPhiInst({raw, product}, {entry, next});
          CM.ret(isSigned ? CM.fromSigned(phi) : CM.fromUnsigned(phi));
        }
      },
      {{"[0, 1, 2, 3, -1, -(2 ** 31), 2 ** 31 - 1].map(signed)",
        "0,1,-2147483646,-1073741821,-1,-2147483648,1073741823"},
       {"[0, 1, 2, 3, 2 ** 31, 2 ** 32 - 1].map(unsigned)",
        "0,1,2147483650,3221225475,2147483648,3221225471"}});
}

/// A branch keeps the comparison of raw integers, also if the result has other
/// users.
TEST_F(LowerBits32Test, LegalizeBranches) {
  CallableModule CM;
  IRBuilder &builder = CM.builder;
  CM.start("test");
  Value *raw = CM.raw(CM.number);
  Value *condition = CM.compare(ValueKind::SLessInstKind, raw, CM.bits(3));
  Value *onlyBranch = CM.compare(ValueKind::ULessInstKind, raw, CM.bits(4));
  BasicBlock *first = CM.block();
  BasicBlock *second = CM.block();
  auto *branch = builder.createCondBranchInst(condition, first, second);
  builder.setInsertionBlock(first);
  auto *user = CM.use(condition);
  CM.ret(condition);
  builder.setInsertionBlock(second);
  BasicBlock *third = CM.block();
  BasicBlock *fourth = CM.block();
  auto *secondBranch = builder.createCondBranchInst(onlyBranch, third, fourth);
  for (BasicBlock *BB : {third, fourth}) {
    builder.setInsertionBlock(BB);
    CM.ret(builder.getLiteralNull());
  }
  CM.finishModule();
  CM.legalize();
  EXPECT_EQ(branch->getCondition(), condition);
  EXPECT_TRUE(condition->hasOneUser());
  EXPECT_EQ(secondBranch->getCondition(), onlyBranch);
  const char *value =
      "FLessThan(SBitsToNumber(NumberToBits(p0):bits32):int32, 3):boolean";
  EXPECT_EQ(
      CM.expr(user->getOperand(StorePropertyInst::StoredValueIdx)), value);
  EXPECT_EQ(
      CM.expr(llvh::cast<ReturnInst>(first->getTerminator())->getValue()),
      value);
}

/// A branch on `x !== 0` tests the number itself, if it is the only user of the
/// comparison and comes directly after it.
TEST_F(LowerBits32Test, Branches) {
  /// Add a function that returns 1 or 2 for the destinations of a branch.
  /// \param addCondition adds the condition, for the raw integer from `p0`.
  /// \return the branch.
  auto build = [](CallableModule &CM,
                  const char *name,
                  llvh::function_ref<Value *(Value *)> addCondition) {
    IRBuilder &builder = CM.builder;
    CM.start(name);
    Value *number = CM.toBits(CM.param(CM.int32));
    BasicBlock *trueDest = CM.block();
    BasicBlock *falseDest = CM.block();
    auto *branch =
        builder.createCondBranchInst(addCondition(number), trueDest, falseDest);
    builder.setInsertionBlock(trueDest);
    CM.ret(builder.getLiteralNumber(1));
    builder.setInsertionBlock(falseDest);
    CM.ret(builder.getLiteralNumber(2));
    return branch;
  };
  const ValueKind neq = ValueKind::BNeqInstKind;

  expectResults(
      [&](CallableModule &CM) {
        build(CM, "isNotZero", [&](Value *number) {
          return CM.compare(neq, number, CM.bits(0));
        });
      },
      {{"[0, 1, -1, -(2 ** 31)].map(isNotZero)", "2,1,1,1"}});

  CallableModule CM;
  std::vector<std::pair<CondBranchInst *, const char *>> branches;
  auto expect = [&](const char *condition,
                    llvh::function_ref<Value *(Value *)> addCondition) {
    branches.emplace_back(build(CM, "test", addCondition), condition);
  };
  expect(
      "p0", [&](Value *number) { return CM.compare(neq, number, CM.bits(0)); });
  expect("FNotEqual(p0, 1):boolean", [&](Value *number) {
    return CM.compare(neq, number, CM.bits(1));
  });
  expect("FEqual(p0, 0):boolean", [&](Value *number) {
    return CM.compare(ValueKind::BEqInstKind, number, CM.bits(0));
  });
  // Another instruction comes before the branch.
  expect("FNotEqual(p0, 0):boolean", [&](Value *number) {
    Value *condition = CM.compare(neq, number, CM.bits(0));
    CM.use(CM.builder.getLiteralNull());
    return condition;
  });
  // The branch is not the only user.
  expect("FNotEqual(p0, 0):boolean", [&](Value *number) {
    Value *condition = CM.compare(neq, number, CM.bits(0));
    BasicBlock *exit = CM.block();
    BasicBlock *next = CM.block();
    CM.builder.createCondBranchInst(condition, exit, next);
    CM.builder.setInsertionBlock(exit);
    CM.ret(condition);
    CM.builder.setInsertionBlock(next);
    return condition;
  });
  // The next instruction is the only user, but no branch.
  CM.start("value");
  auto *user = CM.builder.createReturnInst(
      CM.compare(neq, CM.toBits(CM.param(CM.int32)), CM.bits(0)));
  CM.finishModule();
  CM.lower();
  for (auto &entry : branches)
    EXPECT_EQ(CM.expr(entry.first->getCondition()), entry.second);
  EXPECT_EQ(CM.expr(user->getValue()), "FNotEqual(p0, 0):boolean");
}

/// New instructions have the source location of the one that they replace.
TEST_F(LowerBits32Test, Locations) {
  /// Its characters are the locations.
  const char source[] = "0123456";
  const unsigned numLocations = 7;
  CallableModule CM;
  IRBuilder &builder = CM.builder;
  auto setLocation = [&](unsigned i) {
    builder.setLocation(SMLoc::getFromPointer(source + i));
  };
  CM.start("test");
  Function *F = CM.F;
  setLocation(0);
  Value *param = CM.param(CM.either(CM.number, CM.string));
  setLocation(1);
  Value *either = CM.toBits(param);
  setLocation(2);
  Value *back = CM.fromUnsigned(either);
  setLocation(3);
  Value *narrow = builder.createUnionNarrowTrustedInst(either, CM.bits32);
  setLocation(4);
  Value *sum = CM.binary(ValueKind::BAddInstKind, narrow, CM.bits(1));
  setLocation(5);
  Value *less = CM.compare(ValueKind::ULessInstKind, sum, narrow);
  setLocation(6);
  CM.use(back);
  CM.use(less);
  CM.ret(CM.fromSigned(sum));
  CM.finishModule();
  CM.lower();

  std::vector<std::string> names[numLocations];
  for (BasicBlock &BB : *F) {
    for (Instruction &I : BB) {
      ASSERT_TRUE(I.getLocation().isValid()) << I.getName().str();
      names[I.getLocation().getPointer() - source].push_back(
          I.getName().drop_back(strlen("Inst")).str());
    }
  }
  using Names = std::vector<std::string>;
  const Names expected[numLocations] = {
      {"LoadParam"},
      // A conversion of a union: a test, and one block for each result.
      {"AsInt32",
       "Branch",
       "Branch",
       "CondBranch",
       "Phi",
       "TypeOfIs",
       "UnionNarrowTrusted",
       "UnionNarrowTrusted"},
      {"AsUint32",
       "Branch",
       "Branch",
       "CondBranch",
       "Phi",
       "TypeOfIs",
       "UnionNarrowTrusted",
       "UnionNarrowTrusted"},
      {"UnionNarrowTrusted"},
      {"AsInt32", "FAdd"},
      {"AsUint32", "AsUint32", "FLessThan"},
      {"Return", "StorePropertyStrict", "StorePropertyStrict"}};
  for (unsigned i = 0; i < numLocations; ++i) {
    llvh::sort(names[i].begin(), names[i].end());
    EXPECT_EQ(names[i], expected[i]) << "location " << i;
  }
}

/// The type that a narrow was created with is changed too. Later passes infer
/// its type again from that.
TEST_F(LowerBits32Test, InferTypeOfNarrow) {
  CallableModule CM;
  CM.start("test");
  Instruction *raw = CM.raw(CM.either(CM.number, CM.undefined));
  // Its type can have become smaller since.
  auto *narrow = CM.builder.createUnionNarrowTrustedInst(
      raw, CM.either(CM.bits32, CM.either(CM.undefined, CM.string)));
  narrow->setType(CM.either(CM.bits32, CM.undefined));
  auto *user = CM.builder.createReturnInst(CM.fromSigned(narrow));
  CM.finishModule();
  CM.lower();
  const char *expected =
      "UnionNarrowTrusted(Phi(AsInt32(UnionNarrowTrusted(p0):number):int32, "
      "UnionNarrowTrusted(p0):undefined):undefined|int32):undefined|int32";
  EXPECT_EQ(CM.expr(user->getValue()), expected);
  CM.inferTypes();
  EXPECT_EQ(CM.expr(user->getValue()), expected);
}

} // namespace
