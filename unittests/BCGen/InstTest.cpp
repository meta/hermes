/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/BytecodeInstructionGenerator.h"
#include "hermes/Inst/InstDecode.h"

#include "llvh/Support/MathExtras.h"

#include "gtest/gtest.h"

#include <vector>

using namespace hermes;
using namespace hermes::hbc;
using namespace hermes::inst;

namespace {

/// \return a value for the operand with index \p operandIndex, whose bytes are
/// all different from each other and from the ones of other operands. It is not
/// negative in any type of the same size.
param_t testOperandValue(OperandType type, unsigned operandIndex) {
  param_t value = 0;
  for (unsigned i = 0, e = getOperandSize(type); i < e; ++i)
    value |= (param_t)((operandIndex + 1) * 16 + i) << (i * 8);
  return value;
}

/// Check that \p bytes, which was generated for instruction \p op with the
/// operands \p types, has the opcode bytes \p opCodeBytes and decodes to the
/// same instruction.
void checkInst(
    const char *name,
    OpCode op,
    const std::vector<OperandType> &types,
    const std::vector<uint8_t> &opCodeBytes,
    const std::vector<uint8_t> &bytes) {
  SCOPED_TRACE(name);

  std::vector<uint8_t> expected = opCodeBytes;
  for (unsigned i = 0; i < types.size(); ++i) {
    param_t value = testOperandValue(types[i], i);
    for (unsigned j = 0, e = getOperandSize(types[i]); j < e; ++j)
      expected.push_back((uint8_t)(value >> (j * 8)));
  }
  ASSERT_EQ(expected, bytes);

  EXPECT_EQ(opCodeBytes.size(), getOpCodeSize(op));
  EXPECT_EQ(bytes.size(), getInstSize(op));

  auto *inst = reinterpret_cast<const Inst *>(bytes.data());
  EXPECT_EQ(op, inst->getOpCode());
  DecodedInstruction decoded = decodeInstruction(inst);
  EXPECT_EQ(op, decoded.meta.opCode);
  ASSERT_EQ(types.size(), decoded.meta.numOperands);
  for (unsigned i = 0; i < types.size(); ++i) {
    EXPECT_EQ(types[i], decoded.meta.operandType[i]);
    EXPECT_EQ(
        testOperandValue(types[i], i),
        isOperandTypeFloating(types[i])
            ? (param_t)llvh::DoubleToBits(decoded.operandValue[i].floating)
            : decoded.operandValue[i].integer);
  }
}

// Generate every instruction and check that it is encoded as described in
// OpCode, and that its struct and decodeInstruction() agree with that.
TEST(InstTest, EncodeAndDecode) {
  // The instruction's position in its level. extPrefix is not negative in the
  // second level.
  int position = 0;
  int extPrefix = -1;

  auto test = [&](const char *name,
                  OpCode op,
                  const std::vector<OperandType> &types,
                  BytecodeInstructionGenerator &gen) {
    std::vector<uint8_t> opCodeBytes{};
    if (extPrefix >= 0)
      opCodeBytes.push_back((uint8_t)extPrefix);
    opCodeBytes.push_back((uint8_t)position++);
    checkInst(name, op, types, opCodeBytes, gen.acquireBytecode());
  };

#define V(type, i) testOperandValue(OperandType::type, i)
#define DEFINE_OPCODE_0(name)           \
  {                                     \
    BytecodeInstructionGenerator gen{}; \
    gen.emit##name();                   \
    test(#name, OpCode::name, {}, gen); \
  }
#define DEFINE_OPCODE_1(name, t1)                      \
  {                                                    \
    BytecodeInstructionGenerator gen{};                \
    gen.emit##name(V(t1, 0));                          \
    test(#name, OpCode::name, {OperandType::t1}, gen); \
  }
#define DEFINE_OPCODE_2(name, t1, t2)                                   \
  {                                                                     \
    BytecodeInstructionGenerator gen{};                                 \
    gen.emit##name(V(t1, 0), V(t2, 1));                                 \
    test(#name, OpCode::name, {OperandType::t1, OperandType::t2}, gen); \
  }
#define DEFINE_OPCODE_3(name, t1, t2, t3)                    \
  {                                                          \
    BytecodeInstructionGenerator gen{};                      \
    gen.emit##name(V(t1, 0), V(t2, 1), V(t3, 2));            \
    test(                                                    \
        #name,                                               \
        OpCode::name,                                        \
        {OperandType::t1, OperandType::t2, OperandType::t3}, \
        gen);                                                \
  }
#define DEFINE_OPCODE_4(name, t1, t2, t3, t4)                                 \
  {                                                                           \
    BytecodeInstructionGenerator gen{};                                       \
    gen.emit##name(V(t1, 0), V(t2, 1), V(t3, 2), V(t4, 3));                   \
    test(                                                                     \
        #name,                                                                \
        OpCode::name,                                                         \
        {OperandType::t1, OperandType::t2, OperandType::t3, OperandType::t4}, \
        gen);                                                                 \
  }
#define DEFINE_OPCODE_5(name, t1, t2, t3, t4, t5)                     \
  {                                                                   \
    BytecodeInstructionGenerator gen{};                               \
    gen.emit##name(V(t1, 0), V(t2, 1), V(t3, 2), V(t4, 3), V(t5, 4)); \
    test(                                                             \
        #name,                                                        \
        OpCode::name,                                                 \
        {OperandType::t1,                                             \
         OperandType::t2,                                             \
         OperandType::t3,                                             \
         OperandType::t4,                                             \
         OperandType::t5},                                            \
        gen);                                                         \
  }
#define DEFINE_OPCODE_6(name, t1, t2, t3, t4, t5, t6)                \
  {                                                                  \
    BytecodeInstructionGenerator gen{};                              \
    gen.emit##name(                                                  \
        V(t1, 0), V(t2, 1), V(t3, 2), V(t4, 3), V(t5, 4), V(t6, 5)); \
    test(                                                            \
        #name,                                                       \
        OpCode::name,                                                \
        {OperandType::t1,                                            \
         OperandType::t2,                                            \
         OperandType::t3,                                            \
         OperandType::t4,                                            \
         OperandType::t5,                                            \
         OperandType::t6},                                           \
        gen);                                                        \
  }
#define DEFINE_EXT_PREFIX(name) \
  extPrefix = position;         \
  position = 0;
#include "hermes/BCGen/HBC/BytecodeList.def"
#undef V

  EXPECT_GE(extPrefix, 0);
}

} // namespace
