/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/BytecodeFormConverter.h"
#include "TestHelpers.h"
#include "hermes/BCGen/HBC/BCProvider.h"
#include "hermes/BCGen/HBC/BytecodeFileFormat.h"
#include "hermes/Inst/InstDecode.h"
#include "llvh/ADT/SmallVector.h"

#include "gtest/gtest.h"

using namespace hermes;
using namespace hermes::hbc;

namespace {

TEST(BytecodeFormConverterTest, RoundtripTest) {
  auto bytecode = bytecodeForSource("print('Hello World');");
  const auto savedBytecode = bytecode;
  ConstBytecodeFileFields fields;
  bool populated = fields.populateFromBuffer(bytecode, nullptr);
  ASSERT_TRUE(populated);
  EXPECT_EQ(fields.header->magic, hbc::MAGIC);

  bool converted1 =
      convertBytecodeToForm(bytecode, BytecodeForm::Delta, nullptr);
  EXPECT_TRUE(converted1);
  EXPECT_EQ(fields.header->magic, DELTA_MAGIC);

  bool converted2 =
      convertBytecodeToForm(bytecode, BytecodeForm::Execution, nullptr);
  EXPECT_TRUE(converted2);
  EXPECT_EQ(fields.header->magic, MAGIC);
  EXPECT_EQ(savedBytecode, bytecode);
}

/// \return the operands of all DeclareGlobalVar instructions in the global
/// function of a file, whose code is \p size bytes at \p offset in \p bytecode.
std::vector<uint32_t> declareGlobalVarOperands(
    const std::vector<uint8_t> &bytecode,
    uint32_t offset,
    uint32_t size) {
  std::vector<uint32_t> operands{};
  for (uint32_t pos = offset; pos < offset + size;) {
    auto *ip = reinterpret_cast<const inst::Inst *>(&bytecode[pos]);
    if (ip->getOpCode() == inst::OpCode::DeclareGlobalVar)
      // The operand is unaligned, so push_back() can't take a reference to it.
      operands.push_back(uint32_t{ip->iDeclareGlobalVar.op1});
    pos += inst::getInstSize(ip->getOpCode());
  }
  return operands;
}

// DeclareGlobalVar is in the second level of opcodes. Its operand is relative
// to the previous one in delta form.
TEST(BytecodeFormConverterTest, ExtendedOpCodeTest) {
  auto bytecode =
      bytecodeForSource("var bbb, aaa; var ccc; print(aaa, bbb, ccc);");
  auto provider =
      BCProviderFromBuffer::createBCProviderFromBuffer(
          std::make_unique<Buffer>(bytecode.data(), bytecode.size()))
          .first;
  ASSERT_TRUE(provider);
  auto header = provider->getFunctionHeader(provider->getGlobalFunctionIndex());
  const uint32_t offset = header.getOffset();
  const uint32_t size = header.getBytecodeSizeInBytes();

  const auto ids = declareGlobalVarOperands(bytecode, offset, size);
  ASSERT_EQ(3u, ids.size());
  const std::vector<uint32_t> expectedDeltas{
      ids[0], ids[1] - ids[0], ids[2] - ids[1]};
  ASSERT_NE(ids, expectedDeltas);

  ASSERT_TRUE(convertBytecodeToForm(bytecode, BytecodeForm::Delta, nullptr));
  EXPECT_EQ(expectedDeltas, declareGlobalVarOperands(bytecode, offset, size));

  ASSERT_TRUE(
      convertBytecodeToForm(bytecode, BytecodeForm::Execution, nullptr));
  EXPECT_EQ(ids, declareGlobalVarOperands(bytecode, offset, size));
}

TEST(BytecodeFormConverterTest, SourceHashTest) {
  auto bytecode = bytecodeForSource("print('Hello World');");
  ConstBytecodeFileFields fields;
  bool populated = fields.populateFromBuffer(bytecode, nullptr);
  ASSERT_TRUE(populated);
  auto &hash = fields.header->sourceHash;
  SHA1 actualHash;
  std::copy(std::begin(hash), std::end(hash), actualHash.begin());
  SHA1 expectedHash{{0x54, 0x96, 0xc5, 0xa0, 0xb5, 0x9b, 0x38,
                     0x96, 0xbd, 0xd8, 0x66, 0x87, 0xaf, 0xe5,
                     0x9a, 0x3d, 0x51, 0xd2, 0xc7, 0xb2}};
  EXPECT_EQ(expectedHash, actualHash);
}

TEST(BytecodeFormConverterTest, WrongMagicNumberTest) {
  std::string error;
  std::vector<uint8_t> bytecode = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  bool converted = convertBytecodeToForm(bytecode, BytecodeForm::Delta, &error);
  EXPECT_FALSE(converted);
  EXPECT_EQ(
      error,
      "Buffer smaller than a bytecode file header. Expected at least 128 bytes but got 10 bytes");
}

TEST(BytecodeFormConverterTest, NotDeltaFormTest) {
  std::string error;
  auto bytecode = bytecodeForSource("print('Hello World');");
  bool converted =
      convertBytecodeToForm(bytecode, BytecodeForm::Execution, &error);
  EXPECT_FALSE(converted);
  EXPECT_EQ(error, "Incorrect magic number");
}

TEST(BytecodeFormConverterTest, NotExecutionFormTest) {
  std::string error;
  auto bytecode = bytecodeForSource("print('Hello World');");
  bool converted = convertBytecodeToForm(bytecode, BytecodeForm::Delta, &error);
  EXPECT_TRUE(converted);
  EXPECT_TRUE(error.empty());

  converted = convertBytecodeToForm(bytecode, BytecodeForm::Delta, &error);
  EXPECT_FALSE(converted);
  EXPECT_EQ(error, "Incorrect magic number");
}

} // end anonymous namespace
