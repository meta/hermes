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
#include "hermes/Optimizer/PassManager/Pipeline.h"

#include "llvh/Support/Format.h"

#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace hermes;
using namespace hermes::vm;

namespace {

/// The optimization levels of the compiler.
enum class Level { O0, Og, O, O4 };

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
    for (auto mode :
         {VerificationMode::IR_VALID,
          VerificationMode::IR_OPTIMIZED,
          VerificationMode::IR_LOWERED}) {
      EXPECT_TRUE(verifyModule(M, &llvh::errs(), mode));
    }
  }

 private:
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
        runNoOptimizationPasses(CM.M);
        break;
      case Level::Og:
        runDebugOptimizationPasses(CM.M);
        break;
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
    for (Level level : {Level::O0, Level::Og, Level::O, Level::O4}) {
      SCOPED_TRACE("level " + std::to_string(static_cast<int>(level)));
      CallableModule CM;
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
      },
      {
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
