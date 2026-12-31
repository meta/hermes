/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/SimpleBytecodeBuilder.h"

#include "llvh/Support/MathExtras.h"
#include "llvh/Support/SHA1.h"

using namespace hermes;
using namespace hbc;

/// An implementation of Buffer through a std::vector of bytes.
class VectorBuffer final : public Buffer {
  std::vector<uint8_t> bytecode_;

 public:
  VectorBuffer(std::vector<uint8_t> &&bytecode)
      : bytecode_(std::move(bytecode)) {
    data_ = bytecode_.data();
    size_ = bytecode_.size();
  }
};

template <typename T>
void appendStructToBytecode(std::vector<uint8_t> &bytecode, const T &data) {
  assert((bytecode.size() % alignof(T) == 0) && "Bytecode is not aligned");
  bytecode.insert(
      bytecode.end(),
      reinterpret_cast<const uint8_t *>(&data),
      reinterpret_cast<const uint8_t *>((&data) + 1));
}

/// Append an array of T to the bytecode buffer.
template <typename T>
static void appendArrayToBytecode(
    std::vector<uint8_t> &bytecode,
    llvh::ArrayRef<T> data) {
  bytecode.insert(
      bytecode.end(),
      reinterpret_cast<const uint8_t *>(data.begin()),
      reinterpret_cast<const uint8_t *>(data.end()));
}

FunctionHeader SimpleBytecodeBuilder::makeHeader(
    const SimpleFunction &function) const {
  uint32_t opcodeSize = function.opcodes.size();
  FunctionHeader header{
      opcodeSize,
      function.paramCount,
      /* loopDepth */ 0,
      function.frameSize,
      function.numberRegCount,
      function.nonPtrRegCount,
      0,
      function.readCacheSize,
      function.writeCacheSize,
      function.privateNameCacheSize};
  header.setOffset(function.offset);
  header.flags.setStrictMode(true);
  header.flags.setHasExceptionHandler(!function.exceptionHandlers.empty());
  header.flags.setHasDebugInfo(debugInfo_);
  return header;
}

std::unique_ptr<Buffer> SimpleBytecodeBuilder::generateBytecodeBuffer() {
  // TODO: There is a fair amount of logic duplication between this function
  // and the BytecodeSerializer. We should consider merging some of them.
  std::vector<uint8_t> bytecode;
  // First do a dry-run to compute the bytecode offset of each function.
  uint32_t functionCount = functions_.size();
  uint32_t currentSize =
      sizeof(BytecodeFileHeader) + sizeof(SmallFuncHeader) * functionCount;
  for (uint32_t i = 0; i < functionCount; ++i) {
    // Populate the offset of the function's bytecode.
    functions_[i].offset = currentSize;
    currentSize += functions_[i].opcodes.size();
  }
  // Account for the full FunctionHeaders. Only these can have exception
  // handlers, debug info, and values that do not fit in a small one.
  for (SimpleFunction &function : functions_) {
    function.infoOffset = 0;
    if (!debugInfo_ && function.exceptionHandlers.empty() &&
        SmallFuncHeader::canFitInSmallHeader(makeHeader(function)))
      continue;
    currentSize = llvh::alignTo(currentSize, 4);
    function.infoOffset = currentSize;
    currentSize += sizeof(FunctionHeader);
    if (!function.exceptionHandlers.empty()) {
      currentSize = llvh::alignTo(currentSize, 4);
      currentSize += sizeof(ExceptionHandlerTableHeader) +
          function.exceptionHandlers.size() * sizeof(HBCExceptionHandlerInfo);
    }
    if (debugInfo_) {
      currentSize = llvh::alignTo(currentSize, 4);
      currentSize += sizeof(DebugOffsets);
    }
  }
  // DebugInfo comes after the bytescodes, padded by 4 bytes.
  uint32_t debugOffset = llvh::alignTo(currentSize, 4);
  uint32_t totalSize =
      debugOffset + sizeof(DebugInfoHeader) + sizeof(BytecodeFileFooter);
  if (debugInfo_) {
    // Account for the DebugInfo.
    totalSize +=
        debugInfo_->getFilenameTable().size() * sizeof(StringTableEntry);
    totalSize += debugInfo_->getFilenameStorage().size();
    totalSize += debugInfo_->viewFiles().size() * sizeof(DebugFileRegion);
    totalSize += debugInfo_->viewData().getData().size();
  }
  BytecodeOptions options;
  BytecodeFileHeader header{
      MAGIC,
      BYTECODE_VERSION,
      // There is no source for a bytecode builder, so
      // leave it as zeros.
      SHA1{},
      totalSize,
      0,
      functionCount,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      0,
      debugOffset,
      options};
  // Write BytecodeFileHeader to the buffer.
  appendStructToBytecode(bytecode, header);
  // Write all function headers to the buffer.
  for (const SimpleFunction &function : functions_) {
    if (function.infoOffset) {
      // The large FunctionHeader is appended after the opcodes. Write the
      // offset of it here.
      SmallFuncHeader small(function.infoOffset);
      assert(small.flags.getOverflowed());
      appendStructToBytecode(bytecode, small);
    } else {
      SmallFuncHeader small(makeHeader(function));
      assert(!small.flags.getOverflowed());
      appendStructToBytecode(bytecode, small);
    }
  }

  // Write all opcodes to the buffer.
  for (uint32_t i = 0; i < functionCount; ++i) {
    bytecode.insert(
        bytecode.end(),
        functions_[i].opcodes.begin(),
        functions_[i].opcodes.end());
  }

  // Write all full FunctionHeaders to the buffer when necessary, and what
  // belongs to them. Pad all of it by 4 bytes.
  for (const SimpleFunction &function : functions_) {
    if (!function.infoOffset)
      continue;
    bytecode.resize(llvh::alignTo(bytecode.size(), 4));
    assert(
        function.infoOffset == bytecode.size() && "Function offset mismatch");
    appendStructToBytecode(bytecode, makeHeader(function));
    if (!function.exceptionHandlers.empty()) {
      bytecode.resize(llvh::alignTo(bytecode.size(), 4));
      appendStructToBytecode(
          bytecode,
          ExceptionHandlerTableHeader{
              (uint32_t)function.exceptionHandlers.size()});
      appendArrayToBytecode<HBCExceptionHandlerInfo>(
          bytecode, function.exceptionHandlers);
    }
    if (debugInfo_) {
      bytecode.resize(llvh::alignTo(bytecode.size(), 4));
      appendStructToBytecode(bytecode, DebugOffsets{0});
    }
  }

  // Write the debug info to the buffer.
  // Pad by 4 bytes.
  bytecode.resize(llvh::alignTo(bytecode.size(), 4));
  if (debugInfo_) {
    const llvh::ArrayRef<StringTableEntry> filenameTable =
        debugInfo_->getFilenameTable();
    const auto filenameStorage = debugInfo_->getFilenameStorage();
    const DebugInfo::DebugFileRegionList &files = debugInfo_->viewFiles();
    const StreamVector<uint8_t> &data = debugInfo_->viewData();
    assert(debugOffset == bytecode.size() && "Debug offset mismatch");
    uint32_t lexOffset = data.size();
    DebugInfoHeader header{
        (uint32_t)filenameTable.size(),
        (uint32_t)filenameStorage.size(),
        (uint32_t)files.size(),
        lexOffset};
    appendStructToBytecode(bytecode, header);
    appendArrayToBytecode(bytecode, filenameTable);
    appendArrayToBytecode(bytecode, filenameStorage);
    for (auto &file : files) {
      appendStructToBytecode(bytecode, file);
    }
    appendArrayToBytecode(bytecode, data.getData());
  } else {
    // Write an empty debug info header.
    DebugInfoHeader debugInfoHeader{0, 0, 0, 0};
    appendStructToBytecode(bytecode, debugInfoHeader);
  }
  assert(
      totalSize == (bytecode.size() + sizeof(BytecodeFileFooter)) &&
      "Bytecode size mismatch");
  appendStructToBytecode(
      bytecode, BytecodeFileFooter{llvh::SHA1::hash(bytecode)});
  // Generate the buffer.
  return std::unique_ptr<Buffer>(new VectorBuffer(std::move(bytecode)));
}
