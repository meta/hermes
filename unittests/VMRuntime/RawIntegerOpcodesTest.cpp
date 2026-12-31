/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of the bytecode instructions for raw 32-bit integers, in the
/// interpreter and in the JIT. They run bytecode that is made by hand, and pass
/// raw integers as arguments and results, which the compiler never does. So
/// they can check all 64 bits of a result.

#include "VMRuntimeTestHelpers.h"

#include "hermes/BCGen/HBC/SimpleBytecodeBuilder.h"
#include "hermes/Support/Conversions.h"
#include "hermes/VM/BigIntPrimitive.h"
#include "hermes/VM/CodeBlock.h"
#include "hermes/VM/FastArray.h"
#include "hermes/VM/JIT/JIT.h"

#include "gtest/gtest.h"

#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace hermes::vm;
using namespace hermes::hbc;

namespace {

/// How to run a function.
struct Config {
  /// Whether to use the JIT.
  bool jit;
  /// The number of registers that are declared to hold only numbers, and only
  /// values that are no pointers. The JIT assigns machine registers to them.
  /// A raw integer can be in both.
  uint32_t numberRegs;
  uint32_t nonPtrRegs;
  /// Whether the tested instruction is in another basic block than those that
  /// load its operands, so that the JIT has them only in the frame and in the
  /// machine registers above.
  bool newBlock;

  /// \return a description for messages.
  std::string str() const {
    return std::string(jit ? "JIT" : "interpreter") + ", " +
        std::to_string(numberRegs) + " number and " +
        std::to_string(nonPtrRegs) + " non-pointer registers" +
        (newBlock ? ", new block" : "");
  }
};

/// Integers at the ends of the ranges and around the size of a shift.
const uint32_t kIntegers[] = {
    0,
    1,
    5,
    31,
    32,
    33,
    0x12345678,
    0x7fffffff,
    0x80000000,
    0x80000001,
    0xfffffffe,
    0xffffffff};

/// The size of the frame of all functions.
constexpr uint32_t kFrameSize = 32;

/// \return the bits of \p value as a signed number.
int32_t s32(uint32_t value) {
  return static_cast<int32_t>(value);
}

class RawIntegerOpcodesTest : public RuntimeTestFixtureBase {
 protected:
  /// Adds instructions to a function.
  using Emit = std::function<void(BytecodeInstructionGenerator &)>;

  RawIntegerOpcodesTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder(kTestRTConfigBuilder)
                .withEnableJIT(true)
                .withForceJIT(true)
                // The tests compile thousands of small functions.
                .withJITMemoryLimit(512 << 20)
                .build()),
        hasJIT_(runtime.getJITContext().isEnabled()) {
    runtime.getJITContext().setCrashOnError(true);
    runtime.getJITContext().setEmitAsserts(true);
    runtime.getJITContext().setEmitTypeAsserts(true);
  }

  /// \return all configurations that this build and this machine support.
  std::vector<Config> allConfigs() const {
    std::vector<Config> res{{false, 0, 0, false}};
    if (!hasJIT_)
      return res;
    for (bool newBlock : {false, true}) {
      res.push_back({true, 0, 0, newBlock});
      for (uint32_t count : {1, 2, 3}) {
        res.push_back({true, 0, count, newBlock});
        res.push_back({true, count, 0, newBlock});
      }
    }
    return res;
  }

  /// \return a function that loads its \p numArgs arguments into the first
  ///   registers and continues with \p emit.
  /// \param handlers if not null, the exception handlers, which are only read
  ///   after \p emit has returned.
  CodeBlock *makeFunction(
      const Config &config,
      uint32_t numArgs,
      const Emit &emit,
      const std::vector<HBCExceptionHandlerInfo> *handlers = nullptr) {
    BytecodeInstructionGenerator gen;
    for (uint32_t i = 0; i < numArgs; ++i)
      gen.emitLoadParam(i, i + 1);
    if (config.newBlock)
      gen.emitJmp(sizeof(hermes::inst::JmpInst));
    emit(gen);
    EXPECT_FALSE(gen.hasEncodingError());
    SimpleBytecodeBuilder builder;
    builder.addFunctionWithRegCounts(
        numArgs + 1,
        kFrameSize,
        gen.acquireBytecode(),
        config.numberRegs,
        config.nonPtrRegs);
    if (handlers)
      builder.setExceptionHandlers(
          std::vector<HBCExceptionHandlerInfo>(*handlers));
    return createSimpleCodeBlock(
        RuntimeModule::createUninitialized(runtime, domain), runtime, builder);
  }

  /// Call \p codeBlock with the arguments \p args.
  CallResult<HermesValue> call(
      const Config &config,
      CodeBlock *codeBlock,
      llvh::ArrayRef<HermesValue> args) {
    runtime.getJITContext().setEnabled(config.jit);
    ScopedNativeCallFrame frame(
        runtime,
        args.size(),
        HermesValue::encodeNativePointer(codeBlock),
        HermesValue::encodeUndefinedValue(),
        HermesValue::encodeUndefinedValue());
    EXPECT_FALSE(frame.overflowed());
    for (uint32_t i = 0; i < args.size(); ++i)
      frame->getArgRef(i) = args[i];
    CallResult<HermesValue> res = runtime.interpretFunction(codeBlock);
    EXPECT_EQ(config.jit, codeBlock->getJITCompiled() != nullptr);
    return res;
  }

  /// \return the bits of the result of \p codeBlock for the arguments \p args.
  uint64_t callRaw(
      const Config &config,
      CodeBlock *codeBlock,
      llvh::ArrayRef<HermesValue> args) {
    CallResult<HermesValue> res = call(config, codeBlock, args);
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return res == ExecutionStatus::RETURNED ? res->getRaw() : ~uint64_t(0);
  }

  /// \return whether \p res is a RangeError, and clear it.
  bool isRangeError(const CallResult<HermesValue> &res) {
    if (res != ExecutionStatus::EXCEPTION)
      return false;
    HermesValue thrown = runtime.getThrownValue();
    runtime.clearThrownValue();
    return vmisa<JSObject>(thrown) &&
        vmcast<JSObject>(thrown)->getParent(runtime) ==
        vmcast<JSObject>(runtime.RangeErrorPrototype.getHermesValue());
  }

 private:
  /// Whether there is a JIT.
  const bool hasJIT_;
};

/// An operation with two operands.
struct BinaryOp {
  const char *name;
  /// Emit it with the registers of the result and the operands.
  void (*emit)(BytecodeInstructionGenerator &, uint8_t, uint8_t, uint8_t);
  /// Compute it.
  uint32_t (*eval)(uint32_t, uint32_t);
};

#define BINARY_OP(NAME, EXPR)                                              \
  BinaryOp {                                                               \
    #NAME,                                                                 \
        [](BytecodeInstructionGenerator &gen,                              \
           uint8_t res,                                                    \
           uint8_t left,                                                   \
           uint8_t right) { gen.emit##NAME(res, left, right); },           \
        [](uint32_t a, uint32_t b) { return static_cast<uint32_t>(EXPR); } \
  }

const BinaryOp kBinaryOps[] = {
    BINARY_OP(Add32, a + b),
    BINARY_OP(Sub32, a - b),
    BINARY_OP(Mul32, uint64_t(a) * b),
    BINARY_OP(And32, a &b),
    BINARY_OP(Or32, a | b),
    BINARY_OP(Xor32, a ^ b),
    BINARY_OP(Shl32, uint64_t(a) << (b % 32)),
    // Floor division by a power of two is a shift that copies the sign.
    BINARY_OP(
        ShrI32,
        static_cast<int64_t>(
            std::floor(s32(a) / static_cast<double>(1ull << (b % 32))))),
    BINARY_OP(ShrU32, uint64_t(a) / (1ull << (b % 32)))};

// Every operation on all pairs of integers, with every way in which the
// registers of the result and of the operands can be the same.
TEST_F(RawIntegerOpcodesTest, BinaryOperations) {
  /// The registers of the result and of the operands. The arguments are in 0
  /// and 1.
  struct Registers {
    uint8_t res, left, right;
  };
  const Registers registers[] = {
      {2, 0, 1},
      {2, 1, 0},
      {0, 0, 1},
      {1, 0, 1},
      {0, 1, 0},
      {1, 1, 0},
      {2, 0, 0},
      {2, 1, 1},
      {0, 0, 0},
      {1, 1, 1}};
  for (const Config &config : allConfigs()) {
    for (const BinaryOp &op : kBinaryOps) {
      for (const Registers &r : registers) {
        // Return the result, or an argument, which must not have changed.
        for (uint8_t returned = 0; returned < 3; ++returned) {
          if (returned == 2 && r.res != 2)
            continue;
          CodeBlock *codeBlock =
              makeFunction(config, 2, [&](BytecodeInstructionGenerator &gen) {
                op.emit(gen, r.res, r.left, r.right);
                gen.emitRet(returned);
              });
          for (uint32_t a : kIntegers) {
            for (uint32_t b : kIntegers) {
              const uint32_t args[] = {a, b};
              const uint64_t expected = returned == r.res
                  ? op.eval(args[r.left], args[r.right])
                  : args[returned];
              ASSERT_EQ(
                  expected,
                  callRaw(
                      config,
                      codeBlock,
                      {HermesValue::encodeNativeUInt32(a),
                       HermesValue::encodeNativeUInt32(b)}))
                  << "r" << int(returned) << " after " << op.name << " r"
                  << int(r.res) << ", r" << int(r.left) << ", r" << int(r.right)
                  << " with " << a << ", " << b << ": " << config.str();
            }
          }
        }
      }
    }
  }
}

/// A conditional jump.
struct Jump {
  const char *name;
  /// Emit it with the offset and the registers of the operands.
  void (*emit)(BytecodeInstructionGenerator &, int32_t, uint8_t, uint8_t);
  /// The size of the instruction.
  uint32_t size;
  /// \return whether it jumps.
  bool (*eval)(uint32_t, uint32_t);
};

#define JUMP(NAME, EXPR)                                            \
  Jump {                                                            \
    #NAME,                                                          \
        [](BytecodeInstructionGenerator &gen,                       \
           int32_t offset,                                          \
           uint8_t left,                                            \
           uint8_t right) { gen.emit##NAME(offset, left, right); }, \
        sizeof(hermes::inst::NAME##Inst),                           \
        [](uint32_t a, uint32_t b) { return EXPR; }                 \
  }
#define JUMPS(NAME, EXPR) JUMP(NAME, EXPR), JUMP(NAME##Long, EXPR)

const Jump kJumps[] = {
    JUMPS(JLessI32, s32(a) < s32(b)),
    JUMPS(JNotLessI32, !(s32(a) < s32(b))),
    JUMPS(JLessU32, a < b),
    JUMPS(JNotLessU32, !(a < b)),
    JUMPS(JEqual32, a == b),
    JUMPS(JNotEqual32, a != b)};

// Every conditional jump on all pairs of integers, forward and backward. The
// operands are still there on both sides.
TEST_F(RawIntegerOpcodesTest, Jumps) {
  constexpr int32_t kLoadSize = sizeof(hermes::inst::LoadConstBits32Inst);
  constexpr int32_t kJmpSize = sizeof(hermes::inst::JmpLongInst);
  const std::pair<uint8_t, uint8_t> operands[] = {
      {0, 1}, {1, 0}, {0, 0}, {1, 1}};
  for (const Config &config : allConfigs()) {
    for (const Jump &jump : kJumps) {
      // The target of a long jump is out of reach for a short one.
      const bool isLong = jump.size > sizeof(hermes::inst::JEqual32Inst);
      const int32_t numLoads = isLong ? 30 : 1;
      for (bool backward : {false, true}) {
        for (auto [left, right] : operands) {
          CodeBlock *codeBlock = makeFunction(
              config,
              2,
              [&, left = left, right = right](
                  BytecodeInstructionGenerator &gen) {
                // Set r2 to 1 if it jumps, else to 0.
                auto load = [&](int32_t value) {
                  for (int32_t i = 0; i < numLoads; ++i)
                    gen.emitLoadConstBits32(2, value);
                };
                const int32_t loadsSize = numLoads * kLoadSize;
                if (backward) {
                  gen.emitJmpLong(kJmpSize + loadsSize + kJmpSize);
                  load(1);
                  gen.emitJmpLong(kJmpSize + int32_t(jump.size) + loadsSize);
                  jump.emit(gen, -(loadsSize + kJmpSize), left, right);
                  load(0);
                } else {
                  jump.emit(gen, jump.size + loadsSize + kJmpSize, left, right);
                  load(0);
                  gen.emitJmpLong(kJmpSize + loadsSize);
                  load(1);
                }
                gen.emitSub32(2, 2, 0);
                gen.emitSub32(2, 2, 1);
                gen.emitRet(2);
              });
          for (uint32_t a : kIntegers) {
            for (uint32_t b : kIntegers) {
              const uint32_t args[] = {a, b};
              const uint32_t expected =
                  jump.eval(args[left], args[right]) - a - b;
              ASSERT_EQ(
                  expected,
                  callRaw(
                      config,
                      codeBlock,
                      {HermesValue::encodeNativeUInt32(a),
                       HermesValue::encodeNativeUInt32(b)}))
                  << (backward ? "backward " : "") << jump.name << " r"
                  << int(left) << ", r" << int(right) << " with " << a << ", "
                  << b << ": " << config.str();
            }
          }
        }
      }
    }
  }
}

/// \return numbers for ToBits32: all kinds of numbers, and integers of every
///   size, of which the JIT converts those from 2^63 on in a slow path.
std::vector<double> makeNumbers() {
  const double inf = std::numeric_limits<double>::infinity();
  std::vector<double> res{
      0.0,
      0.5,
      0.99,
      1.5,
      123456789.75,
      2147483647.5,
      4294967295.5,
      std::numeric_limits<double>::denorm_min(),
      std::numeric_limits<double>::max(),
      inf,
      std::numeric_limits<double>::quiet_NaN()};
  for (int exponent = 0; exponent < 100; ++exponent) {
    const double power = std::ldexp(1.0, exponent);
    res.push_back(power);
    res.push_back(std::nextafter(power, 0.0));
    res.push_back(std::nextafter(power, inf));
    // Many bits, so that the low half of the result is not zero.
    res.push_back(std::ldexp(1.0 + 0x123456789abcdp-52, exponent));
  }
  for (size_t i = 0, e = res.size(); i < e; ++i) {
    // The sign of NaN is not kept, and a HermesValue only has one NaN.
    if (!std::isnan(res[i]))
      res.push_back(-res[i]);
  }
  return res;
}

// Conversions of all kinds of values to raw integers. Registers that the
// instruction does not use must keep their values, also if they are only in
// machine registers.
TEST_F(RawIntegerOpcodesTest, ToBits32) {
  struct : public Locals {
    PinnedValue<> pointers[3];
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.pointers[0] =
      StringPrimitive::createNoThrow(runtime, "7").getHermesValue();
  auto bigintRes = BigIntPrimitive::fromSigned(runtime, 7);
  ASSERT_EQ(ExecutionStatus::RETURNED, bigintRes.getStatus());
  lv.pointers[1] = *bigintRes;
  lv.pointers[2] = JSObject::create(runtime).getHermesValue();

  /// A value and the result for it.
  struct Value {
    HermesValue value;
    uint32_t bits;
    /// If not negative, use this pointer instead of the value. It can move.
    int pointer = -1;
  };
  std::vector<Value> values;
  for (double number : makeNumbers()) {
    values.push_back(
        {HermesValue::encodeUntrustedNumberValue(number),
         hermes::truncateToUInt32(number)});
  }
  // Everything that is not a number becomes 0.
  for (HermesValue value :
       {HermesValue::encodeUndefinedValue(),
        HermesValue::encodeNullValue(),
        HermesValue::encodeEmptyValue(),
        HermesValue::encodeBoolValue(false),
        HermesValue::encodeBoolValue(true),
        HermesValue::encodeSymbolValue(
            Predefined::getSymbolID(Predefined::length))})
    values.push_back({value, 0});
  for (int i : {0, 1, 2})
    values.push_back({HermesValue::encodeEmptyValue(), 0, i});

  /// Raw integers and numbers that are live during the conversion.
  constexpr uint8_t kNumLive = 5;
  constexpr uint8_t kLiveBits = 4, kLiveNumbers = kLiveBits + kNumLive;
  auto liveBits = [](unsigned i) { return 0x80402010u + i; };
  auto liveNumber = [](unsigned i) { return 1000.1 + i; };

  for (const Config &config : allConfigs()) {
    for (uint8_t res : {0, 1}) {
      for (bool withLive : {false, true}) {
        for (uint8_t returned = 0; returned <= res; ++returned) {
          CodeBlock *codeBlock =
              makeFunction(config, 1, [&](BytecodeInstructionGenerator &gen) {
                if (withLive) {
                  for (unsigned i = 0; i < kNumLive; ++i) {
                    gen.emitLoadConstBits32(kLiveBits + i, s32(liveBits(i)));
                    // Add 0, because the JIT loads constants into integer
                    // registers.
                    gen.emitLoadConstDoubleDirect(
                        kLiveNumbers + i, liveNumber(i));
                    gen.emitLoadConstZero(3);
                    gen.emitAddN(kLiveNumbers + i, kLiveNumbers + i, 3);
                  }
                }
                gen.emitToBits32(res, 0);
                if (withLive) {
                  // Return undefined if a value has changed.
                  const uint8_t tmp = 3;
                  constexpr int32_t kOffset =
                      sizeof(hermes::inst::JEqual32Inst) +
                      sizeof(hermes::inst::LoadConstUndefinedInst) +
                      sizeof(hermes::inst::RetInst);
                  static_assert(
                      sizeof(hermes::inst::JEqual32Inst) ==
                          sizeof(hermes::inst::JStrictEqualInst),
                      "the offsets must be equal");
                  for (unsigned i = 0; i < kNumLive; ++i) {
                    gen.emitLoadConstBits32(tmp, s32(liveBits(i)));
                    gen.emitJEqual32(kOffset, tmp, kLiveBits + i);
                    gen.emitLoadConstUndefined(tmp);
                    gen.emitRet(tmp);
                    gen.emitLoadConstDoubleDirect(tmp, liveNumber(i));
                    gen.emitJStrictEqual(kOffset, tmp, kLiveNumbers + i);
                    gen.emitLoadConstUndefined(tmp);
                    gen.emitRet(tmp);
                  }
                }
                gen.emitRet(returned);
              });
          for (const Value &value : values) {
            const HermesValue arg =
                value.pointer >= 0 ? *lv.pointers[value.pointer] : value.value;
            // Respect what the function says about its registers.
            if (arg.isPointer() && config.nonPtrRegs)
              continue;
            if (!arg.isDouble() && config.numberRegs)
              continue;
            const uint64_t expected =
                returned == res ? value.bits : arg.getRaw();
            ASSERT_EQ(expected, callRaw(config, codeBlock, {arg}))
                << "r" << int(returned) << " after ToBits32 r" << int(res)
                << ", r0 with the bits " << arg.getRaw()
                << (withLive ? ", live values" : "") << ": " << config.str();
          }
        }
      }
    }
  }
}

// Conversions of raw integers to numbers.
TEST_F(RawIntegerOpcodesTest, ToNumber) {
  for (const Config &config : allConfigs()) {
    for (bool isSigned : {false, true}) {
      for (uint8_t res : {0, 1}) {
        for (uint8_t returned = 0; returned <= res; ++returned) {
          CodeBlock *codeBlock =
              makeFunction(config, 1, [&](BytecodeInstructionGenerator &gen) {
                if (isSigned)
                  gen.emitI32ToN(res, 0);
                else
                  gen.emitU32ToN(res, 0);
                gen.emitRet(returned);
              });
          for (uint32_t bits : kIntegers) {
            const HermesValue number = HermesValue::encodeTrustedNumberValue(
                isSigned ? double(s32(bits)) : double(bits));
            const uint64_t expected =
                returned == res ? number.getRaw() : uint64_t(bits);
            ASSERT_EQ(
                expected,
                callRaw(
                    config, codeBlock, {HermesValue::encodeNativeUInt32(bits)}))
                << "r" << int(returned) << " after "
                << (isSigned ? "I32ToN" : "U32ToN") << " r" << int(res)
                << ", r0 with " << bits << ": " << config.str();
          }
        }
      }
    }
  }
}

// The operand of LoadConstBits32 is signed, but the result has no sign.
TEST_F(RawIntegerOpcodesTest, LoadConstBits32) {
  for (const Config &config : allConfigs()) {
    for (uint32_t bits : kIntegers) {
      CodeBlock *codeBlock =
          makeFunction(config, 0, [&](BytecodeInstructionGenerator &gen) {
            gen.emitLoadConstBits32(0, s32(bits));
            gen.emitRet(0);
          });
      ASSERT_EQ(bits, callRaw(config, codeBlock, {})) << config.str();
    }
  }
}

/// The size of the arrays.
constexpr uint32_t kArraySize = 3;

/// Indexes that are in an array, just after its end, and far away from it,
/// which also is what a negative one looks like.
const uint32_t kIndexes[] =
    {0, 1, 2, kArraySize, kArraySize + 1, 0x7fffffff, 0x80000000, 0xffffffff};

/// \return the element \p i of the arrays, which fits in 32 bits.
double arrayElement(uint32_t i) {
  return i + 0.5;
}

/// Create an array with the elements arrayElement().
CallResult<HermesValue> makeArray(Runtime &runtime) {
  struct : public Locals {
    PinnedValue<FastArray> array;
    PinnedValue<> element;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  CallResult<HermesValue> arrayRes = FastArray::create(runtime, kArraySize);
  if (arrayRes != ExecutionStatus::RETURNED)
    return ExecutionStatus::EXCEPTION;
  lv.array.castAndSetHermesValue<FastArray>(*arrayRes);
  for (uint32_t i = 0; i < kArraySize; ++i) {
    lv.element = HermesValue::encodeTrustedNumberValue(arrayElement(i));
    if (FastArray::push(lv.array, runtime, lv.element) !=
        ExecutionStatus::RETURNED)
      return ExecutionStatus::EXCEPTION;
  }
  return lv.array.getHermesValue();
}

// The index is in r0, the array in r1.
TEST_F(RawIntegerOpcodesTest, FastArrayLoad) {
  struct : public Locals {
    PinnedValue<> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  CallResult<HermesValue> arrayRes = makeArray(runtime);
  ASSERT_EQ(ExecutionStatus::RETURNED, arrayRes.getStatus());
  lv.array = *arrayRes;

  for (const Config &config : allConfigs()) {
    // The array is a pointer.
    if (config.numberRegs + config.nonPtrRegs > 1)
      continue;
    for (uint8_t res : {0, 1, 2}) {
      for (uint8_t returned : {0, 1, 2}) {
        if (returned == 2 && res != 2)
          continue;
        CodeBlock *codeBlock =
            makeFunction(config, 2, [&](BytecodeInstructionGenerator &gen) {
              gen.emitFastArrayLoad32(res, 1, 0);
              gen.emitRet(returned);
            });
        for (uint32_t index : kIndexes) {
          CallResult<HermesValue> loaded = call(
              config,
              codeBlock,
              {HermesValue::encodeNativeUInt32(index), *lv.array});
          if (index >= kArraySize) {
            EXPECT_TRUE(isRangeError(loaded)) << index << ": " << config.str();
            continue;
          }
          ASSERT_EQ(ExecutionStatus::RETURNED, loaded.getStatus());
          const uint64_t expected = returned == res
              ? HermesValue::encodeTrustedNumberValue(arrayElement(index))
                    .getRaw()
              : returned == 0 ? uint64_t(index)
                              : lv.array->getRaw();
          EXPECT_EQ(expected, loaded->getRaw())
              << "r" << int(returned) << " after FastArrayLoad32 r" << int(res)
              << " with " << index << ": " << config.str();
        }
      }
    }
  }
}

// The index is in r0, the array in r1 and the value in r2.
TEST_F(RawIntegerOpcodesTest, FastArrayStore) {
  struct : public Locals {
    PinnedValue<FastArray> array;
    PinnedValue<StringPrimitive> string;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.string = StringPrimitive::createNoThrow(runtime, "a string");
  // This does not fit in 32 bits, so the store allocates if heap values are
  // boxed.
  const double number = 0.1;

  for (const Config &config : allConfigs()) {
    // The array is a pointer.
    if (config.numberRegs + config.nonPtrRegs > 1)
      continue;
    for (uint8_t returned : {0, 1, 2}) {
      CodeBlock *codeBlock =
          makeFunction(config, 3, [&](BytecodeInstructionGenerator &gen) {
            gen.emitFastArrayStore32(1, 0, 2);
            gen.emitRet(returned);
          });
      for (uint32_t index : kIndexes) {
        for (bool isString : {false, true}) {
          CallResult<HermesValue> arrayRes = makeArray(runtime);
          ASSERT_EQ(ExecutionStatus::RETURNED, arrayRes.getStatus());
          lv.array.castAndSetHermesValue<FastArray>(*arrayRes);

          CallResult<HermesValue> stored = call(
              config,
              codeBlock,
              {HermesValue::encodeNativeUInt32(index),
               lv.array.getHermesValue(),
               isString ? lv.string.getHermesValue()
                        : HermesValue::encodeTrustedNumberValue(number)});
          // The store can move the objects, so only look at them now.
          const HermesValue value = isString
              ? lv.string.getHermesValue()
              : HermesValue::encodeTrustedNumberValue(number);
          if (index < kArraySize) {
            ASSERT_EQ(ExecutionStatus::RETURNED, stored.getStatus());
            const uint64_t expected = returned == 0 ? uint64_t(index)
                : returned == 1 ? lv.array.getHermesValue().getRaw()
                                : value.getRaw();
            EXPECT_EQ(expected, stored->getRaw())
                << "r" << int(returned) << ": " << config.str();
          } else {
            EXPECT_TRUE(isRangeError(stored)) << index << ": " << config.str();
          }
          // Only that element has changed.
          for (uint32_t i = 0; i < kArraySize; ++i) {
            const uint64_t expected = i == index
                ? value.getRaw()
                : HermesValue::encodeTrustedNumberValue(arrayElement(i))
                      .getRaw();
            EXPECT_EQ(
                expected,
                lv.array->unsafeAt(runtime, i).unboxToHV(runtime).getRaw())
                << i << " after a store at " << index << ": " << config.str();
          }
        }
      }
    }
  }
}

#if defined(HERMESVM_BOXED_DOUBLES) && !HERMESVM_SANITIZE_HANDLES && \
    HERMESVM_GCKIND == _HERMESVM_GCVALUE_HADES
// A store that allocates can move the storage of the array. This cannot happen
// here if handles are sanitized: then the length of the new array is allocated
// after the storage, so the storage has moved to the old generation already.
// Other garbage collectors do not move objects.
TEST_F(RawIntegerOpcodesTest, FastArrayStoreMovesStorage) {
  struct : public Locals {
    PinnedValue<FastArray> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (const Config &config : allConfigs()) {
    if (config.numberRegs + config.nonPtrRegs)
      continue;
    CodeBlock *codeBlock =
        makeFunction(config, 3, [&](BytecodeInstructionGenerator &gen) {
          gen.emitFastArrayStore32(1, 0, 2);
          gen.emitRet(0);
        });
    CallResult<HermesValue> arrayRes = makeArray(runtime);
    ASSERT_EQ(ExecutionStatus::RETURNED, arrayRes.getStatus());
    lv.array.castAndSetHermesValue<FastArray>(*arrayRes);

    auto storageAddress = [&]() {
      return reinterpret_cast<uintptr_t>(
          lv.array->unsafeGetIndexedStorage(runtime));
    };

    // Each store allocates a number, until there is no space for one.
    const uint32_t index = 1;
    bool moved = false;
    for (uint32_t i = 0; !moved; ++i) {
      ASSERT_LT(i, 10'000'000u) << "There was no collection";
      const double number = i + 0.1;
      const uintptr_t oldStorage = storageAddress();
      callRaw(
          config,
          codeBlock,
          {HermesValue::encodeNativeUInt32(index),
           lv.array.getHermesValue(),
           HermesValue::encodeTrustedNumberValue(number)});
      moved = storageAddress() != oldStorage;
      ASSERT_EQ(
          number,
          lv.array->unsafeAt(runtime, index).unboxToHV(runtime).getNumber())
          << (moved ? "after a collection: " : "") << config.str();
    }
  }
}
#endif

// If an array instruction throws, the handler sees the raw integers that were
// computed before it, and the old value in the register of its result. The JIT
// has these only in temporary registers.
TEST_F(RawIntegerOpcodesTest, FastArrayCatch) {
  struct : public Locals {
    PinnedValue<> array;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  const uint32_t oldResult = 0x80000005;

  for (const Config &config : allConfigs()) {
    // A function with a handler has no registers for numbers only.
    if (config.numberRegs + config.nonPtrRegs)
      continue;
    for (bool isStore : {false, true}) {
      std::vector<HBCExceptionHandlerInfo> handlers;
      CodeBlock *codeBlock = makeFunction(
          config,
          3,
          [&](BytecodeInstructionGenerator &gen) {
            // The index is in r0, the array in r1, and a number in r2.
            const uint8_t sum = 3, res = 4, exception = 5;
            gen.emitAdd32(sum, 0, 0);
            gen.emitLoadConstBits32(res, s32(oldResult));
            const uint32_t start = gen.getCurrentLocation();
            if (isStore)
              gen.emitFastArrayStore32(1, 0, 2);
            else
              gen.emitFastArrayLoad32(res, 1, 0);
            const uint32_t end = gen.getCurrentLocation();
            gen.emitLoadConstUndefined(res);
            gen.emitRet(res);
            handlers.push_back(
                {start, end, uint32_t(gen.getCurrentLocation())});
            gen.emitCatch(exception);
            gen.emitXor32(sum, sum, res);
            gen.emitRet(sum);
          },
          &handlers);
      for (uint32_t index : kIndexes) {
        CallResult<HermesValue> arrayRes = makeArray(runtime);
        ASSERT_EQ(ExecutionStatus::RETURNED, arrayRes.getStatus());
        lv.array = *arrayRes;
        const uint64_t expected = index < kArraySize
            ? HermesValue::encodeUndefinedValue().getRaw()
            : uint64_t((index + index) ^ oldResult);
        ASSERT_EQ(
            expected,
            callRaw(
                config,
                codeBlock,
                {HermesValue::encodeNativeUInt32(index),
                 *lv.array,
                 HermesValue::encodeTrustedNumberValue(1)}))
            << (isStore ? "FastArrayStore32" : "FastArrayLoad32") << " with "
            << index << ": " << config.str();
      }
    }
  }
}

/// The JIT can assign machine registers to more registers than a small header
/// of a function can count.
TEST_F(RawIntegerOpcodesTest, AllRegisters) {
  for (Config config : allConfigs()) {
    if (config.numberRegs)
      config.numberRegs = kFrameSize;
    if (config.nonPtrRegs)
      config.nonPtrRegs = kFrameSize;
    CodeBlock *codeBlock =
        makeFunction(config, 2, [](BytecodeInstructionGenerator &gen) {
          gen.emitMul32(kFrameSize - 1, 0, 1);
          gen.emitRet(kFrameSize - 1);
        });
    ASSERT_EQ(
        config.numberRegs, codeBlock->getFunctionHeader().getNumberRegCount());
    ASSERT_EQ(
        config.nonPtrRegs, codeBlock->getFunctionHeader().getNonPtrRegCount());
    ASSERT_EQ(
        35u,
        callRaw(
            config,
            codeBlock,
            {HermesValue::encodeNativeUInt32(5),
             HermesValue::encodeNativeUInt32(7)}))
        << config.str();
  }
}

/// A throw drops the temporary machine registers. The block that follows it in
/// the code is reached from elsewhere, and must not take what the throwing one
/// wrote for the last value of a register.
TEST_F(RawIntegerOpcodesTest, BlockAfterThrow) {
  /// The ways to write the register before the throw. The JIT has some of the
  /// results in a general and some in a vector register.
  const Emit writes[] = {
      [](BytecodeInstructionGenerator &gen) { gen.emitAddN(0, 0, 0); },
      [](BytecodeInstructionGenerator &gen) { gen.emitLoadConstZero(0); },
      [](BytecodeInstructionGenerator &gen) { gen.emitLoadConstUInt8(0, 128); },
      [](BytecodeInstructionGenerator &gen) { gen.emitToInt32(0, 0); },
      [](BytecodeInstructionGenerator &gen) { gen.emitToBits32(0, 0); },
  };
  /// The ways to use it in the next block. Each returns twice the value.
  const Emit uses[] = {
      [](BytecodeInstructionGenerator &gen) {
        gen.emitAddN(2, 0, 0);
        gen.emitRet(2);
      },
      [](BytecodeInstructionGenerator &gen) {
        gen.emitMov(2, 0);
        gen.emitAdd(2, 2, 0);
        gen.emitRet(2);
      },
  };
  const double value = 7.5;
  auto number = [](double d) {
    return HermesValue::encodeTrustedNumberValue(d);
  };
  for (const Config &config : allConfigs()) {
    for (const Emit &write : writes) {
      auto check = [&](const Emit &use, double expected) {
        CodeBlock *codeBlock =
            makeFunction(config, 2, [&](BytecodeInstructionGenerator &gen) {
              // Jump over the throw if the second argument is not 0.
              BytecodeInstructionGenerator skipped;
              write(skipped);
              skipped.emitThrow(0);
              gen.emitJmpTrue(
                  sizeof(hermes::inst::JmpTrueInst) +
                      skipped.getCurrentLocation(),
                  1);
              write(gen);
              gen.emitThrow(0);
              use(gen);
            });
        ASSERT_EQ(
            number(expected).getRaw(),
            callRaw(config, codeBlock, {number(value), number(1)}))
            << config.str();
        ASSERT_EQ(
            ExecutionStatus::EXCEPTION,
            call(config, codeBlock, {number(value), number(0)}).getStatus());
        runtime.clearThrownValue();
      };
      check([](BytecodeInstructionGenerator &gen) { gen.emitRet(0); }, value);
      for (const Emit &use : uses)
        check(use, value * 2);
    }
  }
}

} // namespace
